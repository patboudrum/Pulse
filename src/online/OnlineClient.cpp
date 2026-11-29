#include "online/OnlineClient.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>

#include <algorithm>

namespace pulse::online {

namespace {

constexpr auto kTooBigProperty = "pulse.tooBig";
constexpr int kMaxRedirects = 5;

} // namespace

OnlineClient::OnlineClient(Endpoints endpoints, QObject* parent)
    : QObject(parent), m_endpoints(std::move(endpoints)) {
    qRegisterMetaType<pulse::online::LyricsResult>();
    qRegisterMetaType<pulse::online::CoverResult>();
    m_clock.start();
}

OnlineClient::~OnlineClient() {
    // Nothing is told of what was in flight.
    const auto jobs = std::exchange(m_jobs, {});
    for (const Job& job : jobs) {
        if (job.reply != nullptr) {
            job.reply->disconnect(this);
            job.reply->abort();
        }
    }
}

quint64 OnlineClient::begin(bool cover, const TrackQuery& query) {
    const quint64 id = ++m_lastId;
    Job job;
    job.cover = cover;
    job.query = normalized(query);
    m_jobs.insert(id, std::move(job));
    return id;
}

quint64 OnlineClient::fetchLyrics(const TrackQuery& query) {
    const quint64 id = begin(false, query);
    if (!canSearchLyrics(query)) {
        QTimer::singleShot(0, this, [this, id] {
            LyricsResult result;
            result.error = QStringLiteral("nothing to search for");
            finishLyrics(id, result);
        });
        return id;
    }
    searchLyrics(id);
    return id;
}

quint64 OnlineClient::fetchCover(const TrackQuery& query) {
    const quint64 id = begin(true, query);
    if (!canSearchCover(query)) {
        QTimer::singleShot(0, this, [this, id] {
            CoverResult result;
            result.error = QStringLiteral("nothing to search for");
            finishCover(id, result);
        });
        return id;
    }
    // MusicBrainz is asked one request a second at most: each search takes the next free slot (a
    // search that is given up keeps its slot, which only makes the spacing wider).
    const qint64 now = m_clock.elapsed();
    const qint64 wait = std::max<qint64>(0, m_nextReleaseAt - now);
    m_nextReleaseAt = now + wait + m_releaseIntervalMs;
    QTimer::singleShot(static_cast<int>(wait), this, [this, id] { searchReleases(id); });
    return id;
}

void OnlineClient::cancel(quint64 id) {
    const auto it = m_jobs.find(id);
    if (it == m_jobs.end()) {
        return;
    }
    const QPointer<QNetworkReply> reply = it->reply;
    m_jobs.erase(it);
    if (reply != nullptr) {
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
}

QNetworkReply* OnlineClient::get(quint64 id, const QUrl& url, qint64 maxBytes) {
    if (m_network == nullptr) {
        m_network = new QNetworkAccessManager(this);
    }
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", userAgent());
    request.setRawHeader("Accept", maxBytes == kMaxImageBytes ? "image/*" : "application/json");
    // Qt would add the user's language by itself: it is not for the services to know.
    request.setRawHeader("Accept-Language", "*");
    request.setTransferTimeout(m_timeoutMs);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setMaximumRedirectsAllowed(kMaxRedirects);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                         QNetworkRequest::AlwaysNetwork);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);

    QNetworkReply* reply = m_network->get(request);
    ++m_requestsSent;
    m_jobs[id].reply = reply;
    connect(reply, &QNetworkReply::downloadProgress, this,
            [reply, maxBytes](qint64 received, qint64 total) {
                if (received > maxBytes || total > maxBytes) {
                    reply->setProperty(kTooBigProperty, true);
                    reply->abort();
                }
            });
    return reply;
}

bool OnlineClient::succeeded(QNetworkReply* reply, QString* error, bool* notFound) {
    *notFound = false;
    if (reply->property(kTooBigProperty).toBool()) {
        *error = QStringLiteral("answer too large");
        return false;
    }
    const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (http == 404) {
        *notFound = true;
        return false;
    }
    if (reply->error() != QNetworkReply::NoError || http != 200) {
        *error = http != 0 ? QStringLiteral("HTTP %1").arg(http) : reply->errorString();
        return false;
    }
    return true;
}

// ---- lyrics
// ----------------------------------------------------------------------------------------------

void OnlineClient::searchLyrics(quint64 id) {
    QNetworkReply* reply =
        get(id, lyricsSearchUrl(m_endpoints, m_jobs.value(id).query), kMaxJsonBytes);
    connect(reply, &QNetworkReply::finished, this, [this, id, reply] { onLyricsReply(id, reply); });
}

void OnlineClient::onLyricsReply(quint64 id, QNetworkReply* reply) {
    reply->deleteLater();
    const auto it = m_jobs.constFind(id);
    if (it == m_jobs.constEnd() || it->reply != reply) {
        return; // cancelled
    }
    LyricsResult result;
    QString error;
    bool notFound = false;
    if (succeeded(reply, &error, &notFound)) {
        result = parseLyricsSearch(reply->readAll(), it->query);
    } else if (notFound) {
        result.status = Status::NotFound;
    } else {
        result.error = error;
    }
    finishLyrics(id, std::move(result));
}

void OnlineClient::finishLyrics(quint64 id, LyricsResult result) {
    if (m_jobs.remove(id) == 0) {
        return; // cancelled while it was being answered
    }
    emit lyricsReady(id, result);
}

// ---- covers
// ----------------------------------------------------------------------------------------------

void OnlineClient::searchReleases(quint64 id) {
    const auto it = m_jobs.constFind(id);
    if (it == m_jobs.constEnd()) {
        return; // cancelled while it waited
    }
    QNetworkReply* reply = get(id, releaseSearchUrl(m_endpoints, it->query), kMaxJsonBytes);
    connect(reply, &QNetworkReply::finished, this,
            [this, id, reply] { onReleasesReply(id, reply); });
}

void OnlineClient::onReleasesReply(quint64 id, QNetworkReply* reply) {
    reply->deleteLater();
    const auto it = m_jobs.find(id);
    if (it == m_jobs.end() || it->reply != reply) {
        return;
    }
    CoverResult result;
    QString error;
    bool notFound = false;
    if (!succeeded(reply, &error, &notFound)) {
        result.status = notFound ? Status::NotFound : Status::Failed;
        result.error = error;
        finishCover(id, std::move(result));
        return;
    }
    bool ok = false;
    it->releases = parseReleaseSearch(reply->readAll(), it->query, kMaxReleasesTried, &ok);
    if (!ok) {
        result.error = QStringLiteral("unexpected answer");
        finishCover(id, std::move(result));
        return;
    }
    fetchNextCover(id);
}

void OnlineClient::fetchNextCover(quint64 id) {
    const auto it = m_jobs.find(id);
    if (it == m_jobs.end()) {
        return;
    }
    if (it->tried >= it->releases.size()) {
        CoverResult result;
        result.status = Status::NotFound; // no release of the album, or none with a front cover
        finishCover(id, std::move(result));
        return;
    }
    const QUrl url = coverUrl(m_endpoints, it->releases.at(it->tried++));
    QNetworkReply* reply = get(id, url, kMaxImageBytes);
    connect(reply, &QNetworkReply::finished, this, [this, id, reply] { onCoverReply(id, reply); });
}

void OnlineClient::onCoverReply(quint64 id, QNetworkReply* reply) {
    reply->deleteLater();
    const auto it = m_jobs.constFind(id);
    if (it == m_jobs.constEnd() || it->reply != reply) {
        return;
    }
    QString error;
    bool notFound = false;
    if (!succeeded(reply, &error, &notFound)) {
        if (notFound) {
            fetchNextCover(id); // this release has no front cover: try the next one
            return;
        }
        CoverResult result;
        result.error = error;
        finishCover(id, std::move(result));
        return;
    }
    CoverResult result;
    result.image = reply->readAll();
    if (result.image.isEmpty() || result.image.size() > kMaxImageBytes) {
        result.image.clear();
        result.error = QStringLiteral("unexpected answer");
    } else {
        result.status = Status::Ok;
    }
    finishCover(id, std::move(result));
}

void OnlineClient::finishCover(quint64 id, CoverResult result) {
    if (m_jobs.remove(id) == 0) {
        return;
    }
    emit coverReady(id, result);
}

} // namespace pulse::online

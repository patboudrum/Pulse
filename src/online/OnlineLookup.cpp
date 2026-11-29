#include "online/OnlineLookup.h"

#include "core/AppInfo.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPair>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <cmath>

namespace pulse::online {

namespace {

/// Where the application lives (the services ask for a way to reach whoever sends the requests).
constexpr auto kProjectUrl = "https://github.com/patboudrum/Pulse";

QString tidy(const QString& text) {
    QString out = text.simplified();
    if (out.size() > kMaxFieldLength) {
        out.truncate(kMaxFieldLength);
        out = out.trimmed();
    }
    return out;
}

/// Case, accents and spacing set aside: "Beyoncé  " and "beyonce" are the same.
QString fold(const QString& text) {
    QString out;
    for (const QChar c : text.simplified().normalized(QString::NormalizationForm_D)) {
        if (c.category() != QChar::Mark_NonSpacing) {
            out += c;
        }
    }
    return out.toCaseFolded();
}

const QString& coverArtist(const TrackQuery& query) {
    return query.albumArtist.isEmpty() ? query.artist : query.albumArtist;
}

QUrl endpointUrl(const QUrl& base, const QString& path) {
    QUrl url = base;
    QString basePath = url.path();
    while (basePath.endsWith(QLatin1Char('/'))) {
        basePath.chop(1);
    }
    url.setPath(basePath + path);
    return url;
}

/// A string in a Lucene query: quoted, with the quote and the backslash escaped.
QString lucene(const QString& text) {
    QString out = text;
    out.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    out.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    return QLatin1Char('"') + out + QLatin1Char('"');
}

/// `name=value&…` with every value percent-encoded (QUrlQuery leaves a `+` alone, which a server
/// reads as a space).
QString queryString(const QList<QPair<QString, QString>>& items) {
    QStringList parts;
    for (const auto& [name, value] : items) {
        parts.append(name + QLatin1Char('=') + QString::fromLatin1(QUrl::toPercentEncoding(value)));
    }
    return parts.join(QLatin1Char('&'));
}

bool isReleaseId(const QString& id) {
    static const QRegularExpression pattern(
        QStringLiteral("^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$"));
    return pattern.match(id).hasMatch();
}

struct Candidate {
    QString text;
    bool synced = false;
    bool sameTrack = false;
    bool sameAlbum = false;
    double durationGap = 0;
    int order = 0;
};

} // namespace

TrackQuery normalized(const TrackQuery& query) {
    TrackQuery out;
    out.title = tidy(query.title);
    out.artist = tidy(query.artist);
    out.album = tidy(query.album);
    out.albumArtist = tidy(query.albumArtist);
    out.durationSec =
        std::isfinite(query.durationSec) && query.durationSec > 0 ? query.durationSec : 0;
    return out;
}

bool canSearchLyrics(const TrackQuery& query) {
    const TrackQuery q = normalized(query);
    return !q.title.isEmpty() && !q.artist.isEmpty();
}

bool canSearchCover(const TrackQuery& query) {
    const TrackQuery q = normalized(query);
    return !q.album.isEmpty() && !coverArtist(q).isEmpty();
}

QString lyricsKey(const TrackQuery& query) {
    const TrackQuery q = normalized(query);
    return QStringLiteral("lyrics\n%1\n%2\n%3\n%4")
        .arg(fold(q.artist), fold(q.title), fold(q.album))
        .arg(std::lround(q.durationSec));
}

QString coverKey(const TrackQuery& query) {
    const TrackQuery q = normalized(query);
    return QStringLiteral("cover\n%1\n%2").arg(fold(coverArtist(q)), fold(q.album));
}

QString digest(const QString& key) {
    return QString::fromLatin1(
        QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha256).toHex().left(40));
}

QUrl lyricsSearchUrl(const Endpoints& endpoints, const TrackQuery& query) {
    const TrackQuery q = normalized(query);
    QUrl url = endpointUrl(endpoints.lyrics, QStringLiteral("/api/search"));
    url.setQuery(queryString(
        {{QStringLiteral("track_name"), q.title}, {QStringLiteral("artist_name"), q.artist}}));
    return url;
}

QUrl releaseSearchUrl(const Endpoints& endpoints, const TrackQuery& query) {
    const TrackQuery q = normalized(query);
    QUrl url = endpointUrl(endpoints.releases, QStringLiteral("/ws/2/release/"));
    const QString lucene2 =
        QStringLiteral("release:%1 AND artist:%2").arg(lucene(q.album), lucene(coverArtist(q)));
    url.setQuery(queryString({{QStringLiteral("query"), lucene2},
                              {QStringLiteral("fmt"), QStringLiteral("json")},
                              {QStringLiteral("limit"), QStringLiteral("10")}}));
    return url;
}

QUrl coverUrl(const Endpoints& endpoints, const QString& releaseId) {
    if (!isReleaseId(releaseId)) {
        return {};
    }
    return endpointUrl(endpoints.covers, QStringLiteral("/release/%1/front-500").arg(releaseId));
}

QByteArray userAgent() {
    const std::string_view name = core::appName();
    const std::string_view version = core::appVersion();
    return QByteArray(name.data(), static_cast<qsizetype>(name.size())) + '/' +
           QByteArray(version.data(), static_cast<qsizetype>(version.size())) + " (" + kProjectUrl +
           ')';
}

lyrics::Lyrics lyricsFromText(const QString& text, bool synced) {
    lyrics::Lyrics out = synced ? lyrics::parseLrc(text, lyrics::Source::Online)
                                : lyrics::parsePlain(text, lyrics::Source::Online);
    if (out.isEmpty() && synced) {
        // Said to be synchronised but without usable time stamps: the words are still lyrics.
        out = lyrics::parsePlain(text, lyrics::Source::Online);
    }
    return out;
}

LyricsResult parseLyricsSearch(const QByteArray& json, const TrackQuery& rawQuery) {
    LyricsResult result;
    if (json.size() > kMaxJsonBytes) {
        result.error = QStringLiteral("answer too large");
        return result;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isArray()) {
        result.error = QStringLiteral("unexpected answer");
        return result;
    }
    const TrackQuery query = normalized(rawQuery);
    const QString title = fold(query.title);
    const QString artist = fold(query.artist);
    const QString album = fold(query.album);

    QList<Candidate> candidates;
    int seen = 0;
    for (const QJsonValue& value : doc.array()) {
        if (++seen > kMaxSearchResults) {
            break;
        }
        const QJsonObject entry = value.toObject();
        if (entry.isEmpty() || entry.value(QStringLiteral("instrumental")).toBool()) {
            continue;
        }
        const double duration = entry.value(QStringLiteral("duration")).toDouble(-1);
        const double gap =
            query.durationSec > 0 && duration > 0 ? std::abs(duration - query.durationSec) : 0;
        if (query.durationSec > 0 && duration > 0 && gap > kDurationToleranceSec) {
            continue; // another recording of the song
        }
        Candidate candidate;
        const QString synced = entry.value(QStringLiteral("syncedLyrics")).toString();
        const QString plain = entry.value(QStringLiteral("plainLyrics")).toString();
        if (!synced.trimmed().isEmpty()) {
            candidate.text = synced;
            candidate.synced = true;
        } else if (!plain.trimmed().isEmpty()) {
            candidate.text = plain;
        } else {
            continue;
        }
        candidate.sameTrack = fold(entry.value(QStringLiteral("trackName")).toString()) == title &&
                              fold(entry.value(QStringLiteral("artistName")).toString()) == artist;
        candidate.sameAlbum =
            !album.isEmpty() && fold(entry.value(QStringLiteral("albumName")).toString()) == album;
        candidate.durationGap = gap;
        candidate.order = static_cast<int>(candidates.size());
        candidates.append(candidate);
    }
    if (candidates.isEmpty()) {
        result.status = Status::NotFound;
        return result;
    }
    const auto best = std::min_element(candidates.begin(), candidates.end(),
                                       [](const Candidate& a, const Candidate& b) {
                                           if (a.sameTrack != b.sameTrack) {
                                               return a.sameTrack;
                                           }
                                           if (a.synced != b.synced) {
                                               return a.synced;
                                           }
                                           if (a.sameAlbum != b.sameAlbum) {
                                               return a.sameAlbum;
                                           }
                                           if (a.durationGap != b.durationGap) {
                                               return a.durationGap < b.durationGap;
                                           }
                                           return a.order < b.order;
                                       });
    // Only a track whose title and artist are the one asked for is taken: a search is fuzzy and
    // the lyrics of another song are worse than none.
    if (!best->sameTrack) {
        result.status = Status::NotFound;
        return result;
    }
    lyrics::Lyrics lyrics = lyricsFromText(best->text, best->synced);
    if (lyrics.isEmpty()) {
        result.status = Status::NotFound;
        return result;
    }
    result.status = Status::Ok;
    result.lyrics = std::move(lyrics);
    result.text = best->text;
    return result;
}

QStringList parseReleaseSearch(const QByteArray& json, const TrackQuery& rawQuery, int limit,
                               bool* ok) {
    if (ok != nullptr) {
        *ok = false;
    }
    if (json.size() > kMaxJsonBytes) {
        return {};
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject() ||
        !doc.object().value(QStringLiteral("releases")).isArray()) {
        return {};
    }
    if (ok != nullptr) {
        *ok = true;
    }
    const QString album = fold(normalized(rawQuery).album);

    struct Release {
        QString id;
        int score;
        int order;
    };
    QList<Release> releases;
    int seen = 0;
    for (const QJsonValue& value : doc.object().value(QStringLiteral("releases")).toArray()) {
        if (++seen > kMaxSearchResults) {
            break;
        }
        const QJsonObject entry = value.toObject();
        const QString id = entry.value(QStringLiteral("id")).toString().toLower();
        if (!isReleaseId(id) || entry.value(QStringLiteral("score")).toInt() < kMinReleaseScore ||
            fold(entry.value(QStringLiteral("title")).toString()) != album) {
            continue;
        }
        releases.append(
            {id, entry.value(QStringLiteral("score")).toInt(), static_cast<int>(releases.size())});
    }
    std::stable_sort(releases.begin(), releases.end(),
                     [](const Release& a, const Release& b) { return a.score > b.score; });
    QStringList ids;
    for (const Release& release : releases) {
        if (ids.size() >= limit) {
            break;
        }
        if (!ids.contains(release.id)) {
            ids.append(release.id);
        }
    }
    return ids;
}

} // namespace pulse::online

#pragma once

#include "online/OnlineLookup.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QStringList>

class QNetworkAccessManager;
class QNetworkReply;

Q_DECLARE_METATYPE(pulse::online::LyricsResult)
Q_DECLARE_METATYPE(pulse::online::CoverResult)

namespace pulse::online {

/// Asks the online services for the lyrics and the cover of a track. This is the only place in the
/// application that talks to the network, and it does only what it is told to: it never asks by
/// itself. Whether the user allowed it is the caller's to check (`LyricsController`,
/// `OnlineCoverController`): an application where nobody enabled the lookup never creates one, and
/// this one creates its network access object at the first request.
///
/// What leaves the machine is in `OnlineLookup.h` (`lyricsSearchUrl`, `releaseSearchUrl`,
/// `coverUrl`, `userAgent`): the track's title, artist and album as tagged, and nothing else — no
/// cookie, no identifier, no language. Every answer is bounded (`kMaxJsonBytes`,
/// `kMaxImageBytes`), every request times out (15 s), redirects only go to the same or a safer
/// scheme (never from https to http), at most 5 of them.
///
/// Asynchronous, on the thread of the object, one signal per request when it ends (never for a
/// cancelled one). MusicBrainz asks for at most one request a second: a cover search is held back
/// to respect that. Qt Core + Network, no QML.
class OnlineClient : public QObject {
    Q_OBJECT

public:
    static constexpr int kTimeoutMs = 15'000;
    /// The least time between two requests to MusicBrainz.
    static constexpr int kDefaultReleaseIntervalMs = 1'100;
    /// How many releases of the album are tried for a picture.
    static constexpr int kMaxReleasesTried = 3;

    explicit OnlineClient(Endpoints endpoints = {}, QObject* parent = nullptr);
    ~OnlineClient() override;

    /// Starts looking for the lyrics of @p query; returns the number to tell the answer by. A query
    /// that cannot be searched (see `canSearchLyrics`) is answered `Failed` at once (never by a
    /// request).
    quint64 fetchLyrics(const TrackQuery& query);
    /// The same for the cover of the album.
    quint64 fetchCover(const TrackQuery& query);
    /// Gives up on a request: its network reply is aborted and no signal comes for it. Unknown
    /// numbers are ignored.
    void cancel(quint64 id);

    /// Requests that have not ended.
    [[nodiscard]] int pending() const { return static_cast<int>(m_jobs.size()); }
    /// For the tests: the spacing of the MusicBrainz requests.
    void setReleaseIntervalMs(int ms) { m_releaseIntervalMs = ms; }
    /// For the tests: how long a request may take (`kTimeoutMs` by default).
    void setTimeoutMs(int ms) { m_timeoutMs = ms; }
    /// For the tests: how many requests were sent so far.
    [[nodiscard]] int requestsSent() const { return m_requestsSent; }

signals:
    void lyricsReady(quint64 id, const pulse::online::LyricsResult& result);
    void coverReady(quint64 id, const pulse::online::CoverResult& result);

private:
    struct Job {
        bool cover = false;
        TrackQuery query;
        QPointer<QNetworkReply> reply;
        QStringList releases; ///< cover: the candidates, best first
        int tried = 0;
    };

    quint64 begin(bool cover, const TrackQuery& query);
    QNetworkReply* get(quint64 id, const QUrl& url, qint64 maxBytes);
    void searchLyrics(quint64 id);
    void searchReleases(quint64 id);
    void fetchNextCover(quint64 id);
    void onLyricsReply(quint64 id, QNetworkReply* reply);
    void onReleasesReply(quint64 id, QNetworkReply* reply);
    void onCoverReply(quint64 id, QNetworkReply* reply);
    void finishLyrics(quint64 id, LyricsResult result);
    void finishCover(quint64 id, CoverResult result);
    /// Whether the reply is an HTTP 200; otherwise fills @p error / @p notFound.
    static bool succeeded(QNetworkReply* reply, QString* error, bool* notFound);

    Endpoints m_endpoints;
    QNetworkAccessManager* m_network = nullptr; ///< made at the first request
    QHash<quint64, Job> m_jobs;
    quint64 m_lastId = 0;
    int m_releaseIntervalMs = kDefaultReleaseIntervalMs;
    int m_timeoutMs = kTimeoutMs;
    QElapsedTimer m_clock;      ///< runs from the start
    qint64 m_nextReleaseAt = 0; ///< the first moment a request to MusicBrainz is free to go
    int m_requestsSent = 0;
};

} // namespace pulse::online

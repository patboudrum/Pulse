#pragma once

#include "lyrics/Lyrics.h"

#include <QByteArray>
#include <QList>
#include <QString>
#include <QUrl>

namespace pulse::online {

/// What is asked of the online services about a track: only what its tags say, never a path, a
/// file name or anything about the machine. Empty text = unknown.
struct TrackQuery {
    QString title;
    QString artist;
    QString album;
    QString albumArtist; ///< the cover is the album's: this one is preferred to `artist` for it
    double durationSec = 0;
};

/// The three services, by base URL (replaced in the tests by a server on this machine).
///
///   lyrics   LRCLIB (https://lrclib.net): free, no account, synchronised and plain lyrics
///   releases MusicBrainz (https://musicbrainz.org): finds the release of an album
///   covers   Cover Art Archive (https://coverartarchive.org): the front cover of a release
struct Endpoints {
    QUrl lyrics{QStringLiteral("https://lrclib.net")};
    QUrl releases{QStringLiteral("https://musicbrainz.org")};
    QUrl covers{QStringLiteral("https://coverartarchive.org")};
};

/// How a request ended. `Failed` (no network, a server error, an answer that makes no sense) is
/// worth trying again later; `NotFound` is a definite "they do not have it".
enum class Status { Ok, NotFound, Failed };

struct LyricsResult {
    Status status = Status::Failed;
    lyrics::Lyrics lyrics; ///< `source` is `Online`
    QString text;          ///< what the service sent (LRC text when `lyrics.synced`), as cached
    QString error;         ///< for `Failed`: a short, technical reason
};

struct CoverResult {
    Status status = Status::Failed;
    QByteArray image; ///< the picture as received (not yet checked: `CoverStore::addPicture`)
    QString error;
};

/// Bounds on what is taken in from a server.
inline constexpr qint64 kMaxJsonBytes = 2LL * 1024 * 1024;
inline constexpr qint64 kMaxImageBytes = 8LL * 1024 * 1024;
inline constexpr int kMaxSearchResults = 50;
inline constexpr int kMaxFieldLength = 200;
/// A track whose length differs from the candidate's by more than this is another recording.
inline constexpr double kDurationToleranceSec = 3.0;
/// The best score MusicBrainz gives a release: below this one it is not taken for the album.
inline constexpr int kMinReleaseScore = 80;

/// The query with its text trimmed, its white space collapsed and cut at `kMaxFieldLength`.
[[nodiscard]] TrackQuery normalized(const TrackQuery& query);

/// Lyrics are asked for only for a track that has a title and an artist; a cover only for one that
/// has an album and an artist (the album artist, or else the artist).
[[nodiscard]] bool canSearchLyrics(const TrackQuery& query);
[[nodiscard]] bool canSearchCover(const TrackQuery& query);

/// The text that stands for a track / an album in the cache (case, accents and spacing set aside),
/// and the file-name-safe digest of it.
[[nodiscard]] QString lyricsKey(const TrackQuery& query);
[[nodiscard]] QString coverKey(const TrackQuery& query);
[[nodiscard]] QString digest(const QString& key);

// ---- the requests

/// `GET <lyrics>/api/search?track_name=…&artist_name=…`
[[nodiscard]] QUrl lyricsSearchUrl(const Endpoints& endpoints, const TrackQuery& query);
/// `GET <releases>/ws/2/release/?query=release:"…" AND artist:"…"&fmt=json&limit=10`
[[nodiscard]] QUrl releaseSearchUrl(const Endpoints& endpoints, const TrackQuery& query);
/// `GET <covers>/release/<mbid>/front-500` (redirects to the picture). Empty for an id that is not
/// a MusicBrainz id.
[[nodiscard]] QUrl coverUrl(const Endpoints& endpoints, const QString& releaseId);

/// The `User-Agent` of every request: the name and version of the application and where it lives,
/// as the services ask. Nothing about the user or the machine.
[[nodiscard]] QByteArray userAgent();

// ---- the answers

/// Picks the lyrics of the track in LRCLIB's list of matches (a JSON array): those whose length is
/// within `kDurationToleranceSec` of the track's (any, when the length is unknown), the same title
/// and artist first, synchronised ones before plain ones, then the same album, then the closest in
/// length. Instrumental pieces and entries without any text are skipped. `NotFound` when nothing
/// fits; `Failed` when the answer is not what was expected.
[[nodiscard]] LyricsResult parseLyricsSearch(const QByteArray& json, const TrackQuery& query);

/// Lyrics from the text of an earlier answer (the cache): LRC when `synced`, plain otherwise.
[[nodiscard]] lyrics::Lyrics lyricsFromText(const QString& text, bool synced);

/// The ids of the releases that are the album, best first, at most @p limit: MusicBrainz's score
/// at least `kMinReleaseScore` and the same title (case and spacing set aside). Empty when there
/// are none or the answer is not what was expected (@p ok tells which).
[[nodiscard]] QStringList parseReleaseSearch(const QByteArray& json, const TrackQuery& query,
                                             int limit, bool* ok = nullptr);

} // namespace pulse::online

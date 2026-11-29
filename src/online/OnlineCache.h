#pragma once

#include "online/OnlineLookup.h"

#include <QDateTime>
#include <QString>

namespace pulse::online {

/// What the online services answered, kept on disk so that a track is asked about once: asking
/// again at every play would be a request per play, for nothing. One small JSON file per track
/// (lyrics) or album (cover): `lyrics-<digest>.json`, `cover-<digest>.json`.
///
/// A found answer is kept for good; "they do not have it" is kept for a while (the services gain
/// entries) and then asked again. A failure (no network…) is never kept. The cover pictures
/// themselves are not here: they are thumbnails in the cover store, named by the entry.
///
/// Nothing in the cache is precious: delete it and the answers are asked for again. Reads never
/// throw whatever the files contain; a file that is damaged, of another version or too large counts
/// as absent. Thread-safe by being stateless (files are replaced atomically). Qt Core only.
class OnlineCache {
public:
    static constexpr qint64 kLyricsNotFoundTtlSec = 7LL * 24 * 3600;
    static constexpr qint64 kCoverNotFoundTtlSec = 30LL * 24 * 3600;
    static constexpr qint64 kDefaultMaxBytes = 8LL * 1024 * 1024;
    static constexpr qint64 kMaxEntryBytes = 2LL * 1024 * 1024;

    enum class State {
        Miss,     ///< nothing known: ask the service
        Found,    ///< the answer is here
        NotFound, ///< the service was asked not long ago and had nothing
    };

    struct LyricsEntry {
        State state = State::Miss;
        lyrics::Lyrics lyrics; ///< when `Found`
    };
    struct CoverEntry {
        State state = State::Miss;
        QString thumb; ///< when `Found`: the thumbnail's file name in the cover store
    };

    explicit OnlineCache(QString directory);

    /// `~/.cache/pulse/online`, `%LOCALAPPDATA%\cache\PULSE\online`. Empty if the system names
    /// none.
    [[nodiscard]] static QString defaultDirectory();
    [[nodiscard]] QString directory() const { return m_directory; }

    [[nodiscard]] LyricsEntry lyrics(const TrackQuery& query,
                                     qint64 nowSec = QDateTime::currentSecsSinceEpoch()) const;
    /// Remembers an `Ok` or `NotFound` answer; anything else is not kept.
    void storeLyrics(const TrackQuery& query, const LyricsResult& result,
                     qint64 nowSec = QDateTime::currentSecsSinceEpoch()) const;

    [[nodiscard]] CoverEntry cover(const TrackQuery& query,
                                   qint64 nowSec = QDateTime::currentSecsSinceEpoch()) const;
    /// Remembers the thumbnail of the album's cover, or (empty @p thumb) that it has none.
    void storeCover(const TrackQuery& query, const QString& thumb,
                    qint64 nowSec = QDateTime::currentSecsSinceEpoch()) const;

    /// Deletes the oldest entries until the directory holds at most @p maxBytes. Returns how many
    /// were deleted.
    int trim(qint64 maxBytes = kDefaultMaxBytes) const;

private:
    [[nodiscard]] QString lyricsFile(const TrackQuery& query) const;
    [[nodiscard]] QString coverFile(const TrackQuery& query) const;

    QString m_directory;
};

} // namespace pulse::online

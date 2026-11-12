#pragma once

#include <QSqlDatabase>
#include <QString>

#include <optional>

namespace pulse::library {

/// Decides when a track *has been played*, from what the player reports. Pure logic (no Qt event
/// loop, no database): the caller tells it what happens and how much time went by while playing.
///
/// A track counts as played once it has been *listened to* for half its length, but never more than
/// four minutes (the rule scrobblers use), or for 30 seconds when its length is unknown. Time is
/// the time spent playing, not the position: a seek to the end does not count, a pause does not
/// count, skipping through a list does not count. A track counts **once** per time it is loaded:
/// repeating one track counts it again each round, since the player loads it again.
class PlayTracker {
public:
    static constexpr qint64 kMaxListenMs = 4 * 60 * 1000;
    static constexpr qint64 kUnknownLengthListenMs = 30 * 1000;

    /// How long a track of @p durationMs (0 = unknown) must be listened to before it counts.
    [[nodiscard]] static qint64 thresholdMs(qint64 durationMs);

    /// A track was loaded (or none: an empty @p path): the count starts again from zero.
    void trackLoaded(const QString& path, qint64 durationMs);
    /// Audio is flowing (true) or not (paused, stopped).
    void setPlaying(bool playing) { m_playing = playing; }
    [[nodiscard]] bool playing() const { return m_playing; }

    /// @p ms went by. While playing, they are listening time; returns the track's path the moment
    /// the threshold is crossed (once), nothing otherwise.
    [[nodiscard]] std::optional<QString> advance(qint64 ms);

    [[nodiscard]] qint64 listenedMs() const { return m_listenedMs; }

private:
    QString m_path;
    qint64 m_thresholdMs = 0;
    qint64 m_listenedMs = 0;
    bool m_playing = false;
    bool m_counted = true; ///< nothing loaded: nothing to count
};

/// Records one play of the track stored under @p path: bumps `play_count`, sets `last_played_at`
/// and adds a row to `play_history`, in one transaction. Returns false when the library does not
/// hold the file (it was played from outside the library) or the database refuses. Safe next to
/// the scanner (WAL, busy timeout); meant to be called from the UI thread, it is a few rows.
bool recordPlay(QSqlDatabase db, const QString& path, qint64 playedAtMs);

/// `tracks.path` as the scanner stores it: absolute and cleaned, forward slashes. Accepts a
/// `file:` URL string too (what the player may report).
[[nodiscard]] QString libraryPathOf(const QString& source);

} // namespace pulse::library

#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include <cstddef>
#include <optional>

namespace pulse::playlist {

/// The playlist file formats PULSE reads and writes.
enum class PlaylistFormat {
    M3u,  ///< `.m3u`: one path per line, `#EXTINF` lines for the title and the length
    M3u8, ///< `.m3u8`: the same, always UTF-8
    Pls,  ///< `.pls`: INI-like (`File1=`, `Title1=`, `Length1=`…)
};

/// Extensions (lower case, no dot) of the playlist files: "m3u", "m3u8", "pls".
[[nodiscard]] const QStringList& playlistExtensions();

/// The format @p path claims by its extension (case-insensitive); nullopt for anything else.
[[nodiscard]] std::optional<PlaylistFormat> formatForPath(const QString& path);

/// Whether @p path has a playlist extension.
[[nodiscard]] bool isPlaylistFile(const QString& path);

/// One line of a playlist to write.
struct PlaylistEntry {
    QString path;          ///< a local path, normally absolute
    QString title;         ///< what to show for it ("Artist – Title"); empty when unknown
    double seconds = -1.0; ///< length; negative when unknown
};

enum class IoError {
    None,
    Unreadable, ///< the file cannot be opened or read
    TooLarge,   ///< bigger than `kMaxPlaylistBytes`: not a playlist
    NotWritable ///< the file cannot be created or written
};

/// A playlist file can legitimately be long (a whole library), but not hundreds of megabytes: a
/// bigger file is refused rather than loaded, whatever its extension says.
inline constexpr std::size_t kMaxPlaylistBytes = 64U * 1024U * 1024U;
/// Entries read from one file; the rest is dropped and `ReadResult::truncated` says so.
inline constexpr qsizetype kMaxPlaylistEntries = 200000;

struct ReadResult {
    /// Local paths in playlist order: relative entries resolved against the playlist's folder,
    /// `file:` URLs turned into paths. *Not* checked for existence — a list kept on a disk that is
    /// not mounted must survive being read (the caller decides what to do with missing files).
    QStringList files;
    int ignored = 0;        ///< entries that are not local files (streams) or are unusable
    bool truncated = false; ///< `kMaxPlaylistEntries` was reached
    IoError error = IoError::None;
};

/// Reads the playlist at @p path (format by extension; an unknown extension is read as M3U).
/// Text is taken as UTF-8 (BOM allowed) and, when it is not valid UTF-8, as Latin-1 — what old
/// `.m3u` files written by Windows players are.
[[nodiscard]] ReadResult readPlaylist(const QString& path);

/// Parses playlist text. @p baseDir is the folder relative entries are resolved against.
/// (`readPlaylist` without the file; exposed for tests.)
[[nodiscard]] ReadResult parsePlaylist(const QByteArray& data, PlaylistFormat format,
                                       const QString& baseDir);

struct WriteResult {
    IoError error = IoError::None;
    int omitted = 0; ///< entries left out because their path cannot be written on one line
    [[nodiscard]] bool ok() const { return error == IoError::None; }
};

/// Writes @p entries to @p path as UTF-8, in the format its extension names (M3U8 for any other).
/// A track inside the playlist's own folder is written relative to it (so that an album folder
/// with its `.m3u8` can be moved); any other is written as an absolute path. The file is replaced
/// atomically: a failure leaves the old one untouched.
[[nodiscard]] WriteResult writePlaylist(const QString& path, const QList<PlaylistEntry>& entries);

/// The bytes `writePlaylist` would write (exposed for tests).
[[nodiscard]] QByteArray serializePlaylist(const QList<PlaylistEntry>& entries,
                                           PlaylistFormat format, const QString& baseDir,
                                           int* omitted = nullptr);

} // namespace pulse::playlist

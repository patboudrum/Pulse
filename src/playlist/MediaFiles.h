#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>

namespace pulse::playlist {

/// File-name extensions (lower case, no dot) of the audio files PULSE offers to open: what FFmpeg
/// decodes among the common formats. Used to pick the audio out of a folder and out of a drop; a
/// file the user names explicitly may have any extension (the decoder decides).
[[nodiscard]] const QStringList& audioExtensions();

/// Whether @p path has one of the `audioExtensions()` (case-insensitive).
[[nodiscard]] bool hasAudioExtension(const QString& path);

/// Limits of a folder scan, so that a mistaken drop of `/` or of a whole disk cannot run away.
struct ScanLimits {
    int maxFiles = 20000; ///< stop collecting after this many files
    int maxDepth = 32;    ///< folders nested deeper than this are not entered
};

struct ExpandResult {
    QStringList files; ///< absolute paths, in playing order
    int ignored = 0; ///< entries that were not local paths, did not exist, or (filtered) not audio
    bool truncated = false; ///< `maxFiles` was reached: there were more files than were collected
    /// Entries of the playlist files among the paths that could not be queued: missing files,
    /// streams, folders, other playlists, or a playlist file that cannot be read at all.
    int skippedInPlaylists = 0;
};

/// Turns @p paths into the files to queue, keeping their order:
///  - a file stays as it is (see @p audioOnly);
///  - a folder is replaced by the audio files it holds and, below it, by those of its sub-folders:
///    first the files of a folder, then its sub-folders one after the other, each in natural order
///    ("track 2" before "track 10", case-insensitive); hidden entries are skipped; a sub-folder
///    reached twice through links is entered once;
///  - a playlist file (`.m3u`, `.m3u8`, `.pls`) is replaced by the existing files it lists, in its
///    order, whatever @p audioOnly says (the list is the user's explicit choice); the entries it
///    cannot give are counted in `skippedInPlaylists`. A playlist listed by a playlist is not
///    followed;
///  - anything else (missing, a device, an empty string) is counted as ignored.
/// With @p audioOnly an explicit file is kept only if it has an audio extension (for drops, which
/// often carry covers, text files…); without it the user's explicit choice is respected.
[[nodiscard]] ExpandResult expandPaths(const QStringList& paths, bool audioOnly,
                                       const ScanLimits& limits = {});

/// Command-line arguments as local file URLs: relative paths are resolved against @p workingDir,
/// `file:` URLs are taken as they are, other schemes (which the player cannot open) are dropped.
[[nodiscard]] QList<QUrl> urlsFromArguments(const QStringList& arguments,
                                            const QString& workingDir);

} // namespace pulse::playlist

#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QImage>
#include <QMutex>
#include <QString>

namespace pulse::cover {

/// Finds the cover of an audio file and keeps a disk cache of its thumbnail.
///
/// Where a cover comes from, in this order:
///   1. the picture inside the file's tags (the one typed "Front Cover", else the first);
///   2. an image next to the file: `cover`, `folder`, `front`, `album` or `albumart` (any case) as
///      `.jpg`, `.jpeg`, `.png`, `.webp` or `.bmp`.
/// A picture that cannot be decoded, or that is absurd (see the limits in the .cpp), counts as
/// none.
///
/// The thumbnail is at most `kThumbnailSize` on its longest side (never enlarged), stored as
/// `<directory>/<sha-256 of the source picture>.jpg` (`.png` when it has transparency): the tracks
/// of an album that carry the same picture share one file. A small index (`index.bin`) remembers,
/// for each file already looked at, what was found, so that the tags are not read again: an audio
/// file is looked at again when its size or date changes; a folder's image when the folder's date
/// or the image changes. Nothing in the cache is precious: it can be deleted at any time and is
/// rebuilt as covers are asked for.
///
/// Thread-safe: `thumbnailFile` / `thumbnail` may be called from several threads at once (the work
/// is done outside the lock; two threads asking for the same new cover may both do it, with the
/// same result). Qt Core + Gui, no QML.
class CoverStore {
public:
    /// Longest side of a thumbnail, in pixels.
    static constexpr int kThumbnailSize = 320;
    /// What `trim()` keeps by default.
    static constexpr qint64 kDefaultMaxCacheBytes = 256LL * 1024 * 1024;

    /// @param directory where the thumbnails and the index live (created when the first one is
    /// written).
    explicit CoverStore(QString directory);
    /// Writes the index if it changed.
    ~CoverStore();

    CoverStore(const CoverStore&) = delete;
    CoverStore& operator=(const CoverStore&) = delete;

    /// The cache directory of the application: `~/.cache/pulse/covers`,
    /// `%LOCALAPPDATA%\cache\PULSE\covers`. Empty if the system names none.
    [[nodiscard]] static QString defaultDirectory();

    [[nodiscard]] QString directory() const { return m_directory; }

    /// The thumbnail file of the cover of the audio file @p audioPath (absolute path), made now if
    /// it is not in the cache yet. Empty when the file has no usable cover, does not exist or is
    /// not a file.
    [[nodiscard]] QString thumbnailFile(const QString& audioPath);

    /// The thumbnail itself; a null image when there is no cover.
    [[nodiscard]] QImage thumbnail(const QString& audioPath);

    /// Stores @p bytes (a picture as received) as a thumbnail, like the covers of the tracks, and
    /// returns its file name in `directory()`; empty when it is not a usable picture. For a cover
    /// that does not come from the track's files (fetched online, phase 9.3).
    [[nodiscard]] QString addPicture(const QByteArray& bytes);
    /// The path of the thumbnail file called @p name (as `addPicture` returned it), or empty if
    /// there is no such file in the cache (it may have been trimmed).
    [[nodiscard]] QString pathOfThumbnail(const QString& name) const;

    /// Writes the index if it changed since it was last written.
    void flush();
    /// `flush()`, unless the index was written less than @p minIntervalMs ago: cheap to call after
    /// every request.
    void flushIfDue(int minIntervalMs = 10'000);

    /// Deletes the oldest thumbnails until the directory holds at most @p maxBytes. Returns how
    /// many were deleted. The index is not touched: an entry whose thumbnail is gone is rebuilt
    /// when asked for.
    int trim(qint64 maxBytes = kDefaultMaxCacheBytes);

private:
    struct TrackEntry {
        qint64 size = 0;
        qint64 mtimeMs = 0;
        QString thumb; ///< file name in `m_directory`; empty: the file has no picture of its own
    };
    struct FolderEntry {
        qint64 dirMtimeMs = 0;
        QString srcPath; ///< the image the thumbnail was made from; empty: the folder has none
        qint64 srcSize = 0;
        qint64 srcMtimeMs = 0;
        QString thumb;
    };

    [[nodiscard]] QString embeddedThumbnail(const QString& key, const QString& nativePath,
                                            qint64 size, qint64 mtimeMs);
    [[nodiscard]] QString folderThumbnail(const QString& dirPath);
    /// Decodes @p bytes and stores the thumbnail; returns its file name, empty if the picture is
    /// unusable.
    [[nodiscard]] QString storeThumbnail(const QByteArray& bytes);
    [[nodiscard]] bool thumbExists(const QString& name) const;
    [[nodiscard]] QString thumbPath(const QString& name) const;
    void load();

    QString m_directory;
    QMutex m_mutex; ///< guards the two maps and `m_dirty`
    QHash<QString, TrackEntry> m_tracks;
    QHash<QString, FolderEntry> m_folders;
    bool m_dirty = false;
    QMutex m_flushMutex; ///< one writer of the index at a time
    QElapsedTimer m_sinceFlush;
};

} // namespace pulse::cover

#pragma once

#include <QSqlDatabase>
#include <QString>
#include <QStringList>

#include <functional>

namespace pulse::library {

/// What a scan of one folder did (also the progress snapshot while it runs).
struct ScanSummary {
    qint64 folderId = 0; ///< its row in `folders`
    QString folder;      ///< the watched root that was scanned
    int seen = 0;        ///< audio files found under it
    int added = 0;       ///< new rows
    int updated = 0;     ///< rows whose file changed (size or modification time) and were re-read
    int unchanged = 0;   ///< rows whose file is as it was: not re-read
    int unreadable =
        0;            ///< audio files whose tags could not be read (damaged, wrong format): skipped
    int missing = 0;  ///< rows flagged `missing` because their file is gone
    int restored = 0; ///< rows whose `missing` flag was cleared because the file is back
    int adopted = 0;  ///< new files that took over the history of a missing row (moved / renamed)
    bool cancelled = false; ///< stopped before the end: nothing was flagged missing
    QString error; ///< not empty when the scan could not run (folder unreadable, database error)
    qint64 elapsedMs = 0;
    /// Every folder the scan walked (the root first), as it reached them: what a watcher has to
    /// watch to hear of a file appearing or leaving. Set only when the scan ran to the end (a
    /// stopped scan has not seen them all), never in the progress snapshots.
    QStringList directories;

    /// Whether any row of `tracks` was written.
    [[nodiscard]] bool changedLibrary() const {
        return added > 0 || updated > 0 || missing > 0 || restored > 0 || adopted > 0;
    }
};

/// Called while the scan runs, with the counts so far (about every 100 ms, and at the end).
using ScanProgressFn = std::function<void(const ScanSummary&)>;
/// Polled between files; returning true stops the scan at once (what was read is kept).
using ScanCancelFn = std::function<bool()>;

/// Scans @p root (the path of a watched folder, row @p folderId of `folders`) incrementally and
/// brings the `tracks` of that folder in line with the disk:
///  - a file that is not in the database is read and added (`added_at` = now);
///  - a file whose size and modification time differ from the row is read again and its row
///    updated in place (`id`, `added_at`, play count and history are kept);
///  - a file that matches its row is not read at all (the point of an incremental scan);
///  - a row whose file is gone is flagged `missing` — not deleted, so that its history survives a
///    disk that is merely unplugged — and the flag is cleared if the file comes back. Nothing is
///    flagged when the scan is cancelled or when @p root itself cannot be read (an unplugged disk
///    must not make the whole folder "missing");
///  - when the scan saw files come or go, a new file that is evidently a missing one moved or
///    renamed takes over its history (`adoptMovedFiles`).
/// Hidden files and folders are skipped. Sub-folders reached through links are followed, each real
/// folder once. Unknown tags are stored as `''` / `0` (never NULL).
///
/// Synchronous: run it from the thread that owns @p db (`LibraryScanner` does it in a worker).
/// Rows are written in short transactions so that a UI connection can read meanwhile (WAL).
/// `last_scan_at` of the folder is set when the scan ran to the end.
[[nodiscard]] ScanSummary scanFolder(QSqlDatabase db, qint64 folderId, const QString& root,
                                     const ScanCancelFn& cancelled = {},
                                     const ScanProgressFn& progress = {});

} // namespace pulse::library

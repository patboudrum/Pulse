#pragma once

#include "library/FolderScan.h"
#include "library/LibraryFolders.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QThread>

#include <functional>
#include <memory>

namespace pulse::library {

/// Scans the watched folders in a background thread so that the UI never waits for the disk.
///
/// The object lives in the UI thread and is used from it; the work happens in a private worker
/// thread (low priority, so that playback is never starved) with its own `LibraryDatabase`
/// connection on the same file (WAL: the UI can read while the scanner writes). Requests are
/// queued and run one after the other, in order. Results come back as signals, in the UI thread.
///
/// The database is opened by the worker at the first request; if that fails (`unavailable()`),
/// every request is dropped with that same signal.
class LibraryScanner : public QObject {
    Q_OBJECT

public:
    explicit LibraryScanner(const QString& databasePath, QObject* parent = nullptr);
    /// Cancels what runs, waits for the worker to stop and closes its connection.
    ~LibraryScanner() override;

    /// Whether a request is queued or running.
    [[nodiscard]] bool isScanning() const;

public slots:
    /// Starts watching @p path (see `addWatchedFolder` for what overlapping folders do) and scans
    /// it. Asking again for a folder that is already watched rescans it.
    void addFolder(const QString& path);
    /// Stops watching folder @p id and deletes its tracks.
    void removeFolder(qint64 id);
    /// Deletes the tracks of @p paths that are flagged missing (see `forgetMissingTracks`); the
    /// answer is `missingForgotten`. Like a removal, a decision of the user that `cancel()` leaves
    /// alone.
    void forgetMissing(const QStringList& paths);
    /// Incremental scan of folder @p id.
    void rescanFolder(qint64 id);
    /// Incremental scan of every watched folder.
    void rescanAll();
    /// Stops the running scan (what it already read is kept) and drops the queued ones. Requests
    /// made after this call are not affected.
    void cancel();

signals:
    /// The queue went from empty to busy / back to empty.
    void started();
    void finished();
    /// About ten times a second while a folder is scanned (counts so far).
    void progress(const pulse::library::ScanSummary& summary);
    /// One folder is done (or stopped, or failed: see `summary.cancelled` / `summary.error`).
    void folderScanned(const pulse::library::ScanSummary& summary);
    /// The answer to `addFolder()` (before its scan starts).
    void folderAdded(const pulse::library::AddFolderResult& result);
    void folderRemoved(qint64 id, bool ok);
    /// The answer to `forgetMissing()`: how many rows were deleted (-1: the database refused).
    void missingForgotten(int count);
    /// Rows of `tracks` were written or removed: views should reload.
    void libraryChanged();
    /// The database could not be opened: the library is not available.
    void unavailable(const QString& message);

private:
    class Worker;
    struct State;
    void post(std::function<void(Worker&, quint64)> job, bool cancellable = true);

    std::shared_ptr<State> m_state;
    QThread m_thread;
    Worker* m_worker = nullptr;
};

} // namespace pulse::library

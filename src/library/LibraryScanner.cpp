#include "library/LibraryScanner.h"

#include "library/LibraryDatabase.h"
#include "library/LibraryMissing.h"

#include <QMetaObject>

#include <atomic>
#include <functional>

namespace pulse::library {

/// State shared by the UI side and the worker. `epoch` is bumped by `cancel()`: a request carries
/// the epoch it was made in and is void once the epoch has moved on, whether it is running or
/// still queued. `jobs` counts the requests not yet finished.
struct LibraryScanner::State {
    std::atomic<quint64> epoch{0};
    std::atomic<int> jobs{0};
};

class LibraryScanner::Worker : public QObject {
    Q_OBJECT

public:
    Worker(std::shared_ptr<State> state, QString databasePath)
        : m_state(std::move(state)), m_databasePath(std::move(databasePath)) {}

    /// Runs one request in the worker thread, with the bookkeeping around it.
    void run(const std::function<void(Worker&, quint64)>& job, quint64 epoch, bool cancellable) {
        if (!m_busy) {
            m_busy = true;
            emit started();
        }
        if (!(cancellable && cancelled(epoch)) && ensureOpen()) {
            job(*this, epoch);
        }
        if (--m_state->jobs == 0) {
            m_busy = false;
            emit finished();
        }
    }

    /// Closes the connection: it must happen in this thread.
    void shutdown() { m_db.close(); }

    [[nodiscard]] bool cancelled(quint64 epoch) const { return m_state->epoch.load() != epoch; }

    void addFolder(const QString& path, quint64 epoch) {
        const AddFolderResult result = addWatchedFolder(m_db.database(), path);
        emit folderAdded(result);
        if (result.ok()) {
            if (result.merged > 0) {
                emit libraryChanged();
            }
            scan({result.id, result.path, 0, 0}, epoch);
        }
    }

    void removeFolder(qint64 id) {
        const bool ok = removeWatchedFolder(m_db.database(), id);
        emit folderRemoved(id, ok);
        if (ok) {
            emit libraryChanged();
        }
    }

    void forgetMissing(const QStringList& paths) {
        const int removed = forgetMissingTracks(m_db.database(), paths);
        emit missingForgotten(removed);
        if (removed > 0) {
            emit libraryChanged();
        }
    }

    void rescanFolder(qint64 id, quint64 epoch) {
        for (const WatchedFolder& folder : watchedFolders(m_db.database())) {
            if (folder.id == id) {
                scan(folder, epoch);
                return;
            }
        }
    }

    void rescanAll(quint64 epoch) {
        for (const WatchedFolder& folder : watchedFolders(m_db.database())) {
            if (cancelled(epoch)) {
                return;
            }
            scan(folder, epoch);
        }
    }

signals:
    void started();
    void finished();
    void progress(const pulse::library::ScanSummary& summary);
    void folderScanned(const pulse::library::ScanSummary& summary);
    void folderAdded(const pulse::library::AddFolderResult& result);
    void folderRemoved(qint64 id, bool ok);
    void missingForgotten(int count);
    void libraryChanged();
    void unavailable(const QString& message);

private:
    bool ensureOpen() {
        if (m_db.isOpen()) {
            return true;
        }
        // A failed opening is not retried: the same message is given for every request.
        if (m_openFailed || !m_db.open(m_databasePath)) {
            m_openFailed = true;
            emit unavailable(m_db.errorString());
            return false;
        }
        return true;
    }

    void scan(const WatchedFolder& folder, quint64 epoch) {
        const ScanSummary summary = scanFolder(
            m_db.database(), folder.id, folder.path, [this, epoch] { return cancelled(epoch); },
            [this](const ScanSummary& partial) { emit progress(partial); });
        emit folderScanned(summary);
        if (summary.changedLibrary()) {
            emit libraryChanged();
        }
    }

    std::shared_ptr<State> m_state;
    QString m_databasePath;
    LibraryDatabase m_db;
    bool m_busy = false;
    bool m_openFailed = false;
};

LibraryScanner::LibraryScanner(const QString& databasePath, QObject* parent)
    : QObject(parent), m_state(std::make_shared<State>()) {
    qRegisterMetaType<pulse::library::ScanSummary>();
    qRegisterMetaType<pulse::library::AddFolderResult>();

    m_worker = new Worker(m_state, databasePath);
    m_worker->moveToThread(&m_thread);
    // Worker signals are queued to this (UI-thread) object automatically.
    connect(m_worker, &Worker::started, this, &LibraryScanner::started);
    connect(m_worker, &Worker::finished, this, &LibraryScanner::finished);
    connect(m_worker, &Worker::progress, this, &LibraryScanner::progress);
    connect(m_worker, &Worker::folderScanned, this, &LibraryScanner::folderScanned);
    connect(m_worker, &Worker::folderAdded, this, &LibraryScanner::folderAdded);
    connect(m_worker, &Worker::folderRemoved, this, &LibraryScanner::folderRemoved);
    connect(m_worker, &Worker::missingForgotten, this, &LibraryScanner::missingForgotten);
    connect(m_worker, &Worker::libraryChanged, this, &LibraryScanner::libraryChanged);
    connect(m_worker, &Worker::unavailable, this, &LibraryScanner::unavailable);
    m_thread.setObjectName(QStringLiteral("pulse-library-scanner"));
    m_thread.start(QThread::LowPriority);
}

LibraryScanner::~LibraryScanner() {
    cancel();
    // Waits for the running request to notice the cancellation, then closes the connection in the
    // thread that opened it.
    QMetaObject::invokeMethod(
        m_worker, [worker = m_worker] { worker->shutdown(); }, Qt::BlockingQueuedConnection);
    m_thread.quit();
    m_thread.wait();
    delete m_worker;
}

bool LibraryScanner::isScanning() const {
    return m_state->jobs.load() > 0;
}

void LibraryScanner::post(std::function<void(Worker&, quint64)> job, bool cancellable) {
    const quint64 epoch = m_state->epoch.load();
    ++m_state->jobs;
    QMetaObject::invokeMethod(
        m_worker,
        [worker = m_worker, job = std::move(job), epoch, cancellable] {
            worker->run(job, epoch, cancellable);
        },
        Qt::QueuedConnection);
}

void LibraryScanner::addFolder(const QString& path) {
    post([path](Worker& worker, quint64 epoch) { worker.addFolder(path, epoch); });
}

void LibraryScanner::removeFolder(qint64 id) {
    // Removing a folder is a decision of the user, not part of a scan: `cancel()` does not drop it.
    post([id](Worker& worker, quint64) { worker.removeFolder(id); }, false);
}

void LibraryScanner::forgetMissing(const QStringList& paths) {
    post([paths](Worker& worker, quint64) { worker.forgetMissing(paths); }, false);
}

void LibraryScanner::rescanFolder(qint64 id) {
    post([id](Worker& worker, quint64 epoch) { worker.rescanFolder(id, epoch); });
}

void LibraryScanner::rescanAll() {
    post([](Worker& worker, quint64 epoch) { worker.rescanAll(epoch); });
}

void LibraryScanner::cancel() {
    ++m_state->epoch;
}

} // namespace pulse::library

#include "LibraryScanner.moc"

#pragma once

#include <QElapsedTimer>
#include <QFileSystemWatcher>
#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>

namespace pulse::library {

/// Tells when something happened in a watched folder, so that the library can scan it again.
///
/// It watches the *directories* a scan walked (`ScanSummary::directories`; the operating system
/// reports a file created, deleted or moved in a directory, not the tags changing inside a file)
/// and says `folderChanged(id)` once the folder has been quiet for `quietMs` — a file being copied
/// in raises many events and must be whole before it is read — or, if events never stop, at the
/// latest `maxWaitMs` after the first one. The owner answers with a scan, which ends with a new
/// `setDirectories` (a new sub-folder is watched from the scan that found it on).
///
/// Lives in, and is used from, one thread (the UI thread: `QFileSystemWatcher` needs an event
/// loop). The operating system limits the directories a user may watch
/// (`fs.inotify.max_user_watches` on Linux): when some cannot be watched `limited()` is true and
/// those folders are only noticed by the next scan the user or the application asks for.
class FolderWatcher : public QObject {
    Q_OBJECT

public:
    explicit FolderWatcher(QObject* parent = nullptr);

    /// Watching is on (the default). Off: nothing is watched and nothing is said; on again: the
    /// directories are watched again, but what happened meanwhile is not known (the owner scans).
    void setEnabled(bool enabled);
    [[nodiscard]] bool enabled() const { return m_enabled; }

    /// The directories to watch for watched folder @p folderId, replacing what it had.
    void setDirectories(qint64 folderId, const QStringList& directories);
    /// Forgets every folder that is not in @p folderIds (it was removed).
    void retainFolders(const QList<qint64>& folderIds);

    /// How many directories the operating system is watching now.
    [[nodiscard]] int watchedCount() const;
    /// Some directory could not be watched (the system's limit, a permission).
    [[nodiscard]] bool limited() const { return m_limited; }

    /// Quiet time before a folder is reported, and the longest wait under a steady stream of
    /// events.
    void setTiming(int quietMs, int maxWaitMs);
    static constexpr int defaultQuietMs = 2000;
    static constexpr int defaultMaxWaitMs = 30000;

signals:
    /// Something was created, deleted or moved in folder @p folderId and it has been quiet since.
    void folderChanged(qint64 folderId);
    void limitedChanged();

private:
    struct Dirty {
        QElapsedTimer sinceFirst;
        QElapsedTimer sinceLast;
    };

    void watch(const QStringList& directories);
    void unwatch(const QStringList& directories);
    void onDirectoryChanged(const QString& path);
    void tick();
    void setLimited(bool limited);
    [[nodiscard]] bool watchedByAnother(const QString& dir, qint64 folderId) const;

    QFileSystemWatcher m_fs;
    QHash<qint64, QStringList> m_directories; ///< what each folder asked to be watched
    QSet<QString> m_unwatchable;              ///< directories the system refused
    QHash<qint64, Dirty> m_dirty;
    QTimer m_timer;
    bool m_enabled = true;
    bool m_limited = false;
    int m_quietMs = defaultQuietMs;
    int m_maxWaitMs = defaultMaxWaitMs;
};

} // namespace pulse::library

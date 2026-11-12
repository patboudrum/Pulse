#include "library/FolderWatcher.h"

#include <QFileInfo>

#include <algorithm>

namespace pulse::library {

namespace {
/// How often the folders that have seen events are checked for having gone quiet.
constexpr int kTickMs = 100;
} // namespace

FolderWatcher::FolderWatcher(QObject* parent) : QObject(parent) {
    connect(&m_fs, &QFileSystemWatcher::directoryChanged, this, &FolderWatcher::onDirectoryChanged);
    m_timer.setInterval(kTickMs);
    connect(&m_timer, &QTimer::timeout, this, &FolderWatcher::tick);
}

void FolderWatcher::setTiming(int quietMs, int maxWaitMs) {
    m_quietMs = std::max(0, quietMs);
    m_maxWaitMs = std::max(m_quietMs, maxWaitMs);
}

void FolderWatcher::setEnabled(bool enabled) {
    if (enabled == m_enabled) {
        return;
    }
    m_enabled = enabled;
    QStringList all;
    for (const QStringList& dirs : std::as_const(m_directories)) {
        all.append(dirs);
    }
    if (enabled) {
        watch(all);
    } else {
        unwatch(all);
        m_dirty.clear();
        m_timer.stop();
        m_unwatchable.clear();
        setLimited(false);
    }
}

bool FolderWatcher::watchedByAnother(const QString& dir, qint64 folderId) const {
    for (auto it = m_directories.cbegin(); it != m_directories.cend(); ++it) {
        if (it.key() != folderId && it.value().contains(dir)) {
            return true;
        }
    }
    return false;
}

void FolderWatcher::setDirectories(qint64 folderId, const QStringList& directories) {
    const QStringList previous = m_directories.value(folderId);
    m_directories.insert(folderId, directories);
    if (!m_enabled) {
        return;
    }
    const QSet<QString> now(directories.begin(), directories.end());
    QStringList gone;
    for (const QString& dir : previous) {
        if (!now.contains(dir) && !watchedByAnother(dir, folderId)) {
            gone.append(dir);
        }
    }
    unwatch(gone);
    watch(directories); // those already watched are ignored by the system
}

void FolderWatcher::retainFolders(const QList<qint64>& folderIds) {
    const QSet<qint64> keep(folderIds.begin(), folderIds.end());
    const QList<qint64> known = m_directories.keys();
    for (const qint64 id : known) {
        if (!keep.contains(id)) {
            const QStringList dirs = m_directories.take(id);
            m_dirty.remove(id);
            if (m_enabled) {
                QStringList gone;
                for (const QString& dir : dirs) {
                    if (!watchedByAnother(dir, id)) {
                        gone.append(dir);
                    }
                }
                unwatch(gone);
            }
        }
    }
}

int FolderWatcher::watchedCount() const {
    return static_cast<int>(m_fs.directories().size());
}

void FolderWatcher::watch(const QStringList& directories) {
    if (directories.isEmpty()) {
        return;
    }
    // The engine reports a directory it already watches as one it could not watch: leave those out.
    const QStringList current = m_fs.directories();
    const QSet<QString> already(current.begin(), current.end());
    QStringList wanted;
    for (const QString& dir : directories) {
        if (!already.contains(dir)) {
            wanted.append(dir);
        }
    }
    const QStringList failed = wanted.isEmpty() ? QStringList() : m_fs.addPaths(wanted);
    for (const QString& dir : failed) {
        // A directory that is gone is not a limit; one that exists but cannot be watched is.
        if (QFileInfo(dir).isDir()) {
            m_unwatchable.insert(dir);
        }
    }
    for (const QString& dir : wanted) {
        if (!failed.contains(dir)) {
            m_unwatchable.remove(dir);
        }
    }
    setLimited(!m_unwatchable.isEmpty());
}

void FolderWatcher::unwatch(const QStringList& directories) {
    if (directories.isEmpty()) {
        return;
    }
    m_fs.removePaths(directories);
    for (const QString& dir : directories) {
        m_unwatchable.remove(dir);
    }
    setLimited(!m_unwatchable.isEmpty());
}

void FolderWatcher::setLimited(bool limited) {
    if (limited != m_limited) {
        m_limited = limited;
        emit limitedChanged();
    }
}

void FolderWatcher::onDirectoryChanged(const QString& path) {
    for (auto it = m_directories.cbegin(); it != m_directories.cend(); ++it) {
        if (!it.value().contains(path)) {
            continue;
        }
        Dirty& dirty = m_dirty[it.key()];
        if (!dirty.sinceFirst.isValid()) {
            dirty.sinceFirst.start();
        }
        dirty.sinceLast.start();
    }
    if (!m_dirty.isEmpty() && !m_timer.isActive()) {
        m_timer.start();
    }
}

void FolderWatcher::tick() {
    QList<qint64> due;
    for (auto it = m_dirty.cbegin(); it != m_dirty.cend(); ++it) {
        if (it->sinceLast.elapsed() >= m_quietMs || it->sinceFirst.elapsed() >= m_maxWaitMs) {
            due.append(it.key());
        }
    }
    for (const qint64 id : due) {
        m_dirty.remove(id);
    }
    if (m_dirty.isEmpty()) {
        m_timer.stop();
    }
    for (const qint64 id : due) {
        emit folderChanged(id);
    }
}

} // namespace pulse::library

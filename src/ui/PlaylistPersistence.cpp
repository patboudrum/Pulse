#include "ui/PlaylistPersistence.h"

#include "playlist/PlaylistFile.h"
#include "ui/PlayerController.h"

#include <QDebug>
#include <QDir>
#include <QFileInfo>

namespace pulse::ui {

namespace {

/// A burst of edits (removing a hundred rows, a drag) is one write.
constexpr int kWriteDelayMs = 800;

} // namespace

PlaylistPersistence::PlaylistPersistence(PlayerController& player, QString filePath,
                                         QObject* parent)
    : QObject(parent), m_player(player), m_filePath(std::move(filePath)) {
    m_timer.setSingleShot(true);
    m_timer.setInterval(kWriteDelayMs);
    connect(&m_timer, &QTimer::timeout, this, &PlaylistPersistence::flush);
}

PlaylistPersistence::~PlaylistPersistence() {
    flush();
}

void PlaylistPersistence::restore() {
    if (QFileInfo::exists(m_filePath)) {
        const playlist::ReadResult saved = playlist::readPlaylist(m_filePath);
        if (saved.error != playlist::IoError::None) {
            qWarning() << "Playlist: cannot read" << m_filePath;
        } else {
            m_player.restoreTracks(saved.files);
        }
    }
    // Followed only now: restoring is not a change.
    connect(&m_player, &PlayerController::tracksReset, this, &PlaylistPersistence::changed,
            Qt::UniqueConnection);
    connect(&m_player, &PlayerController::tracksInserted, this, &PlaylistPersistence::changed,
            Qt::UniqueConnection);
    connect(&m_player, &PlayerController::tracksRemoved, this, &PlaylistPersistence::changed,
            Qt::UniqueConnection);
    connect(&m_player, &PlayerController::tracksReordered, this, &PlaylistPersistence::changed,
            Qt::UniqueConnection);
}

void PlaylistPersistence::changed() {
    m_dirty = true;
    m_timer.start();
}

void PlaylistPersistence::flush() {
    m_timer.stop();
    if (!m_dirty) {
        return;
    }
    if (write()) {
        m_dirty = false;
        m_failureReported = false;
    } else if (!m_failureReported) {
        m_failureReported = true;
        qWarning() << "Playlist: cannot write" << m_filePath;
    }
}

bool PlaylistPersistence::write() {
    const QStringList paths = m_player.trackPaths();
    QList<playlist::PlaylistEntry> entries;
    entries.reserve(paths.size());
    for (const QString& path : paths) {
        entries.append({path, {}, -1.0}); // paths only: titles and lengths come from the tags
    }
    if (!QDir().mkpath(QFileInfo(m_filePath).absolutePath())) {
        return false;
    }
    return playlist::writePlaylist(m_filePath, entries).ok();
}

} // namespace pulse::ui

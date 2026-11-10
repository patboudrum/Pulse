#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>

namespace pulse::ui {

class PlayerController;

/// Keeps the playlist from one run to the next: puts back, at start-up, the list the user left (an
/// M3U8 file next to the preferences, so that it can be read, edited or copied like any playlist)
/// and rewrites that file shortly after every change of the list.
///
/// Only the *list* is kept — which files, in which order. The track that was playing and the
/// position in it are not. Writing waits for the changes to settle (a burst of removals or a drag
/// is one write) and happens for good when this object is destroyed, so declare it after the
/// player it watches (it is destroyed first).
class PlaylistPersistence : public QObject {
    Q_OBJECT

public:
    /// @param filePath where the list is kept (`playlist.m3u8`); its folder is created on demand.
    PlaylistPersistence(PlayerController& player, QString filePath, QObject* parent = nullptr);
    ~PlaylistPersistence() override;

    /// Puts the saved list in the player (nothing is loaded or played) and starts following the
    /// player's list. A missing or unreadable file is an empty list. Call it once, at start-up.
    void restore();

    /// Writes the list now if it changed since it was last written.
    void flush();

    [[nodiscard]] QString filePath() const { return m_filePath; }

private:
    void changed();
    bool write();

    PlayerController& m_player;
    QString m_filePath;
    QTimer m_timer; ///< single shot: waits for the changes to stop
    bool m_dirty = false;
    bool m_failureReported = false;
};

} // namespace pulse::ui

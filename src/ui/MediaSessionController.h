#pragma once

#include "platform/MediaSession.h"

#include <QObject>
#include <QString>
#include <QThreadPool>
#include <QTimer>

namespace pulse::cover {
class CoverStore;
}
namespace pulse::online {
class OnlineCache;
}

namespace pulse::ui {

class PlayerController;

/// Joins the player to the operating system's media controls (`platform::MediaSession`): the loaded
/// track, its cover and where it is are pushed to the desktop, and what the desktop asks for (play,
/// pause, next, seek, volume…) becomes the player's commands. It has no QML face.
///
///  - The state is published once per turn of the event loop however many things changed (a track
///    change touches the media, the queue and the state), and only what differs reaches the
///    desktop.
///  - A track's cover is its own one (tags, `cover.jpg`…, the thumbnail of the cover store), found
///    on a thread of its own: the track is shown at once and the picture comes a moment later. If
///    it has none and online covers are on, a cover the Album Art module already fetched is used:
///    the cache of answers is only *read*, so this never makes a request (ADR-0046).
///  - A request that does not fit the state is dropped: a position for a track that is no longer
///  the
///    loaded one, a seek with nothing loaded, a file that is not a local one. A seek past the end
///    goes to the next track (as the MPRIS standard says).
///
/// Created by the application; the player, the session and the cover store must outlive it.
class MediaSessionController : public QObject {
    Q_OBJECT

public:
    MediaSessionController(PlayerController& player, platform::MediaSession& session,
                           cover::CoverStore& covers, QObject* parent = nullptr);
    ~MediaSessionController() override;

    /// The cache of the online answers (only read; the controller owns nothing of it) and whether
    /// the user allowed online covers: a cover found online earlier is then offered too.
    void setOnlineCache(const online::OnlineCache* cache);
    void setOnlineEnabled(bool enabled);

    /// Looks for the cover of the loaded track again (a cover was fetched, or the setting changed).
    void refreshArt();

    /// The state as it was last published (for the tests).
    [[nodiscard]] const platform::MediaSessionState& state() const { return m_published; }

signals:
    /// The state was just given to the session (once per turn of the event loop, whatever
    /// changed; the cover of a track arrives as a second one). The desktop notifications read it.
    void published(const pulse::platform::MediaSessionState& state);

private:
    void onMediaChanged();
    void schedulePublish();
    void publish();
    void onSeekRequested(qint64 offsetUs);
    void onPositionRequested(const QString& trackId, qint64 us);
    void adoptArt(quint64 generation, const QString& path, const QString& artFile);
    [[nodiscard]] platform::MediaSessionState currentState() const;

    PlayerController& m_player;
    platform::MediaSession& m_session;
    cover::CoverStore& m_covers;
    const online::OnlineCache* m_cache = nullptr;
    bool m_onlineEnabled = false;
    platform::MediaSessionState m_published;
    QString m_path;    ///< the loaded file
    QString m_trackId; ///< of the loaded track
    QString m_artFile; ///< its cover, once found
    quint64 m_trackCounter = 0;
    quint64 m_artGeneration = 0;
    bool m_publishScheduled = false;
    // Last member: its job ends before anything it posts to goes away.
    QThreadPool m_pool;
};

} // namespace pulse::ui

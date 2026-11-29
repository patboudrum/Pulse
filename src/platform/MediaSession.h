#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>

namespace pulse::platform {

enum class MediaPlayback { Stopped, Playing, Paused };
enum class MediaRepeat { Off, Track, All };

/// What the desktop is told about the track that is loaded.
struct MediaTrackInfo {
    /// Stable for as long as the track stays loaded, different for the next one; made of letters,
    /// digits and "_" only (the desktop's clients hand it back to say which track they mean).
    QString id;
    QString title;
    QStringList artists;
    QString album;
    QStringList albumArtists;
    QStringList genres;
    QString artFile; ///< a picture file on this machine; empty when there is none
    QUrl url;        ///< the file
    qint64 lengthUs = 0;
    int trackNumber = 0;
    int discNumber = 0;

    friend bool operator==(const MediaTrackInfo&, const MediaTrackInfo&) = default;
};

/// Everything the desktop's media panel shows or may ask for.
struct MediaSessionState {
    bool hasTrack = false;
    MediaTrackInfo track; ///< meaningful when `hasTrack`
    MediaPlayback playback = MediaPlayback::Stopped;
    MediaRepeat repeat = MediaRepeat::Off;
    bool shuffle = false;
    double volume = 1.0; ///< 0..1, the volume knob
    bool canPlay = false;
    bool canPause = false;
    bool canGoNext = false;
    bool canGoPrevious = false;
    bool canSeek = false;

    friend bool operator==(const MediaSessionState&, const MediaSessionState&) = default;
};

/// PULSE as the operating system's media player: the track, its state and its controls shown in
/// the desktop's media panel (KDE Plasma's media widget, GNOME's shell, KDE Connect, the lock
/// screen…), and the commands those send back (media keys included). One implementation per
/// system: MPRIS2 over D-Bus on Linux (`MprisService`), SMTC on Windows (phase 10.3).
///
/// It knows nothing of the player: `ui::MediaSessionController` pushes the state in and turns the
/// requests into player commands. A request is only a request: the state that follows is what the
/// player actually did. Used from the GUI thread only.
class MediaSession : public QObject {
    Q_OBJECT

public:
    explicit MediaSession(QObject* parent = nullptr);
    ~MediaSession() override;

    /// The desktop was told about us (the service is on the bus). False when there is no session
    /// bus or the name could not be had: the player then simply works without it.
    [[nodiscard]] virtual bool active() const = 0;

    /// What is shown now. Changes are announced to the desktop; the same state twice is free.
    virtual void setState(const MediaSessionState& state) = 0;
    /// Where the track is, in microseconds. Called as often as the player moves; nothing is sent
    /// for it (clients ask, or extrapolate from the state and `announceSeek`).
    virtual void setPosition(qint64 us) = 0;
    /// The position jumped (a seek, not the track playing on).
    virtual void announceSeek(qint64 us) = 0;

signals:
    /// The desktop asks to bring the player's window to the front / to quit.
    void raiseRequested();
    void quitRequested();
    void playRequested();
    void pauseRequested();
    void playPauseRequested();
    void stopRequested();
    void nextRequested();
    void previousRequested();
    /// Move by @p offsetUs from where the track is (negative: back).
    void seekRequested(qint64 offsetUs);
    /// Go to @p us of the track @p trackId (the id of `MediaTrackInfo`); the controller ignores it
    /// if that track is no longer the loaded one.
    void positionRequested(const QString& trackId, qint64 us);
    void volumeRequested(double volume);
    void repeatRequested(pulse::platform::MediaRepeat repeat);
    void shuffleRequested(bool shuffle);
    /// Play this file (only `file:` URLs get here).
    void openRequested(const QUrl& url);
};

} // namespace pulse::platform

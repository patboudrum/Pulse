#pragma once

#include "platform/MediaSession.h"

#include <QObject>
#include <QString>
#include <QStringList>

namespace pulse::platform {

/// What the System Media Transport Controls show as the player's state.
enum class SmtcStatus {
    Closed,  ///< nothing loaded: PULSE leaves the media flyout
    Stopped, ///< a track is loaded and not playing
    Playing,
    Paused,
};

/// The transport buttons Windows sends back that PULSE answers (fast forward, rewind, record and
/// the channel keys have no meaning for a music player and are not reported).
enum class SmtcButton { Play, Pause, Stop, Next, Previous };

/// Everything the media flyout / lock screen displays, except the position.
struct SmtcDisplay {
    SmtcStatus status = SmtcStatus::Closed;
    bool canPlay = false;
    bool canPause = false;
    bool canStop = false;
    bool canNext = false;
    bool canPrevious = false;
    QString title;
    QString artist; ///< SMTC has one artist string: the track's artists joined
    QString albumTitle;
    QString albumArtist;
    QStringList genres;
    int trackNumber = 0;
    QString artUrl; ///< a `file:///…` URL (percent-encoded); empty when there is no picture
    MediaRepeat repeat = MediaRepeat::Off;
    bool shuffle = false;

    friend bool operator==(const SmtcDisplay&, const SmtcDisplay&) = default;
};

/// The slider of the flyout. Windows moves it on its own while the status is `Playing`, from the
/// position and the moment it was given: it is only to be updated when the position is not where
/// that extrapolation says.
struct SmtcTimeline {
    qint64 lengthUs = 0;
    qint64 positionUs = 0;
    bool canSeek = false;

    friend bool operator==(const SmtcTimeline&, const SmtcTimeline&) = default;
};

/// The operating system's side of SMTC, as thin as it can be (`WinrtSmtcBackend` on Windows; a
/// fake in the tests). `SmtcSession` holds every rule; this only sets what it is told and reports
/// what the user pressed. The requests are signals on the GUI thread whatever thread Windows used.
class SmtcBackend : public QObject {
    Q_OBJECT

public:
    explicit SmtcBackend(QObject* parent = nullptr);
    ~SmtcBackend() override;

    /// The controls exist for this process (false when Windows refused them, or there is no
    /// window to attach them to yet).
    [[nodiscard]] virtual bool available() const = 0;
    virtual void setDisplay(const SmtcDisplay& display) = 0;
    virtual void setTimeline(const SmtcTimeline& timeline) = 0;

signals:
    void buttonPressed(pulse::platform::SmtcButton button);
    /// The slider was moved to @p us.
    void positionRequested(qint64 us);
    void repeatRequested(pulse::platform::MediaRepeat repeat);
    void shuffleRequested(bool shuffle);
};

} // namespace pulse::platform

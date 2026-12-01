#pragma once

#include "platform/MediaSession.h"
#include "platform/SmtcBackend.h"

#include <QtGlobal>

#include <functional>

namespace pulse::platform {

/// PULSE in Windows' System Media Transport Controls (the media flyout of the taskbar, the lock
/// screen, the keyboard's media keys, Bluetooth headsets' buttons), as a `MediaSession`: the
/// Windows counterpart of `MprisService`. All the rules are here and tested without Windows;
/// what talks to the operating system is the `SmtcBackend` it is given.
///
///  - The state becomes an `SmtcDisplay` (one artist string, a `file:///` URL for the cover, no
///    track = `Closed`) and is sent only when it differs.
///  - The slider is sent when the track, the play state or the length change, on a seek, and
///    when the position is further from what Windows extrapolates than `kDriftUs` (Windows moves
///    the slider by itself while playing; sending every tick would only make it jump).
///  - The buttons and the slider become the signals of `MediaSession`; a position asked for is
///    attached to the track that is loaded now (the controller drops it if that changed).
///    SMTC has no volume, no raise and no quit: those signals are never emitted.
class SmtcSession : public MediaSession {
    Q_OBJECT

public:
    /// Further than this from the extrapolated position, the slider is told again.
    static constexpr qint64 kDriftUs = 2'000'000;

    /// @p clock gives a time in milliseconds that only moves forward (the tests drive it; the
    /// default is the monotonic clock). The backend must outlive the session.
    explicit SmtcSession(SmtcBackend& backend, std::function<qint64()> clock = {},
                         QObject* parent = nullptr);
    ~SmtcSession() override;

    [[nodiscard]] bool active() const override;
    void setState(const MediaSessionState& state) override;
    void setPosition(qint64 us) override;
    void announceSeek(qint64 us) override;

    /// What a state is shown as (also used by the tests).
    [[nodiscard]] static SmtcDisplay displayOf(const MediaSessionState& state);

private:
    void onButton(SmtcButton button);
    void sendTimeline(qint64 positionUs);
    [[nodiscard]] qint64 extrapolated() const;

    SmtcBackend& m_backend;
    std::function<qint64()> m_clock;
    MediaSessionState m_state;
    SmtcDisplay m_display;
    bool m_displaySent = false;
    SmtcTimeline m_timeline; ///< the last one sent
    bool m_timelineSent = false;
    qint64 m_timelineAtMs = 0; ///< when it was sent
    qint64 m_position = 0;     ///< the player's, as last said
};

} // namespace pulse::platform

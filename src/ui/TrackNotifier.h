#pragma once

#include "platform/MediaSession.h"

#include <QObject>
#include <QString>
#include <QTimer>

#include <QtQml/qqmlregistration.h>

class QJSEngine;
class QQmlEngine;

namespace pulse::ui {

/// Decides when the desktop is told that the track changed, and what it is told.
///
/// It reads the same state the media controls get (`MediaSessionController::published`) and raises
/// `notificationRequested(title, body, artFile)` when:
///
///  - the user turned the notifications on (`enabled`; off by default);
///  - a **new track** is playing — not a pause, a resume, a seek or the cover arriving, which keep
///    the track's id;
///  - and the window is **not the one the user is looking at** (`appActive` false): there is no
///    point in announcing what is on screen.
///
/// The notification waits a moment after the change (`delayMs`, 300 by default) so the cover, found
/// a few milliseconds after the track, goes with it; it is dropped if by then the track stopped,
/// paused or changed again (the later track is the one announced). Only one is ever pending.
///
/// QML singleton `TrackNotifier`: the Windows tray icon shows the message (`TrayIcon.qml`); on
/// Linux the application hands it to `platform::DesktopNotifier`. Whatever the window shows, a
/// notification never starts, stops or touches anything: it is information.
class TrackNotifier : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)

public:
    /// Deliberately NOT default-constructible (see `Theme`).
    explicit TrackNotifier(QObject* parent);
    ~TrackNotifier() override;

    static TrackNotifier* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    [[nodiscard]] bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);

    /// The application's window is the active one (the application's state is "active").
    void setAppActive(bool active);

    /// How long a change waits for its cover.
    void setDelayMs(int ms);

public slots:
    /// The state the desktop's media controls were just given.
    void onState(const pulse::platform::MediaSessionState& state);

signals:
    void enabledChanged();
    /// @p artFile is a picture on this machine, or empty. @p body is "Artist" and, on a second
    /// line, "Album" (either may be missing).
    void notificationRequested(const QString& title, const QString& body, const QString& artFile);

private:
    void fire();

    bool m_enabled = false;
    bool m_appActive = false;
    int m_delayMs = 300;
    QString m_announcedId; ///< the track already announced (or passed over)
    platform::MediaSessionState m_latest;
    QTimer m_timer;
};

} // namespace pulse::ui

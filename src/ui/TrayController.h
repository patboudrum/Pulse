#pragma once

#include <QObject>

#include <QtQml/qqmlregistration.h>

class QJSEngine;
class QQmlEngine;

namespace pulse::ui {

/// What the notification-area icon (tray) means for the windows: whether they are hidden into it,
/// and whether closing the main window hides them or quits.
///
/// The icon itself (`TrayIcon.qml`, Qt Labs Platform's `SystemTrayIcon`) and its menu are QML; this
/// holds the rules, which are the part that can lock a user out (a window hidden with no way to get
/// it back) and so are tested here:
///
///  - the window can only be hidden while the icon is really there (`iconShown`: the user wants it
///    **and** the desktop has a notification area). If the icon goes (turned off in the menu, the
///    panel crashed), the window comes back at once;
///  - "close = hide" (`closeToTray`) only applies in the same case (`hideOnClose`): on a desktop
///    without a notification area the close button still quits;
///  - while the windows are hidden, or a close would hide them, the program must not quit when "the
///    last window closes" (`QGuiApplication::quitOnLastWindowClosed` is kept in step);
///  - when the session is ending (the system asked the program to commit its data), a close is a
///    close: refusing it would stop the user from logging out.
///
/// QML singleton `Tray`. `Main.qml` binds `iconWanted` / `closeToTray` to `Settings` and
/// `available` to the icon, shows its window while `!windowHidden`, and quits on `quitRequested`.
class TrayController : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Tray)
    QML_SINGLETON

    /// The user wants the icon (`Settings.trayIcon`).
    Q_PROPERTY(bool iconWanted READ iconWanted WRITE setIconWanted NOTIFY changed)
    /// Closing the main window hides it (`Settings.closeToTray`).
    Q_PROPERTY(bool closeToTray READ closeToTray WRITE setCloseToTray NOTIFY changed)
    /// The desktop has a notification area (reported by the icon).
    Q_PROPERTY(bool available READ available WRITE setAvailable NOTIFY changed)
    /// The icon is there for the user: wanted and available.
    Q_PROPERTY(bool iconShown READ iconShown NOTIFY changed)
    /// A close of the main window must be refused and the window hidden instead.
    Q_PROPERTY(bool hideOnClose READ hideOnClose NOTIFY changed)
    /// The windows are hidden into the notification area.
    Q_PROPERTY(bool windowHidden READ windowHidden NOTIFY windowHiddenChanged)

public:
    /// Deliberately NOT default-constructible (see `Theme`): Qt would then make the QML singleton
    /// with `new TrayController` and ignore `create`, and QML would see another controller.
    explicit TrayController(QObject* parent);
    ~TrayController() override;

    /// Singleton factory used by the QML engine: returns the application instance.
    static TrayController* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    [[nodiscard]] bool iconWanted() const;
    void setIconWanted(bool wanted);
    [[nodiscard]] bool closeToTray() const;
    void setCloseToTray(bool close);
    [[nodiscard]] bool available() const;
    void setAvailable(bool available);
    [[nodiscard]] bool iconShown() const;
    [[nodiscard]] bool hideOnClose() const;
    [[nodiscard]] bool windowHidden() const;

    /// The session is ending (the system asked the program to save and quit): from now on a close
    /// is never turned into a hide, and the windows show again. Called on `commitDataRequest`.
    void setSessionEnding();

    /// Hides the windows into the icon. Does nothing, and says so, when there is no icon to bring
    /// them back with.
    Q_INVOKABLE bool hideWindow();
    /// Shows the windows (and asks for the main one to come to the front: `showRequested`).
    Q_INVOKABLE void showWindow();
    /// What a click on the icon does: hidden → shown, shown → hidden.
    Q_INVOKABLE void toggleWindow();
    /// The main window was asked to close. Returns true if the close must be refused (the window
    /// is hidden instead); false if the program should go.
    Q_INVOKABLE bool closeRequested();
    /// The icon's Quit item.
    Q_INVOKABLE void quit();

signals:
    void changed();
    void windowHiddenChanged();
    /// The windows are shown again on request: the main one should be raised and given focus.
    void showRequested();
    /// Quit asked from the icon's menu.
    void quitRequested();

private:
    /// Brings `windowHidden` and `quitOnLastWindowClosed` back in line with the rest.
    void update();

    bool m_iconWanted = false;
    bool m_closeToTray = false;
    bool m_available = false;
    bool m_windowHidden = false;
    bool m_sessionEnding = false;
    bool m_quitOnLastWindowClosedAtStart = true;
};

} // namespace pulse::ui

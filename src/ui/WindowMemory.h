#pragma once

#include "settings/Settings.h"

#include <QObject>
#include <QPointer>
#include <QSize>
#include <QString>
#include <QTimer>
#include <QWindow>

#include <QtQml/qqmlregistration.h>

class QJSEngine;
class QQmlEngine;

namespace pulse::ui {

/// Remembers where the main window is — its size, and its position and screen where the platform
/// lets a program know them — and puts it back at the next start, on whatever screens are there
/// then.
///
/// One placement is kept per layout mode (`Settings::layoutModes`: the stacked window and the
/// mini-player have their own). The rules for a screen that went away or a window that would be
/// off-screen are those of `settings::resolvePlacement`.
///
/// QML singleton `WindowMemory`. `Main.qml` gives it the window, calls `restore()` once the mode's
/// size limits are set, and `pause()` before a change of mode:
///
///     WindowMemory.pause()                 // the old mode's placement is written
///     … new minimum / maximum size …
///     WindowMemory.mode = newMode
///     WindowMemory.restore(defaultSize)    // the new mode's placement is applied, following
///     resumes
///
/// While following, a move or resize is written 400 ms after the last one, and once more at exit. A
/// maximized, full-screen or minimized window is never written (its normal placement is kept).
///
/// **Wayland** does not tell a client where its window is, nor lets it choose: there only the size
/// is remembered, and the compositor places the window.
class WindowMemory : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(WindowMemory)
    QML_SINGLETON

    Q_PROPERTY(QWindow* window READ window WRITE setWindow NOTIFY windowChanged)
    /// The layout mode whose placement is read and written ("stacked", "mini").
    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY modeChanged)
    /// The window's position is remembered and restored (false on Wayland). Settable for tests.
    Q_PROPERTY(bool positioning READ positioning WRITE setPositioning NOTIFY positioningChanged)

public:
    /// How long after the last move or resize the placement is written.
    static constexpr int kSaveDelayMs = 400;

    /// @p settings must outlive this object.
    explicit WindowMemory(settings::Settings& settings, QObject* parent = nullptr);
    ~WindowMemory() override;

    /// Singleton factory used by the QML engine: returns the application instance.
    static WindowMemory* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    [[nodiscard]] QWindow* window() const;
    void setWindow(QWindow* window);

    [[nodiscard]] QString mode() const;
    void setMode(const QString& mode);

    [[nodiscard]] bool positioning() const;
    void setPositioning(bool positioning);

    /// Gives the window the size (and position) remembered for the current mode, or @p defaultSize
    /// if there is none, within the window's minimum and maximum size; then follows the window.
    Q_INVOKABLE void restore(QSize defaultSize);
    /// Writes the window's placement now, under the current mode.
    Q_INVOKABLE void save();
    /// Writes the placement now if a change is waiting to be written (called at exit).
    void flush();
    /// Writes the placement now and stops following the window until the next `restore`.
    Q_INVOKABLE void pause();

signals:
    void windowChanged();
    void modeChanged();
    void positioningChanged();

private:
    void scheduleSave();
    /// A window that is a normal, visible window (not minimized, maximized or full screen).
    [[nodiscard]] bool isPlain() const;

    settings::Settings& m_settings;
    QPointer<QWindow> m_window;
    QString m_mode;
    bool m_positioning = true;
    bool m_following = false;
    QTimer m_timer; ///< single shot: coalesces a drag into one write
};

} // namespace pulse::ui

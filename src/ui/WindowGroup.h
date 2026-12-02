#pragma once

#include "settings/Settings.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QRect>
#include <QSet>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QWindow>

#include <QtQml/qqmlregistration.h>

class QJSEngine;
class QQmlEngine;

namespace pulse::ui {

/// The windows of the **detached** layout mode (Windows / X11): the player's and one for each
/// module that is shown. They are moved by hand rather than by the window system, so that they can
///
/// - **stick** to the edges of the screen and to each other's (`settings::snapOffset`), and
/// - **move together** when they are docked — touching along an edge — the whole group following
/// the
///   pointer (`settings::dockedGroup`); a window moved *alone* leaves its group.
///
/// It also remembers where each module window was left (`Settings::windowPlacement`, one placement
/// per module; the player's own is `WindowMemory`'s, under the mode "detached").
///
/// QML singleton `WindowGroup`. `Main.qml` registers a window when it becomes visible and removes
/// it when it hides:
///
///     WindowGroup.add("equalizer", win)
///     WindowGroup.restore("equalizer", Qt.size(520, 178), Qt.point(x, y))   // first time: here
///     … a strip is pressed and dragged:
///     WindowGroup.beginMove("equalizer", shiftHeld)
///     WindowGroup.updateMove()        // on every pointer move: the windows follow the cursor
///     WindowGroup.endMove()
///
/// The move is computed from the cursor's position *when it began* (not by adding up steps), so a
/// window that lags behind the pointer catches up and nothing drifts.
class WindowGroup : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(WindowGroup)
    QML_SINGLETON

    /// A move is in progress.
    Q_PROPERTY(bool moving READ moving NOTIFY movingChanged)
    /// The windows' positions are remembered and set (false on Wayland). Settable for tests.
    Q_PROPERTY(bool positioning READ positioning WRITE setPositioning NOTIFY positioningChanged)

public:
    /// How long after the last move or resize a module window's placement is written.
    static constexpr int kSaveDelayMs = 400;

    /// @p settings must outlive this object.
    explicit WindowGroup(settings::Settings& settings, QObject* parent = nullptr);
    ~WindowGroup() override;

    /// Singleton factory used by the QML engine: returns the application instance.
    static WindowGroup* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    [[nodiscard]] bool moving() const;
    [[nodiscard]] bool positioning() const;
    void setPositioning(bool positioning);

    /// Puts @p window in the group under @p id ("player", "equalizer", "playlist", "library",
    /// "albumart", "lyrics"). A window already there under that id is replaced.
    Q_INVOKABLE void add(const QString& id, QWindow* window);
    /// Takes the window out (a pending placement is written first).
    Q_INVOKABLE void remove(const QString& id);

    /// Gives a module window the size (and position) it was left with, or @p defaultSize at
    /// @p defaultPosition the first time, within the window's minimum and maximum size; then keeps
    /// its placement up to date. Only the modules of `Settings::defaultModuleOrder()` are
    /// remembered.
    Q_INVOKABLE void restore(const QString& id, QSize defaultSize, QPoint defaultPosition);

    /// Starts moving @p id, with the windows docked to it unless @p alone. False if it is not in
    /// the group, not shown, or a move is already going on.
    Q_INVOKABLE bool beginMove(const QString& id, bool alone = false);
    /// Moves the windows to where the cursor is now (`QCursor::pos()`).
    Q_INVOKABLE void updateMove();
    /// Moves the windows to where a cursor at @p cursor (global coordinates) asks for.
    Q_INVOKABLE void moveTo(QPoint cursor);
    Q_INVOKABLE void endMove();

    /// Moves @p id by (@p dx, @p dy) device-independent pixels in one go, with the windows docked
    /// to it unless @p alone: the keyboard's way of moving a window (the pointer's is `beginMove`).
    /// There is no snapping (a step smaller than the snap distance would otherwise be pulled back),
    /// and a step that would take the window out of every screen is refused. False if nothing
    /// moved.
    Q_INVOKABLE bool nudge(const QString& id, int dx, int dy, bool alone = false);

    /// The ids of the windows docked to @p id (not counting itself), directly or through others.
    [[nodiscard]] Q_INVOKABLE QStringList dockedWith(const QString& id) const;

    /// Writes the placements that are waiting (called at exit).
    void flush();

signals:
    void movingChanged();
    void positioningChanged();

private:
    struct Entry {
        QPointer<QWindow> window;
        bool following = false; ///< its placement is written when it changes
    };

    /// The windows that can take part in a move: shown, not minimized or maximized.
    [[nodiscard]] QStringList liveIds() const;
    [[nodiscard]] static bool isPlain(const QWindow* window);
    [[nodiscard]] static bool isRemembered(const QString& id);
    void changed(const QString& id);
    void save(const QString& id);

    settings::Settings& m_settings;
    QHash<QString, Entry> m_entries;
    QSet<QString> m_dirty;
    QTimer m_timer; ///< single shot: coalesces a drag into one write
    bool m_positioning = true;

    // The move in progress.
    struct Mover {
        QString id;
        QPoint cursor;                    ///< where the cursor was when the move began
        QList<QPointer<QWindow>> windows; ///< a window may be closed in the middle of the move
        QList<QRect> start;               ///< their rectangles then
        QList<QRect> others;              ///< the windows that stay where they are
        QList<QRect> screens;
    };
    Mover m_move;
    bool m_moving = false;
};

} // namespace pulse::ui

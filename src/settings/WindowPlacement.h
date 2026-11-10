#pragma once

#include <QList>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <QString>

#include <optional>

namespace pulse::settings {

/// A screen as the window layout sees it (a copy of what `QScreen` says, so the rules below can be
/// tested with any arrangement of screens, including ones this machine does not have).
struct ScreenArea {
    QString name;
    QRect geometry;  ///< the whole screen, in the desktop's logical coordinates
    QRect available; ///< what is left once panels and docks are removed
};

/// Where a window was left, as remembered between two runs.
///
/// The position is kept **relative to the screen** the window was on (and that screen's name): when
/// the screens are rearranged, or a screen comes back at another place of the desktop, the window
/// follows its screen instead of landing at stale absolute coordinates.
struct WindowPlacement {
    QString screen;               ///< name of the screen the window was on; empty = the primary one
    std::optional<QPoint> offset; ///< top-left corner from the screen's; none = left to the window
                                  ///< manager (Wayland never tells a client where it is)
    QSize size;                   ///< invalid = never saved

    friend bool operator==(const WindowPlacement&, const WindowPlacement&) = default;
};

/// What to do with a window at start-up.
struct ResolvedPlacement {
    QSize size;
    std::optional<QPoint> position; ///< none = do not move it

    friend bool operator==(const ResolvedPlacement&, const ResolvedPlacement&) = default;
};

/// Turns a remembered placement into one that is valid *now*.
///
/// - The size is the saved one (or @p defaultSize), kept within @p minimumSize / @p maximumSize and
///   no larger than the screen it ends up on (unless the minimum itself is larger).
/// - The window goes back to its screen (the primary one, the first of @p screens, if no screen was
///   named). If that screen is gone (unplugged monitor, another machine) it is centred on the
///   primary one.
/// - Whatever the screen, the window is moved to lie entirely inside its available area, so that
///   its title bar can always be reached.
/// - Nothing is positioned if no position was saved, or if there is no screen at all.
[[nodiscard]] ResolvedPlacement resolvePlacement(const WindowPlacement& saved,
                                                 const QList<ScreenArea>& screens,
                                                 QSize defaultSize, QSize minimumSize,
                                                 QSize maximumSize);

} // namespace pulse::settings

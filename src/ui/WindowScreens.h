#pragma once

#include "settings/WindowPlacement.h"

#include <QGuiApplication>
#include <QList>
#include <QScreen>
#include <QWindow>

namespace pulse::ui {

/// The screens the way `settings::resolvePlacement` wants them: the primary one first.
[[nodiscard]] inline QList<settings::ScreenArea> currentScreens() {
    QList<settings::ScreenArea> result;
    const QList<QScreen*> screens = QGuiApplication::screens();
    result.reserve(screens.size());
    QScreen* primary = QGuiApplication::primaryScreen();
    if (primary != nullptr) {
        result.append({primary->name(), primary->geometry(), primary->availableGeometry()});
    }
    for (QScreen* screen : screens) {
        if (screen != primary) {
            result.append({screen->name(), screen->geometry(), screen->availableGeometry()});
        }
    }
    return result;
}

/// Where @p window is, as `Settings` remembers it: its size, the screen it is on and (when the
/// platform tells a program where its windows are) the offset from that screen's corner.
[[nodiscard]] inline settings::WindowPlacement placementOf(const QWindow& window,
                                                           bool positioning) {
    settings::WindowPlacement placement;
    placement.size = window.size();
    if (const QScreen* screen = window.screen(); screen != nullptr) {
        placement.screen = screen->name();
        if (positioning) {
            placement.offset = window.position() - screen->geometry().topLeft();
        }
    }
    return placement;
}

/// Whether the platform lets a program place its own windows (Wayland does not).
[[nodiscard]] inline bool platformPlacesWindows() {
    return !QGuiApplication::platformName().startsWith(QStringLiteral("wayland"));
}

} // namespace pulse::ui

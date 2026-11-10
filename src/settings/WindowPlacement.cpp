#include "settings/WindowPlacement.h"

#include <algorithm>

namespace pulse::settings {

namespace {

/// @p value with the bounds applied in the order that keeps the minimum winning over the screen
/// and the maximum winning over the minimum.
int boundedLength(int value, int available, int minimum, int maximum) {
    int result = std::min(value, available);
    result = std::max(result, minimum);
    return std::min(result, std::max(maximum, minimum));
}

/// @p start moved so that [start, start + length) lies inside [first, first + room), or flush with
/// @p first when it cannot fit.
int insideRange(int start, int length, int first, int room) {
    const int last = first + room - length;
    if (last < first) {
        return first;
    }
    return std::clamp(start, first, last);
}

} // namespace

ResolvedPlacement resolvePlacement(const WindowPlacement& saved,
                                   const QList<ScreenArea>& allScreens, QSize defaultSize,
                                   QSize minimumSize, QSize maximumSize) {
    // A screen without any area (an X server that has not set up its outputs yet reports 0 x 0) is
    // no place for a window: it must neither shrink it nor attract it.
    QList<ScreenArea> screens;
    for (const ScreenArea& screen : allScreens) {
        if (screen.geometry.isValid()) {
            screens.append(screen);
        }
    }
    const QSize wanted = saved.size.isValid() ? saved.size : defaultSize;

    if (screens.isEmpty()) {
        return {QSize(boundedLength(wanted.width(), wanted.width(), minimumSize.width(),
                                    maximumSize.width()),
                      boundedLength(wanted.height(), wanted.height(), minimumSize.height(),
                                    maximumSize.height())),
                std::nullopt};
    }

    // Its own screen, if it is still there. A placement without a screen name (an old file, a
    // platform that names no screen) was on the primary one, the first. A named screen that is
    // gone leaves `own` empty.
    const ScreenArea* own = saved.screen.isEmpty() ? &screens.first() : nullptr;
    if (own == nullptr) {
        for (const ScreenArea& screen : screens) {
            if (screen.name == saved.screen) {
                own = &screen;
                break;
            }
        }
    }
    const ScreenArea& target = own != nullptr ? *own : screens.first();

    const QRect area = target.available.isValid() ? target.available : target.geometry;
    const QSize size(
        boundedLength(wanted.width(), area.width(), minimumSize.width(), maximumSize.width()),
        boundedLength(wanted.height(), area.height(), minimumSize.height(), maximumSize.height()));

    if (!saved.offset.has_value()) {
        return {size, std::nullopt};
    }

    QPoint corner;
    if (own != nullptr) {
        corner = own->geometry.topLeft() + *saved.offset;
    } else {
        // The screen is gone: the middle of the primary one.
        corner = QPoint(area.x() + (area.width() - size.width()) / 2,
                        area.y() + (area.height() - size.height()) / 2);
    }
    corner.setX(insideRange(corner.x(), size.width(), area.x(), area.width()));
    corner.setY(insideRange(corner.y(), size.height(), area.y(), area.height()));
    return {size, corner};
}

} // namespace pulse::settings

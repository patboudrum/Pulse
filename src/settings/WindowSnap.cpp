#include "settings/WindowSnap.h"

#include <algorithm>
#include <cstdlib>
#include <optional>

namespace pulse::settings {

namespace {

/// One axis of a rectangle: `lo` .. `hi` along it (half open), the other axis's range beside it.
struct Span {
    int lo;
    int hi;
};

enum class Axis { X, Y };

Span along(const QRect& r, Axis axis) {
    return axis == Axis::X ? Span{r.x(), r.x() + r.width()} : Span{r.y(), r.y() + r.height()};
}

Span across(const QRect& r, Axis axis) {
    return along(r, axis == Axis::X ? Axis::Y : Axis::X);
}

/// The two ranges share some length (or come within @p slack of it).
bool overlap(Span a, Span b, int slack) {
    return a.lo < b.hi + slack && b.lo < a.hi + slack;
}

bool near(int a, int b, int distance) {
    return std::abs(a - b) <= distance;
}

/// Keeps the candidate with the smallest distance; 0 beats everything.
void consider(std::optional<int>& best, int candidate, int distance) {
    if (std::abs(candidate) > distance) {
        return;
    }
    if (!best || std::abs(candidate) < std::abs(*best)) {
        best = candidate;
    }
}

QRect shifted(const QRect& r, Axis axis, int delta) {
    return axis == Axis::X ? r.translated(delta, 0) : r.translated(0, delta);
}

/// The shift along @p axis that brings the group's edges onto an edge of @p others / @p screens.
int snapAxis(const QList<QRect>& group, const QList<QRect>& others, const QList<QRect>& screens,
             Axis axis, int distance) {
    std::optional<int> best;
    for (const QRect& m : group) {
        const Span mine = along(m, axis);
        const Span mineAcross = across(m, axis);

        for (const QRect& t : others) {
            const Span theirs = along(t, axis);
            const Span theirsAcross = across(t, axis);
            if (!overlap(mineAcross, theirsAcross, distance)) {
                continue; // far off to the side: not a neighbour
            }
            // Side by side: this one's far edge onto that one's near edge, and the other way round.
            consider(best, theirs.hi - mine.lo, distance);
            consider(best, theirs.lo - mine.hi, distance);
            // Already neighbours on the other axis: line up the edges that face the same way.
            if (near(mineAcross.hi, theirsAcross.lo, distance) ||
                near(mineAcross.lo, theirsAcross.hi, distance)) {
                consider(best, theirs.lo - mine.lo, distance);
                consider(best, theirs.hi - mine.hi, distance);
            }
        }

        for (const QRect& s : screens) {
            if (!overlap(mineAcross, across(s, axis), 0)) {
                continue;
            }
            const Span area = along(s, axis);
            consider(best, area.lo - mine.lo, distance);
            consider(best, area.hi - mine.hi, distance);
        }
    }
    return best.value_or(0);
}

bool docked(const QRect& a, const QRect& b, int tolerance) {
    const auto touching = [tolerance](const QRect& p, const QRect& q, Axis axis) {
        const Span pa = along(p, axis);
        const Span qa = along(q, axis);
        return (near(pa.hi, qa.lo, tolerance) || near(qa.hi, pa.lo, tolerance)) &&
               overlap(across(p, axis), across(q, axis), 0);
    };
    return touching(a, b, Axis::X) || touching(a, b, Axis::Y);
}

} // namespace

QList<int> dockedGroup(const QList<QRect>& windows, int start, int tolerance) {
    if (start < 0 || start >= windows.size()) {
        return {};
    }
    QList<bool> inside(windows.size(), false);
    QList<int> pending{start};
    inside[start] = true;
    while (!pending.isEmpty()) {
        const int current = pending.takeLast();
        for (int i = 0; i < windows.size(); ++i) {
            if (!inside[i] && docked(windows[current], windows[i], tolerance)) {
                inside[i] = true;
                pending.append(i);
            }
        }
    }
    QList<int> result;
    for (int i = 0; i < windows.size(); ++i) {
        if (inside[i]) {
            result.append(i);
        }
    }
    return result;
}

QPoint snapOffset(const QList<QRect>& group, const QList<QRect>& others,
                  const QList<QRect>& screens, int distance) {
    if (group.isEmpty()) {
        return {};
    }
    const int dx = snapAxis(group, others, screens, Axis::X, distance);
    QList<QRect> moved;
    moved.reserve(group.size());
    for (const QRect& r : group) {
        moved.append(shifted(r, Axis::X, dx));
    }
    const int dy = snapAxis(moved, others, screens, Axis::Y, distance);
    return {dx, dy};
}

} // namespace pulse::settings

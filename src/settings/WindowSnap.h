#pragma once

#include <QList>
#include <QPoint>
#include <QRect>

namespace pulse::settings {

/// The geometry of free-floating windows that stick to each other and to the screen's edges (the
/// detached layout mode, Windows / X11). Pure functions on rectangles — no window, no screen — so
/// that every arrangement can be tested, including ones this machine cannot make.
///
/// A rectangle's edges are `x()`, `x() + width()` (and the same for y): the right edge of a window
/// that ends where the next one begins is *equal* to that one's left edge.

/// How far from touching two edges may be and still count as docked.
inline constexpr int kDockTolerance = 1;
/// How close a dragged window has to come to an edge to be pulled onto it.
inline constexpr int kSnapDistance = 14;

/// The windows docked to @p windows[start], directly or through others: two windows are docked when
/// an edge of one touches (within @p tolerance) the opposite edge of the other **and** they share
/// some length of that edge (touching only at a corner is not docked). Indexes, sorted, including
/// @p start; empty when @p start is out of range.
[[nodiscard]] QList<int> dockedGroup(const QList<QRect>& windows, int start,
                                     int tolerance = kDockTolerance);

/// How far to shift @p group (the rectangles of the windows being moved together, at the place the
/// pointer asks for) so that they stick to something: the edges of @p others (windows that stay
/// put) and the inside of @p screens (their available areas). Only edges within @p distance are
/// considered; on each axis the nearest one wins, and an edge that is already there (offset 0)
/// beats any other.
///
/// - Outer edges stick to outer edges (this window's right to that one's left…) when the two share
///   some of the other axis (within @p distance), so a window passing far below another is not
///   attracted by it.
/// - Same-side edges (the two tops, the two left edges…) line up only for windows that are docked
///   side by side (or one above the other), so a stack stays flush on its left and right.
/// - A window sticks to the inside of a screen's area at all four sides.
///
/// x is settled first, then y with the x already applied.
[[nodiscard]] QPoint snapOffset(const QList<QRect>& group, const QList<QRect>& others,
                                const QList<QRect>& screens, int distance = kSnapDistance);

} // namespace pulse::settings

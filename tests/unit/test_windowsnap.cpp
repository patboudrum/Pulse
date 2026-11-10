#include "settings/WindowSnap.h"

#include <QtTest>

using pulse::settings::dockedGroup;
using pulse::settings::kSnapDistance;
using pulse::settings::snapOffset;

namespace {

// A 1920x1080 screen with a 40 px panel at the bottom.
const QRect kScreen(0, 0, 1920, 1040);

// The player and a module right under it, flush, with a third window far away.
const QRect kPlayer(100, 100, 500, 600); // x 100..600, y 100..700
const QRect kUnder(100, 700, 500, 180);  // touches the player's bottom edge
const QRect kFar(1000, 100, 300, 200);

} // namespace

class TestWindowSnap : public QObject {
    Q_OBJECT

private slots:
    void aWindowTouchingAnotherIsDocked();
    void dockingGoesThroughOtherWindows();
    void aCornerOnlyIsNotDocking();
    void aSmallGapStillDocks();
    void aWholeGapDoesNot();
    void aWindowFarAwayIsLeftOut();
    void startOutOfRangeGivesNothing();

    void anEdgeWithinReachSticks();
    void anEdgeOutOfReachDoesNot();
    void aWindowFarToTheSideIsNoAttraction();
    void thenearestEdgeWins();
    void anEdgeAlreadyThereBeatsOthers();
    void sideBySideWindowsLineUpTheirTops();
    void stackedWindowsLineUpTheirLeftEdges();
    void theScreenEdgesAttractAtAllFourSides();
    void aGroupSticksAsAWhole();
    void nothingToStickToLeavesTheWindow();
    void twoScreensHaveTheirOwnEdges();
};

void TestWindowSnap::aWindowTouchingAnotherIsDocked() {
    QCOMPARE(dockedGroup({kPlayer, kUnder}, 0), (QList<int>{0, 1}));
    QCOMPARE(dockedGroup({kPlayer, kUnder}, 1), (QList<int>{0, 1}));
    // Side by side, too.
    QCOMPARE(dockedGroup({QRect(0, 0, 100, 100), QRect(100, 20, 100, 100)}, 0), (QList<int>{0, 1}));
}

void TestWindowSnap::dockingGoesThroughOtherWindows() {
    const QRect third(100, 880, 500, 100); // under kUnder, not touching the player
    QCOMPARE(dockedGroup({kPlayer, kUnder, third}, 0), (QList<int>{0, 1, 2}));
    QCOMPARE(dockedGroup({third, kFar, kUnder, kPlayer}, 0), (QList<int>{0, 2, 3}));
}

void TestWindowSnap::aCornerOnlyIsNotDocking() {
    const QRect diagonal(600, 700, 200, 100); // meets the player at one point
    QCOMPARE(dockedGroup({kPlayer, diagonal}, 0), (QList<int>{0}));
}

void TestWindowSnap::aSmallGapStillDocks() {
    const QRect oneOff(100, 701, 500, 100);
    QCOMPARE(dockedGroup({kPlayer, oneOff}, 0), (QList<int>{0, 1}));
}

void TestWindowSnap::aWholeGapDoesNot() {
    const QRect apart(100, 706, 500, 100);
    QCOMPARE(dockedGroup({kPlayer, apart}, 0), (QList<int>{0}));
}

void TestWindowSnap::aWindowFarAwayIsLeftOut() {
    QCOMPARE(dockedGroup({kPlayer, kUnder, kFar}, 2), (QList<int>{2}));
    QCOMPARE(dockedGroup({kPlayer, kUnder, kFar}, 0), (QList<int>{0, 1}));
}

void TestWindowSnap::startOutOfRangeGivesNothing() {
    QVERIFY(dockedGroup({kPlayer}, 1).isEmpty());
    QVERIFY(dockedGroup({kPlayer}, -1).isEmpty());
    QVERIFY(dockedGroup({}, 0).isEmpty());
}

void TestWindowSnap::anEdgeWithinReachSticks() {
    // The module dropped 6 px under the player (and 3 px to the right) goes flush against it, and
    // lines up on its left edge.
    const QRect dropped(103, 706, 500, 180);
    QCOMPARE(snapOffset({dropped}, {kPlayer}, {kScreen}), QPoint(-3, -6));
    // Above, too.
    const QRect above(100, 100 - 180 - 5, 500, 180);
    QCOMPARE(snapOffset({above}, {kPlayer}, {}), QPoint(0, 5));
}

void TestWindowSnap::anEdgeOutOfReachDoesNot() {
    const QRect dropped(100, 700 + kSnapDistance + 1, 500, 180);
    QCOMPARE(snapOffset({dropped}, {kPlayer}, {}), QPoint(0, 0));
}

void TestWindowSnap::aWindowFarToTheSideIsNoAttraction() {
    // Level with the player's right edge, but a screen's width below it: nothing to stick to.
    const QRect below(610, 900, 100, 100);
    QCOMPARE(snapOffset({below}, {kPlayer}, {}), QPoint(0, 0));
    // The same window next to it, within reach in y: it sticks to the player's side.
    const QRect beside(608, 650, 100, 100);
    QCOMPARE(snapOffset({beside}, {kPlayer}, {}).x(), -8);
}

void TestWindowSnap::thenearestEdgeWins() {
    // 4 px from the player's right edge and 9 px from the left edge of the far window.
    const QRect between(604, 100, 100, 100);
    const QRect other(713, 100, 100, 100);
    QCOMPARE(snapOffset({between}, {kPlayer, other}, {}).x(), -4);
}

void TestWindowSnap::anEdgeAlreadyThereBeatsOthers() {
    const QRect flush(600, 100, 100, 100); // right against the player's right edge
    const QRect near(705, 100, 100, 100);  // 5 px from the window's right edge
    QCOMPARE(snapOffset({flush}, {kPlayer, near}, {}), QPoint(0, 0));
}

void TestWindowSnap::sideBySideWindowsLineUpTheirTops() {
    // Docked on the right of the player, 5 px lower than the player: the tops line up.
    const QRect beside(600, 105, 200, 300);
    QCOMPARE(snapOffset({beside}, {kPlayer}, {}), QPoint(0, -5));
}

void TestWindowSnap::stackedWindowsLineUpTheirLeftEdges() {
    // A narrower module under the player, 7 px to the left: left edges line up (not the right
    // ones).
    const QRect narrow(93, 700, 300, 180);
    QCOMPARE(snapOffset({narrow}, {kPlayer}, {}), QPoint(7, 0));
    // Its right edge is 8 px from the player's right edge, but the left edge wins by being nearer;
    // a module as wide as the player lines up on whichever is nearer.
    const QRect wide(95, 700, 510, 180);
    QCOMPARE(snapOffset({wide}, {kPlayer}, {}), QPoint(5, 0));
}

void TestWindowSnap::theScreenEdgesAttractAtAllFourSides() {
    QCOMPARE(snapOffset({QRect(9, 300, 200, 200)}, {}, {kScreen}), QPoint(-9, 0));
    QCOMPARE(snapOffset({QRect(300, 8, 200, 200)}, {}, {kScreen}), QPoint(0, -8));
    QCOMPARE(snapOffset({QRect(1920 - 200 + 6, 300, 200, 200)}, {}, {kScreen}), QPoint(-6, 0));
    QCOMPARE(snapOffset({QRect(300, 1040 - 200 - 11, 200, 200)}, {}, {kScreen}), QPoint(0, 11));
    // In a corner: both axes.
    QCOMPARE(snapOffset({QRect(4, 5, 200, 200)}, {}, {kScreen}), QPoint(-4, -5));
}

void TestWindowSnap::aGroupSticksAsAWhole() {
    // The player and the module under it, carried 5 px past the screen's left edge and 6 px above
    // its top: one shift for both, from whichever edge is nearer.
    const QList<QRect> group{QRect(-5, -6, 500, 600), QRect(-5, 594, 500, 180)};
    QCOMPARE(snapOffset(group, {}, {kScreen}), QPoint(5, 6));
    // The group's own members do not attract each other (they are not in "others").
    QCOMPARE(snapOffset({QRect(300, 300, 100, 100), QRect(300, 405, 100, 100)}, {}, {}),
             QPoint(0, 0));
}

void TestWindowSnap::nothingToStickToLeavesTheWindow() {
    QCOMPARE(snapOffset({QRect(500, 500, 100, 100)}, {}, {kScreen}), QPoint(0, 0));
    QCOMPARE(snapOffset({}, {kPlayer}, {kScreen}), QPoint(0, 0));
}

void TestWindowSnap::twoScreensHaveTheirOwnEdges() {
    const QRect left(-2560, 0, 2560, 1440);
    // Straddling the border between the two: the window is on both and the edges it is near are
    // those of the screen it overlaps most closely; here the right screen's left edge is at 0.
    QCOMPARE(snapOffset({QRect(-193, 100, 200, 200)}, {}, {left, kScreen}), QPoint(-7, 0));
    // And the left screen's top edge, 1440 high, is the bottom for a window near it.
    QCOMPARE(snapOffset({QRect(-1500, 1440 - 200 - 10, 200, 200)}, {}, {left, kScreen}),
             QPoint(0, 10));
}

QTEST_APPLESS_MAIN(TestWindowSnap)
#include "test_windowsnap.moc"

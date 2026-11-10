#include "settings/WindowPlacement.h"

#include <QtTest>

using pulse::settings::ResolvedPlacement;
using pulse::settings::resolvePlacement;
using pulse::settings::ScreenArea;
using pulse::settings::WindowPlacement;

namespace {

constexpr int kNoLimit = 16777215;

// Two screens side by side: a 1920x1080 primary with a 40 px panel at the bottom, and a 2560x1440
// one on its left (negative x, as desktops that put the second screen on the left do).
const ScreenArea kPrimary{"DP-1", QRect(0, 0, 1920, 1080), QRect(0, 0, 1920, 1040)};
const ScreenArea kLeft{"HDMI-1", QRect(-2560, 0, 2560, 1440), QRect(-2560, 0, 2560, 1440)};

ResolvedPlacement resolve(const WindowPlacement& saved, const QList<ScreenArea>& screens,
                          QSize minimum = QSize(360, 560)) {
    return resolvePlacement(saved, screens, QSize(520, 800), minimum, QSize(kNoLimit, kNoLimit));
}

} // namespace

class TestWindowPlacement : public QObject {
    Q_OBJECT

private slots:
    void nothingSavedGivesTheDefaultSizeAndNoPosition();
    void aSavedPlacementComesBack();
    void thePositionFollowsItsScreenWhenTheArrangementChanges();
    void aMissingScreenSendsTheWindowToTheCentreOfThePrimaryOne();
    void aWindowOffTheScreenIsPulledBack();
    void aWindowTooBigForTheScreenIsShrunk();
    void theMinimumWinsOverASmallScreen();
    void theMaximumAndTheMinimumAreRespected();
    void aPositionWithoutScreenNameGoesToThePrimaryScreen();
    void noScreenAtAllLeavesThePositionAlone();
    void theSizeIsKeptWhenOnlyTheSizeWasSaved();
    void aScreenWithoutAreaIsNoScreen();
};

void TestWindowPlacement::nothingSavedGivesTheDefaultSizeAndNoPosition() {
    const ResolvedPlacement result = resolve({}, {kPrimary, kLeft});
    QCOMPARE(result.size, QSize(520, 800));
    QVERIFY(!result.position.has_value());
}

void TestWindowPlacement::aSavedPlacementComesBack() {
    const WindowPlacement saved{"DP-1", QPoint(300, 120), QSize(600, 700)};
    const ResolvedPlacement result = resolve(saved, {kPrimary, kLeft});
    QCOMPARE(result.size, QSize(600, 700));
    QCOMPARE(result.position, std::optional<QPoint>(QPoint(300, 120)));
}

void TestWindowPlacement::thePositionFollowsItsScreenWhenTheArrangementChanges() {
    // Saved on the left screen, 100 px from its corner. The screens are now arranged the other way
    // round: the left screen is on the right of the primary one.
    const ScreenArea moved{"HDMI-1", QRect(1920, 0, 2560, 1440), QRect(1920, 0, 2560, 1440)};
    const WindowPlacement saved{"HDMI-1", QPoint(100, 50), QSize(520, 800)};
    const ResolvedPlacement result = resolve(saved, {kPrimary, moved});
    QCOMPARE(result.position, std::optional<QPoint>(QPoint(2020, 50)));

    // And on the left of the primary one, with negative coordinates.
    const ResolvedPlacement left = resolve(saved, {kPrimary, kLeft});
    QCOMPARE(left.position, std::optional<QPoint>(QPoint(-2460, 50)));
}

void TestWindowPlacement::aMissingScreenSendsTheWindowToTheCentreOfThePrimaryOne() {
    const WindowPlacement saved{"HDMI-1", QPoint(100, 50), QSize(520, 800)};
    const ResolvedPlacement result = resolve(saved, {kPrimary}); // the left screen was unplugged
    QCOMPARE(result.size, QSize(520, 800));
    // Centred in the available area (1920 x 1040), not the whole screen (the panel is excluded).
    QCOMPARE(result.position, std::optional<QPoint>(QPoint((1920 - 520) / 2, (1040 - 800) / 2)));
}

void TestWindowPlacement::aWindowOffTheScreenIsPulledBack() {
    // Far right and below the panel: the whole window must end up inside the available area.
    const WindowPlacement saved{"DP-1", QPoint(1900, 1070), QSize(520, 800)};
    const ResolvedPlacement result = resolve(saved, {kPrimary});
    QCOMPARE(result.position, std::optional<QPoint>(QPoint(1920 - 520, 1040 - 800)));

    // Far to the left / above: flush with the corner.
    const WindowPlacement negative{"DP-1", QPoint(-4000, -900), QSize(520, 800)};
    QCOMPARE(resolve(negative, {kPrimary}).position, std::optional<QPoint>(QPoint(0, 0)));
}

void TestWindowPlacement::aWindowTooBigForTheScreenIsShrunk() {
    const WindowPlacement saved{"DP-1", QPoint(10, 10), QSize(3000, 2000)};
    const ResolvedPlacement result = resolve(saved, {kPrimary});
    QCOMPARE(result.size, QSize(1920, 1040));
    QCOMPARE(result.position, std::optional<QPoint>(QPoint(0, 0)));
}

void TestWindowPlacement::theMinimumWinsOverASmallScreen() {
    // A 640x480 screen cannot hold a 360x560 minimum: the minimum is kept (the window overflows
    // at the bottom, and is flush with the top-left corner so that its title bar can be reached).
    const ScreenArea tiny{"VGA", QRect(0, 0, 640, 480), QRect(0, 0, 640, 480)};
    const WindowPlacement saved{"VGA", QPoint(200, 200), QSize(520, 800)};
    const ResolvedPlacement result = resolve(saved, {tiny});
    QCOMPARE(result.size, QSize(520, 560));
    QCOMPARE(result.position, std::optional<QPoint>(QPoint(120, 0)));
}

void TestWindowPlacement::theMaximumAndTheMinimumAreRespected() {
    // The mini-player is a fixed-height strip: whatever was saved, the height is that of the strip.
    const WindowPlacement saved{"DP-1", QPoint(10, 10), QSize(900, 400)};
    const ResolvedPlacement fixed =
        resolvePlacement(saved, {kPrimary}, QSize(400, 84), QSize(340, 84), QSize(kNoLimit, 84));
    QCOMPARE(fixed.size, QSize(900, 84));

    const WindowPlacement narrow{"DP-1", QPoint(10, 10), QSize(100, 84)};
    QCOMPARE(
        resolvePlacement(narrow, {kPrimary}, QSize(400, 84), QSize(340, 84), QSize(kNoLimit, 84))
            .size,
        QSize(340, 84));
}

void TestWindowPlacement::aPositionWithoutScreenNameGoesToThePrimaryScreen() {
    // No name: it was on the primary screen (a platform that names no screen).
    const WindowPlacement saved{"", QPoint(100, 100), QSize(520, 800)};
    const ResolvedPlacement result = resolve(saved, {kPrimary, kLeft});
    QCOMPARE(result.position, std::optional<QPoint>(QPoint(100, 100)));
}

void TestWindowPlacement::noScreenAtAllLeavesThePositionAlone() {
    const WindowPlacement saved{"DP-1", QPoint(100, 100), QSize(600, 700)};
    const ResolvedPlacement result = resolve(saved, {});
    QCOMPARE(result.size, QSize(600, 700));
    QVERIFY(!result.position.has_value());
}

void TestWindowPlacement::theSizeIsKeptWhenOnlyTheSizeWasSaved() {
    // What Wayland can remember: the size, not the position.
    WindowPlacement saved;
    saved.screen = "DP-1";
    saved.size = QSize(640, 900);
    const ResolvedPlacement result = resolve(saved, {kPrimary});
    QCOMPARE(result.size, QSize(640, 900));
    QVERIFY(!result.position.has_value());
}

void TestWindowPlacement::aScreenWithoutAreaIsNoScreen() {
    // XWayland can report a 0 x 0 screen: the window keeps its size and is not moved.
    const ScreenArea empty{":0.0", QRect(), QRect()};
    const WindowPlacement saved{":0.0", QPoint(100, 100), QSize(520, 800)};
    const ResolvedPlacement result = resolve(saved, {empty});
    QCOMPARE(result.size, QSize(520, 800));
    QVERIFY(!result.position.has_value());
    // A real screen after it still counts, as the primary one.
    QCOMPARE(resolve(saved, {empty, kPrimary}).position,
             std::optional<QPoint>(QPoint((1920 - 520) / 2, (1040 - 800) / 2)));
}

QTEST_APPLESS_MAIN(TestWindowPlacement)
#include "test_windowplacement.moc"

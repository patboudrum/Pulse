#include "settings/Settings.h"
#include "ui/WindowGroup.h"

#include <QCursor>
#include <QGuiApplication>
#include <QScreen>
#include <QTemporaryDir>
#include <QWindow>
#include <QtTest>

#include <memory>

using pulse::settings::Settings;
using pulse::settings::WindowPlacement;
using pulse::ui::WindowGroup;

namespace {

constexpr int kNoLimit = 16777215;

QString iniIn(const QTemporaryDir& dir) {
    return dir.filePath(QStringLiteral("pulse.ini"));
}

/// A shown window at @p rect, in the middle of an offscreen desktop where nothing else is near.
std::unique_ptr<QWindow> windowAt(const QRect& rect) {
    auto window = std::make_unique<QWindow>();
    window->setMinimumSize(QSize(50, 50));
    window->setGeometry(rect);
    window->show();
    return window;
}

} // namespace

class TestWindowGroup : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();

    void dockedWindowsAreReportedFromEitherEnd();
    void aMoveCarriesTheDockedGroup();
    void aMoveAloneLeavesTheGroup();
    void aKeyboardStepMovesTheGroupWithoutSnapping();
    void aKeyboardStepCanBeRefusedOrAlone();
    void theWindowsFollowTheCursorFromWhereTheMoveBegan();
    void aWindowSticksToAnotherOneWithinReach();
    void aWindowSticksToTheEdgeOfTheScreen();
    void aMoveNeedsAShownWindowAndOnlyOneAtATime();
    void aWindowThatLeavesTheGroupIsNotMovedAnymore();

    void restoreWithNothingSavedUsesTheDefaults();
    void restoreAppliesTheSavedPlacement();
    void aMovedModuleWindowIsWrittenAndThePlayerIsNot();
    void restoreKeepsToTheWindowsLimits();
    void withoutPositioningOnlyTheSizeIsRemembered();
    void aHiddenWindowIsNotWritten();

private:
    QPoint m_origin; ///< the offscreen cursor, wherever it is
};

void TestWindowGroup::initTestCase() {
    QVERIFY(QGuiApplication::primaryScreen() != nullptr);
    m_origin = QCursor::pos();
}

void TestWindowGroup::dockedWindowsAreReportedFromEitherEnd() {
    QTemporaryDir dir;
    Settings settings(iniIn(dir));
    WindowGroup group(settings);
    auto player = windowAt(QRect(200, 200, 400, 300));
    auto equalizer = windowAt(QRect(200, 500, 400, 100)); // touches the player's bottom
    auto playlist = windowAt(QRect(900, 200, 300, 300));  // far away
    group.add("player", player.get());
    group.add("equalizer", equalizer.get());
    group.add("playlist", playlist.get());

    QCOMPARE(group.dockedWith("player"), (QStringList{"equalizer"}));
    QCOMPARE(group.dockedWith("equalizer"), (QStringList{"player"}));
    QVERIFY(group.dockedWith("playlist").isEmpty());
    QVERIFY(group.dockedWith("nobody").isEmpty());
}

void TestWindowGroup::aMoveCarriesTheDockedGroup() {
    QTemporaryDir dir;
    Settings settings(iniIn(dir));
    WindowGroup group(settings);
    auto player = windowAt(QRect(200, 200, 400, 300));
    auto equalizer = windowAt(QRect(200, 500, 400, 100));
    auto playlist = windowAt(QRect(900, 200, 300, 300));
    group.add("player", player.get());
    group.add("equalizer", equalizer.get());
    group.add("playlist", playlist.get());

    QVERIFY(group.beginMove("player"));
    QVERIFY(group.moving());
    group.moveTo(m_origin + QPoint(50, 30));
    group.endMove();
    QVERIFY(!group.moving());

    QCOMPARE(player->position(), QPoint(250, 230));
    QCOMPARE(equalizer->position(), QPoint(250, 530)); // still flush under the player
    QCOMPARE(playlist->position(), QPoint(900, 200));  // not docked: stays
}

void TestWindowGroup::aMoveAloneLeavesTheGroup() {
    QTemporaryDir dir;
    Settings settings(iniIn(dir));
    WindowGroup group(settings);
    auto player = windowAt(QRect(200, 200, 400, 300));
    auto equalizer = windowAt(QRect(200, 500, 400, 100));
    group.add("player", player.get());
    group.add("equalizer", equalizer.get());

    QVERIFY(group.beginMove("equalizer", true));
    group.moveTo(m_origin + QPoint(0, 150));
    group.endMove();

    QCOMPARE(equalizer->position(), QPoint(200, 650));
    QCOMPARE(player->position(), QPoint(200, 200));
    QVERIFY(group.dockedWith("player").isEmpty()); // no longer docked
}

void TestWindowGroup::aKeyboardStepMovesTheGroupWithoutSnapping() {
    QTemporaryDir dir;
    Settings settings(iniIn(dir));
    WindowGroup group(settings);
    auto player = windowAt(QRect(200, 200, 400, 300));
    auto equalizer = windowAt(QRect(200, 500, 400, 100));
    auto playlist = windowAt(QRect(620, 100, 150, 100)); // 30 px from the screen's right edge
    group.add("player", player.get());
    group.add("equalizer", equalizer.get());
    group.add("playlist", playlist.get());

    QVERIFY(group.nudge("player", 16, 0));
    QVERIFY(!group.moving()); // a step is one go: nothing is left begun
    QCOMPARE(player->position(), QPoint(216, 200));
    QCOMPARE(equalizer->position(), QPoint(216, 500)); // the docked window goes with it
    QCOMPARE(playlist->position(), QPoint(620, 100));

    // 5 px from the screen's edge is within the snapping reach of a drag, but a step is exact.
    QVERIFY(group.nudge("playlist", 25, 0));
    QCOMPARE(playlist->position(), QPoint(645, 100));
}

void TestWindowGroup::aKeyboardStepCanBeRefusedOrAlone() {
    QTemporaryDir dir;
    Settings settings(iniIn(dir));
    WindowGroup group(settings);
    auto player = windowAt(QRect(200, 200, 400, 300));
    auto equalizer = windowAt(QRect(200, 500, 400, 100));
    group.add("player", player.get());
    group.add("equalizer", equalizer.get());

    QVERIFY(group.nudge("equalizer", 0, 16, true));
    QCOMPARE(equalizer->position(), QPoint(200, 516));
    QCOMPARE(player->position(), QPoint(200, 200));

    // Far off every screen: refused, nothing moves.
    QVERIFY(!group.nudge("player", 100000, 0));
    QCOMPARE(player->position(), QPoint(200, 200));
    // Unknown window.
    QVERIFY(!group.nudge("nobody", 1, 1));
    // Not while a pointer move is going on.
    QVERIFY(group.beginMove("player"));
    QVERIFY(!group.nudge("player", 16, 0));
    group.endMove();
}

void TestWindowGroup::theWindowsFollowTheCursorFromWhereTheMoveBegan() {
    QTemporaryDir dir;
    Settings settings(iniIn(dir));
    WindowGroup group(settings);
    auto window = windowAt(QRect(300, 300, 200, 100));
    group.add("player", window.get());

    QVERIFY(group.beginMove("player"));
    group.moveTo(m_origin + QPoint(100, 100));
    group.moveTo(m_origin + QPoint(-40, 25));
    // The second step is measured from the start, not from the first: no drift.
    QCOMPARE(window->position(), QPoint(260, 325));
    group.endMove();
    // Moves after the end do nothing.
    group.moveTo(m_origin + QPoint(500, 500));
    QCOMPARE(window->position(), QPoint(260, 325));
}

void TestWindowGroup::aWindowSticksToAnotherOneWithinReach() {
    QTemporaryDir dir;
    Settings settings(iniIn(dir));
    WindowGroup group(settings);
    auto player = windowAt(QRect(300, 200, 400, 300));
    auto playlist = windowAt(QRect(300, 700, 400, 200));
    group.add("player", player.get());
    group.add("playlist", playlist.get());

    QVERIFY(group.beginMove("playlist"));
    group.moveTo(m_origin + QPoint(4, -190)); // 4 px right of the player's edge, 10 px under it
    group.endMove();
    QCOMPARE(playlist->position(),
             QPoint(300, 500)); // flush: left edges lined up, under the player

    // Dropped farther than the reach, it stays where the cursor put it.
    QVERIFY(group.beginMove("playlist"));
    group.moveTo(m_origin + QPoint(0, 60));
    group.endMove();
    QCOMPARE(playlist->position(), QPoint(300, 560));
}

void TestWindowGroup::aWindowSticksToTheEdgeOfTheScreen() {
    QTemporaryDir dir;
    Settings settings(iniIn(dir));
    WindowGroup group(settings);
    const QRect area = QGuiApplication::primaryScreen()->availableGeometry();
    if (!area.isValid() || area.width() < 600 || area.height() < 400) {
        QSKIP("no screen to speak of");
    }
    // At the bottom right (the offscreen platform keeps a window 2 px off the top left corner).
    const QSize size(200, 100);
    auto window =
        windowAt(QRect(area.right() + 1 - size.width() - 40, area.bottom() + 1 - size.height() - 40,
                       size.width(), size.height()));
    group.add("player", window.get());

    QVERIFY(group.beginMove("player"));
    group.moveTo(m_origin + QPoint(33, 35)); // 7 px from the right edge, 5 px from the bottom
    group.endMove();
    QCOMPARE(window->position(),
             QPoint(area.right() + 1 - size.width(), area.bottom() + 1 - size.height()));
}

void TestWindowGroup::aMoveNeedsAShownWindowAndOnlyOneAtATime() {
    QTemporaryDir dir;
    Settings settings(iniIn(dir));
    WindowGroup group(settings);
    QWindow hidden;
    hidden.setGeometry(QRect(100, 100, 200, 100));
    auto shown = windowAt(QRect(500, 100, 200, 100));
    group.add("equalizer", &hidden);
    group.add("player", shown.get());

    QVERIFY(!group.beginMove("equalizer")); // not shown
    QVERIFY(!group.beginMove("nobody"));
    QVERIFY(group.beginMove("player"));
    QVERIFY(!group.beginMove("player")); // one move at a time
    group.endMove();
    group.endMove(); // harmless
    QVERIFY(group.beginMove("player"));
    group.endMove();
}

void TestWindowGroup::aWindowThatLeavesTheGroupIsNotMovedAnymore() {
    QTemporaryDir dir;
    Settings settings(iniIn(dir));
    WindowGroup group(settings);
    auto player = windowAt(QRect(200, 200, 400, 300));
    auto equalizer = windowAt(QRect(200, 500, 400, 100));
    group.add("player", player.get());
    group.add("equalizer", equalizer.get());

    QVERIFY(group.beginMove("player"));
    group.remove("equalizer"); // closed in the middle of the move
    equalizer.reset();
    group.moveTo(m_origin + QPoint(10, 10));
    group.endMove();
    QCOMPARE(player->position(), QPoint(210, 210));

    // Removing the window being moved ends the move.
    QVERIFY(group.beginMove("player"));
    group.remove("player");
    QVERIFY(!group.moving());
}

void TestWindowGroup::restoreWithNothingSavedUsesTheDefaults() {
    QTemporaryDir dir;
    Settings settings(iniIn(dir));
    WindowGroup group(settings);
    const QRect area = QGuiApplication::primaryScreen()->availableGeometry();
    auto window = windowAt(QRect(0, 0, 100, 100));
    group.add("equalizer", window.get());
    group.restore("equalizer", QSize(300, 180), area.topLeft() + QPoint(70, 80));
    QCOMPARE(window->size(), QSize(300, 180));
    QCOMPARE(window->position(), area.topLeft() + QPoint(70, 80));
}

void TestWindowGroup::restoreAppliesTheSavedPlacement() {
    QTemporaryDir dir;
    const QScreen* screen = QGuiApplication::primaryScreen();
    {
        Settings settings(iniIn(dir));
        settings.setWindowPlacement(QStringLiteral("playlist"),
                                    {screen->name(), QPoint(120, 60), QSize(330, 420)});
    }
    Settings settings(iniIn(dir));
    WindowGroup group(settings);
    auto window = windowAt(QRect(0, 0, 100, 100));
    group.add("playlist", window.get());
    // The default place is not used: the module was left somewhere.
    group.restore("playlist", QSize(300, 180), QPoint(1, 1));
    QCOMPARE(window->size(), QSize(330, 420));
    QCOMPARE(window->position(), screen->geometry().topLeft() + QPoint(120, 60));
}

void TestWindowGroup::aMovedModuleWindowIsWrittenAndThePlayerIsNot() {
    QTemporaryDir dir;
    const QRect area = QGuiApplication::primaryScreen()->availableGeometry();
    Settings settings(iniIn(dir));
    WindowGroup group(settings);
    auto player = windowAt(QRect(area.topLeft() + QPoint(100, 100), QSize(400, 300)));
    auto equalizer = windowAt(QRect(area.topLeft() + QPoint(100, 400), QSize(400, 100)));
    group.add("player", player.get());
    group.add("equalizer", equalizer.get());
    group.restore("equalizer", QSize(400, 100), area.topLeft() + QPoint(100, 400));
    group.restore("player", QSize(400, 300), area.topLeft() + QPoint(100, 100)); // not remembered

    QVERIFY(group.beginMove("player"));
    group.moveTo(m_origin + QPoint(20, 30));
    group.endMove();

    // Written 400 ms after the last move.
    QTRY_VERIFY_WITH_TIMEOUT(settings.windowPlacement("equalizer").offset.has_value(), 2000);
    const WindowPlacement saved = settings.windowPlacement("equalizer");
    QCOMPARE(saved.size, QSize(400, 100));
    QCOMPARE(*saved.offset,
             equalizer->position() - QGuiApplication::primaryScreen()->geometry().topLeft());
    QCOMPARE(*saved.offset, area.topLeft() + QPoint(120, 430) -
                                QGuiApplication::primaryScreen()->geometry().topLeft());
    // The player's placement is WindowMemory's business.
    QVERIFY(!settings.windowPlacement("player").size.isValid());
}

void TestWindowGroup::restoreKeepsToTheWindowsLimits() {
    QTemporaryDir dir;
    Settings settings(iniIn(dir));
    WindowGroup group(settings);
    auto window = windowAt(QRect(0, 0, 100, 100));
    window->setMinimumSize(QSize(360, 170));
    window->setMaximumSize(QSize(kNoLimit, 170));
    group.add("equalizer", window.get());
    group.restore("equalizer", QSize(200, 500), QPoint(50, 50));
    QCOMPARE(window->size(), QSize(360, 170));
}

void TestWindowGroup::withoutPositioningOnlyTheSizeIsRemembered() {
    QTemporaryDir dir;
    Settings settings(iniIn(dir));
    WindowGroup group(settings);
    group.setPositioning(false);
    auto window = windowAt(QRect(10, 20, 100, 100));
    group.add("playlist", window.get());
    group.restore("playlist", QSize(300, 250), QPoint(400, 400));
    QCOMPARE(window->size(), QSize(300, 250));
    QCOMPARE(window->position(), QPoint(10, 20)); // left to the window manager

    window->resize(310, 260);
    group.flush();
    QTRY_VERIFY_WITH_TIMEOUT(settings.windowPlacement("playlist").size.isValid(), 2000);
    QCOMPARE(settings.windowPlacement("playlist").size, QSize(310, 260));
    QVERIFY(!settings.windowPlacement("playlist").offset.has_value());
}

void TestWindowGroup::aHiddenWindowIsNotWritten() {
    QTemporaryDir dir;
    Settings settings(iniIn(dir));
    WindowGroup group(settings);
    auto window = windowAt(QRect(100, 100, 300, 200));
    group.add("equalizer", window.get());
    group.restore("equalizer", QSize(300, 200), QPoint(100, 100));
    window->hide();
    window->resize(500, 500);
    group.flush();
    QTest::qWait(600);
    QVERIFY(!settings.windowPlacement("equalizer").size.isValid());
}

QTEST_MAIN(TestWindowGroup)
#include "test_windowgroup.moc"

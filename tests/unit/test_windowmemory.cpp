#include "settings/Settings.h"
#include "ui/WindowMemory.h"

#include <QGuiApplication>
#include <QScreen>
#include <QTemporaryDir>
#include <QWindow>
#include <QtTest>

#include <memory>

using pulse::settings::Settings;
using pulse::settings::WindowPlacement;
using pulse::ui::WindowMemory;

namespace {

constexpr int kNoLimit = 16777215; // QWIDGETSIZE_MAX

QString iniIn(const QTemporaryDir& dir) {
    return dir.filePath(QStringLiteral("pulse.ini"));
}

} // namespace

class TestWindowMemory : public QObject {
    Q_OBJECT

private slots:
    void restoreWithNothingSavedUsesTheDefaultSize();
    void restoreAppliesTheSavedSizeAndPosition();
    void aMovedWindowIsWrittenOnceTheMovesStop();
    void nothingIsWrittenBeforeRestoreOrAfterPause();
    void pauseWritesTheOldModeAndEachModeKeepsItsOwnPlacement();
    void restoreKeepsToTheWindowsLimits();
    void aScreenThatIsGoneBringsTheWindowBackToThePrimaryOne();
    void withoutPositioningOnlyTheSizeIsRemembered();
    void aHiddenWindowIsNotWritten();
    void aPendingWriteIsFlushedAtExit();
};

void TestWindowMemory::restoreWithNothingSavedUsesTheDefaultSize() {
    QTemporaryDir dir;
    Settings settings(iniIn(dir));
    WindowMemory memory(settings);
    QWindow window;
    window.setMinimumSize(QSize(100, 100));
    memory.setWindow(&window);
    memory.restore(QSize(320, 240));
    QCOMPARE(window.size(), QSize(320, 240));
}

void TestWindowMemory::restoreAppliesTheSavedSizeAndPosition() {
    QTemporaryDir dir;
    const QScreen* screen = QGuiApplication::primaryScreen();
    {
        Settings settings(iniIn(dir));
        settings.setWindowPlacement(QStringLiteral("stacked"),
                                    {screen->name(), QPoint(30, 40), QSize(300, 250)});
    }
    Settings settings(iniIn(dir));
    WindowMemory memory(settings);
    QWindow window;
    memory.setWindow(&window);
    memory.setMode(QStringLiteral("stacked"));
    memory.restore(QSize(100, 100));
    QCOMPARE(window.size(), QSize(300, 250));
    QCOMPARE(window.position(), screen->geometry().topLeft() + QPoint(30, 40));
}

void TestWindowMemory::aMovedWindowIsWrittenOnceTheMovesStop() {
    QTemporaryDir dir;
    Settings settings(iniIn(dir));
    WindowMemory memory(settings);
    QWindow window;
    window.show();
    memory.setWindow(&window);
    memory.restore(QSize(200, 200));
    QVERIFY(!settings.windowPlacement(QStringLiteral("stacked")).size.isValid());

    window.resize(280, 260);
    window.setPosition(50, 60);
    window.resize(290, 270); // a drag is many events: one write
    QVERIFY(!settings.windowPlacement(QStringLiteral("stacked")).size.isValid());
    QTRY_VERIFY_WITH_TIMEOUT(settings.windowPlacement(QStringLiteral("stacked")).size.isValid(),
                             2000);
    const WindowPlacement saved = settings.windowPlacement(QStringLiteral("stacked"));
    QCOMPARE(saved.size, QSize(290, 270));
    QCOMPARE(saved.screen, window.screen()->name());
    QCOMPARE(saved.offset,
             std::optional<QPoint>(QPoint(50, 60) - window.screen()->geometry().topLeft()));
}

void TestWindowMemory::nothingIsWrittenBeforeRestoreOrAfterPause() {
    QTemporaryDir dir;
    Settings settings(iniIn(dir));
    WindowMemory memory(settings);
    QWindow window;
    window.show();
    memory.setWindow(&window);
    window.resize(210, 220); // not following yet
    QTest::qWait(WindowMemory::kSaveDelayMs + 200);
    QVERIFY(!settings.windowPlacement(QStringLiteral("stacked")).size.isValid());

    memory.restore(QSize(200, 200));
    memory.pause(); // writes what is there now...
    QCOMPARE(settings.windowPlacement(QStringLiteral("stacked")).size, QSize(200, 200));
    window.resize(333, 222); // ...and then stops following
    QTest::qWait(WindowMemory::kSaveDelayMs + 200);
    QCOMPARE(settings.windowPlacement(QStringLiteral("stacked")).size, QSize(200, 200));
}

void TestWindowMemory::pauseWritesTheOldModeAndEachModeKeepsItsOwnPlacement() {
    QTemporaryDir dir;
    Settings settings(iniIn(dir));
    WindowMemory memory(settings);
    QWindow window;
    window.show();
    memory.setWindow(&window);
    memory.setMode(QStringLiteral("stacked"));
    memory.restore(QSize(400, 500));
    window.resize(410, 520);

    // The way Main.qml changes mode.
    memory.pause();
    window.setMinimumSize(QSize(300, 80));
    window.setMaximumSize(QSize(1000, 80));
    memory.setMode(QStringLiteral("mini"));
    memory.restore(QSize(380, 80));
    QCOMPARE(window.size(), QSize(380, 80));
    window.resize(450, 80);

    memory.pause();
    window.setMinimumSize(QSize(0, 0));
    window.setMaximumSize(QSize(kNoLimit, kNoLimit));
    memory.setMode(QStringLiteral("stacked"));
    memory.restore(QSize(1, 1));
    QCOMPARE(window.size(), QSize(410, 520)); // the stacked window is back as it was left
    memory.pause();
    QCOMPARE(settings.windowPlacement(QStringLiteral("mini")).size, QSize(450, 80));
    QCOMPARE(settings.windowPlacement(QStringLiteral("stacked")).size, QSize(410, 520));
}

void TestWindowMemory::restoreKeepsToTheWindowsLimits() {
    QTemporaryDir dir;
    {
        Settings settings(iniIn(dir));
        settings.setWindowPlacement(QStringLiteral("mini"),
                                    {QString(), std::nullopt, QSize(500, 300)});
    }
    Settings settings(iniIn(dir));
    WindowMemory memory(settings);
    QWindow window;
    window.setMinimumSize(QSize(340, 84));
    window.setMaximumSize(QSize(kNoLimit, 84));
    memory.setWindow(&window);
    memory.setMode(QStringLiteral("mini"));
    memory.restore(QSize(400, 84));
    QCOMPARE(window.size(), QSize(500, 84)); // the strip's height wins over the saved one
}

void TestWindowMemory::aScreenThatIsGoneBringsTheWindowBackToThePrimaryOne() {
    QTemporaryDir dir;
    {
        Settings settings(iniIn(dir));
        settings.setWindowPlacement(
            QStringLiteral("stacked"),
            {QStringLiteral("NO-SUCH-SCREEN"), QPoint(5000, 5000), QSize(200, 100)});
    }
    Settings settings(iniIn(dir));
    WindowMemory memory(settings);
    QWindow window;
    memory.setWindow(&window);
    memory.setMode(QStringLiteral("stacked"));
    memory.restore(QSize(100, 100));
    const QRect area = QGuiApplication::primaryScreen()->availableGeometry();
    QVERIFY(area.contains(QRect(window.position(), window.size())));
}

void TestWindowMemory::withoutPositioningOnlyTheSizeIsRemembered() {
    QTemporaryDir dir;
    Settings settings(iniIn(dir));
    WindowMemory memory(settings);
    memory.setPositioning(false); // Wayland
    QWindow window;
    window.show();
    memory.setWindow(&window);
    memory.restore(QSize(222, 333));
    memory.save();
    const WindowPlacement saved = settings.windowPlacement(QStringLiteral("stacked"));
    QCOMPARE(saved.size, QSize(222, 333));
    QVERIFY(!saved.offset.has_value());

    // And a saved position is not applied.
    settings.setWindowPlacement(QStringLiteral("stacked"),
                                {saved.screen, QPoint(77, 66), QSize(250, 250)});
    window.setPosition(10, 10);
    memory.restore(QSize(1, 1));
    QCOMPARE(window.size(), QSize(250, 250));
    QCOMPARE(window.position(), QPoint(10, 10));
}

void TestWindowMemory::aHiddenWindowIsNotWritten() {
    QTemporaryDir dir;
    Settings settings(iniIn(dir));
    WindowMemory memory(settings);
    QWindow window; // never shown
    memory.setWindow(&window);
    memory.restore(QSize(200, 200));
    memory.save();
    QVERIFY(!settings.windowPlacement(QStringLiteral("stacked")).size.isValid());
}

void TestWindowMemory::aPendingWriteIsFlushedAtExit() {
    QTemporaryDir dir;
    Settings settings(iniIn(dir));
    WindowMemory memory(settings);
    QWindow window;
    window.show();
    memory.setWindow(&window);
    memory.restore(QSize(200, 200));
    window.resize(240, 260);
    QCoreApplication::processEvents(); // the platform reports the new geometry
    QVERIFY(!settings.windowPlacement(QStringLiteral("stacked")).size.isValid());
    memory.flush(); // what the application does as it quits
    QCOMPARE(settings.windowPlacement(QStringLiteral("stacked")).size, QSize(240, 260));
}

QTEST_MAIN(TestWindowMemory)
#include "test_windowmemory.moc"

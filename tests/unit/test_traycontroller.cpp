#include "ui/TrayController.h"

#include <QGuiApplication>
#include <QSignalSpy>
#include <QtTest>

#include <memory>

using pulse::ui::TrayController;

namespace {

/// A controller whose icon is wanted and really there, and that closes into it.
void setUpIcon(TrayController& tray, bool closeToTray) {
    tray.setIconWanted(true);
    tray.setAvailable(true);
    tray.setCloseToTray(closeToTray);
}

} // namespace

class TestTrayController : public QObject {
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void nothingIsHiddenWithoutAnIcon();
    void anIconThatIsWantedAndAvailableCanHideTheWindow();
    void aClickOnTheIconTogglesTheWindow();
    void showingAsksForTheWindowToComeToTheFront();
    void aCloseQuitsUnlessTheIconIsThereAndCloseToTrayIsOn();
    void aCloseWithCloseToTrayHidesTheWindow();
    void theIconGoingAwayBringsTheWindowBack();
    void theCloseToTrayOptionDoesNotNeedTheWindowToBeShown();
    void theProgramDoesNotQuitOnTheLastWindowWhileHiddenOrHiding();
    void theApplicationSettingIsPutBackWhenTheControllerGoes();
    void aClosingSessionIsNeverRefused();
    void quitIsPassedOn();
    void changedIsEmittedOnEveryStateChange();
};

void TestTrayController::init() {
    QGuiApplication::setQuitOnLastWindowClosed(true);
}

void TestTrayController::cleanup() {
    QGuiApplication::setQuitOnLastWindowClosed(true);
}

void TestTrayController::nothingIsHiddenWithoutAnIcon() {
    TrayController tray(nullptr);
    QVERIFY(!tray.iconShown());
    QVERIFY(!tray.hideWindow()); // nothing to bring it back
    QVERIFY(!tray.windowHidden());

    tray.setIconWanted(true); // wanted, but the desktop has no notification area
    QVERIFY(!tray.iconShown());
    QVERIFY(!tray.hideWindow());
    tray.setIconWanted(false);
    tray.setAvailable(true); // there is one, but the user does not want the icon
    QVERIFY(!tray.iconShown());
    QVERIFY(!tray.hideWindow());
    QVERIFY(!tray.windowHidden());

    tray.toggleWindow(); // a click that cannot reach anything
    QVERIFY(!tray.windowHidden());
}

void TestTrayController::anIconThatIsWantedAndAvailableCanHideTheWindow() {
    TrayController tray(nullptr);
    setUpIcon(tray, false);
    QVERIFY(tray.iconShown());
    QSignalSpy hidden(&tray, &TrayController::windowHiddenChanged);
    QVERIFY(tray.hideWindow());
    QVERIFY(tray.windowHidden());
    QCOMPARE(hidden.count(), 1);
    QVERIFY(tray.hideWindow()); // already hidden: still fine, no second signal
    QCOMPARE(hidden.count(), 1);
    tray.showWindow();
    QVERIFY(!tray.windowHidden());
    QCOMPARE(hidden.count(), 2);
}

void TestTrayController::aClickOnTheIconTogglesTheWindow() {
    TrayController tray(nullptr);
    setUpIcon(tray, false);
    tray.toggleWindow();
    QVERIFY(tray.windowHidden());
    tray.toggleWindow();
    QVERIFY(!tray.windowHidden());
    tray.toggleWindow();
    QVERIFY(tray.windowHidden());
}

void TestTrayController::showingAsksForTheWindowToComeToTheFront() {
    TrayController tray(nullptr);
    setUpIcon(tray, false);
    QSignalSpy shown(&tray, &TrayController::showRequested);
    tray.showWindow(); // not hidden: it still comes to the front (a click on a window behind
                       // another)
    QCOMPARE(shown.count(), 1);
    tray.hideWindow();
    QCOMPARE(shown.count(), 1);
    tray.showWindow();
    QCOMPARE(shown.count(), 2);
}

void TestTrayController::aCloseQuitsUnlessTheIconIsThereAndCloseToTrayIsOn() {
    TrayController tray(nullptr);
    QVERIFY(!tray.closeRequested()); // nothing set

    setUpIcon(tray, false); // icon, but closing is not asked to hide
    QVERIFY(!tray.hideOnClose());
    QVERIFY(!tray.closeRequested());
    QVERIFY(!tray.windowHidden());

    tray.setCloseToTray(true);
    tray.setAvailable(false); // closing should hide, but there is no notification area: it quits
    QVERIFY(!tray.hideOnClose());
    QVERIFY(!tray.closeRequested());

    tray.setAvailable(true);
    tray.setIconWanted(false); // the user turned the icon off
    QVERIFY(!tray.hideOnClose());
    QVERIFY(!tray.closeRequested());
    QVERIFY(!tray.windowHidden());
}

void TestTrayController::aCloseWithCloseToTrayHidesTheWindow() {
    TrayController tray(nullptr);
    setUpIcon(tray, true);
    QVERIFY(tray.hideOnClose());
    QSignalSpy hidden(&tray, &TrayController::windowHiddenChanged);
    QVERIFY(tray.closeRequested()); // refused: hidden instead
    QVERIFY(tray.windowHidden());
    QCOMPARE(hidden.count(), 1);
    tray.showWindow();
    QVERIFY(!tray.windowHidden());
    QVERIFY(tray.closeRequested()); // and again
    QVERIFY(tray.windowHidden());
}

void TestTrayController::theIconGoingAwayBringsTheWindowBack() {
    {
        // Turned off in the menu while the window is in the icon.
        TrayController tray(nullptr);
        setUpIcon(tray, true);
        tray.hideWindow();
        QSignalSpy hidden(&tray, &TrayController::windowHiddenChanged);
        QSignalSpy shown(&tray, &TrayController::showRequested);
        tray.setIconWanted(false);
        QVERIFY(!tray.windowHidden());
        QCOMPARE(hidden.count(), 1);
        QCOMPARE(shown.count(), 1); // and raised
    }
    {
        // The panel that holds the icon went away (and no longer answers).
        TrayController tray(nullptr);
        setUpIcon(tray, false);
        tray.hideWindow();
        tray.setAvailable(false);
        QVERIFY(!tray.windowHidden());
        // When it is back the window is not hidden again by itself.
        tray.setAvailable(true);
        QVERIFY(!tray.windowHidden());
    }
}

void TestTrayController::theCloseToTrayOptionDoesNotNeedTheWindowToBeShown() {
    // Turning the option off while hidden leaves the window hidden (the icon is still there).
    TrayController tray(nullptr);
    setUpIcon(tray, true);
    tray.hideWindow();
    tray.setCloseToTray(false);
    QVERIFY(tray.windowHidden());
    QVERIFY(tray.iconShown());
}

void TestTrayController::theProgramDoesNotQuitOnTheLastWindowWhileHiddenOrHiding() {
    TrayController tray(nullptr);
    QVERIFY(QGuiApplication::quitOnLastWindowClosed());

    setUpIcon(tray, false); // icon only: closing the window still quits, as before
    QVERIFY(QGuiApplication::quitOnLastWindowClosed());

    tray.setCloseToTray(true); // a close would now hide the window: it must not end the program
    QVERIFY(!QGuiApplication::quitOnLastWindowClosed());
    tray.setCloseToTray(false);
    QVERIFY(QGuiApplication::quitOnLastWindowClosed());

    tray.hideWindow(); // hidden from the menu: the program stays
    QVERIFY(!QGuiApplication::quitOnLastWindowClosed());
    tray.showWindow();
    QVERIFY(QGuiApplication::quitOnLastWindowClosed());

    // The icon goes while hidden: window back, the usual behaviour back.
    tray.hideWindow();
    tray.setIconWanted(false);
    QVERIFY(QGuiApplication::quitOnLastWindowClosed());
}

void TestTrayController::theApplicationSettingIsPutBackWhenTheControllerGoes() {
    QGuiApplication::setQuitOnLastWindowClosed(true);
    {
        TrayController tray(nullptr);
        setUpIcon(tray, true);
        QVERIFY(!QGuiApplication::quitOnLastWindowClosed());
    }
    QVERIFY(QGuiApplication::quitOnLastWindowClosed());
}

void TestTrayController::aClosingSessionIsNeverRefused() {
    TrayController tray(nullptr);
    setUpIcon(tray, true);
    tray.hideWindow();
    QSignalSpy shown(&tray, &TrayController::showRequested);
    tray.setSessionEnding(); // the system is about to log out
    QVERIFY(!tray.windowHidden());
    QCOMPARE(shown.count(), 1);
    QVERIFY(!tray.hideOnClose());
    QVERIFY(!tray.closeRequested()); // a close is a close
    QVERIFY(!tray.hideWindow());
    QVERIFY(QGuiApplication::quitOnLastWindowClosed());
}

void TestTrayController::quitIsPassedOn() {
    TrayController tray(nullptr);
    QSignalSpy quit(&tray, &TrayController::quitRequested);
    tray.quit();
    QCOMPARE(quit.count(), 1);
}

void TestTrayController::changedIsEmittedOnEveryStateChange() {
    TrayController tray(nullptr);
    QSignalSpy changed(&tray, &TrayController::changed);
    tray.setIconWanted(true);
    QCOMPARE(changed.count(), 1);
    tray.setIconWanted(true); // same value: nothing
    QCOMPARE(changed.count(), 1);
    tray.setAvailable(true);
    tray.setCloseToTray(true);
    QCOMPARE(changed.count(), 3);
    tray.hideWindow();
    QCOMPARE(changed.count(), 4);
}

QTEST_MAIN(TestTrayController)
#include "test_traycontroller.moc"

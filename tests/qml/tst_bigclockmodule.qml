// The Big Clock module, run by qmltestrunner against stand-ins for the C++ singletons (`PlayerController` says where the
// player is, `Settings` holds the choice between the time elapsed and the time left, `DisplayFormat` makes the text).
import QtQuick
import QtTest
import Pulse.Ui
import Pulse.Settings

TestCase {
    id: tc
    name: "BigClockModule"; when: windowShown; width: 520; height: 300; visible: true

    BigClockModule {
        id: module
        x: 0; y: 0; width: 520
    }

    SignalSpy { id: shadeSpy; target: module; signalName: "shadeToggled" }
    SignalSpy { id: closeSpy; target: module; signalName: "closeRequested" }

    function init() {
        PlayerController.hasMedia = true
        PlayerController.duration = 240
        PlayerController.position = 67.9
        Settings.showRemainingTime = false
        module.shaded = false
        module.width = 520
        shadeSpy.clear()
        closeSpy.clear()
    }

    function test_showsTheTimeElapsed() {
        compare(module.digits.text, "01:07") // seconds truncated: never ahead of the sound
        compare(module.caption.text, "Time elapsed")
        compare(module.moduleHeader.title, "Big clock")
    }

    function test_followsThePlayer() {
        PlayerController.position = 125
        compare(module.digits.text, "02:05")
    }

    function test_theTimeLeftIsTheSameSettingAsThePlayersCounter() {
        Settings.showRemainingTime = true
        compare(module.digits.text, "-02:53") // 240 - 67.9 = 172.1, rounded up
        compare(module.caption.text, "Time remaining")
    }

    function test_aClickSwitchesBetweenElapsedAndRemaining() {
        mouseClick(module.panel)
        compare(Settings.showRemainingTime, true)
        compare(module.digits.text, "-02:53")
        mouseClick(module.panel)
        compare(Settings.showRemainingTime, false)
    }

    function test_enterAndSpaceSwitchOnceFocused() {
        module.panel.forceActiveFocus()
        keyClick(Qt.Key_Return)
        compare(Settings.showRemainingTime, true)
        keyClick(Qt.Key_Space)
        compare(Settings.showRemainingTime, false)
    }

    function test_unknownLengthShowsDashesWhenCountingDown() {
        PlayerController.duration = 0
        Settings.showRemainingTime = true
        compare(module.digits.text, "--:--")
    }

    function test_noTrackLoadedDimsTheDigits() {
        const lit = module.digits.color.toString()
        PlayerController.hasMedia = false
        verify(module.digits.color.toString() !== lit)
    }

    function test_theDigitsShrinkInsteadOfOverflowing() {
        module.width = 160
        verify(module.digits.contentWidth <= module.digits.width)
        module.width = 520
        verify(module.digits.font.pixelSize >= 40) // plenty of room: as large as the height allows
    }

    function test_shadedIsJustTheStrip() {
        const open = module.implicitHeight
        module.shaded = true
        verify(!module.panel.visible)
        compare(module.implicitHeight, module.moduleHeader.implicitHeight)
        verify(open > module.implicitHeight)
    }

    function test_headerButtonsAskTheOwner() {
        mouseClick(module.moduleHeader.shadeButton)
        compare(shadeSpy.count, 1)
        mouseClick(module.moduleHeader.closeButton)
        compare(closeSpy.count, 1)
    }
}

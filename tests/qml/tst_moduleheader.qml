// The strip at the top of a stacked module, and how the equaliser and the playlist behave under it: rolled out
// or shaded (`shaded` comes in, `shadeToggled` / `closeRequested` go out), run by qmltestrunner against stand-ins
// for the C++ singletons.
import QtQuick
import QtTest
import Pulse.Ui

TestCase {
    id: tc
    name: "ModuleHeader"; when: windowShown; width: 520; height: 600; visible: true

    ModuleHeader {
        id: strip
        x: 0; y: 0; width: 520
        title: "Equalizer"
    }
    EqualizerModule {
        id: eq
        x: 0; y: 40; width: 520
    }
    PlaylistModule {
        id: pl
        x: 0; y: 300; width: 520
    }

    SignalSpy { id: shadeSpy; target: strip; signalName: "shadeToggled" }
    SignalSpy { id: closeSpy; target: strip; signalName: "closeRequested" }
    SignalSpy { id: startSpy; target: strip; signalName: "moveStarted" }
    SignalSpy { id: deltaSpy; target: strip; signalName: "moveDelta" }
    SignalSpy { id: finishSpy; target: strip; signalName: "moveFinished" }
    SignalSpy { id: stepSpy; target: strip; signalName: "moveStepped" }
    SignalSpy { id: eqStartSpy; target: eq; signalName: "moveStarted" }
    SignalSpy { id: eqFinishSpy; target: eq; signalName: "moveFinished" }
    SignalSpy { id: plStartSpy; target: pl; signalName: "moveStarted" }
    SignalSpy { id: plFinishSpy; target: pl; signalName: "moveFinished" }
    SignalSpy { id: eqShadeSpy; target: eq; signalName: "shadeToggled" }
    SignalSpy { id: eqCloseSpy; target: eq; signalName: "closeRequested" }
    SignalSpy { id: plShadeSpy; target: pl; signalName: "shadeToggled" }
    SignalSpy { id: plCloseSpy; target: pl; signalName: "closeRequested" }

    function init() {
        strip.shaded = false
        eq.shaded = false
        pl.shaded = false
        strip.lastTapTime = 0
        shadeSpy.clear(); closeSpy.clear()
        startSpy.clear(); deltaSpy.clear(); finishSpy.clear()
        eqStartSpy.clear(); eqFinishSpy.clear(); plStartSpy.clear(); plFinishSpy.clear()
        eqShadeSpy.clear(); eqCloseSpy.clear()
        plShadeSpy.clear(); plCloseSpy.clear()
    }

    function test_buttonsAskTheOwner() {
        mouseClick(strip.shadeButton)
        compare(shadeSpy.count, 1)
        compare(closeSpy.count, 0)
        mouseClick(strip.closeButton)
        compare(closeSpy.count, 1)
        compare(shadeSpy.count, 1)
    }
    function test_theStripKeepsNoStateOfItsOwn() {
        mouseClick(strip.shadeButton)
        compare(strip.shaded, false)   // the owner flips `shaded`; the strip only asks
    }
    function test_buttonNamesFollowTheState() {
        compare(strip.shadeButton.accessibleName, "Roll up: Equalizer")
        compare(strip.shadeButton.iconName, "chevron-up")
        strip.shaded = true
        compare(strip.shadeButton.accessibleName, "Roll down: Equalizer")
        compare(strip.shadeButton.iconName, "chevron-down")
        compare(strip.closeButton.accessibleName, "Hide: Equalizer")
    }
    function test_doubleClickOnTheNameShades() {
        strip.lastTapTime = 0
        mouseClick(strip, 60, strip.height / 2)
        compare(shadeSpy.count, 0)         // one click is not enough
        mouseClick(strip, 60, strip.height / 2)
        compare(shadeSpy.count, 1)
        mouseClick(strip, 60, strip.height / 2)
        compare(shadeSpy.count, 1)         // the pair is used up: a third click starts a new one
    }
    function test_twoQuickClicksOnTwoButtonsAreNotADoubleClick() {
        mouseClick(strip.closeButton)
        mouseClick(strip.closeButton)
        compare(shadeSpy.count, 0)
        compare(closeSpy.count, 2)
        // Shade, then hide at once: one of each.
        closeSpy.clear()
        mouseClick(strip.shadeButton)
        mouseClick(strip.closeButton)
        compare(shadeSpy.count, 1)
        compare(closeSpy.count, 1)
    }
    // --- the keyboard: Tab to the name, Alt + arrows -----------------------------------------
    function test_altArrowsStepTheModule() {
        stepSpy.clear()
        strip.free = false
        strip.keyArea.forceActiveFocus()
        verify(strip.keyArea.activeFocus)
        keyClick(Qt.Key_Down, Qt.AltModifier)
        keyClick(Qt.Key_Up, Qt.AltModifier)
        compare(stepSpy.count, 2)
        compare(stepSpy.signalArguments[0][1], 16)
        compare(stepSpy.signalArguments[1][1], -16)
        compare(stepSpy.signalArguments[0][2], false)
        // The sideways arrows only mean something to a window of its own; without Alt nothing happens.
        keyClick(Qt.Key_Left, Qt.AltModifier)
        keyClick(Qt.Key_Down)
        compare(stepSpy.count, 2)
        strip.free = true
        keyClick(Qt.Key_Left, Qt.AltModifier | Qt.ShiftModifier)
        compare(stepSpy.count, 3)
        compare(stepSpy.signalArguments[2][0], -16)
        compare(stepSpy.signalArguments[2][2], true)
        strip.free = false
    }
    function test_theNameIsNotATabStopWhenTheModuleCannotMove() {
        strip.stepsEnabled = false
        stepSpy.clear()
        strip.keyArea.forceActiveFocus()
        verify(!strip.keyArea.activeFocus)     // a disabled item cannot take the focus
        keyClick(Qt.Key_Down, Qt.AltModifier)
        compare(stepSpy.count, 0)
        strip.stepsEnabled = true
    }
    function test_theStripIsAlwaysTheSameHeight() {
        const h = strip.implicitHeight
        strip.shaded = true
        compare(strip.implicitHeight, h)
    }

    // --- dragging the strip -----------------------------------------------------------------
    function dragName(item, dy) {
        const x = 60, y = item.height / 2
        mousePress(item, x, y)
        mouseMove(item, x, y + dy / 3)
        mouseMove(item, x, y + dy / 2)
        mouseMove(item, x, y + dy)
        mouseRelease(item, x, y + dy)
    }
    function test_dragOnTheNameMovesTheModule() {
        dragName(strip, 90)
        compare(startSpy.count, 1)
        compare(finishSpy.count, 1)
        verify(deltaSpy.count > 0)
        const last = deltaSpy.signalArguments[deltaSpy.count - 1][0]
        verify(Math.abs(last - 90) <= 1, "the last delta is how far the pointer went: " + last)
    }
    function test_aPlainClickIsNotADrag() {
        strip.lastTapTime = 0
        mouseClick(strip, 60, strip.height / 2)
        compare(startSpy.count, 0)
        compare(deltaSpy.count, 0)
        compare(finishSpy.count, 0)
    }
    function test_dragOnAButtonDoesNotMoveTheModule() {
        const b = strip.shadeButton
        mousePress(b, b.width / 2, b.height / 2)
        mouseMove(b, b.width / 2, b.height / 2 + 60)
        mouseRelease(b, b.width / 2, b.height / 2 + 60)
        compare(startSpy.count, 0)
    }
    function test_aSidewaysDragMovesOnlyAFreeModule() {
        const sideways = () => {
            mousePress(strip, 60, strip.height / 2)
            mouseMove(strip, 90, strip.height / 2)
            mouseMove(strip, 130, strip.height / 2)
            mouseMove(strip, 200, strip.height / 2)
            mouseRelease(strip, 200, strip.height / 2)
        }
        strip.free = false
        sideways()
        compare(startSpy.count, 0, "in the stack only up and down counts")
        strip.free = true
        sideways()
        compare(startSpy.count, 1, "a window of its own goes any way")
        compare(finishSpy.count, 1)
        strip.free = false
    }
    function test_theModulesPassFreeOnToTheirStrip() {
        eq.free = true
        pl.free = true
        verify(eq.header.free)
        verify(pl.moduleHeader.free)
        eq.free = false
        pl.free = false
        verify(!eq.header.free)
    }
    function test_theExtraHeightIsTheListsAlone() {
        const natural = pl.implicitHeight
        pl.extraHeight = 120
        compare(pl.implicitHeight, natural + 120)
        compare(pl.listHeight, 8 * pl.rowHeight + 120)
        // A rolled-up module is its strip, whatever it was given.
        pl.shaded = true
        compare(pl.implicitHeight, pl.moduleHeader.implicitHeight)
        pl.shaded = false
        pl.extraHeight = 0
        compare(pl.implicitHeight, natural)
    }
    function test_theModulesPassTheDragOn() {
        dragName(eq.header, 90)
        compare(eqStartSpy.count, 1)
        compare(eqFinishSpy.count, 1)
        dragName(pl.moduleHeader, 90)
        compare(plStartSpy.count, 1)
        compare(plFinishSpy.count, 1)
    }

    // --- the equaliser -----------------------------------------------------------------------
    function test_equalizerShadedIsJustTheStrip() {
        const full = eq.implicitHeight
        verify(full > eq.header.implicitHeight + 100)
        eq.shaded = true
        compare(eq.implicitHeight, eq.header.implicitHeight)
        eq.shaded = false
        compare(eq.implicitHeight, full)
    }
    function test_equalizerStripButtonsReachTheOwner() {
        mouseClick(eq.header.shadeButton)
        compare(eqShadeSpy.count, 1)
        mouseClick(eq.header.closeButton)
        compare(eqCloseSpy.count, 1)
        compare(eq.shaded, false)
    }
    function test_equalizerStripNamesTheModule() {
        compare(eq.header.title, "Equalizer")
        compare(eq.header.shaded, false)
        eq.shaded = true
        compare(eq.header.shaded, true)
    }

    // --- the playlist ------------------------------------------------------------------------
    function test_playlistShadedIsJustTheStrip() {
        const full = pl.implicitHeight
        verify(full > pl.moduleHeader.implicitHeight + 100)
        pl.shaded = true
        compare(pl.implicitHeight, pl.moduleHeader.implicitHeight)
        pl.shaded = false
        compare(pl.implicitHeight, full)
    }
    function test_playlistStripButtonsReachTheOwner() {
        mouseClick(pl.moduleHeader.shadeButton)
        compare(plShadeSpy.count, 1)
        mouseClick(pl.moduleHeader.closeButton)
        compare(plCloseSpy.count, 1)
    }
    function test_playlistListIsGoneWhileShaded() {
        verify(pl.list.visible)
        pl.shaded = true
        verify(!pl.list.visible)
        verify(!pl.addButton.visible)
    }
}

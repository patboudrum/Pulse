// Interaction tests of PulseSlider (the seek bar, volume and balance), run by qmltestrunner against a stub `Pulse.Ui`
// (tests/qml/imports) so that no C++ module is needed.
import QtQuick
import QtTest
TestCase {
    id: tc
    name: "PulseSlider"; when: windowShown; width: 300; height: 100; visible: true

    Component { id: comp
        PulseSlider { width: 200; height: 20; x: 20; y: 20 } }
    SignalSpy { id: movedSpy; signalName: "moved" }
    SignalSpy { id: commitSpy; signalName: "committed" }

    function make(props) {
        const s = createTemporaryObject(comp, tc, props)
        movedSpy.target = s; movedSpy.clear()
        commitSpy.target = s; commitSpy.clear()
        return s
    }

    function test_clickSetsValueAndCommits() {
        const s = make({from: 0, to: 100, value: 0})
        // track runs from x=6 to x=194 (relative)
        mouseClick(s, 100, 10)
        compare(commitSpy.count, 1)
        fuzzyCompare(commitSpy.signalArguments[0][0], (100 - 6) / 188 * 100, 0.01)
    }
    function test_dragFollowsAndClampsOutside() {
        const s = make({from: 0, to: 100, value: 0})
        mousePress(s, 10, 10)
        verify(s.dragging)
        mouseMove(s, 100, 10)
        mouseMove(s, 400, 10)   // way outside, to the right
        compare(s.dragValue, 100)
        compare(commitSpy.count, 0)       // nothing committed while dragging
        verify(movedSpy.count >= 2)
        mouseRelease(s, 400, 10)
        compare(commitSpy.count, 1)
        compare(commitSpy.signalArguments[0][0], 100)
        verify(!s.dragging)
    }
    function test_keys() {
        const s = make({from: 0, to: 100, value: 50, stepSize: 5, pageSize: 30})
        s.forceActiveFocus()
        keyClick(Qt.Key_Right); compare(commitSpy.signalArguments[0][0], 55)
        keyClick(Qt.Key_Left);  compare(commitSpy.signalArguments[1][0], 45)
        keyClick(Qt.Key_PageUp); compare(commitSpy.signalArguments[2][0], 80)
        keyClick(Qt.Key_Home); compare(commitSpy.signalArguments[3][0], 0)
        keyClick(Qt.Key_End); compare(commitSpy.signalArguments[4][0], 100)
    }
    function test_balanceSnapAndDoubleClick() {
        const s = make({from: -1, to: 1, value: 0.5, snapTo: 0, resetValue: 0, stepSize: 0.05, fillFromCenter: true})
        mouseClick(s, 100, 10)            // exact middle → snaps to 0
        compare(commitSpy.signalArguments[0][0], 0)
        mouseDoubleClickSequence(s, 180, 10)
        compare(commitSpy.signalArguments[commitSpy.count - 1][0], 0)
        // keys from -1 by 0.05 land exactly on 0 after 20 presses
        s.value = -1
        s.forceActiveFocus()
        for (let i = 0; i < 20; ++i) { keyClick(Qt.Key_Right); s.value = commitSpy.signalArguments[commitSpy.count - 1][0] }
        compare(s.value, 0)
    }
    function test_wheel() {
        const s = make({from: 0, to: 1, value: 0.5, wheelStep: 0.05})
        mouseWheel(s, 100, 10, 0, 120)
        compare(commitSpy.signalArguments[0][0], 0.55)
        const t = make({from: 0, to: 1, value: 0.5, wheelStep: 0})
        mouseWheel(t, 100, 10, 0, 120)
        compare(commitSpy.count, 0)
    }
    function test_disabledIgnoresInput() {
        const s = make({from: 0, to: 100, value: 10, enabled: false})
        mouseClick(s, 100, 10)
        s.forceActiveFocus(); keyClick(Qt.Key_Right)
        compare(commitSpy.count, 0)
    }

    // --- vertical (the equaliser): the minimum at the bottom ------------------------------------
    Component { id: vcomp
        PulseSlider { width: 24; height: 112; x: 100; y: 0; vertical: true } }

    function makeV(props) {
        const s = createTemporaryObject(vcomp, tc, props)
        movedSpy.target = s; movedSpy.clear()
        commitSpy.target = s; commitSpy.clear()
        return s
    }

    function test_verticalImplicitSize() {
        const s = createTemporaryObject(vcomp, tc, {width: undefined, height: undefined})
        compare(s.implicitWidth, 20)
        compare(s.implicitHeight, 120)
    }
    function test_verticalClickMapsHeightToValue() {
        const s = makeV({from: -12, to: 12, value: 0})
        // The track runs from y=6 (top = +12) to y=106 (bottom = -12).
        mouseClick(s, 12, 6)
        fuzzyCompare(commitSpy.signalArguments[0][0], 12, 0.01)
        mouseClick(s, 12, 106)
        fuzzyCompare(commitSpy.signalArguments[1][0], -12, 0.01)
        mouseClick(s, 12, 40)
        fuzzyCompare(commitSpy.signalArguments[2][0], 12 - (40 - 6) / 100 * 24, 0.01)
    }
    function test_verticalHandleFollowsValue() {
        const s = makeV({from: -12, to: 12, value: -12})
        // Value at the bottom: the handle's centre is at the bottom end of the track.
        fuzzyCompare(s.handleOffset, 100, 0.01)
        s.value = 12
        fuzzyCompare(s.handleOffset, 0, 0.01)
        s.value = 0
        fuzzyCompare(s.handleOffset, 50, 0.01)
    }
    function test_handleMovesInWholePixels() {
        // A playing position creeps by a fraction of a pixel per tick: the handle only moves by whole device
        // pixels, so that nothing is redrawn for the sub-pixel steps.
        const s = makeV({from: 0, to: 1000, value: 0})
        const ratio = s.Window.window !== null ? s.Window.window.devicePixelRatio : 1
        let steps = 0
        let last = s.handleOffset
        for (let v = 0; v <= 1000; v += 0.7) {
            s.value = v
            const pixels = s.handleOffset * ratio
            verify(Math.abs(pixels - Math.round(pixels)) < 1e-6, "offset " + s.handleOffset)
            if (s.handleOffset !== last) {
                steps++
                last = s.handleOffset
            }
        }
        verify(steps <= 100 * ratio + 1, "the handle moved " + steps + " times along a 100 px track")
    }
    function test_verticalDragFollowsAndClampsOutside() {
        const s = makeV({from: -12, to: 12, value: 0})
        mousePress(s, 12, 56)
        verify(s.dragging)
        mouseMove(s, 12, -300)      // far above
        compare(s.dragValue, 12)
        mouseMove(s, 12, 500)       // far below
        compare(s.dragValue, -12)
        mouseRelease(s, 12, 500)
        compare(commitSpy.signalArguments[commitSpy.count - 1][0], -12)
    }
    function test_verticalSnapsToZeroAndResets() {
        const s = makeV({from: -12, to: 12, value: 5, snapTo: 0, resetValue: 0, fillFromCenter: true})
        mouseClick(s, 12, 56)       // exact middle
        compare(commitSpy.signalArguments[0][0], 0)
        mouseDoubleClickSequence(s, 12, 20)
        compare(commitSpy.signalArguments[commitSpy.count - 1][0], 0)
    }
    function test_verticalKeysAndWheel() {
        const s = makeV({from: -12, to: 12, value: 0, stepSize: 0.5, pageSize: 3, wheelStep: 0.5})
        s.forceActiveFocus()
        keyClick(Qt.Key_Up); compare(commitSpy.signalArguments[0][0], 0.5)
        keyClick(Qt.Key_Down); compare(commitSpy.signalArguments[1][0], -0.5)
        keyClick(Qt.Key_PageUp); compare(commitSpy.signalArguments[2][0], 3)
        keyClick(Qt.Key_Home); compare(commitSpy.signalArguments[3][0], -12)
        keyClick(Qt.Key_End); compare(commitSpy.signalArguments[4][0], 12)
        mouseWheel(s, 12, 56, 0, 120)      // wheel up raises the value
        compare(commitSpy.signalArguments[5][0], 0.5)
        mouseWheel(s, 12, 56, 0, -120)
        compare(commitSpy.signalArguments[6][0], -0.5)
    }
    function test_hoveredFollowsThePointer() {
        const s = makeV({from: 0, to: 1})
        verify(!s.hovered)
        mouseMove(s, 12, 40)
        tryVerify(() => s.hovered)
    }
}

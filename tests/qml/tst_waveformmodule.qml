// The Waveform Seeker, run by qmltestrunner against stand-ins for the C++ singletons (`PlayerController` says where the
// player is and logs the seeks, `Waveform` holds the peaks and the state of the analysis).
import QtQuick
import QtTest
import Pulse.Ui

TestCase {
    id: tc
    name: "WaveformModule"; when: windowShown; width: 520; height: 300; visible: true

    WaveformModule {
        id: module
        x: 0; y: 0; width: 520
    }

    SignalSpy { id: shadeSpy; target: module; signalName: "shadeToggled" }
    SignalSpy { id: closeSpy; target: module; signalName: "closeRequested" }

    function init() {
        PlayerController.hasMedia = true
        PlayerController.duration = 200
        PlayerController.position = 50
        PlayerController.calls = []
        Waveform.state = "ready"
        Waveform.peaks = [0.1, 0.5, 1, 0.5, 0.1]
        module.shaded = false
        module.visible = true
        module.width = 520
        shadeSpy.clear()
        closeSpy.clear()
    }

    function areaPoint(fraction) {
        return module.area.mapToItem(module, module.area.width * fraction, module.area.height / 2)
    }

    function test_theViewsGetThePeaks() {
        compare(module.baseView.peaks, [0.1, 0.5, 1, 0.5, 0.1])
        compare(module.playedView.peaks, [0.1, 0.5, 1, 0.5, 0.1])
        compare(module.statusText, "")
    }

    function test_theModuleAsksForTheWaveformOnlyWhileItIsShown() {
        compare(Waveform.enabled, true)
        module.shaded = true
        compare(Waveform.enabled, false)
        module.shaded = false
        compare(Waveform.enabled, true)
        module.visible = false
        compare(Waveform.enabled, false)
    }

    function test_thePlayheadFollowsThePlayer() {
        compare(module.fraction, 0.25)
        PlayerController.position = 150
        compare(module.fraction, 0.75)
        PlayerController.position = 999 // past the end: held at the end
        compare(module.fraction, 1)
    }

    function test_statusWhenThereIsNoPicture() {
        Waveform.state = "analysing"
        compare(module.statusText, "Analysing the track…")
        Waveform.state = "failed"
        compare(module.statusText, "No waveform for this track")
        PlayerController.hasMedia = false
        compare(module.statusText, "No track loaded")
    }

    function test_aClickSeeksToThatPointOfTheTrack() {
        const p = areaPoint(0.5)
        mouseClick(module, p.x, p.y)
        compare(PlayerController.calls.length, 1)
        const call = PlayerController.calls[0]
        verify(call.indexOf("seek:") === 0)
        fuzzyCompare(parseFloat(call.substring(5)), 100, 1)
    }

    function test_draggingMovesThePlayheadAndSeeksOnRelease() {
        const a = areaPoint(0.2)
        const b = areaPoint(0.9)
        mousePress(module, a.x, a.y)
        verify(module.scrubbing)
        mouseMove(module, b.x, b.y)
        fuzzyCompare(module.fraction, 0.9, 0.01)
        compare(PlayerController.calls, []) // nothing yet: the player goes on where it was
        mouseRelease(module, b.x, b.y)
        compare(module.scrubbing, false)
        compare(PlayerController.calls.length, 1)
        fuzzyCompare(parseFloat(PlayerController.calls[0].substring(5)), 180, 2)
    }

    function test_draggingOutsideTheEdgesIsHeldInsideTheTrack() {
        const a = areaPoint(0.5)
        mousePress(module, a.x, a.y)
        mouseMove(module, module.width + 200, a.y)
        mouseRelease(module, module.width + 200, a.y)
        fuzzyCompare(parseFloat(PlayerController.calls[0].substring(5)), 200, 0.5)
    }

    function test_nothingToSeekInWithoutALength() {
        PlayerController.duration = 0
        verify(!module.seekable)
        const p = areaPoint(0.5)
        mouseClick(module, p.x, p.y)
        compare(PlayerController.calls, [])
        compare(module.fraction, 0)
    }

    function test_nothingToSeekInWithoutATrack() {
        PlayerController.hasMedia = false
        const p = areaPoint(0.5)
        mouseClick(module, p.x, p.y)
        compare(PlayerController.calls, [])
    }

    function test_hoveringShowsTheTimeUnderThePointer() {
        const p = areaPoint(0.25)
        mouseMove(module, p.x, p.y)
        tryVerify(() => module.hoverBubble.visible)
        mouseMove(module, module.width + 50, module.height + 50)
        tryVerify(() => !module.hoverBubble.visible)
    }

    function test_screenReadersCanStepTheTrack() {
        PlayerController.position = 50
        module.seekRelative(5)
        compare(PlayerController.calls, ["seek:55"])
        PlayerController.calls = []
        PlayerController.position = 2
        module.seekRelative(-5)
        compare(PlayerController.calls, ["seek:0"]) // never before the start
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

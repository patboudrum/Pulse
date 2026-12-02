// Where the stacked modules go while one is dragged to another place (ModuleDock): the others make room at
// once, the dropped module snaps into the free slot, and only the drop says anything (`reordered`).
import QtQuick
import QtTest

TestCase {
    id: tc
    name: "ModuleDock"; when: windowShown; width: 200; height: 200; visible: true

    ModuleDock {
        id: dock
        order: ["equalizer", "playlist"]
        heights: ({ equalizer: 100, playlist: 300 })
    }
    SignalSpy { id: spy; target: dock; signalName: "reordered" }

    function init() {
        dock.order = ["equalizer", "playlist"]
        dock.heights = ({ equalizer: 100, playlist: 300 })
        dock.draggedId = ""
        spy.clear()
    }

    function test_modulesStackInOrder() {
        compare(dock.yOf("equalizer"), 0)
        compare(dock.yOf("playlist"), 100)
        compare(dock.totalHeight, 400)
        dock.order = ["playlist", "equalizer"]
        compare(dock.yOf("playlist"), 0)
        compare(dock.yOf("equalizer"), 300)
    }
    function test_aHiddenModuleTakesNoRoom() {
        dock.heights = ({ equalizer: 0, playlist: 300 })
        compare(dock.yOf("playlist"), 0)
        dock.heights = ({ equalizer: 100, playlist: 0 })
        compare(dock.yOf("equalizer"), 0)
        compare(dock.totalHeight, 100)
    }
    function test_theDraggedModuleFollowsThePointer() {
        dock.begin("equalizer")
        verify(dock.dragging)
        dock.drag(40)
        compare(dock.yOf("equalizer"), 40)
        compare(spy.count, 0)               // nothing is said before the drop
    }
    function test_theOthersMakeRoomAtOnce() {
        dock.begin("equalizer")
        dock.drag(10)                       // bottom at 110: not past the playlist's middle (250)
        compare(dock.yOf("playlist"), 100)
        dock.drag(230)                      // bottom at 330: past it
        compare(dock.yOf("playlist"), 0)    // the playlist moved up into the vacated place
        compare(dock.shownOrder.join(), "playlist,equalizer")
    }
    function test_theLeadingEdgeDecidesAndTheRuleIsOneSided() {
        dock.begin("equalizer")             // going down: the bottom edge must pass the middle (250)
        dock.drag(150)
        compare(dock.shownOrder.join(), "equalizer,playlist")
        dock.drag(151)
        compare(dock.shownOrder.join(), "playlist,equalizer")
        dock.drag(150)                      // and back: the same line, no flip-flopping
        compare(dock.shownOrder.join(), "equalizer,playlist")
    }
    function test_aTallModuleGetsAboveAShortOne() {
        dock.begin("playlist")              // going up: the top edge must pass the equalizer's middle (50)
        dock.drag(-50)                      // top at 50
        compare(dock.shownOrder.join(), "equalizer,playlist")
        dock.drag(-51)
        compare(dock.shownOrder.join(), "playlist,equalizer")
    }
    function test_dropSnapsAndReportsTheNewOrder() {
        dock.begin("equalizer")
        dock.drag(300)
        dock.end()
        verify(!dock.dragging)
        compare(spy.count, 1)
        compare(spy.signalArguments[0][0].join(), "playlist,equalizer")
        // `order` belongs to the owner: it writes it back (Settings), the dock does not.
        compare(dock.order.join(), "equalizer,playlist")
    }
    function test_dropWhereItWasSaysNothing() {
        dock.begin("playlist")
        dock.drag(-40)                      // moved a little, still in its own slot
        dock.end()
        compare(spy.count, 0)
        compare(dock.yOf("playlist"), 100)
    }
    function test_draggingUpWorksToo() {
        dock.begin("playlist")
        dock.drag(-100)                     // the playlist's top goes to 0
        compare(dock.shownOrder.join(), "playlist,equalizer")
        dock.end()
        compare(spy.signalArguments[0][0].join(), "playlist,equalizer")
    }
    function test_theDraggedModuleStaysInsideTheStack() {
        dock.begin("equalizer")
        dock.drag(-500)
        compare(dock.yOf("equalizer"), 0)
        dock.drag(5000)
        compare(dock.yOf("equalizer"), 300)
    }
    function test_aHiddenModuleCannotBeDragged() {
        dock.begin("bogus")
        verify(!dock.dragging)
        dock.end()
        compare(spy.count, 0)
    }
    function test_aSecondBeginDuringADragIsIgnored() {
        dock.begin("equalizer")
        dock.begin("playlist")
        compare(dock.draggedId, "equalizer")
    }

    // --- the keyboard's way ------------------------------------------------------------------
    function test_aStepPassesTheNeighbour() {
        verify(dock.step("equalizer", 1))
        compare(spy.count, 1)
        compare(spy.signalArguments[0][0].join(), "playlist,equalizer")
        spy.clear()
        dock.order = ["playlist", "equalizer"]     // the owner writes it back
        verify(!dock.step("playlist", -1))         // already first: nowhere to go
        verify(!dock.step("equalizer", 1))         // and last
        compare(spy.count, 0)
    }
    function test_aStepSkipsHiddenModulesAndStopsAtTheEnds() {
        dock.order = ["equalizer", "library", "playlist"]
        dock.heights = ({ equalizer: 100, library: 0, playlist: 300 })   // the library is hidden
        verify(dock.step("equalizer", 1))
        compare(spy.signalArguments[0][0].join(), "library,playlist,equalizer")  // past the hidden one too
        spy.clear()
        verify(!dock.step("playlist", 1))
        verify(!dock.step("library", 1))      // a hidden module has no place to move
        compare(spy.count, 0)
    }
    function test_noStepDuringADragOrForAnUnknownModule() {
        verify(!dock.step("bogus", 1))
        dock.begin("equalizer")
        verify(!dock.step("playlist", -1))
        compare(spy.count, 0)
    }
}

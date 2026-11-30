// The playlist module, run by qmltestrunner against stand-ins for the C++ singletons: what the pointer and the
// keyboard *ask* of the model is logged and checked. (The model's own behaviour is test_playlistmodel's.)
import QtQuick
import QtTest
import Pulse.Ui

TestCase {
    id: tc
    name: "PlaylistModule"; when: windowShown; width: 520; height: 300; visible: true

    PlaylistModule {
        id: module
        x: 0; y: 0; width: 520
    }

    readonly property int rowH: 22

    SignalSpy { id: filesSpy; target: module; signalName: "addFilesRequested" }
    SignalSpy { id: folderSpy; target: module; signalName: "addFolderRequested" }
    SignalSpy { id: saveSpy; target: module; signalName: "savePlaylistRequested" }

    function init() {
        PlayerController.calls = []
        Playlist.fill(12)
        Playlist.calls = []
        Playlist.totalSeconds = 0
        Playlist.totalComplete = true
        module.list.contentY = 0
        module.list.currentIndex = -1
        module.dragging = false
        module.list.forceActiveFocus()
    }

    // The centre of row @p row, in the list's coordinates (scrolled to the top).
    function rowY(row) { return row * rowH + rowH / 2 }

    function test_rowsAskForTheirCover() {
        Covers.requested = []
        Playlist.fill(12) // new rows: each asks for its own file's cover
        tryVerify(function () { return Covers.requested.indexOf("/home/me/Music/track1.mp3") >= 0 })
        verify(Covers.requested.indexOf("/home/me/Music/track2.mp3") >= 0)
        // Only the rows that are drawn (and a few around them) ask: a long list does not ask for every cover.
        Covers.requested = []
        Playlist.fill(500)
        tryVerify(function () { return Covers.requested.length > 0 })
        verify(Covers.requested.length < 60)
        verify(Covers.requested.indexOf("/home/me/Music/track500.mp3") < 0)
    }

    function test_formatsDurations() {
        compare(module.formatDuration(-1), "")
        compare(module.formatDuration(0), "0:00")
        compare(module.formatDuration(125), "2:05")
        compare(module.formatDuration(125.6), "2:06")
        compare(module.formatDuration(3725), "1:02:05")
    }

    function test_rowAtFindsTheRowUnderThePointer() {
        compare(module.rowAt(2), 0)
        compare(module.rowAt(rowH + 1), 1)
        compare(module.rowAt(12 * rowH - 1), 11)
        compare(module.rowAt(12 * rowH + 1), -1)
        module.list.contentY = 3 * rowH
        compare(module.rowAt(2), 3)
    }

    function test_clickSelectsWithTheModifiers() {
        mouseClick(module.list, 100, rowY(1))
        mouseClick(module.list, 100, rowY(2), Qt.LeftButton, Qt.ControlModifier)
        mouseClick(module.list, 100, rowY(4), Qt.LeftButton, Qt.ShiftModifier)
        mouseClick(module.list, 100, rowY(5), Qt.LeftButton, Qt.ControlModifier | Qt.ShiftModifier)
        compare(Playlist.calls, ["click:1:false:false", "click:2:true:false", "click:4:false:true", "click:5:true:true"])
        compare(module.list.currentIndex, 5)
    }

    // 30 rows, the list scrolled by @p rows rows (the layout is made first: it would clamp the scroll otherwise).
    function scrollTo(rows) {
        Playlist.fill(30)
        module.list.forceLayout()
        module.list.contentY = rows * rowH
        compare(module.list.contentY, rows * rowH)
        Playlist.calls = []
    }

    // The pointer handlers report positions in the content's coordinates: scrolled, the row under the pointer must
    // still be the one that is picked (not the one `contentY` further down), and the list must not jump.
    function test_clickWhileScrolledPicksTheRowUnderThePointer() {
        scrollTo(5)
        mouseClick(module.list, 100, rowY(3)) // 4th visible row: row 8
        compare(Playlist.calls, ["click:8:false:false"])
        compare(module.list.contentY, 5 * rowH)
        Playlist.calls = []
        mouseClick(module.list, 100, rowY(7)) // the last row that is shown: row 12, no jump of a page
        compare(Playlist.calls, ["click:12:false:false"])
        compare(module.list.contentY, 5 * rowH)
    }

    function test_dragWhileScrolledTakesTheRowUnderThePointer() {
        scrollTo(5)
        mouseDrag(module.list, 100, rowY(2), 0, 2 * rowH) // row 7 dropped on the line between rows 9 and 10
        compare(Playlist.calls[0], "click:7:false:false")
        compare(Playlist.calls[1], "moveSelectedTo:10")
    }

    function test_clickBelowTheRowsClearsTheSelection() {
        Playlist.fill(3)
        Playlist.calls = []
        mouseClick(module.list, 100, rowY(6))
        compare(Playlist.calls, ["clearSelection"])
    }

    function test_doubleClickPlaysTheRow() {
        mouseDoubleClickSequence(module.list, 100, rowY(3))
        verify(PlayerController.calls.includes("playIndex:3"))
        PlayerController.calls = []
        mouseClick(module.list, 100, rowY(3)) // a third click is the start of another double-click
        verify(!PlayerController.calls.includes("playIndex:3"))
    }

    function test_twoClicksOnDifferentRowsOrWithModifiersDoNotPlay() {
        mouseClick(module.list, 100, rowY(1))
        mouseClick(module.list, 100, rowY(2))
        mouseClick(module.list, 100, rowY(2), Qt.LeftButton, Qt.ControlModifier)
        mouseClick(module.list, 100, rowY(2), Qt.LeftButton, Qt.ControlModifier)
        compare(PlayerController.calls, [])
    }

    function test_dragMovesTheSelectedRows() {
        // Row 1 is not selected: the drag takes it alone; released on the line between rows 3 and 4 it lands
        // in slot 4 (slots count the rows before the move).
        mouseDrag(module.list, 100, rowY(1), 0, 4 * rowH - rowY(1))
        compare(Playlist.calls[0], "click:1:false:false")
        compare(Playlist.calls[1], "moveSelectedTo:4")
        compare(Playlist.calls.length, 2)
        compare(module.dragging, false)
    }

    function test_dragOfASelectedRowKeepsTheSelection() {
        Playlist.click(2, false, false)
        Playlist.calls = []
        mouseDrag(module.list, 100, rowY(2), 0, -(2 * rowH + 6)) // above the middle of row 0
        compare(Playlist.calls, ["moveSelectedTo:0"]) // no new click: row 2 was selected already
    }

    function test_dragBelowTheLastRowDropsAtTheEnd() {
        Playlist.fill(3)
        Playlist.calls = []
        mouseDrag(module.list, 100, rowY(0), 0, 160)
        compare(Playlist.calls[Playlist.calls.length - 1], "moveSelectedTo:3")
    }

    function test_dragFromEmptySpaceMovesNothing() {
        Playlist.fill(3)
        Playlist.calls = []
        mouseDrag(module.list, 100, rowY(6), 0, 40)
        for (const call of Playlist.calls)
            verify(!call.startsWith("moveSelectedTo"), call)
        compare(module.dragging, false)
    }

    function test_aShortMovementIsAClickNotADrag() {
        mousePress(module.list, 100, rowY(2))
        mouseMove(module.list, 101, rowY(2) + 1)
        mouseRelease(module.list, 101, rowY(2) + 1)
        compare(module.dragging, false)
        for (const call of Playlist.calls)
            verify(!call.startsWith("moveSelectedTo"), call)
    }

    function test_wheelScrollsTheList() {
        verify(module.list.contentHeight > module.list.height)
        mouseWheel(module.list, 100, 50, 0, -120)
        verify(module.list.contentY > 0)
        mouseWheel(module.list, 100, 50, 0, 120 * 10)
        compare(module.list.contentY, 0) // and not beyond the top
        mouseWheel(module.list, 100, 50, 0, -120 * 100)
        compare(module.list.contentY, module.list.contentHeight - module.list.height) // nor the bottom
    }

    function test_keyboardMovesTheCursorAndSelects() {
        keyClick(Qt.Key_Down)
        keyClick(Qt.Key_Down)
        keyClick(Qt.Key_Down, Qt.ShiftModifier)
        keyClick(Qt.Key_Up)
        compare(Playlist.calls, ["click:0:false:false", "click:1:false:false", "click:2:false:true", "click:1:false:false"])
        keyClick(Qt.Key_End)
        compare(module.list.currentIndex, 11)
        keyClick(Qt.Key_Down) // the end of the list: stays
        compare(module.list.currentIndex, 11)
        keyClick(Qt.Key_Home)
        compare(module.list.currentIndex, 0)
        keyClick(Qt.Key_PageDown)
        compare(module.list.currentIndex, 7) // a page is the rows in view, less one
    }

    function test_keyboardActs() {
        keyClick(Qt.Key_Down)
        keyClick(Qt.Key_Down)
        Playlist.calls = []
        keyClick(Qt.Key_Return)
        verify(PlayerController.calls.includes("playIndex:1"))
        keyClick(Qt.Key_Delete)
        keyClick(Qt.Key_A, Qt.ControlModifier)
        keyClick(Qt.Key_Escape)
        compare(Playlist.calls, ["removeSelected", "selectAll", "clearSelection"])
    }

    // Up is also the window's "volume up". A focused list keeps it; anywhere else it stays a shortcut.
    Shortcut {
        id: upShortcut
        sequence: "Up"
        property int count: 0
        onActivated: count++
    }

    function test_arrowKeysAreNotLeftToTheWindowShortcuts() {
        upShortcut.count = 0
        keyClick(Qt.Key_Up)
        compare(upShortcut.count, 0)
        compare(Playlist.calls.length, 1) // the list acted on the key instead
        module.list.focus = false
        module.forceActiveFocus()
        keyClick(Qt.Key_Up)
        compare(upShortcut.count, 1)
    }

    // --- adding tracks (phase 5.2) ------------------------------------------------------------------
    function test_addMenuOffersFilesAndFolder() {
        filesSpy.clear(); folderSpy.clear()
        verify(!module.popupOpen)
        mouseClick(module.addButton)
        tryVerify(() => module.addMenu.opened)
        verify(module.popupOpen)
        compare(module.addMenu.count, 2)
        compare(module.addMenu.itemAt(0).text, "Files…")
        compare(module.addMenu.itemAt(1).text, "Folder…")
        module.addMenu.close()
        tryVerify(() => !module.addMenu.opened)
        verify(!module.popupOpen)
    }

    function test_chosenEntryAsksTheWindowAndNothingElse() {
        filesSpy.clear(); folderSpy.clear()
        module.addMenu.popup(module.addButton, 0, module.addButton.height)
        tryVerify(() => module.addMenu.opened)
        module.addMenu.itemAt(0).triggered()
        compare(filesSpy.count, 1)
        compare(folderSpy.count, 0)
        module.addMenu.itemAt(1).triggered()
        compare(folderSpy.count, 1)
        module.addMenu.close()
        // The module itself changes nothing: the window owns the dialogs and the queue.
        compare(Playlist.calls, [])
        compare(PlayerController.calls, [])
    }

    function test_headerButtonsDoNotOverlapOnTheNarrowestWindow() {
        const wide = module.width
        module.width = 360
        const add = module.addButton.mapToItem(module, 0, 0)
        const list = module.listButton.mapToItem(module, 0, 0)
        const remove = module.removeButton.mapToItem(module, 0, 0)
        verify(add.x >= 0)
        verify(add.x + module.addButton.width <= list.x, "Add overlaps List")
        verify(list.x + module.listButton.width <= remove.x, "List overlaps Remove")
        verify(remove.x + module.removeButton.width <= module.width)
        module.width = wide
    }

    // --- total time, save, sort (phase 5.3) ---------------------------------------------------------
    function test_footerShowsTheCountAndTheTotalTime() {
        compare(module.formatTotal(0, true), "") // no length known: nothing
        compare(module.formatTotal(2892, true), "Total 48:12")
        compare(module.formatTotal(3725, true), "Total 1:02:05")
        compare(module.formatTotal(600, false), "Total 10:00+") // still reading the tags
        compare(module.countLabel.text, "12 tracks")
        compare(module.totalLabel.text, "")
        Playlist.totalSeconds = 725
        compare(module.totalLabel.text, "Total 12:05")
        Playlist.totalComplete = false
        compare(module.totalLabel.text, "Total 12:05+")
        Playlist.click(1, false, false)
        compare(module.countLabel.text, "1 of 12 selected")
    }

    function test_listMenuAsksToSave() {
        saveSpy.clear()
        mouseClick(module.listButton)
        tryVerify(() => module.listMenu.opened)
        verify(module.popupOpen)
        compare(module.listMenu.itemAt(0).text, "Save playlist…")
        module.listMenu.itemAt(0).triggered()
        compare(saveSpy.count, 1)
        module.listMenu.close()
        tryVerify(() => !module.listMenu.opened)
        verify(!module.popupOpen)
        compare(Playlist.calls, []) // saving is the window's business
    }

    function test_listMenuSortsReversesAndRandomizes() {
        module.listMenu.popup(module.listButton, 0, module.listButton.height)
        tryVerify(() => module.listMenu.opened)
        const sort = module.listMenu.menuAt(2)
        verify(sort !== null)
        compare(sort.count, 4)
        compare([0, 1, 2, 3].map(i => sort.itemAt(i).text), ["Title", "File name", "Path", "Duration"])
        for (let i = 0; i < 4; ++i)
            sort.itemAt(i).triggered()
        module.listMenu.itemAt(3).triggered()
        module.listMenu.itemAt(4).triggered()
        compare(Playlist.calls, ["sortBy:0", "sortBy:1", "sortBy:2", "sortBy:3", "reverse", "randomize"])
        module.listMenu.close()
    }

    function test_orderCommandsNeedSeveralTracksAndSaveNeedsOne() {
        Playlist.fill(1)
        compare(module.listMenu.itemAt(0).enabled, true)
        compare(module.listMenu.itemAt(3).enabled, false)
        compare(module.listMenu.itemAt(4).enabled, false)
        Playlist.fill(0)
        compare(module.listMenu.itemAt(0).enabled, false)
        Playlist.fill(2)
        compare(module.listMenu.itemAt(3).enabled, true)
    }
}

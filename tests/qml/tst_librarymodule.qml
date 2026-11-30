// The library module, run by qmltestrunner against a stand-in for the C++ `Library`: what the pointer, the keyboard
// and the buttons *ask* of the library is logged and checked. (The library's own behaviour is
// test_librarycontroller's.)
import QtQuick
import QtTest
import Pulse.Ui

TestCase {
    id: tc
    name: "LibraryModule"; when: windowShown; width: 520; height: 460; visible: true

    LibraryModule {
        id: module
        x: 0; y: 0; width: 520
    }

    readonly property int rowH: 22

    SignalSpy { id: addFolderSpy; target: module; signalName: "addFolderRequested" }

    function init() {
        Library.fill(12)
        Library.calls = []
        module.shaded = false
        module.extraHeight = 0
        module.notice = ""
        module.confirmRemove.close()
        module.confirmForget.close()
        module.list.contentY = 0
        module.list.currentIndex = -1
        module.lastTapRow = -1
        addFolderSpy.clear()
        // A ListView rebuilds its rows when it is next polished: make it now, before the pointer is used.
        for (const pane of [module.sourcesPane, module.artistPane, module.albumPane])
            pane.list.forceLayout()
        module.list.forceLayout()
        module.list.forceActiveFocus()
    }

    // What was asked of the library to remove a folder (the rest of the log is not the point).
    function removals() { return Library.calls.filter(call => call.startsWith("remove")) }

    // The centre of row @p row of the track table, in the table's coordinates (scrolled to the top).
    function rowY(row) { return row * rowH + rowH / 2 }

    function test_tracksAskForTheirCoverExceptTheMissingFiles() {
        Covers.requested = []
        Library.fill(12) // new rows: each asks for its own file's cover
        tryVerify(function () { return Covers.requested.indexOf("/home/me/Music/album/track1.mp3") >= 0 })
        const row = module.list.itemAtIndex(0)
        verify(row.cover.visible)
        compare(row.cover.path, "/home/me/Music/album/track1.mp3")

        // A file that is gone has no cover to look for: nothing is asked for, and the title takes the room.
        Library.view = "missing"
        verify(!row.cover.visible)
        compare(row.cover.path, "")
    }

    function test_formatsDurationsAndNames() {
        compare(module.formatDuration(0), "")
        compare(module.formatDuration(-3), "")
        compare(module.formatDuration(125), "2:05")
        compare(module.formatDuration(3725), "1:02:05")
        compare(module.baseName("/home/me/Music"), "Music")
        compare(module.baseName("/home/me/Music/"), "Music")
        compare(module.baseName("C:\\Users\\me\\Music"), "Music")
        compare(module.baseName("/"), "/")
    }

    function test_thePanesListTheirRowsAndWordTheSpecialOnes() {
        compare(module.sourcesPane.list.count, 9) // all, two folders, six smart views
        compare(module.artistPane.list.count, 4)
        compare(module.albumPane.list.count, 2)
        compare(module.artistPane.rowText("all", ""), "All artists")
        compare(module.artistPane.rowText("unknown", ""), "Unknown artist")
        compare(module.artistPane.rowText("item", "ABBA"), "ABBA")
        compare(module.albumPane.rowText("all", ""), "All albums")
        compare(module.sourcesPane.rowText("all", ""), "All music")
        compare(module.sourcesPane.rowText("view", "", "recent"), "Recently added")
        compare(module.sourcesPane.rowText("view", "", "most"), "Most played")
        compare(module.sourcesPane.rowText("view", "", "never"), "Never played")
        compare(module.sourcesPane.rowText("view", "", "history"), "History")
        compare(module.sourcesPane.rowText("view", "", "duplicates"), "Duplicates")
        compare(module.sourcesPane.rowText("view", "", "missing"), "Missing files")
    }

    function test_clickingAPaneRowAsksForThatChoice() {
        const pane = module.artistPane
        mouseClick(pane.list, 40, pane.rowHeight * 2 + 5) // the third row: Queen
        compare(Library.calls, ["artist:2"])
        mouseClick(module.sourcesPane.list, 20, 5)
        mouseClick(module.albumPane.list, 20, module.albumPane.rowHeight + 5)
        compare(Library.calls, ["artist:2", "source:0", "album:1"])
    }

    function test_thePaneFollowsWhatTheLibraryChose() {
        Library.artistRow = 2
        compare(module.artistPane.currentRow, 2)
        Library.artistRow = 0
        compare(module.artistPane.currentRow, 0)
    }

    function test_arrowsMoveTheChoiceInAFocusedPane() {
        const pane = module.artistPane
        pane.list.forceActiveFocus()
        Library.artistRow = 1
        keyClick(Qt.Key_Down)
        keyClick(Qt.Key_Up)
        keyClick(Qt.Key_End)
        keyClick(Qt.Key_Home)
        compare(Library.calls, ["artist:2", "artist:1", "artist:3", "artist:0"])
        Library.artistRow = 3
        Library.calls = []
        keyClick(Qt.Key_Down) // the end: stays
        compare(Library.calls, ["artist:3"])
    }

    // The pointer handlers report positions in the content's coordinates: scrolled, the row under the pointer must
    // still be the one that is picked (not the one `contentY` further down), and the list must not jump.
    function test_clickWhileScrolledPicksTheRowUnderThePointer() {
        Library.fill(40)
        Library.calls = []
        module.list.forceLayout()
        module.list.contentY = 5 * rowH
        const visibleRows = Math.floor(module.list.height / rowH)
        mouseClick(module.list, 100, rowY(2))
        compare(Library.calls, ["click:7:false:false"])
        compare(module.list.contentY, 5 * rowH)
        Library.calls = []
        mouseClick(module.list, 100, rowY(visibleRows - 1)) // the last row that is shown: no jump of a page
        compare(Library.calls, ["click:" + (5 + visibleRows - 1) + ":false:false"])
        compare(module.list.contentY, 5 * rowH)
    }

    function test_clickSelectsWithTheModifiers() {
        mouseClick(module.list, 100, rowY(1))
        mouseClick(module.list, 100, rowY(2), Qt.LeftButton, Qt.ControlModifier)
        mouseClick(module.list, 100, rowY(4), Qt.LeftButton, Qt.ShiftModifier)
        mouseClick(module.list, 100, rowY(5), Qt.LeftButton, Qt.ControlModifier | Qt.ShiftModifier)
        compare(Library.calls, ["click:1:false:false", "click:2:true:false", "click:4:false:true", "click:5:true:true"])
        compare(module.list.currentIndex, 5)
    }

    function test_clickBelowTheLastRowClearsTheSelection() {
        Library.fill(2)
        Library.calls = []
        mouseClick(module.list, 100, rowY(5))
        compare(Library.calls, ["clearSelection"])
    }

    function test_aDoubleClickPlaysTheSelection() {
        mouseClick(module.list, 100, rowY(3))
        verify(!Library.calls.includes("play"))
        mouseClick(module.list, 100, rowY(3))
        compare(Library.calls, ["click:3:false:false", "click:3:false:false", "play"])
        // Two clicks on different rows are not a double-click.
        Library.calls = []
        mouseClick(module.list, 100, rowY(1))
        mouseClick(module.list, 100, rowY(2))
        verify(!Library.calls.includes("play"))
    }

    function test_keyboardMovesTheCursorAndSelects() {
        keyClick(Qt.Key_Down)
        keyClick(Qt.Key_Down)
        keyClick(Qt.Key_Down, Qt.ShiftModifier)
        keyClick(Qt.Key_Up)
        compare(Library.calls, ["click:0:false:false", "click:1:false:false", "click:2:false:true", "click:1:false:false"])
        keyClick(Qt.Key_End)
        compare(module.list.currentIndex, 11)
        keyClick(Qt.Key_Down)
        compare(module.list.currentIndex, 11)
        keyClick(Qt.Key_Home)
        compare(module.list.currentIndex, 0)
    }

    function test_keyboardActs() {
        keyClick(Qt.Key_Down)
        keyClick(Qt.Key_Down)
        Library.calls = []
        keyClick(Qt.Key_Return)
        compare(Library.calls, ["play"]) // a track is selected already: play it
        Library.calls = []
        keyClick(Qt.Key_A, Qt.ControlModifier)
        keyClick(Qt.Key_Escape)
        compare(Library.calls, ["selectAll", "clearSelection"])
    }

    function test_enterWithNothingSelectedPlaysTheCursorRow() {
        module.list.currentIndex = 4
        Library.tracks.selectedCount = 0
        keyClick(Qt.Key_Return)
        compare(Library.calls, ["click:4:false:false", "play"])
    }

    function test_wheelScrollsTheTable() {
        verify(module.list.contentHeight > module.list.height)
        mouseWheel(module.list, 100, 50, 0, -120)
        verify(module.list.contentY > 0)
        mouseWheel(module.list, 100, 50, 0, 120 * 10)
        compare(module.list.contentY, 0)
        mouseWheel(module.list, 100, 50, 0, -120 * 100)
        compare(module.list.contentY, module.list.contentHeight - module.list.height)
    }

    function test_theButtonsAskForWhatTheyAreFor() {
        mouseClick(module.addButton)
        compare(addFolderSpy.count, 1)
        mouseClick(module.rescanButton)
        mouseClick(module.playButton)
        mouseClick(module.queueButton)
        compare(Library.calls, ["rescan", "play", "add"])
    }

    function test_rescanBecomesStopWhileScanning() {
        compare(module.rescanButton.text, "Rescan")
        Library.scanning = true
        Library.scanSeen = 1204
        compare(module.rescanButton.text, "Stop")
        compare(module.statusLabel.text, "Scanning… 1204 files")
        mouseClick(module.rescanButton)
        compare(Library.calls, ["cancel"])
        Library.scanSeen = 0
        compare(module.statusLabel.text, "Scanning…")
    }

    function test_playAndAddNeedTracks() {
        verify(module.playButton.enabled)
        Library.fill(0)
        verify(!module.playButton.enabled)
        verify(!module.queueButton.enabled)
    }

    function test_removingAFolderAsksFirst() {
        verify(!module.removeButton.enabled) // "all music" is not a folder
        Library.selectSource(1)
        Library.calls = []
        verify(module.removeButton.enabled)
        mouseClick(module.removeButton)
        verify(module.confirmRemove.visible)
        compare(module.confirmRemove.folderName, "Music")
        compare(removals(), [])
        mouseClick(module.confirmRemove.cancelButton)
        tryVerify(() => !module.confirmRemove.visible)
        compare(removals(), [])

        mouseClick(module.removeButton)
        verify(module.confirmRemove.visible)
        mouseClick(module.confirmRemove.confirmButton)
        compare(removals(), ["remove:1"])
        tryVerify(() => !module.confirmRemove.visible)
    }

    function test_deleteOnTheSourcesPaneAsksToRemoveTheFolder() {
        Library.selectSource(2)
        module.sourcesPane.list.forceActiveFocus()
        keyClick(Qt.Key_Delete)
        verify(module.confirmRemove.visible)
        compare(module.confirmRemove.folderName, "Podcasts")
        module.confirmRemove.close()
        // Nothing to remove while "all music" is chosen.
        Library.selectSource(0)
        keyClick(Qt.Key_Delete)
        verify(!module.confirmRemove.visible)
    }

    function test_theFoldersAnswerIsShownForAWhile() {
        Library.folderNotice("covered", "/home/me/Music", 0)
        compare(module.statusLabel.text, "Already included in Music")
        Library.folderNotice("added", "/home/me/Jazz", 2)
        compare(module.statusLabel.text, "Added Jazz (it replaces 2 folders it contained)")
        Library.folderNotice("notAFolder", "/nope", 0)
        compare(module.statusLabel.text, "nope is not a readable folder")
        // A scan in progress takes the place of the notice.
        Library.scanning = true
        verify(module.statusLabel.text.startsWith("Scanning"))
    }

    function test_whatTheEmptyTableSays() {
        Library.fill(0)
        Library.hasFolders = false
        verify(module.list.parent.children.some(item => item.visible && item.children && item.children.length > 0 && item.y === module.list.y))
        compare(module.countLabel.text, "")
        Library.available = false
        Library.errorString = "no driver"
        verify(!module.addButton.enabled)
        verify(!module.rescanButton.enabled)
    }

    function test_theFooterCountsTracksAndTime() {
        compare(module.countLabel.text, "12 tracks · 12:00")
        Library.tracks.selectedCount = 3
        compare(module.countLabel.text, "3 of 12 selected · 12:00")
        Library.fill(1)
        compare(module.countLabel.text, "1 track · 1:00")
    }

    function test_shadedLeavesOnlyTheStrip() {
        const full = module.implicitHeight
        module.shaded = true
        compare(module.implicitHeight, module.moduleHeader.implicitHeight)
        verify(full > module.implicitHeight + 200)
        module.shaded = false
        compare(module.implicitHeight, full)
    }

    function test_aTallerWindowGivesTheTableMoreRows() {
        const before = module.implicitHeight
        module.extraHeight = 44
        compare(module.implicitHeight, before + 44)
        compare(module.list.height, 7 * rowH + 44 - 1)
    }
    // --- 8.4: search, smart views --------------------------------------------------------------------

    function test_typingInTheSearchBoxSetsTheLibrarySearch() {
        compare(module.searchField.text, "")
        verify(!module.clearSearchButton.visible)
        module.searchField.forceActiveFocus()
        keyClick("q")
        keyClick("u")
        compare(Library.searchText, "qu")
        compare(module.searchField.text, "qu")
        verify(module.clearSearchButton.visible)
    }

    function test_theBoxFollowsTheLibrarySearch() {
        Library.searchText = "bohemian"
        compare(module.searchField.text, "bohemian")
        Library.searchText = ""
        compare(module.searchField.text, "")
    }

    function test_theClearButtonEmptiesTheBox() {
        Library.searchText = "queen"
        verify(module.clearSearchButton.visible)
        mouseClick(module.clearSearchButton)
        compare(Library.searchText, "")
        verify(module.searchField.activeFocus)
    }

    function test_escapeEmptiesTheBoxThenLeavesIt() {
        Library.searchText = "queen"
        module.searchField.forceActiveFocus()
        keyClick(Qt.Key_Escape)
        compare(Library.searchText, "")
        verify(module.searchField.activeFocus)
        keyClick(Qt.Key_Escape)
        verify(module.list.activeFocus)
    }

    function test_downGoesToTheTableAndEnterPlaysWhatWasFound() {
        module.searchField.forceActiveFocus()
        keyClick(Qt.Key_Down)
        verify(module.list.activeFocus)
        compare(module.list.currentIndex, 0)
        Library.calls = []
        module.searchField.forceActiveFocus()
        keyClick(Qt.Key_Return)
        // A selection made before the search must not be what plays.
        compare(Library.calls, ["clearSelection", "play"])
    }

    function test_theBoxIsTypingNotCommands() {
        verify(!module.popupOpen)
        module.searchField.forceActiveFocus()
        verify(module.popupOpen) // the window's bare-key shortcuts leave the keys to the box
        module.list.forceActiveFocus()
        verify(!module.popupOpen)
    }

    function test_controlFGoesToTheBox() {
        module.list.forceActiveFocus()
        keyClick(Qt.Key_F, Qt.ControlModifier)
        verify(module.searchField.activeFocus)
        module.list.forceActiveFocus()
        module.shaded = true // a rolled-up module has no box to go to
        keyClick(Qt.Key_F, Qt.ControlModifier)
        verify(!module.searchField.activeFocus)
    }

    function test_whatTheEmptyTableSaysDependsOnWhy() {
        Library.fill(0)
        compare(module.emptyText(), "No tracks here.")
        Library.scanning = true
        compare(module.emptyText(), "Scanning your music…")
        Library.scanning = false
        Library.searchText = "  zzz "
        Library.searching = true
        compare(module.emptyText(), "No track matches “zzz”.")
        Library.searching = false
        Library.searchText = ""
        Library.view = "never"
        compare(module.emptyText(), "Every track has been played.")
        Library.view = "most"
        compare(module.emptyText(), "Nothing has been played yet.")
        Library.view = "history"
        compare(module.emptyText(), "Nothing has been played yet.")
        Library.view = ""
        Library.hasFolders = false
        compare(module.emptyText(), "The library is empty. Add the folders that hold your music.")
        Library.available = false
        Library.errorString = "no driver"
        compare(module.emptyText(), "The library is not available: no driver")
    }

    function test_aViewAddsAnExtraColumn() {
        const withoutStat = module.list.width
        compare(module.statHeader(""), "")
        compare(module.statHeader("added"), "Added")
        compare(module.statHeader("plays"), "Plays")
        compare(module.statHeader("played"), "Last played")
        compare(module.formatStat("plays", 7), "7")
        compare(module.formatStat("plays", 0), "")
        compare(module.formatStat("added", 0), "")
        compare(module.formatStat("", 5), "")
        const day = new Date(2026, 10, 11, 14, 30).getTime()
        compare(module.formatStat("added", day), Qt.formatDate(new Date(day), Locale.ShortFormat))
        compare(module.formatStat("played", day), Qt.formatDateTime(new Date(day), Locale.ShortFormat))

        // Choosing a view makes room for the column by narrowing the others.
        const panel = module.list.parent
        const title = panel.titleWidth
        compare(panel.statWidth, 0)
        Library.selectSource(3) // "recent"
        compare(Library.statKind, "added")
        verify(panel.statWidth > 0)
        verify(panel.titleWidth < title)
        compare(panel.titleWidth + panel.artistWidth + panel.albumWidth + panel.statWidth + panel.timeWidth, panel.width - 24)
        Library.selectSource(4) // "most": a narrow number column
        verify(panel.statWidth < 60)
        Library.selectSource(5) // "never": no extra column
        compare(panel.statWidth, 0)
        compare(panel.titleWidth, title)
    }

    function test_choosingAViewDoesNotEnableRemove() {
        Library.selectSource(1) // a folder
        verify(module.removeButton.enabled)
        Library.selectSource(3) // a view
        verify(!module.removeButton.enabled)
    }

    function test_clickingAViewAsksForIt() {
        module.sourcesPane.list.forceLayout()
        mouseClick(module.sourcesPane.list, 40, module.sourcesPane.rowHeight * 4 + 5)
        compare(Library.calls, ["source:4"])
    }

    // --- 8.5: duplicates, missing files -------------------------------------------------------------

    function test_theViewsOfFilesSayWhereEachFileIs() {
        compare(module.statHeader("path"), "Location")
        const panel = module.list.parent
        const album = panel.albumWidth
        verify(album > 0)
        Library.selectSource(7) // "duplicates"
        compare(Library.statKind, "path")
        verify(panel.hasPath)
        compare(panel.albumWidth, 0) // no album column: the room goes to the location
        verify(panel.statWidth >= 150)
        compare(panel.titleWidth + panel.artistWidth + panel.albumWidth + panel.statWidth + panel.timeWidth, panel.width - 24)
        verify(panel.titleWidth > 120)
        Library.selectSource(5) // "never": the usual columns are back
        verify(!panel.hasPath)
        compare(panel.albumWidth, album)
    }

    function test_theTableShowsThePathOfEachTrackInTheseViews() {
        Library.selectSource(7)
        list_forceLayout()
        const row = module.list.itemAtIndex(0)
        verify(row !== null)
        let shown = []
        for (const child of row.children) {
            if (child.text !== undefined && child.visible)
                shown.push(child.text)
        }
        verify(shown.indexOf("/home/me/Music/album/track1.mp3") >= 0, shown.join(" | "))
        verify(shown.indexOf("Album") < 0) // the album cell is hidden
    }
    function list_forceLayout() { module.list.forceLayout() }

    function test_emptyViewsSayWhy() {
        Library.fill(0)
        Library.view = "duplicates"
        compare(module.emptyText(), "No duplicates: no two tracks share a title, an artist and a length.")
        Library.view = "missing"
        compare(module.emptyText(), "No file is missing.")
    }

    function test_missingTracksCannotBePlayedOnlyForgotten() {
        verify(module.playButton.enabled)
        verify(module.queueButton.enabled)
        verify(!module.forgetButton.visible)
        Library.selectSource(8) // "missing"
        verify(!module.playButton.enabled)
        verify(!module.queueButton.enabled)
        verify(module.forgetButton.visible)
        verify(module.forgetButton.enabled)
        // The count label moves right of the extra button.
        verify(module.countLabel.x >= module.forgetButton.x + module.forgetButton.width)

        // Forgetting asks first, and says how many.
        module.forgetButton.clicked()
        verify(module.confirmForget.visible)
        compare(module.confirmForget.count, 12) // nothing selected: every listed track
        compare(Library.calls.filter(c => c === "forget").length, 0)
        module.confirmForget.cancelButton.clicked()
        verify(!module.confirmForget.visible)
        compare(Library.calls.filter(c => c === "forget").length, 0)

        module.list.forceActiveFocus()
        Library.tracks.click(2, false, false)
        module.forgetButton.clicked()
        compare(module.confirmForget.count, 1)
        module.confirmForget.confirmButton.clicked()
        compare(Library.calls.filter(c => c === "forget").length, 1)
        verify(!module.confirmForget.visible)
    }

    function test_forgettingIsAnsweredWithANotice() {
        Library.missingForgotten(3)
        compare(module.statusLabel.text, "3 missing tracks forgotten")
        Library.missingForgotten(1)
        compare(module.statusLabel.text, "1 missing track forgotten")
        Library.missingForgotten(-1)
        compare(module.statusLabel.text, "The library could not be updated")
    }

    function test_theForgetButtonDoesNothingOutsideTheMissingView() {
        Library.selectSource(1)
        verify(!module.forgetButton.visible)
        module.askForget()
        verify(!module.confirmForget.visible)
    }
}

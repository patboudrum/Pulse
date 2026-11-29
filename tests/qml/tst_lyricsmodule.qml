// The lyrics module, run by qmltestrunner against stand-ins for the C++ singletons (`PlayerController` says what is
// loaded; `Lyrics` holds whatever lyrics a test puts there and logs the seeks).
import QtQuick
import QtTest
import Pulse.Ui

TestCase {
    id: tc
    name: "LyricsModule"; when: windowShown; width: 520; height: 500; visible: true

    LyricsModule {
        id: module
        x: 0; y: 0; width: 520
    }

    SignalSpy { id: shadeSpy; target: module; signalName: "shadeToggled" }
    SignalSpy { id: closeSpy; target: module; signalName: "closeRequested" }

    readonly property var syncedLines: [["One", 1000], ["Two", 3000], ["", 5000], ["Three", 7000]]

    function init() {
        PlayerController.hasMedia = true
        Lyrics.loading = false
        Lyrics.onlineEnabled = false
        Lyrics.onlineState = ""
        Lyrics.setLines([], false, "")
        Lyrics.calls = []
        module.shaded = false
        module.extraHeight = 0
        module.side = false
        module.height = 0
        module.visible = true
        shadeSpy.clear()
        closeSpy.clear()
    }

    function test_noLyricsSaysSoAndWhereTheyAreLookedFor() {
        verify(!module.list.visible)
        compare(module.emptyLabel.text, "No lyrics found")
        verify(module.hintLabel.visible)
        verify(module.hintLabel.text.indexOf(".lrc") >= 0)
        compare(module.sourceLabel.text, "")
    }

    function test_noTrackLoaded() {
        PlayerController.hasMedia = false
        compare(module.emptyLabel.text, "No track loaded")
        verify(!module.hintLabel.visible)
    }

    function test_lookingSaysNothingYet() {
        // Not "No lyrics found" while the files are being read.
        Lyrics.loading = true
        compare(module.emptyLabel.text, "")
        verify(!module.hintLabel.visible)
        Lyrics.loading = false
        compare(module.emptyLabel.text, "No lyrics found")
    }

    function test_listsTheLines() {
        Lyrics.setLines(syncedLines, true, "lrc")
        verify(module.list.visible)
        compare(module.list.count, 4)
        compare(module.emptyLabel.visible, false)
        compare(module.list.itemAtIndex(0).text, "One")
        compare(module.list.itemAtIndex(2).text, "")
    }

    function test_saysWhatTheLyricsAreAndWhereTheyCameFrom() {
        Lyrics.setLines(syncedLines, true, "lrc")
        compare(module.sourceLabel.text, "Synchronized · .lrc file")
        Lyrics.setLines(syncedLines, true, "tag-synced")
        compare(module.sourceLabel.text, "Synchronized · tags")
        Lyrics.setLines([["a"], ["b"]], false, "txt")
        compare(module.sourceLabel.text, "Plain text · .txt file")
        Lyrics.setLines([["a"], ["b"]], false, "tag")
        compare(module.sourceLabel.text, "Plain text · tags")
    }

    function test_theLineBeingSungIsInTheAccentColour() {
        Lyrics.setLines(syncedLines, true, "lrc")
        Lyrics.activeLine = 1
        compare(module.list.itemAtIndex(1).active, true)
        compare(module.list.itemAtIndex(0).active, false)
        Lyrics.activeLine = 3
        compare(module.list.itemAtIndex(1).active, false)
        compare(module.list.itemAtIndex(3).active, true)
        Lyrics.activeLine = -1
        compare(module.list.itemAtIndex(3).active, false)
    }

    function test_plainLyricsHighlightNothing() {
        Lyrics.setLines([["a"], ["b"], ["c"]], false, "txt")
        Lyrics.activeLine = 1 // a plain text has no line being sung, whatever the controller says
        for (let i = 0; i < 3; ++i)
            compare(module.list.itemAtIndex(i).active, false)
    }

    function test_theActiveLineIsKeptInTheMiddle() {
        const lines = []
        for (let i = 0; i < 60; ++i)
            lines.push(["Line " + i, i * 1000])
        Lyrics.setLines(lines, true, "lrc")
        compare(module.list.contentY, 0)
        Lyrics.activeLine = 30
        tryVerify(function () { return module.list.contentY > 0 }, 2000)
        tryVerify(function () {
            const item = module.list.itemAtIndex(30)
            if (!item)
                return false
            const middle = item.y + item.height / 2 - module.list.contentY
            return Math.abs(middle - module.list.height / 2) < 30
        }, 2000)
        // A new track starts again from the top.
        Lyrics.setLines(lines, true, "lrc")
        tryCompare(module.list, "contentY", 0, 2000)
    }

    function test_clickingASyncedLineSeeksToIt() {
        Lyrics.setLines(syncedLines, true, "lrc")
        const item = module.list.itemAtIndex(1)
        mouseClick(item, item.width / 2, item.height / 2)
        compare(Lyrics.calls, ["seek:1"])
        // A gap is not a line to go to.
        const gap = module.list.itemAtIndex(2)
        mouseClick(gap, gap.width / 2, gap.height / 2)
        compare(Lyrics.calls, ["seek:1"])
    }

    function test_clickingPlainLyricsDoesNothing() {
        Lyrics.setLines([["a"], ["b"]], false, "txt")
        const item = module.list.itemAtIndex(0)
        mouseClick(item, item.width / 2, item.height / 2)
        compare(Lyrics.calls, [])
    }

    function test_aLongLineWrapsAndMakesItsRowTaller() {
        Lyrics.setLines([["short"], [Array(60).join("a long line of words ")]], false, "txt")
        verify(module.list.itemAtIndex(1).height > module.list.itemAtIndex(0).height * 2)
    }

    function test_aGapIsShorterThanALine() {
        Lyrics.setLines([["a", 0], ["", 1000], ["b", 2000]], true, "lrc")
        verify(module.list.itemAtIndex(1).height < module.list.itemAtIndex(0).height)
    }

    function test_looksOnlyWhileShownAndOpen() {
        verify(Lyrics.enabled)
        module.shaded = true
        verify(!Lyrics.enabled)
        module.shaded = false
        verify(Lyrics.enabled)
        module.visible = false
        verify(!Lyrics.enabled)
        module.visible = true
        verify(Lyrics.enabled)
    }

    function test_heightFollowsShadeAndExtraHeight() {
        const full = module.implicitHeight
        verify(full > module.moduleHeader.implicitHeight + module.listHeight)
        module.extraHeight = 60
        compare(module.listHeight, 170 + 60)
        compare(module.list.height, 230)
        compare(module.implicitHeight, full + 60)
        module.shaded = true
        compare(module.implicitHeight, module.moduleHeader.implicitHeight)
    }

    // Beside the stack: as tall as the column gives it, never less than a minimum list.
    function test_sideFillsTheHeightItIsGiven() {
        module.width = 280
        module.side = true
        module.height = 500
        const strip = module.moduleHeader.implicitHeight
        compare(module.listHeight, 500 - strip - 8 - module.panelPadding)
        compare(module.list.height, module.listHeight)
        compare(module.panel.height, module.listHeight + module.panelPadding)
        // the panel ends 8 px above the module's bottom edge, like the other modules
        compare(module.panel.y + module.panel.height + 8, 500)
        module.height = 700
        compare(module.list.height, 700 - strip - 8 - module.panelPadding)
    }

    function test_sideNeedsAtLeastAMinimumList() {
        module.side = true
        module.height = 60
        compare(module.listHeight, module.minListHeight)
        compare(module.implicitHeight, module.moduleHeader.implicitHeight + module.minListHeight + module.panelPadding + 8)
    }

    function test_sideShadedIsJustTheStrip() {
        module.side = true
        module.shaded = true
        compare(module.implicitHeight, module.moduleHeader.implicitHeight)
    }

    function test_sideKeepsTheLinesReadable() {
        module.width = 280
        module.side = true
        module.height = 400
        Lyrics.setLines([["A line of the song that is rather long and wraps", 0], ["short", 1000]], true, "lrc")
        tryVerify(function () { return module.list.itemAtIndex(1) !== null }, 2000)
        // the text is inside the panel, with room on both sides
        const item = module.list.itemAtIndex(0)
        verify(item.width <= module.panel.width - 8)
        verify(item.height > module.list.itemAtIndex(1).height)
    }

    function test_stripButtonsAskTheOwner() {
        compare(module.moduleHeader.title, "Lyrics")
        mouseClick(module.moduleHeader.shadeButton)
        compare(shadeSpy.count, 1)
        mouseClick(module.moduleHeader.closeButton)
        compare(closeSpy.count, 1)
    }

    // Phase 9.3: the online lookup (off by default) and what the module says about it.
    function test_withoutTheOnlineLookupTheHintPointsToIt() {
        verify(module.hintLabel.text.indexOf("Online lookup") >= 0)
        Lyrics.onlineEnabled = true
        verify(module.hintLabel.text.indexOf("Online lookup") < 0)
        verify(module.hintLabel.text.indexOf(".lrc") >= 0)
    }

    function test_saysItIsLookingOnline() {
        Lyrics.onlineEnabled = true
        Lyrics.onlineState = "searching"
        compare(module.emptyLabel.text, "Looking for the lyrics online…")
        verify(!module.hintLabel.visible)
        Lyrics.onlineState = ""
        compare(module.emptyLabel.text, "No lyrics found")
    }

    function test_saysWhyTheOnlineLookupFoundNothing() {
        Lyrics.onlineEnabled = true
        Lyrics.onlineState = "notfound"
        compare(module.emptyLabel.text, "No lyrics found")
        compare(module.hintLabel.text, "Not found online either.")
        Lyrics.onlineState = "failed"
        compare(module.hintLabel.text, "The online service could not be reached.")
        Lyrics.onlineState = "untagged"
        verify(module.hintLabel.text.indexOf("title and an artist") >= 0)
        verify(module.hintLabel.visible)
    }

    function test_lyricsFoundOnlineSaySo() {
        Lyrics.onlineEnabled = true
        Lyrics.setLines(syncedLines, true, "online")
        compare(module.sourceLabel.text, "Synchronized · online (LRCLIB)")
        Lyrics.setLines([["a"], ["b"]], false, "online")
        compare(module.sourceLabel.text, "Plain text · online (LRCLIB)")
    }

    function test_leavesTheBareKeysAlone() {
        verify(!module.popupOpen)
    }
}

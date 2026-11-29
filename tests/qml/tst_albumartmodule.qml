// The album-art module, run by qmltestrunner against stand-ins for the C++ singletons (`PlayerController` says what is
// loaded; `Covers` hands out a test picture or none).
import QtQuick
import QtTest
import Pulse.Ui

TestCase {
    id: tc
    name: "AlbumArtModule"; when: windowShown; width: 520; height: 400; visible: true

    AlbumArtModule {
        id: module
        x: 0; y: 0; width: 520
    }

    SignalSpy { id: shadeSpy; target: module; signalName: "shadeToggled" }
    SignalSpy { id: closeSpy; target: module; signalName: "closeRequested" }

    function init() {
        PlayerController.hasMedia = true
        PlayerController.source = "/home/me/Music/queen/bohemian.flac"
        PlayerController.title = "Bohemian Rhapsody"
        PlayerController.artist = "Queen"
        PlayerController.album = "A Night at the Opera"
        Covers.testImage = ""
        Covers.requested = []
        OnlineCover.url = ""
        OnlineCover.state = ""
        module.side = false
        module.width = 520
        module.shaded = false
        module.extraHeight = 0
        shadeSpy.clear()
        closeSpy.clear()
    }

    function test_showsTheLoadedTrack() {
        compare(module.path, "/home/me/Music/queen/bohemian.flac")
        compare(module.titleLabel.text, "Bohemian Rhapsody")
        verify(module.titleLabel.visible)
        compare(module.moduleHeader.title, "Album art")
    }

    function test_asksForTheCoverOfTheLoadedFile() {
        compare(module.cover.path, "/home/me/Music/queen/bohemian.flac")
        verify(Covers.requested.indexOf("/home/me/Music/queen/bohemian.flac") >= 0)
        PlayerController.source = "/home/me/Music/abba/waterloo.mp3"
        verify(Covers.requested.indexOf("/home/me/Music/abba/waterloo.mp3") >= 0)
    }

    function test_noCoverShowsAnEmptyFrameThatSaysSo() {
        // `Covers.testImage` is empty: no picture ever arrives, as for a file with no cover.
        verify(!module.cover.hasCover)
        compare(module.cover.emptyText, "No cover found")
        verify(module.cover.showIcon)
    }

    function test_theCoverArrivesWhenThereIsOne() {
        Covers.testImage = Qt.resolvedUrl("cover-red.png")
        PlayerController.source = "/home/me/Music/queen/other.flac" // a new request, now answered
        tryVerify(function () { return module.cover.hasCover }, 5000)
        verify(module.cover.image.visible)
    }

    // Phase 9.3: the cover fetched online (when the user allowed it) fills in for a file that has none.
    function test_theOnlineCoverFillsInForAFileWithoutOne() {
        verify(!module.cover.hasCover)
        OnlineCover.url = Qt.resolvedUrl("cover-red.png")
        tryVerify(function () { return module.cover.hasCover }, 5000)
        verify(module.cover.hasFallback)
        verify(module.cover.fallbackImage.visible)
        verify(!module.cover.image.visible)
    }

    function test_theFilesOwnCoverBeatsTheOnlineOne() {
        Covers.testImage = Qt.resolvedUrl("cover-red.png")
        PlayerController.source = "/home/me/Music/queen/own.flac"
        OnlineCover.url = Qt.resolvedUrl("cover-red.png")
        tryVerify(function () { return module.cover.hasOwnCover }, 5000)
        verify(!module.cover.hasFallback)
        verify(!module.cover.fallbackImage.visible)
    }

    function test_saysWhatTheOnlineLookupIsDoing() {
        compare(module.cover.emptyText, "No cover found")
        OnlineCover.state = "searching"
        compare(module.cover.emptyText, "Looking for the cover online…")
        OnlineCover.state = "failed"
        verify(module.cover.emptyText.indexOf("could not be reached") >= 0)
        OnlineCover.state = "untagged"
        verify(module.cover.emptyText.indexOf("album tag") >= 0)
        OnlineCover.state = "notfound"
        compare(module.cover.emptyText, "No cover found")
    }

    function test_onlyAShownModuleLetsTheControllerLook() {
        module.visible = true
        module.shaded = false
        compare(OnlineCover.enabled, true)
        module.shaded = true
        compare(OnlineCover.enabled, false)
        module.shaded = false
        module.visible = false
        compare(OnlineCover.enabled, false)
        module.visible = true
        compare(OnlineCover.enabled, true)
    }

    function test_nothingLoadedShowsNoTrack() {
        PlayerController.hasMedia = false
        compare(module.path, "")
        verify(!module.titleLabel.visible)
        compare(module.cover.emptyText, "")
        compare(module.cover.path, "")
    }

    function test_aTrackWithoutTagsHidesTheEmptyLines() {
        PlayerController.artist = ""
        PlayerController.album = ""
        verify(module.titleLabel.visible)
        // (only the title is left; the others take no room)
        compare(module.titleLabel.text, "Bohemian Rhapsody")
    }

    function test_heightFollowsShadeAndExtraHeight() {
        const full = module.implicitHeight
        verify(full > module.moduleHeader.implicitHeight + module.coverSize)
        compare(module.coverSize, 150)
        module.extraHeight = 60
        compare(module.coverSize, 210)
        compare(module.cover.width, 210)
        compare(module.implicitHeight, full + 60)
        module.shaded = true
        compare(module.implicitHeight, module.moduleHeader.implicitHeight)
    }

    // Beside the stack: a narrow panel, the cover as wide as it allows and the text under it.
    function test_sidePanelPutsTheTextUnderASquareCover() {
        module.width = 220
        module.side = true
        wait(50) // the layout settles (anchors are polished, not immediate)
        compare(module.margin, 6)
        compare(module.coverSize, 220 - 2 * 6 - 2 * 10)
        compare(module.cover.width, module.cover.height)
        compare(module.cover.width, module.coverSize)
        // the text starts under the cover, not beside it
        verify(module.titleLabel.mapToItem(module.panel, 0, 0).y >= module.cover.y + module.cover.height)
        compare(module.titleLabel.mapToItem(module.panel, 0, 0).x, module.pad)
        // the panel holds both
        verify(module.panel.height > module.coverSize + 2 * module.pad)
        compare(module.implicitHeight, module.moduleHeader.implicitHeight + module.panel.height + 8)
        // no extra height to give: the picture does not follow it
        module.extraHeight = 60
        compare(module.coverSize, 220 - 2 * 6 - 2 * 10)
    }

    // The column is wider when the lyrics are shown too: the cover stays at 200 px, in the middle.
    function test_sideCoverStopsGrowingAndIsCentred() {
        module.width = 280
        module.side = true
        wait(50)
        compare(module.coverSize, 200)
        compare(module.cover.width, 200)
        compare(module.cover.x, Math.round((module.panel.width - 200) / 2))
    }

    function test_sidePanelStaysShortWithLongTags() {
        module.width = 220
        module.side = true
        PlayerController.title = "A very long title that goes on and on and on and on and on, far beyond the width"
        PlayerController.album = "An equally long album name that has to be cut short somewhere sensible"
        wait(50)
        // two lines of title at most: the panel does not grow without limit
        verify(module.panel.height < 330)
        verify(module.titleLabel.height <= 2 * module.titleLabel.font.pixelSize * 1.6)
    }

    function test_sideShadedIsJustTheStrip() {
        module.width = 220
        module.side = true
        module.shaded = true
        compare(module.implicitHeight, module.moduleHeader.implicitHeight)
    }

    function test_stripButtonsAskTheOwner() {
        mouseClick(module.moduleHeader.shadeButton)
        compare(shadeSpy.count, 1)
        mouseClick(module.moduleHeader.closeButton)
        compare(closeSpy.count, 1)
    }

    function test_leavesTheBareKeysAlone() {
        verify(!module.popupOpen)
    }
}

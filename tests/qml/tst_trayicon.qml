// The notification-area icon's menu: what it shows and what each entry asks for. The icon itself is the desktop's
// (a StatusNotifierItem; Qt Labs on Windows): what is tested is the menu, the tooltip and the clicks, against
// stand-ins for the C++ singletons (`PlayerController`, `Tray`) and the `SystemTray` element.
import QtQuick
import QtTest
import Pulse.Ui
import Pulse.Settings

TestCase {
    id: tc
    name: "TrayIcon"; when: windowShown; width: 200; height: 100; visible: true

    TrayIcon {
        id: icon
        windows: false // the portable backend, whatever the platform (the Windows one: tst_traybackendwindows)
    }

    function item(id) {
        for (const entry of icon.items)
            if (entry.id === id)
                return entry
        return null
    }

    function init() {
        PlayerController.calls = []
        PlayerController.hasMedia = true
        PlayerController.artist = "Queen"
        PlayerController.title = "Bohemian Rhapsody"
        PlayerController.state = PlayerController.Stopped
        Tray.calls = []
        Tray.windowHidden = false
        Tray.iconWanted = true
        icon.portable.available = false
    }

    function test_theIconFollowsTheOption() {
        compare(icon.windows, false)
        Tray.iconWanted = true
        compare(icon.portable.visible, true)
        Tray.iconWanted = false
        compare(icon.portable.visible, false)
    }

    function test_theNotificationAreaIsReportedToTheController() {
        compare(Tray.available, false) // no panel: nothing may be hidden
        icon.portable.available = true
        compare(Tray.available, true)
        icon.portable.available = false
        compare(Tray.available, false)
    }

    function test_theTooltipAndTheFirstEntryNameTheTrack() {
        compare(icon.portable.tooltip, "Queen — Bohemian Rhapsody")
        compare(item("track").text, "Queen — Bohemian Rhapsody")
        compare(item("track").visible, true)
        compare(item("track").enabled, false) // a label, not a command
        PlayerController.artist = ""
        compare(icon.portable.tooltip, "Bohemian Rhapsody")
        PlayerController.hasMedia = false
        compare(icon.portable.tooltip, "PULSE")
        compare(item("track").visible, false)
    }

    function test_theMenuIsInTheDocumentedOrder() {
        const ids = []
        for (const entry of icon.portable.items)
            ids.push(entry.separator === true ? "-" : entry.id)
        compare(ids, ["track", "-", "playpause", "previous", "next", "-", "showhide", "-", "quit"])
    }

    function test_playPauseFollowsThePlayerState() {
        compare(item("playpause").text, "Play")
        PlayerController.state = PlayerController.Playing
        compare(item("playpause").text, "Pause")
        PlayerController.state = PlayerController.Paused
        compare(item("playpause").text, "Play")
    }

    function test_theTransportEntriesAskThePlayer() {
        icon.portable.itemTriggered("playpause")
        icon.portable.itemTriggered("previous")
        icon.portable.itemTriggered("next")
        compare(PlayerController.calls, ["pause", "previous", "next"])
    }

    function test_showHideFollowsTheWindowAndTogglesIt() {
        compare(item("showhide").text, "Hide PULSE")
        icon.portable.itemTriggered("showhide")
        compare(Tray.calls, ["toggle"])
        compare(Tray.windowHidden, true)
        compare(item("showhide").text, "Show PULSE")
        icon.portable.itemTriggered("showhide")
        compare(Tray.windowHidden, false)
    }

    function test_quitAsksTheController() {
        icon.portable.itemTriggered("quit")
        compare(Tray.calls, ["quit"])
    }

    function test_anUnknownEntryDoesNothing() {
        icon.portable.itemTriggered("track") // the label
        icon.portable.itemTriggered("bogus")
        compare(Tray.calls, [])
        compare(PlayerController.calls, [])
    }

    function test_aClickTogglesTheWindowAndAMiddleClickPlaysOrPauses() {
        icon.portable.activated()
        compare(Tray.calls, ["toggle"])
        icon.portable.middleClicked()
        compare(PlayerController.calls, ["pause"])
    }
}

// Keyboard shortcuts and menus of the player, run by qmltestrunner against stand-ins for the C++
// singletons (tests/qml/imports): what the actions *ask* of the controller is logged and checked.
import QtQuick
import QtQuick.Controls.Basic
import QtTest
import Pulse.Ui
import Pulse.Settings

TestCase {
    id: tc
    name: "PlayerActions"; when: windowShown; width: 500; height: 400; visible: true

    PlayerActions {
        id: actions
        suspended: menuBar.menuOpen
    }
    PlayerMenuBar {
        id: menuBar
        actions: actions
        x: 0; y: 0
    }
    PulseSlider {
        id: slider
        x: 20; y: 100; width: 200; height: 20
    }

    function init() {
        PlayerController.calls = []
        PlayerController.hasMedia = true
        PlayerController.queueLength = 3
        PlayerController.hasNext = true
        PlayerController.position = 10
        PlayerController.volume = 0.8
        PlayerController.muted = false
        PlayerController.repeat = 0
        actions.forceActiveFocus()
    }

    function test_transportKeys() {
        keyClick(Qt.Key_X); keyClick(Qt.Key_C); keyClick(Qt.Key_V); keyClick(Qt.Key_Z); keyClick(Qt.Key_B)
        compare(PlayerController.calls, ["play", "pause", "stop", "previous", "next"])
    }
    function test_noMediaNoTransport() {
        PlayerController.hasMedia = false
        PlayerController.queueLength = 0
        PlayerController.hasNext = false
        keyClick(Qt.Key_X); keyClick(Qt.Key_C); keyClick(Qt.Key_Right)
        compare(PlayerController.calls, [])
    }
    function test_arrowsSeekAndChangeVolume() {
        keyClick(Qt.Key_Right)
        keyClick(Qt.Key_Left)
        compare(PlayerController.calls, ["seek:15", "seek:5"])
        keyClick(Qt.Key_Up)
        fuzzyCompare(PlayerController.volume, 0.85, 1e-9)
        keyClick(Qt.Key_Down); keyClick(Qt.Key_Down)
        fuzzyCompare(PlayerController.volume, 0.75, 1e-9)
    }
    function test_seekBackStopsAtZero() {
        PlayerController.position = 2
        keyClick(Qt.Key_Left)
        compare(PlayerController.calls, ["seek:0"])
    }
    function test_volumeStaysInRange() {
        PlayerController.volume = 0.98
        keyClick(Qt.Key_Up)
        compare(PlayerController.volume, 1)
        PlayerController.volume = 0.02
        keyClick(Qt.Key_Down)
        compare(PlayerController.volume, 0)
    }
    function test_focusedSliderKeepsTheArrows() {
        slider.forceActiveFocus()
        verify(slider.activeFocus)
        keyClick(Qt.Key_Right)
        keyClick(Qt.Key_Up)
        compare(PlayerController.calls, [])           // neither a seek nor a volume change…
        compare(PlayerController.volume, 0.8)
        // …and the bare-letter shortcuts still work from there.
        keyClick(Qt.Key_X)
        compare(PlayerController.calls, ["play"])
    }
    function test_muteShuffleRepeat() {
        keyClick(Qt.Key_M)
        compare(PlayerController.muted, true)
        keyClick(Qt.Key_M)
        compare(PlayerController.muted, false)
        keyClick(Qt.Key_S)
        compare(PlayerController.shuffle, true)
        keyClick(Qt.Key_R); compare(PlayerController.repeat, 1)
        keyClick(Qt.Key_R); compare(PlayerController.repeat, 2)
        keyClick(Qt.Key_R); compare(PlayerController.repeat, 0)
    }
    function test_remainingTimeIsPersistedSetting() {
        keyClick(Qt.Key_T, Qt.ControlModifier)
        compare(Settings.showRemainingTime, true)
        keyClick(Qt.Key_T, Qt.ControlModifier)
        compare(Settings.showRemainingTime, false)
    }
    function test_openMenuTakesTheKeys() {
        const fileTitle = menuBar.itemAt(0)
        verify(fileTitle)
        mouseClick(fileTitle)
        tryVerify(() => menuBar.menuOpen)
        // Navigating the open menu must not seek, change the volume or start playback.
        keyClick(Qt.Key_Down); keyClick(Qt.Key_Right); keyClick(Qt.Key_Left); keyClick(Qt.Key_X)
        compare(PlayerController.calls, [])
        compare(PlayerController.volume, 0.8)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !menuBar.menuOpen)
        keyClick(Qt.Key_X)
        compare(PlayerController.calls, ["play"])
    }
    // Phase 11.2: the menus are reached with the keyboard alone: Alt + the underlined letter opens one, Down / Up
    // pick an entry, Enter runs it, Escape closes. (Left / Right do not pass from one menu to the next: Qt's
    // menu bar leaves that to the pointer; Alt + another letter goes there directly.)
    SignalSpy { id: openSpy; target: actions; signalName: "openRequested" }
    function test_menusOpenWithAltAndTheirLetter() {
        openSpy.clear()
        keyClick(Qt.Key_F, Qt.AltModifier)
        tryVerify(() => menuBar.menuOpen)
        keyClick(Qt.Key_Down)                        // the first entry: Open files…
        keyClick(Qt.Key_Return)
        tryVerify(() => !menuBar.menuOpen)
        compare(openSpy.count, 1)
        keyClick(Qt.Key_V, Qt.AltModifier)           // View
        tryVerify(() => menuBar.menuOpen)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !menuBar.menuOpen)
        keyClick(Qt.Key_O, Qt.AltModifier)           // Options
        tryVerify(() => menuBar.menuOpen)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !menuBar.menuOpen)
    }
    // Phase 9.4: the Big Clock and the Waveform Seeker are shown / hidden and shaded from the View menu and by Alt+B / Alt+W.
    function test_bigClockAndWaveformShortcuts() {
        Settings.bigClockVisible = false
        Settings.waveformVisible = false
        compare(actions.bigClock.shortcutText, "Alt+B")
        compare(actions.waveform.shortcutText, "Alt+W")
        keyClick(Qt.Key_B, Qt.AltModifier)
        compare(Settings.bigClockVisible, true)
        keyClick(Qt.Key_W, Qt.AltModifier)
        compare(Settings.waveformVisible, true)
        keyClick(Qt.Key_B, Qt.AltModifier)
        compare(Settings.bigClockVisible, false)
        keyClick(Qt.Key_W, Qt.AltModifier)
        compare(Settings.waveformVisible, false)
        // bare B and W did nothing to the player's transport (B is "next", Alt+B is not)
        compare(PlayerController.calls, [])
    }
    function test_shadingNeedsAVisibleModule() {
        Settings.bigClockVisible = false
        Settings.waveformVisible = false
        compare(actions.shadeBigClock.enabled, false)
        compare(actions.shadeWaveform.enabled, false)
        Settings.bigClockVisible = true
        Settings.waveformVisible = true
        compare(actions.shadeBigClock.enabled, true)
        compare(actions.shadeWaveform.enabled, true)
        Settings.bigClockVisible = false
        Settings.waveformVisible = false
    }
    function test_menuStructure() {
        compare(menuBar.count, 5)
        const titles = []
        for (let i = 0; i < menuBar.count; ++i)
            titles.push(menuBar.itemAt(i).text)
        compare(titles, ["&File", "&Play", "&Options", "&View", "&Help"])
    }
    // Phase 9.3: turning an online lookup on is asked first (the window opens the question); turning it off is not.
    function test_onlineLookupIsAskedBeforeItIsTurnedOn() {
        const asked = []
        menuBar.onlineConsentRequested.connect(kind => asked.push(kind))
        Settings.onlineLyrics = false
        Settings.onlineCovers = false
        compare(menuBar.onlineLyricsItem.marked, false)
        menuBar.onlineLyricsItem.triggered()
        menuBar.onlineCoversItem.triggered()
        compare(asked, ["lyrics", "covers"])
        // asking does not turn anything on: only the answer to the dialog does
        compare(Settings.onlineLyrics, false)
        compare(Settings.onlineCovers, false)
    }
    function test_onlineLookupTurnsOffWithoutAsking() {
        const asked = []
        menuBar.onlineConsentRequested.connect(kind => asked.push(kind))
        Settings.onlineLyrics = true
        Settings.onlineCovers = true
        compare(menuBar.onlineLyricsItem.marked, true)
        menuBar.onlineLyricsItem.triggered()
        menuBar.onlineCoversItem.triggered()
        compare(Settings.onlineLyrics, false)
        compare(Settings.onlineCovers, false)
        compare(asked, [])
    }
    // Phase 10.1: the icon and "closing keeps PULSE in the icon" are two plain options; the second needs the icon.
    function test_trayOptionsAreToggledFromTheOptionsMenu() {
        Settings.trayIcon = true
        Settings.closeToTray = false
        compare(menuBar.trayIconItem.marked, true)
        compare(menuBar.closeToTrayItem.marked, false)
        compare(menuBar.closeToTrayItem.enabled, true)
        menuBar.closeToTrayItem.triggered()
        compare(Settings.closeToTray, true)
        compare(menuBar.closeToTrayItem.marked, true)
        menuBar.trayIconItem.triggered()
        compare(Settings.trayIcon, false)
        compare(menuBar.trayIconItem.marked, false)
        compare(menuBar.closeToTrayItem.enabled, false) // no icon: nothing to close into
        menuBar.trayIconItem.triggered()
        compare(Settings.trayIcon, true)
        Settings.closeToTray = false
    }
    // Phase 10.4: a notification when the track changes is an option of the same submenu, off until asked for.
    function test_trackNotificationsAreAnOptionOffByDefault() {
        Settings.trackNotifications = false
        compare(menuBar.trackNotificationsItem.marked, false)
        menuBar.trackNotificationsItem.triggered()
        compare(Settings.trackNotifications, true)
        compare(menuBar.trackNotificationsItem.marked, true)
        menuBar.trackNotificationsItem.triggered()
        compare(Settings.trackNotifications, false)
    }
    function test_shortcutLabels() {
        compare(actions.play.shortcutText, "X")
        compare(actions.seekForward.shortcutText, "→")
        compare(actions.open.shortcutText, "Ctrl+O")
    }
    // Phase 5.2: the file commands, and the dialogs they ask the window for.
    function test_fileCommandsAskTheWindowForTheirDialog() {
        const asked = []
        actions.openRequested.connect(() => asked.push("open"))
        actions.addRequested.connect(() => asked.push("add"))
        actions.openFolderRequested.connect(() => asked.push("openFolder"))
        actions.addFolderRequested.connect(() => asked.push("addFolder"))
        actions.open.trigger()
        actions.add.trigger()
        actions.openFolder.trigger()
        actions.addFolder.trigger()
        compare(asked, ["open", "add", "openFolder", "addFolder"])
        compare(actions.add.shortcutText, "Ctrl+Shift+O")
        compare(actions.openFolder.shortcutText, "Ctrl+Shift+F")
        compare(actions.addFolder.shortcutText, "Ctrl+Shift+D")
    }
    function test_fileMenuListsTheFolderCommands() {
        const file = menuBar.menuAt(0)
        const texts = []
        for (let i = 0; i < file.count; ++i)
            if (file.itemAt(i).action)
                texts.push(file.itemAt(i).action.text)
        compare(texts, ["Open files…", "Add files…", "Open folder…", "Add folder…", "Save playlist…", "Quit"])
    }
    // Phase 5.3: saving needs a playlist, and asks the window for the dialog.
    function test_savePlaylistAsksForItsDialogWhenThereIsAList() {
        const asked = []
        actions.savePlaylistRequested.connect(() => asked.push("save"))
        compare(actions.savePlaylist.shortcutText, "Ctrl+S")
        Playlist.fill(0)
        compare(actions.savePlaylist.enabled, false)
        Playlist.fill(2)
        compare(actions.savePlaylist.enabled, true)
        actions.savePlaylist.trigger()
        compare(asked, ["save"])
    }
    function test_audioOutputSubmenuListsDevices() {
        const options = menuBar.menuAt(2)
        options.open()
        tryVerify(() => options.opened)
        // "Audio output" is the third entry (after "Show remaining time" and the separator… and Language).
        let output = null
        for (let i = 0; i < options.count; ++i) {
            const item = options.itemAt(i)
            if (item.subMenu && item.subMenu.title === "Audio output")
                output = item.subMenu
        }
        verify(output)
        output.open()
        tryVerify(() => output.opened)
        compare(PlayerController.calls.indexOf("refresh") >= 0, true)
        compare(output.count, 2)
        compare(output.itemAt(1).text, "Speakers")
        output.itemAt(1).triggered()
        compare(PlayerController.calls.indexOf("output:a") >= 0, true)
        options.close()
    }
    function test_equalizerActionTogglesTheModule() {
        Settings.equalizerVisible = true
        compare(actions.equalizer.shortcutText, "Alt+G")
        keyClick(Qt.Key_G, Qt.AltModifier)
        compare(Settings.equalizerVisible, false)
        keyClick(Qt.Key_G, Qt.AltModifier)
        compare(Settings.equalizerVisible, true)
    }
    function test_viewMenuListsTheEqualizer() {
        const view = menuBar.menuAt(3)
        let found = false
        for (let i = 0; i < view.count; ++i)
            if (view.itemAt(i).text === "Equalizer")
                found = true
        verify(found)
    }
    function test_shadeActionsFollowTheModules() {
        Settings.equalizerVisible = true
        Settings.equalizerShaded = false
        verify(actions.shadeEqualizer.enabled)
        actions.shadeEqualizer.toggle()
        compare(Settings.equalizerShaded, true)
        actions.shadeEqualizer.toggle()
        compare(Settings.equalizerShaded, false)
        // Nothing to roll up while the module is hidden (the state itself is kept).
        Settings.playlistShaded = true
        Settings.playlistVisible = false
        verify(!actions.shadePlaylist.enabled)
        compare(actions.shadePlaylist.checked, true)
        Settings.playlistVisible = true
        Settings.playlistShaded = false
    }
    function test_viewMenuListsTheShadeEntries() {
        const view = menuBar.menuAt(3)
        const texts = []
        for (let i = 0; i < view.count; ++i)
            texts.push(view.itemAt(i).text)
        verify(texts.indexOf("Roll up the equalizer") >= 0)
        verify(texts.indexOf("Roll up the playlist") >= 0)
    }
    function test_miniPlayerActionSwitchesTheLayoutMode() {
        Settings.layoutMode = "stacked"
        compare(actions.miniPlayer.shortcutText, "Ctrl+Shift+M")
        compare(actions.miniPlayer.checked, false)
        actions.miniPlayer.toggle()
        compare(Settings.layoutMode, "mini")
        compare(actions.miniPlayer.checked, true)
        actions.miniPlayer.toggle()
        compare(Settings.layoutMode, "stacked")
    }
    function test_modulesCannotBeToggledInTheMiniPlayer() {
        Settings.equalizerVisible = true
        Settings.playlistVisible = true
        Settings.layoutMode = "mini"
        verify(!actions.equalizer.enabled)
        verify(!actions.playlist.enabled)
        verify(!actions.shadeEqualizer.enabled)
        verify(!actions.shadePlaylist.enabled)
        Settings.layoutMode = "stacked"
        verify(actions.equalizer.enabled)
        verify(actions.playlist.enabled)
        verify(actions.shadeEqualizer.enabled)
    }
    function test_viewMenuListsTheMiniPlayer() {
        const view = menuBar.menuAt(3)
        const texts = []
        for (let i = 0; i < view.count; ++i)
            texts.push(view.itemAt(i).text)
        verify(texts.indexOf("Mini player") >= 0)
    }
    function test_detachedActionSwitchesTheLayoutMode() {
        Settings.layoutMode = "stacked"
        WindowMemory.positioning = true
        verify(actions.detached.enabled)
        compare(actions.detached.checked, false)
        actions.detached.toggle()
        compare(Settings.layoutMode, "detached")
        compare(actions.detached.checked, true)
        // The modules are still there, in their windows: they can be shown, hidden and rolled up.
        verify(actions.equalizer.enabled)
        verify(actions.shadePlaylist.enabled)
        actions.detached.toggle()
        compare(Settings.layoutMode, "stacked")
    }
    function test_detachedIsUnavailableWhereWindowsCannotBePlaced() {
        Settings.layoutMode = "stacked"
        WindowMemory.positioning = false // Wayland
        verify(!actions.detached.enabled)
        WindowMemory.positioning = true
        Settings.layoutMode = "mini"
        verify(!actions.detached.enabled, "the mini-player has no modules to detach")
        Settings.layoutMode = "stacked"
    }
    function test_theMiniPlayerGoesBackToTheLayoutItCameFrom() {
        Settings.layoutMode = "detached"
        compare(actions.fullMode, "detached")
        actions.miniPlayer.toggle()
        compare(Settings.layoutMode, "mini")
        compare(actions.fullMode, "detached")
        actions.miniPlayer.toggle()
        compare(Settings.layoutMode, "detached")
        Settings.layoutMode = "stacked"
        compare(actions.fullMode, "stacked")
    }
    function test_viewMenuListsTheDetachedLayout() {
        const view = menuBar.menuAt(3)
        const texts = []
        for (let i = 0; i < view.count; ++i)
            texts.push(view.itemAt(i).text)
        verify(texts.indexOf("Separate windows") >= 0)
    }
}

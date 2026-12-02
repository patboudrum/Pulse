import QtQuick
import Pulse.Settings
import Pulse.Ui

// Every command of the player, defined once: the menus, the keyboard shortcuts and the buttons'
// tooltips all read the same actions, so a label, a shortcut or an "enabled" rule is never written
// twice. What only the window can do (file dialogs, closing…) is a signal that Main.qml answers.
//
// Shortcuts are window-wide. The arrow keys are also what a focused slider uses: PulseSlider
// claims them while it has the focus (Keys.onShortcutOverride), so there they adjust the slider
// and everywhere else they seek / change the volume.
Item {
    id: root

    // Bare keys belong to a menu or a dialog while one is open.
    property bool suspended: false

    readonly property real seekStep: 5       // seconds
    readonly property real volumeStep: 0.05  // knob position
    readonly property bool hasTracks: PlayerController.hasMedia || PlayerController.queueLength > 0
    // The modules (equalizer, playlist, library, album art, lyrics, big clock, waveform) exist in the stacked window and in their own windows (detached): the
    // mini-player has none.
    readonly property bool stacked: Settings.layoutMode !== "mini"
    // The layout the mini-player goes back to: the last one that was not the mini-player.
    property string fullMode: Settings.layoutMode === "mini" ? "stacked" : Settings.layoutMode
    Connections {
        target: Settings
        function onLayoutModeChanged() {
            if (Settings.layoutMode !== "mini")
                root.fullMode = Settings.layoutMode
        }
    }

    signal openRequested
    signal addRequested
    signal openFolderRequested
    signal addFolderRequested
    signal savePlaylistRequested
    signal quitRequested
    signal minimizeRequested
    signal toggleMaximizeRequested
    signal skinsRequested
    signal shortcutsRequested
    signal aboutRequested

    visible: false

    // --- File ---------------------------------------------------------------------------------
    property alias open: openAction
    property alias add: addAction
    property alias openFolder: openFolderAction
    property alias addFolder: addFolderAction
    property alias savePlaylist: savePlaylistAction
    property alias quit: quitAction
    // --- Play ---------------------------------------------------------------------------------
    property alias previous: previousAction
    property alias play: playAction
    property alias pause: pauseAction
    property alias stop: stopAction
    property alias next: nextAction
    property alias seekBack: seekBackAction
    property alias seekForward: seekForwardAction
    property alias volumeUp: volumeUpAction
    property alias volumeDown: volumeDownAction
    property alias mute: muteAction
    property alias shuffle: shuffleAction
    property alias repeat: repeatAction
    // --- Options / View -----------------------------------------------------------------------
    property alias remainingTime: remainingTimeAction
    property alias reduceTransparency: reduceTransparencyAction
    property alias reduceMotion: reduceMotionAction
    property alias equalizer: equalizerAction
    property alias playlist: playlistAction
    property alias library: libraryAction
    property alias albumArt: albumArtAction
    property alias lyrics: lyricsAction
    property alias bigClock: bigClockAction
    property alias waveform: waveformAction
    property alias shadeEqualizer: shadeEqualizerAction
    property alias shadePlaylist: shadePlaylistAction
    property alias shadeLibrary: shadeLibraryAction
    property alias shadeAlbumArt: shadeAlbumArtAction
    property alias shadeLyrics: shadeLyricsAction
    property alias shadeBigClock: shadeBigClockAction
    property alias shadeWaveform: shadeWaveformAction
    property alias miniPlayer: miniPlayerAction
    property alias detached: detachedAction
    property alias minimize: minimizeAction
    property alias toggleMaximize: toggleMaximizeAction
    property alias skins: skinsAction
    // --- Help ---------------------------------------------------------------------------------
    property alias shortcuts: shortcutsAction
    property alias about: aboutAction

    // Label of the repeat command: it names the current mode.
    readonly property string repeatText: PlayerController.repeat === PlayerController.RepeatAll ? qsTr("Repeat: all")
        : (PlayerController.repeat === PlayerController.RepeatOne ? qsTr("Repeat: one") : qsTr("Repeat: off"))

    PulseAction {
        id: openAction
        text: qsTr("Open files…")
        shortcut: "Ctrl+O"
        onTriggered: root.openRequested()
    }
    PulseAction {
        id: addAction
        text: qsTr("Add files…")
        shortcut: "Ctrl+Shift+O"
        onTriggered: root.addRequested()
    }
    PulseAction {
        id: openFolderAction
        text: qsTr("Open folder…")
        shortcut: "Ctrl+Shift+F"
        onTriggered: root.openFolderRequested()
    }
    PulseAction {
        id: addFolderAction
        text: qsTr("Add folder…")
        shortcut: "Ctrl+Shift+D"
        onTriggered: root.addFolderRequested()
    }
    PulseAction {
        id: savePlaylistAction
        text: qsTr("Save playlist…")
        shortcut: "Ctrl+S"
        enabled: Playlist.count > 0
        onTriggered: root.savePlaylistRequested()
    }
    PulseAction {
        id: quitAction
        text: qsTr("Quit")
        shortcut: "Ctrl+Q"
        onTriggered: root.quitRequested()
    }

    PulseAction {
        id: previousAction
        text: qsTr("Previous")
        shortcut: "Z"
        enabled: root.hasTracks && !root.suspended
        onTriggered: PlayerController.previous()
    }
    PulseAction {
        id: playAction
        text: qsTr("Play")
        shortcut: "X"
        enabled: root.hasTracks && !root.suspended
        onTriggered: PlayerController.play()
    }
    PulseAction {
        id: pauseAction
        text: qsTr("Pause")
        shortcut: "C"
        enabled: PlayerController.hasMedia && !root.suspended
        onTriggered: PlayerController.togglePlayPause()
    }
    PulseAction {
        id: stopAction
        text: qsTr("Stop")
        shortcut: "V"
        enabled: PlayerController.hasMedia && !root.suspended
        onTriggered: PlayerController.stop()
    }
    PulseAction {
        id: nextAction
        text: qsTr("Next")
        shortcut: "B"
        enabled: PlayerController.hasNext && !root.suspended
        onTriggered: PlayerController.next()
    }
    PulseAction {
        id: seekBackAction
        text: qsTr("Back 5 seconds")
        shortcut: "Left"
        enabled: PlayerController.hasMedia && !root.suspended
        onTriggered: PlayerController.seek(Math.max(0, PlayerController.position - root.seekStep))
    }
    PulseAction {
        id: seekForwardAction
        text: qsTr("Forward 5 seconds")
        shortcut: "Right"
        enabled: PlayerController.hasMedia && !root.suspended
        onTriggered: PlayerController.seek(PlayerController.position + root.seekStep)
    }
    PulseAction {
        id: volumeUpAction
        text: qsTr("Volume up")
        shortcut: "Up"
        enabled: !root.suspended
        // Rounded so that repeated steps land on 0.05, 0.10… and not on 0.15000000000000002.
        onTriggered: PlayerController.volume = Math.min(1, Math.round((PlayerController.volume + root.volumeStep) * 100) / 100)
    }
    PulseAction {
        id: volumeDownAction
        text: qsTr("Volume down")
        shortcut: "Down"
        enabled: !root.suspended
        onTriggered: PlayerController.volume = Math.max(0, Math.round((PlayerController.volume - root.volumeStep) * 100) / 100)
    }
    PulseAction {
        id: muteAction
        text: qsTr("Mute")
        shortcut: "M"
        checkable: true
        checked: PlayerController.muted
        enabled: !root.suspended
        onToggled: PlayerController.muted = checked
    }
    PulseAction {
        id: shuffleAction
        text: qsTr("Shuffle")
        shortcut: "S"
        checkable: true
        checked: PlayerController.shuffle
        enabled: !root.suspended
        onToggled: PlayerController.shuffle = checked
    }
    PulseAction {
        id: repeatAction
        text: root.repeatText
        label: qsTr("Repeat")
        shortcut: "R"
        enabled: !root.suspended
        // Off → all → one, as the repeat mode enum goes.
        onTriggered: PlayerController.repeat = (PlayerController.repeat + 1) % 3
    }

    PulseAction {
        id: remainingTimeAction
        text: qsTr("Show remaining time")
        shortcut: "Ctrl+T"
        checkable: true
        checked: Settings.showRemainingTime
        onToggled: Settings.showRemainingTime = checked
    }
    PulseAction {
        id: reduceTransparencyAction
        text: qsTr("Reduce transparency")
        checkable: true
        checked: Settings.reduceTransparency
        onToggled: Settings.reduceTransparency = checked
    }
    PulseAction {
        id: reduceMotionAction
        text: qsTr("Reduce animations")
        checkable: true
        checked: Settings.reduceMotion
        onToggled: Settings.reduceMotion = checked
    }
    // Show / hide and shade of the stacked modules.
    PulseAction {
        id: equalizerAction
        text: qsTr("Equalizer")
        shortcut: "Alt+G"
        checkable: true
        checked: Settings.equalizerVisible
        enabled: root.stacked
        onToggled: Settings.equalizerVisible = checked
    }
    PulseAction {
        id: playlistAction
        text: qsTr("Playlist")
        shortcut: "Alt+E"
        checkable: true
        checked: Settings.playlistVisible
        enabled: root.stacked
        onToggled: Settings.playlistVisible = checked
    }
    PulseAction {
        id: libraryAction
        text: qsTr("Library")
        shortcut: "Alt+L"
        checkable: true
        checked: Settings.libraryVisible
        enabled: root.stacked
        onToggled: Settings.libraryVisible = checked
    }
    PulseAction {
        id: albumArtAction
        text: qsTr("Album art")
        shortcut: "Alt+A"
        checkable: true
        checked: Settings.albumArtVisible
        enabled: root.stacked
        onToggled: Settings.albumArtVisible = checked
    }
    PulseAction {
        id: lyricsAction
        text: qsTr("Lyrics")
        shortcut: "Alt+Y"
        checkable: true
        checked: Settings.lyricsVisible
        enabled: root.stacked
        onToggled: Settings.lyricsVisible = checked
    }
    PulseAction {
        id: bigClockAction
        text: qsTr("Big clock")
        shortcut: "Alt+B"
        checkable: true
        checked: Settings.bigClockVisible
        enabled: root.stacked
        onToggled: Settings.bigClockVisible = checked
    }
    PulseAction {
        id: waveformAction
        text: qsTr("Waveform")
        shortcut: "Alt+W"
        checkable: true
        checked: Settings.waveformVisible
        enabled: root.stacked
        onToggled: Settings.waveformVisible = checked
    }
    // "Shade" = roll the module up to its header strip. Nothing to roll up while the module is hidden.
    PulseAction {
        id: shadeEqualizerAction
        text: qsTr("Roll up the equalizer")
        checkable: true
        checked: Settings.equalizerShaded
        enabled: root.stacked && Settings.equalizerVisible
        onToggled: Settings.equalizerShaded = checked
    }
    PulseAction {
        id: shadePlaylistAction
        text: qsTr("Roll up the playlist")
        checkable: true
        checked: Settings.playlistShaded
        enabled: root.stacked && Settings.playlistVisible
        onToggled: Settings.playlistShaded = checked
    }
    PulseAction {
        id: shadeLibraryAction
        text: qsTr("Roll up the library")
        checkable: true
        checked: Settings.libraryShaded
        enabled: root.stacked && Settings.libraryVisible
        onToggled: Settings.libraryShaded = checked
    }
    PulseAction {
        id: shadeAlbumArtAction
        text: qsTr("Roll up the album art")
        checkable: true
        checked: Settings.albumArtShaded
        enabled: root.stacked && Settings.albumArtVisible
        onToggled: Settings.albumArtShaded = checked
    }
    PulseAction {
        id: shadeLyricsAction
        text: qsTr("Roll up the lyrics")
        checkable: true
        checked: Settings.lyricsShaded
        enabled: root.stacked && Settings.lyricsVisible
        onToggled: Settings.lyricsShaded = checked
    }
    PulseAction {
        id: shadeBigClockAction
        text: qsTr("Roll up the big clock")
        checkable: true
        checked: Settings.bigClockShaded
        enabled: root.stacked && Settings.bigClockVisible
        onToggled: Settings.bigClockShaded = checked
    }
    PulseAction {
        id: shadeWaveformAction
        text: qsTr("Roll up the waveform")
        checkable: true
        checked: Settings.waveformShaded
        enabled: root.stacked && Settings.waveformVisible
        onToggled: Settings.waveformShaded = checked
    }
    // The player as a strip, and back. `Main.qml` changes the window when `Settings.layoutMode` changes.
    PulseAction {
        id: miniPlayerAction
        text: qsTr("Mini player")
        shortcut: "Ctrl+Shift+M"
        checkable: true
        checked: !root.stacked
        onToggled: Settings.layoutMode = checked ? "mini" : root.fullMode
    }
    // The modules in windows of their own, which stick to each other and to the screen's edges. Only where a
    // program may place its windows (Windows, X11): not under Wayland.
    PulseAction {
        id: detachedAction
        text: qsTr("Separate windows")
        checkable: true
        checked: Settings.layoutMode === "detached"
        enabled: WindowMemory.positioning && Settings.layoutMode !== "mini"
        onToggled: Settings.layoutMode = checked ? "detached" : "stacked"
    }
    PulseAction {
        id: minimizeAction
        text: qsTr("Minimize")
        shortcut: "Ctrl+M"
        onTriggered: root.minimizeRequested()
    }
    PulseAction {
        id: toggleMaximizeAction
        text: qsTr("Maximize / restore")
        shortcut: "F11"
        onTriggered: root.toggleMaximizeRequested()
    }

    PulseAction {
        id: skinsAction
        text: qsTr("Skins…")
        onTriggered: root.skinsRequested()
    }

    PulseAction {
        id: shortcutsAction
        text: qsTr("Keyboard shortcuts")
        shortcut: "F1"
        onTriggered: root.shortcutsRequested()
    }
    PulseAction {
        id: aboutAction
        text: qsTr("About PULSE…")
        onTriggered: root.aboutRequested()
    }
}

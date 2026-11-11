import QtCore
import QtQuick
import QtQuick.Dialogs
import QtQuick.Window
import Pulse.Settings
import Pulse.Ui

// Frameless main window with a glass (blurred, translucent) background and a custom title bar.
Window {
    id: root

    readonly property bool maximized: visibility === Window.Maximized || visibility === Window.FullScreen

    // The mini-player is the same window reduced to a strip (see `changeMode`).
    readonly property bool mini: Settings.layoutMode === "mini"

    // Detached layout (Windows / X11): the modules live in windows of their own. `detachedLayout` follows the
    // layout mode, but only once `changeMode` has moved the window: the modules leave the stack (and the stack's
    // height) at that point, not when the setting changes. `changingMode` holds the module windows back until the
    // player window is where it will be, since they are first put below it.
    property bool detachedLayout: false
    property bool changingMode: true
    // The application is going away: Qt closes every window then, which must not hide the modules.
    property bool quitting: false
    onClosing: quitting = true

    // The equaliser, the playlist and the library stack under the player: the window is taller by their height
    // while they are shown, and by their strip alone while they are shaded (a module's own
    // `implicitHeight` already says which). The window's size and place are remembered by
    // `WindowMemory`, one placement for each mode. (Detached, they are windows: nothing stacks.)
    readonly property int equalizerExtra: Settings.equalizerVisible && !detachedLayout ? equalizer.implicitHeight : 0
    readonly property int playlistExtra: Settings.playlistVisible && !detachedLayout ? playlist.implicitHeight : 0
    // The skin may make the player taller or shorter than the default arrangement (ADR-0034): the window
    // follows, like it does for a module.
    readonly property int libraryExtra: Settings.libraryVisible && !detachedLayout ? library.implicitHeight : 0
    readonly property int playerExtra: player.layoutExtra
    readonly property int modulesExtra: equalizerExtra + playlistExtra + libraryExtra + playerExtra
    // What the window's height already makes room for (see `onModulesExtraChanged`).
    property int appliedExtra: 0
    property bool ready: false

    width: 520
    height: 600
    minimumWidth: 360
    // Set by `applyLimits` (never bound to `modulesExtra`: Qt would raise the window to the new
    // minimum before our handler runs, and the handler would then add the difference a second time).
    minimumHeight: 560
    visible: true
    title: "PULSE"
    // Fully transparent window: the GlassPanel paints the (rounded) background.
    color: "transparent"
    flags: Qt.Window | Qt.FramelessWindowHint

    // The size the window starts with when nothing was remembered for the mode: the player plus the
    // modules that are shown, or the strip. Set once (a bound `height` would be lost at the first resize).
    function defaultSize() {
        return mini ? Qt.size(400, miniPlayer.stripHeight) : Qt.size(520, 600 + modulesExtra)
    }

    // The smallest and largest window of the mode: the mini-player is a strip of fixed height.
    function applyLimits() {
        if (mini) {
            minimumWidth = 340
            minimumHeight = miniPlayer.stripHeight
            maximumHeight = miniPlayer.stripHeight
        } else {
            maximumHeight = 16777215
            minimumWidth = 360
            minimumHeight = 560 + modulesExtra
        }
    }

    Component.onCompleted: {
        // Windows cannot be placed under Wayland: a saved "detached" layout (the file was shared with
        // another session) falls back to the stacked one.
        if (Settings.layoutMode === "detached" && !WindowMemory.positioning)
            Settings.layoutMode = "stacked"
        detachedLayout = Settings.layoutMode === "detached"
        appliedExtra = modulesExtra
        applyLimits()
        WindowMemory.window = root
        WindowMemory.mode = Settings.layoutMode
        WindowMemory.restore(defaultSize())
        ready = true
        changingMode = false
        if (detachedLayout)
            WindowGroup.add("player", root)
    }

    // Stacked window ⇄ mini-player ⇄ detached windows: the old mode's placement is written, the limits and
    // the mode change, and the new mode's placement (size, and position where the platform allows it) is
    // applied. Going detached, the modules leave the stack for windows of their own, which appear below the
    // player (or where they were left); coming back they join the stack again.
    function changeMode() {
        if (!ready)
            return
        changingMode = true
        WindowMemory.pause()
        WindowGroup.remove("player")
        detachedLayout = Settings.layoutMode === "detached"
        if (maximized)
            showNormal()
        appliedExtra = modulesExtra
        applyLimits()
        WindowMemory.mode = Settings.layoutMode
        WindowMemory.restore(defaultSize())
        changingMode = false
        if (detachedLayout)
            WindowGroup.add("player", root)
    }

    // Where a module's window goes when it was never moved: below the player, in the order of the stack,
    // as wide as the player. (Docked there, they move with it.)
    function stackedPosition(id) {
        let y = root.y + root.height
        for (const other of Settings.moduleOrder) {
            if (other === id)
                break
            if (other === "equalizer" && Settings.equalizerVisible)
                y += equalizer.implicitHeight
            else if (other === "playlist" && Settings.playlistVisible)
                y += playlist.implicitHeight
            else if (other === "library" && Settings.libraryVisible)
                y += library.implicitHeight
        }
        return Qt.point(root.x, y)
    }

    // A strip or the title bar is dragged. In the stack the modules are reordered (or, for the title bar, the
    // window system moves the window); detached, `WindowGroup` moves the window and the ones docked to it,
    // all of them while Shift is not held, only this one with Shift.
    function startMove(id) {
        if (detachedLayout)
            WindowGroup.beginMove(id, (Qt.application.keyboardModifiers & Qt.ShiftModifier) !== 0)
        else if (id === "player")
            chrome.startMove()
        else
            dock.begin(id)
    }

    function continueMove(dy) {
        if (detachedLayout)
            WindowGroup.updateMove()
        else
            dock.drag(dy)
    }

    function endMove() {
        if (detachedLayout)
            WindowGroup.endMove()
        else
            dock.end()
    }

    Connections {
        target: Settings
        function onLayoutModeChanged() {
            root.changeMode()
        }
    }

    // Showing, hiding or shading a module moves the bottom edge, not the content under it. The minimum
    // goes first when the window can shrink and last when it grows, so the window is never asked to
    // be smaller than its minimum. (The mini-player has no modules: nothing to follow.)
    onModulesExtraChanged: {
        if (!ready || changingMode)
            return
        const delta = modulesExtra - appliedExtra
        appliedExtra = modulesExtra
        if (mini)
            return
        if (delta > 0) {
            resizeBy(delta)
            minimumHeight = 560 + modulesExtra
        } else {
            minimumHeight = 560 + modulesExtra
            resizeBy(delta)
        }
    }

    function resizeBy(delta) {
        if (maximized)
            return
        height = Math.max(height + delta, 560 + modulesExtra)
    }

    function formatTime(seconds) {
        const total = Math.max(0, Math.floor(seconds))
        const s = total % 60
        return Math.floor(total / 60) + ":" + (s < 10 ? "0" : "") + s
    }

    // The audio formats the file dialogs list first (a folder is scanned with `playlist::audioExtensions`).
    // A playlist file (.m3u, .m3u8, .pls) is accepted wherever audio files are: it stands for the files it lists.
    readonly property string audioFilter: qsTr("Audio files and playlists") + " (*.m3u *.m3u8 *.pls *.mp3 *.mp2 *.flac *.ogg *.oga *.opus *.spx *.wav *.m4a *.m4b *.aac *.ac3 *.wma *.ape *.wv *.mpc *.tta *.mka *.aif *.aiff *.aifc *.caf *.au *.dsf *.dff)"

    // Replaces the playlist by the chosen files and starts the first.
    FileDialog {
        id: fileDialog
        title: qsTr("Open audio files")
        fileMode: FileDialog.OpenFiles
        // Start in the user's Music folder (the dialog otherwise opens wherever the portal decides).
        currentFolder: StandardPaths.writableLocation(StandardPaths.MusicLocation)
        nameFilters: [root.audioFilter, qsTr("Playlists") + " (*.m3u *.m3u8 *.pls)", qsTr("All files (*)")]
        onAccepted: PlayerController.openMedia(selectedFiles)
    }

    // Appends to the playlist instead of replacing it: works one file at a time too, whatever the
    // platform dialog allows. An idle player starts with what was added.
    FileDialog {
        id: addDialog
        title: qsTr("Add audio files")
        fileMode: FileDialog.OpenFiles
        currentFolder: fileDialog.currentFolder
        nameFilters: fileDialog.nameFilters
        onAccepted: PlayerController.addMedia(selectedFiles)
    }

    // Writes the playlist to a file; the extension chosen (or the filter, for a bare name) gives the format.
    FileDialog {
        id: saveDialog
        title: qsTr("Save the playlist")
        fileMode: FileDialog.SaveFile
        currentFolder: fileDialog.currentFolder
        defaultSuffix: "m3u8"
        nameFilters: [qsTr("M3U8 playlist") + " (*.m3u8)", qsTr("M3U playlist") + " (*.m3u)", qsTr("PLS playlist") + " (*.pls)"]
        onAccepted: Playlist.save(selectedFile)
    }

    // One folder dialog for "Open folder" (replace and play) and "Add folder" (append).
    FolderDialog {
        id: folderDialog
        property bool replace: false
        title: replace ? qsTr("Open a folder") : qsTr("Add a folder")
        currentFolder: fileDialog.currentFolder
        onAccepted: {
            if (replace)
                PlayerController.openMedia([selectedFolder])
            else
                PlayerController.addMedia([selectedFolder])
        }
    }

    // The folder to add to the library (the library module only asks; the window owns the dialog).
    FolderDialog {
        id: libraryFolderDialog
        title: qsTr("Add a music folder to the library")
        currentFolder: fileDialog.currentFolder
        onAccepted: Library.addFolder(selectedFolder)
    }

    // All commands, shared by the menus, the shortcuts and the buttons' tooltips.
    PlayerActions {
        id: playerActions
        // Bare-key shortcuts leave the keys to an open menu or dialog.
        suspended: menuBar.menuOpen || shortcutsDialog.visible || aboutDialog.visible || skinsDialog.visible || equalizer.popupOpen || playlist.popupOpen || library.popupOpen || saveDialog.visible || libraryFolderDialog.visible
        onOpenRequested: fileDialog.open()
        onAddRequested: addDialog.open()
        onOpenFolderRequested: { folderDialog.replace = true; folderDialog.open() }
        onAddFolderRequested: { folderDialog.replace = false; folderDialog.open() }
        onSavePlaylistRequested: saveDialog.open()
        onQuitRequested: { root.quitting = true; Qt.quit() }
        onMinimizeRequested: root.showMinimized()
        onToggleMaximizeRequested: root.maximized ? root.showNormal() : root.showMaximized()
        onSkinsRequested: skinsDialog.open()
        onShortcutsRequested: shortcutsDialog.open()
        onAboutRequested: aboutDialog.open()
    }

    WindowChrome {
        id: chrome
        window: root
        cornerRadius: Theme.cornerRadius
        reduceTransparency: Settings.reduceTransparency
    }

    GlassPanel {
        anchors.fill: parent
        glass: chrome.blurActive
        squareCorners: root.maximized

        TitleBar {
            id: titleBar
            visible: !root.mini
            miniShortcut: playerActions.miniPlayer.shortcutText
            anchors {
                top: parent.top
                left: parent.left
                right: parent.right
            }
            title: root.title
            maximized: root.maximized
            onMoveRequested: root.startMove("player")
            onMoveDragged: root.continueMove(0)
            onMoveFinished: root.endMove()
            onMiniRequested: Settings.layoutMode = "mini"
            onMinimizeRequested: root.showMinimized()
            onToggleMaximizeRequested: root.maximized ? root.showNormal() : root.showMaximized()
            onCloseRequested: root.close()
        }

        MiniPlayer {
            id: miniPlayer
            visible: root.mini
            actions: playerActions
            height: stripHeight
            anchors {
                top: parent.top
                left: parent.left
                right: parent.right
            }
            onMoveRequested: chrome.startMove()
            onRestoreRequested: Settings.layoutMode = playerActions.fullMode
            onMinimizeRequested: root.showMinimized()
            onCloseRequested: root.close()
        }

        PlayerMenuBar {
            id: menuBar
            visible: !root.mini
            actions: playerActions
            anchors {
                top: titleBar.bottom
                left: parent.left
                leftMargin: 6
            }
        }

        PlayerModule {
            id: player
            visible: !root.mini
            actions: playerActions
            anchors {
                top: menuBar.bottom
                left: parent.left
                right: parent.right
            }
            onOpenRequested: playerActions.open.trigger()
        }

        // Where the modules under the player are, top to bottom: `Settings.moduleOrder`, changed by
        // dragging a module's strip (the others make room, the dropped one snaps into its slot).
        ModuleDock {
            id: dock
            order: Settings.moduleOrder
            heights: ({ equalizer: root.equalizerExtra, playlist: root.playlistExtra, library: root.libraryExtra })
            onReordered: newOrder => Settings.moduleOrder = newOrder
        }

        // The area the modules stack in; the test bench below hangs from it.
        Item {
            id: moduleArea
            height: root.equalizerExtra + root.playlistExtra + root.libraryExtra
            anchors {
                top: player.bottom
                left: parent.left
                right: parent.right
            }
        }

        EqualizerModule {
            id: equalizer
            visible: !root.mini && Settings.equalizerVisible
            shaded: Settings.equalizerShaded
            onShadeToggled: Settings.equalizerShaded = !Settings.equalizerShaded
            onCloseRequested: Settings.equalizerVisible = false
            free: root.detachedLayout
            onMoveStarted: root.startMove("equalizer")
            onMoveDelta: dy => root.continueMove(dy)
            onMoveFinished: root.endMove()
            height: visible ? implicitHeight : 0
            y: root.detachedLayout ? 0 : moduleArea.y + dock.yOf("equalizer")
            z: dock.draggedId === "equalizer" ? 10 : 0
            opacity: dock.draggedId === "equalizer" ? 0.88 : 1
            Behavior on y {
                enabled: dock.draggedId !== "equalizer" && root.ready && !root.detachedLayout
                NumberAnimation { duration: 120; easing.type: Easing.OutCubic }
            }
            anchors {
                left: parent.left
                right: parent.right
            }
        }

        PlaylistModule {
            id: playlist
            visible: !root.mini && Settings.playlistVisible
            shaded: Settings.playlistShaded
            onShadeToggled: Settings.playlistShaded = !Settings.playlistShaded
            onCloseRequested: Settings.playlistVisible = false
            free: root.detachedLayout
            onMoveStarted: root.startMove("playlist")
            onMoveDelta: dy => root.continueMove(dy)
            onMoveFinished: root.endMove()
            height: visible ? implicitHeight : 0
            y: root.detachedLayout ? 0 : moduleArea.y + dock.yOf("playlist")
            z: dock.draggedId === "playlist" ? 10 : 0
            opacity: dock.draggedId === "playlist" ? 0.88 : 1
            Behavior on y {
                enabled: dock.draggedId !== "playlist" && root.ready && !root.detachedLayout
                NumberAnimation { duration: 120; easing.type: Easing.OutCubic }
            }
            onAddFilesRequested: addDialog.open()
            onAddFolderRequested: { folderDialog.replace = false; folderDialog.open() }
            onSavePlaylistRequested: saveDialog.open()
            anchors {
                left: parent.left
                right: parent.right
            }
        }

        LibraryModule {
            id: library
            visible: !root.mini && Settings.libraryVisible
            shaded: Settings.libraryShaded
            onShadeToggled: Settings.libraryShaded = !Settings.libraryShaded
            onCloseRequested: Settings.libraryVisible = false
            free: root.detachedLayout
            onMoveStarted: root.startMove("library")
            onMoveDelta: dy => root.continueMove(dy)
            onMoveFinished: root.endMove()
            height: visible ? implicitHeight : 0
            y: root.detachedLayout ? 0 : moduleArea.y + dock.yOf("library")
            z: dock.draggedId === "library" ? 10 : 0
            opacity: dock.draggedId === "library" ? 0.88 : 1
            Behavior on y {
                enabled: dock.draggedId !== "library" && root.ready && !root.detachedLayout
                NumberAnimation { duration: 120; easing.type: Easing.OutCubic }
            }
            onAddFolderRequested: libraryFolderDialog.open()
            anchors {
                left: parent.left
                right: parent.right
            }
        }

        // Temporary diagnostics and test bench (phases 1.2-2.5), below the modules. Each part
        // disappears when the phase that replaces it lands (see the TODOs).
        Column {
            visible: !root.mini
            anchors {
                top: moduleArea.bottom
                topMargin: 8
                horizontalCenter: parent.horizontalCenter
            }
            spacing: 8

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: 12
                text: qsTr("Backend: %1 · Blur: %2").arg(chrome.backendName).arg(chrome.blurActive ? qsTr("active") : (chrome.blurSupported ? qsTr("off") : qsTr("unavailable")))
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: 12
                text: qsTr("Theme: %1").arg(Theme.skinName)
            }
            // Temporary playback test bench (phases 2.1 - 2.3): the transport and the sliders are in PlayerModule.
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                color: PlayerController.errorString !== "" ? Theme.accent : Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: 12
                elide: Text.ElideMiddle
                width: Math.min(implicitWidth, root.width - 32)
                text: PlayerController.errorString !== "" ? PlayerController.errorString
                    : (PlayerController.hasMedia
                        ? qsTr("%1 / %2").arg(root.formatTime(PlayerController.position)).arg(root.formatTime(PlayerController.duration))
                          + "  ·  " + PlayerController.source.split("/").pop()
                        : qsTr("No file loaded"))
            }
            // Tags and file properties (phase 2.2); the real title / info displays come in phase 3.2.
            Text {
                visible: PlayerController.hasMedia
                anchors.horizontalCenter: parent.horizontalCenter
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: 12
                elide: Text.ElideRight
                width: Math.min(implicitWidth, root.width - 32)
                text: [PlayerController.artist, PlayerController.title, PlayerController.album]
                    .filter(part => part !== "").join("  ·  ")
            }
            Text {
                visible: PlayerController.hasMedia
                anchors.horizontalCenter: parent.horizontalCenter
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: 11
                text: [
                    PlayerController.bitrate > 0 ? qsTr("%1 kbps").arg(PlayerController.bitrate) : "",
                    PlayerController.sampleRate > 0 ? qsTr("%1 kHz").arg((PlayerController.sampleRate / 1000).toFixed(1)) : "",
                    PlayerController.channels === 1 ? qsTr("Mono") : (PlayerController.channels === 2 ? qsTr("Stereo") : (PlayerController.channels > 2 ? qsTr("%1 channels").arg(PlayerController.channels) : ""))
                ].filter(part => part !== "").join("  ·  ")
            }
            // The saved audio output is missing (the output itself is picked in Options ▸ Audio output).
            Text {
                visible: PlayerController.outputFallback
                anchors.horizontalCenter: parent.horizontalCenter
                color: Theme.accent
                font.family: Theme.fontFamily
                font.pixelSize: 11
                text: qsTr("The saved audio output was not found: using the system default.")
            }
            // Spectrum settings (phase 2.5): the options dialog (7.x) will own these. The analyzer itself
            // is drawn in the player's display (phase 3.4).
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 12

                Repeater {
                    model: [
                        { label: qsTr("Bars: %1").arg(Spectrum.bandCount),
                          action: () => Spectrum.bandCount = (Spectrum.bandCount >= 64 ? 8 : Spectrum.bandCount * 2) },
                        { label: qsTr("FFT: %1").arg(Spectrum.fftSize),
                          action: () => Spectrum.fftSize = (Spectrum.fftSize >= 8192 ? 512 : Spectrum.fftSize * 2) },
                        { label: qsTr("Smoothing: %1").arg(Spectrum.smoothing.toFixed(2)),
                          action: () => Spectrum.smoothing = (Spectrum.smoothing >= 0.9 ? 0 : Spectrum.smoothing + 0.1) }
                    ]

                    Text {
                        id: spectrumSetting
                        required property var modelData
                        color: Theme.text
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        font.underline: true
                        text: modelData.label
                        activeFocusOnTab: true
                        Accessible.role: Accessible.Button
                        Accessible.name: text
                        Keys.onReturnPressed: modelData.action()
                        Keys.onSpacePressed: modelData.action()
                        TapHandler {
                            onTapped: spectrumSetting.modelData.action()
                        }
                    }
                }
            }
        }
    }

    // The detached layout: the modules, each in a window of its own (below the player the first time).
    // Moving the equalizer's or the playlist's strip then moves its window (and the ones docked to it).
    DetachedWindow {
        id: equalizerWindow
        moduleId: "equalizer"
        title: qsTr("PULSE — Equalizer")
        module: equalizer
        transientParent: root
        shown: root.detachedLayout && !root.changingMode && Settings.equalizerVisible
        defaultPosition: root.stackedPosition("equalizer")
        defaultWidth: root.width
        onCloseRequested: if (!root.quitting) Settings.equalizerVisible = false
    }

    DetachedWindow {
        id: playlistWindow
        moduleId: "playlist"
        title: qsTr("PULSE — Playlist")
        module: playlist
        transientParent: root
        shown: root.detachedLayout && !root.changingMode && Settings.playlistVisible
        // A rolled-up playlist is its strip: nothing to stretch.
        stretchable: !Settings.playlistShaded
        defaultPosition: root.stackedPosition("playlist")
        defaultWidth: root.width
        onCloseRequested: if (!root.quitting) Settings.playlistVisible = false
    }

    DetachedWindow {
        id: libraryWindow
        moduleId: "library"
        title: qsTr("PULSE — Library")
        module: library
        transientParent: root
        shown: root.detachedLayout && !root.changingMode && Settings.libraryVisible
        // A rolled-up library is its strip: nothing to stretch.
        stretchable: !Settings.libraryShaded
        defaultPosition: root.stackedPosition("library")
        defaultWidth: root.width
        onCloseRequested: if (!root.quitting) Settings.libraryVisible = false
    }

    ShortcutsDialog {
        id: shortcutsDialog
        actions: playerActions
    }

    AboutDialog {
        id: aboutDialog
    }

    SkinsDialog {
        id: skinsDialog
    }

    // Files and folders dragged in from the file manager are appended to the playlist.
    MediaDropArea {
        anchors.fill: parent
    }

    ResizeHandles {
        anchors.fill: parent
        enabled: !root.maximized
        visible: !root.maximized
        onResizeRequested: edges => chrome.startResize(edges)
    }
}

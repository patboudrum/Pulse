// Qualified: QtCore also has a `Settings` type, which must not hide the application's `Settings` singleton.
import QtCore as Core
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
    // With the notification-area icon and "close hides the window" (Options), the close is refused and the window goes
    // into the icon instead (`Tray`); the music goes on. Quit (File ▸ Quit, the icon's menu) sets `quitting` first.
    onClosing: close => {
        if (!quitting && Tray.closeRequested())
            close.accepted = false
        else
            quitting = true
    }

    // The equaliser, the playlist, the library, the big clock and the waveform stack under the player (the album art and the lyrics sit beside them): the window is taller by their height
    // while they are shown, and by their strip alone while they are shaded (a module's own
    // `implicitHeight` already says which). The window's size and place are remembered by
    // `WindowMemory`, one placement for each mode. (Detached, they are windows: nothing stacks.)
    readonly property int equalizerExtra: Settings.equalizerVisible && !detachedLayout ? equalizer.implicitHeight : 0
    readonly property int playlistExtra: Settings.playlistVisible && !detachedLayout ? playlist.implicitHeight : 0
    // The skin may make the player taller or shorter than the default arrangement (ADR-0034): the window
    // follows, like it does for a module.
    readonly property int libraryExtra: Settings.libraryVisible && !detachedLayout ? library.implicitHeight : 0
    // The big clock and the waveform seeker are full-width modules of the stack too (short ones).
    readonly property int bigClockExtra: Settings.bigClockVisible && !detachedLayout ? bigClock.implicitHeight : 0
    readonly property int waveformExtra: Settings.waveformVisible && !detachedLayout ? waveform.implicitHeight : 0
    // The album art and the lyrics sit beside the stack, in a column of their own (ADR-0040, ADR-0042): the window is
    // wider by `sideWidth` while one of them is shown, and is made taller only when the column would not fit in the
    // stack's height. The lyrics take what the album art leaves (they stretch to the bottom of the window).
    readonly property bool sideShown: (Settings.albumArtVisible || Settings.lyricsVisible) && !detachedLayout && !miniLayout
    readonly property int sideWidth: sideShown ? (Settings.lyricsVisible ? 280 : 220) : 0
    // The column starts where the player's display does: its frame (under the strip) is level with the clock's.
    readonly property int sideTop: player.y + player.zoneY("display") - (albumArt.moduleHeader.implicitHeight)
    readonly property int albumArtHeight: Settings.albumArtVisible ? albumArt.implicitHeight : 0
    readonly property int stackExtra: equalizerExtra + playlistExtra + libraryExtra + bigClockExtra + waveformExtra + player.layoutExtra
    readonly property int sideNeeded: albumArtHeight + (Settings.lyricsVisible ? lyrics.implicitHeight : 0)
    readonly property int sideExtra: sideWidth > 0 ? Math.max(0, sideTop + sideNeeded + 8 - (baseHeight + stackExtra)) : 0
    readonly property int playerExtra: player.layoutExtra
    readonly property int modulesExtra: equalizerExtra + playlistExtra + libraryExtra + bigClockExtra + waveformExtra + sideExtra + playerExtra
    // What the window's height already makes room for (see `onModulesExtraChanged`), and its width for the side panel.
    property int appliedExtra: 0
    property int appliedSide: 0
    // The mini-player layout, like `detachedLayout` only changed once `changeMode` has moved the window.
    property bool miniLayout: false
    property bool ready: false

    // The window without any module: the title bar, the menu bar and the player (266 px) and a margin under it.
    // The modules add their own height (`modulesExtra`).
    readonly property int baseHeight: 274
    // Narrower than this, the player's buttons would overlap (and never narrower than 360 px). Applied by `applyLimits`
    // (never bound: see below), and again when a skin changes it.
    readonly property int playerMinWidth: Math.max(360, player.minimumWidth)
    onPlayerMinWidthChanged: if (ready && !changingMode && !mini) minimumWidth = playerMinWidth + sideWidth

    width: 520
    height: baseHeight
    minimumWidth: 360
    // Set by `applyLimits` (never bound to `modulesExtra`: Qt would raise the window to the new
    // minimum before our handler runs, and the handler would then add the difference a second time).
    minimumHeight: baseHeight
    // Hidden into the notification-area icon (`Tray`) or shown.
    visible: !Tray.windowHidden
    title: "PULSE"
    // Fully transparent window: the GlassPanel paints the (rounded) background.
    color: "transparent"
    flags: Qt.Window | Qt.FramelessWindowHint

    // The size the window starts with when nothing was remembered for the mode: the player plus the
    // modules that are shown, or the strip. Set once (a bound `height` would be lost at the first resize).
    function defaultSize() {
        return mini ? Qt.size(400, miniPlayer.stripHeight) : Qt.size(Math.max(520, playerMinWidth) + sideWidth, baseHeight + modulesExtra)
    }

    // The smallest and largest window of the mode: the mini-player is a strip of fixed height.
    function applyLimits() {
        if (mini) {
            minimumWidth = 340
            minimumHeight = miniPlayer.stripHeight
            maximumHeight = miniPlayer.stripHeight
        } else {
            maximumHeight = 16777215
            minimumWidth = playerMinWidth + sideWidth
            minimumHeight = baseHeight + modulesExtra
        }
    }

    Component.onCompleted: {
        // Windows cannot be placed under Wayland: a saved "detached" layout (the file was shared with
        // another session) falls back to the stacked one.
        if (Settings.layoutMode === "detached" && !WindowMemory.positioning)
            Settings.layoutMode = "stacked"
        detachedLayout = Settings.layoutMode === "detached"
        miniLayout = Settings.layoutMode === "mini"
        appliedExtra = modulesExtra
        appliedSide = sideWidth
        applyLimits()
        WindowMemory.window = root
        WindowMemory.mode = Settings.layoutMode
        WindowMemory.restore(defaultSize())
        fitHeight()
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
        miniLayout = Settings.layoutMode === "mini"
        if (maximized)
            showNormal()
        appliedExtra = modulesExtra
        appliedSide = sideWidth
        applyLimits()
        WindowMemory.mode = Settings.layoutMode
        WindowMemory.restore(defaultSize())
        fitHeight()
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
            else if (other === "albumart" && Settings.albumArtVisible)
                y += albumArt.implicitHeight
            else if (other === "lyrics" && Settings.lyricsVisible)
                y += lyrics.implicitHeight
            else if (other === "bigclock" && Settings.bigClockVisible)
                y += bigClock.implicitHeight
            else if (other === "waveform" && Settings.waveformVisible)
                y += waveform.implicitHeight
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

    // A key moves a strip (Alt + arrows): in the stack the module passes its neighbour, detached the window (and the
    // ones docked to it, unless Shift) moves by a step.
    function stepMove(id, dx, dy, alone) {
        if (detachedLayout)
            WindowGroup.nudge(id, dx, dy, alone)
        else if (dy !== 0)
            dock.step(id, dy < 0 ? -1 : 1)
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
            minimumHeight = baseHeight + modulesExtra
        } else {
            minimumHeight = baseHeight + modulesExtra
            resizeBy(delta)
        }
    }

    // Showing or hiding the side panel widens or narrows the window by its width (the minimum goes first when the
    // window can shrink and last when it grows, as for the height).
    onSideWidthChanged: {
        if (!ready || changingMode)
            return
        const delta = sideWidth - appliedSide
        appliedSide = sideWidth
        if (mini)
            return
        if (delta > 0) {
            if (!maximized)
                width += delta
            minimumWidth = playerMinWidth + sideWidth
        } else {
            minimumWidth = playerMinWidth + sideWidth
            if (!maximized)
                width = Math.max(width + delta, minimumWidth)
        }
    }

    // Whatever height was remembered above the content's own is blank (nothing in the stack stretches): the window
    // is brought back to its content, which also shrinks the tall window an earlier version saved.
    function fitHeight() {
        if (!mini && !maximized)
            height = minimumHeight
    }

    function resizeBy(delta) {
        if (maximized)
            return
        height = Math.max(height + delta, baseHeight + modulesExtra)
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
        currentFolder: Core.StandardPaths.writableLocation(Core.StandardPaths.MusicLocation)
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
        suspended: menuBar.menuOpen || shortcutsDialog.visible || aboutDialog.visible || skinsDialog.visible || onlineConsentDialog.visible || equalizer.popupOpen || playlist.popupOpen || library.popupOpen || albumArt.popupOpen || lyrics.popupOpen || saveDialog.visible || libraryFolderDialog.visible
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
            stepsEnabled: root.detachedLayout
            onMoveStepped: (dx, dy, alone) => root.stepMove("player", dx, dy, alone)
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
            onOnlineConsentRequested: kind => onlineConsentDialog.ask(kind)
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
                rightMargin: root.sideWidth
            }
            onOpenRequested: playerActions.open.trigger()
        }

        // Where the modules under the player are, top to bottom: `Settings.moduleOrder`, changed by
        // dragging a module's strip (the others make room, the dropped one snaps into its slot).
        ModuleDock {
            id: dock
            order: Settings.moduleOrder
            heights: ({ equalizer: root.equalizerExtra, playlist: root.playlistExtra, library: root.libraryExtra, bigclock: root.bigClockExtra, waveform: root.waveformExtra })
            onReordered: newOrder => Settings.moduleOrder = newOrder
        }

        // The area the modules stack in.
        Item {
            id: moduleArea
            height: root.equalizerExtra + root.playlistExtra + root.libraryExtra + root.bigClockExtra + root.waveformExtra
            anchors {
                top: player.bottom
                left: parent.left
                right: parent.right
                rightMargin: root.sideWidth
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
            onMoveStepped: (dx, dy, alone) => root.stepMove("equalizer", dx, dy, alone)
            height: visible ? implicitHeight : 0
            y: root.detachedLayout ? 0 : moduleArea.y + dock.yOf("equalizer")
            z: dock.draggedId === "equalizer" ? 10 : 0
            opacity: dock.draggedId === "equalizer" ? 0.88 : 1
            Behavior on y {
                enabled: dock.draggedId !== "equalizer" && root.ready && !root.detachedLayout
                NumberAnimation { duration: Theme.reduceMotion ? 0 : 120; easing.type: Easing.OutCubic }
            }
            anchors {
                left: parent.left
                right: parent.right
                rightMargin: root.sideWidth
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
            onMoveStepped: (dx, dy, alone) => root.stepMove("playlist", dx, dy, alone)
            height: visible ? implicitHeight : 0
            y: root.detachedLayout ? 0 : moduleArea.y + dock.yOf("playlist")
            z: dock.draggedId === "playlist" ? 10 : 0
            opacity: dock.draggedId === "playlist" ? 0.88 : 1
            Behavior on y {
                enabled: dock.draggedId !== "playlist" && root.ready && !root.detachedLayout
                NumberAnimation { duration: Theme.reduceMotion ? 0 : 120; easing.type: Easing.OutCubic }
            }
            onAddFilesRequested: addDialog.open()
            onAddFolderRequested: { folderDialog.replace = false; folderDialog.open() }
            onSavePlaylistRequested: saveDialog.open()
            anchors {
                left: parent.left
                right: parent.right
                rightMargin: root.sideWidth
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
            onMoveStepped: (dx, dy, alone) => root.stepMove("library", dx, dy, alone)
            height: visible ? implicitHeight : 0
            y: root.detachedLayout ? 0 : moduleArea.y + dock.yOf("library")
            z: dock.draggedId === "library" ? 10 : 0
            opacity: dock.draggedId === "library" ? 0.88 : 1
            Behavior on y {
                enabled: dock.draggedId !== "library" && root.ready && !root.detachedLayout
                NumberAnimation { duration: Theme.reduceMotion ? 0 : 120; easing.type: Easing.OutCubic }
            }
            onAddFolderRequested: libraryFolderDialog.open()
            anchors {
                left: parent.left
                right: parent.right
                rightMargin: root.sideWidth
            }
        }

        WaveformModule {
            id: waveform
            visible: !root.mini && Settings.waveformVisible
            shaded: Settings.waveformShaded
            onShadeToggled: Settings.waveformShaded = !Settings.waveformShaded
            onCloseRequested: Settings.waveformVisible = false
            free: root.detachedLayout
            onMoveStarted: root.startMove("waveform")
            onMoveDelta: dy => root.continueMove(dy)
            onMoveFinished: root.endMove()
            onMoveStepped: (dx, dy, alone) => root.stepMove("waveform", dx, dy, alone)
            height: visible ? implicitHeight : 0
            y: root.detachedLayout ? 0 : moduleArea.y + dock.yOf("waveform")
            z: dock.draggedId === "waveform" ? 10 : 0
            opacity: dock.draggedId === "waveform" ? 0.88 : 1
            Behavior on y {
                enabled: dock.draggedId !== "waveform" && root.ready && !root.detachedLayout
                NumberAnimation { duration: Theme.reduceMotion ? 0 : 120; easing.type: Easing.OutCubic }
            }
            anchors {
                left: parent.left
                right: parent.right
                rightMargin: root.sideWidth
            }
        }

        BigClockModule {
            id: bigClock
            visible: !root.mini && Settings.bigClockVisible
            shaded: Settings.bigClockShaded
            onShadeToggled: Settings.bigClockShaded = !Settings.bigClockShaded
            onCloseRequested: Settings.bigClockVisible = false
            free: root.detachedLayout
            onMoveStarted: root.startMove("bigclock")
            onMoveDelta: dy => root.continueMove(dy)
            onMoveFinished: root.endMove()
            onMoveStepped: (dx, dy, alone) => root.stepMove("bigclock", dx, dy, alone)
            height: visible ? implicitHeight : 0
            y: root.detachedLayout ? 0 : moduleArea.y + dock.yOf("bigclock")
            z: dock.draggedId === "bigclock" ? 10 : 0
            opacity: dock.draggedId === "bigclock" ? 0.88 : 1
            Behavior on y {
                enabled: dock.draggedId !== "bigclock" && root.ready && !root.detachedLayout
                NumberAnimation { duration: Theme.reduceMotion ? 0 : 120; easing.type: Easing.OutCubic }
            }
            anchors {
                left: parent.left
                right: parent.right
                rightMargin: root.sideWidth
            }
        }

        // In the column beside the stack, under the album art, as tall as the window leaves it; detached, in a window of
        // its own like the others: then it can be dragged and stretched.
        LyricsModule {
            id: lyrics
            visible: !root.mini && Settings.lyricsVisible
            side: !root.detachedLayout
            shaded: Settings.lyricsShaded
            onShadeToggled: Settings.lyricsShaded = !Settings.lyricsShaded
            onCloseRequested: Settings.lyricsVisible = false
            free: root.detachedLayout
            onMoveStarted: if (root.detachedLayout) root.startMove("lyrics")
            onMoveDelta: dy => { if (root.detachedLayout) root.continueMove(dy) }
            onMoveFinished: if (root.detachedLayout) root.endMove()
            onMoveStepped: (dx, dy, alone) => root.stepMove("lyrics", dx, dy, alone)
            y: root.detachedLayout ? 0 : root.sideTop + root.albumArtHeight
            height: !visible ? 0 : (root.detachedLayout || shaded ? implicitHeight : Math.max(implicitHeight, parent.height - y))
            anchors {
                left: parent.left
                leftMargin: root.detachedLayout ? 0 : parent.width - root.sideWidth
                right: parent.right
            }
        }

        // Beside the stack (the right-hand side of the window, level with the player's display), or, detached, in a window of
        // its own like the others: then it can be dragged and stretched.
        AlbumArtModule {
            id: albumArt
            visible: !root.mini && Settings.albumArtVisible
            side: !root.detachedLayout
            shaded: Settings.albumArtShaded
            onShadeToggled: Settings.albumArtShaded = !Settings.albumArtShaded
            onCloseRequested: Settings.albumArtVisible = false
            free: root.detachedLayout
            onMoveStarted: if (root.detachedLayout) root.startMove("albumart")
            onMoveDelta: dy => { if (root.detachedLayout) root.continueMove(dy) }
            onMoveFinished: if (root.detachedLayout) root.endMove()
            onMoveStepped: (dx, dy, alone) => root.stepMove("albumart", dx, dy, alone)
            height: visible ? implicitHeight : 0
            y: root.detachedLayout ? 0 : root.sideTop
            anchors {
                left: parent.left
                leftMargin: root.detachedLayout ? 0 : parent.width - root.sideWidth
                right: parent.right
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
        shown: root.detachedLayout && !root.changingMode && !Tray.windowHidden && Settings.equalizerVisible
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
        shown: root.detachedLayout && !root.changingMode && !Tray.windowHidden && Settings.playlistVisible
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
        shown: root.detachedLayout && !root.changingMode && !Tray.windowHidden && Settings.libraryVisible
        // A rolled-up library is its strip: nothing to stretch.
        stretchable: !Settings.libraryShaded
        defaultPosition: root.stackedPosition("library")
        defaultWidth: root.width
        onCloseRequested: if (!root.quitting) Settings.libraryVisible = false
    }

    DetachedWindow {
        id: lyricsWindow
        moduleId: "lyrics"
        title: qsTr("PULSE — Lyrics")
        module: lyrics
        transientParent: root
        shown: root.detachedLayout && !root.changingMode && !Tray.windowHidden && Settings.lyricsVisible
        // A rolled-up module is its strip: nothing to stretch.
        stretchable: !Settings.lyricsShaded
        defaultPosition: root.stackedPosition("lyrics")
        defaultWidth: root.width
        onCloseRequested: if (!root.quitting) Settings.lyricsVisible = false
    }

    DetachedWindow {
        id: albumArtWindow
        moduleId: "albumart"
        title: qsTr("PULSE — Album art")
        module: albumArt
        transientParent: root
        shown: root.detachedLayout && !root.changingMode && !Tray.windowHidden && Settings.albumArtVisible
        // A rolled-up module is its strip: nothing to stretch.
        stretchable: !Settings.albumArtShaded
        defaultPosition: root.stackedPosition("albumart")
        defaultWidth: root.width
        onCloseRequested: if (!root.quitting) Settings.albumArtVisible = false
    }

    DetachedWindow {
        id: bigClockWindow
        moduleId: "bigclock"
        title: qsTr("PULSE — Big clock")
        module: bigClock
        transientParent: root
        shown: root.detachedLayout && !root.changingMode && !Tray.windowHidden && Settings.bigClockVisible
        defaultPosition: root.stackedPosition("bigclock")
        defaultWidth: root.width
        onCloseRequested: if (!root.quitting) Settings.bigClockVisible = false
    }

    DetachedWindow {
        id: waveformWindow
        moduleId: "waveform"
        title: qsTr("PULSE — Waveform")
        module: waveform
        transientParent: root
        shown: root.detachedLayout && !root.changingMode && !Tray.windowHidden && Settings.waveformVisible
        defaultPosition: root.stackedPosition("waveform")
        defaultWidth: root.width
        onCloseRequested: if (!root.quitting) Settings.waveformVisible = false
    }


    // The notification-area icon and its menu.
    TrayIcon {
        id: trayIcon
    }

    // Brought back from the icon: in front, and given the keyboard (the compositor may refuse the focus).
    Connections {
        target: Tray
        function onShowRequested() {
            if (root.visibility === Window.Minimized)
                root.showNormal()
            root.raise()
            root.requestActivate()
        }
        function onQuitRequested() {
            root.quitting = true
            Qt.quit()
        }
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

    OnlineConsentDialog {
        id: onlineConsentDialog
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

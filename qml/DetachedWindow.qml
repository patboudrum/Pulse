import QtQuick
import QtQuick.Window
import Pulse.Settings
import Pulse.Ui

// A module in a window of its own, in the detached layout (Windows / X11). The window is as simple as
// can be: a glass panel the module is moved into, and grips to resize it by. Moving it, and sticking it
// to the other windows, is `WindowGroup`'s (the module's strip is what the pointer drags).
//
//   ┌──────────────────────────────┐
//   │ EQUALIZER            [⌃] [×] │   ← the module's own strip, which moves the window
//   │ …                            │
//   └──────────────────────────────┘
//
// The module is *moved* here (its `parent` is bound to the panel while `shown`) and goes back to where
// it was when the window hides: its state, its shortcuts and its popups are the ones it always had.
// The window's height is the module's (`implicitHeight`); a `stretchable` module (the playlist) can be
// made taller, and the module is told how much (`extraHeight`).
Window {
    id: root

    // "equalizer" / "playlist" / "library" / "albumart" / "lyrics" / "bigclock" / "waveform": the id the window is known by to `WindowGroup`, and to `Settings`.
    required property string moduleId
    // The module (an item with `implicitHeight`, `extraHeight` when stretchable, `free`).
    required property var module
    // The window is in use: shown, and the module lives in it.
    property bool shown: false
    // May be made taller than the module's own height.
    property bool stretchable: false
    // Where the window goes when it has no remembered place (below the player), and the width it starts with.
    property point defaultPosition: Qt.point(0, 0)
    property int defaultWidth: 520
    property bool reduceTransparency: Settings.reduceTransparency

    // The user closed the window with the window manager (not the strip's ×). Qt sends the same close to every
    // window when the application quits, so the owner has to ignore it from then on: hiding the module would
    // save it as hidden at every exit.
    signal closeRequested

    // For the tests.
    property alias panel: panel
    property alias chrome: chrome
    property alias grips: grips

    // The window follows the module's height; this is set while it does, not to take it for a resize.
    property bool fitting: false

    visible: shown
    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"
    minimumWidth: 360

    // The size limits and the height the module asks for. A module that cannot be stretched has a fixed
    // height; the others can be made taller, never shorter than the module needs.
    function fit() {
        if (!module)
            return
        fitting = true
        const natural = module.implicitHeight
        minimumHeight = stretchable ? natural - module.extraHeight : natural
        maximumHeight = stretchable ? 16777215 : natural
        if (height !== natural)
            height = natural
        fitting = false
    }

    // The module takes the height the window has beyond its own (a taller window, a taller list).
    function followHeight() {
        if (!fitting && stretchable && visible && module)
            module.extraHeight = Math.max(0, height - (module.implicitHeight - module.extraHeight))
    }

    // Puts the window where it was left, or below the player the first time.
    function place() {
        fit()
        WindowGroup.add(moduleId, root)
        WindowGroup.restore(moduleId, Qt.size(defaultWidth, module.implicitHeight), defaultPosition)
        followHeight() // the window may have come back taller than the module
    }

    onVisibleChanged: {
        if (visible) {
            place()
        } else {
            WindowGroup.remove(moduleId)
            // Back in the stack the module has its own height: the extra is the window's.
            if (module && module.extraHeight !== undefined)
                module.extraHeight = 0
        }
    }
    onStretchableChanged: fit()
    // Dragging the grips changes the height: the module takes what is beyond its own.
    onHeightChanged: followHeight()
    // The window manager's close (Alt+F4): the owner hides the module, as the strip's × does. The close is
    // always accepted: a window that refuses it keeps the application from quitting (Qt closes every window
    // first). The owner must tell that close from the one that comes with quitting (see `closeRequested`).
    onClosing: root.closeRequested()

    Connections {
        target: root.module
        function onImplicitHeightChanged() {
            if (root.visible)
                root.fit()
        }
    }

    Binding {
        target: root.module
        property: "parent"
        value: panel
        when: root.shown
        restoreMode: Binding.RestoreValue
    }

    WindowChrome {
        id: chrome
        window: root
        cornerRadius: Theme.cornerRadius
        reduceTransparency: root.reduceTransparency
    }

    GlassPanel {
        id: panel
        anchors.fill: parent
        glass: chrome.blurActive
    }

    ResizeHandles {
        id: grips
        anchors.fill: parent
        allowed: root.stretchable ? (Qt.LeftEdge | Qt.RightEdge | Qt.TopEdge | Qt.BottomEdge)
                                  : (Qt.LeftEdge | Qt.RightEdge)
        onResizeRequested: edges => chrome.startResize(edges)
    }
}

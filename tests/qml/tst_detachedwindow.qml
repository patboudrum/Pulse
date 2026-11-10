// A module in a window of its own (detached layout): the module moves into the window and back, the window
// follows its height and lets a stretchable one be made taller, and the window tells `WindowGroup` where it
// is. Run by qmltestrunner against stand-ins for the C++ singletons.
import QtQuick
import QtQuick.Window
import QtTest
import Pulse.Ui

TestCase {
    id: tc
    name: "DetachedWindow"; when: windowShown; width: 400; height: 300; visible: true

    // The module that lives in the stack: a height of 150 plus whatever the window gives it.
    Item {
        id: stack
        width: 400; height: 300
        Item {
            id: fake
            property int extraHeight: 0
            property bool shaded: false
            property bool free: false
            implicitHeight: (shaded ? 26 : 150) + extraHeight
        }
    }

    Component {
        id: factory
        DetachedWindow {
            moduleId: "playlist"
            module: fake
            defaultWidth: 480
            defaultPosition: Qt.point(40, 700)
        }
    }

    property var win: null

    function init() {
        fake.parent = stack // a window destroyed with the module inside leaves it without a parent
        fake.shaded = false
        fake.extraHeight = 0
        WindowGroup.calls = []
        win = createTemporaryObject(factory, tc)
    }

    function callsNamed(name) {
        return WindowGroup.calls.filter(c => c[0] === name)
    }

    function test_theModuleMovesIntoTheWindowAndBack() {
        verify(fake.parent === stack)
        win.shown = true
        verify(win.visible)
        verify(fake.parent === win.panel, "the module lives in the window while it is shown")
        win.shown = false
        verify(!win.visible)
        verify(fake.parent === stack, "and goes back where it was")
    }

    function test_theWindowIsRegisteredAndPlacedWhenItAppears() {
        win.shown = true
        compare(callsNamed("add").length, 1)
        compare(callsNamed("add")[0][1], "playlist")
        const restore = callsNamed("restore")[0]
        compare(restore.slice(1), ["playlist", 480, 150, 40, 700]) // the default size and place, below the player
        win.shown = false
        compare(callsNamed("remove").length, 1)
    }

    function test_aFixedModuleHasAFixedHeight() {
        win.stretchable = false
        win.shown = true
        compare(win.height, 150)
        compare(win.minimumHeight, 150)
        compare(win.maximumHeight, 150)
        // The module getting shorter (it is rolled up) takes the window with it.
        fake.shaded = true
        tryCompare(win, "height", 26)
        compare(win.maximumHeight, 26)
        fake.shaded = false
        tryCompare(win, "height", 150)
    }

    function test_noGripOnTheTopOrBottomOfAFixedWindow() {
        win.stretchable = false
        win.shown = true
        compare(win.grips.allowed, Qt.LeftEdge | Qt.RightEdge)
        win.stretchable = true
        compare(win.grips.allowed, Qt.LeftEdge | Qt.RightEdge | Qt.TopEdge | Qt.BottomEdge)
    }

    function test_aStretchableModuleTakesTheHeightOfTheWindow() {
        win.stretchable = true
        win.shown = true
        compare(win.minimumHeight, 150)
        compare(win.maximumHeight, 16777215)
        win.height = 400
        // (The window system tells the size back a moment later.)
        tryCompare(fake, "extraHeight", 250)
        compare(fake.implicitHeight, 400)
        compare(win.height, 400)
        // Back to the module's own height.
        win.height = 150
        tryCompare(fake, "extraHeight", 0)
    }

    function test_theWindowNeverGetsShorterThanTheModule() {
        win.stretchable = true
        win.shown = true
        win.height = 400
        tryCompare(fake, "extraHeight", 250)
        compare(win.minimumHeight, 150) // the module without the extra
        fake.extraHeight = 0
        tryCompare(win, "height", 150)
    }

    function test_theExtraHeightIsTheWindowsAndGoesWithIt() {
        win.stretchable = true
        win.shown = true
        win.height = 400
        tryCompare(fake, "extraHeight", 250)
        win.shown = false
        compare(fake.extraHeight, 0, "back in the stack the module has its own height")
        compare(fake.implicitHeight, 150)
    }

    function test_aRolledUpModuleCannotBeStretched() {
        win.stretchable = true
        win.shown = true
        win.height = 400
        tryCompare(fake, "extraHeight", 250)
        win.stretchable = false
        fake.shaded = true
        tryCompare(win, "height", 26 + 250) // the extra is kept for when it rolls out, the window follows the module
        compare(win.minimumHeight, win.maximumHeight)
    }

    function test_theWindowManagersCloseIsAskedOfTheOwner() {
        const spy = createTemporaryObject(spyFactory, tc, { target: win })
        win.shown = true
        win.close()
        compare(spy.count, 1)
        // It is not refused: a window that refuses a close keeps the application from quitting.
        verify(!win.visible)
    }

    Component {
        id: spyFactory
        SignalSpy { signalName: "closeRequested" }
    }

    function test_theWindowTakesPartInTheGlassLook() {
        win.reduceTransparency = true
        compare(win.chrome.reduceTransparency, true)
        compare(win.chrome.cornerRadius, Theme.cornerRadius)
        win.shown = true
        compare(win.panel.glass, win.chrome.blurActive)
    }
}

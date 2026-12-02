import QtQuick
import Pulse.Ui

// Slider shared by the seek bar, the volume, the balance (horizontal) and the equaliser (`vertical`, the
// minimum at the bottom). It owns no state: `value` is
// bound by the parent and the slider only *reports* what the user does, through `moved` (every change
// while dragging, or by key / wheel) and `committed` (the gesture is over: release, key press, wheel
// notch). The seek bar acts on `committed` (a seek per mouse move would stutter), the volume on `moved`.
//
//   mouse   press / drag sets the value (it follows the pointer even outside the bar);
//           double-click goes to `resetValue` (balance → centre); the wheel moves by `wheelStep`
//   keys    ←/↓ and →/↑ by `stepSize`, PageDown / PageUp by `pageSize`, Home / End to the ends
//           (the same keys, whichever the orientation)
//   screen  reader: a slider that can be increased / decreased
Item {
    id: root

    // Upright: the value grows upwards, and the filled part rises from the bottom (or the middle).
    property bool vertical: false
    property real from: 0
    property real to: 1
    // Current value, set by the parent (a binding). Not written by the slider.
    property real value: 0
    property real stepSize: 0.05
    property real pageSize: stepSize * 5
    // Wheel notch size; 0 ignores the wheel (the seek bar: a stray wheel over it should not seek).
    property real wheelStep: 0
    // Double-click target (NaN: none). The pointer snaps to `snapTo` within `snapRange` of the span.
    property real resetValue: NaN
    property real snapTo: NaN
    property real snapRange: 0.03
    // The filled part starts at the middle (balance) rather than at the left end.
    property bool fillFromCenter: false
    property string accessibleName: ""
    // Text a screen reader announces for the value ("80 %", "01:23 / 03:45").
    property string valueText: ""

    // While the pointer holds the handle: it is shown at `dragValue`, whatever `value` says.
    readonly property bool dragging: mouse.pressed && root.enabled
    property real dragValue: 0
    readonly property real shownValue: dragging ? dragValue : value
    readonly property real fraction: to > from ? Math.max(0, Math.min(1, (shownValue - from) / (to - from))) : 0

    signal moved(real value)
    signal committed(real value)

    // The pointer is over the slider (a read-out can name the one being looked at).
    readonly property bool hovered: mouse.containsMouse

    // The handle is 12 px; the track runs between the centres of its two extreme positions. These are
    // along the slider: left to right, or (vertical) top to bottom.
    readonly property int handleSize: 12
    readonly property real trackStart: handleSize / 2
    readonly property real trackLength: Math.max(1, (vertical ? height : width) - handleSize)
    // A distance along the slider, rounded to a whole device pixel. A playing position moves the handle by a
    // fraction of a pixel every 33 ms: drawn as is, each step is a new frame of the whole window for something
    // nobody can see; rounded, the window is redrawn only when the handle really moves (about once a second).
    // The screen's ratio (QT_SCALE_FACTOR and the desktop's scale included), not the window's: `Window.devicePixelRatio` is
    // not a QML property in every Qt 6 (it was undefined in 6.8, and every position NaN).
    readonly property real pixelRatio: root.Screen.devicePixelRatio > 0 ? root.Screen.devicePixelRatio : 1
    function snap(distance) {
        return Math.round(distance * pixelRatio) / pixelRatio
    }
    // Where the handle's centre is along the track, as a distance from `trackStart`.
    readonly property real handleOffset: snap((vertical ? 1 - fraction : fraction) * trackLength)
    // The focus ring is for keyboard users: not after a click.
    property bool pointerFocus: false

    implicitWidth: vertical ? 20 : 120
    implicitHeight: vertical ? 120 : 20
    activeFocusOnTab: true
    opacity: enabled ? 1 : 0.4

    Accessible.role: Accessible.Slider
    Accessible.name: root.accessibleName
    Accessible.description: root.valueText
    Accessible.onIncreaseAction: root.nudge(root.stepSize)
    Accessible.onDecreaseAction: root.nudge(-root.stepSize)

    function clamp(v) {
        return Math.max(from, Math.min(to, v))
    }

    // A new value from outside the pointer: keys, wheel, screen reader. Rounded so that repeated 0.05
    // steps land exactly on 0 and not on 1e-16.
    function nudge(delta) {
        setValue(Math.round(clamp(value + delta) * 10000) / 10000)
    }

    function setValue(v) {
        const next = clamp(v)
        root.moved(next)
        root.committed(next)
    }

    // The value under the point (x, y) of the slider.
    function valueAt(x, y) {
        const along = vertical ? 1 - (y - trackStart) / trackLength : (x - trackStart) / trackLength
        let v = from + (to - from) * Math.max(0, Math.min(1, along))
        if (!isNaN(snapTo) && Math.abs(v - snapTo) <= (to - from) * snapRange)
            v = snapTo
        return v
    }

    // A focused slider keeps the keys it uses, whatever window-wide shortcut (seek, volume) they also are.
    Keys.onShortcutOverride: event => {
        switch (event.key) {
        case Qt.Key_Left:
        case Qt.Key_Right:
        case Qt.Key_Up:
        case Qt.Key_Down:
        case Qt.Key_PageUp:
        case Qt.Key_PageDown:
        case Qt.Key_Home:
        case Qt.Key_End:
            event.accepted = true
            break
        }
    }
    Keys.onPressed: event => {
        let delta = 0
        switch (event.key) {
        case Qt.Key_Left:
        case Qt.Key_Down:
            delta = -stepSize
            break
        case Qt.Key_Right:
        case Qt.Key_Up:
            delta = stepSize
            break
        case Qt.Key_PageDown:
            delta = -pageSize
            break
        case Qt.Key_PageUp:
            delta = pageSize
            break
        case Qt.Key_Home:
            root.pointerFocus = false
            root.setValue(from)
            event.accepted = true
            return
        case Qt.Key_End:
            root.pointerFocus = false
            root.setValue(to)
            event.accepted = true
            return
        default:
            return
        }
        root.pointerFocus = false
        root.nudge(delta)
        event.accepted = true
    }
    onActiveFocusChanged: {
        if (!activeFocus)
            pointerFocus = false
    }

    // Track.
    Rectangle {
        id: track
        x: root.vertical ? (root.width - width) / 2 : root.trackStart
        y: root.vertical ? root.trackStart : (root.height - height) / 2
        width: root.vertical ? 4 : root.trackLength
        height: root.vertical ? root.trackLength : 4
        radius: 2
        color: Qt.alpha(Theme.text, 0.18)

        Rectangle {
            // Filled part: from the start (left, or bottom), or from the middle for a balance.
            readonly property real origin: root.fillFromCenter ? 0.5 : 0
            readonly property real low: Math.min(origin, root.fraction)
            readonly property real high: Math.max(origin, root.fraction)
            x: root.vertical ? 0 : root.snap(low * parent.width)
            y: root.vertical ? root.snap((1 - high) * parent.height) : 0
            width: root.vertical ? parent.width : root.snap((high - low) * parent.width)
            height: root.vertical ? root.snap((high - low) * parent.height) : parent.height
            radius: parent.radius
            color: Theme.accent
        }
    }

    // Tick at the middle of a balance (or an equaliser's 0 dB), so that "centred" can be seen.
    Rectangle {
        visible: root.fillFromCenter
        x: root.vertical ? (root.width - width) / 2 : root.trackStart + root.trackLength / 2 - width / 2
        y: root.vertical ? root.trackStart + root.trackLength / 2 - height / 2 : (root.height - height) / 2
        width: root.vertical ? 10 : 2
        height: root.vertical ? 2 : 10
        radius: 1
        color: Qt.alpha(Theme.text, 0.45)
        z: -1
    }

    Rectangle {
        id: handle
        width: root.handleSize
        height: root.handleSize
        radius: width / 2
        x: root.vertical ? (root.width - width) / 2 : root.trackStart + root.handleOffset - width / 2
        y: root.vertical ? root.trackStart + root.handleOffset - height / 2 : (root.height - height) / 2
        color: mouse.pressed ? Theme.accent : Theme.text
        border.width: root.activeFocus && !root.pointerFocus ? 2 : 0
        border.color: Theme.focusRing
        scale: mouse.pressed ? 1.15 : (mouse.containsMouse ? 1.08 : 1)

        Behavior on scale {
            NumberAnimation {
                duration: Theme.animationMs / 2
            }
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        enabled: root.enabled
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        preventStealing: true

        onPressed: event => {
            root.pointerFocus = true
            root.forceActiveFocus(Qt.MouseFocusReason)
            root.dragValue = root.valueAt(event.x, event.y)
            root.moved(root.dragValue)
        }
        onPositionChanged: event => {
            if (!pressed)
                return
            root.dragValue = root.valueAt(event.x, event.y)
            root.moved(root.dragValue)
        }
        onReleased: root.committed(root.dragValue)
        onDoubleClicked: {
            if (isNaN(root.resetValue))
                return
            // The release that ends the double-click commits `dragValue`: make it the reset value.
            root.dragValue = root.resetValue
            root.setValue(root.resetValue)
        }
    }

    WheelHandler {
        enabled: root.wheelStep > 0
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onWheel: event => root.nudge(root.wheelStep * event.angleDelta.y / 120)
    }
}

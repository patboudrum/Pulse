import QtQuick
import Pulse.Settings
import Pulse.Ui

// The playback time in large digits, for a glance from across the room.
//
//   BIG CLOCK                                      [⌃] [×]     ← ModuleHeader
//   ┌───────────────────────────────────────────────────┐
//   │                      03:07                        │     ← time elapsed, or left: a click switches
//   │                   Time elapsed                    │
//   └───────────────────────────────────────────────────┘
//
// It is the player's counter made big, not another one: the choice between the time elapsed and the time left is the
// same setting (`Settings.showRemainingTime`), so a click here changes the player's counter too, and the digits are
// formatted by the same rules (`DisplayFormat.clock`: seconds truncated, the remaining time rounded up, `--:--` when the
// length is unknown). The digits are as large as the panel's height allows and shrink when the window is narrow; a
// module that is only shaded or hidden does no work (nothing here runs on a timer: the digits follow `PlayerController`).
//
// A strip on top (`ModuleHeader`) names the module and rolls it up ("shade") or hides it, as in the other modules.
Item {
    id: root

    signal shadeToggled
    signal closeRequested
    signal moveStarted
    signal moveDelta(real dy)
    signal moveFinished
    signal moveStepped(int dx, int dy, bool alone)

    // Reduced to its header strip (set by the owner of the module).
    property bool shaded: false
    // The module is a window of its own: its strip can be dragged any way (see ModuleHeader.free).
    property bool free: false
    // Not stretchable: the window of its own keeps the module's height (the owner reads this for the other modules).
    property int extraHeight: 0

    // No menu, no field: nothing for the window's bare-key shortcuts to leave alone.
    readonly property bool popupOpen: false

    readonly property int margin: 12
    readonly property int pad: 10
    readonly property int digitsHeight: 64
    readonly property bool remaining: Settings.showRemainingTime
    readonly property string value: DisplayFormat.clock(PlayerController.position, PlayerController.duration, remaining)

    // For the tests.
    property alias moduleHeader: moduleHeader
    property alias panel: panel
    property alias digits: digits
    property alias caption: caption

    implicitHeight: moduleHeader.implicitHeight + (shaded ? 0 : panel.height + 8)

    function toggle() {
        Settings.showRemainingTime = !Settings.showRemainingTime
    }

    ModuleHeader {
        id: moduleHeader
        anchors {
            top: parent.top
            left: parent.left
            right: parent.right
        }
        title: qsTr("Big clock")
        shaded: root.shaded
        free: root.free
        margin: root.margin
        onShadeToggled: root.shadeToggled()
        onCloseRequested: root.closeRequested()
        onMoveStarted: root.moveStarted()
        onMoveDelta: dy => root.moveDelta(dy)
        onMoveFinished: root.moveFinished()
        onMoveStepped: (dx, dy, alone) => root.moveStepped(dx, dy, alone)
    }

    Rectangle {
        id: panel
        visible: !root.shaded
        anchors {
            top: moduleHeader.bottom
            left: parent.left
            leftMargin: root.margin
            right: parent.right
            rightMargin: root.margin
        }
        height: root.pad + root.digitsHeight + caption.implicitHeight + root.pad
        radius: Theme.cornerRadius - 4
        color: tap.pressed ? Theme.pressed : (hover.hovered ? Theme.hover : Theme.insetTint)
        border.width: activeFocus ? 2 : 1
        border.color: activeFocus ? Theme.focusRing : Theme.border

        // The panel is the button: focusable with Tab (while it is shown), Enter / Space switch, and read out as one.
        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: root.remaining ? qsTr("Time remaining") : qsTr("Time elapsed")
        Accessible.description: root.value
        Accessible.onPressAction: root.toggle()
        Keys.onReturnPressed: root.toggle()
        Keys.onSpacePressed: root.toggle()

        Behavior on color {
            ColorAnimation {
                duration: Theme.animationMs / 2
            }
        }

        Text {
            id: digits
            anchors {
                top: parent.top
                topMargin: root.pad
                left: parent.left
                leftMargin: root.pad
                right: parent.right
                rightMargin: root.pad
            }
            height: root.digitsHeight
            text: root.value
            color: PlayerController.hasMedia ? Theme.text : Theme.textMuted
            font.family: Theme.fontFamilyDigital
            font.pixelSize: root.digitsHeight
            font.weight: Font.Medium
            // "1:02:03" and "-00:00" are wider than "00:00": shrink instead of overflowing.
            fontSizeMode: Text.Fit
            minimumPixelSize: 20
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }

        Text {
            id: caption
            anchors {
                top: digits.bottom
                left: parent.left
                right: parent.right
            }
            text: root.remaining ? qsTr("Time remaining") : qsTr("Time elapsed")
            color: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: 11
            horizontalAlignment: Text.AlignHCenter
        }

        HoverHandler {
            id: hover
            cursorShape: Qt.PointingHandCursor
        }

        TapHandler {
            id: tap
            acceptedButtons: Qt.LeftButton
            onTapped: {
                panel.forceActiveFocus()
                root.toggle()
            }
        }
    }
}

import QtQuick
import Pulse.Settings
import Pulse.Ui

// The big digital counter of the player. Shows the time elapsed, or the time left when
// `Settings.showRemainingTime` is on; a click (or Enter / Space once focused) switches between the two
// and the choice is remembered. The digits use a monospaced face, so they never jitter.
Item {
    id: root

    // What is shown is normally the playback position; the seek bar lends the time it is being dragged to.
    property real position: PlayerController.position
    readonly property bool remaining: Settings.showRemainingTime
    readonly property string value: DisplayFormat.clock(position, PlayerController.duration, remaining)

    implicitWidth: 116
    implicitHeight: 44
    activeFocusOnTab: true

    Accessible.role: Accessible.Button
    Accessible.name: root.remaining ? qsTr("Time remaining") : qsTr("Time elapsed")
    Accessible.description: root.value
    Accessible.onPressAction: root.toggle()

    Keys.onReturnPressed: root.toggle()
    Keys.onSpacePressed: root.toggle()

    function toggle() {
        Settings.showRemainingTime = !Settings.showRemainingTime
    }

    Rectangle {
        anchors.fill: parent
        radius: 6
        color: tap.pressed ? Theme.pressed : (hover.hovered ? Theme.hover : "transparent")
        border.width: root.activeFocus ? 2 : 0
        border.color: Theme.focusRing

        Behavior on color {
            ColorAnimation {
                duration: Theme.animationMs / 2
            }
        }
    }

    Text {
        anchors {
            fill: parent
            leftMargin: 4
            rightMargin: 4
        }
        text: root.value
        color: PlayerController.state === PlayerController.Stopped && !PlayerController.hasMedia ? Theme.textMuted : Theme.text
        font.family: Theme.fontFamilyDigital
        font.pixelSize: 32
        font.weight: Font.Medium
        // "1:02:03" and "-00:00" are one or two characters wider than "00:00": shrink instead of overflowing.
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: 18
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }

    HoverHandler {
        id: hover
        cursorShape: Qt.PointingHandCursor
    }

    TapHandler {
        id: tap
        acceptedButtons: Qt.LeftButton
        onTapped: root.toggle()
    }
}

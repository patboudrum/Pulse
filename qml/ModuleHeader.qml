import QtQuick
import Pulse.Ui

// The strip at the top of a stacked module: its name and the two commands every module has.
//
//   EQUALIZER                                          [⌃] [×]      ← rolled out: the name sits on the glass
//   ┌────────────────────────────────────────────────────────┐
//   │ EQUALIZER                                      [⌄] [×] │      ← shaded: the strip is all that is left,
//   └────────────────────────────────────────────────────────┘        drawn as a bar of its own
//
// The strip owns no state: `shaded` comes from the module's owner, which answers `shadeToggled` (the
// button, or a double-click on the name) and `closeRequested` (hide the module; View ▸ brings it back).
// Dragging the name moves the module: `moveStarted`, then `moveDelta(dy)` (how far the pointer has gone
// down since the press, in window pixels), then `moveFinished`; where it lands is the owner's to say.
// In the stack only the vertical movement counts; a `free` module (in a window of its own) can be dragged
// any way, and the owner reads the pointer itself.
Item {
    id: root

    property string title: ""
    property bool shaded: false
    // Side margin shared with the module's panel, so that the bar lines up with it.
    property int margin: 12
    // The module moves freely (it is a window of its own): a drag may go in any direction, not only up
    // and down the stack.
    property bool free: false

    readonly property int barHeight: 22

    signal shadeToggled
    signal closeRequested
    signal moveStarted
    signal moveDelta(real dy)
    signal moveFinished

    // For the tests.
    property alias shadeButton: shadeButton
    property alias closeButton: closeButton

    implicitHeight: barHeight + 4

    Rectangle {
        id: bar
        anchors {
            fill: parent
            leftMargin: root.margin
            rightMargin: root.margin
            topMargin: 2
            bottomMargin: 2
        }
        radius: Theme.cornerRadius - 4
        visible: root.shaded
        color: Theme.insetTint
        border.width: 1
        border.color: Theme.border
    }

    Text {
        id: heading
        anchors {
            left: parent.left
            leftMargin: root.margin + 10
            right: buttons.left
            rightMargin: 8
            verticalCenter: parent.verticalCenter
        }
        text: root.title.toUpperCase()
        color: root.shaded ? Theme.text : Theme.textMuted
        font.family: Theme.fontFamily
        font.pixelSize: 10
        font.weight: Font.DemiBold
        font.letterSpacing: 1.2
        elide: Text.ElideRight
    }

    // A double-click on the strip, left of the buttons (a handler on the whole strip would also be
    // tapped by clicks on the buttons, and two quick clicks on two buttons would add up to one).
    // Timed here rather than with TapHandler.doubleTapped, which never fires under a test bench
    // (see PlaylistModule's rows).
    property double lastTapTime: 0
    Item {
        id: nameArea
        anchors {
            left: parent.left
            right: buttons.left
            top: parent.top
            bottom: parent.bottom
        }

        // Measured on the scene: the module moves under the pointer while it is dragged, so a
        // translation in the strip's own coordinates would drift.
        DragHandler {
            id: dragHandler
            target: null
            acceptedButtons: Qt.LeftButton
            xAxis.enabled: root.free
            cursorShape: active ? Qt.ClosedHandCursor : Qt.ArrowCursor
            onActiveChanged: {
                if (active)
                    root.moveStarted()
                else
                    root.moveFinished()
            }
            onCentroidChanged: {
                if (active)
                    root.moveDelta(centroid.scenePosition.y - centroid.scenePressPosition.y)
            }
        }

        TapHandler {
            acceptedButtons: Qt.LeftButton
            onTapped: {
                const now = Date.now()
                if (now - root.lastTapTime <= Qt.styleHints.mouseDoubleClickInterval) {
                    root.lastTapTime = 0
                    root.shadeToggled()
                } else {
                    root.lastTapTime = now
                }
            }
        }
    }

    Row {
        id: buttons
        anchors {
            right: parent.right
            rightMargin: root.margin + 4
            verticalCenter: parent.verticalCenter
        }

        IconButton {
            id: shadeButton
            implicitWidth: 26
            implicitHeight: root.barHeight
            iconName: root.shaded ? "chevron-down" : "chevron-up"
            iconSize: 14
            cornerRadius: 5
            accessibleName: root.shaded ? qsTr("Roll down: %1").arg(root.title) : qsTr("Roll up: %1").arg(root.title)
            onClicked: root.shadeToggled()
        }
        IconButton {
            id: closeButton
            implicitWidth: 26
            implicitHeight: root.barHeight
            iconName: "x"
            iconSize: 13
            cornerRadius: 5
            accessibleName: qsTr("Hide: %1").arg(root.title)
            onClicked: root.closeRequested()
        }
    }
}

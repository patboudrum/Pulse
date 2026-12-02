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

    // The strip can be reached with Tab and moved with Alt + the arrows: in the stack ↑ / ↓ pass the module over
    // its neighbour, in a window of its own all four arrows move the window by `keyStep` pixels (Shift: that window
    // only, not the ones docked to it). A module that cannot be moved (the album art in the stack) turns it off.
    property bool stepsEnabled: true
    readonly property int keyStep: 16

    readonly property int barHeight: 22

    signal shadeToggled
    signal closeRequested
    signal moveStarted
    signal moveDelta(real dy)
    signal moveFinished
    // A key asked for a step: `dx`, `dy` in pixels (in the stack only the sign of `dy` counts), `alone` with Shift.
    signal moveStepped(int dx, int dy, bool alone)

    // For the tests.
    property alias shadeButton: shadeButton
    property alias closeButton: closeButton
    property alias keyArea: keyArea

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

        // What takes the keyboard: a stop of its own, which a module that cannot move switches off (a disabled item
        // is skipped by Tab; a binding on `activeFocusOnTab` was found not to follow once the item had the focus).
        Item {
            id: keyArea
            anchors.fill: parent
            enabled: root.stepsEnabled
            activeFocusOnTab: true
            Accessible.role: Accessible.Grouping
            Accessible.name: root.title
            Accessible.description: root.free ? qsTr("Alt and the arrow keys move the window (with Shift: this window only)")
                                              : qsTr("Alt and the up and down arrow keys move the module")
            Keys.onPressed: event => {
                if (!root.stepsEnabled || !(event.modifiers & Qt.AltModifier))
                    return
                const alone = (event.modifiers & Qt.ShiftModifier) !== 0
                const step = root.keyStep
                let dx = 0
                let dy = 0
                if (event.key === Qt.Key_Up)
                    dy = -step
                else if (event.key === Qt.Key_Down)
                    dy = step
                else if (event.key === Qt.Key_Left && root.free)
                    dx = -step
                else if (event.key === Qt.Key_Right && root.free)
                    dx = step
                else
                    return
                event.accepted = true
                root.moveStepped(dx, dy, alone)
            }

            Rectangle {
                anchors {
                    fill: parent
                    topMargin: 3
                    bottomMargin: 3
                    leftMargin: root.margin
                }
                radius: 5
                color: "transparent"
                border.width: keyArea.activeFocus ? 2 : 0
                border.color: Theme.focusRing
            }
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

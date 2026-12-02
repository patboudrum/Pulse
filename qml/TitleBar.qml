import QtQuick
import Pulse.Ui

// Custom title bar: draggable area, double-click to maximize/restore, window buttons.
Item {
    id: root

    property string title: ""
    property bool maximized: false
    // The label of the button that goes to the mini-player (with its shortcut).
    property string miniShortcut: ""

    // The title bar is being dragged: `moveRequested` when the drag starts, `moveDragged` as the pointer
    // goes on, `moveFinished` at the end (only windows that are moved by hand care about the last two).
    signal moveRequested
    signal moveDragged
    signal moveFinished
    signal miniRequested
    signal minimizeRequested
    signal toggleMaximizeRequested
    signal closeRequested
    // Alt + an arrow key on the name: the window moves by `dx`, `dy` pixels (with Shift: that window only). Only
    // where the application moves the windows itself (the detached layout); elsewhere the window system's own
    // keyboard move does it (Alt+F7 on KDE).
    property bool stepsEnabled: false
    readonly property int keyStep: 16
    signal moveStepped(int dx, int dy, bool alone)

    implicitHeight: Theme.titleBarHeight

    Text {
        anchors.left: parent.left
        anchors.leftMargin: 14
        anchors.right: buttons.left
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        text: root.title
        color: Theme.textMuted
        font.family: Theme.fontFamily
        font.pixelSize: 12
        font.weight: Font.DemiBold
        font.letterSpacing: 1.5
        elide: Text.ElideRight
    }

    Item {
        id: nameArea
        anchors {
            left: parent.left
            right: buttons.left
            top: parent.top
            bottom: parent.bottom
        }
        // Disabled (and so skipped by Tab) where the application does not move the windows.
        enabled: root.stepsEnabled
        activeFocusOnTab: true
        Accessible.role: Accessible.Grouping
        Accessible.name: root.title
        Accessible.description: qsTr("Alt and the arrow keys move the window (with Shift: this window only)")
        Keys.onPressed: event => {
            if (!root.stepsEnabled || !(event.modifiers & Qt.AltModifier))
                return
            const step = root.keyStep
            const dx = event.key === Qt.Key_Left ? -step : (event.key === Qt.Key_Right ? step : 0)
            const dy = event.key === Qt.Key_Up ? -step : (event.key === Qt.Key_Down ? step : 0)
            if (dx === 0 && dy === 0)
                return
            event.accepted = true
            root.moveStepped(dx, dy, (event.modifiers & Qt.ShiftModifier) !== 0)
        }

        Rectangle {
            anchors {
                fill: parent
                margins: 3
                leftMargin: 8
            }
            radius: Theme.cornerRadius > 0 ? 5 : 0
            color: "transparent"
            border.width: nameArea.activeFocus ? 2 : 0
            border.color: Theme.focusRing
        }
    }

    DragHandler {
        acceptedButtons: Qt.LeftButton
        target: null
        onActiveChanged: {
            if (active)
                root.moveRequested();
            else
                root.moveFinished();
        }
        onCentroidChanged: {
            if (active)
                root.moveDragged();
        }
    }

    TapHandler {
        acceptedButtons: Qt.LeftButton
        onDoubleTapped: root.toggleMaximizeRequested()
    }

    Row {
        id: buttons
        anchors.right: parent.right
        anchors.rightMargin: Theme.resizeGrip
        anchors.verticalCenter: parent.verticalCenter

        IconButton {
            implicitHeight: Theme.titleBarHeight
            iconName: "minimize-2"
            iconSize: 15
            accessibleName: qsTr("Mini player")
            shortcutText: root.miniShortcut
            onClicked: root.miniRequested()
        }
        IconButton {
            implicitHeight: Theme.titleBarHeight
            iconName: "minus"
            iconSize: 16
            accessibleName: qsTr("Minimize")
            onClicked: root.minimizeRequested()
        }
        IconButton {
            implicitHeight: Theme.titleBarHeight
            iconName: root.maximized ? "copy" : "square"
            iconSize: 14
            accessibleName: root.maximized ? qsTr("Restore") : qsTr("Maximize")
            onClicked: root.toggleMaximizeRequested()
        }
        IconButton {
            implicitHeight: Theme.titleBarHeight
            iconName: "x"
            iconSize: 16
            hoverColor: Theme.danger
            pressedColor: Qt.darker(Theme.danger, 1.2)
            accessibleName: qsTr("Close")
            onClicked: root.closeRequested()
        }
    }
}

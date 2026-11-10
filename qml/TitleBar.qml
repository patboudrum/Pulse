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

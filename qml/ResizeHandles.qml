import QtQuick
import Pulse.Ui

// Invisible grips along the window border that start a native interactive resize.
Item {
    id: root

    readonly property int grip: Theme.resizeGrip

    // The edges the window may be resized by (a Qt.Edges mask): a grip needs all of its edges. A window of a
    // fixed height leaves out the top and the bottom.
    property int allowed: Qt.LeftEdge | Qt.RightEdge | Qt.TopEdge | Qt.BottomEdge

    // `edges` is a Qt.Edges bit mask.
    signal resizeRequested(int edges)

    component Grip: MouseArea {
        required property int edges

        enabled: (edges & root.allowed) === edges
        acceptedButtons: Qt.LeftButton
        onPressed: root.resizeRequested(edges)
    }

    Grip {
        edges: Qt.LeftEdge
        cursorShape: Qt.SizeHorCursor
        anchors {
            left: parent.left
            top: parent.top
            bottom: parent.bottom
            topMargin: root.grip
            bottomMargin: root.grip
        }
        width: root.grip
    }
    Grip {
        edges: Qt.RightEdge
        cursorShape: Qt.SizeHorCursor
        anchors {
            right: parent.right
            top: parent.top
            bottom: parent.bottom
            topMargin: root.grip
            bottomMargin: root.grip
        }
        width: root.grip
    }
    Grip {
        edges: Qt.TopEdge
        cursorShape: Qt.SizeVerCursor
        anchors {
            top: parent.top
            left: parent.left
            right: parent.right
            leftMargin: root.grip
            rightMargin: root.grip
        }
        height: root.grip
    }
    Grip {
        edges: Qt.BottomEdge
        cursorShape: Qt.SizeVerCursor
        anchors {
            bottom: parent.bottom
            left: parent.left
            right: parent.right
            leftMargin: root.grip
            rightMargin: root.grip
        }
        height: root.grip
    }
    Grip {
        edges: Qt.LeftEdge | Qt.TopEdge
        cursorShape: Qt.SizeFDiagCursor
        anchors {
            left: parent.left
            top: parent.top
        }
        width: root.grip
        height: root.grip
    }
    Grip {
        edges: Qt.RightEdge | Qt.BottomEdge
        cursorShape: Qt.SizeFDiagCursor
        anchors {
            right: parent.right
            bottom: parent.bottom
        }
        width: root.grip
        height: root.grip
    }
    Grip {
        edges: Qt.RightEdge | Qt.TopEdge
        cursorShape: Qt.SizeBDiagCursor
        anchors {
            right: parent.right
            top: parent.top
        }
        width: root.grip
        height: root.grip
    }
    Grip {
        edges: Qt.LeftEdge | Qt.BottomEdge
        cursorShape: Qt.SizeBDiagCursor
        anchors {
            left: parent.left
            bottom: parent.bottom
        }
        width: root.grip
        height: root.grip
    }
}

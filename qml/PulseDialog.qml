import QtQuick
import QtQuick.Controls.Basic
import Pulse.Ui

// Modal themed dialog, centred in the window: a title, a close button, scrolling content.
// Escape or a click outside closes it. Children go in the scrolling area.
Popup {
    id: root

    property string title: ""
    default property alias content: body.data

    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    width: Math.min(400, (parent ? parent.width : 400) - 32)
    height: Math.min(header.height + body.implicitHeight + 2 * padding + 8, (parent ? parent.height : 600) - 32)
    padding: 16

    Overlay.modal: Rectangle {
        color: "#80000000"
    }
    enter: Transition {
        NumberAnimation {
            property: "opacity"
            from: 0
            to: 1
            duration: Theme.animationMs
        }
    }
    background: Rectangle {
        radius: Theme.cornerRadius
        color: Theme.solidTint
        border.width: 1
        border.color: Theme.border
    }
    contentItem: Item {
        Item {
            id: header
            width: parent.width
            height: 32

            Text {
                anchors {
                    left: parent.left
                    right: closeButton.left
                    verticalCenter: parent.verticalCenter
                }
                text: root.title
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: 15
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }
            IconButton {
                id: closeButton
                anchors.right: parent.right
                implicitHeight: 32
                implicitWidth: 32
                iconName: "x"
                iconSize: 16
                accessibleName: qsTr("Close")
                onClicked: root.close()
            }
        }
        Flickable {
            anchors {
                top: header.bottom
                topMargin: 8
                bottom: parent.bottom
                left: parent.left
                right: parent.right
            }
            clip: true
            contentWidth: width
            contentHeight: body.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height

            Column {
                id: body
                width: parent.width
                spacing: 4
            }
        }
    }
}

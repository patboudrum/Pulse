import QtQuick
import Pulse.Ui

// Files and folders dragged in from the file manager are appended to the playlist (an idle player starts with
// them). Only audio is taken from a drop: a folder is scanned, a file that is not audio (a cover, a text file) is
// left out. While something is dragged over the window, a frame says what a drop will do.
DropArea {
    id: root

    onEntered: drag => {
        drag.accepted = drag.hasUrls
    }
    onDropped: drop => {
        if (drop.hasUrls) {
            drop.acceptProposedAction()
            PlayerController.addMedia(drop.urls, true)
        }
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: 6
        visible: root.containsDrag
        radius: Theme.cornerRadius
        color: Qt.alpha(Theme.accent, 0.12)
        border.width: 2
        border.color: Theme.accent

        Text {
            anchors.centerIn: parent
            width: parent.width - 32
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: qsTr("Drop audio files or folders to add them to the playlist")
            color: Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: 14
            font.weight: Font.DemiBold
        }
    }
}

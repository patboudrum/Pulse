import QtQuick
import Pulse.Ui

// The cover of an audio file, small in a list or large in the album-art module.
//
//   path     the audio file (a cover is looked for in its tags, then next to it: see CoverStore); "" = none
//   hasCover true once the picture has arrived; until then, and when there is none, an empty frame is drawn
//
// The picture comes from the "pulse-cover" image provider, which works on threads of its own: the image arrives
// when it is ready and the frame is what is seen meanwhile (and, for a file without a cover, always: the provider
// then answers with a 1-pixel transparent image). A frame
// big enough for it (`showIcon`) carries an icon and `emptyText`.
Item {
    id: root

    property string path: ""
    // Draw the icon and the text in the empty frame (for the large cover; a list's thumbnail stays a plain box).
    property bool showIcon: false
    property string emptyText: ""
    // Keep the picture in Qt's image cache: right for a list (the same few covers come back as it scrolls), not
    // for a view that follows the loaded track (a cover changed on the disk would not be seen).
    property bool cache: true
    // A thumbnail fills its box (the edges of a wide cover are cut); the large cover is shown whole.
    property int fillMode: Image.PreserveAspectCrop

    // A file without a cover is answered with a 1-pixel transparent picture (an error would be logged by QML for
    // every row): anything that size is "none".
    readonly property bool hasCover: image.status === Image.Ready && image.implicitWidth > 1
    // For the tests.
    property alias image: image

    implicitWidth: 18
    implicitHeight: 18

    Rectangle {
        anchors.fill: parent
        radius: 3
        color: Theme.insetTint
        border.width: 1
        border.color: Theme.border

        Column {
            anchors.centerIn: parent
            spacing: 6
            visible: root.showIcon && !root.hasCover
            width: parent.width - 16

            Icon {
                anchors.horizontalCenter: parent.horizontalCenter
                name: "image"
                size: Math.max(16, Math.min(40, root.width / 3))
                color: Theme.textMuted
                opacity: 0.6
            }
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                visible: root.emptyText !== "" && root.height >= 90
                text: root.emptyText
                wrapMode: Text.WordWrap
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: 11
            }
        }
    }

    Image {
        id: image
        anchors.fill: parent
        visible: root.hasCover
        source: root.path === "" ? "" : Covers.url(root.path)
        asynchronous: true
        cache: root.cache
        fillMode: root.fillMode
        // Twice the size: sharp on a HiDPI screen; the provider never enlarges and keeps what it has.
        sourceSize: Qt.size(Math.ceil(root.width * 2), Math.ceil(root.height * 2))
        smooth: true
    }

    // A thin line over the picture: a light cover on a light skin keeps its edge.
    Rectangle {
        anchors.fill: parent
        color: "transparent"
        radius: 3
        border.width: 1
        border.color: Theme.border
        visible: root.hasCover
    }
}

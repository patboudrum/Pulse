import QtQuick
import Pulse.Ui

// A built-in monochrome icon (Lucide) tinted with `color`. Rendered by the "pulse-icons" image
// provider at the device pixel ratio, so it stays sharp on HiDPI screens.
Item {
    id: root

    property string name: ""
    property color color: "white"
    property int size: 18

    implicitWidth: size
    implicitHeight: size

    Image {
        anchors.fill: parent
        visible: root.name !== ""
        // The provider takes the colour as hex without "#" (alpha first when not opaque). The skin
        // revision is part of the URL: a skin can replace icons, so they are loaded again on a swap.
        source: root.name === "" ? "" : "image://pulse-icons/" + root.name + "?color=" + String(root.color).replace("#", "")
            + "&rev=" + Theme.skinRevision
        sourceSize: Qt.size(root.size, root.size)
        fillMode: Image.PreserveAspectFit
        smooth: true
    }
}

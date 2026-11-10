import QtQuick
import QtQuick.Controls.Basic
import Pulse.Ui

// A themed popup menu. Entries are PulseMenuItem (Actions or hand-made); submenus are PulseMenu
// inside it.
Menu {
    id: control

    // Wide enough for the longest entry; never wider than the window.
    implicitWidth: {
        let widest = 180
        for (let i = 0; i < count; ++i) {
            const item = itemAt(i)
            if (item)
                widest = Math.max(widest, item.implicitWidth)
        }
        return widest + 8
    }
    margins: 4
    padding: 4
    topPadding: 6
    bottomPadding: 6
    font.family: Theme.fontFamily
    font.pixelSize: 12
    delegate: PulseMenuItem {}

    enter: Transition {
        NumberAnimation {
            property: "opacity"
            from: 0
            to: 1
            duration: Theme.animationMs / 2
        }
    }
    background: Rectangle {
        implicitWidth: 180
        implicitHeight: 28
        radius: 8
        color: Theme.solidTint
        border.width: 1
        border.color: Theme.border
    }
}

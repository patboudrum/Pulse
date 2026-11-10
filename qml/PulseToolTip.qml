import QtQuick
import QtQuick.Controls.Basic
import Pulse.Ui

// Small themed tooltip. Declared as a child of the item it describes: `visible` is driven by hover.
ToolTip {
    id: control

    delay: 600
    timeout: 6000
    padding: 6
    topPadding: 4
    bottomPadding: 4
    font.family: Theme.fontFamily
    font.pixelSize: 11

    contentItem: Text {
        text: control.text
        font: control.font
        color: Theme.text
    }
    background: Rectangle {
        radius: 5
        color: Theme.solidTint
        border.width: 1
        border.color: Theme.border
    }
}

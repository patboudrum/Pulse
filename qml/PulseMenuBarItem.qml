import QtQuick
import QtQuick.Controls.Basic
import Pulse.Ui

// One title of the menu bar ("File", "Play"…).
MenuBarItem {
    id: control

    implicitWidth: label.implicitWidth + 20
    implicitHeight: 26
    padding: 0
    font.family: Theme.fontFamily
    font.pixelSize: 12

    contentItem: Text {
        id: label
        text: control.text.replace("&", "")
        font: control.font
        color: control.highlighted ? Theme.text : Theme.textMuted
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
    background: Rectangle {
        anchors {
            fill: parent
            topMargin: 2
            bottomMargin: 2
        }
        radius: 5
        color: control.pressed || (control.menu && control.menu.opened) ? Theme.pressed
            : (control.highlighted ? Theme.hover : "transparent")
        border.width: control.visualFocus ? 2 : 0
        border.color: Theme.focusRing
    }
}

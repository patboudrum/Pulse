import QtQuick
import QtQuick.Controls.Basic
import Pulse.Ui

// A menu entry: label on the left, shortcut on the right, a dot before a switched-on or selected one,
// a chevron before a submenu. Fed by an Action (text, shortcut, checked, enabled) or set by hand.
MenuItem {
    id: control

    // Radio-style entries (language, output…) are not `checkable`: their state comes from a binding,
    // and a click must not flip it behind that binding's back.
    property bool marked: false
    readonly property string shortcutText: action && action.shortcutText !== undefined ? action.shortcutText : ""

    implicitWidth: Math.max(180, 14 + 18 + label.implicitWidth + (shortcutText !== "" ? 28 + hint.implicitWidth : 0)
                            + (subMenu ? 24 : 0) + 14)
    implicitHeight: 28
    padding: 0
    leftPadding: 0
    rightPadding: 0
    font.family: Theme.fontFamily
    font.pixelSize: 12

    indicator: Rectangle {
        x: 12
        anchors.verticalCenter: parent.verticalCenter
        width: 6
        height: 6
        radius: 3
        color: Theme.accent
        visible: control.checked || control.marked
    }
    arrow: Text {
        x: control.width - width - 12
        anchors.verticalCenter: parent.verticalCenter
        visible: control.subMenu
        text: "›"
        color: Theme.textMuted
        font.family: Theme.fontFamily
        font.pixelSize: 14
    }
    contentItem: Item {
        Text {
            id: label
            x: 30
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(implicitWidth, parent.width - x - (control.subMenu ? 24 : 12))
            text: control.text
            elide: Text.ElideRight
            color: control.enabled ? Theme.text : Theme.textMuted
            font: control.font
        }
        Text {
            id: hint
            anchors {
                right: parent.right
                rightMargin: control.subMenu ? 24 : 12
                verticalCenter: parent.verticalCenter
            }
            text: control.shortcutText
            color: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: 11
        }
    }
    background: Rectangle {
        anchors {
            fill: parent
            leftMargin: 4
            rightMargin: 4
        }
        radius: 5
        color: control.highlighted && control.enabled ? Theme.hover : "transparent"
    }

    Accessible.role: Accessible.MenuItem
    Accessible.name: control.text
    Accessible.checkable: control.checkable || control.marked
    Accessible.checked: control.checked || control.marked
}

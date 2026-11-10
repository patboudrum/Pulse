import QtQuick
import Pulse.Ui

// Flat icon-only button: hover / pressed background, keyboard focus ring, optional "on" state.
// Used by the title bar and the player's transport row. Hovering shows its name (and shortcut) in a tooltip.
Item {
    id: root

    property string iconName: ""
    // Screen-reader name (also what a tooltip would say); icon-only buttons need one.
    property string accessibleName: ""
    property int iconSize: 18
    property int cornerRadius: 6
    // Highlighted state: the icon and a soft background take the accent colour (Play while playing,
    // a toggle that is switched on).
    property bool active: false
    // Whether `active` is a persistent on/off state (announced as "checked") or just feedback.
    property bool checkable: false
    // Shown after the name in the tooltip: "Play (X)".
    property string shortcutText: ""
    property color hoverColor: Theme.hover
    property color pressedColor: Theme.pressed

    readonly property bool hovered: hover.hovered
    readonly property bool pressed: tap.pressed

    signal clicked

    implicitWidth: 40
    implicitHeight: 36
    activeFocusOnTab: true
    opacity: enabled ? 1 : 0.4

    Accessible.role: Accessible.Button
    Accessible.name: root.accessibleName
    Accessible.checkable: root.checkable
    Accessible.checked: root.checkable && root.active
    Accessible.onPressAction: root.clicked()

    Keys.onReturnPressed: root.clicked()
    Keys.onSpacePressed: root.clicked()

    Rectangle {
        anchors.fill: parent
        anchors.margins: 2
        radius: root.cornerRadius
        color: {
            if (tap.pressed)
                return root.pressedColor;
            if (hover.hovered)
                return root.hoverColor;
            return root.active ? Qt.alpha(Theme.accent, 0.18) : "transparent";
        }
        border.width: root.activeFocus ? 2 : 0
        border.color: Theme.focusRing

        Behavior on color {
            ColorAnimation {
                duration: Theme.animationMs / 2
            }
        }
    }

    Icon {
        anchors.centerIn: parent
        name: root.iconName
        size: root.iconSize
        color: root.active ? Theme.accent : Theme.text
    }

    HoverHandler {
        id: hover
        cursorShape: Qt.ArrowCursor
    }

    PulseToolTip {
        visible: hover.hovered && root.accessibleName !== "" && !tap.pressed
        text: root.shortcutText !== "" ? root.accessibleName + " (" + root.shortcutText + ")" : root.accessibleName
    }

    TapHandler {
        id: tap
        acceptedButtons: Qt.LeftButton
        onTapped: root.clicked()
    }
}

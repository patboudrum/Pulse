import QtQuick
import Pulse.Ui

// Small text button: a plain push button, or (`checkable`) a switch whose state the parent owns, like
// IconButton's `active`: bind `checked`, change the model in `onClicked`. Used by the equaliser's
// ON / AUTO / Reset.
Item {
    id: root

    property string text: ""
    // Screen-reader name; the text alone ("ON") says too little.
    property string accessibleName: text
    // Tooltip, when the text needs explaining.
    property string toolTip: ""
    property bool checkable: false
    property bool checked: false

    readonly property bool hovered: hover.hovered
    readonly property bool pressed: tap.pressed

    signal clicked

    implicitWidth: Math.max(40, label.implicitWidth + 20)
    implicitHeight: 24
    activeFocusOnTab: true
    opacity: enabled ? 1 : 0.4

    Accessible.role: Accessible.Button
    Accessible.name: root.accessibleName
    Accessible.checkable: root.checkable
    Accessible.checked: root.checkable && root.checked
    Accessible.onPressAction: root.clicked()

    Keys.onReturnPressed: root.clicked()
    Keys.onSpacePressed: root.clicked()

    Rectangle {
        anchors.fill: parent
        radius: 6
        color: {
            if (tap.pressed)
                return Theme.pressed;
            if (hover.hovered)
                return Theme.hover;
            return root.checked ? Qt.alpha(Theme.accent, 0.18) : "transparent";
        }
        border.width: root.activeFocus ? 2 : 1
        border.color: root.activeFocus ? Theme.focusRing : (root.checked ? Theme.accent : Theme.border)

        Behavior on color {
            ColorAnimation {
                duration: Theme.animationMs / 2
            }
        }
    }

    Text {
        id: label
        anchors.centerIn: parent
        text: root.text
        color: root.checked ? Theme.accent : Theme.text
        font.family: Theme.fontFamily
        font.pixelSize: 11
        font.weight: Font.DemiBold
        font.letterSpacing: 0.5
    }

    HoverHandler {
        id: hover
        cursorShape: Qt.ArrowCursor
    }

    PulseToolTip {
        visible: hover.hovered && root.toolTip !== "" && !tap.pressed
        text: root.toolTip
    }

    TapHandler {
        id: tap
        acceptedButtons: Qt.LeftButton
        onTapped: root.clicked()
    }
}

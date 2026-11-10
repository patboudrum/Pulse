import QtQuick
import Pulse.Ui

// Rounded translucent surface. `glass` selects the blurred-glass tint vs. the opaque fallback.
Rectangle {
    id: root

    property bool glass: false
    property bool squareCorners: false

    radius: squareCorners ? 0 : Theme.cornerRadius
    color: glass ? Theme.glassTint : Theme.solidTint
    border.width: squareCorners ? 0 : 1
    border.color: Theme.border
    antialiasing: true

    Behavior on color {
        ColorAnimation {
            duration: Theme.animationMs
        }
    }
}

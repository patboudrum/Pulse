import QtQuick

// One line of text that scrolls sideways, in a loop, when it is wider than the room it has; a text that
// fits stays still. The scrolling only runs while `running` is true (and the window is visible and not
// minimised), so a paused or minimised player costs no animation frames; pausing keeps the position.
Item {
    id: root

    property string text: ""
    property color color: "white"
    property string fontFamily: ""
    property int pixelSize: 14
    property int weight: Font.Normal
    // Whether the text may scroll right now (the player is playing).
    property bool running: true
    // Scrolling speed in pixels per second, gap between the end of the text and its repeat, and the
    // pause at the start of every lap so that the beginning can be read.
    property real speed: 36
    property int gap: 56
    property int pauseMs: 2000

    readonly property bool overflowing: measure.implicitWidth > width
    readonly property bool windowActive: Window.window !== null && Window.window.visible
        && Window.window.visibility !== Window.Minimized && Window.window.visibility !== Window.Hidden

    implicitHeight: measure.implicitHeight
    clip: true

    Accessible.role: Accessible.StaticText
    Accessible.name: root.text

    // Invisible twin used to measure the full text.
    Text {
        id: measure
        visible: false
        text: root.text
        font.family: root.fontFamily
        font.pixelSize: root.pixelSize
        font.weight: root.weight
    }

    Row {
        id: strip
        spacing: root.gap

        Text {
            text: root.text
            color: root.color
            font: measure.font
        }
        // The repeat that follows the text round the loop.
        Text {
            visible: root.overflowing
            text: root.text
            color: root.color
            font: measure.font
        }
    }

    // Back to the start whenever what is shown (or the room for it) changes.
    function rewind() {
        lap.stop()
        strip.x = 0
        if (root.overflowing)
            lap.start()
    }
    onTextChanged: Qt.callLater(rewind)
    onWidthChanged: Qt.callLater(rewind)
    onFontFamilyChanged: Qt.callLater(rewind)
    onPixelSizeChanged: Qt.callLater(rewind)
    Component.onCompleted: Qt.callLater(rewind)

    SequentialAnimation {
        id: lap
        loops: Animation.Infinite
        paused: !(root.running && root.windowActive)

        PauseAnimation {
            duration: root.pauseMs
        }
        NumberAnimation {
            target: strip
            property: "x"
            from: 0
            to: -(measure.implicitWidth + root.gap)
            duration: Math.max(1, (measure.implicitWidth + root.gap) / root.speed * 1000)
        }
    }
}

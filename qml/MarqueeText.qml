import QtQuick
import Pulse.Ui

// One line of text that scrolls sideways, in a loop, when it is wider than the room it has; a text that
// fits stays still. The scrolling only runs while `running` is true (and the window is visible and not
// minimised), so a paused or minimised player costs no animation frames; pausing keeps the position.
// With "Reduce animations" nothing scrolls: a text that does not fit is cut with an ellipsis (its full
// text is the accessible name).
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
    // How far the text has scrolled (0 = its start is showing).
    readonly property real offset: strip.x
    readonly property bool windowActive: Window.window !== null && Window.window.visible
        && Window.window.visibility !== Window.Minimized && Window.window.visibility !== Window.Hidden

    // The scrolling is allowed to move now. It is applied to the animation only while that runs: Qt warns
    // about `paused` being set on an animation that has not started (a text that fits never starts it).
    readonly property bool scrolling: root.running && root.windowActive
    readonly property bool still: Theme.reduceMotion
    onStillChanged: Qt.callLater(rewind)
    onScrollingChanged: {
        if (lap.running)
            lap.paused = !root.scrolling
    }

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
            width: root.overflowing && root.still ? root.width : implicitWidth
            elide: root.still ? Text.ElideRight : Text.ElideNone
        }
        // The repeat that follows the text round the loop.
        Text {
            visible: root.overflowing && !root.still
            text: root.text
            color: root.color
            font: measure.font
        }
    }

    // Back to the start whenever what is shown (or the room for it) changes.
    function rewind() {
        lap.stop()
        strip.x = 0
        if (root.overflowing && !root.still)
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
        onRunningChanged: {
            if (running)
                paused = !root.scrolling
        }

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

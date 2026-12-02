import QtQuick
import Pulse.Ui

// The whole track as a picture of its loudness, to seek by clicking in it.
//
//   WAVEFORM                                       [⌃] [×]     ← ModuleHeader
//   ┌───────────────────────────────────────────────────┐
//   │ ▏▍▌▋▊▉█▉▊▋▍▏▏▍▌▋▍▏  ▏▍▌▋▊▉█▉▊▋▍▏▏▍▌▋▍▏▏▍▌▋▍▏        │     ← played: accent colour, up to the playhead;
//   │ 01:12                                      03:51  │        to come: muted. Click or drag to seek.
//   └───────────────────────────────────────────────────┘
//
// The picture is `Waveform` (`WaveformController`: the file decoded on a thread of its own, only while the module is
// shown and not rolled up). Until it is there, the module says so ("Analysing the track…"); a track that cannot be
// decoded says that. Two `WaveformView`s are stacked, the played part in the accent colour clipped to the playhead,
// so a playing track repaints nothing: the clip's width is all that moves.
//
// Seeking is the same gesture as the seek bar's: pressing in the picture grabs the playhead, which follows the pointer
// (the player goes on where it was), and the seek happens when the button is released. Hovering shows the time under the
// pointer. The bare-key shortcuts (Left / Right) already seek; a screen reader gets a slider with the position and
// increase / decrease by the shortcuts' step.
//
// A strip on top (`ModuleHeader`) names the module and rolls it up ("shade") or hides it, as in the other modules.
Item {
    id: root

    signal shadeToggled
    signal closeRequested
    signal moveStarted
    signal moveDelta(real dy)
    signal moveFinished
    signal moveStepped(int dx, int dy, bool alone)

    // Reduced to its header strip (set by the owner of the module).
    property bool shaded: false
    // The module is a window of its own: its strip can be dragged any way (see ModuleHeader.free).
    property bool free: false
    // Not stretchable: the window of its own keeps the module's height (the owner reads this for the other modules).
    property int extraHeight: 0
    // How far an accessibility "increase" / "decrease" seeks, in seconds (the seek shortcuts' step).
    property real seekStep: 5

    // No menu, no field: nothing for the window's bare-key shortcuts to leave alone.
    readonly property bool popupOpen: false

    readonly property int margin: 12
    readonly property int pad: 10
    readonly property int waveHeight: 56
    readonly property real duration: PlayerController.duration
    // A track is loaded and its length is known: there is something to seek in.
    readonly property bool seekable: PlayerController.hasMedia && duration > 0
    // Where the playhead is, 0..1: the pointer while the picture is being dragged, otherwise the player.
    readonly property bool scrubbing: mouse.pressed && seekable
    property real scrubFraction: 0
    readonly property real fraction: scrubbing ? scrubFraction
        : (duration > 0 ? Math.max(0, Math.min(1, PlayerController.position / duration)) : 0)
    // What the picture says when there is no picture.
    readonly property string statusText: !PlayerController.hasMedia ? qsTr("No track loaded")
        : Waveform.state === "failed" ? qsTr("No waveform for this track")
        : Waveform.state === "ready" ? ""
        : qsTr("Analysing the track…")

    // For the tests.
    property alias moduleHeader: moduleHeader
    property alias panel: panel
    property alias area: area
    property alias mouse: mouse
    property alias playedView: playedView
    property alias baseView: baseView
    property alias hoverBubble: bubble

    implicitHeight: moduleHeader.implicitHeight + (shaded ? 0 : panel.height + 8)

    // Only a module that is shown (and open) makes `Waveform` decode the file.
    Binding {
        target: Waveform
        property: "enabled"
        value: root.visible && !root.shaded
    }

    function fractionAt(x) {
        return area.width > 0 ? Math.max(0, Math.min(1, x / area.width)) : 0
    }

    function timeText(seconds) {
        return DisplayFormat.clock(seconds, root.duration, false)
    }

    function seekRelative(seconds) {
        if (seekable)
            PlayerController.seek(Math.max(0, Math.min(duration, PlayerController.position + seconds)))
    }

    ModuleHeader {
        id: moduleHeader
        anchors {
            top: parent.top
            left: parent.left
            right: parent.right
        }
        title: qsTr("Waveform")
        shaded: root.shaded
        free: root.free
        margin: root.margin
        onShadeToggled: root.shadeToggled()
        onCloseRequested: root.closeRequested()
        onMoveStarted: root.moveStarted()
        onMoveDelta: dy => root.moveDelta(dy)
        onMoveFinished: root.moveFinished()
        onMoveStepped: (dx, dy, alone) => root.moveStepped(dx, dy, alone)
    }

    Rectangle {
        id: panel
        visible: !root.shaded
        anchors {
            top: moduleHeader.bottom
            left: parent.left
            leftMargin: root.margin
            right: parent.right
            rightMargin: root.margin
        }
        height: root.pad + root.waveHeight + 4 + elapsedLabel.implicitHeight + root.pad - 4
        radius: Theme.cornerRadius - 4
        color: Theme.insetTint
        border.width: 1
        border.color: Theme.border

        Item {
            id: area
            anchors {
                top: parent.top
                topMargin: root.pad
                left: parent.left
                leftMargin: root.pad
                right: parent.right
                rightMargin: root.pad
            }
            height: root.waveHeight

            // To come: the whole picture in the muted colour…
            WaveformView {
                id: baseView
                anchors.fill: parent
                peaks: Waveform.peaks
                color: Theme.textMuted
                opacity: 0.6
            }

            // …and, over it, the played part in the accent colour: the same picture, clipped at the playhead.
            Item {
                id: playedClip
                width: Math.round(area.width * root.fraction)
                height: area.height
                clip: true

                WaveformView {
                    id: playedView
                    width: area.width
                    height: area.height
                    peaks: Waveform.peaks
                    color: Theme.accent
                }
            }

            // The playhead.
            Rectangle {
                id: playhead
                visible: root.seekable && Waveform.state === "ready"
                x: Math.max(0, Math.min(area.width - width, playedClip.width - width / 2))
                width: 2
                height: area.height
                radius: 1
                color: Theme.text
            }

            // Where a click would land: a thin line and the time there.
            Rectangle {
                id: hoverLine
                visible: root.seekable && mouse.containsMouse && !mouse.pressed
                x: Math.max(0, Math.min(area.width - 1, mouse.mouseX))
                width: 1
                height: area.height
                color: Theme.textMuted
            }
            Rectangle {
                id: bubble
                visible: root.seekable && (mouse.containsMouse || root.scrubbing)
                readonly property real at: root.scrubbing ? root.scrubFraction * area.width : mouse.mouseX
                x: Math.max(0, Math.min(area.width - width, at - width / 2))
                y: -height - 2
                width: bubbleText.implicitWidth + 10
                height: bubbleText.implicitHeight + 4
                radius: 4
                color: Theme.solidTint
                border.width: 1
                border.color: Theme.border
                z: 5

                Text {
                    id: bubbleText
                    anchors.centerIn: parent
                    text: root.timeText((root.scrubbing ? root.scrubFraction : root.fractionAt(mouse.mouseX)) * root.duration)
                    color: Theme.text
                    font.family: Theme.fontFamilyDigital
                    font.pixelSize: 11
                }
            }

            // No picture (yet): say why.
            Text {
                id: status
                anchors.centerIn: parent
                width: parent.width - 16
                visible: text !== ""
                text: root.statusText
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: 12
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
            }

            MouseArea {
                id: mouse
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton
                cursorShape: root.seekable ? Qt.PointingHandCursor : Qt.ArrowCursor
                onPressed: event => root.scrubFraction = root.fractionAt(event.x)
                onPositionChanged: event => {
                    if (pressed)
                        root.scrubFraction = root.fractionAt(event.x)
                }
                // The seek happens on release (the player keeps playing from where it was meanwhile).
                onReleased: event => {
                    if (root.seekable)
                        PlayerController.seek(root.fractionAt(event.x) * root.duration)
                }
            }
        }

        // Under the picture: where the track is and how long it is.
        Text {
            id: elapsedLabel
            anchors {
                left: area.left
                top: area.bottom
                topMargin: 4
            }
            text: root.timeText(root.scrubbing ? root.scrubFraction * root.duration : PlayerController.position)
            color: Theme.textMuted
            font.family: Theme.fontFamilyDigital
            font.pixelSize: 11
        }
        Text {
            id: totalLabel
            anchors {
                right: area.right
                top: area.bottom
                topMargin: 4
            }
            text: root.duration > 0 ? root.timeText(root.duration) : ""
            color: Theme.textMuted
            font.family: Theme.fontFamilyDigital
            font.pixelSize: 11
        }
    }

    Accessible.role: Accessible.Slider
    Accessible.name: qsTr("Waveform seeker")
    Accessible.description: root.seekable ? root.timeText(PlayerController.position) + " / " + root.timeText(root.duration) : ""
    Accessible.onIncreaseAction: root.seekRelative(root.seekStep)
    Accessible.onDecreaseAction: root.seekRelative(-root.seekStep)
}

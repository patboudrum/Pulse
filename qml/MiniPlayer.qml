import QtQuick
import Pulse.Settings
import Pulse.Ui

// The mini-player: the whole player reduced to a strip.
//
//   ┌──────────────────────────────────────────────────────┐
//   │ 1:23   Artist – Title (scrolls)             ⤢  –  ×  │
//   │ ⏮ ▶ ⏸ ⏹ ⏭   ──────────●──────────────  Vol ───●──   │
//   └──────────────────────────────────────────────────────┘
//
// It replaces the title bar, the menu bar and every module in the one window (Main.qml changes the
// window's size); the keyboard shortcuts of `actions` all keep working. The strip itself moves the window;
// a double-click on it goes back to the full player.
Item {
    id: root

    required property PlayerActions actions

    signal moveRequested
    signal restoreRequested
    signal minimizeRequested
    signal closeRequested

    // The strip's height: the window is exactly this tall in mini mode.
    readonly property int stripHeight: 72
    readonly property int margin: 10
    readonly property bool hasTracks: PlayerController.hasMedia || PlayerController.queueLength > 0
    readonly property string titleText: {
        if (!PlayerController.hasMedia)
            return qsTr("No track loaded")
        return PlayerController.artist !== "" ? PlayerController.artist + " – " + PlayerController.title
                                              : PlayerController.title
    }

    implicitHeight: stripHeight

    // Behind the controls: what is not a control moves the window, and a double-click goes back.
    Item {
        anchors.fill: parent
        z: -1

        DragHandler {
            acceptedButtons: Qt.LeftButton
            target: null
            onActiveChanged: {
                if (active)
                    root.moveRequested()
            }
        }
        TapHandler {
            acceptedButtons: Qt.LeftButton
            onDoubleTapped: root.restoreRequested()
        }
    }

    // --- First row: time, title, window buttons -----------------------------------------------
    Item {
        id: top
        anchors {
            top: parent.top
            topMargin: 8
            left: parent.left
            leftMargin: root.margin
            right: parent.right
            rightMargin: root.margin
        }
        height: 24

        // Elapsed (or remaining) time; a click switches, as on the big counter.
        Item {
            id: time
            width: 64
            height: parent.height
            activeFocusOnTab: true

            readonly property string value: DisplayFormat.clock(PlayerController.position, PlayerController.duration,
                                                                Settings.showRemainingTime)
            function toggle() {
                Settings.showRemainingTime = !Settings.showRemainingTime
            }

            Accessible.role: Accessible.Button
            Accessible.name: Settings.showRemainingTime ? qsTr("Time remaining") : qsTr("Time elapsed")
            Accessible.description: time.value
            Accessible.onPressAction: time.toggle()
            Keys.onReturnPressed: time.toggle()
            Keys.onSpacePressed: time.toggle()

            Rectangle {
                anchors.fill: parent
                radius: 6
                color: timeTap.pressed ? Theme.pressed : (timeHover.hovered ? Theme.hover : "transparent")
                border.width: time.activeFocus ? 2 : 0
                border.color: Theme.focusRing
            }
            Text {
                anchors.fill: parent
                anchors.leftMargin: 4
                anchors.rightMargin: 4
                text: time.value
                color: root.hasTracks ? Theme.text : Theme.textMuted
                font.family: Theme.fontFamilyDigital
                font.pixelSize: 17
                font.weight: Font.Medium
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: 11
                horizontalAlignment: Text.AlignLeft
                verticalAlignment: Text.AlignVCenter
            }
            HoverHandler {
                id: timeHover
                cursorShape: Qt.PointingHandCursor
            }
            TapHandler {
                id: timeTap
                acceptedButtons: Qt.LeftButton
                onTapped: time.toggle()
            }
        }

        MarqueeText {
            anchors {
                left: time.right
                leftMargin: 6
                right: windowButtons.left
                rightMargin: 8
                verticalCenter: parent.verticalCenter
            }
            text: root.titleText
            color: PlayerController.hasMedia ? Theme.text : Theme.textMuted
            fontFamily: Theme.fontFamily
            pixelSize: 13
            weight: Font.DemiBold
            running: PlayerController.state === PlayerController.Playing
        }

        Row {
            id: windowButtons
            anchors {
                right: parent.right
                verticalCenter: parent.verticalCenter
            }
            IconButton {
                implicitWidth: 28
                implicitHeight: 24
                iconName: "maximize-2"
                iconSize: 14
                accessibleName: qsTr("Full player")
                shortcutText: root.actions.miniPlayer.shortcutText
                onClicked: root.restoreRequested()
            }
            IconButton {
                implicitWidth: 28
                implicitHeight: 24
                iconName: "minus"
                iconSize: 14
                accessibleName: qsTr("Minimize")
                onClicked: root.minimizeRequested()
            }
            IconButton {
                implicitWidth: 28
                implicitHeight: 24
                iconName: "x"
                iconSize: 14
                hoverColor: Theme.danger
                pressedColor: Qt.darker(Theme.danger, 1.2)
                accessibleName: qsTr("Close")
                onClicked: root.closeRequested()
            }
        }
    }

    // --- Second row: transport, seek, volume --------------------------------------------------
    Item {
        id: bottom
        anchors {
            top: top.bottom
            topMargin: 4
            left: top.left
            right: top.right
        }
        height: 28

        Row {
            id: transport
            anchors.verticalCenter: parent.verticalCenter

            IconButton {
                implicitWidth: 28
                implicitHeight: 28
                iconSize: 16
                iconName: "skip-back"
                accessibleName: qsTr("Previous")
                shortcutText: root.actions.previous.shortcutText
                enabled: root.hasTracks
                onClicked: PlayerController.previous()
            }
            IconButton {
                implicitWidth: 28
                implicitHeight: 28
                iconSize: 16
                iconName: "play"
                accessibleName: qsTr("Play")
                shortcutText: root.actions.play.shortcutText
                enabled: root.hasTracks
                active: PlayerController.state === PlayerController.Playing
                onClicked: PlayerController.play()
            }
            IconButton {
                implicitWidth: 28
                implicitHeight: 28
                iconSize: 16
                iconName: "pause"
                accessibleName: qsTr("Pause")
                shortcutText: root.actions.pause.shortcutText
                enabled: PlayerController.hasMedia
                active: PlayerController.state === PlayerController.Paused
                onClicked: PlayerController.togglePlayPause()
            }
            IconButton {
                implicitWidth: 28
                implicitHeight: 28
                iconSize: 14
                iconName: "square"
                accessibleName: qsTr("Stop")
                shortcutText: root.actions.stop.shortcutText
                enabled: PlayerController.hasMedia
                onClicked: PlayerController.stop()
            }
            IconButton {
                implicitWidth: 28
                implicitHeight: 28
                iconSize: 16
                iconName: "skip-forward"
                accessibleName: qsTr("Next")
                shortcutText: root.actions.next.shortcutText
                enabled: PlayerController.hasNext
                onClicked: PlayerController.next()
            }
        }

        PulseSlider {
            id: seekBar
            anchors {
                left: transport.right
                leftMargin: 10
                right: volume.left
                rightMargin: 14
                verticalCenter: parent.verticalCenter
            }
            height: 20
            enabled: PlayerController.hasMedia && PlayerController.duration > 0
            from: 0
            to: Math.max(PlayerController.duration, 0.001)
            value: PlayerController.position
            stepSize: 5
            pageSize: 30
            accessibleName: qsTr("Position")
            valueText: DisplayFormat.clock(shownValue, PlayerController.duration, false) + " / "
                + DisplayFormat.clock(PlayerController.duration, PlayerController.duration, false)
            onCommitted: v => PlayerController.seek(v)
        }

        PulseSlider {
            id: volume
            width: 76
            height: 20
            anchors {
                right: parent.right
                verticalCenter: parent.verticalCenter
            }
            value: PlayerController.volume
            stepSize: 0.05
            wheelStep: 0.05
            accessibleName: qsTr("Volume")
            valueText: PlayerController.muted ? qsTr("Mute") : Math.round(PlayerController.volume * 100) + "%"
            onMoved: v => PlayerController.volume = v
        }
    }
}

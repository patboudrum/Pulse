import QtQuick
import QtQuick.Window
import Pulse.Settings
import Pulse.Ui

// The main player module, four rows ("zones"):
//
//   ┌ display ─────────────────────────────────────────────┐
//   │ clock         title / kbps · kHz · stereo            │
//   │               spectrum / oscilloscope (click: next)   │
//   └──────────────────────────────────────────────────────┘
//    ───────●────────────────────────────  seek bar
//    Vol ─────────●───── 80%      Bal ───●─── C
//    ⏮ ▶ ⏸ ⏹ ⏭  ⏏                                   🔀 🔁
//
// Volume and balance have a row of their own: next to the transport buttons they would not fit in the
// narrowest window.
//
// The skin arranges them (ADR-0034, `Theme.player…`): which rows, in which order (`display` and `controls`
// always, `seek` and `levels` if the skin keeps them), the side of the clock, the height of the display,
// volume and balance on one row or two, the buttons on one row or two, and the margin. The default is
// the arrangement drawn above. The rows are placed by `zoneY()`, from the heights they have.
Item {
    id: root

    // The commands (for the shortcut hints of the tooltips).
    required property PlayerActions actions

    // The user wants to pick files (the eject button); Main.qml owns the file dialog.
    signal openRequested

    // The skin's arrangement.
    readonly property int margin: Theme.playerMargin
    readonly property var zones: Theme.playerZones
    readonly property bool clockRight: Theme.playerClock === "right"
    readonly property bool levelsStacked: Theme.playerVolumeBalance === "stacked"
    readonly property bool buttonsStacked: Theme.playerButtons === "stacked"
    readonly property int rowHeight: 22
    readonly property bool hasTracks: PlayerController.hasMedia || PlayerController.queueLength > 0

    // "Artist – Title", or just the title; a muted hint while nothing is loaded.
    readonly property string titleText: {
        if (!PlayerController.hasMedia)
            return qsTr("No track loaded")
        return PlayerController.artist !== "" ? PlayerController.artist + " – " + PlayerController.title
                                              : PlayerController.title
    }
    readonly property bool infoIsWarning: PlayerController.errorString !== "" || (!PlayerController.hasMedia && PlayerController.outputFallback)
    // "320 kbps · 44.1 kHz · Stereo": whatever the file's properties tell, in that order.
    readonly property string infoText: {
        // A playback error, or the saved output being missing, has no other place on screen.
        if (PlayerController.errorString !== "")
            return PlayerController.errorString
        if (!PlayerController.hasMedia)
            return PlayerController.outputFallback ? qsTr("The saved audio output was not found: using the system default.") : ""
        const parts = []
        if (PlayerController.bitrate > 0)
            parts.push(qsTr("%1 kbps").arg(PlayerController.bitrate))
        if (PlayerController.sampleRate > 0)
            parts.push(qsTr("%1 kHz").arg(DisplayFormat.kilohertz(PlayerController.sampleRate)))
        if (PlayerController.channels === 1)
            parts.push(qsTr("Mono"))
        else if (PlayerController.channels === 2)
            parts.push(qsTr("Stereo"))
        else if (PlayerController.channels > 2)
            parts.push(qsTr("%1 channels").arg(PlayerController.channels))
        return parts.join("  ·  ")
    }

    // "80%" for the volume knob, "Mute" while silenced.
    readonly property string volumeText: PlayerController.muted ? qsTr("Mute")
        : Math.round(PlayerController.volume * 100) + "%"
    // "C" when centred, otherwise the side and how far: "L 25" / "R 25".
    readonly property string balanceText: {
        const percent = Math.round(Math.abs(PlayerController.balance) * 100)
        if (percent === 0)
            return qsTr("C")
        return (PlayerController.balance < 0 ? qsTr("L %1") : qsTr("R %1")).arg(percent)
    }

    // The analysis only runs while the display shows it and the window can be seen (not in the mini-player).
    readonly property bool windowShown: root.visible && Window.window !== null && Window.window.visible
        && Window.window.visibility !== Window.Minimized
    readonly property string visualizationName: Settings.visualization === SpectrumView.Bars ? qsTr("Spectrum")
        : (Settings.visualization === SpectrumView.Scope ? qsTr("Oscilloscope") : qsTr("Off"))

    Binding {
        target: Spectrum
        property: "enabled"
        value: root.windowShown && Settings.visualization !== SpectrumView.Off
    }

    function zoneShown(id) {
        return zones.indexOf(id) >= 0
    }

    function zoneHeight(id) {
        switch (id) {
        case "display": return display.height
        case "seek": return seekZone.height
        case "levels": return levels.height
        case "controls": return controls.height
        }
        return 0
    }

    // The top of the row `id`, or the bottom of the last row if `id` is not shown. A row is 6 px from
    // the display and 2 px from any other.
    function zoneY(id) {
        let y = margin
        let previous = ""
        for (let i = 0; i < zones.length; ++i) {
            const zone = zones[i]
            if (previous !== "")
                y += (previous === "display" || zone === "display") ? 6 : 2
            if (zone === id)
                return y
            y += zoneHeight(zone)
            previous = zone
        }
        return y
    }

    // The bottom edge is two thirds of the margin (12 → 8).
    implicitHeight: zoneY("") + Math.round(margin * 2 / 3)

    // The least width at which the transport and the buttons of the module row do not overlap (the window's minimum
    // follows it, `Main.qml`): side by side, or one above the other when the skin stacks them.
    readonly property int minimumWidth: 2 * margin + 8
        + (buttonsStacked ? Math.max(transport.implicitWidth, modes.implicitWidth) : transport.implicitWidth + modes.implicitWidth)

    // How much taller than with the default arrangement: the window follows (Main.qml).
    readonly property int layoutExtra: implicitHeight - (12 + 100 + 6 + 20 + 2 + 22 + 2 + transport.implicitHeight + 8)

    // Display area: the "screen" of the player.
    Rectangle {
        id: display
        x: root.margin
        y: root.zoneY("display")
        width: root.width - 2 * root.margin
        height: Theme.playerDisplayHeight
        radius: Theme.cornerRadius - 4
        color: Theme.insetTint
        border.width: 1
        border.color: Theme.border

        // The clock, then a divider, then the title and info with the spectrum: clock on the left, text on the
        // right; or the other way round (`Theme.playerClock`). Placed with x / width rather than with
        // anchors: an anchor taken away (left → right) leaves the item stretched at the width it had.
        readonly property real textLeft: root.clockRight ? 12 : divider.x + divider.width + 12
        readonly property real textRight: root.clockRight ? divider.x - 12 : width - 12

        DigitalClock {
            id: clock
            // While the seek bar is being dragged the clock shows where it would land.
            position: seekBar.dragging ? seekBar.dragValue : PlayerController.position
            x: root.clockRight ? parent.width - width - 8 : 8
            anchors.verticalCenter: parent.verticalCenter
        }

        Rectangle {
            id: divider
            x: root.clockRight ? clock.x - 8 - width : clock.x + clock.width + 8
            anchors {
                top: parent.top
                topMargin: 12
                bottom: parent.bottom
                bottomMargin: 12
            }
            width: 1
            color: Theme.border
        }

        Column {
            id: trackText
            x: display.textLeft
            width: display.textRight - display.textLeft
            anchors {
                top: parent.top
                topMargin: 10
            }
            spacing: 3

            MarqueeText {
                width: parent.width
                text: root.titleText
                color: PlayerController.hasMedia ? Theme.text : Theme.textMuted
                fontFamily: Theme.fontFamily
                pixelSize: 14
                weight: Font.DemiBold
                running: PlayerController.state === PlayerController.Playing
            }
            Text {
                width: parent.width
                text: root.infoText
                color: root.infoIsWarning ? Theme.accent : Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: 11
                elide: Text.ElideRight
            }
        }

        // Spectrum or oscilloscope, in the space under the title and info. A click (or Enter / Space)
        // goes to the next mode: spectrum → oscilloscope → off; the choice is remembered.
        Item {
            id: visualization
            x: display.textLeft
            width: display.textRight - display.textLeft
            anchors {
                top: trackText.bottom
                topMargin: 8
                bottom: parent.bottom
                bottomMargin: 10
            }
            activeFocusOnTab: true

            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Visualization")
            Accessible.description: root.visualizationName
            Accessible.onPressAction: visualization.next()

            Keys.onReturnPressed: visualization.next()
            Keys.onSpacePressed: visualization.next()

            function next() {
                Settings.visualization = (Settings.visualization + 1) % 3
            }

            SpectrumView {
                anchors.fill: parent
                mode: Settings.visualization
                source: Spectrum
                startColor: Theme.spectrumStart
                endColor: Theme.spectrumEnd
                peakColor: Qt.rgba(Theme.text.r, Theme.text.g, Theme.text.b, 0.8)
            }

            Text {
                anchors.centerIn: parent
                visible: Settings.visualization === SpectrumView.Off
                text: qsTr("Visualization off")
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: 11
            }

            Rectangle {
                anchors.fill: parent
                anchors.margins: -3
                radius: 4
                color: "transparent"
                border.width: visualization.activeFocus ? 2 : 0
                border.color: Theme.focusRing
            }

            HoverHandler {
                cursorShape: Qt.PointingHandCursor
            }
            TapHandler {
                acceptedButtons: Qt.LeftButton
                onTapped: visualization.next()
            }
        }
    }

    // Seek bar: the whole track, from 0 to the duration. The seek happens when the handle is released
    // (or on a key press); while dragging, the clock previews the target.
    Item {
        id: seekZone
        visible: root.zoneShown("seek")
        x: display.x
        y: root.zoneY("seek")
        width: display.width
        height: 20

        PulseSlider {
            id: seekBar
            anchors.fill: parent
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
    }

    // Volume (left, takes the room) and balance (right).
    Item {
        id: levels
        visible: root.zoneShown("levels")
        x: display.x
        y: root.zoneY("levels")
        width: display.width
        height: root.levelsStacked ? 2 * root.rowHeight : root.rowHeight

        // One row: volume takes the room, balance has 164 px on the right. Stacked: volume, then balance,
        // each across the whole width (their sliders line up).
        Item {
            id: volumeBlock
            width: root.levelsStacked ? parent.width : parent.width - balanceBlock.width - 16
            height: root.rowHeight

            Text {
                id: volumeLabel
                width: 28
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Vol")
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: 11
            }
            PulseSlider {
                anchors {
                    left: volumeLabel.right
                    right: volumeValue.left
                    rightMargin: 4
                    verticalCenter: parent.verticalCenter
                }
                value: PlayerController.volume
                stepSize: 0.05
                wheelStep: 0.05
                accessibleName: qsTr("Volume")
                valueText: root.volumeText
                onMoved: v => PlayerController.volume = v
            }
            Text {
                id: volumeValue
                width: 34
                anchors {
                    right: parent.right
                    verticalCenter: parent.verticalCenter
                }
                horizontalAlignment: Text.AlignRight
                text: root.volumeText
                color: Theme.textMuted
                font.family: Theme.fontFamilyDigital
                font.pixelSize: 11
            }
        }

        Item {
            id: balanceBlock
            width: root.levelsStacked ? parent.width : 164
            height: root.rowHeight
            x: parent.width - width
            y: root.levelsStacked ? root.rowHeight : 0

            Text {
                id: balanceLabel
                width: 28
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Bal")
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: 11
            }
            PulseSlider {
                anchors {
                    left: balanceLabel.right
                    right: balanceValue.left
                    rightMargin: 4
                    verticalCenter: parent.verticalCenter
                }
                from: -1
                to: 1
                value: PlayerController.balance
                stepSize: 0.05
                pageSize: 0.25
                wheelStep: 0.05
                resetValue: 0
                snapTo: 0
                fillFromCenter: true
                accessibleName: qsTr("Balance")
                valueText: root.balanceText
                onMoved: v => PlayerController.balance = v
            }
            Text {
                id: balanceValue
                width: 34
                anchors {
                    right: parent.right
                    verticalCenter: parent.verticalCenter
                }
                horizontalAlignment: Text.AlignRight
                text: root.balanceText
                color: Theme.textMuted
                font.family: Theme.fontFamilyDigital
                font.pixelSize: 11
            }
        }
    }

    Item {
        id: controls
        x: display.x
        y: root.zoneY("controls")
        width: display.width
        height: root.buttonsStacked ? 2 * transport.implicitHeight + 2 : transport.implicitHeight

        // Transport: previous · play · pause · stop · next, then eject. (Split: left of the row; stacked:
        // centred on the first row.)
        Row {
            id: transport
            spacing: 2
            x: root.buttonsStacked ? Math.round((parent.width - width) / 2) : 0

            IconButton {
                iconName: "skip-back"
                accessibleName: qsTr("Previous")
                shortcutText: root.actions.previous.shortcutText
                enabled: root.hasTracks
                onClicked: PlayerController.previous()
            }
            IconButton {
                iconName: "play"
                accessibleName: qsTr("Play")
                shortcutText: root.actions.play.shortcutText
                enabled: root.hasTracks
                active: PlayerController.state === PlayerController.Playing
                onClicked: PlayerController.play()
            }
            IconButton {
                iconName: "pause"
                accessibleName: qsTr("Pause")
                shortcutText: root.actions.pause.shortcutText
                enabled: PlayerController.hasMedia
                active: PlayerController.state === PlayerController.Paused
                // Like Winamp's: pauses, and resumes when pressed again.
                onClicked: PlayerController.togglePlayPause()
            }
            IconButton {
                iconName: "square"
                iconSize: 15
                accessibleName: qsTr("Stop")
                shortcutText: root.actions.stop.shortcutText
                enabled: PlayerController.hasMedia
                onClicked: PlayerController.stop()
            }
            IconButton {
                iconName: "skip-forward"
                accessibleName: qsTr("Next")
                shortcutText: root.actions.next.shortcutText
                enabled: PlayerController.hasNext
                onClicked: PlayerController.next()
            }
            // A thin gap sets "open files" apart from the playback buttons.
            Item {
                width: 8
                height: 1
            }
            IconButton {
                iconName: "eject"
                accessibleName: qsTr("Open files…")
                shortcutText: root.actions.open.shortcutText
                onClicked: root.openRequested()
            }
        }

        // Queue modes. TODO(phase 5.3): persist them with the playlist.
        Row {
            id: modes
            spacing: 2
            x: root.buttonsStacked ? Math.round((parent.width - width) / 2) : parent.width - width
            y: root.buttonsStacked ? transport.implicitHeight + 2 : 0

            // Show / hide the playlist, the equaliser, the library, the album art and the lyrics (the header strip of each has the same close button).
            IconButton {
                iconName: "list-music"
                accessibleName: qsTr("Playlist")
                shortcutText: root.actions.playlist.shortcutText
                checkable: true
                active: Settings.playlistVisible
                onClicked: Settings.playlistVisible = !Settings.playlistVisible
            }
            IconButton {
                iconName: "sliders-vertical"
                accessibleName: qsTr("Equalizer")
                shortcutText: root.actions.equalizer.shortcutText
                checkable: true
                active: Settings.equalizerVisible
                onClicked: Settings.equalizerVisible = !Settings.equalizerVisible
            }

            IconButton {
                iconName: "library"
                accessibleName: qsTr("Library")
                shortcutText: root.actions.library.shortcutText
                checkable: true
                active: Settings.libraryVisible
                onClicked: Settings.libraryVisible = !Settings.libraryVisible
            }

            IconButton {
                iconName: "image"
                accessibleName: qsTr("Album art")
                shortcutText: root.actions.albumArt.shortcutText
                checkable: true
                active: Settings.albumArtVisible
                onClicked: Settings.albumArtVisible = !Settings.albumArtVisible
            }

            IconButton {
                iconName: "align-center"
                accessibleName: qsTr("Lyrics")
                shortcutText: root.actions.lyrics.shortcutText
                checkable: true
                active: Settings.lyricsVisible
                onClicked: Settings.lyricsVisible = !Settings.lyricsVisible
            }

            IconButton {
                iconName: "shuffle"
                accessibleName: qsTr("Shuffle")
                shortcutText: root.actions.shuffle.shortcutText
                checkable: true
                active: PlayerController.shuffle
                onClicked: PlayerController.shuffle = !PlayerController.shuffle
            }
            IconButton {
                // Off → all → one, as the repeat mode enum goes.
                iconName: PlayerController.repeat === PlayerController.RepeatOne ? "repeat-1" : "repeat"
                accessibleName: PlayerController.repeat === PlayerController.RepeatAll ? qsTr("Repeat: all")
                    : (PlayerController.repeat === PlayerController.RepeatOne ? qsTr("Repeat: one") : qsTr("Repeat: off"))
                shortcutText: root.actions.repeat.shortcutText
                checkable: true
                active: PlayerController.repeat !== PlayerController.RepeatOff
                onClicked: PlayerController.repeat = (PlayerController.repeat + 1) % 3
            }
        }
    }
}

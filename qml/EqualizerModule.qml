import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Shapes
import Pulse.Ui

// The graphic equaliser: a preamp and ten bands as vertical sliders, with the response curve drawn
// behind them.
//
//   [ON] [AUTO] [Reset] [PRESETS]
//   Preset: Rock                    ← the read-out: what the pointer / focus is on ("1 kHz  +3.5 dB"),
//                                      at rest the preset the gains are at (a line of its own: the
//                                      names are long, and so is "Réinitialiser")
//   +12 │       ╭──╮         ·        ← the curve is laid out like the sliders (see
//     0 ├ ─ ─ ─╯──┴──╰─ ─ ─ ─ ─ ─       EqualizerController.curve) and uses the same dB scale
//   -12 │  ┃  ┃  ┃  ┃  ┃  ┃  ┃  ┃  ┃  ┃  ┃
//        Pre 60 170 310 600 1k 3k 6k 12k 14k 16k
//
// A strip on top (`ModuleHeader`) names the module and rolls it up ("shade") or hides it; shaded, only the
// strip is left. Which of the two is up to the window: `shaded` comes in, `shadeToggled` and
// `closeRequested` go out.
//
// The module owns no state: everything is `EqualizerController`'s, so the keyboard, the mouse and a
// preset list all act on the same values. Sliders keep working while the equaliser is off (the
// gains are kept for when it is switched on again); the picture is dimmed to say so.
//
// PRESETS opens a menu: the built-in presets, then "My presets" (the user's), "Save current as…"
// (a small dialog) and "Delete preset". The names of the built-in presets are translated here
// (`presetNames`); the controller only knows their ids.
Item {
    id: root

    // Reduced to its header strip (set by the owner of the module).
    property bool shaded: false
    // The module is a window of its own: its strip can be dragged any way (see ModuleHeader.free).
    property bool free: false
    signal shadeToggled
    signal closeRequested
    signal moveStarted
    signal moveDelta(real dy)
    signal moveFinished
    signal moveStepped(int dx, int dy, bool alone)

    readonly property int margin: 12
    readonly property real range: EqualizerController.rangeDb
    readonly property bool on: EqualizerController.enabled

    // What the read-out talks about: -2 nothing, -1 the preamp, 0..9 a band. The slider the pointer is
    // over or that has the keyboard focus, or the one being dragged.
    property int inspected: -2

    // Layout (inside the panel).
    readonly property int pad: 10
    readonly property int scaleWidth: 30
    readonly property int preampWidth: 40
    readonly property int gap: 13
    readonly property int sliderTop: 56
    readonly property int sliderHeight: 112
    readonly property real bandsLeft: pad + scaleWidth + preampWidth + gap
    readonly property real columnWidth: Math.max(1, (panel.width - pad - bandsLeft) / 10)
    // Along a slider, the handle's centre runs between these two offsets (PulseSlider: handleSize / 2).
    readonly property real trackTop: 6
    readonly property real trackLength: sliderHeight - 12

    implicitHeight: header.implicitHeight + (shaded ? 0 : panel.height + 8)

    // The popups, for the tests and for whoever needs to open them from outside.
    property alias presetsMenu: presetsMenu
    property alias savePresetDialog: savePresetDialog

    // A popup of the module is open: the window's bare-key shortcuts leave the keyboard to it.
    readonly property bool popupOpen: presetsMenu.opened || savePresetDialog.opened

    // Display names of the built-in presets, by id (EqualizerController.builtInPresets).
    readonly property var presetNames: ({
        "flat": qsTr("Flat"),
        "rock": qsTr("Rock"),
        "pop": qsTr("Pop"),
        "jazz": qsTr("Jazz"),
        "classical": qsTr("Classical"),
        "dance": qsTr("Dance"),
        "hiphop": qsTr("Hip-Hop"),
        "acoustic": qsTr("Acoustic"),
        "bass": qsTr("Bass boost"),
        "treble": qsTr("Treble boost"),
        "vocal": qsTr("Vocal"),
        "loudness": qsTr("Loudness")
    })
    // The preset the gains are at, as shown; "" for a custom curve.
    readonly property string currentPresetName: {
        if (EqualizerController.currentUserPreset !== "")
            return EqualizerController.currentUserPreset
        const id = EqualizerController.currentBuiltInPreset
        return id !== "" ? (presetNames[id] || id) : ""
    }

    // "+3.5 dB", "-2.0 dB", "0.0 dB" (a real minus sign; a dot as the decimal separator in every language).
    function formatDb(value) {
        const r = Math.round(value * 10) / 10
        return (r > 0 ? "+" : (r < 0 ? "−" : "")) + Math.abs(r).toFixed(1) + " dB"
    }
    // "600 Hz", "1 kHz", "12 kHz".
    function formatHz(hz) {
        return hz >= 1000 ? qsTr("%1 kHz").arg(hz / 1000) : qsTr("%1 Hz").arg(hz)
    }
    // Under the sliders: "60", "170", "1k", "12k".
    function shortHz(hz) {
        return hz >= 1000 ? (hz / 1000) + "k" : String(hz)
    }
    // Vertical position, inside the sliders' area, of a gain in dB.
    function yOf(db) {
        const clamped = Math.max(-range, Math.min(range, db))
        return trackTop + (1 - (clamped + range) / (2 * range)) * trackLength
    }

    readonly property string readout: {
        if (inspected === -1)
            return qsTr("Preamp  %1").arg(formatDb(EqualizerController.preamp))
        if (inspected >= 0 && inspected < 10)
            return formatHz(EqualizerController.frequencies[inspected]) + "  " + formatDb(EqualizerController.bands[inspected])
        // At rest: the preset. With AUTO the preamp slider cannot be pointed at (it is disabled), so
        // say what it is doing too.
        const preset = currentPresetName !== "" ? currentPresetName : qsTr("Custom")
        const text = qsTr("Preset: %1").arg(preset)
        if (EqualizerController.autoPreamp)
            return text + "  ·  " + qsTr("Auto %1").arg(formatDb(EqualizerController.effectivePreamp))
        return text
    }

    // The response as polyline points. Sample k sits at column position k / step - 0.5 (see
    // EqualizerController.curve), i.e. at x = k / step columns from the left edge of the bands.
    readonly property var curvePoints: {
        const samples = EqualizerController.curve
        const step = EqualizerController.curveSamplesPerBand
        const points = []
        for (let k = 0; k < samples.length; ++k)
            points.push(Qt.point((k / step) * columnWidth, yOf(samples[k])))
        return points
    }
    // The same, closed along the 0 dB line: the area between the curve and "flat".
    readonly property var areaPoints: {
        const points = curvePoints.slice()
        if (points.length > 0) {
            points.push(Qt.point(points[points.length - 1].x, yOf(0)))
            points.push(Qt.point(points[0].x, yOf(0)))
        }
        return points
    }

    ModuleHeader {
        id: header
        anchors {
            top: parent.top
            left: parent.left
            right: parent.right
        }
        title: qsTr("Equalizer")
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
    property alias header: header

    Rectangle {
        id: panel
        visible: !root.shaded
        anchors {
            top: header.bottom
            left: parent.left
            leftMargin: root.margin
            right: parent.right
            rightMargin: root.margin
        }
        height: root.sliderTop + root.sliderHeight + 2 + 14 + 8
        radius: Theme.cornerRadius - 4
        color: Theme.insetTint
        border.width: 1
        border.color: Theme.border

        // --- header ---------------------------------------------------------------------------
        Row {
            id: switches
            x: root.pad
            y: 8
            spacing: 6

            PulseTextButton {
                text: qsTr("ON")
                accessibleName: qsTr("Equalizer on")
                toolTip: qsTr("Switch the equalizer on or off")
                checkable: true
                checked: EqualizerController.enabled
                onClicked: EqualizerController.enabled = !EqualizerController.enabled
            }
            PulseTextButton {
                text: qsTr("AUTO")
                accessibleName: qsTr("Automatic preamp")
                toolTip: qsTr("Lower the preamp by the loudest boost, so that raised bands cannot make the sound clip")
                checkable: true
                checked: EqualizerController.autoPreamp
                onClicked: EqualizerController.autoPreamp = !EqualizerController.autoPreamp
            }
            PulseTextButton {
                text: qsTr("Reset")
                accessibleName: qsTr("Reset the equalizer")
                toolTip: qsTr("Set the preamp and every band back to 0 dB")
                onClicked: EqualizerController.reset()
            }
            PulseTextButton {
                id: presetsButton
                text: qsTr("PRESETS")
                accessibleName: qsTr("Equalizer presets")
                toolTip: qsTr("Choose a preset, or save the current settings as your own")
                checkable: true
                checked: presetsMenu.opened
                onClicked: {
                    if (presetsMenu.opened)
                        presetsMenu.close()
                    else
                        presetsMenu.popup(presetsButton, 0, presetsButton.height + 2)
                }
            }
        }

        Text {
            x: root.pad
            y: switches.y + switches.height + 6
            width: parent.width - 2 * root.pad
            elide: Text.ElideRight
            text: root.readout
            color: root.inspected === -2 ? Theme.textMuted : Theme.text
            font.family: root.inspected === -2 ? Theme.fontFamily : Theme.fontFamilyDigital
            font.pixelSize: 11
        }

        // --- the sliders' area ----------------------------------------------------------------
        Item {
            id: area
            y: root.sliderTop
            width: parent.width
            height: root.sliderHeight
            opacity: root.on ? 1 : 0.55

            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.animationMs
                }
            }

            // dB scale.
            Repeater {
                model: [root.range, 0, -root.range]

                Text {
                    required property real modelData
                    x: root.pad
                    width: root.scaleWidth - 6
                    y: root.yOf(modelData) - height / 2
                    horizontalAlignment: Text.AlignRight
                    text: modelData > 0 ? "+" + modelData : (modelData < 0 ? "−" + Math.abs(modelData) : "0")
                    color: Theme.textMuted
                    font.family: Theme.fontFamilyDigital
                    font.pixelSize: 9
                }
            }

            // Where 0 dB is, across the bands.
            Rectangle {
                x: root.bandsLeft
                y: root.yOf(0)
                width: 10 * root.columnWidth
                height: 1
                color: Qt.alpha(Theme.text, 0.2)
            }
            // Between the preamp and the bands.
            Rectangle {
                x: root.bandsLeft - root.gap / 2
                y: root.trackTop
                width: 1
                height: root.trackLength
                color: Theme.border
            }

            // The response curve, under the handles.
            Shape {
                x: root.bandsLeft
                width: 10 * root.columnWidth
                height: root.sliderHeight
                preferredRendererType: Shape.CurveRenderer
                visible: root.columnWidth > 4

                ShapePath {
                    strokeWidth: -1
                    fillColor: Qt.alpha(Theme.accent, root.on ? 0.2 : 0.1)
                    PathPolyline {
                        path: root.areaPoints
                    }
                }
                ShapePath {
                    strokeWidth: 2
                    strokeColor: root.on ? Theme.accent : Theme.textMuted
                    fillColor: "transparent"
                    capStyle: ShapePath.RoundCap
                    joinStyle: ShapePath.RoundJoin
                    PathPolyline {
                        path: root.curvePoints
                    }
                }
            }

            // Preamp.
            PulseSlider {
                id: preampSlider
                x: root.pad + root.scaleWidth + (root.preampWidth - width) / 2
                width: 24
                height: root.sliderHeight
                vertical: true
                from: -root.range
                to: root.range
                // With AUTO the preamp is computed: it moves by itself and cannot be dragged.
                value: EqualizerController.effectivePreamp
                enabled: !EqualizerController.autoPreamp
                stepSize: 0.5
                pageSize: 3
                wheelStep: 0.5
                resetValue: 0
                snapTo: 0
                fillFromCenter: true
                accessibleName: qsTr("Preamp")
                valueText: root.formatDb(EqualizerController.effectivePreamp)
                onMoved: v => EqualizerController.preamp = v

                readonly property bool looked: hovered || activeFocus || dragging
                onLookedChanged: {
                    if (looked)
                        root.inspected = -1
                    else if (root.inspected === -1)
                        root.inspected = -2
                }
            }

            // The ten bands.
            Repeater {
                model: 10

                PulseSlider {
                    id: bandSlider
                    required property int index
                    readonly property real centreHz: EqualizerController.frequencies[index]
                    x: root.bandsLeft + (index + 0.5) * root.columnWidth - width / 2
                    width: Math.min(24, root.columnWidth)
                    height: root.sliderHeight
                    vertical: true
                    from: -root.range
                    to: root.range
                    value: EqualizerController.bands[index]
                    stepSize: 0.5
                    pageSize: 3
                    wheelStep: 0.5
                    resetValue: 0
                    snapTo: 0
                    fillFromCenter: true
                    accessibleName: qsTr("%1 band").arg(root.formatHz(centreHz))
                    valueText: root.formatDb(EqualizerController.bands[index])
                    onMoved: v => EqualizerController.setBand(index, v)

                    readonly property bool looked: hovered || activeFocus || dragging
                    onLookedChanged: {
                        if (looked)
                            root.inspected = index
                        else if (root.inspected === index)
                            root.inspected = -2
                    }
                }
            }
        }

        // --- labels ---------------------------------------------------------------------------
        Text {
            x: root.pad + root.scaleWidth
            width: root.preampWidth
            y: root.sliderTop + root.sliderHeight + 2
            horizontalAlignment: Text.AlignHCenter
            text: qsTr("Pre")
            color: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: 10
        }
        Repeater {
            model: 10

            Text {
                required property int index
                x: root.bandsLeft + index * root.columnWidth
                width: root.columnWidth
                y: root.sliderTop + root.sliderHeight + 2
                horizontalAlignment: Text.AlignHCenter
                text: root.shortHz(EqualizerController.frequencies[index])
                color: root.inspected === index ? Theme.text : Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: 10
            }
        }
    }

    // --- presets --------------------------------------------------------------------------------
    PulseMenu {
        id: presetsMenu

        Instantiator {
            model: EqualizerController.builtInPresets
            delegate: PulseMenuItem {
                required property string modelData
                text: root.presetNames[modelData] || modelData
                marked: EqualizerController.currentBuiltInPreset === modelData
                onTriggered: EqualizerController.applyBuiltInPreset(modelData)
            }
            onObjectAdded: (index, object) => presetsMenu.insertItem(index, object)
            onObjectRemoved: (index, object) => presetsMenu.removeItem(object)
        }

        PulseMenuSeparator {}

        PulseMenu {
            id: userMenu
            title: qsTr("My presets")
            enabled: EqualizerController.userPresets.length > 0

            Instantiator {
                model: EqualizerController.userPresets
                delegate: PulseMenuItem {
                    required property string modelData
                    text: modelData
                    marked: EqualizerController.currentUserPreset === modelData
                    onTriggered: EqualizerController.applyUserPreset(modelData)
                }
                onObjectAdded: (index, object) => userMenu.insertItem(index, object)
                onObjectRemoved: (index, object) => userMenu.removeItem(object)
            }
        }
        PulseMenuItem {
            text: qsTr("Save current as…")
            onTriggered: savePresetDialog.openForCurrent()
        }
        PulseMenu {
            id: deleteMenu
            title: qsTr("Delete preset")
            enabled: EqualizerController.userPresets.length > 0

            Instantiator {
                model: EqualizerController.userPresets
                delegate: PulseMenuItem {
                    required property string modelData
                    text: modelData
                    onTriggered: EqualizerController.deleteUserPreset(modelData)
                }
                onObjectAdded: (index, object) => deleteMenu.insertItem(index, object)
                onObjectRemoved: (index, object) => deleteMenu.removeItem(object)
            }
        }
    }

    PulseDialog {
        id: savePresetDialog
        title: qsTr("Save preset")

        readonly property string typedName: nameField.text
        readonly property int status: EqualizerController.checkPresetName(typedName)
        property alias nameField: nameField
        // The last attempt could not be written; cleared by the next keystroke.
        property bool saveFailed: false
        onTypedNameChanged: saveFailed = false
        readonly property bool canSave: status === EqualizerController.Added || status === EqualizerController.Replaced

        function openForCurrent() {
            // Proposes the user preset being edited, so that saving again updates it.
            nameField.text = EqualizerController.currentUserPreset
            saveFailed = false
            open()
        }
        function save() {
            if (!canSave)
                return
            const result = EqualizerController.saveUserPreset(typedName)
            if (result === EqualizerController.Added || result === EqualizerController.Replaced)
                close()
            // Otherwise the dialog stays open and says why (the file could not be written).
            saveFailed = true
        }
        onOpened: {
            nameField.forceActiveFocus()
            nameField.selectAll()
        }

        Text {
            width: parent.width
            text: qsTr("Name of the preset (the preamp and the ten bands are saved):")
            color: Theme.text
            wrapMode: Text.WordWrap
            font.family: Theme.fontFamily
            font.pixelSize: 12
        }
        TextField {
            id: nameField
            width: parent.width
            height: 32
            maximumLength: EqualizerController.maxPresetNameLength
            color: Theme.text
            selectionColor: Theme.accent
            selectedTextColor: Theme.text
            placeholderText: qsTr("My preset")
            placeholderTextColor: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: 13
            leftPadding: 10
            rightPadding: 10
            Accessible.name: qsTr("Preset name")
            onAccepted: savePresetDialog.save()
            background: Rectangle {
                radius: 6
                color: Theme.insetTint
                border.width: nameField.activeFocus ? 2 : 1
                border.color: nameField.activeFocus ? Theme.focusRing : Theme.border
            }
        }
        Text {
            width: parent.width
            height: implicitHeight
            visible: text !== ""
            wrapMode: Text.WordWrap
            color: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: 11
            text: {
                if (savePresetDialog.saveFailed)
                    return qsTr("The preset could not be saved.")
                switch (savePresetDialog.status) {
                case EqualizerController.Replaced:
                    return qsTr("A preset with this name exists: it will be replaced.")
                case EqualizerController.TooMany:
                    return qsTr("Too many presets: delete one first.")
                default:
                    return ""
                }
            }
        }
        Item {
            width: parent.width
            height: 32

            Row {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                spacing: 8

                PulseTextButton {
                    text: qsTr("Cancel")
                    onClicked: savePresetDialog.close()
                }
                PulseTextButton {
                    text: qsTr("Save")
                    accessibleName: qsTr("Save preset")
                    enabled: savePresetDialog.canSave
                    checkable: true
                    checked: savePresetDialog.canSave
                    onClicked: savePresetDialog.save()
                }
            }
        }
    }
}

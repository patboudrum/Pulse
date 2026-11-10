// The equaliser module, run by qmltestrunner against stand-ins for the C++ singletons: what the sliders and
// buttons *ask* of the controller is logged and checked, and so is the maths of the curve drawing.
import QtQuick
import QtTest
import Pulse.Ui

TestCase {
    id: tc
    name: "EqualizerModule"; when: windowShown; width: 520; height: 240; visible: true

    EqualizerModule {
        id: eq
        x: 0; y: 0; width: 520
    }

    function init() {
        EqualizerController.calls = []
        EqualizerController.enabled = false
        EqualizerController.autoPreamp = false
        EqualizerController.preamp = 0
        EqualizerController.bands = [0, 0, 0, 0, 0, 0, 0, 0, 0, 0]
        EqualizerController.userPresets = []
        EqualizerController.currentBuiltInPreset = "flat"
        EqualizerController.currentUserPreset = ""
        EqualizerController.failSaving = false
        eq.presetsMenu.close()
        eq.savePresetDialog.close()
        // Pointer and focus off every slider (a slider looked at from a previous test would keep the read-out).
        mouseMove(tc, 519, 239)
        eq.forceActiveFocus()
        eq.inspected = -2
    }

    // The slider of band `i` / the preamp, found by its accessible name.
    function findSliders(item, out) {
        for (let i = 0; i < item.children.length; ++i) {
            const child = item.children[i]
            if (child.vertical !== undefined && child.accessibleName !== undefined)
                out.push(child)
            findSliders(child, out)
        }
        return out
    }
    function sliderNamed(name) {
        const all = findSliders(eq, [])
        for (const s of all)
            if (s.accessibleName === name)
                return s
        return null
    }
    function findButtons(item, out) {
        for (let i = 0; i < item.children.length; ++i) {
            const child = item.children[i]
            if (child.checkable !== undefined && child.toolTip !== undefined)
                out.push(child)
            findButtons(child, out)
        }
        return out
    }
    function buttonWithText(text) {
        for (const b of findButtons(eq, []))
            if (b.text === text)
                return b
        return null
    }

    function test_hasElevenSliders() {
        const sliders = findSliders(eq, [])
        compare(sliders.length, 11)
        verify(sliderNamed("Preamp"))
        verify(sliderNamed("60 Hz band"))
        verify(sliderNamed("1 kHz band"))
        verify(sliderNamed("16 kHz band"))
    }
    function test_formatting() {
        compare(eq.formatDb(3.5), "+3.5 dB")
        compare(eq.formatDb(-2), "\u22122.0 dB")
        compare(eq.formatDb(0), "0.0 dB")
        compare(eq.formatDb(-0.04), "0.0 dB")     // rounds to flat: no sign
        compare(eq.formatHz(600), "600 Hz")
        compare(eq.formatHz(1000), "1 kHz")
        compare(eq.formatHz(12000), "12 kHz")
        compare(eq.shortHz(170), "170")
        compare(eq.shortHz(14000), "14k")
    }
    function test_draggingABandSetsIt() {
        const s = sliderNamed("1 kHz band")
        const top = s.mapToItem(tc, 0, 0)
        // Click at the top of the track: +12 dB.
        mouseClick(tc, top.x + s.width / 2, top.y + 6)
        const call = EqualizerController.calls[EqualizerController.calls.length - 1]
        verify(call.startsWith("band:4:"), call)
        fuzzyCompare(parseFloat(call.split(":")[2]), 12, 0.05)
    }
    function test_wheelAndKeysMoveABandByHalfADb() {
        const s = sliderNamed("600 Hz band")
        s.forceActiveFocus()
        keyClick(Qt.Key_Up)
        compare(EqualizerController.calls[0], "band:3:0.5")
        keyClick(Qt.Key_Down)
        keyClick(Qt.Key_Down)
        compare(EqualizerController.calls[2], "band:3:-0.5")
    }
    function test_doubleClickResetsABand() {
        EqualizerController.bands = [0, 0, 0, 0, 7, 0, 0, 0, 0, 0]
        const s = sliderNamed("1 kHz band")
        const p = s.mapToItem(tc, 0, 0)
        mouseDoubleClickSequence(tc, p.x + s.width / 2, p.y + 20)
        const call = EqualizerController.calls[EqualizerController.calls.length - 1]
        compare(call, "band:4:0")
    }
    function test_preampFollowsAutoAndCannotBeDraggedThen() {
        const pre = sliderNamed("Preamp")
        verify(pre.enabled)
        EqualizerController.preamp = -3
        compare(pre.value, -3)
        EqualizerController.autoPreamp = true
        verify(!pre.enabled)
        compare(pre.value, -4.5)       // shows the computed value
        pre.forceActiveFocus()
        keyClick(Qt.Key_Up)
        compare(EqualizerController.preamp, -3) // untouched
    }
    function test_buttons() {
        const on = buttonWithText("ON")
        verify(on)
        verify(!on.checked)
        mouseClick(on)
        compare(EqualizerController.enabled, true)
        verify(on.checked)
        const auto = buttonWithText("AUTO")
        mouseClick(auto)
        compare(EqualizerController.autoPreamp, true)
        verify(auto.checked)
        mouseClick(auto)
        compare(EqualizerController.autoPreamp, false)
        EqualizerController.bands = [3, 0, 0, 0, 0, 0, 0, 0, 0, 0]
        mouseClick(buttonWithText("Reset"))
        compare(EqualizerController.calls[EqualizerController.calls.length - 1], "reset")
    }
    function test_readoutNamesTheSliderLookedAt() {
        // (A band no earlier test pointed at: the synthetic pointer of the test runner does not always
        // leave the slider it was last on, and a slider already "looked at" raises no change.)
        EqualizerController.bands = [0, 0, 0, 0, 0, 4.5, 0, 0, 0, 0]
        compare(eq.readout, "Preset: Flat")
        const s = sliderNamed("3 kHz band")
        s.forceActiveFocus()
        compare(eq.inspected, 5)
        compare(eq.readout, "3 kHz  +4.5 dB")
        sliderNamed("Preamp").forceActiveFocus()
        compare(eq.inspected, -1)
        compare(eq.readout, "Preamp  0.0 dB")
        // AUTO disables the preamp slider: nothing is looked at any more, and the read-out says what it does.
        EqualizerController.autoPreamp = true
        compare(eq.inspected, -2)
        compare(eq.readout, "Preset: Flat  \u00b7  Auto \u22124.5 dB")
    }
    function test_curveIsLaidOutOnTheSliders() {
        EqualizerController.bands = [12, 0, 0, 0, 0, 0, 0, 0, 0, -12]
        const points = eq.curvePoints
        compare(points.length, 81)
        // First point half a column in; the points then advance by 1/8 of a column.
        fuzzyCompare(points[0].x, 0, 1e-6)
        fuzzyCompare(points[80].x, 10 * eq.columnWidth, 1e-6)
        fuzzyCompare(points[4].x, 0.5 * eq.columnWidth, 1e-6)      // the centre of band 0
        // +12 dB is the top of the track, -12 dB the bottom, 0 dB the middle.
        fuzzyCompare(points[4].y, eq.trackTop, 1e-6)
        fuzzyCompare(points[76].y, eq.trackTop + eq.trackLength, 1e-6)
        fuzzyCompare(points[40].y, eq.trackTop + eq.trackLength / 2, 1e-6)
        // The area closes along the 0 dB line.
        const area = eq.areaPoints
        compare(area.length, 83)
        fuzzyCompare(area[81].y, eq.yOf(0), 1e-6)
        fuzzyCompare(area[82].x, points[0].x, 1e-6)
    }
    function test_curveStaysInsideWhateverTheGain() {
        compare(eq.yOf(99), eq.trackTop)
        compare(eq.yOf(-99), eq.trackTop + eq.trackLength)
    }
    function test_sliderHandlesSitOnTheCurveScale() {
        // A slider's handle and the curve use the same dB scale: same y for the same gain.
        EqualizerController.bands = [0, 0, 0, 0, 6, 0, 0, 0, 0, 0]
        const s = sliderNamed("1 kHz band")
        const area = s.parent
        fuzzyCompare(s.y + s.trackStart + s.handleOffset, eq.yOf(6), 0.01)
    }

    // ---- presets --------------------------------------------------------------------------------
    function menuItemNamed(text) {
        for (let i = 0; i < eq.presetsMenu.count; ++i)
            if (eq.presetsMenu.itemAt(i).text === text)
                return eq.presetsMenu.itemAt(i)
        return null
    }
    function submenuNamed(title) {
        for (let i = 0; i < eq.presetsMenu.count; ++i) {
            const m = eq.presetsMenu.itemAt(i).subMenu
            if (m && m.title === title)
                return m
        }
        return null
    }
    // The dialog sizes itself to its content on the next layout pass: wait for it before clicking in it.
    function openSaveDialog() {
        eq.savePresetDialog.openForCurrent()
        tryVerify(() => eq.savePresetDialog.opened && eq.savePresetDialog.height > 120)
    }
    function buttonIn(root, text) {
        for (const b of findButtonsIn(root, []))
            if (b.text === text)
                return b
        return null
    }
    function findButtonsIn(item, out) {
        for (let i = 0; i < item.children.length; ++i) {
            const child = item.children[i]
            if (child.checkable !== undefined && child.toolTip !== undefined)
                out.push(child)
            findButtonsIn(child, out)
        }
        return out
    }

    function test_readoutNamesThePreset() {
        compare(eq.readout, "Preset: Flat")
        EqualizerController.currentBuiltInPreset = "bass"
        compare(eq.readout, "Preset: Bass boost")
        EqualizerController.currentBuiltInPreset = ""
        compare(eq.readout, "Preset: Custom")
        EqualizerController.currentUserPreset = "My curve"
        compare(eq.readout, "Preset: My curve")
    }
    function test_everyBuiltInPresetHasADisplayName() {
        for (const id of EqualizerController.builtInPresets)
            verify(eq.presetNames[id] !== undefined && eq.presetNames[id] !== "", id)
        compare(Object.keys(eq.presetNames).length, EqualizerController.builtInPresets.length)
    }
    function test_presetsButtonOpensAndClosesTheMenu() {
        const button = buttonWithText("PRESETS")
        verify(button)
        verify(!eq.popupOpen)
        mouseClick(button)
        verify(eq.presetsMenu.opened)
        verify(eq.popupOpen)
        verify(button.checked)
        mouseClick(button)
        tryVerify(() => !eq.presetsMenu.opened)
        verify(!eq.popupOpen)
    }
    function test_menuListsTheBuiltInPresetsAndAppliesOne() {
        eq.presetsMenu.open()
        compare(menuItemNamed("Flat").marked, true)
        compare(menuItemNamed("Rock").marked, false)
        for (const name of ["Flat", "Rock", "Pop", "Jazz", "Classical", "Dance", "Hip-Hop", "Acoustic",
                            "Bass boost", "Treble boost", "Vocal", "Loudness"])
            verify(menuItemNamed(name), name)
        menuItemNamed("Rock").triggered()
        compare(EqualizerController.calls[EqualizerController.calls.length - 1], "builtin:rock")
        verify(EqualizerController.enabled)
        compare(menuItemNamed("Rock").marked, true)
        compare(menuItemNamed("Flat").marked, false)
    }
    function test_userPresetsMenuIsDisabledWithoutPresets() {
        eq.presetsMenu.open()
        verify(!submenuNamed("My presets").enabled)
        verify(!submenuNamed("Delete preset").enabled)
        EqualizerController.userPresets = ["Alpha", "Beta"]
        verify(submenuNamed("My presets").enabled)
        verify(submenuNamed("Delete preset").enabled)
    }
    function test_userPresetsAreListedAppliedAndDeleted() {
        EqualizerController.userPresets = ["Alpha", "Beta"]
        eq.presetsMenu.open()
        const mine = submenuNamed("My presets")
        compare(mine.count, 2)
        compare(mine.itemAt(0).text, "Alpha")
        compare(mine.itemAt(1).text, "Beta")
        mine.itemAt(1).triggered()
        compare(EqualizerController.calls[EqualizerController.calls.length - 1], "user:Beta")
        compare(eq.readout, "Preset: Beta")
        compare(mine.itemAt(1).marked, true)
        compare(mine.itemAt(0).marked, false)

        const del = submenuNamed("Delete preset")
        compare(del.count, 2)
        del.itemAt(0).triggered()
        compare(EqualizerController.calls[EqualizerController.calls.length - 1], "delete:Alpha")
        compare(mine.count, 1) // the lists follow the controller
        compare(mine.itemAt(0).text, "Beta")
    }
    function test_saveDialogProposesTheCurrentUserPresetAndSaves() {
        EqualizerController.userPresets = ["Alpha"]
        EqualizerController.currentBuiltInPreset = ""
        EqualizerController.currentUserPreset = "Alpha"
        eq.presetsMenu.open()
        menuItemNamed("Save current as\u2026").triggered()
        verify(eq.savePresetDialog.opened)
        verify(eq.popupOpen)
        compare(eq.savePresetDialog.nameField.text, "Alpha")
        // Same name: saving replaces, and says so.
        verify(eq.savePresetDialog.canSave)
        compare(eq.savePresetDialog.status, EqualizerController.Replaced)
        eq.savePresetDialog.nameField.text = "Gamma"
        compare(eq.savePresetDialog.status, EqualizerController.Added)
        keyClick(Qt.Key_Return) // Enter in the field saves
        compare(EqualizerController.calls[EqualizerController.calls.length - 1], "save:Gamma")
        tryVerify(() => !eq.savePresetDialog.opened)
        compare(eq.readout, "Preset: Gamma")
        compare(EqualizerController.userPresets.length, 2)
    }
    function test_saveDialogRefusesAnEmptyName() {
        openSaveDialog()
        eq.savePresetDialog.nameField.text = "   "
        verify(!eq.savePresetDialog.canSave)
        const save = buttonIn(eq.savePresetDialog.contentItem, "Save")
        verify(save)
        verify(!save.enabled)
        keyClick(Qt.Key_Return)
        verify(eq.savePresetDialog.opened)         // still open, nothing saved
        compare(EqualizerController.userPresets.length, 0)
        eq.savePresetDialog.nameField.text = "Okay"
        verify(save.enabled)
        const where = save.mapToItem(null, save.width / 2, save.height / 2)
        const dialog = eq.savePresetDialog
        verify(where.y < dialog.y + dialog.height) // the button is inside the dialog
        mouseClick(save)
        compare(EqualizerController.calls[EqualizerController.calls.length - 1], "save:Okay")
        tryVerify(() => !eq.savePresetDialog.opened)
    }
    function test_saveDialogStaysOpenWhenTheFileCannotBeWritten() {
        EqualizerController.failSaving = true
        eq.savePresetDialog.openForCurrent()
        eq.savePresetDialog.nameField.text = "Doomed"
        eq.savePresetDialog.save()
        verify(eq.savePresetDialog.opened)
        verify(eq.savePresetDialog.saveFailed)
        // Typing again clears the complaint.
        eq.savePresetDialog.nameField.text = "Doomed 2"
        verify(!eq.savePresetDialog.saveFailed)
    }
    function test_cancelClosesTheDialogWithoutSaving() {
        openSaveDialog()
        verify(eq.savePresetDialog.opened)
        eq.savePresetDialog.nameField.text = "Nope"
        const cancel = buttonIn(eq.savePresetDialog.contentItem, "Cancel")
        const where = cancel.mapToItem(null, cancel.width / 2, cancel.height / 2)
        // Inside the dialog (a click outside it would close it too, and prove nothing).
        const box = eq.savePresetDialog.contentItem.mapToItem(null, 0, 0)
        verify(where.y < box.y + eq.savePresetDialog.height)
        mouseClick(cancel)
        tryVerify(() => !eq.savePresetDialog.opened)
        compare(EqualizerController.userPresets.length, 0)
    }
    function test_nameFieldIsLimitedToTheControllersLength() {
        compare(eq.savePresetDialog.nameField.maximumLength, 40)
    }
}

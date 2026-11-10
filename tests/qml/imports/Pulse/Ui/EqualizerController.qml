pragma Singleton
import QtQuick
// Stand-in for the C++ EqualizerController: the state the module reads, and what it asks for.
QtObject {
    property bool enabled: false
    property bool autoPreamp: false
    property double preamp: 0
    property double effectivePreamp: autoPreamp ? -4.5 : preamp
    property var bands: [0, 0, 0, 0, 0, 0, 0, 0, 0, 0]
    readonly property var frequencies: [60, 170, 310, 600, 1000, 3000, 6000, 12000, 14000, 16000]
    readonly property double rangeDb: 12
    readonly property int curveSamplesPerBand: 8
    // A curve that follows the bands exactly at the band columns (enough to check the drawing's maths).
    property var curve: {
        const out = []
        for (let k = 0; k <= 80; ++k) {
            const column = Math.max(0, Math.min(9, Math.round(k / 8 - 0.5)))
            out.push(bands[column])
        }
        return out
    }

    // Presets: the same API as the C++ controller, with a few simple rules.
    enum PresetStatus { Added, Replaced, InvalidName, TooMany, WriteFailed }
    readonly property var builtInPresets: ["flat", "rock", "pop", "jazz", "classical", "dance", "hiphop", "acoustic",
                                           "bass", "treble", "vocal", "loudness"]
    property var userPresets: []
    property string currentBuiltInPreset: "flat"
    property string currentUserPreset: ""
    readonly property int maxPresetNameLength: 40
    property bool failSaving: false
    function cleanName(name) { return name.trim().replace(/\s+/g, " ") }
    function applyBuiltInPreset(id) {
        calls = calls.concat(["builtin:" + id])
        currentBuiltInPreset = id
        currentUserPreset = ""
        enabled = true
        return true
    }
    function applyUserPreset(name) {
        calls = calls.concat(["user:" + name])
        currentBuiltInPreset = ""
        currentUserPreset = name
        enabled = true
        return true
    }
    function checkPresetName(name) {
        const clean = cleanName(name)
        if (clean === "")
            return EqualizerController.InvalidName
        return userPresets.some(n => n.toLowerCase() === clean.toLowerCase()) ? EqualizerController.Replaced : EqualizerController.Added
    }
    function saveUserPreset(name) {
        const status = checkPresetName(name)
        if (status === EqualizerController.InvalidName)
            return status
        if (failSaving)
            return EqualizerController.WriteFailed
        const clean = cleanName(name)
        calls = calls.concat(["save:" + clean])
        userPresets = userPresets.filter(n => n.toLowerCase() !== clean.toLowerCase()).concat([clean]).sort()
        currentBuiltInPreset = ""
        currentUserPreset = clean
        return status
    }
    function deleteUserPreset(name) {
        calls = calls.concat(["delete:" + name])
        userPresets = userPresets.filter(n => n !== name)
        if (currentUserPreset === name)
            currentUserPreset = ""
        return true
    }

    property var calls: []
    function setBand(index, db) {
        calls = calls.concat(["band:" + index + ":" + db])
        const next = bands.slice()
        next[index] = db
        bands = next
    }
    function reset() {
        calls = calls.concat(["reset"])
        bands = [0, 0, 0, 0, 0, 0, 0, 0, 0, 0]
        preamp = 0
    }
}

pragma Singleton
import QtQuick
// Stand-in for the C++ `Waveform` singleton: the peaks and the state are whatever a test sets.
QtObject {
    property bool enabled: false
    // "idle", "analysing", "ready", "failed"
    property string state: "idle"
    property var peaks: []
}

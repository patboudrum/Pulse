pragma Singleton
import QtQuick

// Test double of the C++ `Tray`: the state the icon reads, and a log of what it asks for.
QtObject {
    property bool iconWanted: true
    property bool available: false
    property bool windowHidden: false

    property var calls: []
    function log(name) { calls = calls.concat([name]) }
    function toggleWindow() { log("toggle"); windowHidden = !windowHidden }
    function quit() { log("quit") }
}

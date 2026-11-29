import QtQuick

// Test double of the C++ `SystemTray`: the properties and signals `TrayIcon.qml` uses.
QtObject {
    property bool visible: false
    property string tooltip: ""
    property url iconSource
    property var items: []
    property bool available: false
    signal activated
    signal middleClicked
    signal itemTriggered(string id)
}

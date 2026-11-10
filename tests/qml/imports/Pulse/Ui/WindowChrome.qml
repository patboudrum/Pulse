import QtQuick

// Test double of the C++ type: no compositor, it only records what the window asks for.
QtObject {
    property var window: null
    property int cornerRadius: 12
    property bool reduceTransparency: false
    property bool blurActive: false
    property var resizes: []
    function startResize(edges) { resizes.push(edges); return true }
}

pragma Singleton
import QtQuick

// Test double of the C++ singleton: records what the windows ask for.
QtObject {
    property bool moving: false
    property var calls: []
    property bool accept: true

    function add(id, window) { calls.push(["add", id]) }
    function remove(id) { calls.push(["remove", id]) }
    function restore(id, size, position) { calls.push(["restore", id, size.width, size.height, position.x, position.y]) }
    function beginMove(id, alone) { calls.push(["begin", id, alone]); moving = accept; return accept }
    function updateMove() { calls.push(["update"]) }
    function endMove() { calls.push(["end"]); moving = false }
}

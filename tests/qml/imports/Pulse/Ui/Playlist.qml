pragma Singleton
import QtQuick
// Stand-in for the C++ PlaylistModel: a list of rows, a single-selection `click`, and a log of what the
// module asks of the model.
ListModel {
    id: root

    // The names of the C++ enum, as the module writes them.
    enum SortKey { SortByTitle, SortByFileName, SortByPath, SortByDuration }

    property int selectedCount: 0
    property int currentRow: -1
    property double totalSeconds: 0
    property bool totalComplete: true
    property var calls: []

    function log(text) { calls = calls.concat([text]) }
    function fill(n) {
        clear()
        for (let i = 0; i < n; ++i)
            append({ title: "Track " + (i + 1), path: "/home/me/Music/track" + (i + 1) + ".mp3", duration: 60 + i, selected: false, current: i === 0 })
        selectedCount = 0
        currentRow = n > 0 ? 0 : -1
    }
    function click(row, ctrl, shift) {
        log("click:" + row + ":" + ctrl + ":" + shift)
        for (let i = 0; i < count; ++i)
            setProperty(i, "selected", i === row)
        selectedCount = 1
    }
    function selectedRows() {
        const rows = []
        for (let i = 0; i < count; ++i)
            if (get(i).selected)
                rows.push(i)
        return rows
    }
    function selectAll() { log("selectAll") }
    function clearSelection() {
        log("clearSelection")
        for (let i = 0; i < count; ++i)
            setProperty(i, "selected", false)
        selectedCount = 0
    }
    function removeSelected() { log("removeSelected") }
    function sortBy(key) { log("sortBy:" + key); return true }
    function reverse() { log("reverse"); return true }
    function randomize() { log("randomize"); return true }
    function moveSelectedTo(slot) { log("moveSelectedTo:" + slot); return true }
}

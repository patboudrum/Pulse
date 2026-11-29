pragma Singleton
import QtQuick
// Stand-in for the C++ `Lyrics` singleton: the lyrics are whatever a test puts in `model` (a ListModel with `text` and
// `timeMs`; `setLines` replaces the whole model, as a reset of the real one does); `activeLine` is set by hand; a log
// of what the module asks for.
QtObject {
    id: root
    property bool enabled: false
    property bool loading: false
    property bool synced: false
    property string source: ""
    property bool onlineEnabled: false
    // "", "searching", "notfound", "failed", "untagged"
    property string onlineState: ""
    property int activeLine: -1
    readonly property bool found: model.count > 0
    readonly property int count: model.count
    property ListModel model: ListModel {}
    signal lyricsChanged

    property var calls: []
    function seekToLine(row) { calls = calls.concat(["seek:" + row]) }
    function reload() { calls = calls.concat(["reload"]) }

    property Component modelFactory: Component { ListModel {} }

    // For the tests: replaces the lyrics.
    function setLines(lines, isSynced, from) {
        const next = modelFactory.createObject(root)
        for (const line of lines)
            next.append({ text: line[0], timeMs: line.length > 1 ? line[1] : -1 })
        activeLine = -1
        synced = isSynced
        source = from === undefined ? "" : from
        model = next
        lyricsChanged()
    }
}

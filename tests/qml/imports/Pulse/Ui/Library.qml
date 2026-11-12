pragma Singleton
import QtQuick
// Stand-in for the C++ LibraryController: the lists the module shows, the state it reads, and a log of what the
// module asks of the library. (The controller's own behaviour is test_librarycontroller's.)
QtObject {
    id: root

    signal folderNotice(string kind, string path, int merged)
    signal missingForgotten(int count)

    property bool available: true
    property string errorString: ""
    property bool scanning: false
    property int scanSeen: 0
    property bool hasFolders: true
    property int sourceRow: 0
    property int artistRow: 0
    property int albumRow: 0
    property double folderId: 0
    property string folderName: ""
    property string searchText: ""
    property bool searching: false
    property string view: ""
    property string statKind: ""
    property var calls: []

    property ListModel sources: ListModel {}
    property ListModel artists: ListModel {}
    property ListModel albums: ListModel {}
    // The track table: a list with a selection, like LibraryTrackModel.
    property ListModel tracks: ListModel {
        property int selectedCount: 0
        property double totalSeconds: 0
        function click(row, ctrl, shift) {
            root.log("click:" + row + ":" + ctrl + ":" + shift)
            for (let i = 0; i < count; ++i)
                setProperty(i, "selected", i === row)
            selectedCount = 1
        }
        function selectAll() { root.log("selectAll") }
        function clearSelection() {
            root.log("clearSelection")
            for (let i = 0; i < count; ++i)
                setProperty(i, "selected", false)
            selectedCount = 0
        }
    }

    function log(text) { calls = calls.concat([text]) }

    function all(kind) { return { kind: kind, label: "", key: "", detail: "", entryId: 0, tracks: 0, albums: 0, year: 0 } }
    function viewEntry(key, tracks) { return { kind: "view", label: "", key: key, detail: "", entryId: 0, tracks: tracks, albums: 0, year: 0 } }
    function entry(label, tracks, detail) {
        return { kind: "item", label: label, key: label, detail: detail === undefined ? "" : detail, entryId: 0, tracks: tracks, albums: 0, year: 0 }
    }
    // Two folders, three artists (one unknown), a few albums and n tracks.
    function fill(n) {
        sources.clear(); artists.clear(); albums.clear(); tracks.clear()
        sources.append(all("all")); sources.append(entry("Music", 10, "/home/me/Music")); sources.append(entry("Podcasts", 2, "/home/me/Podcasts"))
        for (const key of ["recent", "most", "never", "history", "duplicates", "missing"])
            sources.append(viewEntry(key, 3))
        artists.append(all("all")); artists.append(entry("ABBA", 4)); artists.append(entry("Queen", 6))
        artists.append({ kind: "unknown", label: "", key: "", detail: "", entryId: 0, tracks: 2, albums: 0, year: 0 })
        albums.append(all("all")); albums.append(entry("Arrival", 4, "ABBA"))
        for (let i = 0; i < n; ++i)
            tracks.append({ title: "Track " + (i + 1), artist: "Artist", album: "Album", duration: 60 + i, stat: 0, path: "/home/me/Music/album/track" + (i + 1) + ".mp3", selected: false })
        tracks.selectedCount = 0
        tracks.totalSeconds = n * 60
        sourceRow = 0; artistRow = 0; albumRow = 0; folderId = 0; folderName = ""
        searchText = ""; searching = false; view = ""; statKind = ""
        available = true; errorString = ""; scanning = false; scanSeen = 0; hasFolders = true
    }
    function selectSource(row) {
        log("source:" + row); sourceRow = row
        const kind = sources.get(row).kind
        folderId = kind === "item" ? row : 0
        folderName = kind === "item" ? sources.get(row).label : ""
        view = kind === "view" ? sources.get(row).key : ""
        statKind = view === "recent" ? "added" : (view === "most" ? "plays" : (view === "history" ? "played" : (view === "duplicates" || view === "missing" ? "path" : "")))
    }
    function selectArtist(row) { log("artist:" + row); artistRow = row }
    function selectAlbum(row) { log("album:" + row); albumRow = row }
    function removeFolder(id) { log("remove:" + id) }
    function rescanAll() { log("rescan") }
    function cancelScan() { log("cancel") }
    function playSelected() { log("play"); return true }
    function addSelected() { log("add"); return 1 }
    function forgetSelected() { log("forget") }
}

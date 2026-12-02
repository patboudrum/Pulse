import QtQuick
import QtQuick.Controls.Basic
import Pulse.Ui

// The media library: what is on the disk, by folder, artist and album.
//
//   LIBRARY                                                       [⌃] [×]   ← ModuleHeader
//   [Add folder] [Rescan] [Remove]                      Scanning… 1204 files
//   ┌ SOURCES ────────┐ ┌ ARTIST ───────────┐ ┌ ALBUM ────────────┐
//   │ All music       │ │ All artists       │ │ All albums        │        ← each pane narrows the next
//   │  Music          │ │ ABBA              │ │ Arrival   (1976)  │
//   │  Recently added │ │ Queen             │ │ …                 │        ← smart views follow the folders
//   │  Most played …  │ │                   │ │                   │
//   └─────────────────┘ └───────────────────┘ └───────────────────┘
//   (🔍 Search the library…                                         ×)     ← narrows all three lists and the table
//   ▫ Title                        Artist           Album            Time   [Added | Plays | Last played]   (▫ = the track's cover)
//   Fernando                       ABBA             Greatest Hits    4:14   ← the tracks that match the choices
//   …
//   [Play] [Add to playlist]                 12 of 1204 selected · 82:10
//
//   click  select          Ctrl+click  add / remove       Shift+click  range      Ctrl+A  all     Esc  none
//   double-click, Enter    replace the playlist by the selected tracks and play them
//   Ctrl+F  search         in the box: Enter plays what is listed, ↓ goes to the table, Esc clears
//
// The smart views (Recently added, Most played, Never played, History) are entries of the sources list: a view lists
// tracks in its own order and adds a column that says why they are there (`Library.statKind`). The search looks inside
// the chosen source or view.
//
// What is shown, the choices and the playing are `Library`'s (`LibraryController`); the module owns no state but
// the cursor of the table. Adding a folder is the window's business (it owns the folder dialog): "Add folder"
// only *asks*, with `addFolderRequested`. Removing a folder asks the user first (it deletes the play counts
// of its tracks; the files are not touched).
//
// A strip on top (`ModuleHeader`) names the module and rolls it up ("shade") or hides it, as in the other modules.
Item {
    id: root

    signal addFolderRequested
    signal shadeToggled
    signal closeRequested
    signal moveStarted
    signal moveDelta(real dy)
    signal moveFinished
    signal moveStepped(int dx, int dy, bool alone)

    // Reduced to its header strip (set by the owner of the module).
    property bool shaded: false
    // The module is a window of its own: its strip can be dragged any way (see ModuleHeader.free).
    property bool free: false

    // A dialog is open: the window's bare-key shortcuts leave the keys to it.
    // (Typing in the search box too: a letter typed there is not a command.)
    readonly property bool popupOpen: confirmRemove.visible || confirmForget.visible || searchField.activeFocus

    readonly property int margin: 12
    readonly property int rowHeight: 22
    readonly property int headerHeight: 32     // the buttons
    readonly property int panesHeight: 140     // six rows of the sources (all music, one folder, the views: the list scrolls)
    readonly property int searchHeight: 28     // the search box and the space around it
    readonly property int tableHeaderHeight: 20
    readonly property int footerHeight: 30
    // Rows' worth of height the window has been given beyond the 7 rows of the stack (only a window of its own
    // can be made taller); `Main.qml` sets it from the window's size.
    property int extraHeight: 0
    readonly property int listHeight: 7 * rowHeight + extraHeight

    // The last plain click, for double-click detection.
    property int lastTapRow: -1
    property double lastTapTime: 0

    // What the last answer about a folder said ("Already in the library: …"); it fades after a few seconds.
    property string notice: ""

    // For the tests.
    property alias list: list
    property alias addButton: addButton
    property alias rescanButton: rescanButton
    property alias removeButton: removeButton
    property alias playButton: playButton
    property alias queueButton: queueButton
    property alias forgetButton: forgetButton
    property alias confirmForget: confirmForget
    property alias sourcesPane: sourcesPane
    property alias artistPane: artistPane
    property alias albumPane: albumPane
    property alias confirmRemove: confirmRemove
    property alias statusLabel: statusLabel
    property alias countLabel: countLabel
    property alias moduleHeader: moduleHeader
    property alias searchField: searchField
    property alias clearSearchButton: clearSearchButton

    implicitHeight: moduleHeader.implicitHeight + (shaded ? 0 : panel.height + 8)

    function rowAt(y) {
        const row = Math.floor((y + list.contentY) / rowHeight)
        return row >= 0 && row < Library.tracks.count ? row : -1
    }

    // The height, in the list's own (viewport) coordinates, of a point given in the window's. A pointer handler
    // inside the ListView reports positions in the *content's* coordinates (scrolling included), which `rowAt`
    // would count a second time.
    function listY(scenePoint) {
        return list.mapFromItem(null, scenePoint).y
    }

    // Puts the cursor in the search box (Ctrl+F).
    function focusSearch() {
        searchField.forceActiveFocus()
        searchField.selectAll()
    }

    // The extra column of the smart views: what it is called, and how its value is written.
    function statHeader(kind) {
        switch (kind) {
        case "added":
            return qsTr("Added")
        case "plays":
            return qsTr("Plays")
        case "played":
            return qsTr("Last played")
        case "path":
            return qsTr("Location")
        }
        return ""
    }
    function formatStat(kind, value) {
        if (value <= 0)
            return ""
        switch (kind) {
        case "added":
            return Qt.formatDate(new Date(value), Locale.ShortFormat)
        case "plays":
            return String(value)
        case "played":
            return Qt.formatDateTime(new Date(value), Locale.ShortFormat)
        }
        return ""
    }

    // What the table says when there is nothing to list.
    function emptyText() {
        if (!Library.available)
            return qsTr("The library is not available: %1").arg(Library.errorString)
        if (!Library.hasFolders)
            return qsTr("The library is empty. Add the folders that hold your music.")
        if (Library.scanning)
            return qsTr("Scanning your music…")
        if (Library.searching)
            return qsTr("No track matches “%1”.").arg(Library.searchText.trim())
        if (Library.view === "most" || Library.view === "history")
            return qsTr("Nothing has been played yet.")
        if (Library.view === "never")
            return qsTr("Every track has been played.")
        if (Library.view === "duplicates")
            return qsTr("No duplicates: no two tracks share a title, an artist and a length.")
        if (Library.view === "missing")
            return qsTr("No file is missing.")
        return qsTr("No tracks here.")
    }

    function trackCount(n) {
        return n === 0 ? "" : (n === 1 ? qsTr("1 track") : qsTr("%1 tracks").arg(n))
    }

    function formatDuration(seconds) {
        if (seconds <= 0)
            return ""
        const total = Math.round(seconds)
        const h = Math.floor(total / 3600)
        const m = Math.floor(total / 60) % 60
        const s = total % 60
        const two = n => (n < 10 ? "0" : "") + n
        return h > 0 ? h + ":" + two(m) + ":" + two(s) : m + ":" + two(s)
    }

    // The folder's name, from its path ("/home/me/Music" → "Music").
    function baseName(path) {
        const parts = path.split(/[\\/]/).filter(part => part !== "")
        return parts.length > 0 ? parts[parts.length - 1] : path
    }

    function noticeText(kind, path, merged) {
        switch (kind) {
        case "added":
            return merged > 0 ? qsTr("Added %1 (it replaces %2 folders it contained)").arg(baseName(path)).arg(merged)
                              : qsTr("Added %1").arg(baseName(path))
        case "alreadyWatched":
            return qsTr("%1 is already in the library").arg(baseName(path))
        case "covered":
            return qsTr("Already included in %1").arg(baseName(path))
        case "notAFolder":
            return qsTr("%1 is not a readable folder").arg(baseName(path))
        case "unreadable":
            return qsTr("%1 cannot be read").arg(baseName(path))
        default:
            return qsTr("The library could not be updated")
        }
    }

    function forgottenText(count) {
        if (count < 0)
            return qsTr("The library could not be updated")
        return count === 1 ? qsTr("1 missing track forgotten") : qsTr("%1 missing tracks forgotten").arg(count)
    }

    // Asks before forgetting the missing tracks: their play counts go with them.
    function askForget() {
        if (Library.view !== "missing" || Library.tracks.count === 0)
            return
        confirmForget.count = Library.tracks.selectedCount > 0 ? Library.tracks.selectedCount : Library.tracks.count
        confirmForget.open()
    }

    // Moves the cursor to @p row and selects it (or, with @p extend, the range up to it).
    function moveCursor(row, extend) {
        if (Library.tracks.count === 0)
            return
        const target = Math.max(0, Math.min(Library.tracks.count - 1, row))
        list.currentIndex = target
        Library.tracks.click(target, false, extend)
        list.positionViewAtIndex(target, ListView.Contain)
    }

    // A click at height @p y of the table: selects the row under it, or clears the selection below the last row.
    function tapAt(y, ctrl, shift) {
        list.forceActiveFocus()
        const clicked = rowAt(y)
        if (clicked < 0) {
            Library.tracks.clearSelection()
            lastTapRow = -1
            return
        }
        list.currentIndex = clicked
        Library.tracks.click(clicked, ctrl, shift)
        // A second plain click on the same row, soon enough, plays the selection (the first one selected the row).
        // Timed here rather than with TapHandler.doubleTapped (see PlaylistModule).
        const now = Date.now()
        if (!ctrl && !shift && clicked === lastTapRow && now - lastTapTime <= Qt.styleHints.mouseDoubleClickInterval) {
            lastTapRow = -1
            Library.playSelected()
        } else {
            lastTapRow = ctrl || shift ? -1 : clicked
            lastTapTime = now
        }
    }

    // Asks before removing the folder chosen in the sources pane (nothing to ask for "all music").
    function askRemove() {
        if (Library.folderId === 0)
            return
        confirmRemove.folderId = Library.folderId
        confirmRemove.folderName = Library.folderName
        confirmRemove.open()
    }

    Connections {
        target: Library
        function onFolderNotice(kind, path, merged) {
            root.notice = root.noticeText(kind, path, merged)
            noticeTimer.restart()
        }
        function onMissingForgotten(count) {
            root.notice = root.forgottenText(count)
            noticeTimer.restart()
        }
    }
    Timer {
        id: noticeTimer
        interval: 6000
        onTriggered: root.notice = ""
    }

    ModuleHeader {
        id: moduleHeader
        anchors {
            top: parent.top
            left: parent.left
            right: parent.right
        }
        title: qsTr("Library")
        shaded: root.shaded
        free: root.free
        margin: root.margin
        onShadeToggled: root.shadeToggled()
        onCloseRequested: root.closeRequested()
        onMoveStarted: root.moveStarted()
        onMoveDelta: dy => root.moveDelta(dy)
        onMoveFinished: root.moveFinished()
        onMoveStepped: (dx, dy, alone) => root.moveStepped(dx, dy, alone)
    }

    Rectangle {
        id: panel
        visible: !root.shaded
        anchors {
            top: moduleHeader.bottom
            left: parent.left
            leftMargin: root.margin
            right: parent.right
            rightMargin: root.margin
        }
        height: root.headerHeight + root.panesHeight + root.searchHeight + 6 + root.tableHeaderHeight + root.listHeight + root.footerHeight + 4
        radius: Theme.cornerRadius - 4
        color: Theme.insetTint
        border.width: 1
        border.color: Theme.border

        // --- buttons and status -----------------------------------------------------------------
        Item {
            id: toolbar
            x: 10
            y: 4
            width: parent.width - 20
            height: root.headerHeight - 4

            PulseTextButton {
                id: addButton
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Add folder")
                accessibleName: qsTr("Add a music folder to the library")
                toolTip: qsTr("Choose a folder of music to add to the library")
                enabled: Library.available
                onClicked: root.addFolderRequested()
            }
            PulseTextButton {
                id: rescanButton
                anchors {
                    left: addButton.right
                    leftMargin: 6
                    verticalCenter: parent.verticalCenter
                }
                text: Library.scanning ? qsTr("Stop") : qsTr("Rescan")
                accessibleName: Library.scanning ? qsTr("Stop scanning") : qsTr("Scan the library folders again")
                toolTip: Library.scanning ? qsTr("Stop the scan that is running")
                                          : qsTr("Look for new, changed and removed files in every folder")
                enabled: Library.available && (Library.scanning || Library.hasFolders)
                onClicked: Library.scanning ? Library.cancelScan() : Library.rescanAll()
            }
            PulseTextButton {
                id: removeButton
                anchors {
                    left: rescanButton.right
                    leftMargin: 6
                    verticalCenter: parent.verticalCenter
                }
                text: qsTr("Remove")
                accessibleName: qsTr("Remove the chosen folder from the library")
                toolTip: qsTr("Stop watching the folder chosen in the list on the left (the files stay where they are)")
                enabled: Library.available && Library.folderId !== 0
                onClicked: root.askRemove()
            }
            Text {
                id: statusLabel
                anchors {
                    left: removeButton.right
                    leftMargin: 10
                    right: parent.right
                    verticalCenter: parent.verticalCenter
                }
                horizontalAlignment: Text.AlignRight
                elide: Text.ElideRight
                text: Library.scanning ? (Library.scanSeen > 0 ? qsTr("Scanning… %1 files").arg(Library.scanSeen) : qsTr("Scanning…"))
                                       : root.notice
                color: Library.scanning ? Theme.accent : Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: 11
            }
        }

        // --- sources · artists · albums ---------------------------------------------------------
        Item {
            id: panes
            x: 8
            y: root.headerHeight
            width: parent.width - 16
            height: root.panesHeight

            readonly property int gap: 4
            readonly property int sourcesWidth: Math.round(width * 0.31)
            readonly property int artistWidth: Math.round((width - sourcesWidth - 2 * gap) / 2)

            LibraryPane {
                id: sourcesPane
                width: panes.sourcesWidth
                height: parent.height
                title: qsTr("Sources")
                model: Library.sources
                currentRow: Library.sourceRow
                allText: qsTr("All music")
                viewTexts: ({
                    "recent": qsTr("Recently added"),
                    "most": qsTr("Most played"),
                    "never": qsTr("Never played"),
                    "history": qsTr("History"),
                    "duplicates": qsTr("Duplicates"),
                    "missing": qsTr("Missing files")
                })
                indented: true
                onRowChosen: row => Library.selectSource(row)
                onDeleteRequested: root.askRemove()
            }
            LibraryPane {
                id: artistPane
                x: panes.sourcesWidth + panes.gap
                width: panes.artistWidth
                height: parent.height
                title: qsTr("Artist")
                model: Library.artists
                currentRow: Library.artistRow
                allText: qsTr("All artists")
                unknownText: qsTr("Unknown artist")
                onRowChosen: row => Library.selectArtist(row)
            }
            LibraryPane {
                id: albumPane
                x: panes.sourcesWidth + panes.artistWidth + 2 * panes.gap
                width: parent.width - x
                height: parent.height
                title: qsTr("Album")
                model: Library.albums
                currentRow: Library.albumRow
                allText: qsTr("All albums")
                unknownText: qsTr("Unknown album")
                onRowChosen: row => Library.selectAlbum(row)
            }
        }

        // --- search ---------------------------------------------------------------------------------
        TextField {
            id: searchField
            x: 8
            y: root.headerHeight + root.panesHeight + 4
            width: parent.width - 16
            height: root.searchHeight - 6
            // The words are applied a moment after the last key (the controller waits); the box owns no state.
            text: Library.searchText
            onTextEdited: Library.searchText = text
            enabled: Library.available
            color: Theme.text
            selectionColor: Theme.accent
            selectedTextColor: Theme.text
            placeholderText: qsTr("Search the library")
            placeholderTextColor: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: 12
            leftPadding: 28
            rightPadding: 26
            topPadding: 0
            bottomPadding: 0
            verticalAlignment: TextInput.AlignVCenter
            selectByMouse: true
            Accessible.name: qsTr("Search the library")
            Accessible.description: qsTr("Type words of a title, an artist or an album; accents and capitals do not matter")
            background: Rectangle {
                radius: (root.searchHeight - 6) / 2
                color: Theme.insetTint
                border.width: searchField.activeFocus ? 2 : 1
                border.color: searchField.activeFocus ? Theme.focusRing : Theme.border
            }

            Icon {
                x: 9
                anchors.verticalCenter: parent.verticalCenter
                name: "search"
                size: 12
                color: Theme.textMuted
            }
            IconButton {
                id: clearSearchButton
                anchors {
                    right: parent.right
                    rightMargin: 3
                    verticalCenter: parent.verticalCenter
                }
                width: 20
                height: 20
                iconName: "x"
                iconSize: 11
                cornerRadius: 10
                visible: searchField.text !== ""
                accessibleName: qsTr("Clear the search")
                onClicked: {
                    Library.searchText = ""
                    searchField.forceActiveFocus()
                }
            }

            Keys.onShortcutOverride: event => {
                if (event.key === Qt.Key_Escape || event.key === Qt.Key_Down)
                    event.accepted = true
            }
            Keys.onPressed: event => {
                switch (event.key) {
                case Qt.Key_Escape:
                    // First Esc empties the box, the next leaves it for the table.
                    if (searchField.text !== "") {
                        Library.searchText = ""
                    } else {
                        list.forceActiveFocus()
                    }
                    event.accepted = true
                    break
                case Qt.Key_Down:
                    list.forceActiveFocus()
                    root.moveCursor(0, false)
                    event.accepted = true
                    break
                case Qt.Key_Return:
                case Qt.Key_Enter:
                    // Plays what the search found: a selection made before it would be a surprise here.
                    Library.tracks.clearSelection()
                    Library.playSelected()
                    event.accepted = true
                    break
                }
            }
        }

        // Ctrl+F from anywhere in the window the module is in (a hidden or rolled-up module has no box to go to).
        Shortcut {
            sequence: "Ctrl+F"
            context: Qt.WindowShortcut
            enabled: root.visible && !root.shaded && Library.available
            onActivated: root.focusSearch()
        }

        // --- the tracks ---------------------------------------------------------------------------
        // Column widths: the time, the view's extra column and the two text columns are fixed shares, the title takes
        // the rest.
        readonly property bool hasStat: Library.statKind !== ""
        readonly property int timeWidth: 46
        // The views of files (duplicates, missing) say where each file is: a wide column, and no album column to
        // make room for it.
        readonly property bool hasPath: Library.statKind === "path"
        readonly property int statWidth: hasStat ? (hasPath ? 170 : (Library.statKind === "plays" ? 56 : (Library.statKind === "played" ? 116 : 84))) : 0
        readonly property int artistWidth: Math.round((width - 24 - statWidth) * 0.24)
        readonly property int albumWidth: hasPath ? 0 : Math.round((width - 24 - statWidth) * 0.24)
        readonly property int titleWidth: width - 24 - timeWidth - statWidth - artistWidth - albumWidth
        // The room a track's cover takes before its title (the missing files have none to show).
        readonly property int coverSlot: Library.view === "missing" ? 0 : 24

        Item {
            id: tableHeader
            x: 12
            y: root.headerHeight + root.panesHeight + root.searchHeight + 6
            width: parent.width - 24
            height: root.tableHeaderHeight

            component HeaderText: Text {
                height: parent.height
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: 9
                font.weight: Font.DemiBold
                font.letterSpacing: 1.1
            }
            HeaderText {
                x: 6 + panel.coverSlot
                width: panel.titleWidth - 6 - panel.coverSlot
                text: qsTr("Title").toUpperCase()
            }
            HeaderText {
                x: panel.titleWidth
                width: panel.artistWidth
                text: qsTr("Artist").toUpperCase()
            }
            HeaderText {
                x: panel.titleWidth + panel.artistWidth
                width: panel.albumWidth
                visible: !panel.hasPath
                text: qsTr("Album").toUpperCase()
            }
            HeaderText {
                x: panel.titleWidth + panel.artistWidth + panel.albumWidth
                width: panel.statWidth
                visible: panel.hasStat
                text: root.statHeader(Library.statKind).toUpperCase()
            }
            HeaderText {
                x: parent.width - panel.timeWidth
                width: panel.timeWidth - 8
                horizontalAlignment: Text.AlignRight
                text: qsTr("Time").toUpperCase()
            }
            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: 1
                color: Theme.border
            }
        }

        ListView {
            id: list
            x: 8
            y: tableHeader.y + root.tableHeaderHeight + 1
            width: parent.width - 16
            height: root.listHeight - 1
            clip: true
            model: Library.tracks
            // A drag of the pointer does not scroll: the wheel and the scroll bar do.
            interactive: false
            boundsBehavior: Flickable.StopAtBounds
            reuseItems: false
            activeFocusOnTab: true
            currentIndex: -1

            Accessible.role: Accessible.List
            Accessible.name: qsTr("Tracks")

            ScrollBar.vertical: ScrollBar {
                id: scrollBar
                policy: list.contentHeight > list.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
                implicitWidth: 6
                contentItem: Rectangle {
                    implicitWidth: 6
                    radius: 3
                    color: scrollBar.pressed ? Theme.accent : Theme.textMuted
                    opacity: scrollBar.hovered || scrollBar.pressed ? 0.8 : 0.4
                }
                background: Item {}
            }

            delegate: Item {
                id: row
                required property int index
                required property string title
                required property string artist
                required property string album
                required property real duration
                required property real stat
                required property string path
                required property bool selected

                width: ListView.view.width
                height: root.rowHeight

                readonly property bool cursor: list.activeFocus && list.currentIndex === index

                Accessible.role: Accessible.ListItem
                Accessible.name: [title, artist, album].filter(part => part !== "").join(", ")
                Accessible.selected: selected

                Rectangle {
                    anchors.fill: parent
                    anchors.rightMargin: scrollBar.visible ? 8 : 0
                    radius: 4
                    color: row.selected ? Qt.alpha(Theme.accent, 0.22) : (rowHover.hovered ? Theme.hover : "transparent")
                    border.width: row.cursor ? 2 : 0
                    border.color: Theme.focusRing
                }

                component Cell: Text {
                    anchors.verticalCenter: parent.verticalCenter
                    elide: Text.ElideRight
                    font.family: Theme.fontFamily
                    font.pixelSize: 12
                }
                // The table's rows start 4 px left of its header (the rows' own margin): the cells are placed
                // so that their text lines up with the header's.
                // For the tests.
                property alias cover: thumb
                CoverImage {
                    id: thumb
                    visible: panel.coverSlot > 0
                    x: 8
                    anchors.verticalCenter: parent.verticalCenter
                    width: 18
                    height: 18
                    path: panel.coverSlot > 0 ? row.path : ""
                }
                Cell {
                    x: 10 + panel.coverSlot
                    width: panel.titleWidth - 6 - panel.coverSlot
                    text: row.title
                    color: Theme.text
                }
                Cell {
                    x: panel.titleWidth + 4
                    width: panel.artistWidth - 6
                    text: row.artist
                    color: Theme.textMuted
                    font.pixelSize: 11
                }
                Cell {
                    visible: !panel.hasPath
                    x: panel.titleWidth + panel.artistWidth + 4
                    width: panel.albumWidth - 6
                    text: row.album
                    color: Theme.textMuted
                    font.pixelSize: 11
                }
                Cell {
                    visible: panel.hasStat
                    x: panel.titleWidth + panel.artistWidth + panel.albumWidth + 4
                    width: panel.statWidth - 6
                    text: panel.hasPath ? row.path : root.formatStat(Library.statKind, row.stat)
                    // A path is told apart by its end: the file name and the folder it is in.
                    elide: panel.hasPath ? Text.ElideLeft : Text.ElideRight
                    color: Theme.textMuted
                    font.pixelSize: 11
                }
                Cell {
                    anchors.right: parent.right
                    anchors.rightMargin: 12 + (scrollBar.visible ? 8 : 0)
                    width: panel.timeWidth - 8
                    horizontalAlignment: Text.AlignRight
                    text: root.formatDuration(row.duration)
                    color: Theme.textMuted
                    font.family: Theme.fontFamilyDigital
                    font.pixelSize: 11
                }

                HoverHandler {
                    id: rowHover
                }
            }

            // --- pointer ------------------------------------------------------------------------
            // One handler per combination of Ctrl and Shift (see PlaylistModule).
            component RowTap: TapHandler {
                required property bool ctrl
                required property bool shift

                acceptedButtons: Qt.LeftButton
                acceptedModifiers: (ctrl ? Qt.ControlModifier : Qt.NoModifier) | (shift ? Qt.ShiftModifier : Qt.NoModifier)
                onTapped: point => root.tapAt(root.listY(point.scenePosition), ctrl, shift)
            }
            RowTap { ctrl: false; shift: false }
            RowTap { ctrl: true; shift: false }
            RowTap { ctrl: false; shift: true }
            RowTap { ctrl: true; shift: true }

            WheelHandler {
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onWheel: event => {
                    const delta = event.pixelDelta.y !== 0 ? event.pixelDelta.y : event.angleDelta.y / 120 * root.rowHeight * 3
                    list.contentY = Math.max(0, Math.min(Math.max(0, list.contentHeight - list.height), list.contentY - delta))
                }
            }

            // --- keyboard -----------------------------------------------------------------------
            Keys.onShortcutOverride: event => {
                switch (event.key) {
                case Qt.Key_Up:
                case Qt.Key_Down:
                case Qt.Key_PageUp:
                case Qt.Key_PageDown:
                case Qt.Key_Home:
                case Qt.Key_End:
                case Qt.Key_Return:
                case Qt.Key_Enter:
                case Qt.Key_Escape:
                    event.accepted = true
                    break
                case Qt.Key_A:
                    if (event.modifiers & Qt.ControlModifier)
                        event.accepted = true
                    break
                }
            }
            Keys.onPressed: event => {
                const extend = (event.modifiers & Qt.ShiftModifier) !== 0
                const page = Math.max(1, Math.floor(list.height / root.rowHeight) - 1)
                const from = list.currentIndex < 0 ? (event.key === Qt.Key_Up ? Library.tracks.count : -1) : list.currentIndex
                event.accepted = true
                switch (event.key) {
                case Qt.Key_Up:
                    root.moveCursor(from - 1, extend)
                    break
                case Qt.Key_Down:
                    root.moveCursor(from + 1, extend)
                    break
                case Qt.Key_PageUp:
                    root.moveCursor(from - page, extend)
                    break
                case Qt.Key_PageDown:
                    root.moveCursor(from + page, extend)
                    break
                case Qt.Key_Home:
                    root.moveCursor(0, extend)
                    break
                case Qt.Key_End:
                    root.moveCursor(Library.tracks.count - 1, extend)
                    break
                case Qt.Key_Return:
                case Qt.Key_Enter:
                    if (list.currentIndex >= 0 && Library.tracks.selectedCount === 0)
                        Library.tracks.click(list.currentIndex, false, false)
                    Library.playSelected()
                    break
                case Qt.Key_Escape:
                    Library.tracks.clearSelection()
                    break
                case Qt.Key_A:
                    if (event.modifiers & Qt.ControlModifier)
                        Library.tracks.selectAll()
                    else
                        event.accepted = false
                    break
                default:
                    event.accepted = false
                }
            }
        }

        // What the table says when it has no rows: why there is nothing to show.
        Column {
            id: emptyMessage
            visible: Library.tracks.count === 0
            x: 16
            y: list.y
            width: parent.width - 32
            height: list.height
            spacing: 8

            Item {
                width: 1
                height: Math.max(0, (parent.height - messageText.implicitHeight - (startButton.visible ? startButton.height + parent.spacing : 0)) / 2)
            }
            Text {
                id: messageText
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: root.emptyText()
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: 12
            }
            PulseTextButton {
                id: startButton
                anchors.horizontalCenter: parent.horizontalCenter
                visible: Library.available && !Library.hasFolders
                text: qsTr("Add a folder…")
                onClicked: root.addFolderRequested()
            }
        }

        // --- footer: playing, and how many tracks ---------------------------------------------------
        Item {
            id: footer
            x: 12
            y: list.y + list.height + 2
            width: parent.width - 24
            height: root.footerHeight - 2

            PulseTextButton {
                id: playButton
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Play")
                accessibleName: qsTr("Play the tracks")
                toolTip: qsTr("Play the selected tracks, or every listed track when none is selected (replaces the playlist)")
                enabled: Library.tracks.count > 0 && Library.view !== "missing"
                onClicked: Library.playSelected()
            }
            PulseTextButton {
                id: queueButton
                anchors {
                    left: playButton.right
                    leftMargin: 6
                    verticalCenter: parent.verticalCenter
                }
                text: qsTr("Add to playlist")
                accessibleName: qsTr("Add the tracks to the playlist")
                toolTip: qsTr("Add the selected tracks, or every listed track when none is selected, to the end of the playlist")
                enabled: Library.tracks.count > 0 && Library.view !== "missing"
                onClicked: Library.addSelected()
            }
            // Only in the view of missing files: drops them (and their play counts) from the library.
            PulseTextButton {
                id: forgetButton
                visible: Library.view === "missing"
                anchors {
                    left: queueButton.right
                    leftMargin: 6
                    verticalCenter: parent.verticalCenter
                }
                text: qsTr("Forget")
                accessibleName: qsTr("Forget the missing tracks")
                toolTip: qsTr("Remove the selected missing tracks, or all of them when none is selected, from the library")
                enabled: Library.tracks.count > 0
                onClicked: root.askForget()
            }
            Text {
                id: countLabel
                anchors {
                    left: forgetButton.visible ? forgetButton.right : queueButton.right
                    leftMargin: 10
                    right: parent.right
                    verticalCenter: parent.verticalCenter
                }
                horizontalAlignment: Text.AlignRight
                elide: Text.ElideRight
                text: {
                    if (Library.tracks.count === 0)
                        return ""
                    const total = root.formatDuration(Library.tracks.totalSeconds)
                    const what = Library.tracks.selectedCount > 0
                        ? qsTr("%1 of %2 selected").arg(Library.tracks.selectedCount).arg(Library.tracks.count)
                        : root.trackCount(Library.tracks.count)
                    return total !== "" ? what + " · " + total : what
                }
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: 11
            }
        }
    }

    // "Forget" asks first: a missing track leaves the library for good, with its play counts.
    PulseDialog {
        id: confirmForget
        title: qsTr("Forget the missing tracks?")
        property int count: 0

        Text {
            width: parent.width
            wrapMode: Text.Wrap
            text: confirmForget.count === 1
                  ? qsTr("This track will leave the library, with its play counts. If its file comes back, a scan will add it again as a new track.")
                  : qsTr("These %1 tracks will leave the library, with their play counts. If their files come back, a scan will add them again as new tracks.").arg(confirmForget.count)
            color: Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: 12
        }
        Row {
            spacing: 8
            topPadding: 8
            PulseTextButton {
                id: forgetConfirmButton
                text: qsTr("Forget")
                onClicked: {
                    Library.forgetSelected()
                    confirmForget.close()
                }
            }
            PulseTextButton {
                id: forgetCancelButton
                text: qsTr("Cancel")
                onClicked: confirmForget.close()
            }
        }
        property alias confirmButton: forgetConfirmButton
        property alias cancelButton: forgetCancelButton
    }

    // "Remove" asks first: the folder's tracks leave the library, with their play counts.
    PulseDialog {
        id: confirmRemove
        title: qsTr("Remove this folder from the library?")
        property real folderId: 0
        property string folderName: ""

        Text {
            width: parent.width
            wrapMode: Text.Wrap
            text: qsTr("“%1” and its tracks will leave the library, with their play counts. The files on the disk are not touched.").arg(confirmRemove.folderName)
            color: Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: 12
        }
        Row {
            spacing: 8
            topPadding: 8
            PulseTextButton {
                id: confirmButton
                text: qsTr("Remove")
                onClicked: {
                    Library.removeFolder(confirmRemove.folderId)
                    confirmRemove.close()
                }
            }
            PulseTextButton {
                id: cancelButton
                text: qsTr("Cancel")
                onClicked: confirmRemove.close()
            }
        }
        property alias confirmButton: confirmButton
        property alias cancelButton: cancelButton
    }
}

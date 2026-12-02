import QtQuick
import QtQuick.Controls.Basic
import Pulse.Ui

// The playlist: one row per track of the queue.
//
//   PLAYLIST                                       [⌃] [×]     ← ModuleHeader
//                                  [Add] [List] [Remove]
//   1.  Artist – Title                                   3:45     ← the loaded track is in the accent colour
//   2.  Artist – Title                                   4:02     ← selected rows have a soft background
//   ───────────────────────────────────────────────────────────  ← while dragging: the insertion line
//   12 tracks                                    Total 48:12     ← the footer: what is selected, the whole length
//
//   click            select that row               Ctrl+click   add / remove it from the selection
//   Shift+click      select the range              double-click play it
//   drag             move the selected rows        Delete       remove the selected rows
//   ↑ ↓ Home End     move (Shift: extend)          Ctrl+A       select all     Enter  play     Esc  deselect
//
// A strip on top (`ModuleHeader`) names the module and rolls it up ("shade") or hides it; shaded, only the
// strip is left. Which of the two is up to the window: `shaded` comes in, `shadeToggled` and
// `closeRequested` go out.
//
// The module owns no state: the rows, the selection and the loaded track are `Playlist`'s (and
// `PlayerController`'s). The pointer handlers sit on the list as a whole, not on the rows: a row
// that scrolls out of view while being dragged would take the drag with it.
// Adding tracks and saving the list are the window's business (it owns the file dialogs): the "Add" and
// "List" menus only *ask*, with `addFilesRequested` / `addFolderRequested` / `savePlaylistRequested`.
// The "List" menu also holds what changes the order of the whole list: sort, reverse, randomize.
Item {
    id: root

    signal addFilesRequested
    signal addFolderRequested
    signal savePlaylistRequested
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

    // A menu is open: the window's bare-key shortcuts leave the keys to it.
    readonly property bool popupOpen: addMenu.opened || listMenu.opened

    readonly property int margin: 12
    readonly property int rowHeight: 22
    readonly property int headerHeight: 32
    readonly property int footerHeight: 20
    // Rows' worth of height the window has been given beyond the 8 rows of the stack (only a window of its
    // own can be made taller); `Main.qml` sets it from the window's size.
    property int extraHeight: 0
    readonly property int listHeight: 8 * rowHeight + extraHeight

    // A drag of the selected rows is in progress; `pointerY` is the pointer's place in the list's own coordinates.
    property bool dragging: false
    property real pointerY: 0
    // The slot the rows would be dropped into: 0 above the first row … count below the last.
    readonly property int dropSlot: dragging
        ? Math.max(0, Math.min(Playlist.count, Math.floor((pointerY + list.contentY + rowHeight / 2) / rowHeight)))
        : -1

    // The last plain click, for double-click detection.
    property int lastTapRow: -1
    property double lastTapTime: 0

    // For the tests.
    property alias list: list
    property alias addButton: addButton
    property alias removeButton: removeButton
    property alias addMenu: addMenu
    property alias listButton: listButton
    property alias listMenu: listMenu
    property alias countLabel: countLabel
    property alias totalLabel: totalLabel

    implicitHeight: moduleHeader.implicitHeight + (shaded ? 0 : panel.height + 8)

    function rowAt(y) {
        const row = Math.floor((y + list.contentY) / rowHeight)
        return row >= 0 && row < Playlist.count ? row : -1
    }

    // "1 track", "12 tracks"; nothing for an empty list (the list says so itself).
    // (Two plain strings rather than Qt's %n plurals: the source language has no catalogue to resolve "(s)".)
    function trackCount(n) {
        return n === 0 ? "" : (n === 1 ? qsTr("1 track") : qsTr("%1 tracks").arg(n))
    }

    // "Total 48:12". The total grows while the tags are still being read: then it ends with a "+". Nothing
    // when no length is known (an empty list, files without a duration).
    function formatTotal(seconds, complete) {
        return seconds > 0 ? qsTr("Total %1").arg(formatDuration(seconds) + (complete ? "" : "+")) : ""
    }

    function formatDuration(seconds) {
        if (seconds < 0)
            return ""
        const total = Math.round(seconds)
        const h = Math.floor(total / 3600)
        const m = Math.floor(total / 60) % 60
        const s = total % 60
        const two = n => (n < 10 ? "0" : "") + n
        return h > 0 ? h + ":" + two(m) + ":" + two(s) : m + ":" + two(s)
    }

    // Moves the cursor to @p row and selects it (or, with @p extend, the range up to it).
    function moveCursor(row, extend) {
        if (Playlist.count === 0)
            return
        const target = Math.max(0, Math.min(Playlist.count - 1, row))
        list.currentIndex = target
        Playlist.click(target, false, extend)
        list.positionViewAtIndex(target, ListView.Contain)
    }

    // The height, in the list's own (viewport) coordinates, of a point given in the window's. A pointer handler
    // inside the ListView reports positions in the *content's* coordinates (scrolling included), which `rowAt`
    // and `dropSlot` would count a second time: the window's coordinates do not depend on where the handler sits.
    function listY(scenePoint) {
        return list.mapFromItem(null, scenePoint).y
    }

    // A click at height @p y of the list: selects the row under it, or clears the selection when it is
    // below the last row.
    function tapAt(y, ctrl, shift) {
        list.forceActiveFocus()
        const clicked = rowAt(y)
        if (clicked < 0) {
            Playlist.clearSelection()
            lastTapRow = -1
            return
        }
        list.currentIndex = clicked
        Playlist.click(clicked, ctrl, shift)
        // A second plain click on the same row, soon enough, plays it (the first one selected it). Timed
        // here rather than with TapHandler.doubleTapped, which would need one more handler per modifier.
        const now = Date.now()
        if (!ctrl && !shift && clicked === lastTapRow && now - lastTapTime <= Qt.styleHints.mouseDoubleClickInterval) {
            lastTapRow = -1
            PlayerController.playIndex(clicked)
        } else {
            lastTapRow = ctrl || shift ? -1 : clicked
            lastTapTime = now
        }
    }

    // Brings the loaded track into view when it changes (another track starts, or one is chosen).
    Connections {
        target: Playlist
        function onCurrentRowChanged() {
            if (Playlist.currentRow >= 0 && !root.dragging)
                list.positionViewAtIndex(Playlist.currentRow, ListView.Contain)
        }
    }

    ModuleHeader {
        id: moduleHeader
        anchors {
            top: parent.top
            left: parent.left
            right: parent.right
        }
        title: qsTr("Playlist")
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
    property alias moduleHeader: moduleHeader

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
        height: root.headerHeight + root.listHeight + root.footerHeight + 8
        radius: Theme.cornerRadius - 4
        color: Theme.insetTint
        border.width: 1
        border.color: Theme.border

        // --- header ---------------------------------------------------------------------------
        Item {
            id: header
            x: 10
            y: 4
            width: parent.width - 20
            height: root.headerHeight - 4

            PulseTextButton {
                id: addButton
                anchors {
                    right: listButton.left
                    rightMargin: 6
                    verticalCenter: parent.verticalCenter
                }
                text: qsTr("Add")
                accessibleName: qsTr("Add tracks to the playlist")
                toolTip: qsTr("Add files or a folder to the playlist")
                onClicked: addMenu.popup(addButton, 0, addButton.height + 2)
            }
            PulseTextButton {
                id: listButton
                anchors {
                    right: removeButton.left
                    rightMargin: 6
                    verticalCenter: parent.verticalCenter
                }
                text: qsTr("List")
                accessibleName: qsTr("Playlist options")
                toolTip: qsTr("Save the playlist, sort it or change its order")
                onClicked: listMenu.popup(listButton, 0, listButton.height + 2)
            }
            PulseTextButton {
                id: removeButton
                anchors {
                    right: parent.right
                    verticalCenter: parent.verticalCenter
                }
                text: qsTr("Remove")
                accessibleName: qsTr("Remove the selected tracks")
                toolTip: qsTr("Take the selected tracks out of the playlist (Delete)")
                enabled: Playlist.selectedCount > 0
                onClicked: Playlist.removeSelected()
            }
        }

        PulseMenu {
            id: addMenu
            PulseMenuItem {
                text: qsTr("Files…")
                onTriggered: root.addFilesRequested()
            }
            PulseMenuItem {
                text: qsTr("Folder…")
                onTriggered: root.addFolderRequested()
            }
        }

        PulseMenu {
            id: listMenu
            PulseMenuItem {
                text: qsTr("Save playlist…")
                enabled: Playlist.count > 0
                onTriggered: root.savePlaylistRequested()
            }
            PulseMenuSeparator {}
            PulseMenu {
                title: qsTr("Sort by")
                enabled: Playlist.count > 1
                PulseMenuItem {
                    text: qsTr("Title")
                    onTriggered: Playlist.sortBy(Playlist.SortByTitle)
                }
                PulseMenuItem {
                    text: qsTr("File name")
                    onTriggered: Playlist.sortBy(Playlist.SortByFileName)
                }
                PulseMenuItem {
                    text: qsTr("Path")
                    onTriggered: Playlist.sortBy(Playlist.SortByPath)
                }
                PulseMenuItem {
                    text: qsTr("Duration")
                    onTriggered: Playlist.sortBy(Playlist.SortByDuration)
                }
            }
            PulseMenuItem {
                text: qsTr("Reverse order")
                enabled: Playlist.count > 1
                onTriggered: Playlist.reverse()
            }
            PulseMenuItem {
                text: qsTr("Randomize order")
                enabled: Playlist.count > 1
                onTriggered: Playlist.randomize()
            }
        }

        Rectangle {
            id: separator
            x: 1
            y: root.headerHeight
            width: parent.width - 2
            height: 1
            color: Theme.border
        }

        // --- the rows -------------------------------------------------------------------------
        ListView {
            id: list
            x: 4
            y: root.headerHeight + 3
            width: parent.width - 8
            height: root.listHeight
            clip: true
            model: Playlist
            // A drag of the pointer moves rows, it does not scroll: the wheel and the scroll bar do.
            interactive: false
            boundsBehavior: Flickable.StopAtBounds
            reuseItems: false
            activeFocusOnTab: true
            currentIndex: -1

            Accessible.role: Accessible.List
            Accessible.name: qsTr("Playlist")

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
                required property string path
                required property real duration
                required property bool selected
                required property bool current

                width: ListView.view.width
                height: root.rowHeight

                readonly property bool cursor: list.activeFocus && list.currentIndex === index

                Accessible.role: Accessible.ListItem
                Accessible.name: (index + 1) + ". " + title
                Accessible.selected: selected

                Rectangle {
                    anchors.fill: parent
                    anchors.rightMargin: scrollBar.visible ? 8 : 0
                    radius: 4
                    color: row.selected ? Qt.alpha(Theme.accent, 0.22)
                        : (rowHover.hovered ? Theme.hover : "transparent")
                    border.width: row.cursor ? 2 : 0
                    border.color: Theme.focusRing
                }
                // Marks the loaded track in the margin as well as by colour.
                Rectangle {
                    visible: row.current
                    x: 2
                    anchors.verticalCenter: parent.verticalCenter
                    width: 3
                    height: parent.height - 8
                    radius: 1.5
                    color: Theme.accent
                }

                Text {
                    id: number
                    x: 10
                    width: 30
                    anchors.verticalCenter: parent.verticalCenter
                    horizontalAlignment: Text.AlignRight
                    text: (row.index + 1) + "."
                    color: row.current ? Theme.accent : Theme.textMuted
                    font.family: Theme.fontFamilyDigital
                    font.pixelSize: 11
                }
                Text {
                    id: time
                    anchors {
                        right: parent.right
                        rightMargin: scrollBar.visible ? 14 : 8
                        verticalCenter: parent.verticalCenter
                    }
                    text: root.formatDuration(row.duration)
                    color: row.current ? Theme.accent : Theme.textMuted
                    font.family: Theme.fontFamilyDigital
                    font.pixelSize: 11
                }
                CoverImage {
                    id: thumb
                    anchors {
                        left: number.right
                        leftMargin: 8
                        verticalCenter: parent.verticalCenter
                    }
                    width: 18
                    height: 18
                    path: row.path
                }
                Text {
                    anchors {
                        left: thumb.right
                        leftMargin: 8
                        right: time.left
                        rightMargin: 10
                        verticalCenter: parent.verticalCenter
                    }
                    elide: Text.ElideRight
                    text: row.title
                    color: row.current ? Theme.accent : Theme.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 12
                    font.weight: row.current ? Font.DemiBold : Font.Normal
                }

                HoverHandler {
                    id: rowHover
                    cursorShape: Qt.ArrowCursor
                }
            }

            // --- pointer ------------------------------------------------------------------------
            // One handler per combination of Ctrl and Shift: a TapHandler does not report the modifiers of
            // the click, but it can be limited to an exact combination of them.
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

            DragHandler {
                id: dragHandler
                acceptedButtons: Qt.LeftButton
                target: null
                grabPermissions: PointerHandler.CanTakeOverFromAnything

                onActiveChanged: {
                    if (active) {
                        const pressed = root.rowAt(root.listY(centroid.scenePressPosition))
                        if (pressed < 0)
                            return
                        list.forceActiveFocus()
                        // Dragging a row that is not selected drags that row alone.
                        if (!Playlist.selectedRows().includes(pressed)) {
                            list.currentIndex = pressed
                            Playlist.click(pressed, false, false)
                        }
                        root.pointerY = root.listY(centroid.scenePosition)
                        root.dragging = true
                    } else if (root.dragging) {
                        const slot = root.dropSlot
                        root.dragging = false
                        Playlist.moveSelectedTo(slot)
                    }
                }
                onCentroidChanged: {
                    if (root.dragging)
                        root.pointerY = root.listY(centroid.scenePosition)
                }
            }

            WheelHandler {
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onWheel: event => {
                    const delta = event.pixelDelta.y !== 0 ? event.pixelDelta.y : event.angleDelta.y / 120 * root.rowHeight * 3
                    list.contentY = Math.max(0, Math.min(list.contentHeight - list.height, list.contentY - delta))
                }
            }

            // --- keyboard -----------------------------------------------------------------------
            // A focused list keeps the keys it uses, whatever window-wide shortcut (volume…) they also are.
            Keys.onShortcutOverride: event => {
                switch (event.key) {
                case Qt.Key_Up:
                case Qt.Key_Down:
                case Qt.Key_PageUp:
                case Qt.Key_PageDown:
                case Qt.Key_Home:
                case Qt.Key_End:
                case Qt.Key_Delete:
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
                const from = list.currentIndex < 0 ? (event.key === Qt.Key_Up ? Playlist.count : -1) : list.currentIndex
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
                    root.moveCursor(Playlist.count - 1, extend)
                    break
                case Qt.Key_Return:
                case Qt.Key_Enter:
                    if (list.currentIndex >= 0)
                        PlayerController.playIndex(list.currentIndex)
                    break
                case Qt.Key_Delete:
                    Playlist.removeSelected()
                    list.currentIndex = Math.min(list.currentIndex, Playlist.count - 1)
                    break
                case Qt.Key_Escape:
                    Playlist.clearSelection()
                    break
                case Qt.Key_A:
                    if (event.modifiers & Qt.ControlModifier)
                        Playlist.selectAll()
                    else
                        event.accepted = false
                    break
                default:
                    event.accepted = false
                }
            }

            // --- drag feedback ------------------------------------------------------------------
            // Where the rows would land.
            Rectangle {
                visible: root.dragging
                x: 2
                width: list.width - 4
                y: root.dropSlot * root.rowHeight - list.contentY - height / 2
                height: 2
                radius: 1
                color: Theme.accent
            }
            // What is being carried, under the pointer.
            Rectangle {
                visible: root.dragging
                x: 24
                y: root.pointerY - height / 2
                width: Math.min(list.width - 48, carried.implicitWidth + 16)
                height: root.rowHeight
                radius: 4
                color: Theme.solidTint
                border.width: 1
                border.color: Theme.accent
                opacity: 0.92

                Text {
                    id: carried
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    text: root.trackCount(Playlist.selectedCount)
                    color: Theme.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                }
            }

            // Scrolls while the pointer is held near the top or the bottom edge.
            Timer {
                interval: 30
                repeat: true
                running: root.dragging
                onTriggered: {
                    const edge = 24
                    let step = 0
                    if (root.pointerY < edge)
                        step = -Math.ceil((edge - root.pointerY) / 4)
                    else if (root.pointerY > list.height - edge)
                        step = Math.ceil((root.pointerY - (list.height - edge)) / 4)
                    if (step !== 0)
                        list.contentY = Math.max(0, Math.min(Math.max(0, list.contentHeight - list.height), list.contentY + step))
                }
            }
        }

        // --- footer: how many tracks (or how many are selected), and how long they last ---------------
        Item {
            id: footer
            x: 12
            y: root.headerHeight + 3 + root.listHeight
            width: parent.width - 24
            height: root.footerHeight

            Text {
                id: countLabel
                anchors {
                    left: parent.left
                    right: totalLabel.left
                    rightMargin: 8
                    verticalCenter: parent.verticalCenter
                }
                elide: Text.ElideRight
                text: Playlist.selectedCount > 0
                    ? qsTr("%1 of %2 selected").arg(Playlist.selectedCount).arg(Playlist.count)
                    : root.trackCount(Playlist.count)
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: 11
            }
            Text {
                id: totalLabel
                anchors {
                    right: parent.right
                    verticalCenter: parent.verticalCenter
                }
                text: root.formatTotal(Playlist.totalSeconds, Playlist.totalComplete)
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: 11
            }
        }

        Text {
            visible: Playlist.count === 0
            x: 16
            y: root.headerHeight + 3
            width: parent.width - 32
            height: root.listHeight
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.Wrap
            text: qsTr("The playlist is empty.")
            color: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: 12
        }
    }
}

import QtQuick
import QtQuick.Controls.Basic
import Pulse.Ui

// One of the small lists of the library module (the sources, the artists, the albums): a title and one row
// per entry, the first of which stands for "all". The row that is chosen is `currentRow`; a click (or ↑ / ↓ /
// Home / End on a focused list) asks for another with `rowChosen(row)`: the pane owns no state, the controller
// answers by changing `currentRow`.
//
//   ARTIST
//   All artists                     1234
//   ABBA                              48
//   Unknown artist                     3
//
// The model's roles are those of `LibraryEntryModel`: kind ("all" / "unknown" / "item"), label, detail, tracks.
Item {
    id: root

    property string title: ""
    property var model: null
    property int currentRow: 0
    // What the "all" and "unknown" rows say (the model only says which rows they are).
    property string allText: ""
    property string unknownText: ""
    // What the smart-view rows say, by the view's key ("recent", "most", "never", "history", "duplicates", "missing").
    property var viewTexts: ({})
    // Items (not the "all" row) are shown indented, like the children of a tree.
    property bool indented: false
    // The accessible name of the list.
    property string accessibleName: title

    readonly property int rowHeight: 20
    readonly property int titleHeight: 18

    signal rowChosen(int row)
    // The Delete key on the chosen row (the sources pane removes a folder with it).
    signal deleteRequested(int row)

    // For the tests.
    property alias list: list

    function rowText(kind, label, key) {
        if (kind === "view")
            return viewTexts[key] !== undefined ? viewTexts[key] : key
        return kind === "all" ? allText : (kind === "unknown" ? unknownText : label)
    }

    function choose(row) {
        const count = list.count
        if (count > 0)
            root.rowChosen(Math.max(0, Math.min(count - 1, row)))
    }

    Rectangle {
        anchors.fill: parent
        radius: 6
        color: Theme.insetTint
        border.width: 1
        border.color: list.activeFocus ? Theme.focusRing : Theme.border
    }

    Text {
        id: heading
        x: 8
        height: root.titleHeight
        width: parent.width - 16
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        text: root.title.toUpperCase()
        color: Theme.textMuted
        font.family: Theme.fontFamily
        font.pixelSize: 9
        font.weight: Font.DemiBold
        font.letterSpacing: 1.1
    }

    ListView {
        id: list
        x: 2
        y: root.titleHeight
        width: parent.width - 4
        height: parent.height - root.titleHeight - 2
        clip: true
        model: root.model
        boundsBehavior: Flickable.StopAtBounds
        reuseItems: false
        activeFocusOnTab: true
        // The chosen row is drawn by its delegate (a binding on `currentIndex` would not survive the keyboard).
        highlightFollowsCurrentItem: false

        Accessible.role: Accessible.List
        Accessible.name: root.accessibleName

        ScrollBar.vertical: ScrollBar {
            id: scrollBar
            policy: list.contentHeight > list.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
            implicitWidth: 5
            contentItem: Rectangle {
                implicitWidth: 5
                radius: 2.5
                color: scrollBar.pressed ? Theme.accent : Theme.textMuted
                opacity: scrollBar.hovered || scrollBar.pressed ? 0.8 : 0.4
            }
            background: Item {}
        }

        // Keep the chosen row in view when the choice is made elsewhere (a reload, the keyboard).
        Connections {
            target: root
            function onCurrentRowChanged() {
                if (root.currentRow >= 0 && root.currentRow < list.count)
                    list.positionViewAtIndex(root.currentRow, ListView.Contain)
            }
        }

        delegate: Item {
            id: row
            required property int index
            required property string kind
            required property string label
            required property string key
            required property string detail
            required property int tracks
            required property int year

            readonly property bool chosen: index === root.currentRow

            width: ListView.view.width
            height: root.rowHeight

            Accessible.role: Accessible.ListItem
            Accessible.name: root.rowText(kind, label, key) + ", " + tracks
            Accessible.selected: chosen

            Rectangle {
                anchors.fill: parent
                anchors.rightMargin: scrollBar.visible ? 7 : 0
                radius: 4
                color: row.chosen ? Qt.alpha(Theme.accent, 0.22) : (rowHover.hovered ? Theme.hover : "transparent")
            }
            Text {
                id: count
                anchors {
                    right: parent.right
                    rightMargin: scrollBar.visible ? 12 : 6
                    verticalCenter: parent.verticalCenter
                }
                text: row.tracks
                color: Theme.textMuted
                font.family: Theme.fontFamilyDigital
                font.pixelSize: 10
            }
            Text {
                anchors {
                    left: parent.left
                    leftMargin: 6 + (root.indented && row.kind !== "all" ? 10 : 0)
                    right: count.left
                    rightMargin: 6
                    verticalCenter: parent.verticalCenter
                }
                elide: Text.ElideRight
                text: root.rowText(row.kind, row.label, row.key) + (row.year > 0 ? "  (" + row.year + ")" : "")
                color: row.kind === "item" || row.kind === "view" ? Theme.text : (row.chosen ? Theme.text : Theme.textMuted)
                font.family: Theme.fontFamily
                font.pixelSize: 11
                font.weight: row.chosen ? Font.DemiBold : Font.Normal
                font.italic: row.kind === "unknown"
            }

            HoverHandler {
                id: rowHover
            }
            TapHandler {
                acceptedButtons: Qt.LeftButton
                onTapped: {
                    list.forceActiveFocus()
                    root.rowChosen(row.index)
                }
            }
            PulseToolTip {
                visible: rowHover.hovered && row.detail !== ""
                text: row.detail
            }
        }

        // A focused list keeps the arrows: they change the choice, whatever window-wide shortcut they are.
        Keys.onShortcutOverride: event => {
            switch (event.key) {
            case Qt.Key_Up:
            case Qt.Key_Down:
            case Qt.Key_Home:
            case Qt.Key_End:
            case Qt.Key_Delete:
                event.accepted = true
                break
            }
        }
        Keys.onPressed: event => {
            event.accepted = true
            switch (event.key) {
            case Qt.Key_Up:
                root.choose(root.currentRow - 1)
                break
            case Qt.Key_Down:
                root.choose(root.currentRow + 1)
                break
            case Qt.Key_Home:
                root.choose(0)
                break
            case Qt.Key_End:
                root.choose(list.count - 1)
                break
            case Qt.Key_Delete:
                root.deleteRequested(root.currentRow)
                break
            default:
                event.accepted = false
            }
        }
    }
}

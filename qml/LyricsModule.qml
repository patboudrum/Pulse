import QtQuick
import QtQuick.Controls.Basic
import Pulse.Ui

// The lyrics of the track that is loaded.
//
//   LYRICS                                         [⌃] [×]     ← ModuleHeader
//                  …the line before                            ← synchronised lyrics: the line being sung is in the
//                  THE LINE BEING SUNG                           accent colour and kept in the middle; click a line
//                  …the line to come                             to play from there
//   Synchronized · .lrc file                                    ← the footer: what the lyrics are and where they came from
//
// Two shapes. `side` (the default window: the column to the right of the module stack, under the album art): as tall as
// the owner makes it (`height`), at least `minListHeight` of list, so it fills what the stack leaves free and the window
// is not made taller by it. Not `side` (a window of its own, detached layout): a list of 170 px that grows with the
// window.
//
// Plain lyrics (a text without time stamps) are listed as written, and scroll like any list. A track without any says
// so ("No lyrics found") and where they are looked for: the tags, a `.lrc` file or a `.txt` file next to the track.
// When the user allowed it (Options ▸ Online lookup, off by default) a track without lyrics of its own is looked up on
// the Internet: the module says it is looking, and, when it fails, why. Lyrics found there say so in the footer.
//
// The lyrics, the line being sung and where they came from are `Lyrics`' (`LyricsController`, which follows the player
// and reads the files); the module owns no state. It tells `Lyrics` that it is looking (`enabled`) only while it is shown
// and not rolled up: a hidden module reads nothing.
//
// A strip on top (`ModuleHeader`) names the module and rolls it up ("shade") or hides it, as in the other modules.
Item {
    id: root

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
    // The narrow column beside the stack (see above); the owner sets it and gives the module its height.
    property bool side: false
    // Height the window has been given beyond the stack's (only a window of its own can be made taller): the list
    // grows by that much. `Main.qml` sets it from the window's size.
    property int extraHeight: 0

    // No menu, no field: nothing for the window's bare-key shortcuts to leave alone.
    readonly property bool popupOpen: false

    readonly property int margin: side ? 6 : 12
    readonly property int footerHeight: 20
    // The list's own room in the panel (its frame, the footer) and the least list there is beside the stack.
    readonly property int panelPadding: footerHeight + 14
    readonly property int minListHeight: 120
    readonly property int listHeight: side ? Math.max(minListHeight, height - moduleHeader.implicitHeight - 8 - panelPadding)
                                           : 170 + extraHeight

    // What is loaded: nothing loaded, nothing to look for.
    readonly property bool hasTrack: PlayerController.hasMedia

    // "Synchronized · .lrc file" (nothing when there are no lyrics).
    readonly property string sourceText: {
        if (!Lyrics.found)
            return ""
        const kind = Lyrics.synced ? qsTr("Synchronized") : qsTr("Plain text")
        const from = Lyrics.source === "lrc" ? qsTr(".lrc file")
                   : Lyrics.source === "txt" ? qsTr(".txt file")
                   : Lyrics.source === "online" ? qsTr("online (LRCLIB)")
                   : qsTr("tags")
        return kind + " · " + from
    }

    // What the empty state adds under "No lyrics found".
    readonly property string hintText: {
        if (Lyrics.onlineState === "notfound")
            return qsTr("Not found online either.")
        if (Lyrics.onlineState === "failed")
            return qsTr("The online service could not be reached.")
        if (Lyrics.onlineState === "untagged")
            return qsTr("Looking up lyrics online needs a title and an artist in the tags.")
        if (!Lyrics.onlineEnabled)
            return qsTr("Lyrics are read from the tags, or from a .lrc or .txt file next to the track. Options ▸ Online lookup can look them up on the Internet.")
        return qsTr("Lyrics are read from the tags, or from a .lrc or .txt file next to the track.")
    }
    readonly property bool searchingOnline: Lyrics.onlineState === "searching"

    // For the tests.
    property alias moduleHeader: moduleHeader
    property alias list: list
    property alias panel: panel
    property alias sourceLabel: sourceLabel
    property alias emptyLabel: emptyLabel
    property alias hintLabel: hintLabel

    // Beside the stack this is the least the module needs; its `height` is what the column gives it.
    implicitHeight: moduleHeader.implicitHeight + (shaded ? 0 : (side ? minListHeight : 170 + extraHeight) + panelPadding + 8)

    // Only a module that is shown (and open) makes the controller read the files.
    Binding {
        target: Lyrics
        property: "enabled"
        value: root.visible && !root.shaded
    }

    // Other lyrics (a new track, or the same ones found at last) start again from the top. Once the rows are in: the
    // view only knows how far "the top" is after it has laid them out.
    Connections {
        target: Lyrics
        function onLyricsChanged() { Qt.callLater(root.toTop) }
    }
    function toTop() {
        list.positionViewAtIndex(0, ListView.Beginning)
    }

    ModuleHeader {
        id: moduleHeader
        anchors {
            top: parent.top
            left: parent.left
            right: parent.right
        }
        title: qsTr("Lyrics")
        shaded: root.shaded
        free: root.free
        margin: root.margin
        onShadeToggled: root.shadeToggled()
        onCloseRequested: root.closeRequested()
        onMoveStarted: root.moveStarted()
        onMoveDelta: dy => root.moveDelta(dy)
        onMoveFinished: root.moveFinished()
        onMoveStepped: (dx, dy, alone) => root.moveStepped(dx, dy, alone)
        stepsEnabled: root.free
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
        height: root.listHeight + root.panelPadding
        radius: Theme.cornerRadius - 4
        color: Theme.insetTint
        border.width: 1
        border.color: Theme.border

        ListView {
            id: list
            x: 4
            y: 4
            width: parent.width - 8
            height: root.listHeight
            clip: true
            visible: Lyrics.found
            model: Lyrics.model
            boundsBehavior: Flickable.StopAtBounds
            reuseItems: false
            // Synchronised lyrics: the line being sung stays in the middle of the list (the view is moved to it
            // when it changes; the pointer can still scroll in between).
            currentIndex: Lyrics.synced ? Lyrics.activeLine : -1
            highlightRangeMode: ListView.ApplyRange
            preferredHighlightBegin: height / 2 - 16
            preferredHighlightEnd: height / 2 + 16
            highlightMoveDuration: Theme.animationMs > 0 ? 300 : 0
            highlightFollowsCurrentItem: true
            highlight: Item {}

            Accessible.role: Accessible.List
            Accessible.name: qsTr("Lyrics")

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
                required property string text
                readonly property bool active: Lyrics.synced && index === Lyrics.activeLine

                width: ListView.view.width
                // A gap between verses (or an instrumental part) is a short blank, not a line's height.
                implicitHeight: text === "" ? 14 : label.implicitHeight + 8
                height: implicitHeight

                Accessible.role: Accessible.ListItem
                Accessible.name: text

                Text {
                    id: label
                    x: 14
                    y: 4
                    width: parent.width - 28 - (scrollBar.visible ? 6 : 0)
                    text: row.text
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    color: row.active ? Theme.accent : (Lyrics.synced ? Theme.textMuted : Theme.text)
                    font.family: Theme.fontFamily
                    font.pixelSize: row.active ? 15 : 14
                    font.weight: row.active ? Font.DemiBold : Font.Normal
                }

                TapHandler {
                    enabled: Lyrics.synced && row.text !== ""
                    cursorShape: Qt.PointingHandCursor
                    onTapped: Lyrics.seekToLine(row.index)
                }
            }
        }

        // Nothing to show: no track, or a track without lyrics.
        Column {
            id: emptyState
            visible: !Lyrics.found
            anchors.centerIn: parent
            width: parent.width - 40
            spacing: 6

            Text {
                id: emptyLabel
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: !root.hasTrack ? qsTr("No track loaded")
                      : (Lyrics.loading ? "" : (root.searchingOnline ? qsTr("Looking for the lyrics online…") : qsTr("No lyrics found")))
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: 13
            }
            Text {
                id: hintLabel
                width: parent.width
                visible: root.hasTrack && !Lyrics.loading && !root.searchingOnline
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: root.hintText
                color: Theme.textMuted
                opacity: 0.7
                font.family: Theme.fontFamily
                font.pixelSize: 11
            }
        }

        Text {
            id: sourceLabel
            anchors {
                left: parent.left
                leftMargin: 10
                right: parent.right
                rightMargin: 10
                bottom: parent.bottom
                bottomMargin: 4
            }
            text: root.sourceText
            elide: Text.ElideRight
            color: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: 11
        }
    }
}

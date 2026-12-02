import QtQuick
import Pulse.Ui

// The cover of the track that is loaded, with what the tags say about it. Two shapes:
//
//   `side` (the default window: a panel to the right of the module stack, so it does not make the window taller; the
//   lyrics go under it in the same column)
//
//   ALBUM ART        [⌃] [×]
//   ┌────────────────────┐
//   │ ┌────────────────┐ │
//   │ │     cover      │ │
//   │ └────────────────┘ │
//   │ Bohemian Rhapsody  │
//   │ Queen              │
//   │ A Night at the Opera│
//   └────────────────────┘
//
//   not `side` (a window of its own, detached layout): the cover on the left, the text beside it; the window can be
//   made taller and the picture grows with it.
//
// The picture is the one in the file's tags, or `cover.jpg` / `folder.jpg` / `front.png` next to it; a track without
// one shows an empty frame that says so, or, when the user allowed it (Options ▸ Online lookup), the cover found on
// the Internet (`OnlineCover`: it only looks while the module is shown). It follows the player's loaded track (`PlayerController`); the module owns
// no state. In a window of its own (detached layout) it can be made taller, and the picture grows with it.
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
    // The narrow panel beside the stack (see above); the owner sets it. Its width is the owner's too.
    property bool side: false
    // Height the window has been given beyond the stack's (only a window of its own can be made taller): the
    // picture grows by that much. `Main.qml` sets it from the window's size.
    property int extraHeight: 0

    // No dialog, no text field: nothing for the window's bare-key shortcuts to leave alone.
    readonly property bool popupOpen: false

    readonly property int margin: side ? 6 : 12
    readonly property int pad: 10
    // Beside the stack the picture is as wide as the panel allows; in a window of its own it is 150 px and grows
    // with the window's height.
    // (The column is wider when the lyrics are shown too: the cover stops growing at 200 px, centred, so that the lyrics
    // keep the height.)
    readonly property int coverSize: side ? Math.max(60, Math.min(200, width - 2 * margin - 2 * pad)) : 150 + extraHeight

    // What is loaded: the file whose cover is shown. Nothing loaded, nothing shown.
    readonly property string path: PlayerController.hasMedia ? PlayerController.source : ""

    // For the tests.
    property alias moduleHeader: moduleHeader
    property alias cover: cover
    property alias titleLabel: titleLabel
    property alias panel: panel

    implicitHeight: moduleHeader.implicitHeight + (shaded ? 0 : panel.height + 8)

    // Only a module that is shown (and open) lets the controller look a cover up online (when that is allowed).
    Binding {
        target: OnlineCover
        property: "enabled"
        value: root.visible && !root.shaded
    }

    // What the empty frame says: no cover, and what the online lookup (when it is on) made of it.
    readonly property string emptyText: path === "" ? ""
        : OnlineCover.state === "searching" ? qsTr("Looking for the cover online…")
        : OnlineCover.state === "failed" ? qsTr("No cover found (the online service could not be reached)")
        : OnlineCover.state === "untagged" ? qsTr("No cover found (no album tag to look it up with)")
        : qsTr("No cover found")

    ModuleHeader {
        id: moduleHeader
        anchors {
            top: parent.top
            left: parent.left
            right: parent.right
        }
        title: qsTr("Album art")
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
        height: root.side ? root.pad + root.coverSize + 10 + texts.height + root.pad : root.coverSize + 2 * root.pad
        radius: Theme.cornerRadius - 4
        color: Theme.insetTint
        border.width: 1
        border.color: Theme.border

        CoverImage {
            id: cover
            x: root.side ? Math.round((panel.width - root.coverSize) / 2) : root.pad
            y: root.pad
            width: root.coverSize
            height: root.coverSize
            path: root.path
            showIcon: true
            fillMode: Image.PreserveAspectFit
            fallback: OnlineCover.url
            emptyText: root.emptyText
            // The loaded track changes: its cover is asked for again, never taken from Qt's cache.
            cache: false
        }

        // Placed by coordinates, not anchors: an anchor that is set to `undefined` is not taken back, and the text
        // changes place when the module goes from a window of its own to the side panel and back.
        Column {
            id: texts
            x: root.side ? root.pad : cover.x + cover.width + 14
            y: root.side ? cover.y + cover.height + 10 : Math.round((panel.height - height) / 2)
            width: panel.width - x - root.pad - (root.side ? 0 : 4)
            spacing: 4

            Text {
                id: titleLabel
                width: parent.width
                visible: root.path !== ""
                text: PlayerController.title
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: 15
                font.weight: Font.DemiBold
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
            Text {
                id: artistLabel
                width: parent.width
                visible: root.path !== "" && text !== ""
                text: PlayerController.artist
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: 12
                elide: Text.ElideRight
            }
            Text {
                id: albumLabel
                width: parent.width
                visible: root.path !== "" && text !== ""
                text: PlayerController.album
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: 12
                elide: Text.ElideRight
            }
            Text {
                id: idleLabel
                width: parent.width
                visible: root.path === ""
                text: qsTr("No track loaded")
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: 12
            }
        }
    }
}

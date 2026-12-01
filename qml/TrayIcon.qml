import QtQuick
import Pulse.Settings
import Pulse.Ui

// The notification-area icon (the tray) and its menu:
//
//   Queen — Bohemian Rhapsody      ← what is playing (greyed: a label)
//   ───────────────
//   Pause / Play
//   Previous
//   Next
//   ───────────────
//   Hide PULSE / Show PULSE
//   ───────────────
//   Quit
//
// A click shows / hides the window, a middle click plays / pauses. The icon is the desktop's: a
// StatusNotifierItem on Linux (`SystemTray`, C++: KDE Plasma, GNOME with AppIndicator, Xfce…), Qt Labs
// Platform's tray icon on Windows (`TrayBackendWindows.qml`). What it means for the windows — hidden into the
// icon, "close hides" — is `Tray` (C++), which is also told whether there is a notification area at all:
// without one nothing could bring a hidden window back, so nothing is ever hidden (ADR-0045).
Item {
    id: root

    // Which backend is used; a property so that the tests can pick the portable one on any platform.
    property bool windows: Qt.platform.os === "windows"
    property alias portable: portable

    readonly property bool playing: PlayerController.state === PlayerController.Playing
    readonly property string trackText: !PlayerController.hasMedia ? ""
        : PlayerController.artist.length > 0 ? PlayerController.artist + " — " + PlayerController.title
        : PlayerController.title
    readonly property string tooltip: trackText.length > 0 ? trackText : "PULSE"
    readonly property url iconSource: "qrc:/qt/qml/Pulse/Ui/icons/app/pulse.png"

    // The menu, in order. `id` is what `trigger` gets back.
    readonly property var items: [
        { id: "track", text: trackText, enabled: false, visible: trackText.length > 0 },
        { separator: true, visible: trackText.length > 0 },
        { id: "playpause", text: playing ? qsTr("Pause") : qsTr("Play") },
        { id: "previous", text: qsTr("Previous") },
        { id: "next", text: qsTr("Next") },
        { separator: true },
        { id: "showhide", text: Tray.windowHidden ? qsTr("Show PULSE") : qsTr("Hide PULSE") },
        { separator: true },
        { id: "quit", text: qsTr("Quit") }
    ]

    // A notification about the track that began (`TrackNotifier` decides when). On Linux the application hands it to
    // the desktop's notification server itself; on Windows it is a message of the tray icon, so it needs the icon.
    function notify(title, body) {
        if (windows && windowsBackend.item !== null)
            windowsBackend.item.notify(title, body.replace("\n", " — "))
    }
    Connections {
        target: TrackNotifier
        function onNotificationRequested(title, body, artFile) { root.notify(title, body) }
    }

    // A menu entry was picked.
    function trigger(id) {
        if (id === "playpause")
            PlayerController.togglePlayPause()
        else if (id === "previous")
            PlayerController.previous()
        else if (id === "next")
            PlayerController.next()
        else if (id === "showhide")
            Tray.toggleWindow()
        else if (id === "quit")
            Tray.quit()
    }

    // The icon was clicked (a double click comes with its own click first: it is ignored).
    function click() {
        Tray.toggleWindow()
    }
    function middleClick() {
        PlayerController.togglePlayPause()
    }

    // Whether the desktop has a notification area, told to `Tray` (which decides what is hidden).
    Binding {
        target: Tray
        property: "available"
        value: root.windows ? (windowsBackend.item !== null && windowsBackend.item.available) : portable.available
    }

    SystemTray {
        id: portable
        visible: !root.windows && Tray.iconWanted
        tooltip: root.tooltip
        iconSource: root.iconSource
        items: root.items
        onActivated: root.click()
        onMiddleClicked: root.middleClick()
        onItemTriggered: id => root.trigger(id)
    }

    // Windows: the tray icon of Qt Labs Platform (the shell draws the menu). Only loaded there: the module
    // is not needed — nor looked for — anywhere else.
    Loader {
        id: windowsBackend
        active: root.windows
        source: "TrayBackendWindows.qml"
    }
    Binding {
        target: windowsBackend.item
        property: "visible"
        value: Tray.iconWanted
        when: windowsBackend.item !== null
    }
    Binding {
        target: windowsBackend.item
        property: "tooltip"
        value: root.tooltip
        when: windowsBackend.item !== null
    }
    Binding {
        target: windowsBackend.item
        property: "iconSource"
        value: root.iconSource
        when: windowsBackend.item !== null
    }
    Binding {
        target: windowsBackend.item
        property: "items"
        value: root.items
        when: windowsBackend.item !== null
    }
    Connections {
        target: windowsBackend.item
        ignoreUnknownSignals: true
        function onClicked() { root.click() }
        function onMiddleClicked() { root.middleClick() }
        function onItemTriggered(id) { root.trigger(id) }
    }
}

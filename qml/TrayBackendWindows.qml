import QtQuick
import QtQml.Models
import Qt.labs.platform as Platform

// The notification-area icon on Windows (Qt Labs Platform: the shell's own icon and menu), behind the same few
// properties as the C++ `SystemTray` used elsewhere: `TrayIcon.qml` loads this file only there. The menu is
// rebuilt when `items` changes (it is a handful of entries).
Platform.SystemTrayIcon {
    id: root

    property var items: []
    property url iconSource

    signal clicked
    signal middleClicked
    signal itemTriggered(string id)

    icon.source: iconSource

    // A message from the shell (a balloon, which Windows 10 / 11 shows as a notification), if the icon is up.
    function notify(title, text) {
        if (visible && supportsMessages)
            showMessage(title, text, Platform.SystemTrayIcon.Information, 5000)
    }

    onActivated: reason => {
        if (reason === Platform.SystemTrayIcon.Trigger)
            root.clicked()
        else if (reason === Platform.SystemTrayIcon.MiddleClick)
            root.middleClicked()
    }

    menu: Platform.Menu {
        id: menu

        Instantiator {
            model: root.items
            delegate: Platform.MenuItem {
                required property var modelData
                text: modelData.text !== undefined ? modelData.text : ""
                enabled: modelData.enabled !== false
                visible: modelData.visible !== false
                separator: modelData.separator === true
                onTriggered: root.itemTriggered(modelData.id)
            }
            onObjectAdded: (index, object) => menu.insertItem(index, object)
            onObjectRemoved: (index, object) => menu.removeItem(object)
        }
    }
}

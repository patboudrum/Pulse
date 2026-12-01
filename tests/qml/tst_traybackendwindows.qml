// The Windows tray backend (Qt Labs Platform) behind the same few properties as the C++ `SystemTray`. It is only
// loaded on Windows, but the file is tested wherever Qt Labs Platform exists: it must load, rebuild its menu from
// `items`, and turn the shell's reasons into its own signals. (There is no notification area offscreen: the icon
// logs that it has no native implementation.)
import QtQuick
import QtTest
import Qt.labs.platform as Platform

TestCase {
    id: tc
    name: "TrayBackendWindows"; when: windowShown; width: 200; height: 100; visible: true

    TrayBackendWindows {
        id: backend
    }

    SignalSpy { id: clicked; target: backend; signalName: "clicked" }
    SignalSpy { id: middle; target: backend; signalName: "middleClicked" }
    SignalSpy { id: triggered; target: backend; signalName: "itemTriggered" }

    function test_theMenuFollowsTheItems() {
        backend.items = [{ id: "a", text: "A" }, { separator: true }, { id: "b", text: "B", enabled: false }]
        compare(backend.menu.items.length, 3)
        compare(backend.menu.items[0].text, "A")
        compare(backend.menu.items[1].separator, true)
        compare(backend.menu.items[2].enabled, false)
        backend.items = [{ id: "c", text: "C" }]
        compare(backend.menu.items.length, 1)
        compare(backend.menu.items[0].text, "C")
    }

    function test_anEntryReportsItsId() {
        backend.items = [{ id: "a", text: "A" }, { id: "b", text: "B" }]
        backend.menu.items[1].triggered()
        compare(triggered.count, 1)
        compare(triggered.signalArguments[0][0], "b")
    }

    function test_theShellsClicksBecomeOurSignals() {
        backend.activated(Platform.SystemTrayIcon.Trigger)
        compare(clicked.count, 1)
        backend.activated(Platform.SystemTrayIcon.MiddleClick)
        compare(middle.count, 1)
        backend.activated(Platform.SystemTrayIcon.DoubleClick)
        backend.activated(Platform.SystemTrayIcon.Context)
        compare(clicked.count, 1)
        compare(middle.count, 1)
    }

    // Phase 10.4: a message of the icon. With no notification area (offscreen) there is nothing to show it in: the
    // call must simply be harmless.
    function test_aMessageWithoutAShellIsHarmless() {
        backend.visible = true
        backend.notify("Title", "Artist — Album")
        backend.visible = false
        backend.notify("Title", "Artist — Album")
    }
}

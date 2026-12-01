pragma Singleton
import QtQuick

// Test double of the C++ `TrackNotifier`: the signal the Windows tray icon listens to.
QtObject {
    property bool enabled: false
    signal notificationRequested(string title, string body, string artFile)
}

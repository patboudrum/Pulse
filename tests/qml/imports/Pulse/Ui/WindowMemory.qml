pragma Singleton
import QtQuick

// Test double of the C++ singleton: only what the QML under test reads.
QtObject {
    property bool positioning: true
}

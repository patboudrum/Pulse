pragma Singleton
import QtQuick
// Stand-in for the C++ `OnlineCover` singleton: what a test puts in `url` and `state`; a log of what the module asks for.
QtObject {
    property bool enabled: false
    property bool onlineEnabled: false
    property string url: ""
    // "", "searching", "notfound", "failed", "untagged"
    property string state: ""
}

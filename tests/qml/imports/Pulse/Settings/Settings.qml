pragma Singleton
import QtQuick
QtObject {
    property int visualization: 0
    property bool showRemainingTime: false
    property bool reduceTransparency: false
    property bool equalizerVisible: true
    property bool playlistVisible: true
    property bool equalizerShaded: false
    property bool playlistShaded: false
    property bool libraryVisible: false
    property bool libraryShaded: false
    property string layoutMode: "stacked"
    property var moduleOrder: ["equalizer", "playlist", "library"]
}

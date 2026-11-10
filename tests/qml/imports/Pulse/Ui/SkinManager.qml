pragma Singleton
import QtQuick
QtObject {
    property var skins: []
    property string activeSkin: "a"
    property string failedSkin: ""
    property string failedReason: ""
    property string userDir: "/home/me/.local/share/pulse/skins"
    property int revision: 0
    property int rescans: 0
    property int folderOpens: 0
    property var applied: []
    function apply(id) { applied = applied.concat([id]); return true }
    function rescan() { rescans++ }
    function openUserFolder() { folderOpens++; return true }
}

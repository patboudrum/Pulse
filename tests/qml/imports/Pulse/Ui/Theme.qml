pragma Singleton
import QtQuick
QtObject {
    property color text: "white"
    property color textMuted: "gray"
    property color accent: "#4fd1c5"
    property color focusRing: "#88aaff"
    property color hover: "#33ffffff"
    property color pressed: "#55ffffff"
    property color border: "#33ffffff"
    property color solidTint: "#14141c"
    property color insetTint: "#33000000"
    property color glassTint: "#cc14141c"
    property int resizeGrip: 6
    property string fontFamily: "sans"
    property string fontFamilyDigital: "monospace"
    property int cornerRadius: 12
    property int animationMs: 0
    property bool reduceMotion: false
    property int skinRevision: 0
    property color danger: "#ec5a5f"
}

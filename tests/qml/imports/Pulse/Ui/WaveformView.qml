import QtQuick
// Stand-in for the C++ `WaveformView`: it draws nothing, it only carries what the module gives it.
Item {
    property var peaks: []
    property color color: "white"
    property real barWidth: 2
    property real barGap: 1
}

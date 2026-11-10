import QtQuick
import Pulse.Ui

PulseDialog {
    id: root

    title: qsTr("About PULSE")

    Text {
        width: parent.width
        text: "PULSE " + Qt.application.version
        color: Theme.accent
        font.family: Theme.fontFamily
        font.pixelSize: 20
        font.weight: Font.DemiBold
    }
    Text {
        width: parent.width
        text: qsTr("A modern music player in the spirit of the classics: stacked modules, a lively spectrum, skins.")
        color: Theme.text
        wrapMode: Text.WordWrap
        font.family: Theme.fontFamily
        font.pixelSize: 12
    }
    Item {
        width: 1
        height: 6
    }
    Text {
        width: parent.width
        text: qsTr("Free software, licensed under the GNU General Public License, version 3 or later.")
        color: Theme.textMuted
        wrapMode: Text.WordWrap
        font.family: Theme.fontFamily
        font.pixelSize: 11
    }
    Text {
        width: parent.width
        text: qsTr("Built with Qt, FFmpeg, TagLib, miniaudio and KissFFT. Icons: Lucide. Fonts: Inter and JetBrains Mono.")
        color: Theme.textMuted
        wrapMode: Text.WordWrap
        font.family: Theme.fontFamily
        font.pixelSize: 11
    }
}

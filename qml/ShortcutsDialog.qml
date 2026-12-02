import QtQuick
import Pulse.Ui

// The keyboard reference, generated from the actions themselves so it can never disagree with them.
PulseDialog {
    id: root

    required property PlayerActions actions

    title: qsTr("Keyboard shortcuts")

    // [section title, [action, …]]
    readonly property var sections: [
        { title: qsTr("Playback"), items: [actions.play, actions.pause, actions.stop, actions.previous, actions.next,
                                         actions.seekBack, actions.seekForward, actions.shuffle, actions.repeat] },
        { title: qsTr("Sound"), items: [actions.volumeUp, actions.volumeDown, actions.mute] },
        { title: qsTr("General"), items: [actions.open, actions.add, actions.openFolder, actions.addFolder, actions.savePlaylist, actions.remainingTime, actions.equalizer, actions.playlist, actions.library, actions.albumArt, actions.lyrics, actions.bigClock, actions.waveform,
                                          actions.miniPlayer, actions.minimize, actions.toggleMaximize, actions.shortcuts, actions.quit] },
        // Not actions: the keys of the controls themselves.
        { title: qsTr("Keyboard navigation"), items: [
            { label: qsTr("Next / previous control"), shortcutText: qsTr("Tab / Shift+Tab") },
            { label: qsTr("Open a menu"), shortcutText: qsTr("Alt+letter") },
            { label: qsTr("Move a module up / down"), shortcutText: qsTr("Alt+↑ / Alt+↓") },
            { label: qsTr("Move a window (separate windows)"), shortcutText: qsTr("Alt+arrows") } ] }
    ]

    Repeater {
        model: root.sections

        Column {
            id: section
            required property var modelData
            width: root.width - 2 * root.padding
            spacing: 2

            Text {
                topPadding: 6
                text: section.modelData.title
                color: Theme.accent
                font.family: Theme.fontFamily
                font.pixelSize: 11
                font.weight: Font.DemiBold
                font.capitalization: Font.AllUppercase
                font.letterSpacing: 1
            }
            Repeater {
                model: section.modelData.items

                Item {
                    id: row
                    required property var modelData
                    width: section.width
                    height: 20

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: row.modelData.label
                        color: Theme.text
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                    }
                    Text {
                        anchors {
                            right: parent.right
                            verticalCenter: parent.verticalCenter
                        }
                        text: row.modelData.shortcutText
                        color: Theme.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: 11
                    }
                }
            }
        }
    }
}

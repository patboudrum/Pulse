import QtQuick
import QtQuick.Controls.Basic
import QtQml.Models
import Pulse.Settings
import Pulse.Ui

// File · Play · Options · View · Help. Every entry is an action of `actions` (PlayerActions), so the
// menus show the same labels, shortcuts and enabled states as the keyboard and the buttons.
//
//   TODO(phase 8.3): View gets the show / hide and roll-up entries of the library module (the EQ's and the playlist's are here).
MenuBar {
    id: root

    required property PlayerActions actions
    // Any menu (or submenu) open: bare-key shortcuts must leave the keys to it.
    readonly property bool menuOpen: fileMenu.opened || playMenu.opened || optionsMenu.opened
        || viewMenu.opened || helpMenu.opened

    implicitHeight: 26
    padding: 0
    delegate: PulseMenuBarItem {}
    background: Item {}

    PulseMenu {
        id: fileMenu
        title: qsTr("&File")
        PulseMenuItem { action: root.actions.open }
        PulseMenuItem { action: root.actions.add }
        PulseMenuSeparator {}
        PulseMenuItem { action: root.actions.openFolder }
        PulseMenuItem { action: root.actions.addFolder }
        PulseMenuSeparator {}
        PulseMenuItem { action: root.actions.savePlaylist }
        PulseMenuSeparator {}
        PulseMenuItem { action: root.actions.quit }
    }

    PulseMenu {
        id: playMenu
        title: qsTr("&Play")
        PulseMenuItem { action: root.actions.play }
        PulseMenuItem { action: root.actions.pause }
        PulseMenuItem { action: root.actions.stop }
        PulseMenuItem { action: root.actions.previous }
        PulseMenuItem { action: root.actions.next }
        PulseMenuSeparator {}
        PulseMenuItem { action: root.actions.seekBack }
        PulseMenuItem { action: root.actions.seekForward }
        PulseMenuSeparator {}
        PulseMenuItem { action: root.actions.volumeUp }
        PulseMenuItem { action: root.actions.volumeDown }
        PulseMenuItem { action: root.actions.mute }
        PulseMenuSeparator {}
        PulseMenuItem { action: root.actions.shuffle }
        PulseMenuItem { action: root.actions.repeat }
    }

    PulseMenu {
        id: optionsMenu
        title: qsTr("&Options")

        PulseMenuItem { action: root.actions.remainingTime }
        PulseMenuSeparator {}

        PulseMenu {
            title: qsTr("Language")
            PulseMenuItem {
                text: qsTr("System")
                marked: LanguageManager.language === "system"
                onTriggered: LanguageManager.language = "system"
            }
            PulseMenuItem {
                text: "English"
                marked: LanguageManager.language === "en"
                onTriggered: LanguageManager.language = "en"
            }
            PulseMenuItem {
                text: "Français"
                marked: LanguageManager.language === "fr"
                onTriggered: LanguageManager.language = "fr"
            }
        }

        // The list of outputs is read when the submenu opens (devices come and go).
        PulseMenu {
            id: outputMenu
            title: qsTr("Audio output")
            onAboutToShow: PlayerController.refreshOutputDevices()

            Instantiator {
                model: PlayerController.outputDevices
                delegate: PulseMenuItem {
                    required property var modelData
                    required property int index
                    text: modelData.name
                    marked: modelData.id === PlayerController.outputDevice
                    onTriggered: PlayerController.setOutputDevice(modelData.id)
                }
                onObjectAdded: (index, object) => outputMenu.insertItem(index, object)
                onObjectRemoved: (index, object) => outputMenu.removeItem(object)
            }
        }
    }

    PulseMenu {
        id: viewMenu
        title: qsTr("&View")

        PulseMenu {
            title: qsTr("Visualization")
            PulseMenuItem {
                text: qsTr("Spectrum")
                marked: Settings.visualization === SpectrumView.Bars
                onTriggered: Settings.visualization = SpectrumView.Bars
            }
            PulseMenuItem {
                text: qsTr("Oscilloscope")
                marked: Settings.visualization === SpectrumView.Scope
                onTriggered: Settings.visualization = SpectrumView.Scope
            }
            PulseMenuItem {
                text: qsTr("Off")
                marked: Settings.visualization === SpectrumView.Off
                onTriggered: Settings.visualization = SpectrumView.Off
            }
        }
        PulseMenuItem { action: root.actions.equalizer }
        PulseMenuItem { action: root.actions.playlist }
        PulseMenuItem { action: root.actions.library }
        PulseMenuItem { action: root.actions.shadeEqualizer }
        PulseMenuItem { action: root.actions.shadePlaylist }
        PulseMenuItem { action: root.actions.shadeLibrary }
        PulseMenuItem { action: root.actions.reduceTransparency }
        PulseMenuItem { action: root.actions.skins }
        PulseMenuSeparator {}
        PulseMenuItem { action: root.actions.detached }
        PulseMenuItem { action: root.actions.miniPlayer }
        PulseMenuItem { action: root.actions.minimize }
        PulseMenuItem { action: root.actions.toggleMaximize }
    }

    PulseMenu {
        id: helpMenu
        title: qsTr("&Help")
        PulseMenuItem { action: root.actions.shortcuts }
        PulseMenuSeparator {}
        PulseMenuItem { action: root.actions.about }
    }
}

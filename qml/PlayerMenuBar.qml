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
    // Turning an online lookup ON is asked first (what is sent, to whom): the window opens the question
    // (OnlineConsentDialog); turning it off needs none. `kind` is "lyrics" or "covers".
    signal onlineConsentRequested(string kind)
    // Any menu (or submenu) open: bare-key shortcuts must leave the keys to it.
    readonly property bool menuOpen: fileMenu.opened || playMenu.opened || optionsMenu.opened
        || viewMenu.opened || helpMenu.opened

    // For the tests.
    property alias onlineLyricsItem: onlineLyricsItem
    property alias onlineCoversItem: onlineCoversItem
    property alias trayIconItem: trayIconItem
    property alias closeToTrayItem: closeToTrayItem
    property alias trackNotificationsItem: trackNotificationsItem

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

        // The size of the whole interface, on top of the desktop's own scale. Qt reads the factor once as the
        // application starts: a change is for the next start (the title says so).
        PulseMenu {
            id: interfaceSizeMenu
            title: qsTr("Interface size (next start)")
            Instantiator {
                model: Settings.interfaceScales
                delegate: PulseMenuItem {
                    required property int modelData
                    text: modelData + " %"
                    marked: Settings.interfaceScale === modelData
                    onTriggered: Settings.interfaceScale = modelData
                }
                onObjectAdded: (index, object) => interfaceSizeMenu.insertItem(index, object)
                onObjectRemoved: (index, object) => interfaceSizeMenu.removeItem(object)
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

        // Whether the library follows its folders while PULSE runs (a file that appears or goes is picked up).
        PulseMenuItem {
            text: qsTr("Watch library folders")
            marked: Settings.libraryWatch
            onTriggered: Settings.libraryWatch = !Settings.libraryWatch
        }

        // The icon in the notification area (tray) and what closing the window does. The second only counts while the
        // icon is there (and the desktop has a notification area): otherwise the close button quits.
        PulseMenu {
            title: qsTr("Notification area")

            PulseMenuItem {
                id: trayIconItem
                text: qsTr("Show the icon")
                marked: Settings.trayIcon
                onTriggered: Settings.trayIcon = !Settings.trayIcon
            }
            PulseMenuItem {
                id: closeToTrayItem
                text: qsTr("Closing the window keeps PULSE in the icon")
                marked: Settings.closeToTray
                enabled: Settings.trayIcon
                onTriggered: Settings.closeToTray = !Settings.closeToTray
            }
            PulseMenuSeparator {}
            // A desktop notification (title, artist, cover) when the track changes while PULSE is not the window in
            // front. Off until asked for.
            PulseMenuItem {
                id: trackNotificationsItem
                text: qsTr("Notify when the track changes")
                marked: Settings.trackNotifications
                onTriggered: Settings.trackNotifications = !Settings.trackNotifications
            }
        }

        // What may be looked up on the Internet. Both are off until the user says yes (a dialog says what is sent);
        // nothing is ever sent otherwise.
        PulseMenu {
            id: onlineMenu
            title: qsTr("Online lookup")

            PulseMenuItem {
                id: onlineLyricsItem
                text: qsTr("Lyrics (LRCLIB)")
                marked: Settings.onlineLyrics
                onTriggered: {
                    if (Settings.onlineLyrics)
                        Settings.onlineLyrics = false
                    else
                        root.onlineConsentRequested("lyrics")
                }
            }
            PulseMenuItem {
                id: onlineCoversItem
                text: qsTr("Covers (MusicBrainz)")
                marked: Settings.onlineCovers
                onTriggered: {
                    if (Settings.onlineCovers)
                        Settings.onlineCovers = false
                    else
                        root.onlineConsentRequested("covers")
                }
            }
        }

        // How the spectrum is computed (the analyzer is drawn in the player's display; View ▸ Visualization picks
        // what is drawn). Not remembered between runs yet.
        PulseMenu {
            title: qsTr("Spectrum")

            PulseMenu {
                id: barsMenu
                title: qsTr("Bars")
                Instantiator {
                    model: [8, 16, 32, 64]
                    delegate: PulseMenuItem {
                        required property int modelData
                        text: String(modelData)
                        marked: Spectrum.bandCount === modelData
                        onTriggered: Spectrum.bandCount = modelData
                    }
                    onObjectAdded: (index, object) => barsMenu.insertItem(index, object)
                    onObjectRemoved: (index, object) => barsMenu.removeItem(object)
                }
            }
            PulseMenu {
                id: fftMenu
                title: qsTr("FFT size")
                Instantiator {
                    model: [512, 1024, 2048, 4096, 8192]
                    delegate: PulseMenuItem {
                        required property int modelData
                        text: String(modelData)
                        marked: Spectrum.fftSize === modelData
                        onTriggered: Spectrum.fftSize = modelData
                    }
                    onObjectAdded: (index, object) => fftMenu.insertItem(index, object)
                    onObjectRemoved: (index, object) => fftMenu.removeItem(object)
                }
            }
            PulseMenu {
                id: smoothingMenu
                title: qsTr("Smoothing")
                Instantiator {
                    model: [0, 0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9]
                    delegate: PulseMenuItem {
                        required property real modelData
                        text: modelData.toFixed(1)
                        marked: Math.abs(Spectrum.smoothing - modelData) < 0.05
                        onTriggered: Spectrum.smoothing = modelData
                    }
                    onObjectAdded: (index, object) => smoothingMenu.insertItem(index, object)
                    onObjectRemoved: (index, object) => smoothingMenu.removeItem(object)
                }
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
        PulseMenuItem { action: root.actions.albumArt }
        PulseMenuItem { action: root.actions.lyrics }
        PulseMenuItem { action: root.actions.bigClock }
        PulseMenuItem { action: root.actions.waveform }
        PulseMenuItem { action: root.actions.shadeEqualizer }
        PulseMenuItem { action: root.actions.shadePlaylist }
        PulseMenuItem { action: root.actions.shadeLibrary }
        PulseMenuItem { action: root.actions.shadeAlbumArt }
        PulseMenuItem { action: root.actions.shadeLyrics }
        PulseMenuItem { action: root.actions.shadeBigClock }
        PulseMenuItem { action: root.actions.shadeWaveform }
        PulseMenuItem { action: root.actions.reduceTransparency }
        PulseMenuItem { action: root.actions.reduceMotion }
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

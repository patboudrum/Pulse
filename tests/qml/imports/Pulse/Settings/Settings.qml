pragma Singleton
import QtQuick
QtObject {
    property int visualization: 0
    property bool showRemainingTime: false
    property bool reduceTransparency: false
    property bool reduceMotion: false
    property int interfaceScale: 100
    property var interfaceScales: [100, 125, 150, 175, 200]
    property bool equalizerVisible: true
    property bool playlistVisible: true
    property bool equalizerShaded: false
    property bool playlistShaded: false
    property bool libraryVisible: false
    property bool libraryShaded: false
    property bool albumArtVisible: false
    property bool albumArtShaded: false
    property bool lyricsVisible: false
    property bool lyricsShaded: false
    property bool bigClockVisible: false
    property bool bigClockShaded: false
    property bool waveformVisible: false
    property bool waveformShaded: false
    property bool trayIcon: true
    property bool closeToTray: false
    property bool trackNotifications: false
    property bool onlineLyrics: false
    property bool onlineCovers: false
    property string layoutMode: "stacked"
    property var moduleOrder: ["equalizer", "playlist", "library", "albumart", "lyrics", "bigclock", "waveform"]
}

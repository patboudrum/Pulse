import QtQuick
import Pulse.Settings
import Pulse.Ui

// The question asked before anything is looked up online (Options ▸ Online lookup): what would be sent, to whom, and
// that it is off until the user says yes. Nothing leaves the machine for lyrics or covers unless this was answered
// "Turn on" (the choice is `Settings.onlineLyrics` / `Settings.onlineCovers`, off by default and turned off from the
// same menu at any time).
//
//   dialog.ask("lyrics")   or   dialog.ask("covers")
PulseDialog {
    id: root

    // "lyrics" or "covers": what is being asked about.
    property string kind: "lyrics"
    readonly property bool forLyrics: kind === "lyrics"

    // For the tests.
    property alias enableButton: enableButton
    property alias cancelButton: cancelButton
    property alias sentLabel: sentLabel

    function ask(what) {
        kind = what
        open()
    }

    title: forLyrics ? qsTr("Look up lyrics online?") : qsTr("Look up covers online?")
    width: Math.min(440, (parent ? parent.width : 440) - 32)

    Text {
        width: parent.width
        wrapMode: Text.Wrap
        text: root.forLyrics
              ? qsTr("When a track has no lyrics of its own (in its tags, or in a .lrc or .txt file next to it), PULSE can look them up on the Internet.")
              : qsTr("When a track has no cover of its own (in its tags, or in a picture next to it), PULSE can look it up on the Internet.")
        color: Theme.text
        font.family: Theme.fontFamily
        font.pixelSize: 12
    }
    Text {
        topPadding: 6
        text: qsTr("What is sent")
        color: Theme.accent
        font.family: Theme.fontFamily
        font.pixelSize: 11
        font.weight: Font.DemiBold
        font.capitalization: Font.AllUppercase
        font.letterSpacing: 1
    }
    Text {
        id: sentLabel
        width: parent.width
        wrapMode: Text.Wrap
        text: root.forLyrics
              ? qsTr("The title, the artist and the length of the track, as they are in its tags, to LRCLIB (lrclib.net).")
              : qsTr("The album and the artist, as they are in the tags, to MusicBrainz (musicbrainz.org); then the identifier of the album it names to the Cover Art Archive (coverartarchive.org), which hands the picture over from archive.org.")
        color: Theme.text
        font.family: Theme.fontFamily
        font.pixelSize: 12
    }
    Text {
        width: parent.width
        wrapMode: Text.Wrap
        text: root.forLyrics
              ? qsTr("Nothing else: no file name, no folder, nothing about you. Only while the Lyrics module is shown, and once per track: the answer is kept on this computer.")
              : qsTr("Nothing else: no file name, no folder, nothing about you. Only while the Album art module is shown, and once per album: the answer is kept on this computer.")
        color: Theme.textMuted
        font.family: Theme.fontFamily
        font.pixelSize: 11
    }
    Text {
        width: parent.width
        wrapMode: Text.Wrap
        text: qsTr("Those services see your Internet address, like any website you visit. You can turn this off at any time in Options ▸ Online lookup.")
        color: Theme.textMuted
        font.family: Theme.fontFamily
        font.pixelSize: 11
    }
    Row {
        spacing: 8
        topPadding: 8
        PulseTextButton {
            id: enableButton
            text: qsTr("Turn on")
            onClicked: {
                if (root.forLyrics)
                    Settings.onlineLyrics = true
                else
                    Settings.onlineCovers = true
                root.close()
            }
        }
        PulseTextButton {
            id: cancelButton
            text: qsTr("Cancel")
            onClicked: root.close()
        }
    }
}

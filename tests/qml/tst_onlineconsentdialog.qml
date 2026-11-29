// The question asked before an online lookup is turned on: what is sent and to whom, and that only "Turn on" changes
// anything. Run by qmltestrunner against stand-ins for the C++ singletons (`Settings`).
import QtQuick
import QtTest
import Pulse.Ui
import Pulse.Settings

TestCase {
    id: tc
    name: "OnlineConsentDialog"; when: windowShown; width: 600; height: 700; visible: true

    OnlineConsentDialog {
        id: dialog
    }

    function init() {
        Settings.onlineLyrics = false
        Settings.onlineCovers = false
        dialog.close()
    }

    function test_theLyricsQuestionSaysWhatIsSentAndToWhom() {
        dialog.ask("lyrics")
        tryVerify(() => dialog.opened)
        compare(dialog.title, "Look up lyrics online?")
        verify(dialog.sentLabel.text.indexOf("lrclib.net") >= 0)
        verify(dialog.sentLabel.text.indexOf("title") >= 0)
        verify(dialog.sentLabel.text.indexOf("artist") >= 0)
        // asking changes nothing
        compare(Settings.onlineLyrics, false)
        compare(Settings.onlineCovers, false)
    }

    function test_theCoverQuestionNamesItsServices() {
        dialog.ask("covers")
        tryVerify(() => dialog.opened)
        compare(dialog.title, "Look up covers online?")
        verify(dialog.sentLabel.text.indexOf("musicbrainz.org") >= 0)
        verify(dialog.sentLabel.text.indexOf("coverartarchive.org") >= 0)
    }

    function test_turnOnTurnsOnWhatWasAskedAboutAndNothingElse() {
        dialog.ask("lyrics")
        tryVerify(() => dialog.opened)
        mouseClick(dialog.enableButton)
        compare(Settings.onlineLyrics, true)
        compare(Settings.onlineCovers, false)
        tryVerify(() => !dialog.opened)

        dialog.ask("covers")
        tryVerify(() => dialog.opened)
        mouseClick(dialog.enableButton)
        compare(Settings.onlineCovers, true)
    }

    function test_cancelAndEscapeTurnNothingOn() {
        dialog.ask("lyrics")
        tryVerify(() => dialog.opened)
        mouseClick(dialog.cancelButton)
        tryVerify(() => !dialog.opened)
        dialog.ask("covers")
        tryVerify(() => dialog.opened)
        keyClick(Qt.Key_Escape)
        tryVerify(() => !dialog.opened)
        compare(Settings.onlineLyrics, false)
        compare(Settings.onlineCovers, false)
    }
}

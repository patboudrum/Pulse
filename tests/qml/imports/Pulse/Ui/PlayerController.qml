pragma Singleton
import QtQuick
// Stand-in for the C++ PlayerController: the state the actions read, and a log of what they ask for.
QtObject {
    enum Repeat { RepeatOff, RepeatAll, RepeatOne }
    enum State { Stopped, Playing, Paused }

    property int state: PlayerController.Stopped

    property bool hasMedia: true
    property string source: "/home/me/Music/queen/bohemian.flac"
    property string title: "Bohemian Rhapsody"
    property string artist: "Queen"
    property string album: "A Night at the Opera"
    property int queueLength: 3
    property bool hasNext: true
    property double position: 10
    property double duration: 240
    property double volume: 0.8
    property bool muted: false
    property bool shuffle: false
    property int repeat: 0
    property var outputDevices: [{ id: "", name: "System default" }, { id: "a", name: "Speakers" }]
    property string outputDevice: ""

    property var calls: []
    function log(name, arg) { calls = calls.concat([arg === undefined ? name : name + ":" + arg]) }
    function previous() { log("previous") }
    function play() { log("play") }
    function togglePlayPause() { log("pause") }
    function stop() { log("stop") }
    function next() { log("next") }
    function playIndex(index) { log("playIndex", index); return true }
    function seek(seconds) { log("seek", seconds) }
    function refreshOutputDevices() { log("refresh") }
    function setOutputDevice(id) { log("output", id); return true }
}

// The scrolling title, run by qmltestrunner: it scrolls only while it may (`running`), keeps its place when it
// stops, and a text that fits never moves.
import QtQuick
import QtTest
import Pulse.Ui

TestCase {
    id: tc
    name: "MarqueeText"; when: windowShown; width: 200; height: 80; visible: true

    MarqueeText {
        id: marquee
        width: 80
        pixelSize: 14
        pauseMs: 20
        speed: 400
        text: "A title that is much too long for eighty pixels"
        running: false
    }

    function init() {
        marquee.running = false
        marquee.text = "A title that is much too long for eighty pixels"
        marquee.width = 80
        wait(50) // the rewind is queued (Qt.callLater)
    }

    function test_overflowingTextScrollsOnlyWhileRunning() {
        verify(marquee.overflowing)
        wait(150)
        compare(marquee.offset, 0) // not running: still at the start
        marquee.running = true
        tryVerify(function() { return marquee.offset < -5 }, 2000)
    }

    function test_stoppingKeepsThePlace() {
        marquee.running = true
        tryVerify(function() { return marquee.offset < -5 }, 2000)
        marquee.running = false
        wait(60) // the frame in flight
        const held = marquee.offset
        wait(200)
        compare(marquee.offset, held)
        marquee.running = true
        tryVerify(function() { return marquee.offset !== held }, 2000)
    }

    function test_textThatFitsStaysStill() {
        marquee.running = true
        marquee.text = "Short"
        marquee.width = 200
        wait(150)
        verify(!marquee.overflowing)
        compare(marquee.offset, 0)
    }

    function test_reducedMotionStopsTheScrollAndCutsTheText() {
        marquee.running = true
        tryVerify(function() { return marquee.offset < -5 }, 2000)
        Theme.reduceMotion = true
        wait(100) // the rewind is queued
        compare(marquee.offset, 0)
        wait(150)
        compare(marquee.offset, 0) // it does not start again
        verify(marquee.overflowing)
        compare(marquee.Accessible.name, marquee.text) // the whole text is still told
        Theme.reduceMotion = false
        tryVerify(function() { return marquee.offset < -5 }, 2000)
    }
}

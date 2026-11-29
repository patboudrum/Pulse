// The waveform as the Waveform Seeker sees it (phase 9.4): analysed for the loaded track once a
// view is looking, off the UI thread, the answer for a track that has gone dropped, what was
// computed kept. The player is the real one, on the null audio backend, with WAV files written for
// the test.

#include "WavFile.h"
#include "audio/AudioEngine.h"
#include "ui/PlayerController.h"
#include "ui/WaveformController.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QUrl>
#include <QtTest>

using pulse::test::writeWav;
using pulse::ui::PlayerController;
using pulse::ui::WaveformController;

namespace {

struct Fixture {
    Fixture() {
        pulse::audio::EngineOptions options;
        options.useNullBackend = true;
        player = std::make_unique<PlayerController>(
            std::make_unique<pulse::audio::AudioEngine>(options));
    }
    /// A WAV in the temporary folder: quiet for the first half, loud for the second.
    QString track(const QString& name, double seconds = 2.0) {
        const QString path = dir.filePath(name);
        return writeWav(path, seconds, [seconds](double t) { return t < seconds / 2 ? 0.2 : 1.0; })
                   ? path
                   : QString();
    }
    bool open(const QString& path) { return player->open(QUrl::fromLocalFile(path)); }

    QTemporaryDir dir;
    std::unique_ptr<PlayerController> player;
};

} // namespace

class TestWaveformController : public QObject {
    Q_OBJECT

private slots:
    void nothingLoadedIsIdle();
    void nothingIsDecodedWhileNoViewLooks();
    void thePeaksComeWithTheLoadedTrack();
    void aViewThatAppearsLaterGetsTheLoadedTrack();
    void changingTrackReplacesThePicture();
    void aStaleAnswerIsDropped();
    void aFileThatCannotBeDecodedFails();
    void hidingTheViewGivesUpTheAnalysis();
    void whatWasComputedIsKept();
    void theCacheIsBounded();
    void reloadDecodesAgain();
    void theSameFileAgainKeepsThePicture();
    void destroyedWhileAnalysing();
};

void TestWaveformController::nothingLoadedIsIdle() {
    Fixture f;
    WaveformController waveform(*f.player);
    waveform.setEnabled(true);
    QCOMPARE(waveform.state(), QStringLiteral("idle"));
    QVERIFY(waveform.peaks().isEmpty());
}

void TestWaveformController::nothingIsDecodedWhileNoViewLooks() {
    Fixture f;
    const QString track = f.track("a.wav");
    WaveformController waveform(*f.player);
    QVERIFY(f.open(track));
    QVERIFY(!waveform.enabled());
    QCOMPARE(waveform.state(), QStringLiteral("idle"));
    QTest::qWait(100);
    QCOMPARE(waveform.state(), QStringLiteral("idle"));
    QVERIFY(waveform.peaks().isEmpty());
}

void TestWaveformController::thePeaksComeWithTheLoadedTrack() {
    Fixture f;
    const QString track = f.track("a.wav");
    WaveformController waveform(*f.player);
    QVERIFY(f.open(track));
    QSignalSpy state(&waveform, &WaveformController::stateChanged);
    waveform.setEnabled(true);
    QCOMPARE(waveform.state(), QStringLiteral("analysing"));
    QTRY_COMPARE(waveform.state(), QStringLiteral("ready"));
    QVERIFY(!waveform.peaks().isEmpty());
    // 2 s: quiet, then loud (normalised to the loudest).
    const QList<qreal> peaks = waveform.peaks();
    QVERIFY(peaks.first() < 0.35);
    QVERIFY(peaks.last() > 0.95);
    for (const qreal v : peaks) {
        QVERIFY(v >= 0.0 && v <= 1.0);
    }
    QCOMPARE(state.count(), 2); // analysing, ready
}

void TestWaveformController::aViewThatAppearsLaterGetsTheLoadedTrack() {
    Fixture f;
    const QString track = f.track("a.wav");
    WaveformController waveform(*f.player);
    QVERIFY(f.open(track));
    waveform.setEnabled(true);
    QTRY_COMPARE(waveform.state(), QStringLiteral("ready"));
    waveform.setEnabled(false); // hidden: what is there stays
    QCOMPARE(waveform.state(), QStringLiteral("ready"));
    QVERIFY(!waveform.peaks().isEmpty());
}

void TestWaveformController::changingTrackReplacesThePicture() {
    Fixture f;
    const QString first = f.track("a.wav");
    const QString second = f.dir.filePath("b.wav");
    QVERIFY(writeWav(second, 2.0, [](double t) { return t < 1.0 ? 1.0 : 0.2; }));
    WaveformController waveform(*f.player);
    waveform.setEnabled(true);
    QVERIFY(f.open(first));
    QTRY_COMPARE(waveform.state(), QStringLiteral("ready"));
    QVERIFY(waveform.peaks().last() > 0.95);

    QSignalSpy peaks(&waveform, &WaveformController::peaksChanged);
    QVERIFY(f.open(second));
    QCOMPARE(waveform.state(), QStringLiteral("analysing")); // the old picture is gone at once
    QVERIFY(waveform.peaks().isEmpty());
    QTRY_COMPARE(waveform.state(), QStringLiteral("ready"));
    QVERIFY(waveform.peaks().first() > 0.95);
    QVERIFY(waveform.peaks().last() < 0.35);
    QVERIFY(peaks.count() >= 2); // emptied, then filled

    // Unloading the track clears the picture.
    f.player->stop();
}

void TestWaveformController::aStaleAnswerIsDropped() {
    Fixture f;
    const QString slow = f.track("slow.wav", 120.0); // two minutes: takes a moment longer
    const QString fast = f.dir.filePath("fast.wav");
    QVERIFY(writeWav(fast, 1.0, [](double t) { return t < 0.5 ? 1.0 : 0.2; }));
    WaveformController waveform(*f.player);
    waveform.setEnabled(true);
    for (int round = 0; round < 10; ++round) {
        QVERIFY(f.open(slow));
        QVERIFY(f.open(fast)); // before the first has been answered
        QTRY_COMPARE(waveform.state(), QStringLiteral("ready"));
        // Whatever order the jobs finished in, what is shown is the picture of the track that is
        // loaded.
        QTest::qWait(20);
        QVERIFY(waveform.peaks().first() > 0.95);
        QVERIFY(waveform.peaks().last() < 0.35);
    }
}

void TestWaveformController::aFileThatCannotBeDecodedFails() {
    Fixture f;
    const QString bad = f.dir.filePath("bad.wav");
    QFile file(bad);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("RIFF....WAVE not really");
    file.close();
    WaveformController waveform(*f.player);
    waveform.setEnabled(true);
    f.open(bad); // the player may refuse it too: then there is no track, which is idle, not failed
    if (f.player->hasMedia()) {
        QTRY_COMPARE(waveform.state(), QStringLiteral("failed"));
        QVERIFY(waveform.peaks().isEmpty());
    } else {
        QCOMPARE(waveform.state(), QStringLiteral("idle"));
    }
}

void TestWaveformController::hidingTheViewGivesUpTheAnalysis() {
    Fixture f;
    const QString track = f.track("long.wav", 300.0);
    WaveformController waveform(*f.player);
    QVERIFY(f.open(track));
    waveform.setEnabled(true);
    QCOMPARE(waveform.state(), QStringLiteral("analysing"));
    waveform.setEnabled(false);
    QCOMPARE(waveform.state(), QStringLiteral("idle"));
    QTest::qWait(300); // the job's answer, if it still comes, is not taken
    QCOMPARE(waveform.state(), QStringLiteral("idle"));
    QVERIFY(waveform.peaks().isEmpty());
    // Shown again: it starts again.
    waveform.setEnabled(true);
    QCOMPARE(waveform.state(), QStringLiteral("analysing"));
    QTRY_COMPARE_WITH_TIMEOUT(waveform.state(), QStringLiteral("ready"), 20000);
}

void TestWaveformController::whatWasComputedIsKept() {
    Fixture f;
    const QString a = f.track("a.wav");
    const QString b = f.track("b.wav");
    WaveformController waveform(*f.player);
    waveform.setEnabled(true);
    QVERIFY(f.open(a));
    QTRY_COMPARE(waveform.state(), QStringLiteral("ready"));
    const QList<qreal> first = waveform.peaks();
    QVERIFY(f.open(b));
    QTRY_COMPARE(waveform.state(), QStringLiteral("ready"));
    // Back to the first: its picture is there at once, no analysis in between.
    QVERIFY(f.open(a));
    QCOMPARE(waveform.state(), QStringLiteral("ready"));
    QCOMPARE(waveform.peaks(), first);
    // Hidden and shown again: the same.
    waveform.setEnabled(false);
    waveform.setEnabled(true);
    QCOMPARE(waveform.state(), QStringLiteral("ready"));
}

void TestWaveformController::theCacheIsBounded() {
    Fixture f;
    WaveformController waveform(*f.player);
    waveform.setEnabled(true);
    QStringList tracks;
    for (int i = 0; i < WaveformController::kCacheSize + 2; ++i) {
        tracks << f.track(QStringLiteral("t%1.wav").arg(i), 0.5);
        QVERIFY(f.open(tracks.last()));
        QTRY_COMPARE(waveform.state(), QStringLiteral("ready"));
    }
    // The oldest was forgotten (it is analysed again), the newest is kept.
    QVERIFY(f.open(tracks.first()));
    QCOMPARE(waveform.state(), QStringLiteral("analysing"));
    QTRY_COMPARE(waveform.state(), QStringLiteral("ready"));
    QVERIFY(f.open(tracks.at(tracks.size() - 2)));
    QCOMPARE(waveform.state(), QStringLiteral("ready"));
}

void TestWaveformController::reloadDecodesAgain() {
    Fixture f;
    const QString track = f.track("a.wav");
    WaveformController waveform(*f.player);
    waveform.setEnabled(true);
    QVERIFY(f.open(track));
    QTRY_COMPARE(waveform.state(), QStringLiteral("ready"));
    // The file changes under it: nothing notices, until the picture is asked for again.
    QVERIFY(writeWav(track, 2.0, [](double t) { return t < 1.0 ? 1.0 : 0.2; }));
    waveform.reload();
    QCOMPARE(waveform.state(), QStringLiteral("analysing"));
    QTRY_COMPARE(waveform.state(), QStringLiteral("ready"));
    QVERIFY(waveform.peaks().first() > 0.95);
    QVERIFY(waveform.peaks().last() < 0.35);
}

void TestWaveformController::theSameFileAgainKeepsThePicture() {
    Fixture f;
    const QString track = f.track("a.wav");
    WaveformController waveform(*f.player);
    waveform.setEnabled(true);
    QVERIFY(f.open(track));
    QTRY_COMPARE(waveform.state(), QStringLiteral("ready"));
    QSignalSpy peaks(&waveform, &WaveformController::peaksChanged);
    QSignalSpy state(&waveform, &WaveformController::stateChanged);
    QVERIFY(f.open(track)); // opened again: same path
    QCOMPARE(waveform.state(), QStringLiteral("ready"));
    QCOMPARE(peaks.count(), 0);
    QCOMPARE(state.count(), 0);
}

void TestWaveformController::destroyedWhileAnalysing() {
    for (int round = 0; round < 20; ++round) {
        Fixture f;
        const QString track = f.track("a.wav", 30.0);
        auto waveform = std::make_unique<WaveformController>(*f.player);
        QVERIFY(f.open(track));
        waveform->setEnabled(true);
        waveform
            .reset(); // the job is told to stop, and waited for: no use of the object afterwards
        QTest::qWait(5);
    }
}

QTEST_MAIN(TestWaveformController)
#include "test_waveformcontroller.moc"

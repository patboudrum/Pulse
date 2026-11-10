// The QML-facing spectrum feed (phase 2.5): wakes up only when a view asks for it and the sound
// plays, follows play / pause, and comes to rest. The engine uses miniaudio's null backend, which
// runs a real-time callback without making any noise, so the whole chain is exercised: callback
// tap -> analysis thread -> provider timer -> properties.
#include "audio/AudioEngine.h"
#include "ui/PlayerController.h"
#include "ui/SpectrumProvider.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QUrl>
#include <QtTest>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>

using pulse::ui::PlayerController;
using pulse::ui::SpectrumProvider;

namespace {

QString writeSineWav(const QTemporaryDir& dir, double frequency, double seconds) {
    constexpr int rate = 44100;
    const auto frames = static_cast<std::uint32_t>(seconds * rate);
    const std::uint32_t dataBytes = frames * 4;
    QByteArray wav;
    auto put32 = [&wav](std::uint32_t v) {
        for (int i = 0; i < 4; ++i) {
            wav.append(static_cast<char>((v >> (8 * i)) & 0xFF));
        }
    };
    auto put16 = [&wav](std::uint16_t v) {
        wav.append(static_cast<char>(v & 0xFF));
        wav.append(static_cast<char>(v >> 8));
    };
    wav.append("RIFF");
    put32(36 + dataBytes);
    wav.append("WAVEfmt ");
    put32(16);
    put16(1);
    put16(2);
    put32(rate);
    put32(rate * 4);
    put16(4);
    put16(16);
    wav.append("data");
    put32(dataBytes);
    for (std::uint32_t i = 0; i < frames; ++i) {
        const double v = 0.5 * 32767.0 * std::sin(2.0 * std::numbers::pi * frequency * i / rate);
        const auto s = static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(v)));
        put16(s);
        put16(s);
    }
    const QString path = dir.filePath("sine.wav");
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        qFatal("cannot create test file");
    }
    file.write(wav);
    return path;
}

std::unique_ptr<PlayerController> makePlayer() {
    pulse::audio::EngineOptions options;
    options.useNullBackend = true;
    return std::make_unique<PlayerController>(std::make_unique<pulse::audio::AudioEngine>(options));
}

double peak(const QList<qreal>& bands) {
    return bands.isEmpty() ? 0.0 : *std::max_element(bands.begin(), bands.end());
}

} // namespace

class TestSpectrumProvider : public QObject {
    Q_OBJECT

private slots:
    void startsAtRestAndIdle();
    void followsPlayPauseAndStop();
    void switchesOffWhenDisabled();
    void configuredFromQml();
    void staysIdleWithoutAudioOutput();
};

void TestSpectrumProvider::startsAtRestAndIdle() {
    auto player = makePlayer();
    SpectrumProvider spectrum(*player);
    QVERIFY(!spectrum.enabled());
    QVERIFY(!spectrum.running());
    QCOMPARE(spectrum.bands().size(), qsizetype{32}); // already the right length, all at rest
    QCOMPARE(peak(spectrum.bands()), 0.0);

    // A view appears, but nothing plays: still nothing to do.
    spectrum.setEnabled(true);
    QVERIFY(spectrum.enabled());
    QVERIFY(!spectrum.running());
}

void TestSpectrumProvider::followsPlayPauseAndStop() {
    QTemporaryDir dir;
    auto player = makePlayer();
    QVERIFY(player->audioAvailable());
    SpectrumProvider spectrum(*player);
    QVERIFY(player->open(QUrl::fromLocalFile(writeSineWav(dir, 1000.0, 20.0))));

    QSignalSpy running(&spectrum, &SpectrumProvider::runningChanged);
    QSignalSpy frames(&spectrum, &SpectrumProvider::frameChanged);
    spectrum.setEnabled(true);
    QVERIFY(!spectrum.running());

    player->play();
    QVERIFY(spectrum.running());
    QCOMPARE(running.count(), 1);
    QTRY_VERIFY_WITH_TIMEOUT(peak(spectrum.bands()) > 0.5, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(frames.count() > 3, 2000); // a stream of frames, not just one
    QVERIFY(!spectrum.waveform().isEmpty());
    // The sine is in the bar that covers 1 kHz: not at the extremes of the display.
    const QList<qreal> lit = spectrum.bands(); // a copy: begin() and end() must share one list
    const auto loud = std::max_element(lit.begin(), lit.end()) - lit.begin();
    QVERIFY(loud > 8 && loud < 24);

    // Pausing: the bars fall, then everything switches itself off.
    player->pause();
    QTRY_VERIFY_WITH_TIMEOUT(!spectrum.running(), 5000);
    QCOMPARE(peak(spectrum.bands()), 0.0);
    const int frameCount = frames.count();
    QTest::qWait(150);
    QCOMPARE(frames.count(), frameCount); // no more work once at rest

    // And again after resuming, then after a stop.
    player->play();
    QVERIFY(spectrum.running());
    QTRY_VERIFY_WITH_TIMEOUT(peak(spectrum.bands()) > 0.5, 5000);
    player->stop();
    QTRY_VERIFY_WITH_TIMEOUT(!spectrum.running(), 5000);
    QCOMPARE(peak(spectrum.bands()), 0.0);
}

void TestSpectrumProvider::switchesOffWhenDisabled() {
    QTemporaryDir dir;
    auto player = makePlayer();
    SpectrumProvider spectrum(*player);
    QVERIFY(player->open(QUrl::fromLocalFile(writeSineWav(dir, 1000.0, 20.0))));
    player->play();
    spectrum.setEnabled(true);
    QTRY_VERIFY_WITH_TIMEOUT(peak(spectrum.bands()) > 0.5, 5000);

    // The window is minimised while the music plays: no work, and a clean slate when it returns.
    spectrum.setEnabled(false);
    QVERIFY(!spectrum.running());
    QCOMPARE(peak(spectrum.bands()), 0.0);
    QSignalSpy frames(&spectrum, &SpectrumProvider::frameChanged);
    QTest::qWait(150);
    QCOMPARE(frames.count(), 0);

    spectrum.setEnabled(true);
    QVERIFY(spectrum.running());
    QTRY_VERIFY_WITH_TIMEOUT(peak(spectrum.bands()) > 0.5, 5000);
}

void TestSpectrumProvider::configuredFromQml() {
    auto player = makePlayer();
    SpectrumProvider spectrum(*player);
    QSignalSpy config(&spectrum, &SpectrumProvider::configChanged);

    spectrum.setBandCount(16);
    QCOMPARE(spectrum.bandCount(), 16);
    QCOMPARE(spectrum.bands().size(), qsizetype{16}); // follows at once, even at rest
    QCOMPARE(config.count(), 1);
    spectrum.setBandCount(16); // no change, no signal
    QCOMPARE(config.count(), 1);

    spectrum.setFftSize(1000); // rounded to a power of two
    QCOMPARE(spectrum.fftSize(), 1024);
    spectrum.setSmoothing(5.0); // clamped
    QVERIFY(spectrum.smoothing() < 0.995 && spectrum.smoothing() > 0.9);
    spectrum.setMinFrequency(100.0);
    spectrum.setMaxFrequency(8000.0);
    QCOMPARE(spectrum.minFrequency(), 100.0);
    QCOMPARE(spectrum.maxFrequency(), 8000.0);
    spectrum.setBandCount(-3);
    QCOMPARE(spectrum.bandCount(), 1);
}

void TestSpectrumProvider::staysIdleWithoutAudioOutput() {
    // No device at all (an engine that could not open one): enabling the feed must be harmless.
    pulse::audio::EngineOptions options;
    options.manualSampleRate = 0;
    options.useNullBackend = true;
    auto player =
        std::make_unique<PlayerController>(std::make_unique<pulse::audio::AudioEngine>(options));
    SpectrumProvider spectrum(*player);
    spectrum.setEnabled(true);
    QTest::qWait(50);
    QCOMPARE(peak(spectrum.bands()), 0.0);
}

QTEST_MAIN(TestSpectrumProvider)
#include "test_spectrumprovider.moc"

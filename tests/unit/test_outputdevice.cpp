// Output device selection (phase 2.4): enumeration, choosing a device at start-up, switching while
// playing, and what the switch preserves (track, position, play state).
//
// Device tests run on miniaudio's silent null backend, which lists exactly one device. The part
// that depends on the new device's *sample rate* cannot be exercised there, so it is tested on a
// manual engine (`changeManualSampleRate`), which runs the very same suspend / rebuild / resume
// path without a device and lets this thread play the audio callback.
#include "audio/AudioEngine.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <set>
#include <vector>

using pulse::audio::AudioEngine;
using pulse::audio::EngineOptions;
using pulse::audio::NextStatus;
using pulse::audio::PlaybackState;

namespace {

constexpr int kRate = 44100;

/// 16-bit stereo WAV at 44.1 kHz whose both channels hold `frame / 32768` (a ramp), so that the
/// value of a rendered sample tells which input frame it came from.
QString writeRamp(const QTemporaryDir& dir, const QString& name, std::int64_t frames) {
    const auto dataBytes = static_cast<std::uint32_t>(frames * 4);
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
    put32(kRate);
    put32(kRate * 4);
    put16(4);
    put16(16);
    wav.append("data");
    put32(dataBytes);
    for (std::int64_t i = 0; i < frames; ++i) {
        const auto v = static_cast<std::uint16_t>(static_cast<std::int16_t>(i));
        put16(v);
        put16(v);
    }
    const QString path = dir.filePath(name);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        qFatal("cannot create test file");
    }
    file.write(wav);
    return path;
}

std::filesystem::path toPath(const QString& s) {
    return std::filesystem::path(s.toStdString());
}

EngineOptions nullBackend() {
    EngineOptions options;
    options.useNullBackend = true;
    return options;
}

EngineOptions manual(int rate = kRate) {
    EngineOptions options;
    options.manualSampleRate = rate;
    return options;
}

/// Renders @p frames frames (in small chunks, like a device would) and returns the left channel.
std::vector<float> render(AudioEngine& engine, std::size_t frames) {
    std::vector<float> left;
    std::vector<float> buffer(2 * 250);
    while (left.size() < frames) {
        const std::size_t n = std::min<std::size_t>(250, frames - left.size());
        engine.renderOffline(buffer.data(), static_cast<std::uint32_t>(n));
        for (std::size_t i = 0; i < n; ++i) {
            left.push_back(buffer[2 * i]);
        }
    }
    return left;
}

/// Lets the decoder thread finish a seek (it waits for the "callback" to flush the ring).
bool settle(AudioEngine& engine) {
    float unused = 0.0F;
    for (int i = 0; i < 3000 && engine.seeking(); ++i) {
        engine.renderOffline(&unused, 0);
        QTest::qWait(1);
    }
    return !engine.seeking();
}

} // namespace

class TestOutputDevice : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();

    // Enumeration and start-up
    void listsDevicesWithStableUniqueIds();
    void startsOnAListedDevice();
    void unknownDeviceFallsBackToDefault();
    void foreignBackendIdFallsBackToDefault();
    void healthyDeviceIsNotLost();

    // Switching on a real (null) device
    void switchingToTheSameDeviceDoesNothing();
    void switchWhilePlayingKeepsTrackAndPosition();
    void switchKeepsPausedAndStopped();
    void failedSwitchKeepsPlaying();
    void garbageIdIsRefused();
    void nextTrackIsPreparedAgainAfterSwitch();
    void unreadableFileAfterSwitchReportsMediaLost();
    void switchWithNothingLoadedWorks();
    void manualEngineRefusesDeviceChange();

    // Real hardware, only with PULSE_TEST_REAL_AUDIO=1 (otherwise skipped)
    void realBackendListsAndSwitchesEveryDevice();

    // The sample-rate dependent rebuild (manual engine)
    void rateChangeKeepsPositionAndContent();
    void rateChangeKeepsPausedAndStopped();
    void rateChangeInTheJoinWindowKeepsTheTrackBeingHeard();
    void rateChangeThenPlaysThroughToTheEnd();

private:
    QTemporaryDir m_dir;
    QString m_long;  // 5 s
    QString m_short; // 1 s
    QString m_ramp;  // 30000 frames (0.68 s), the ramp
    QString m_rampA; // 20000 frames
    QString m_rampB; // 20000 frames
};

void TestOutputDevice::initTestCase() {
    QVERIFY(m_dir.isValid());
    m_long = writeRamp(m_dir, "long.wav", 5 * kRate);
    m_short = writeRamp(m_dir, "short.wav", kRate);
    m_ramp = writeRamp(m_dir, "ramp.wav", 30000);
    m_rampA = writeRamp(m_dir, "a.wav", 20000);
    m_rampB = writeRamp(m_dir, "b.wav", 20000);
}

// --- Enumeration and start-up -----------------------------------------------------------------

void TestOutputDevice::listsDevicesWithStableUniqueIds() {
    AudioEngine engine(nullBackend());
    QVERIFY2(engine.isReady(), engine.deviceError().c_str());
    const auto devices = engine.outputDevices();
    QVERIFY(!devices.empty());

    std::set<std::string> ids;
    for (const auto& device : devices) {
        QVERIFY(!device.id.empty());
        QVERIFY(!device.name.empty());
        QVERIFY2(device.id.starts_with("null:"), device.id.c_str());
        QVERIFY2(ids.insert(device.id).second, "duplicate device id");
    }
    // The same devices give the same ids every time (they are stored in the preferences).
    const auto again = engine.outputDevices();
    QCOMPARE(again.size(), devices.size());
    for (std::size_t i = 0; i < devices.size(); ++i) {
        QCOMPARE(again[i].id, devices[i].id);
    }
}

void TestOutputDevice::startsOnAListedDevice() {
    std::string id;
    {
        AudioEngine probe(nullBackend());
        id = probe.outputDevices().front().id;
    }
    EngineOptions options = nullBackend();
    options.outputDeviceId = id;
    AudioEngine engine(options);
    QVERIFY2(engine.isReady(), engine.deviceError().c_str());
    QVERIFY(!engine.outputFallback());
    QCOMPARE(engine.outputDeviceId(), id);
}

void TestOutputDevice::unknownDeviceFallsBackToDefault() {
    EngineOptions options = nullBackend();
    options.outputDeviceId = "null:deadbeef";
    AudioEngine engine(options);
    QVERIFY2(engine.isReady(), engine.deviceError().c_str());
    QVERIFY(engine.outputFallback());
    QVERIFY(engine.outputDeviceId().empty());
    QVERIFY(engine.deviceError().empty());
    QVERIFY(engine.load(toPath(m_short)).ok); // and it plays
}

void TestOutputDevice::foreignBackendIdFallsBackToDefault() {
    EngineOptions options = nullBackend();
    options.outputDeviceId = "wasapi:5c0061006400"; // an id saved on another system
    AudioEngine engine(options);
    QVERIFY(engine.isReady());
    QVERIFY(engine.outputFallback());
    QVERIFY(engine.outputDeviceId().empty());
}

void TestOutputDevice::healthyDeviceIsNotLost() {
    AudioEngine engine(nullBackend());
    QVERIFY(!engine.outputLost());
    QVERIFY(engine.load(toPath(m_long)).ok);
    engine.play();
    QTest::qWait(100);
    QVERIFY(!engine.outputLost());
}

// --- Switching on a real (null) device --------------------------------------------------------

void TestOutputDevice::switchingToTheSameDeviceDoesNothing() {
    AudioEngine engine(nullBackend());
    QVERIFY(engine.load(toPath(m_long)).ok);
    engine.play();
    QTRY_VERIFY_WITH_TIMEOUT(engine.positionSeconds() > 0.2, 3000);
    const auto result = engine.setOutputDevice({}); // already on the system default
    QVERIFY(result.ok);
    QVERIFY(!result.mediaLost);
    QCOMPARE(engine.state(), PlaybackState::Playing);
}

void TestOutputDevice::switchWhilePlayingKeepsTrackAndPosition() {
    AudioEngine engine(nullBackend());
    const auto loaded = engine.load(toPath(m_long));
    QVERIFY(loaded.ok);
    const std::string id = engine.outputDevices().front().id;
    engine.play();
    QTRY_VERIFY_WITH_TIMEOUT(engine.positionSeconds() > 0.4, 3000);
    const double before = engine.positionSeconds();

    const auto result = engine.setOutputDevice(id);
    QVERIFY2(result.ok, result.error.c_str());
    QVERIFY(!result.mediaLost);
    QCOMPARE(engine.outputDeviceId(), id);
    QVERIFY(engine.isReady());

    // Same track, still playing, nothing rewound.
    QCOMPARE(engine.currentSerial(), loaded.serial);
    QVERIFY(engine.hasMedia());
    QCOMPARE(engine.state(), PlaybackState::Playing);
    QVERIFY(std::abs(engine.durationSeconds() - 5.0) < 0.01);
    QVERIFY2(
        engine.positionSeconds() >= before - 0.05,
        qPrintable(
            QString("position went back: %1 -> %2").arg(before).arg(engine.positionSeconds())));
    QTRY_VERIFY_WITH_TIMEOUT(engine.positionSeconds() > before + 0.3, 3000);
}

void TestOutputDevice::switchKeepsPausedAndStopped() {
    AudioEngine engine(nullBackend());
    QVERIFY(engine.load(toPath(m_long)).ok);
    const std::string id = engine.outputDevices().front().id;
    engine.play();
    QTRY_VERIFY_WITH_TIMEOUT(engine.positionSeconds() > 0.3, 3000);
    engine.pause();
    const double paused = engine.positionSeconds();

    QVERIFY(engine.setOutputDevice(id).ok);
    QCOMPARE(engine.state(), PlaybackState::Paused);
    QVERIFY(std::abs(engine.positionSeconds() - paused) < 0.05);
    QTest::qWait(150);
    QVERIFY(std::abs(engine.positionSeconds() - paused) < 0.05); // still held

    engine.stop();
    QTRY_COMPARE_WITH_TIMEOUT(engine.positionSeconds(), 0.0, 3000);
    QVERIFY(engine.setOutputDevice({}).ok); // back to the default
    QCOMPARE(engine.state(), PlaybackState::Stopped);
    QCOMPARE(engine.positionSeconds(), 0.0);
    engine.play(); // and the rebuilt pipeline plays
    QTRY_VERIFY_WITH_TIMEOUT(engine.positionSeconds() > 0.2, 3000);
}

void TestOutputDevice::failedSwitchKeepsPlaying() {
    AudioEngine engine(nullBackend());
    const auto loaded = engine.load(toPath(m_long));
    QVERIFY(loaded.ok);
    engine.play();
    QTRY_VERIFY_WITH_TIMEOUT(engine.positionSeconds() > 0.3, 3000);
    const double before = engine.positionSeconds();

    const auto result = engine.setOutputDevice("null:00ff00ff");
    QVERIFY(!result.ok);
    QVERIFY(!result.error.empty());
    QVERIFY(!result.mediaLost);
    // The previous device is back and playback went on from where it was.
    QVERIFY(engine.isReady());
    QVERIFY(engine.outputDeviceId().empty());
    QCOMPARE(engine.currentSerial(), loaded.serial);
    QCOMPARE(engine.state(), PlaybackState::Playing);
    QVERIFY(engine.positionSeconds() >= before - 0.05);
    QTRY_VERIFY_WITH_TIMEOUT(engine.positionSeconds() > before + 0.3, 3000);
}

void TestOutputDevice::garbageIdIsRefused() {
    AudioEngine engine(nullBackend());
    // Unknown ids (including a well-formed one that matches nothing) are refused, never passed on.
    const std::string zeros(512, '0');
    for (const std::string& id : {std::string("nonsense"), std::string(":"), std::string("null"),
                                  std::string("null:zz"), "null:" + zeros.substr(0, 510) + "ff"}) {
        const auto result = engine.setOutputDevice(id);
        QVERIFY2(!result.ok, id.c_str());
        QVERIFY2(engine.isReady(), id.c_str());
    }
}

void TestOutputDevice::nextTrackIsPreparedAgainAfterSwitch() {
    AudioEngine engine(nullBackend());
    const auto first = engine.load(toPath(m_short));
    QVERIFY(first.ok);
    const auto queued = engine.prepareNext(toPath(m_short));
    QCOMPARE(queued.status, NextStatus::Ready);
    engine.play();
    QTRY_VERIFY_WITH_TIMEOUT(engine.positionSeconds() > 0.2, 3000);

    const std::string id = engine.outputDevices().front().id;
    QVERIFY(engine.setOutputDevice(id).ok);
    QCOMPARE(engine.currentSerial(), first.serial);

    // The prepared track was forgotten with the old pipeline: the caller prepares it again, and the
    // gapless hand-over works on the new device.
    const auto again = engine.prepareNext(toPath(m_short));
    QCOMPARE(again.status, NextStatus::Ready);
    QVERIFY(again.serial != first.serial);
    QTRY_COMPARE_WITH_TIMEOUT(engine.currentSerial(), again.serial, 5000);
    QCOMPARE(engine.state(), PlaybackState::Playing);
}

void TestOutputDevice::unreadableFileAfterSwitchReportsMediaLost() {
#ifdef Q_OS_WIN
    QSKIP("Windows does not let a file that is open be deleted");
#endif
    const QString path = writeRamp(m_dir, "vanishing.wav", kRate);
    AudioEngine engine(nullBackend());
    QVERIFY(engine.load(toPath(path)).ok);
    const std::string id = engine.outputDevices().front().id;
    QVERIFY(QFile::remove(path));

    const auto result = engine.setOutputDevice(id);
    QVERIFY(result.ok);        // the device itself is fine…
    QVERIFY(result.mediaLost); // …but the file cannot be reopened
    QVERIFY(!engine.hasMedia());
    QVERIFY(engine.isReady());
    QVERIFY(engine.load(toPath(m_short)).ok); // and the engine is usable again
}

void TestOutputDevice::switchWithNothingLoadedWorks() {
    AudioEngine engine(nullBackend());
    const std::string id = engine.outputDevices().front().id;
    const auto result = engine.setOutputDevice(id);
    QVERIFY(result.ok);
    QVERIFY(!result.mediaLost);
    QVERIFY(engine.load(toPath(m_short)).ok);
}

void TestOutputDevice::manualEngineRefusesDeviceChange() {
    AudioEngine engine(manual());
    const auto result = engine.setOutputDevice("null:00");
    QVERIFY(!result.ok);
    QVERIFY(engine.outputDevices().empty());
    QVERIFY(engine.isReady());
}

void TestOutputDevice::realBackendListsAndSwitchesEveryDevice() {
    if (!qEnvironmentVariableIsSet("PULSE_TEST_REAL_AUDIO")) {
        QSKIP("set PULSE_TEST_REAL_AUDIO=1 to try the machine's real audio outputs (makes sound)");
    }
    AudioEngine engine{EngineOptions{}};
    QVERIFY2(engine.isReady(), engine.deviceError().c_str());
    const auto devices = engine.outputDevices();
    qInfo("%zu output device(s):", devices.size());
    std::set<std::string> ids;
    for (const auto& device : devices) {
        qInfo("  %s%s  [%s]", device.name.c_str(), device.isDefault ? " (default)" : "",
              device.id.c_str());
        QVERIFY(!device.id.empty() && device.id.find(':') != std::string::npos);
        QVERIFY2(ids.insert(device.id).second, "duplicate device id");
    }
    QVERIFY(!devices.empty());
    const auto again = engine.outputDevices();
    QCOMPARE(again.size(), devices.size());
    for (std::size_t i = 0; i < devices.size(); ++i) {
        QCOMPARE(again[i].id, devices[i].id);
    }

    const auto loaded = engine.load(toPath(m_long));
    QVERIFY(loaded.ok);
    engine.setVolume(0.05F); // a quiet ramp, not a pleasant sound
    engine.play();
    QTRY_VERIFY_WITH_TIMEOUT(engine.positionSeconds() > 0.3, 3000);
    for (const auto& device : devices) {
        const double before = engine.positionSeconds();
        const auto result = engine.setOutputDevice(device.id);
        qInfo("  -> %s: %s (%d Hz)", device.name.c_str(), result.ok ? "ok" : result.error.c_str(),
              engine.sampleRate());
        QVERIFY(engine.isReady());
        QVERIFY(!result.mediaLost);
        QCOMPARE(engine.currentSerial(), loaded.serial);
        QCOMPARE(engine.state(), PlaybackState::Playing);
        QVERIFY2(engine.positionSeconds() >= before - 0.05, "position went back");
        if (result.ok) {
            QCOMPARE(engine.outputDeviceId(), device.id);
        }
    }
    QVERIFY(engine.setOutputDevice({}).ok);
    QVERIFY(!engine.outputLost());
}

// --- The sample-rate dependent rebuild (manual engine) ----------------------------------------

void TestOutputDevice::rateChangeKeepsPositionAndContent() {
    AudioEngine engine(manual());
    const auto loaded = engine.load(toPath(m_ramp));
    QVERIFY(loaded.ok);
    engine.play();
    (void)render(engine, 10000); // 10000 input frames heard
    const double before = engine.positionSeconds();
    QVERIFY(std::abs(before - 10000.0 / kRate) < 0.005);

    engine.changeManualSampleRate(22050); // a device that runs at half the rate
    QCOMPARE(engine.sampleRate(), 22050);
    QCOMPARE(engine.currentSerial(), loaded.serial);
    QCOMPARE(engine.state(), PlaybackState::Playing);
    QVERIFY(std::abs(engine.positionSeconds() - before) < 0.002);
    QVERIFY(std::abs(engine.durationSeconds() - 30000.0 / kRate) < 0.005); // same length in seconds

    QVERIFY(settle(engine));
    QTest::qWait(50); // rendering outruns real time: let the decoder refill the ring
    const double resumedAt = engine.positionSeconds();
    // Past the 10 ms fade-in the output is the same ramp, now sampled every 2nd input frame.
    const auto out = render(engine, 600);
    for (std::size_t j = 300; j < 600; ++j) {
        const double inputFrame = resumedAt * kRate + 2.0 * static_cast<double>(j);
        const double expected = inputFrame / 32768.0;
        QVERIFY2(std::abs(static_cast<double>(out[j]) - expected) < 0.004,
                 qPrintable(QString("sample %1: got %2, expected %3")
                                .arg(j)
                                .arg(static_cast<double>(out[j]))
                                .arg(expected)));
    }
    QVERIFY(engine.positionSeconds() > resumedAt + 0.02); // and it is moving
}

void TestOutputDevice::rateChangeKeepsPausedAndStopped() {
    AudioEngine engine(manual());
    QVERIFY(engine.load(toPath(m_ramp)).ok);
    engine.play();
    (void)render(engine, 8000);
    engine.pause();
    const double paused = engine.positionSeconds();

    engine.changeManualSampleRate(48000);
    QCOMPARE(engine.state(), PlaybackState::Paused);
    QVERIFY(std::abs(engine.positionSeconds() - paused) < 0.002);
    QVERIFY(settle(engine));
    const auto silent = render(engine, 1000);
    QVERIFY(std::all_of(silent.begin(), silent.end(), [](float v) { return v == 0.0F; }));

    engine.stop();
    QVERIFY(settle(engine));
    engine.changeManualSampleRate(44100);
    QCOMPARE(engine.state(), PlaybackState::Stopped);
    QCOMPARE(engine.positionSeconds(), 0.0);
    engine.play();
    QTest::qWait(50);
    const auto out = render(engine, 600);
    QVERIFY(std::abs(static_cast<double>(out[500]) - 500.0 / 32768.0) < 0.002);
}

void TestOutputDevice::rateChangeInTheJoinWindowKeepsTheTrackBeingHeard() {
    // B is already being decoded behind A (the ring holds both) while the callback is still in A.
    AudioEngine engine(manual());
    const auto a = engine.load(toPath(m_rampA));
    QVERIFY(a.ok);
    const auto b = engine.prepareNext(toPath(m_rampB));
    QCOMPARE(b.status, NextStatus::Ready);
    engine.play();
    (void)render(engine, 5000);
    QTest::qWait(150); // let the decoder thread run through A and into B
    QCOMPARE(engine.currentSerial(), a.serial);

    engine.changeManualSampleRate(48000);
    QCOMPARE(engine.currentSerial(), a.serial); // still the track that was heard
    QVERIFY(std::abs(engine.positionSeconds() - 5000.0 / kRate) < 0.003);
    QVERIFY(std::abs(engine.durationSeconds() - 20000.0 / kRate) < 0.005);

    // B must be prepared again, then follows A.
    const auto again = engine.prepareNext(toPath(m_rampB));
    QCOMPARE(again.status, NextStatus::Ready);
    QVERIFY(settle(engine));
    for (int i = 0; i < 200 && engine.currentSerial() != again.serial; ++i) {
        (void)render(engine, 1000);
        QTest::qWait(1);
    }
    QCOMPARE(engine.currentSerial(), again.serial);
}

void TestOutputDevice::rateChangeThenPlaysThroughToTheEnd() {
    AudioEngine engine(manual());
    QVERIFY(engine.load(toPath(m_rampA)).ok);
    engine.play();
    (void)render(engine, 4000);
    engine.changeManualSampleRate(22050);
    QVERIFY(settle(engine));

    bool finished = false;
    for (int i = 0; i < 400 && !finished; ++i) {
        (void)render(engine, 500);
        finished = engine.consumeFinished();
        QTest::qWait(1);
    }
    QVERIFY(finished);
    QCOMPARE(engine.state(), PlaybackState::Stopped);
}

QTEST_MAIN(TestOutputDevice)
#include "test_outputdevice.moc"

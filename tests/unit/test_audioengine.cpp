#include "audio/AudioEngine.h"
#include "audio/ChannelGains.h"
#include "audio/RingBuffer.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

using pulse::audio::AudioEngine;
using pulse::audio::EngineOptions;
using pulse::audio::PlaybackState;

namespace {

/// Writes a 16-bit PCM stereo WAV file (a 440 Hz sine) and returns its path.
QString writeWav(const QTemporaryDir& dir, const QString& name, double seconds,
                 int sampleRate = 44100) {
    const auto frames = static_cast<std::uint32_t>(seconds * sampleRate);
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
    put16(1); // PCM
    put16(2); // channels
    put32(static_cast<std::uint32_t>(sampleRate));
    put32(static_cast<std::uint32_t>(sampleRate) * 4);
    put16(4);
    put16(16);
    wav.append("data");
    put32(dataBytes);
    for (std::uint32_t i = 0; i < frames; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const auto sample =
            static_cast<std::int16_t>(12000.0 * std::sin(2.0 * std::numbers::pi * 440.0 * t));
        put16(static_cast<std::uint16_t>(sample));
        put16(static_cast<std::uint16_t>(sample));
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

} // namespace

class TestAudioEngine : public QObject {
    Q_OBJECT

private slots:
    // RingBuffer
    void ringWritesAndReads();
    void ringWrapsAround();
    void ringRefusesOverflow();
    void ringDiscardAllDropsData();
    // ChannelGains
    void gainsAtCentre();
    void balanceAttenuatesOppositeChannelOnly();
    void gainsAreClamped();
    // Engine
    void initTestCase();
    void loadReportsDuration();
    void loadMissingFileFails();
    void loadGarbageFileFails();
    void failedLoadKeepsCurrentFile();
    void commandsWithoutMediaAreHarmless();
    void playAdvancesPosition();
    void pauseHoldsPosition();
    void parkingTheOutputKeepsPauseAndResumeWorking();
    void parkingIsRefusedWhilePlaying();
    void seekFlushIsServedWhileParked();
    void loadAndStopWorkWhileParked();
    void seekMovesPositionImmediatelyAndPlaybackContinues();
    void seekWhileStoppedMovesPosition();
    void seekIsClampedToFile();
    void stopRewinds();
    void playsToTheEndThenStops();
    void playAfterEndRestartsFromBeginning();
    void volumeAndBalanceAreClamped();

private:
    QTemporaryDir m_dir;
    QString m_short;  // 1 s
    QString m_longer; // 5 s
};

// --- RingBuffer -------------------------------------------------------------------------------

void TestAudioEngine::ringWritesAndReads() {
    pulse::audio::RingBuffer ring(8);
    QCOMPARE(ring.capacity(), std::size_t{8});
    const float in[] = {1, 2, 3, 4};
    QCOMPARE(ring.write(in, 4), std::size_t{4});
    QCOMPARE(ring.readAvailable(), std::size_t{4});
    QCOMPARE(ring.writeAvailable(), std::size_t{4});
    float out[4] = {};
    QCOMPARE(ring.read(out, 4), std::size_t{4});
    QCOMPARE(out[0], 1.0F);
    QCOMPARE(out[3], 4.0F);
    QCOMPARE(ring.readAvailable(), std::size_t{0});
}

void TestAudioEngine::ringWrapsAround() {
    pulse::audio::RingBuffer ring(4);
    float buf[3] = {};
    for (int round = 0; round < 10; ++round) {
        const float in[] = {float(round), float(round + 100), float(round + 200)};
        QCOMPARE(ring.write(in, 3), std::size_t{3});
        QCOMPARE(ring.read(buf, 3), std::size_t{3});
        QCOMPARE(buf[0], float(round));
        QCOMPARE(buf[2], float(round + 200));
    }
}

void TestAudioEngine::ringRefusesOverflow() {
    pulse::audio::RingBuffer ring(4);
    const float in[] = {1, 2, 3, 4, 5, 6};
    QCOMPARE(ring.write(in, 6), std::size_t{4}); // only what fits
    QCOMPARE(ring.writeAvailable(), std::size_t{0});
}

void TestAudioEngine::ringDiscardAllDropsData() {
    pulse::audio::RingBuffer ring(8);
    const float in[] = {1, 2, 3};
    ring.write(in, 3);
    ring.discardAll();
    QCOMPARE(ring.readAvailable(), std::size_t{0});
    QCOMPARE(ring.writeAvailable(), std::size_t{8});
}

// --- ChannelGains -----------------------------------------------------------------------------

void TestAudioEngine::gainsAtCentre() {
    const auto g = pulse::audio::channelGains(0.5F, 0.0F);
    QCOMPARE(g.left, 0.5F);
    QCOMPARE(g.right, 0.5F);
}

void TestAudioEngine::balanceAttenuatesOppositeChannelOnly() {
    const auto right = pulse::audio::channelGains(1.0F, 0.5F);
    QCOMPARE(right.left, 0.5F);
    QCOMPARE(right.right, 1.0F);
    const auto left = pulse::audio::channelGains(1.0F, -1.0F);
    QCOMPARE(left.left, 1.0F);
    QCOMPARE(left.right, 0.0F);
}

void TestAudioEngine::gainsAreClamped() {
    const auto g = pulse::audio::channelGains(5.0F, 9.0F);
    QCOMPARE(g.left, 0.0F);
    QCOMPARE(g.right, 1.0F);
    const auto silent = pulse::audio::channelGains(-1.0F, 0.0F);
    QCOMPARE(silent.left, 0.0F);
}

// --- Engine -----------------------------------------------------------------------------------

namespace {
/// Tests run against miniaudio's silent null backend (real-time paced, no sound card needed).
/// Set PULSE_TEST_REAL_AUDIO=1 to exercise the real default output device instead.
EngineOptions testOptions() {
    EngineOptions options;
    options.useNullBackend = !qEnvironmentVariableIsSet("PULSE_TEST_REAL_AUDIO");
    return options;
}
} // namespace

void TestAudioEngine::initTestCase() {
    QVERIFY(m_dir.isValid());
    m_short = writeWav(m_dir, "short.wav", 1.0);
    m_longer = writeWav(m_dir, "longer.wav", 5.0);
}

void TestAudioEngine::loadReportsDuration() {
    AudioEngine engine(testOptions());
    QVERIFY2(engine.isReady(), engine.deviceError().c_str());
    QVERIFY(!engine.hasMedia());
    const auto result = engine.load(toPath(m_short));
    QVERIFY2(result.ok, result.error.c_str());
    QVERIFY(engine.hasMedia());
    QCOMPARE_NE(engine.sampleRate(), 0);
    QVERIFY(std::abs(engine.durationSeconds() - 1.0) < 0.01);
    QCOMPARE(engine.state(), PlaybackState::Stopped);
    QCOMPARE(engine.positionSeconds(), 0.0);
}

void TestAudioEngine::loadMissingFileFails() {
    AudioEngine engine(testOptions());
    const auto result = engine.load(toPath(m_dir.filePath("nope.wav")));
    QVERIFY(!result.ok);
    QVERIFY(!result.error.empty());
    QVERIFY(!engine.hasMedia());
}

void TestAudioEngine::loadGarbageFileFails() {
    const QString path = m_dir.filePath("garbage.mp3");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(QByteArray(4096, '\x5A'));
    file.close();

    AudioEngine engine(testOptions());
    const auto result = engine.load(toPath(path));
    QVERIFY(!result.ok);
    QVERIFY(!engine.hasMedia());
}

void TestAudioEngine::failedLoadKeepsCurrentFile() {
    AudioEngine engine(testOptions());
    QVERIFY(engine.load(toPath(m_short)).ok);
    QVERIFY(!engine.load(toPath(m_dir.filePath("nope.wav"))).ok);
    QVERIFY(engine.hasMedia());
    QVERIFY(std::abs(engine.durationSeconds() - 1.0) < 0.01);
}

void TestAudioEngine::commandsWithoutMediaAreHarmless() {
    AudioEngine engine(testOptions());
    engine.play();
    engine.pause();
    engine.seek(3.0);
    engine.stop();
    QCOMPARE(engine.state(), PlaybackState::Stopped);
    QCOMPARE(engine.positionSeconds(), 0.0);
    QVERIFY(!engine.consumeFinished());
}

void TestAudioEngine::playAdvancesPosition() {
    AudioEngine engine(testOptions());
    QVERIFY(engine.load(toPath(m_longer)).ok);
    engine.play();
    QCOMPARE(engine.state(), PlaybackState::Playing);
    QTRY_VERIFY_WITH_TIMEOUT(engine.positionSeconds() > 0.3, 3000);
    QCOMPARE(engine.underrunCount(), std::uint64_t{0});
}

void TestAudioEngine::pauseHoldsPosition() {
    AudioEngine engine(testOptions());
    QVERIFY(engine.load(toPath(m_longer)).ok);
    engine.play();
    QTRY_VERIFY_WITH_TIMEOUT(engine.positionSeconds() > 0.2, 3000);
    engine.pause();
    QCOMPARE(engine.state(), PlaybackState::Paused);
    QTest::qWait(100); // let the short fade-out finish
    const double held = engine.positionSeconds();
    QTest::qWait(300);
    QCOMPARE(engine.positionSeconds(), held);

    engine.play(); // resume
    QTRY_VERIFY_WITH_TIMEOUT(engine.positionSeconds() > held + 0.1, 3000);
}

void TestAudioEngine::parkingTheOutputKeepsPauseAndResumeWorking() {
    AudioEngine engine(testOptions());
    QVERIFY(engine.load(toPath(m_longer)).ok);
    engine.play();
    QTRY_VERIFY_WITH_TIMEOUT(engine.positionSeconds() > 0.2, 3000);
    engine.pause();
    QTest::qWait(100); // the fade-out is over
    const double held = engine.positionSeconds();

    engine.parkOutput();
    QVERIFY(engine.outputParked());
    QVERIFY(!engine.outputLost()); // resting is not a loss
    QTest::qWait(300);
    QCOMPARE(engine.positionSeconds(), held);

    engine.play(); // wakes the device by itself
    QVERIFY(!engine.outputParked());
    QVERIFY(!engine.outputLost());
    QTRY_VERIFY_WITH_TIMEOUT(engine.positionSeconds() > held + 0.1, 3000);
    QCOMPARE(engine.state(), PlaybackState::Playing);
}

void TestAudioEngine::parkingIsRefusedWhilePlaying() {
    AudioEngine engine(testOptions());
    QVERIFY(engine.load(toPath(m_longer)).ok);
    engine.play();
    engine.parkOutput();
    QVERIFY(!engine.outputParked());
    QTRY_VERIFY_WITH_TIMEOUT(engine.positionSeconds() > 0.2, 3000); // still playing
}

void TestAudioEngine::seekFlushIsServedWhileParked() {
    // The decoder thread waits for the real-time callback to flush after a seek: a parked device
    // must be woken by the seek, or the position would never arrive.
    AudioEngine engine(testOptions());
    QVERIFY(engine.load(toPath(m_longer)).ok);
    engine.parkOutput(); // stopped: nothing to hear
    QVERIFY(engine.outputParked());
    engine.seek(2.0);
    QVERIFY(!engine.outputParked());
    QTRY_VERIFY_WITH_TIMEOUT(!engine.seeking(), 3000);
    QVERIFY(std::abs(engine.positionSeconds() - 2.0) < 0.01);
    engine.play();
    QTRY_VERIFY_WITH_TIMEOUT(engine.positionSeconds() > 2.1, 3000);
}

void TestAudioEngine::loadAndStopWorkWhileParked() {
    AudioEngine engine(testOptions());
    engine.parkOutput(); // no file at all
    QVERIFY(engine.outputParked());
    QVERIFY(engine.load(toPath(m_longer)).ok); // its first flush needs the callback
    QVERIFY(!engine.outputParked());
    engine.play();
    QTRY_VERIFY_WITH_TIMEOUT(engine.positionSeconds() > 0.2, 3000);
    engine.pause();
    QTest::qWait(100);
    engine.parkOutput();
    QVERIFY(engine.outputParked());
    engine.stop(); // rewinds: a seek to 0
    QVERIFY(!engine.outputParked());
    QTRY_VERIFY_WITH_TIMEOUT(engine.positionSeconds() < 0.01 && !engine.seeking(), 3000);
    QCOMPARE(engine.state(), PlaybackState::Stopped);
}

void TestAudioEngine::seekMovesPositionImmediatelyAndPlaybackContinues() {
    AudioEngine engine(testOptions());
    QVERIFY(engine.load(toPath(m_longer)).ok);
    engine.play();
    QTRY_VERIFY_WITH_TIMEOUT(engine.positionSeconds() > 0.1, 3000);

    engine.seek(3.0);
    QVERIFY(std::abs(engine.positionSeconds() - 3.0) < 0.01); // reports the target at once
    QTRY_VERIFY_WITH_TIMEOUT(engine.positionSeconds() > 3.1, 3000);
    QVERIFY(engine.positionSeconds() < 4.0);
}

void TestAudioEngine::seekWhileStoppedMovesPosition() {
    AudioEngine engine(testOptions());
    QVERIFY(engine.load(toPath(m_longer)).ok);
    engine.seek(2.0);
    QTRY_VERIFY_WITH_TIMEOUT(std::abs(engine.positionSeconds() - 2.0) < 0.01, 3000);
    QCOMPARE(engine.state(), PlaybackState::Stopped);
    QTest::qWait(150);
    QVERIFY(std::abs(engine.positionSeconds() - 2.0) < 0.01);
}

void TestAudioEngine::seekIsClampedToFile() {
    AudioEngine engine(testOptions());
    QVERIFY(engine.load(toPath(m_short)).ok);
    engine.seek(-5.0);
    QCOMPARE(engine.positionSeconds(), 0.0);
    engine.seek(100.0);
    QVERIFY(std::abs(engine.positionSeconds() - 1.0) < 0.01);
}

void TestAudioEngine::stopRewinds() {
    AudioEngine engine(testOptions());
    QVERIFY(engine.load(toPath(m_longer)).ok);
    engine.play();
    QTRY_VERIFY_WITH_TIMEOUT(engine.positionSeconds() > 0.3, 3000);
    engine.stop();
    QCOMPARE(engine.state(), PlaybackState::Stopped);
    QTRY_COMPARE_WITH_TIMEOUT(engine.positionSeconds(), 0.0, 3000);
    QTest::qWait(150);
    QCOMPARE(engine.positionSeconds(), 0.0);
}

void TestAudioEngine::playsToTheEndThenStops() {
    AudioEngine engine(testOptions());
    QVERIFY(engine.load(toPath(m_short)).ok);
    engine.play();
    QTRY_VERIFY_WITH_TIMEOUT(engine.state() == PlaybackState::Stopped, 5000);
    QVERIFY(engine.consumeFinished());
    QVERIFY(!engine.consumeFinished()); // reported once
    QVERIFY(std::abs(engine.positionSeconds() - 1.0) < 0.05);
}

void TestAudioEngine::playAfterEndRestartsFromBeginning() {
    AudioEngine engine(testOptions());
    QVERIFY(engine.load(toPath(m_short)).ok);
    engine.play();
    QTRY_VERIFY_WITH_TIMEOUT(engine.state() == PlaybackState::Stopped, 5000);
    engine.play();
    QTRY_VERIFY_WITH_TIMEOUT(engine.state() == PlaybackState::Playing &&
                                 engine.positionSeconds() > 0.05 && engine.positionSeconds() < 0.8,
                             3000);
}

void TestAudioEngine::volumeAndBalanceAreClamped() {
    AudioEngine engine(testOptions());
    engine.setVolume(2.0F);
    QCOMPARE(engine.volume(), 1.0F);
    engine.setVolume(-1.0F);
    QCOMPARE(engine.volume(), 0.0F);
    engine.setBalance(-3.0F);
    QCOMPARE(engine.balance(), -1.0F);
    engine.setBalance(0.25F);
    QCOMPARE(engine.balance(), 0.25F);
}

QTEST_GUILESS_MAIN(TestAudioEngine)
#include "test_audioengine.moc"

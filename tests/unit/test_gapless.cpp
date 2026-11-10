// Gapless playback and the "prepared next track" protocol of AudioEngine, checked sample by sample.
//
// The engine runs without a device (`manualSampleRate`): this thread plays the role of the audio
// callback and renders exactly what it wants, while the real decoder thread works in the
// background. Every test file is a ramp (frame i has the value `offset + i`), so a dropped,
// repeated or reordered frame shows up as a jump in the output.
#include "audio/AudioEngine.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include <cmath>
#include <cstdint>
#include <vector>

using pulse::audio::AudioEngine;
using pulse::audio::EngineOptions;
using pulse::audio::NextStatus;
using pulse::audio::PlaybackState;

namespace {

constexpr int kRate = 44100;

struct Ramp {
    QString path;
    std::int64_t frames = 0;
    int offset = 0; ///< value of frame 0 (16-bit units)
};

/// 16-bit stereo WAV whose both channels hold `offset + frame`.
Ramp writeRamp(const QTemporaryDir& dir, const QString& name, std::int64_t frames, int offset) {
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
        const auto v = static_cast<std::uint16_t>(static_cast<std::int16_t>(offset + i));
        put16(v);
        put16(v);
    }
    const QString path = dir.filePath(name);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        qFatal("cannot create test file");
    }
    file.write(wav);
    return {path, frames, offset};
}

std::filesystem::path toPath(const QString& s) {
    return std::filesystem::path(s.toStdString());
}

EngineOptions manual() {
    EngineOptions options;
    options.manualSampleRate = kRate;
    return options;
}

/// Renders @p frames frames in chunks and returns the left channel.
std::vector<float> renderFrames(AudioEngine& engine, std::size_t frames, std::size_t chunk = 500) {
    std::vector<float> left;
    left.reserve(frames);
    std::vector<float> buffer(chunk * 2);
    while (left.size() < frames) {
        const std::size_t n = std::min(chunk, frames - left.size());
        engine.renderOffline(buffer.data(), static_cast<std::uint32_t>(n));
        for (std::size_t i = 0; i < n; ++i) {
            left.push_back(buffer[2 * i]);
        }
    }
    return left;
}

/// Renders until the engine reports the natural end of playback. Offline rendering is faster than
/// real time, so the decoder thread needs a moment to notice that nothing follows.
bool renderUntilFinished(AudioEngine& engine, std::size_t maxFrames = 200000) {
    std::vector<float> buffer(1000);
    for (std::size_t done = 0; done < maxFrames; done += 500) {
        engine.renderOffline(buffer.data(), 500);
        if (engine.consumeFinished()) {
            return true;
        }
        QTest::qWait(1);
    }
    return false;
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

/// Output frames [from, from+count) must be frames [trackFrom, ...) of @p track, untouched.
bool matchesRamp(const std::vector<float>& out, std::size_t from, std::size_t count,
                 const Ramp& track, std::int64_t trackFrom) {
    for (std::size_t j = 0; j < count; ++j) {
        const float expected =
            static_cast<float>(track.offset + trackFrom + static_cast<std::int64_t>(j)) / 32768.0F;
        if (std::abs(out[from + j] - expected) > 3e-5F) {
            qWarning("frame %zu: got %f, expected %f (track frame %lld)", from + j,
                     static_cast<double>(out[from + j]), static_cast<double>(expected),
                     static_cast<long long>(trackFrom + static_cast<std::int64_t>(j)));
            return false;
        }
    }
    return true;
}

bool isSilent(const std::vector<float>& out, std::size_t from, std::size_t count) {
    for (std::size_t j = 0; j < count; ++j) {
        if (out[from + j] != 0.0F) {
            return false;
        }
    }
    return true;
}

} // namespace

class TestGapless : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void tracksJoinWithoutAGapOrAnOverlap();
    void positionDurationAndSerialSwitchAtTheBoundary();
    void finishedIsOnlyRaisedAfterTheLastTrack();
    void sameFileCanFollowItself();
    void preparingTheSameFileIsFree();
    void preparingReplacesThePreviousChoice();
    void cancelAndTooLate();
    void failedPreparationDiscardsTheOldChoice();
    void loadForgetsThePreparedTrack();
    void nothingToFollowSealsTheTrackUntilItIsRewound();
    void seekInTheTailOfATrackStaysInThatTrack();
    void stopInTheTailRewindsThatTrackAndKeepsTheSuccessor();
    void seekAfterTheBoundaryStaysInTheNewTrack();
    void pausedEngineDoesNotCrossTheBoundary();
    void repeatedSeeksAcrossTheBoundaryNeverCorruptTheStream();

private:
    QTemporaryDir m_dir;
    Ramp m_a;    // 0.30 s, ramp from 0
    Ramp m_b;    // 0.50 s, ramp from -20000
    Ramp m_c;    // 0.20 s, ramp from 10000
    Ramp m_long; // 5 s, ramp from -15000: far longer than the ring buffer
};

void TestGapless::initTestCase() {
    QVERIFY(m_dir.isValid());
    m_a = writeRamp(m_dir, "a.wav", 13230, 0);
    m_b = writeRamp(m_dir, "b.wav", 22050, -20000);
    m_c = writeRamp(m_dir, "c.wav", 8820, 10000);
    m_long = writeRamp(m_dir, "long.wav", 5 * kRate, -15000);
}

void TestGapless::tracksJoinWithoutAGapOrAnOverlap() {
    AudioEngine engine(manual());
    QVERIFY(engine.isReady());
    QVERIFY(engine.load(toPath(m_a.path)).ok);
    QCOMPARE(engine.prepareNext(toPath(m_b.path)).status, NextStatus::Ready);
    QTest::qWait(200); // the decoder thread decodes A, then moves on to B on its own
    engine.play();

    const std::size_t total = static_cast<std::size_t>(m_a.frames + m_b.frames);
    const auto out = renderFrames(engine, total);

    // After the 10 ms fade-in: all of A, then all of B, back to back.
    QVERIFY(matchesRamp(out, 1000, static_cast<std::size_t>(m_a.frames) - 1000, m_a, 1000));
    QVERIFY(matchesRamp(out, static_cast<std::size_t>(m_a.frames),
                        static_cast<std::size_t>(m_b.frames), m_b, 0));
    QCOMPARE(engine.underrunCount(), std::uint64_t{0}); // no hole at the join

    QVERIFY(renderUntilFinished(engine));
    const auto tail = renderFrames(engine, 1000);
    QVERIFY(isSilent(tail, 0, 1000));
}

void TestGapless::positionDurationAndSerialSwitchAtTheBoundary() {
    AudioEngine engine(manual());
    const auto a = engine.load(toPath(m_a.path));
    const auto b = engine.prepareNext(toPath(m_b.path));
    QVERIFY(a.ok);
    QCOMPARE(b.status, NextStatus::Ready);
    QVERIFY(a.serial != b.serial);
    QTest::qWait(200);
    engine.play();

    renderFrames(engine, 12000);
    QCOMPARE(engine.currentSerial(), a.serial);
    QVERIFY(std::abs(engine.positionSeconds() - 12000.0 / kRate) < 1e-6);
    QVERIFY(std::abs(engine.durationSeconds() - 0.3) < 0.001);

    renderFrames(engine, 1730); // 13730: 500 frames into B
    QCOMPARE(engine.currentSerial(), b.serial);
    QVERIFY(std::abs(engine.positionSeconds() - 500.0 / kRate) < 1e-6);
    QVERIFY(std::abs(engine.durationSeconds() - 0.5) < 0.001);
}

void TestGapless::finishedIsOnlyRaisedAfterTheLastTrack() {
    AudioEngine engine(manual());
    QVERIFY(engine.load(toPath(m_a.path)).ok);
    QVERIFY(engine.prepareNext(toPath(m_b.path)).status == NextStatus::Ready);
    QTest::qWait(200);
    engine.play();

    renderFrames(engine, static_cast<std::size_t>(m_a.frames) + 3000); // well into B
    QVERIFY(!engine.consumeFinished());
    QCOMPARE(engine.state(), PlaybackState::Playing);

    QVERIFY(renderUntilFinished(engine)); // through the end of B
    QVERIFY(!engine.consumeFinished());   // reported once
    QCOMPARE(engine.state(), PlaybackState::Stopped);
}

void TestGapless::sameFileCanFollowItself() {
    AudioEngine engine(manual());
    QVERIFY(engine.load(toPath(m_a.path)).ok);
    QCOMPARE(engine.prepareNext(toPath(m_a.path)).status, NextStatus::Ready); // "repeat one"
    QTest::qWait(200);
    engine.play();
    const auto out = renderFrames(engine, static_cast<std::size_t>(2 * m_a.frames));
    QVERIFY(matchesRamp(out, 1000, static_cast<std::size_t>(m_a.frames) - 1000, m_a, 1000));
    QVERIFY(matchesRamp(out, static_cast<std::size_t>(m_a.frames),
                        static_cast<std::size_t>(m_a.frames), m_a, 0));
}

void TestGapless::preparingTheSameFileIsFree() {
    AudioEngine engine(manual());
    QVERIFY(engine.load(toPath(m_long.path)).ok);
    const auto first = engine.prepareNext(toPath(m_b.path));
    const auto again = engine.prepareNext(toPath(m_b.path));
    QCOMPARE(first.status, NextStatus::Ready);
    QCOMPARE(again.status, NextStatus::Ready);
    QCOMPARE(again.serial, first.serial); // not reopened
}

void TestGapless::preparingReplacesThePreviousChoice() {
    AudioEngine engine(manual());
    QVERIFY(engine.load(toPath(m_long.path)).ok); // 5 s: the decoder is nowhere near its end
    const auto b = engine.prepareNext(toPath(m_b.path));
    const auto c = engine.prepareNext(toPath(m_c.path));
    QCOMPARE(c.status, NextStatus::Ready);
    QVERIFY(c.serial != b.serial);
}

void TestGapless::cancelAndTooLate() {
    AudioEngine engine(manual());
    QVERIFY(engine.load(toPath(m_long.path)).ok);
    QCOMPARE(engine.prepareNext(toPath(m_b.path)).status, NextStatus::Ready);
    QVERIFY(engine.cancelNext()); // still possible: the decoder is far from the end
    QVERIFY(engine.cancelNext()); // nothing to cancel is fine too

    // Short track: the decoder reaches its end, takes the prepared track and commits to it.
    QVERIFY(engine.load(toPath(m_a.path)).ok);
    QCOMPARE(engine.prepareNext(toPath(m_b.path)).status, NextStatus::Ready);
    QTest::qWait(200);
    QVERIFY(!engine.cancelNext());
    QCOMPARE(engine.prepareNext(toPath(m_c.path)).status, NextStatus::TooLate);
    // The commitment holds: B follows, not C.
    engine.play();
    const auto out = renderFrames(engine, static_cast<std::size_t>(m_a.frames + 3000));
    QVERIFY(matchesRamp(out, static_cast<std::size_t>(m_a.frames), 3000, m_b, 0));
}

void TestGapless::failedPreparationDiscardsTheOldChoice() {
    AudioEngine engine(manual());
    QVERIFY(engine.load(toPath(m_long.path)).ok); // the decoder is far from its end
    const auto first = engine.prepareNext(toPath(m_b.path));
    QCOMPARE(first.status, NextStatus::Ready);
    const auto bad = engine.prepareNext(toPath(m_dir.filePath("missing.wav")));
    QCOMPARE(bad.status, NextStatus::Failed);
    QCOMPARE(bad.code, pulse::audio::LoadError::NotFound);
    QVERIFY(!bad.error.empty());
    // B was dropped by the failure: preparing it again opens it anew.
    const auto again = engine.prepareNext(toPath(m_b.path));
    QCOMPARE(again.status, NextStatus::Ready);
    QVERIFY(again.serial != first.serial);
}

void TestGapless::loadForgetsThePreparedTrack() {
    AudioEngine engine(manual());
    QVERIFY(engine.load(toPath(m_long.path)).ok);
    QCOMPARE(engine.prepareNext(toPath(m_b.path)).status, NextStatus::Ready);
    const auto c = engine.load(toPath(m_c.path));
    QVERIFY(c.ok);
    QCOMPARE(engine.currentSerial(), c.serial);
    QTest::qWait(200);
    engine.play();
    renderFrames(engine, static_cast<std::size_t>(m_c.frames) - 1000);
    QVERIFY(renderUntilFinished(engine)); // nothing follows C
    QVERIFY(std::abs(engine.positionSeconds() - 0.2) < 0.01);
}

void TestGapless::nothingToFollowSealsTheTrackUntilItIsRewound() {
    AudioEngine engine(manual());
    QVERIFY(engine.load(toPath(m_a.path)).ok);
    QTest::qWait(200);
    // The decoder is at the end of A, but A has not been played: a successor is still welcome,
    // also after a pause.
    QCOMPARE(engine.prepareNext(toPath(m_b.path)).status, NextStatus::Ready);
    QVERIFY(engine.cancelNext());

    engine.play();
    renderFrames(engine, static_cast<std::size_t>(m_a.frames) - 1000); // ~22 ms of A left
    QTest::qWait(100);                                                 // the decoder gives up
    QCOMPARE(engine.prepareNext(toPath(m_b.path)).status, NextStatus::TooLate);
    QVERIFY(engine.cancelNext()); // nothing will follow: cancelling is trivially true

    engine.seek(0.0); // rewinding makes a successor possible again
    QCOMPARE(engine.prepareNext(toPath(m_b.path)).status, NextStatus::Ready);
    QVERIFY(settle(engine));
    QTest::qWait(100);
    const auto out = renderFrames(engine, static_cast<std::size_t>(m_a.frames + 2000));
    QVERIFY(matchesRamp(out, 1000, static_cast<std::size_t>(m_a.frames) - 1000, m_a, 1000));
    QVERIFY(matchesRamp(out, static_cast<std::size_t>(m_a.frames), 2000, m_b, 0));
}

void TestGapless::seekInTheTailOfATrackStaysInThatTrack() {
    AudioEngine engine(manual());
    const auto a = engine.load(toPath(m_a.path));
    QVERIFY(a.ok);
    QCOMPARE(engine.prepareNext(toPath(m_b.path)).status, NextStatus::Ready);
    QTest::qWait(200); // A is fully decoded and the decoder already works on B

    engine.seek(0.1); // 4410: inside A, whose decoder has been released by the move to B
    QVERIFY(settle(engine));
    QCOMPARE(engine.currentSerial(), a.serial);
    QVERIFY(std::abs(engine.positionSeconds() - 0.1) < 1e-4);
    QVERIFY(std::abs(engine.durationSeconds() - 0.3) < 0.001);

    QTest::qWait(200);
    engine.play();
    const std::size_t rest = static_cast<std::size_t>(m_a.frames - 4410);
    const auto out = renderFrames(engine, rest + static_cast<std::size_t>(m_b.frames));
    QVERIFY(matchesRamp(out, 1000, rest - 1000, m_a, 4410 + 1000));
    QVERIFY(
        matchesRamp(out, rest, static_cast<std::size_t>(m_b.frames), m_b, 0)); // B still follows
}

void TestGapless::stopInTheTailRewindsThatTrackAndKeepsTheSuccessor() {
    AudioEngine engine(manual());
    const auto a = engine.load(toPath(m_a.path));
    QVERIFY(a.ok);
    QCOMPARE(engine.prepareNext(toPath(m_b.path)).status, NextStatus::Ready);
    QTest::qWait(200);
    engine.play();
    renderFrames(engine, 12000); // near the end of A, B already committed

    engine.stop();
    QVERIFY(settle(engine));
    QCOMPARE(engine.state(), PlaybackState::Stopped);
    QCOMPARE(engine.currentSerial(), a.serial);
    QCOMPARE(engine.positionSeconds(), 0.0);

    QTest::qWait(200);
    engine.play();
    const auto out = renderFrames(engine, static_cast<std::size_t>(m_a.frames + 3000));
    QVERIFY(matchesRamp(out, 1000, static_cast<std::size_t>(m_a.frames) - 1000, m_a, 1000));
    QVERIFY(matchesRamp(out, static_cast<std::size_t>(m_a.frames), 3000, m_b, 0));
}

void TestGapless::seekAfterTheBoundaryStaysInTheNewTrack() {
    AudioEngine engine(manual());
    QVERIFY(engine.load(toPath(m_a.path)).ok);
    const auto b = engine.prepareNext(toPath(m_b.path));
    QTest::qWait(200);
    engine.play();
    renderFrames(engine, static_cast<std::size_t>(m_a.frames) + 1000); // 1000 frames into B
    QCOMPARE(engine.currentSerial(), b.serial);

    engine.seek(0.25); // 11025 in B
    QVERIFY(settle(engine));
    QCOMPARE(engine.currentSerial(), b.serial);
    QVERIFY(std::abs(engine.positionSeconds() - 0.25) < 1e-4);
    QTest::qWait(100);
    const auto out = renderFrames(engine, 2000);
    QVERIFY(matchesRamp(out, 1000, 1000, m_b, 11025 + 1000));
}

void TestGapless::pausedEngineDoesNotCrossTheBoundary() {
    AudioEngine engine(manual());
    const auto a = engine.load(toPath(m_a.path));
    QCOMPARE(engine.prepareNext(toPath(m_b.path)).status, NextStatus::Ready);
    QTest::qWait(200);
    engine.play();
    renderFrames(engine, 12000);
    engine.pause();
    renderFrames(engine, 2000); // paused: the fade-out finishes, nothing more is consumed
    const double held = engine.positionSeconds();
    renderFrames(engine, 5000);
    QCOMPARE(engine.positionSeconds(), held);
    QVERIFY(held < 0.3);
    QCOMPARE(engine.currentSerial(), a.serial);
}

void TestGapless::repeatedSeeksAcrossTheBoundaryNeverCorruptTheStream() {
    // Hammer the tail/boundary logic: seeks and stops at every phase of a short A -> B hand-over,
    // with the decoder thread racing us. Whatever happens, what is heard must be a clean piece of
    // A followed by B from its start (or the tail of A again).
    for (int round = 0; round < 25; ++round) {
        AudioEngine engine(manual());
        const auto a = engine.load(toPath(m_a.path));
        QVERIFY(a.ok);
        QCOMPARE(engine.prepareNext(toPath(m_b.path)).status, NextStatus::Ready);
        if (round % 5 != 0) {
            QTest::qWait(round % 5 * 30);
        }
        engine.play();
        renderFrames(engine, static_cast<std::size_t>(round) * 500);
        if (round % 2 == 0) {
            engine.seek(0.2 + round * 0.002);
        } else {
            engine.stop();
            engine.play();
        }
        QVERIFY(settle(engine));
        QTest::qWait(60);

        const auto serialAfterSeek = engine.currentSerial();
        const double positionAfterSeek = engine.positionSeconds();
        QVERIFY(serialAfterSeek == a.serial); // a seek in A never lands in B
        const auto first = static_cast<std::int64_t>(std::llround(positionAfterSeek * kRate));

        const std::size_t aLeft = static_cast<std::size_t>(m_a.frames - first);
        const auto out = renderFrames(engine, aLeft + 1500);
        QVERIFY(aLeft > 1100);
        QVERIFY(matchesRamp(out, 1000, aLeft - 1000, m_a, first + 1000));
        QVERIFY(matchesRamp(out, aLeft, 1500, m_b, 0));
    }
}

QTEST_GUILESS_MAIN(TestGapless)
#include "test_gapless.moc"

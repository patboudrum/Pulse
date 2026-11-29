#include "audio/AudioEngine.h"
#include "audio/Decoder.h"

#include <QByteArray>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <vector>

using pulse::audio::AudioEngine;
using pulse::audio::EngineOptions;
using pulse::audio::IDecoder;
using pulse::audio::LoadError;
using pulse::audio::OpenResult;

namespace {

constexpr int kRate = 48000;

QString fixture(const char* name) {
    return QString::fromUtf8(PULSE_SOURCE_DIR) + "/tests/data/" + name;
}

std::filesystem::path toPath(const QString& s) {
    return std::filesystem::path(QFile::encodeName(s).toStdString());
}

struct Decoded {
    std::vector<float> samples; ///< interleaved stereo
    [[nodiscard]] std::size_t frames() const { return samples.size() / 2; }
    [[nodiscard]] float peak() const {
        float peak = 0.0F;
        for (const float v : samples) {
            peak = std::max(peak, std::abs(v));
        }
        return peak;
    }
};

Decoded readAll(IDecoder& decoder) {
    Decoded out;
    std::vector<float> chunk(4096 * 2);
    while (true) {
        const std::size_t n = decoder.read(chunk.data(), 4096);
        if (n == 0) {
            break;
        }
        out.samples.insert(out.samples.end(), chunk.begin(), chunk.begin() + n * 2);
    }
    return out;
}

QByteArray readFile(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

class TestDecoders : public QObject {
    Q_OBJECT

private slots:
    void decodesEveryFormat_data();
    void decodesEveryFormat();
    void mp4EndPaddingIsTrimmedToTheDeclaredLength();
    void opusDurationExcludesThePreSkip();
    void monoLowRateIsUpmixedAndResampled();
    void seekResumesAtTheRequestedPosition_data();
    void seekResumesAtTheRequestedPosition();
    void seekBackAfterTheEndWorks();
    void engineLoadsAndReportsDuration_data();
    void engineLoadsAndReportsDuration();

    void missingFileIsNotFound();
    void directoryIsUnreadable();
    void emptyFileIsUnsupported();
    void textFileIsUnsupported();
    void garbageWithAudioExtensionIsUnsupported();
    void imageHasNoAudio();
    void truncatedFilesNeverCrash_data();
    void truncatedFilesNeverCrash();
    void corruptedBytesNeverCrash_data();
    void corruptedBytesNeverCrash();
    void networkPathIsNeverFollowed();
    void failedLoadKeepsTheCurrentFile();

private:
    QTemporaryDir m_dir;
    QString writeTemp(const QString& name, const QByteArray& bytes) const {
        const QString path = m_dir.filePath(name);
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly)) {
            qFatal("cannot create test file");
        }
        file.write(bytes);
        return path;
    }
};

void TestDecoders::decodesEveryFormat_data() {
    QTest::addColumn<QString>("file");
    QTest::addColumn<double>("tolerance"); // seconds: lossy codecs pad or trim a few ms
    QTest::newRow("ogg/vorbis") << "sine.ogg" << 0.03;
    QTest::newRow("opus") << "sine.opus" << 0.03;
    QTest::newRow("aac/m4a") << "sine.m4a" << 0.06;
    QTest::newRow("mp3") << "sine.mp3" << 0.06;
    QTest::newRow("flac") << "sine.flac" << 0.01;
    QTest::newRow("wma") << "sine.wma" << 0.06;
}

void TestDecoders::decodesEveryFormat() {
    QFETCH(QString, file);
    QFETCH(double, tolerance);
    OpenResult opened = pulse::audio::openDecoder(toPath(fixture(file.toUtf8())), kRate);
    QVERIFY2(opened.decoder, opened.message.c_str());
    QCOMPARE(opened.error, LoadError::None);

    QVERIFY(qAbs(static_cast<double>(opened.decoder->totalFrames()) / kRate - 1.0) < tolerance);
    const Decoded audio = readAll(*opened.decoder);
    // The decoded length matches the announced one, and the sine is clearly audible.
    QVERIFY(qAbs(static_cast<double>(audio.frames()) / kRate - 1.0) < tolerance);
    QVERIFY2(audio.peak() > 0.3F, "decoded audio is silent");
    QVERIFY(audio.peak() <= 1.01F);
}

void TestDecoders::mp4EndPaddingIsTrimmedToTheDeclaredLength() {
    // FFmpeg drops the AAC priming itself but leaves the padding of the last packet (~21 ms here);
    // for gapless playback the stream must end exactly where the container says.
    OpenResult opened = pulse::audio::openDecoder(toPath(fixture("sine.m4a")), kRate);
    QVERIFY2(opened.decoder, opened.message.c_str());
    QCOMPARE(opened.decoder->totalFrames(), std::int64_t{kRate}); // 1.000 s
    QCOMPARE(readAll(*opened.decoder).frames(), static_cast<std::size_t>(kRate));

    // The same after a seek, and after rewinding (which reopens the file).
    QVERIFY(opened.decoder->seek(kRate / 2));
    const std::size_t half = readAll(*opened.decoder).frames();
    QVERIFY(qAbs(static_cast<double>(half) - kRate / 2.0) < kRate * 0.03);
    QVERIFY(opened.decoder->seek(0));
    QCOMPARE(readAll(*opened.decoder).frames(), static_cast<std::size_t>(kRate));
}

void TestDecoders::opusDurationExcludesThePreSkip() {
    OpenResult opened = pulse::audio::openDecoder(toPath(fixture("sine.opus")), kRate);
    QVERIFY2(opened.decoder, opened.message.c_str());
    const auto announced = opened.decoder->totalFrames();
    const auto decoded = static_cast<std::int64_t>(readAll(*opened.decoder).frames());
    QVERIFY2(std::abs(announced - decoded) <= 48, // 1 ms
             qPrintable(QString("announced %1, decoded %2").arg(announced).arg(decoded)));
}

void TestDecoders::monoLowRateIsUpmixedAndResampled() {
    OpenResult opened = pulse::audio::openDecoder(toPath(fixture("mono_22k.ogg")), kRate);
    QVERIFY2(opened.decoder, opened.message.c_str());
    const Decoded audio = readAll(*opened.decoder);
    QVERIFY(qAbs(static_cast<double>(audio.frames()) / kRate - 1.0) < 0.03);
    QVERIFY(audio.peak() > 0.2F);
    // Mono is duplicated on both channels.
    for (std::size_t i = 0; i + 1 < audio.samples.size(); i += 2) {
        QVERIFY(std::abs(audio.samples[i] - audio.samples[i + 1]) < 1e-4F);
    }
}

void TestDecoders::seekResumesAtTheRequestedPosition_data() {
    QTest::addColumn<QString>("file");
    QTest::newRow("ogg/vorbis") << "sine.ogg";
    QTest::newRow("opus") << "sine.opus";
    QTest::newRow("aac/m4a") << "sine.m4a";
    QTest::newRow("mp3") << "sine.mp3";
    QTest::newRow("flac") << "sine.flac";
    QTest::newRow("wma") << "sine.wma";
}

void TestDecoders::seekResumesAtTheRequestedPosition() {
    QFETCH(QString, file);
    OpenResult opened = pulse::audio::openDecoder(toPath(fixture(file.toUtf8())), kRate);
    QVERIFY2(opened.decoder, opened.message.c_str());
    IDecoder& decoder = *opened.decoder;
    const std::size_t whole = readAll(decoder).frames();

    // Container timestamps (Ogg, ASF…) make a mid-file seek accurate to a few tens of ms only;
    // 80 ms is inaudible and invisible on a seek bar.
    constexpr double kSeekTolerance = 0.08;
    QVERIFY(decoder.seek(kRate / 2));
    const Decoded half = readAll(decoder);
    const double expected = static_cast<double>(whole) / kRate - 0.5;
    QVERIFY2(qAbs(static_cast<double>(half.frames()) / kRate - expected) < kSeekTolerance,
             qPrintable(QString::number(static_cast<double>(half.frames()) / kRate)));
    QVERIFY(half.peak() > 0.3F); // still the sine, not garbage

    // Rewinding is exact: the very same audio as the first playback.
    QVERIFY(decoder.seek(0));
    QCOMPARE(readAll(decoder).frames(), whole);
}

void TestDecoders::seekBackAfterTheEndWorks() {
    OpenResult opened = pulse::audio::openDecoder(toPath(fixture("sine.ogg")), kRate);
    QVERIFY2(opened.decoder, opened.message.c_str());
    IDecoder& decoder = *opened.decoder;
    const Decoded first = readAll(decoder);
    float scratch[8];
    QCOMPARE(decoder.read(scratch, 4), std::size_t{0}); // stays at the end
    QVERIFY(decoder.seek(0));
    const Decoded second = readAll(decoder);
    QCOMPARE(second.frames(), first.frames());
}

void TestDecoders::engineLoadsAndReportsDuration_data() {
    decodesEveryFormat_data();
}

void TestDecoders::engineLoadsAndReportsDuration() {
    QFETCH(QString, file);
    QFETCH(double, tolerance);
    EngineOptions options;
    options.useNullBackend = true;
    AudioEngine engine(options);
    QVERIFY(engine.isReady());
    const auto result = engine.load(toPath(fixture(file.toUtf8())));
    QVERIFY2(result.ok, result.error.c_str());
    QVERIFY(qAbs(engine.durationSeconds() - 1.0) < tolerance);
    engine.play();
    QTRY_VERIFY_WITH_TIMEOUT(engine.state() == pulse::audio::PlaybackState::Stopped, 5000);
    QVERIFY(engine.consumeFinished()); // played to the natural end
}

void TestDecoders::missingFileIsNotFound() {
    const OpenResult r = pulse::audio::openDecoder(toPath(m_dir.filePath("nope.ogg")), kRate);
    QVERIFY(!r.decoder);
    QCOMPARE(r.error, LoadError::NotFound);
}

void TestDecoders::directoryIsUnreadable() {
    const OpenResult r = pulse::audio::openDecoder(toPath(m_dir.path()), kRate);
    QVERIFY(!r.decoder);
    QCOMPARE(r.error, LoadError::Unreadable);
}

void TestDecoders::emptyFileIsUnsupported() {
    const QString path = writeTemp("empty.flac", {});
    const OpenResult r = pulse::audio::openDecoder(toPath(path), kRate);
    QVERIFY(!r.decoder);
    QCOMPARE(r.error, LoadError::Unsupported);
}

void TestDecoders::textFileIsUnsupported() {
    const QString path =
        writeTemp("notes.ogg", QByteArray("this is not audio, just text\n").repeated(100));
    const OpenResult r = pulse::audio::openDecoder(toPath(path), kRate);
    QVERIFY(!r.decoder);
    QCOMPARE(r.error, LoadError::Unsupported);
}

void TestDecoders::garbageWithAudioExtensionIsUnsupported() {
    QByteArray noise;
    quint32 state = 12345;
    for (int i = 0; i < 50000; ++i) { // deterministic pseudo-random bytes
        state = state * 1664525U + 1013904223U;
        noise.append(static_cast<char>(state >> 24));
    }
    for (const char* name : {"noise.mp3", "noise.m4a", "noise.opus", "noise.wma"}) {
        const OpenResult r = pulse::audio::openDecoder(toPath(writeTemp(name, noise)), kRate);
        QVERIFY2(!r.decoder, name);
        QCOMPARE(r.error, LoadError::Unsupported);
    }
}

void TestDecoders::imageHasNoAudio() {
    // A minimal valid 1x1 GIF: a real container FFmpeg recognises, without any audio stream.
    const QByteArray gif = QByteArray::fromHex(
        "47494638396101000100800000000000ffffff21f90401000000002c00000000010001000002024401003b");
    const OpenResult r = pulse::audio::openDecoder(toPath(writeTemp("pixel.mp3", gif)), kRate);
    QVERIFY(!r.decoder);
    QVERIFY(r.error == LoadError::NoAudio || r.error == LoadError::Unsupported);
}

void TestDecoders::truncatedFilesNeverCrash_data() {
    QTest::addColumn<QString>("file");
    QTest::addColumn<int>("percent");
    for (const char* name :
         {"sine.ogg", "sine.opus", "sine.m4a", "sine.mp3", "sine.flac", "sine.wma"}) {
        for (const int percent : {5, 30, 60, 90}) {
            QTest::addRow("%s@%d%%", name, percent) << name << percent;
        }
    }
}

// A cut-off download must either be refused cleanly or play what is there: never crash or hang.
void TestDecoders::truncatedFilesNeverCrash() {
    QFETCH(QString, file);
    QFETCH(int, percent);
    const QByteArray whole = readFile(fixture(file.toUtf8()));
    QVERIFY(!whole.isEmpty());
    const QString path = writeTemp("cut_" + file, whole.left(whole.size() * percent / 100));
    OpenResult r = pulse::audio::openDecoder(toPath(path), kRate);
    if (r.decoder) {
        const Decoded audio = readAll(*r.decoder);
        QVERIFY(audio.frames() <= static_cast<std::size_t>(kRate) * 2);
        r.decoder->seek(0); // and seeking inside a broken file is safe too
        (void)readAll(*r.decoder);
    } else {
        QVERIFY(r.error != LoadError::None);
    }
}

void TestDecoders::corruptedBytesNeverCrash_data() {
    truncatedFilesNeverCrash_data();
}

// Flips bytes in the middle of the stream (after the headers), as bit rot would.
void TestDecoders::corruptedBytesNeverCrash() {
    QFETCH(QString, file);
    QFETCH(int, percent);
    QByteArray bytes = readFile(fixture(file.toUtf8()));
    QVERIFY(!bytes.isEmpty());
    quint32 state = static_cast<quint32>(percent) * 2654435761U;
    for (int i = 0; i < bytes.size() / 20; ++i) { // damage ~5 % of the bytes after the start
        state = state * 1664525U + 1013904223U;
        const auto offset =
            static_cast<qsizetype>(bytes.size() / 10 + (state >> 8) % (bytes.size() * 9 / 10));
        bytes[offset] = static_cast<char>(state);
    }
    const QString path = writeTemp("rot_" + file, bytes);
    OpenResult r = pulse::audio::openDecoder(toPath(path), kRate);
    if (r.decoder) {
        const Decoded audio = readAll(*r.decoder);
        QVERIFY(audio.frames() <= static_cast<std::size_t>(kRate) * 10);
    } else {
        QVERIFY(r.error != LoadError::None);
    }
}

// A file *named* like a URL must be looked up on disk, never fetched.
void TestDecoders::networkPathIsNeverFollowed() {
    const OpenResult r =
        pulse::audio::openDecoder(std::filesystem::path("http://127.0.0.1:9/a.mp3"), kRate);
    QVERIFY(!r.decoder);
    QCOMPARE(r.error, LoadError::NotFound);
    // Also when such a name exists as a real (odd) file: it is opened as a local file only.
    const OpenResult viaFfmpeg =
        pulse::audio::openFfmpegDecoder(std::filesystem::path("http://127.0.0.1:9/a.mp3"), kRate);
    QVERIFY(!viaFfmpeg.decoder);
#ifdef Q_OS_WIN
    // ':' and '/' cannot appear in a Windows file name: the local-file protocol rejects the name
    // (still never fetched) instead of reporting a missing file.
    QVERIFY(viaFfmpeg.error == LoadError::NotFound || viaFfmpeg.error == LoadError::Unsupported);
#else
    QCOMPARE(viaFfmpeg.error, LoadError::NotFound);
#endif
}

void TestDecoders::failedLoadKeepsTheCurrentFile() {
    EngineOptions options;
    options.useNullBackend = true;
    AudioEngine engine(options);
    QVERIFY(engine.load(toPath(fixture("sine.flac"))).ok);
    const auto bad = engine.load(toPath(m_dir.filePath("missing.ogg")));
    QVERIFY(!bad.ok);
    QCOMPARE(bad.code, LoadError::NotFound);
    QVERIFY(engine.hasMedia());
    QVERIFY(qAbs(engine.durationSeconds() - 1.0) < 0.02);
}

QTEST_GUILESS_MAIN(TestDecoders)
#include "test_decoders.moc"

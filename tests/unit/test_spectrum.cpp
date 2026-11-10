// Spectrum analysis (phase 2.5): the FFT analyzer on synthetic signals, the engine's analysis tap
// and the service that connects them. The engine runs without a device (`manualSampleRate`): this
// thread plays the device callback with `renderOffline`, and the service is driven step by step
// with `process` (no thread) except in the one test that exercises the real thread.
#include "audio/AudioEngine.h"
#include "audio/SpectrumAnalyzer.h"
#include "audio/SpectrumService.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <vector>

using pulse::audio::AudioEngine;
using pulse::audio::EngineOptions;
using pulse::audio::SpectrumAnalyzer;
using pulse::audio::SpectrumConfig;
using pulse::audio::SpectrumFrame;
using pulse::audio::SpectrumService;
using pulse::audio::SpectrumServiceOptions;

namespace {

constexpr int kRate = 48000;
constexpr int kFft = 2048;
/// A frequency exactly on a bin of a 2048-point FFT at 48 kHz (bin 43): no leakage, exact level.
constexpr double kBinFreq = 43.0 * kRate / kFft; // 1007.8125 Hz

/// A configuration without tilt, smoothing or surprises: 0 dBFS is the top of the scale.
SpectrumConfig plain() {
    SpectrumConfig c;
    c.fftSize = kFft;
    c.bandCount = 32;
    c.minFrequency = 40.0F;
    c.maxFrequency = 16000.0F;
    c.minDb = -80.0F;
    c.maxDb = 0.0F;
    c.tiltDbPerOctave = 0.0F;
    c.smoothing = 0.0F;
    c.scopeSize = 512;
    return c;
}

std::vector<float> sine(double frequency, double amplitude, std::size_t frames, int rate = kRate) {
    std::vector<float> samples(frames * 2);
    for (std::size_t i = 0; i < frames; ++i) {
        const auto v = static_cast<float>(amplitude * std::sin(2.0 * std::numbers::pi * frequency *
                                                               static_cast<double>(i) / rate));
        samples[2 * i] = v;
        samples[2 * i + 1] = v;
    }
    return samples;
}

int bandOf(const SpectrumAnalyzer& a, double frequency) {
    const auto& edges = a.bandEdges();
    for (std::size_t b = 0; b + 1 < edges.size(); ++b) {
        if (frequency >= edges[b] && frequency < edges[b + 1]) {
            return static_cast<int>(b);
        }
    }
    return -1;
}

int loudest(const std::vector<float>& bands) {
    return static_cast<int>(std::max_element(bands.begin(), bands.end()) - bands.begin());
}

/// 16-bit stereo WAV with a sine of the given frequency and amplitude (0..1) on both channels.
QString writeSineWav(const QTemporaryDir& dir, const QString& name, double frequency,
                     double amplitude, double seconds, int rate = kRate) {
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
    put32(static_cast<std::uint32_t>(rate));
    put32(static_cast<std::uint32_t>(rate) * 4);
    put16(4);
    put16(16);
    wav.append("data");
    put32(dataBytes);
    for (std::uint32_t i = 0; i < frames; ++i) {
        const double v =
            amplitude * 32767.0 * std::sin(2.0 * std::numbers::pi * frequency * i / rate);
        const auto s = static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(v)));
        put16(s);
        put16(s);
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

EngineOptions manual(int rate = kRate) {
    EngineOptions options;
    options.manualSampleRate = rate;
    return options;
}

/// Plays @p seconds of audio through a manual engine in device-sized buffers.
void renderFor(AudioEngine& engine, double seconds, std::uint32_t buffer = 480) {
    std::vector<float> out(buffer * 2);
    const auto total = static_cast<std::size_t>(seconds * engine.sampleRate());
    for (std::size_t done = 0; done < total; done += buffer) {
        engine.renderOffline(out.data(), buffer);
        // Give the decoder thread a chance to keep up (it is a real thread).
        QThread::usleep(200);
    }
}

} // namespace

class TestSpectrum : public QObject {
    Q_OBJECT

private slots:
    // --- SpectrumConfig -----------------------------------------------------------------------
    void configIsSanitized();

    // --- SpectrumAnalyzer ---------------------------------------------------------------------
    void sineLandsInItsBandAtTheRightLevel();
    void fullScaleSineIsTheTopOfTheScale();
    void levelIsIndependentOfTheFrequencyWithoutTilt();
    void tiltBoostsHighBands();
    void silenceGivesZeroBars();
    void barsFallAtASpeedIndependentOfTheCallRate();
    void barsRiseAtOnce();
    void brokenSamplesDoNotPoisonTheBars();
    void bandEdgesAreLogarithmicAndCappedAtNyquist();
    void everyConfigurationStaysInRange();
    void waveformIsTheNewestSamples();
    void unconfiguredAnalyzerIsHarmless();

    // --- Engine tap ---------------------------------------------------------------------------
    void tapIsOffByDefault();
    void tapDeliversTheDecodedAudioBeforeTheGains();
    void tapDropsTheNewestWhenNobodyReads();
    void tapReportsTheSampleRate();

    // --- SpectrumService (driven step by step) ------------------------------------------------
    void serviceShowsThePlayingSine();
    void serviceIgnoresTheVolume();
    void serviceLetsTheBarsFallWhenPaused();
    void serviceKeepsThePictureAcrossAGapBetweenBuffers();
    void serviceStopsTappingWhenInactive();
    void serviceFollowsASampleRateChange();
    void serviceAppliesANewConfiguration();
    void serviceFramesAreNumbered();

    // --- SpectrumService (real thread) --------------------------------------------------------
    void threadedServiceProducesFramesAndStopsCleanly();
};

// --- SpectrumConfig -----------------------------------------------------------------------------

void TestSpectrum::configIsSanitized() {
    SpectrumConfig c;
    c.fftSize = 1000;
    c.bandCount = 0;
    c.minFrequency = std::numeric_limits<float>::quiet_NaN();
    c.maxFrequency = 5.0F;
    c.minDb = 10.0F;
    c.maxDb = -300.0F;
    c.smoothing = 7.0F;
    c.tiltDbPerOctave = std::numeric_limits<float>::infinity();
    c.scopeSize = 1'000'000;
    const SpectrumConfig s = c.sanitized();
    QCOMPARE(s.fftSize, 1024);
    QCOMPARE(s.bandCount, 1);
    QCOMPARE(s.minFrequency, SpectrumConfig{}.minFrequency);
    QVERIFY(s.maxFrequency > s.minFrequency);
    QVERIFY(s.maxDb > s.minDb);
    QVERIFY(s.minDb <= 0.0F);
    QVERIFY(s.smoothing <= 0.99F);
    QCOMPARE(s.tiltDbPerOctave, SpectrumConfig{}.tiltDbPerOctave);
    QCOMPARE(s.scopeSize, s.fftSize);
    QCOMPARE(s.sanitized(), s); // idempotent

    SpectrumConfig small;
    small.fftSize = 3;
    small.bandCount = 100000;
    small.scopeSize = 1;
    QCOMPARE(small.sanitized().fftSize, 256);
    QCOMPARE(small.sanitized().bandCount, 256);
    QCOMPARE(small.sanitized().scopeSize, 64);
    QCOMPARE(SpectrumConfig{}.sanitized(), SpectrumConfig{}); // the defaults are valid
}

// --- SpectrumAnalyzer
// -----------------------------------------------------------------------------

void TestSpectrum::sineLandsInItsBandAtTheRightLevel() {
    SpectrumAnalyzer analyzer;
    analyzer.configure(plain(), kRate);
    analyzer.pushStereo(sine(kBinFreq, 0.5, kFft).data(), kFft);
    analyzer.analyze(1.0 / 60);

    const int band = bandOf(analyzer, kBinFreq);
    QVERIFY(band >= 0);
    QCOMPARE(loudest(analyzer.bands()), band);
    // 0.5 = -6.02 dBFS on a -80..0 scale.
    const float expected = (20.0F * std::log10(0.5F) + 80.0F) / 80.0F;
    QVERIFY2(std::abs(analyzer.bands()[static_cast<std::size_t>(band)] - expected) < 0.01F,
             qPrintable(QString::number(analyzer.bands()[static_cast<std::size_t>(band)])));
    // A bin-centred sine does not leak further than one bin: bands two or more away stay at rest.
    for (int b = 0; b < static_cast<int>(analyzer.bands().size()); ++b) {
        if (std::abs(b - band) >= 2) {
            QVERIFY2(analyzer.bands()[static_cast<std::size_t>(b)] < 0.01F,
                     qPrintable(QStringLiteral("band %1 = %2")
                                    .arg(b)
                                    .arg(analyzer.bands()[static_cast<std::size_t>(b)])));
        }
    }
}

void TestSpectrum::fullScaleSineIsTheTopOfTheScale() {
    SpectrumConfig c = plain();
    c.minDb = -60.0F;
    c.maxDb = 0.0F;
    SpectrumAnalyzer analyzer;
    analyzer.configure(c, kRate);
    analyzer.pushStereo(sine(kBinFreq, 1.0, kFft).data(), kFft);
    analyzer.analyze(1.0 / 60);
    const int band = bandOf(analyzer, kBinFreq);
    QVERIFY(std::abs(analyzer.bands()[static_cast<std::size_t>(band)] - 1.0F) < 0.005F);

    // The same sine 20 dB down is a third of the way down a 60 dB scale.
    SpectrumAnalyzer quieter;
    quieter.configure(c, kRate);
    quieter.pushStereo(sine(kBinFreq, 0.1, kFft).data(), kFft);
    quieter.analyze(1.0 / 60);
    QVERIFY(std::abs(quieter.bands()[static_cast<std::size_t>(band)] - (40.0F / 60.0F)) < 0.01F);
}

void TestSpectrum::levelIsIndependentOfTheFrequencyWithoutTilt() {
    // Same amplitude at three bin-centred frequencies: the same level in whatever band they land.
    const double frequencies[] = {10.0 * kRate / kFft, 100.0 * kRate / kFft, 400.0 * kRate / kFft};
    for (double f : frequencies) {
        SpectrumAnalyzer analyzer;
        analyzer.configure(plain(), kRate);
        analyzer.pushStereo(sine(f, 0.25, kFft).data(), kFft);
        analyzer.analyze(1.0 / 60);
        const float expected = (20.0F * std::log10(0.25F) + 80.0F) / 80.0F;
        const int band = bandOf(analyzer, f);
        QVERIFY(band >= 0);
        QVERIFY2(std::abs(analyzer.bands()[static_cast<std::size_t>(band)] - expected) < 0.01F,
                 qPrintable(QStringLiteral("%1 Hz").arg(f)));
    }
}

void TestSpectrum::tiltBoostsHighBands() {
    // 6 dB per octave of tilt, referenced to 1 kHz: two octaves up = +12 dB = +0.15 on 80 dB.
    SpectrumConfig c = plain();
    c.tiltDbPerOctave = 6.0F;
    SpectrumAnalyzer flat;
    flat.configure(plain(), kRate);
    SpectrumAnalyzer tilted;
    tilted.configure(c, kRate);
    const double f = 172.0 * kRate / kFft; // 4031 Hz, bin-centred
    const auto signal = sine(f, 0.1, kFft);
    flat.pushStereo(signal.data(), kFft);
    tilted.pushStereo(signal.data(), kFft);
    flat.analyze(1.0 / 60);
    tilted.analyze(1.0 / 60);
    const auto band = static_cast<std::size_t>(bandOf(flat, f));
    const auto& edges = flat.bandEdges();
    const double centre = std::sqrt(static_cast<double>(edges[band]) * edges[band + 1]);
    const float expectedGain = 6.0F * static_cast<float>(std::log2(centre / 1000.0)) / 80.0F;
    QVERIFY(expectedGain > 0.05F);
    QVERIFY(std::abs((tilted.bands()[band] - flat.bands()[band]) - expectedGain) < 0.01F);
}

void TestSpectrum::silenceGivesZeroBars() {
    SpectrumAnalyzer analyzer;
    analyzer.configure(SpectrumConfig{}, kRate);
    analyzer.analyze(1.0 / 60);
    QVERIFY(analyzer.isSilent());
    QCOMPARE(analyzer.bands().size(), std::size_t{32});
    for (float v : analyzer.bands()) {
        QCOMPARE(v, 0.0F);
    }
}

void TestSpectrum::barsFallAtASpeedIndependentOfTheCallRate() {
    SpectrumConfig c = plain();
    c.smoothing = 0.8F;
    const auto signal = sine(kBinFreq, 1.0, kFft);

    auto fallAfter = [&](int steps, double dt) {
        SpectrumAnalyzer analyzer;
        analyzer.configure(c, kRate);
        analyzer.pushStereo(signal.data(), kFft);
        analyzer.analyze(dt); // at the top
        const auto band = static_cast<std::size_t>(bandOf(analyzer, kBinFreq));
        const float top = analyzer.bands()[band];
        analyzer.pushSilence(kFft);
        for (int i = 0; i < steps; ++i) {
            analyzer.analyze(dt);
        }
        return analyzer.bands()[band] / top;
    };
    // One 60 Hz frame keeps 0.8 of the value; the same time in finer steps gives the same result.
    QVERIFY(std::abs(fallAfter(1, 1.0 / 60) - 0.8F) < 0.005F);
    QVERIFY(std::abs(fallAfter(6, 1.0 / 360) - 0.8F) < 0.005F);
    QVERIFY(std::abs(fallAfter(10, 1.0 / 60) - std::pow(0.8F, 10)) < 0.005F);

    // And it ends at rest, exactly zero.
    SpectrumAnalyzer analyzer;
    analyzer.configure(c, kRate);
    analyzer.pushStereo(signal.data(), kFft);
    analyzer.analyze(1.0 / 60);
    analyzer.pushSilence(kFft);
    for (int i = 0; i < 100 && !analyzer.isSilent(); ++i) {
        analyzer.analyze(1.0 / 60);
    }
    QVERIFY(analyzer.isSilent());
}

void TestSpectrum::barsRiseAtOnce() {
    SpectrumConfig c = plain();
    c.smoothing = 0.95F;
    SpectrumAnalyzer analyzer;
    analyzer.configure(c, kRate);
    analyzer.pushStereo(sine(kBinFreq, 0.5, kFft).data(), kFft);
    analyzer.analyze(1.0 / 60);
    const auto band = static_cast<std::size_t>(bandOf(analyzer, kBinFreq));
    QVERIFY(analyzer.bands()[band] > 0.9F); // no ramp-up, whatever the smoothing
}

void TestSpectrum::brokenSamplesDoNotPoisonTheBars() {
    SpectrumAnalyzer analyzer;
    analyzer.configure(plain(), kRate);
    std::vector<float> bad(static_cast<std::size_t>(kFft) * 2,
                           std::numeric_limits<float>::quiet_NaN());
    bad[10] = std::numeric_limits<float>::infinity();
    analyzer.pushStereo(bad.data(), kFft);
    analyzer.analyze(1.0 / 60);
    for (float v : analyzer.bands()) {
        QVERIFY(std::isfinite(v));
        QCOMPARE(v, 0.0F);
    }
    // The analyzer still works afterwards.
    analyzer.pushStereo(sine(kBinFreq, 0.5, kFft).data(), kFft);
    analyzer.analyze(1.0 / 60);
    QVERIFY(analyzer.bands()[static_cast<std::size_t>(bandOf(analyzer, kBinFreq))] > 0.5F);
}

void TestSpectrum::bandEdgesAreLogarithmicAndCappedAtNyquist() {
    SpectrumAnalyzer analyzer;
    SpectrumConfig c = plain();
    c.minFrequency = 100.0F;
    c.maxFrequency = 12800.0F; // 7 octaves
    c.bandCount = 7;
    analyzer.configure(c, kRate);
    const auto& edges = analyzer.bandEdges();
    QCOMPARE(edges.size(), std::size_t{8});
    for (std::size_t i = 0; i < edges.size(); ++i) {
        QVERIFY(std::abs(edges[i] - 100.0F * std::pow(2.0F, static_cast<float>(i))) < 0.5F);
    }

    // At 8 kHz nothing above 4 kHz exists: the top of the range follows the sample rate.
    SpectrumAnalyzer narrow;
    narrow.configure(SpectrumConfig{}, 8000);
    QVERIFY(narrow.bandEdges().back() <= 4000.0F + 0.5F);
    QVERIFY(std::is_sorted(narrow.bandEdges().begin(), narrow.bandEdges().end()));
}

void TestSpectrum::everyConfigurationStaysInRange() {
    // Awkward combinations (bars narrower than a bin, tiny windows, odd rates) must never read
    // outside the spectrum or leave the 0..1 range.
    const int rates[] = {8000, 22050, 44100, 48000, 96000, 192000};
    const int sizes[] = {256, 512, 4096, 16384};
    const int counts[] = {1, 7, 64, 256};
    std::vector<float> noise(20000 * 2);
    unsigned seed = 12345;
    for (float& v : noise) {
        seed = seed * 1664525U + 1013904223U;
        v = static_cast<float>(seed >> 8) / static_cast<float>(1U << 24) * 2.0F - 1.0F;
    }
    for (int rate : rates) {
        for (int size : sizes) {
            for (int count : counts) {
                SpectrumConfig c;
                c.fftSize = size;
                c.bandCount = count;
                c.minFrequency = 20.0F;
                c.maxFrequency = 22000.0F;
                SpectrumAnalyzer analyzer;
                analyzer.configure(c, rate);
                analyzer.pushStereo(noise.data(), noise.size() / 2);
                analyzer.analyze(1.0 / 60);
                QCOMPARE(analyzer.bands().size(), static_cast<std::size_t>(count));
                for (float v : analyzer.bands()) {
                    QVERIFY(v >= 0.0F && v <= 1.0F);
                }
                QVERIFY2(!analyzer.isSilent(), "white noise must light some bars");
            }
        }
    }
}

void TestSpectrum::waveformIsTheNewestSamples() {
    SpectrumConfig c = plain();
    c.scopeSize = 64;
    SpectrumAnalyzer analyzer;
    analyzer.configure(c, kRate);
    std::vector<float> ramp(300 * 2);
    for (std::size_t i = 0; i < 300; ++i) {
        ramp[2 * i] = static_cast<float>(i) / 1000.0F;
        ramp[2 * i + 1] = static_cast<float>(i) / 1000.0F;
    }
    analyzer.pushStereo(ramp.data(), 300);
    analyzer.analyze(1.0 / 60);
    QCOMPARE(analyzer.waveform().size(), std::size_t{64});
    for (std::size_t i = 0; i < 64; ++i) {
        QCOMPARE(analyzer.waveform()[i], static_cast<float>(236 + i) / 1000.0F);
    }
    // Mono is the mean of both channels.
    const float lr[] = {1.0F, -0.5F};
    analyzer.pushStereo(lr, 1);
    analyzer.analyze(1.0 / 60);
    QCOMPARE(analyzer.waveform().back(), 0.25F);
}

void TestSpectrum::unconfiguredAnalyzerIsHarmless() {
    SpectrumAnalyzer analyzer;
    const float frame[2] = {0.5F, 0.5F};
    analyzer.pushStereo(frame, 1);
    analyzer.pushSilence(10);
    analyzer.analyze(0.01);
    analyzer.reset();
    QVERIFY(analyzer.bands().empty());
    QVERIFY(analyzer.isSilent());

    analyzer.configure(SpectrumConfig{}, 0); // no sample rate: still unusable, still harmless
    analyzer.pushStereo(frame, 1);
    analyzer.analyze(0.01);
    QVERIFY(analyzer.bands().empty());
}

// --- Engine tap
// -----------------------------------------------------------------------------------

void TestSpectrum::tapIsOffByDefault() {
    QTemporaryDir dir;
    AudioEngine engine(manual());
    QVERIFY(engine.load(toPath(writeSineWav(dir, "a.wav", 440, 0.5, 1.0))).ok);
    engine.play();
    renderFor(engine, 0.2);
    std::vector<float> out(4096 * 2);
    QCOMPARE(engine.readAnalysisFrames(out.data(), 4096), std::size_t{0});
}

void TestSpectrum::tapDeliversTheDecodedAudioBeforeTheGains() {
    QTemporaryDir dir;
    const QString file = writeSineWav(dir, "a.wav", 440, 0.5, 1.0);
    AudioEngine engine(manual());
    QVERIFY(engine.load(toPath(file)).ok);
    engine.setVolume(0.1F);
    engine.setBalance(1.0F); // everything on the right: the left output is silent
    engine.setAnalysisEnabled(true);
    engine.clearAnalysis();
    engine.play();

    std::vector<float> out(480 * 2);
    for (int i = 0; i < 10; ++i) {
        engine.renderOffline(out.data(), 480);
        QThread::usleep(200);
    }
    std::vector<float> tapped(4800 * 2 + 2);
    const std::size_t frames = engine.readAnalysisFrames(tapped.data(), 4800 + 1);
    QCOMPARE(frames, std::size_t{4800});
    // Frame i of the file, untouched by volume and balance (16-bit file: 1/32768 resolution).
    for (std::size_t i = 0; i < frames; ++i) {
        const auto expected =
            static_cast<float>(0.5 * std::sin(2.0 * std::numbers::pi * 440.0 * i / kRate));
        QVERIFY2(std::abs(tapped[2 * i] - expected) < 1e-4F &&
                     std::abs(tapped[2 * i + 1] - expected) < 1e-4F,
                 qPrintable(QStringLiteral("frame %1").arg(i)));
    }
    // Nothing is delivered twice.
    QCOMPARE(engine.readAnalysisFrames(tapped.data(), 100), std::size_t{0});
}

void TestSpectrum::tapDropsTheNewestWhenNobodyReads() {
    QTemporaryDir dir;
    AudioEngine engine(manual());
    QVERIFY(engine.load(toPath(writeSineWav(dir, "a.wav", 440, 0.5, 3.0))).ok);
    engine.setAnalysisEnabled(true);
    engine.play();
    renderFor(engine, 2.0); // far more than the tap can hold

    std::vector<float> out(100000 * 2);
    const std::size_t frames = engine.readAnalysisFrames(out.data(), 100000);
    QVERIFY(frames > 0);
    QVERIFY(frames < 100000);
    // What it kept is the oldest audio, from the very first frame, and it is contiguous.
    for (std::size_t i = 0; i < frames; i += 97) {
        const auto expected =
            static_cast<float>(0.5 * std::sin(2.0 * std::numbers::pi * 440.0 * i / kRate));
        QVERIFY2(std::abs(out[2 * i] - expected) < 1e-4F,
                 qPrintable(QStringLiteral("frame %1").arg(i)));
    }
}

void TestSpectrum::tapReportsTheSampleRate() {
    AudioEngine engine(manual(44100));
    QCOMPARE(engine.analysisSampleRate(), 44100);
    engine.changeManualSampleRate(96000);
    QCOMPARE(engine.analysisSampleRate(), 96000);

    EngineOptions options;
    options.useNullBackend = true;
    AudioEngine nullEngine(options);
    QVERIFY(nullEngine.isReady());
    QCOMPARE(nullEngine.analysisSampleRate(), nullEngine.sampleRate());
}

// --- SpectrumService
// ------------------------------------------------------------------------------

namespace {

/// A manual engine playing a bin-centred sine, a service in step-by-step mode, and helpers.
struct Rig {
    QTemporaryDir dir;
    AudioEngine engine{manual()};
    SpectrumService service;
    SpectrumFrame frame;

    explicit Rig(double amplitude = 0.5, const SpectrumConfig& config = plain())
        : service(engine, config, SpectrumServiceOptions{.runThread = false}) {
        const QString file = writeSineWav(dir, "s.wav", kBinFreq, amplitude, 8.0);
        if (!engine.load(toPath(file)).ok) {
            qFatal("cannot load the test sine");
        }
    }

    /// Renders and analyzes in lock-step, 10 ms at a time.
    void run(double seconds) {
        std::vector<float> out(480 * 2);
        for (double t = 0; t < seconds; t += 0.01) {
            engine.renderOffline(out.data(), 480);
            QThread::usleep(300);
            service.process(0.01);
        }
        service.latest(frame, 0);
    }
};

} // namespace

void TestSpectrum::serviceShowsThePlayingSine() {
    Rig rig;
    rig.service.setActive(true);
    rig.engine.play();
    rig.run(0.3);

    QVERIFY(rig.frame.sequence > 0);
    QCOMPARE(rig.frame.bands.size(), std::size_t{32});
    QCOMPARE(rig.frame.waveform.size(), std::size_t{512});
    SpectrumAnalyzer reference;
    reference.configure(plain(), kRate);
    const int band = bandOf(reference, kBinFreq);
    QCOMPARE(loudest(rig.frame.bands), band);
    const float expected = (20.0F * std::log10(0.5F) + 80.0F) / 80.0F;
    QVERIFY2(std::abs(rig.frame.bands[static_cast<std::size_t>(band)] - expected) < 0.02F,
             qPrintable(QString::number(rig.frame.bands[static_cast<std::size_t>(band)])));
    // The oscilloscope shows a sine of amplitude 0.5.
    const float peak = *std::max_element(rig.frame.waveform.begin(), rig.frame.waveform.end());
    QVERIFY(peak > 0.45F && peak < 0.55F);
}

void TestSpectrum::serviceIgnoresTheVolume() {
    Rig loud;
    loud.service.setActive(true);
    loud.engine.play();
    loud.run(0.3);

    Rig quiet;
    quiet.engine.setVolume(0.05F);
    quiet.service.setActive(true);
    quiet.engine.play();
    quiet.run(0.3);

    QCOMPARE(loud.frame.bands.size(), quiet.frame.bands.size());
    for (std::size_t b = 0; b < loud.frame.bands.size(); ++b) {
        QVERIFY2(std::abs(loud.frame.bands[b] - quiet.frame.bands[b]) < 0.01F,
                 qPrintable(QStringLiteral("band %1").arg(b)));
    }
}

void TestSpectrum::serviceLetsTheBarsFallWhenPaused() {
    Rig rig;
    rig.service.setActive(true);
    rig.engine.play();
    rig.run(0.3);
    QVERIFY(*std::max_element(rig.frame.bands.begin(), rig.frame.bands.end()) > 0.5F);

    rig.engine.pause();
    // Nothing is tapped any more: the bars must come to rest by themselves, not freeze.
    std::vector<float> out(480 * 2);
    float last = 1.0F;
    bool fell = false;
    for (int i = 0; i < 300 && !fell; ++i) {
        rig.engine.renderOffline(out.data(), 480);
        rig.service.process(0.01);
        rig.service.latest(rig.frame, 0);
        last = *std::max_element(rig.frame.bands.begin(), rig.frame.bands.end());
        fell = last == 0.0F;
    }
    QVERIFY2(fell, qPrintable(QString::number(last)));

    // Playing again brings it back.
    rig.engine.play();
    rig.run(0.3);
    QVERIFY(*std::max_element(rig.frame.bands.begin(), rig.frame.bands.end()) > 0.5F);
}

void TestSpectrum::serviceKeepsThePictureAcrossAGapBetweenBuffers() {
    // A device that delivers its buffers irregularly leaves some steps with an empty tap while
    // the engine is playing: that must not blank the display.
    Rig rig;
    rig.service.setActive(true);
    rig.engine.play();
    rig.run(0.3);
    const std::vector<float> before = rig.frame.bands;

    for (int i = 0; i < 5; ++i) { // 50 ms without a single buffer
        rig.service.process(0.01);
    }
    rig.service.latest(rig.frame, 0);
    QCOMPARE(rig.frame.bands, before);
}

void TestSpectrum::serviceStopsTappingWhenInactive() {
    Rig rig;
    rig.service.setActive(true);
    rig.engine.play();
    rig.run(0.2);
    const std::uint64_t sequence = rig.frame.sequence;

    rig.service.setActive(false);
    rig.service.process(0.01);
    SpectrumFrame zero;
    QVERIFY(rig.service.latest(zero, sequence)); // the final all-zero frame
    QVERIFY(std::all_of(zero.bands.begin(), zero.bands.end(), [](float v) { return v == 0.0F; }));
    QVERIFY(
        std::all_of(zero.waveform.begin(), zero.waveform.end(), [](float v) { return v == 0.0F; }));

    // The callback no longer copies anything, and further steps publish nothing.
    std::vector<float> out(480 * 2);
    for (int i = 0; i < 10; ++i) {
        rig.engine.renderOffline(out.data(), 480);
        rig.service.process(0.01);
    }
    QCOMPARE(rig.engine.readAnalysisFrames(out.data(), 480), std::size_t{0});
    QVERIFY(!rig.service.latest(zero, zero.sequence));

    // Activating again starts clean, from the current moment.
    rig.service.setActive(true);
    rig.run(0.3);
    QVERIFY(*std::max_element(rig.frame.bands.begin(), rig.frame.bands.end()) > 0.5F);
}

void TestSpectrum::serviceFollowsASampleRateChange() {
    Rig rig;
    rig.service.setActive(true);
    rig.engine.play();
    rig.run(0.3);
    const int before = loudest(rig.frame.bands);

    // The decoder resamples to the new rate, so the same sine must stay in the same bar.
    rig.engine.changeManualSampleRate(44100);
    rig.run(0.5);
    QCOMPARE(loudest(rig.frame.bands), before);
    QVERIFY(rig.frame.bands[static_cast<std::size_t>(before)] > 0.8F);
}

void TestSpectrum::serviceAppliesANewConfiguration() {
    Rig rig;
    rig.service.setActive(true);
    rig.engine.play();
    rig.run(0.2);
    QCOMPARE(rig.frame.bands.size(), std::size_t{32});

    SpectrumConfig c = plain();
    c.bandCount = 12;
    c.fftSize = 4096;
    c.scopeSize = 128;
    rig.service.setConfig(c);
    QCOMPARE(rig.service.config().bandCount, 12);
    rig.run(0.3);
    QCOMPARE(rig.frame.bands.size(), std::size_t{12});
    QCOMPARE(rig.frame.waveform.size(), std::size_t{128});
    QVERIFY(*std::max_element(rig.frame.bands.begin(), rig.frame.bands.end()) > 0.8F);

    // Rubbish is cleaned up rather than rejected.
    SpectrumConfig bad;
    bad.bandCount = -4;
    bad.fftSize = 77;
    rig.service.setConfig(bad);
    QCOMPARE(rig.service.config().bandCount, 1);
    QCOMPARE(rig.service.config().fftSize, 256);
    rig.run(0.1);
    QCOMPARE(rig.frame.bands.size(), std::size_t{1});
}

void TestSpectrum::serviceFramesAreNumbered() {
    Rig rig;
    SpectrumFrame out;
    QVERIFY(!rig.service.latest(out, 0)); // nothing published yet
    rig.service.setActive(true);
    rig.engine.play();
    rig.run(0.1);
    QVERIFY(rig.service.latest(out, 0));
    QVERIFY(!rig.service.latest(out, out.sequence)); // same frame: not newer
    rig.run(0.05);
    SpectrumFrame newer;
    QVERIFY(rig.service.latest(newer, out.sequence));
    QVERIFY(newer.sequence > out.sequence);
}

void TestSpectrum::threadedServiceProducesFramesAndStopsCleanly() {
    QTemporaryDir dir;
    AudioEngine engine(manual());
    QVERIFY(engine.load(toPath(writeSineWav(dir, "s.wav", kBinFreq, 0.5, 8.0))).ok);
    {
        SpectrumService service(engine, plain()); // with its thread
        QVERIFY(!service.active());
        service.setActive(true);
        engine.play();

        // This thread is the "device": 10 ms buffers in real time.
        SpectrumFrame frame;
        bool lit = false;
        QElapsedTimer timer;
        timer.start();
        std::vector<float> out(480 * 2);
        std::uint64_t sequence = 0;
        while (timer.elapsed() < 3000 && !lit) {
            engine.renderOffline(out.data(), 480);
            QThread::msleep(10);
            if (service.latest(frame, sequence)) {
                sequence = frame.sequence;
                lit = *std::max_element(frame.bands.begin(), frame.bands.end()) > 0.8F;
            }
        }
        QVERIFY2(lit, "the thread never produced a lit frame");

        service.setActive(false);
        QTRY_VERIFY(
            !service.latest(frame, sequence) || frame.sequence == sequence ||
            std::all_of(frame.bands.begin(), frame.bands.end(), [](float v) { return v == 0.0F; }));
        service.setActive(true); // wake it again, then destroy while running
        QThread::msleep(30);
    } // destructor: joins the thread, switches the tap off
    std::vector<float> out(480 * 2);
    engine.renderOffline(out.data(), 480);
    QCOMPARE(engine.readAnalysisFrames(out.data(), 480), std::size_t{0});
}

QTEST_APPLESS_MAIN(TestSpectrum)
#include "test_spectrum.moc"

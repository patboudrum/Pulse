// Equaliser (phase 4.1): the biquad DSP on synthetic signals (levels measured with sines and
// compared with the analytic response), its behaviour when switched or re-tuned, and its place in
// the engine (before the analysis tap). Engines run without a device (`manualSampleRate`): this
// thread plays the device callback with `renderOffline`.
#include "audio/AudioEngine.h"
#include "audio/Equalizer.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <vector>

using pulse::audio::AudioEngine;
using pulse::audio::Equalizer;
using pulse::audio::EqualizerSettings;
using pulse::audio::kEqualizerBands;
using pulse::audio::kEqualizerCentresHz;
using pulse::audio::kEqualizerMaxDb;

namespace {

constexpr double kPi = std::numbers::pi;
constexpr std::size_t kChunk = 500; // not a multiple of the DSP's 32-frame block, on purpose

std::vector<float> sine(double frequency, double amplitude, std::size_t frames, int rate,
                        std::size_t startFrame = 0) {
    std::vector<float> samples(frames * 2);
    for (std::size_t i = 0; i < frames; ++i) {
        const auto v =
            static_cast<float>(amplitude * std::sin(2.0 * kPi * frequency *
                                                    static_cast<double>(startFrame + i) / rate));
        samples[2 * i] = v;
        samples[2 * i + 1] = v;
    }
    return samples;
}

void processInChunks(Equalizer& eq, std::vector<float>& samples) {
    const std::size_t frames = samples.size() / 2;
    for (std::size_t done = 0; done < frames; done += kChunk) {
        eq.process(samples.data() + 2 * done, std::min(kChunk, frames - done));
    }
}

double rmsLeft(const std::vector<float>& samples, std::size_t fromFrame, std::size_t frames) {
    double sum = 0.0;
    for (std::size_t i = fromFrame; i < fromFrame + frames; ++i) {
        const double v = samples[2 * i];
        sum += v * v;
    }
    return std::sqrt(sum / static_cast<double>(frames));
}

double toDb(double ratio) {
    return 20.0 * std::log10(ratio);
}

/// Runs a sine at @p frequency through an equaliser set to @p settings (already settled) and
/// returns the gain it measures, in dB.
double measuredGainDb(const EqualizerSettings& settings, double frequency, int rate) {
    Equalizer eq;
    eq.setSampleRate(rate);
    eq.setSettings(settings);
    const std::size_t settle = static_cast<std::size_t>(0.4 * rate);
    const int cycles = std::max(10, static_cast<int>(0.3 * frequency));
    const auto window = static_cast<std::size_t>(std::lround(cycles * rate / frequency));
    std::vector<float> samples = sine(frequency, 0.1, settle + window, rate);
    const double inRms = rmsLeft(samples, settle, window);
    processInChunks(eq, samples);
    return toDb(rmsLeft(samples, settle, window) / inRms);
}

EqualizerSettings onlyBand(int band, float db) {
    EqualizerSettings s;
    s.enabled = true;
    s.bandsDb[static_cast<std::size_t>(band)] = db;
    return s;
}

/// A spread-out, deliberately awkward setting.
EqualizerSettings busy() {
    EqualizerSettings s;
    s.enabled = true;
    s.preampDb = -3.0F;
    const float gains[kEqualizerBands] = {8.0F,  -5.0F, 3.0F, 0.0F,  6.0F,
                                          -9.0F, 4.0F,  7.0F, -6.0F, 10.0F};
    std::copy(std::begin(gains), std::end(gains), s.bandsDb.begin());
    return s;
}

double maxStep(const std::vector<float>& samples, std::size_t fromFrame = 0) {
    double worst = 0.0;
    for (std::size_t i = std::max<std::size_t>(fromFrame, 1); i < samples.size() / 2; ++i) {
        worst = std::max(worst, std::abs(static_cast<double>(samples[2 * i]) - samples[2 * i - 2]));
    }
    return worst;
}

/// 16-bit stereo WAV with a sine of the given frequency and amplitude (0..1) on both channels.
QString writeSineWav(const QTemporaryDir& dir, const QString& name, double frequency,
                     double amplitude, double seconds, int rate) {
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
        const double v = amplitude * 32767.0 * std::sin(2.0 * kPi * frequency * i / rate);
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

pulse::audio::EngineOptions manual(int rate) {
    pulse::audio::EngineOptions options;
    options.manualSampleRate = rate;
    return options;
}

/// Renders @p seconds through a manual engine and returns the interleaved output.
std::vector<float> renderFor(AudioEngine& engine, double seconds, std::uint32_t buffer = 480) {
    std::vector<float> all;
    std::vector<float> out(buffer * 2);
    const auto total = static_cast<std::size_t>(seconds * engine.sampleRate());
    for (std::size_t done = 0; done < total; done += buffer) {
        engine.renderOffline(out.data(), buffer);
        all.insert(all.end(), out.begin(), out.end());
        QThread::usleep(200); // let the decoder thread keep up
    }
    return all;
}

} // namespace

class TestEqualizer : public QObject {
    Q_OBJECT

private slots:
    // --- Equalizer ----------------------------------------------------------------------------
    void settingsAreSanitized();
    void disabledIsBitExact();
    void flatEnabledIsTransparent();
    void preampScalesTheLevel();
    void eachBandReachesItsGainAtItsCentre();
    void measuredResponseMatchesTheAnalyticOne_data();
    void measuredResponseMatchesTheAnalyticOne();
    void aBandOnlyActsAroundItself();
    void neighbouringBandsDoNotPileUp();
    void bandsTooCloseToNyquistAreLeftOut();
    void channelsAreIndependent();
    void switchingOnAndOffDoesNotClick();
    void changingAGainIsRamped();
    void resetForgetsThePast();
    void survivesNaNInput();
    void followsASampleRateChange();
    void costIsSmall();

    // --- In the engine ------------------------------------------------------------------------
    void engineAppliesThePreamp();
    void engineKeepsTheEqualizerAcrossARateChange();
    void analysisTapSeesTheEqualisedSound();
    void engineSettingsAreClamped();
};

// --- Equalizer --------------------------------------------------------------------------------

void TestEqualizer::settingsAreSanitized() {
    EqualizerSettings s;
    s.preampDb = std::numeric_limits<float>::quiet_NaN();
    s.bandsDb[0] = 100.0F;
    s.bandsDb[1] = -100.0F;
    s.bandsDb[2] = 3.5F;
    s.bandsDb[3] = std::numeric_limits<float>::infinity();
    const EqualizerSettings c = pulse::audio::sanitized(s);
    QCOMPARE(c.preampDb, 0.0F);
    QCOMPARE(c.bandsDb[0], kEqualizerMaxDb);
    QCOMPARE(c.bandsDb[1], -kEqualizerMaxDb);
    QCOMPARE(c.bandsDb[2], 3.5F);
    QCOMPARE(c.bandsDb[3], kEqualizerMaxDb);
}

void TestEqualizer::disabledIsBitExact() {
    Equalizer eq;
    eq.setSampleRate(48000);
    EqualizerSettings s = busy();
    s.enabled = false;
    eq.setSettings(s);
    const std::vector<float> in = sine(1000.0, 0.5, 4800, 48000);
    std::vector<float> out = in;
    processInChunks(eq, out);
    QVERIFY(out == in);
}

void TestEqualizer::flatEnabledIsTransparent() {
    Equalizer eq;
    eq.setSampleRate(44100);
    EqualizerSettings s;
    s.enabled = true;
    eq.setSettings(s);
    const std::vector<float> in = sine(440.0, 0.5, 44100, 44100);
    std::vector<float> out = in;
    processInChunks(eq, out);
    double worst = 0.0;
    for (std::size_t i = 0; i < in.size(); ++i) {
        worst = std::max(worst, static_cast<double>(std::abs(out[i] - in[i])));
    }
    QVERIFY2(worst < 1.0e-6, qPrintable(QString::number(worst)));
}

void TestEqualizer::preampScalesTheLevel() {
    for (const float db : {6.0F, -12.0F, 20.0F, -20.0F}) {
        EqualizerSettings s;
        s.enabled = true;
        s.preampDb = db;
        const double gain = measuredGainDb(s, 1000.0, 48000);
        QVERIFY2(std::abs(gain - db) < 0.02,
                 qPrintable(QString("preamp %1 -> %2").arg(db).arg(gain)));
    }
}

void TestEqualizer::eachBandReachesItsGainAtItsCentre() {
    for (const int rate : {44100, 48000, 96000}) {
        for (int band = 0; band < kEqualizerBands; ++band) {
            for (const float db : {9.0F, -9.0F}) {
                const double f = kEqualizerCentresHz[static_cast<std::size_t>(band)];
                const double gain = measuredGainDb(onlyBand(band, db), f, rate);
                QVERIFY2(std::abs(gain - db) < 0.05,
                         qPrintable(QString("rate %1 band %2 (%3 Hz) %4 dB -> %5 dB")
                                        .arg(rate)
                                        .arg(band)
                                        .arg(f)
                                        .arg(db)
                                        .arg(gain)));
            }
        }
    }
}

void TestEqualizer::measuredResponseMatchesTheAnalyticOne_data() {
    QTest::addColumn<int>("rate");
    QTest::newRow("44.1 kHz") << 44100;
    QTest::newRow("48 kHz") << 48000;
    QTest::newRow("96 kHz") << 96000;
}

void TestEqualizer::measuredResponseMatchesTheAnalyticOne() {
    QFETCH(int, rate);
    const EqualizerSettings s = busy();
    for (const double f : {25.0, 60.0, 110.0, 250.0, 450.0, 800.0, 1500.0, 2500.0, 4200.0, 7000.0,
                           9500.0, 12000.0, 13000.0, 15000.0, 17500.0}) {
        const double expected = Equalizer::responseDb(s, f, rate);
        const double measured = measuredGainDb(s, f, rate);
        QVERIFY2(
            std::abs(measured - expected) < 0.05,
            qPrintable(
                QString("%1 Hz: measured %2, analytic %3").arg(f).arg(measured).arg(expected)));
    }
}

void TestEqualizer::aBandOnlyActsAroundItself() {
    // +12 dB at 1 kHz: back to flat well below and well above.
    const EqualizerSettings s = onlyBand(4, 12.0F);
    QVERIFY(std::abs(Equalizer::responseDb(s, 1000.0, 48000) - 12.0) < 1.0e-6);
    QVERIFY(std::abs(Equalizer::responseDb(s, 10.0, 48000)) < 0.05);
    QVERIFY(std::abs(Equalizer::responseDb(s, 22000.0, 48000)) < 0.1);
    // And it is a bump: it falls steadily on both sides of the centre.
    double previous = 12.0;
    for (const double f : {1200.0, 1500.0, 2000.0, 3000.0, 5000.0, 9000.0}) {
        const double db = Equalizer::responseDb(s, f, 48000);
        QVERIFY2(db < previous && db > 0.0, qPrintable(QString("%1 Hz: %2 dB").arg(f).arg(db)));
        previous = db;
    }
    QVERIFY(Equalizer::responseDb(s, 2000.0, 48000) < 4.0); // an octave away, nearly gone
}

void TestEqualizer::neighbouringBandsDoNotPileUp() {
    // Everything at +12 dB: the bands overlap, but nowhere may the sum reach twice that (peak
    // today: +20.8 dB near 620 Hz) (a single shared Q gave +27.6 dB around 14 kHz and +26.5 dB with
    // only the top three raised).
    EqualizerSettings all;
    all.bandsDb.fill(12.0F);
    EqualizerSettings top;
    top.bandsDb[7] = top.bandsDb[8] = top.bandsDb[9] = 12.0F;
    for (double f = 30.0; f < 18000.0; f *= 1.05) {
        QVERIFY2(Equalizer::responseDb(all, f, 48000) < 22.0, qPrintable(QString::number(f)));
        QVERIFY2(Equalizer::responseDb(top, f, 48000) < 19.0, qPrintable(QString::number(f)));
    }
    // And a lone narrow top band stays local: at the neighbouring bands' centres it is nearly gone.
    const EqualizerSettings lone = onlyBand(8, 12.0F);
    QVERIFY(Equalizer::responseDb(lone, 12000.0, 48000) < 2.0);
    QVERIFY(Equalizer::responseDb(lone, 16000.0, 48000) < 2.0);
    QVERIFY(Equalizer::responseDb(lone, 6000.0, 48000) < 0.2);
}

void TestEqualizer::bandsTooCloseToNyquistAreLeftOut() {
    // At 32 kHz the 16 kHz band is above 0.45 x rate (14.4 kHz): it does nothing, and nothing
    // blows up. The 14 kHz band still works.
    const EqualizerSettings top = onlyBand(9, 12.0F);
    for (const double f : {1000.0, 8000.0, 14000.0, 15000.0}) {
        QCOMPARE(Equalizer::responseDb(top, f, 32000), 0.0);
        QVERIFY(std::abs(measuredGainDb(top, f, 32000)) < 0.01);
    }
    const double g14 = measuredGainDb(onlyBand(8, 12.0F), 14000.0, 32000);
    QVERIFY2(std::abs(g14 - 12.0) < 0.1, qPrintable(QString::number(g14)));
}

void TestEqualizer::channelsAreIndependent() {
    Equalizer eq;
    eq.setSampleRate(48000);
    eq.setSettings(busy());
    std::vector<float> samples = sine(700.0, 0.3, 48000, 48000);
    for (std::size_t i = 0; i < samples.size() / 2; ++i) {
        samples[2 * i + 1] = 0.0F; // right channel silent
    }
    processInChunks(eq, samples);
    float rightPeak = 0.0F;
    float leftPeak = 0.0F;
    for (std::size_t i = 0; i < samples.size() / 2; ++i) {
        rightPeak = std::max(rightPeak, std::abs(samples[2 * i + 1]));
        leftPeak = std::max(leftPeak, std::abs(samples[2 * i]));
    }
    QCOMPARE(rightPeak, 0.0F);
    QVERIFY(leftPeak > 0.1F);
}

void TestEqualizer::switchingOnAndOffDoesNotClick() {
    // 1 kHz sine, +6 dB preamp and a +12 dB band at 1 kHz => the processed signal is 18 dB (x7.9)
    // above the original: amplitude 0.8. Its steepest slope is 0.8 * 2 pi f / rate = 0.105 per
    // frame; a hard switch would jump by up to 0.7.
    constexpr int rate = 48000;
    EqualizerSettings on = onlyBand(4, 12.0F);
    on.preampDb = 6.0F;
    EqualizerSettings off = on;
    off.enabled = false;

    Equalizer eq;
    eq.setSampleRate(rate);
    eq.setSettings(off);
    std::vector<float> samples = sine(1000.0, 0.1, 3 * rate, rate);
    const std::size_t third = rate;
    for (std::size_t i = 0; i < 3; ++i) {
        // 0..1 s off, 1..2 s on, 2..3 s off again.
        eq.setSettings(i == 1 ? on : off);
        std::vector<float> part(samples.begin() + static_cast<std::ptrdiff_t>(2 * i * third),
                                samples.begin() + static_cast<std::ptrdiff_t>(2 * (i + 1) * third));
        processInChunks(eq, part);
        std::copy(part.begin(), part.end(),
                  samples.begin() + static_cast<std::ptrdiff_t>(2 * i * third));
    }
    const double step = maxStep(samples);
    QVERIFY2(step < 0.12, qPrintable(QString("largest jump %1").arg(step)));
    // Sanity: it did switch (the middle second is 18 dB above the outer ones).
    const double ratio =
        rmsLeft(samples, rate + rate / 2, rate / 4) / rmsLeft(samples, rate / 4, rate / 4);
    QVERIFY2(std::abs(toDb(ratio) - 18.06) < 0.5, qPrintable(QString::number(toDb(ratio))));
    // And it is bit-exact again once off and faded out.
    const std::vector<float> reference = sine(1000.0, 0.1, 3 * rate, rate);
    for (std::size_t i = 2 * rate + 2000; i < 3 * rate; ++i) {
        QCOMPARE(samples[2 * i], reference[2 * i]);
    }
}

void TestEqualizer::changingAGainIsRamped() {
    constexpr int rate = 48000;
    Equalizer eq;
    eq.setSampleRate(rate);
    EqualizerSettings flat;
    flat.enabled = true;
    eq.setSettings(flat);

    std::vector<float> samples = sine(1000.0, 0.1, rate, rate); // 1 s
    const std::size_t at = rate / 4;
    std::vector<float> head(samples.begin(), samples.begin() + static_cast<std::ptrdiff_t>(2 * at));
    processInChunks(eq, head);
    eq.setSettings(onlyBand(4, 12.0F)); // a 12 dB jump at the 1 kHz centre
    std::vector<float> tail(samples.begin() + static_cast<std::ptrdiff_t>(2 * at), samples.end());
    processInChunks(eq, tail);

    const double inRms = 0.1 / std::sqrt(2.0);
    // 5 ms in: still on its way (the ramp takes 30 ms)…
    const double early = toDb(rmsLeft(tail, 0, 48 * 5) / inRms);
    QVERIFY2(early < 6.0, qPrintable(QString("5 ms: %1 dB").arg(early)));
    // …and 0.4 s later it is there.
    const double late = toDb(rmsLeft(tail, rate / 2, 4800) / inRms);
    QVERIFY2(std::abs(late - 12.0) < 0.1, qPrintable(QString("settled: %1 dB").arg(late)));
    // Steepest legitimate slope: amplitude 0.1 * 4 (+12 dB) * 2 pi f / rate = 0.052 per frame.
    QVERIFY2(maxStep(tail) < 0.1 * 4 * 2 * kPi * 1000 / rate + 0.01, "a gain change clicked");
}

void TestEqualizer::resetForgetsThePast() {
    constexpr int rate = 48000;
    Equalizer heard;  // listened to loud music, then "seeked"
    Equalizer silent; // only ever heard silence: the reference for a clean memory
    for (Equalizer* eq : {&heard, &silent}) {
        eq->setSampleRate(rate);
        eq->setSettings(busy());
    }
    std::vector<float> loud = sine(300.0, 0.9, rate, rate);
    processInChunks(heard, loud);
    std::vector<float> quiet(static_cast<std::size_t>(rate) * 2, 0.0F);
    processInChunks(silent, quiet);

    // Without a reset the two would differ for a few milliseconds.
    std::vector<float> withoutReset = sine(900.0, 0.2, 480, rate);
    {
        Equalizer copy; // same history as 'heard', no reset
        copy.setSampleRate(rate);
        copy.setSettings(busy());
        std::vector<float> again = sine(300.0, 0.9, rate, rate);
        processInChunks(copy, again);
        processInChunks(copy, withoutReset);
    }

    heard.reset();
    std::vector<float> a = sine(900.0, 0.2, 480, rate);
    std::vector<float> b = a;
    std::vector<float> c = a;
    processInChunks(heard, a);
    processInChunks(silent, b);
    QVERIFY(a == b);
    QVERIFY(withoutReset != b); // the test would not notice a missing reset otherwise
    Q_UNUSED(c)
}

void TestEqualizer::survivesNaNInput() {
    constexpr int rate = 48000;
    Equalizer eq;
    eq.setSampleRate(rate);
    eq.setSettings(busy());
    std::vector<float> bad = sine(1000.0, 0.3, 4800, rate);
    bad[100] = std::numeric_limits<float>::quiet_NaN();
    bad[501] = std::numeric_limits<float>::infinity();
    processInChunks(eq, bad);

    std::vector<float> good = sine(1000.0, 0.3, rate, rate);
    processInChunks(eq, good);
    for (std::size_t i = 2 * 2400; i < good.size(); ++i) {
        QVERIFY2(std::isfinite(good[i]), "the filters kept a NaN");
    }
}

void TestEqualizer::followsASampleRateChange() {
    Equalizer eq;
    eq.setSampleRate(48000);
    eq.setSettings(onlyBand(4, 10.0F));
    std::vector<float> first = sine(1000.0, 0.1, 24000, 48000);
    processInChunks(eq, first);

    eq.setSampleRate(44100);
    const std::size_t settle = 22050;
    std::vector<float> second = sine(1000.0, 0.1, settle + 44100, 44100);
    const double inRms = rmsLeft(second, settle, 44100);
    processInChunks(eq, second);
    const double gain = toDb(rmsLeft(second, settle, 44100) / inRms);
    QVERIFY2(std::abs(gain - 10.0) < 0.05, qPrintable(QString::number(gain)));
}

void TestEqualizer::costIsSmall() {
    constexpr int rate = 48000;
    Equalizer eq;
    eq.setSampleRate(rate);
    eq.setSettings(busy());
    std::vector<float> samples = sine(440.0, 0.3, rate, rate);
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 10; ++i) { // 10 s of audio
        processInChunks(eq, samples);
    }
    const double seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    qInfo("10 s of 48 kHz stereo audio through the equaliser: %.1f ms (%.2f %% of a core)",
          seconds * 1000.0, seconds * 10.0);
    QVERIFY2(seconds < 1.0, "the equaliser is far too slow");
}

// --- In the engine ----------------------------------------------------------------------------

void TestEqualizer::engineAppliesThePreamp() {
    QTemporaryDir dir;
    constexpr int rate = 48000;
    const QString wav = writeSineWav(dir, "tone.wav", 1000.0, 0.2, 6.0, rate);

    AudioEngine engine(manual(rate));
    QVERIFY(engine.load(std::filesystem::path(wav.toStdString())).ok);
    engine.setVolume(1.0F);
    engine.play();
    const std::vector<float> plain = renderFor(engine, 0.8);

    EqualizerSettings s;
    s.enabled = true;
    s.preampDb = 6.0F;
    engine.setEqualizer(s);
    const std::vector<float> boosted = renderFor(engine, 0.8);

    const std::size_t window = rate / 5;
    const double before = rmsLeft(plain, plain.size() / 2 - 2 * window, window);
    const double after = rmsLeft(boosted, boosted.size() / 2 - 2 * window, window);
    QVERIFY(before > 0.05);
    QVERIFY2(std::abs(toDb(after / before) - 6.0) < 0.1,
             qPrintable(QString::number(toDb(after / before))));
    QCOMPARE(engine.equalizer().preampDb, 6.0F);
    QVERIFY(engine.equalizer().enabled);
}

void TestEqualizer::engineKeepsTheEqualizerAcrossARateChange() {
    QTemporaryDir dir;
    constexpr int rate = 48000;
    const QString wav = writeSineWav(dir, "tone.wav", 1000.0, 0.2, 10.0, rate);

    AudioEngine engine(manual(rate));
    QVERIFY(engine.load(std::filesystem::path(wav.toStdString())).ok);
    EqualizerSettings s = onlyBand(4, 9.0F);
    engine.setEqualizer(s);
    engine.play();
    (void)renderFor(engine, 0.3);

    engine.changeManualSampleRate(44100); // what a change of output device does, minus the device
    const std::vector<float> out = renderFor(engine, 1.2);
    const double rms = rmsLeft(out, 44100, 44100 / 5); // 0.2 amplitude => 0.1414 rms flat
    const double gain = toDb(rms / (0.2 / std::sqrt(2.0)));
    QVERIFY2(std::abs(gain - 9.0) < 0.15, qPrintable(QString::number(gain)));
}

void TestEqualizer::analysisTapSeesTheEqualisedSound() {
    QTemporaryDir dir;
    constexpr int rate = 48000;
    const QString wav = writeSineWav(dir, "tone.wav", 1000.0, 0.2, 6.0, rate);

    AudioEngine engine(manual(rate));
    QVERIFY(engine.load(std::filesystem::path(wav.toStdString())).ok);
    engine.setVolume(0.25F); // the tap is before the volume: it must not follow it
    EqualizerSettings s;
    s.enabled = true;
    s.preampDb = 6.0F;
    engine.setEqualizer(s);
    engine.setAnalysisEnabled(true);
    engine.clearAnalysis();
    engine.play();
    (void)renderFor(engine, 0.3); // the tap holds 340 ms: read it before it fills up

    std::vector<float> tap(static_cast<std::size_t>(rate) * 2);
    const std::size_t frames = engine.readAnalysisFrames(tap.data(), tap.size() / 2);
    QVERIFY(frames > 12000);
    const double rms = rmsLeft(tap, frames - 4800, 4800);
    const double gain = toDb(rms / (0.2 / std::sqrt(2.0)));
    QVERIFY2(std::abs(gain - 6.0) < 0.1, qPrintable(QString::number(gain)));
}

void TestEqualizer::engineSettingsAreClamped() {
    AudioEngine engine(manual(48000));
    EqualizerSettings s;
    s.enabled = true;
    s.preampDb = 99.0F;
    s.bandsDb[3] = -99.0F;
    engine.setEqualizer(s);
    QCOMPARE(engine.equalizer().preampDb, kEqualizerMaxDb);
    QCOMPARE(engine.equalizer().bandsDb[3], -kEqualizerMaxDb);
}

QTEST_APPLESS_MAIN(TestEqualizer)
#include "test_equalizer.moc"

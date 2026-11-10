#include "audio/Equalizer.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace pulse::audio {

namespace {

/// Frames between two updates of the coefficients while a gain is moving.
constexpr std::size_t kBlockFrames = 32;
/// How fast a gain follows its target: 12 dB in 30 ms.
constexpr double kRampDbPerSecond = 400.0;
/// Cross-fade length when the equaliser is switched on or off.
constexpr double kMixSeconds = 0.02;
/// Above this fraction of the sample rate a peaking filter is no longer well behaved: left out.
constexpr double kMaxCentreRatio = 0.45;
/// Marks "no coefficients computed yet" in `m_appliedDb` (gains never get near it).
constexpr float kUnset = 1.0e9F;

float cleaned(float db) {
    if (std::isnan(db)) {
        return 0.0F;
    }
    return std::clamp(db, -kEqualizerMaxDb, kEqualizerMaxDb);
}

double toLinear(double db) {
    return std::pow(10.0, db / 20.0);
}

struct Coefficients {
    double b0 = 1.0;
    double b1 = 0.0;
    double b2 = 0.0;
    double a1 = 0.0;
    double a2 = 0.0;
};

/// Quality factor of band @p band: its width in octaves follows the spacing of its neighbours.
double bandQ(std::size_t band) {
    const auto& f = kEqualizerCentresHz;
    const std::size_t last = f.size() - 1;
    double octaves = 0.0;
    if (band == 0) {
        octaves = std::log2(static_cast<double>(f[1]) / f[0]);
    } else if (band == last) {
        octaves = std::log2(static_cast<double>(f[last]) / f[last - 1]);
    } else {
        octaves = 0.5 * std::log2(static_cast<double>(f[band + 1]) / f[band - 1]);
    }
    // RBJ: bandwidth in octaves = 2 asinh(1 / 2Q) / ln 2.
    return 1.0 / (2.0 * std::sinh(std::numbers::ln2 / 2.0 * octaves));
}

/// RBJ "peaking EQ": unity at DC and at Nyquist, exactly @p db at the centre of @p band.
Coefficients peaking(std::size_t band, double db, double sampleRate) {
    const double frequency = kEqualizerCentresHz[band];
    if (frequency >= kMaxCentreRatio * sampleRate) {
        return {};
    }
    const double a = std::pow(10.0, db / 40.0);
    const double w0 = 2.0 * std::numbers::pi * frequency / sampleRate;
    const double cosW0 = std::cos(w0);
    const double alpha = std::sin(w0) / (2.0 * bandQ(band));
    const double a0 = 1.0 + alpha / a;
    return {(1.0 + alpha * a) / a0, -2.0 * cosW0 / a0, (1.0 - alpha * a) / a0, -2.0 * cosW0 / a0,
            (1.0 - alpha / a) / a0};
}

} // namespace

EqualizerSettings sanitized(const EqualizerSettings& settings) {
    EqualizerSettings out = settings;
    out.preampDb = cleaned(out.preampDb);
    for (float& band : out.bandsDb) {
        band = cleaned(band);
    }
    return out;
}

Equalizer::Equalizer() {
    m_appliedDb.fill(kUnset);
}

// --- Control thread ---------------------------------------------------------------------------

void Equalizer::setSettings(const EqualizerSettings& settings) {
    const EqualizerSettings s = sanitized(settings);
    m_enabledIn.store(s.enabled, std::memory_order_relaxed);
    m_preampIn.store(s.preampDb, std::memory_order_relaxed);
    for (std::size_t i = 0; i < m_bandsIn.size(); ++i) {
        m_bandsIn[i].store(s.bandsDb[i], std::memory_order_relaxed);
    }
    // Published last: a reader that sees the new version sees every value above (it may also see
    // some of them early, and then reads them all again at the next version).
    m_version.fetch_add(1, std::memory_order_release);
}

void Equalizer::setSampleRate(int sampleRate) {
    m_rateIn.store(std::max(sampleRate, 0), std::memory_order_relaxed);
    m_version.fetch_add(1, std::memory_order_release);
}

// --- Real-time thread -------------------------------------------------------------------------

void Equalizer::reset() {
    clearState();
}

void Equalizer::clearState() {
    for (auto& band : m_state) {
        band = {};
    }
}

void Equalizer::syncTarget() {
    const std::uint32_t version = m_version.load(std::memory_order_acquire);
    if (version != m_seenVersion) {
        m_seenVersion = version;
        m_enabled = m_enabledIn.load(std::memory_order_relaxed);
        m_targetPreampDb = m_preampIn.load(std::memory_order_relaxed);
        for (std::size_t i = 0; i < m_bandsIn.size(); ++i) {
            m_targetDb[i] = m_bandsIn[i].load(std::memory_order_relaxed);
        }
    }
    const int rate = m_rateIn.load(std::memory_order_relaxed);
    if (rate != m_rate) {
        rebuildFor(rate);
    }
}

void Equalizer::rebuildFor(int sampleRate) {
    m_rate = sampleRate;
    m_appliedDb.fill(kUnset);
    clearState();
}

void Equalizer::stepRamps(std::size_t frames) {
    const double maxStep = kRampDbPerSecond * static_cast<double>(frames) / m_rate;
    auto approach = [maxStep](float current, float target) {
        const double diff = static_cast<double>(target) - current;
        if (std::abs(diff) <= maxStep) {
            return target;
        }
        return static_cast<float>(current + std::copysign(maxStep, diff));
    };
    for (std::size_t i = 0; i < m_currentDb.size(); ++i) {
        m_currentDb[i] = approach(m_currentDb[i], m_targetDb[i]);
        if (m_currentDb[i] != m_appliedDb[i]) {
            const Coefficients c = peaking(i, m_currentDb[i], m_rate);
            m_filter[i] = {c.b0, c.b1, c.b2, c.a1, c.a2};
            m_appliedDb[i] = m_currentDb[i];
        }
    }
    m_preampDb = approach(m_preampDb, m_targetPreampDb);
}

void Equalizer::process(float* samples, std::size_t frames) {
    syncTarget();
    if (m_rate <= 0) {
        return;
    }
    if (!m_enabled && m_mix <= 0.0) {
        // Off and faded out: nothing to compute, and nobody hears the gains, so they jump to
        // their targets and the next start-up begins from a clean state.
        m_currentDb = m_targetDb;
        m_preampDb = m_targetPreampDb;
        if (!m_idle) {
            m_idle = true;
            clearState();
        }
        return;
    }
    if (m_idle) {
        m_idle = false;
        clearState();
    }

    const double mixTarget = m_enabled ? 1.0 : 0.0;
    const double mixStep = 1.0 / (kMixSeconds * m_rate);

    for (std::size_t done = 0; done < frames;) {
        const std::size_t n = std::min(kBlockFrames, frames - done);
        const double gainStart = toLinear(m_preampDb);
        stepRamps(n);
        const double gainEnd = toLinear(m_preampDb);
        const double gainInc = (gainEnd - gainStart) / static_cast<double>(n);
        double gain = gainStart;

        float* p = samples + 2 * done;
        for (std::size_t i = 0; i < n; ++i, p += 2) {
            if (m_mix < mixTarget) {
                m_mix = std::min(mixTarget, m_mix + mixStep);
            } else if (m_mix > mixTarget) {
                m_mix = std::max(mixTarget, m_mix - mixStep);
            }
            for (std::size_t ch = 0; ch < 2; ++ch) {
                const double dry = p[ch];
                double v = dry * gain;
                for (std::size_t b = 0; b < m_filter.size(); ++b) {
                    const Biquad& f = m_filter[b];
                    State& s = m_state[b][ch];
                    const double out = f.b0 * v + s.z1; // transposed direct form II
                    s.z1 = f.b1 * v - f.a1 * out + s.z2;
                    s.z2 = f.b2 * v - f.a2 * out;
                    v = out;
                }
                p[ch] = static_cast<float>(dry + (v - dry) * m_mix);
            }
            gain += gainInc;
        }
        done += n;
    }

    // Keep the memory out of the denormal range (slow on some CPUs) and recover from a stray
    // NaN / infinity in the input, which would otherwise stay in the filters for ever.
    for (auto& band : m_state) {
        for (State& s : band) {
            if (!std::isfinite(s.z1) || !std::isfinite(s.z2)) {
                clearState();
                return;
            }
            if (std::abs(s.z1) < 1.0e-30) {
                s.z1 = 0.0;
            }
            if (std::abs(s.z2) < 1.0e-30) {
                s.z2 = 0.0;
            }
        }
    }
}

// --- Response ---------------------------------------------------------------------------------

double Equalizer::responseDb(const EqualizerSettings& settings, double frequencyHz,
                             int sampleRate) {
    if (sampleRate <= 0 || !(frequencyHz > 0.0)) {
        return 0.0;
    }
    const EqualizerSettings s = sanitized(settings);
    const double w = 2.0 * std::numbers::pi * frequencyHz / sampleRate;
    const std::complex<double> z1 = std::polar(1.0, -w);
    const std::complex<double> z2 = z1 * z1;
    double db = s.preampDb;
    for (std::size_t i = 0; i < s.bandsDb.size(); ++i) {
        const Coefficients c = peaking(i, s.bandsDb[i], sampleRate);
        const std::complex<double> num = c.b0 + c.b1 * z1 + c.b2 * z2;
        const std::complex<double> den = 1.0 + c.a1 * z1 + c.a2 * z2;
        db += 20.0 * std::log10(std::abs(num) / std::abs(den));
    }
    return db;
}

} // namespace pulse::audio

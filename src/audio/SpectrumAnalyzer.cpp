#include "audio/SpectrumAnalyzer.h"

#include <kiss_fftr.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>

namespace pulse::audio {

namespace {

constexpr int kMinFftSize = 256;
constexpr int kMaxFftSize = 16384;
constexpr int kMaxBands = 256;
constexpr int kMinScope = 64;
/// Bars below this level are snapped to zero, so that a decaying display really comes to rest.
constexpr float kRest = 0.002F;
/// Smoothing is specified per 1/60 s.
constexpr double kReferenceRate = 60.0;
/// Longest interval the smoothing takes into account (a stalled thread must not blank the bars).
constexpr double kMaxStep = 0.25;
constexpr float kFloorAmplitude = 1.0e-9F; // -180 dBFS

float finiteOr(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}

} // namespace

SpectrumConfig SpectrumConfig::sanitized() const {
    const SpectrumConfig defaults;
    SpectrumConfig c = *this;

    c.fftSize = std::clamp(c.fftSize, kMinFftSize, kMaxFftSize);
    if (!std::has_single_bit(static_cast<unsigned>(c.fftSize))) {
        // Round to the nearest power of two (the smaller one on a tie of the logarithm).
        const auto up = std::bit_ceil(static_cast<unsigned>(c.fftSize));
        const auto down = up / 2;
        c.fftSize = static_cast<int>((static_cast<unsigned>(c.fftSize) - down) <
                                             (up - static_cast<unsigned>(c.fftSize))
                                         ? down
                                         : up);
    }
    c.bandCount = std::clamp(c.bandCount, 1, kMaxBands);

    c.minFrequency = std::clamp(finiteOr(c.minFrequency, defaults.minFrequency), 1.0F, 96000.0F);
    c.maxFrequency = std::clamp(finiteOr(c.maxFrequency, defaults.maxFrequency), 1.0F, 96000.0F);
    c.maxFrequency = std::max(c.maxFrequency, c.minFrequency * 1.1F);

    c.minDb = std::clamp(finiteOr(c.minDb, defaults.minDb), -200.0F, 0.0F);
    c.maxDb = std::clamp(finiteOr(c.maxDb, defaults.maxDb), -199.0F, 20.0F);
    c.maxDb = std::max(c.maxDb, c.minDb + 1.0F);

    c.tiltDbPerOctave =
        std::clamp(finiteOr(c.tiltDbPerOctave, defaults.tiltDbPerOctave), -12.0F, 12.0F);
    c.smoothing = std::clamp(finiteOr(c.smoothing, defaults.smoothing), 0.0F, 0.99F);
    c.scopeSize = std::clamp(c.scopeSize, kMinScope, c.fftSize);
    return c;
}

struct SpectrumAnalyzer::Fft {
    explicit Fft(int size)
        : cfg(kiss_fftr_alloc(size, 0, nullptr, nullptr)), input(static_cast<std::size_t>(size)),
          output(static_cast<std::size_t>(size) / 2 + 1) {}
    ~Fft() { kiss_fftr_free(cfg); }
    Fft(const Fft&) = delete;
    Fft& operator=(const Fft&) = delete;

    kiss_fftr_cfg cfg;
    std::vector<float> input;
    std::vector<kiss_fft_cpx> output;
};

SpectrumAnalyzer::SpectrumAnalyzer() = default;
SpectrumAnalyzer::~SpectrumAnalyzer() = default;

void SpectrumAnalyzer::configure(const SpectrumConfig& config, int sampleRate) {
    m_config = config.sanitized();
    m_sampleRate = sampleRate;
    m_fft.reset();
    m_map.clear();
    m_edges.clear();
    m_bands.clear();
    m_waveform.clear();
    if (sampleRate <= 0) {
        return;
    }

    const auto size = static_cast<std::size_t>(m_config.fftSize);
    m_fft = std::make_unique<Fft>(m_config.fftSize);
    if (m_fft->cfg == nullptr) {
        m_fft.reset();
        return;
    }

    // Periodic Hann window; its sum is size / 2, which turns a bin magnitude into the amplitude of
    // the sine that produced it: 2 * |X| / sum.
    m_hann.resize(size);
    double sum = 0.0;
    for (std::size_t i = 0; i < size; ++i) {
        const double w = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) /
                                              static_cast<double>(size));
        m_hann[i] = static_cast<float>(w);
        sum += w;
    }
    m_amplitudeScale = static_cast<float>(2.0 / sum);
    m_samples.assign(size, 0.0F);
    m_head = 0;
    m_amplitude.assign(size / 2 + 1, 0.0F);

    // Bar borders on a logarithmic axis, inside [minFrequency, Nyquist].
    const double nyquist = sampleRate / 2.0;
    const double high = std::min(static_cast<double>(m_config.maxFrequency), nyquist);
    const double low = std::min(static_cast<double>(m_config.minFrequency), high / 1.1);
    const int count = m_config.bandCount;
    const double binHz = static_cast<double>(sampleRate) / static_cast<double>(size);
    const std::size_t lastBin = size / 2;
    m_edges.resize(static_cast<std::size_t>(count) + 1);
    m_map.resize(static_cast<std::size_t>(count));
    for (int b = 0; b <= count; ++b) {
        m_edges[static_cast<std::size_t>(b)] =
            static_cast<float>(low * std::pow(high / low, static_cast<double>(b) / count));
    }
    for (int b = 0; b < count; ++b) {
        const double lo = m_edges[static_cast<std::size_t>(b)];
        const double hi = m_edges[static_cast<std::size_t>(b) + 1];
        const double centre = std::sqrt(lo * hi);
        BandMap& map = m_map[static_cast<std::size_t>(b)];
        const double firstBin = std::ceil(lo / binHz);
        const double lastInside = std::ceil(hi / binHz) - 1.0;
        if (firstBin <= lastInside) {
            map.first = std::min(static_cast<std::size_t>(firstBin), lastBin);
            map.last = std::min(static_cast<std::size_t>(lastInside), lastBin);
        } else {
            // Narrower than a bin (low end of a log axis): read between the two nearest bins.
            const double position = centre / binHz;
            map.interpolate = true;
            map.first = std::min(static_cast<std::size_t>(position), lastBin - 1);
            map.fraction =
                static_cast<float>(std::clamp(position - static_cast<double>(map.first), 0.0, 1.0));
        }
        map.tiltDb = m_config.tiltDbPerOctave * static_cast<float>(std::log2(centre / 1000.0));
    }
    m_bands.assign(static_cast<std::size_t>(count), 0.0F);
    m_waveform.assign(static_cast<std::size_t>(m_config.scopeSize), 0.0F);
}

void SpectrumAnalyzer::reset() {
    std::fill(m_samples.begin(), m_samples.end(), 0.0F);
    m_head = 0;
    std::fill(m_bands.begin(), m_bands.end(), 0.0F);
    std::fill(m_waveform.begin(), m_waveform.end(), 0.0F);
}

void SpectrumAnalyzer::push(float mono) {
    m_samples[m_head] = mono;
    if (++m_head == m_samples.size()) {
        m_head = 0;
    }
}

void SpectrumAnalyzer::pushStereo(const float* interleaved, std::size_t frames) {
    if (!m_fft) {
        return;
    }
    // Only the last window matters: skip what would be overwritten anyway.
    if (frames > m_samples.size()) {
        interleaved += 2 * (frames - m_samples.size());
        frames = m_samples.size();
    }
    for (std::size_t i = 0; i < frames; ++i) {
        const float mono = 0.5F * (interleaved[2 * i] + interleaved[2 * i + 1]);
        // A broken decoder must not poison the window (NaN would stick in every bar).
        push(std::isfinite(mono) ? std::clamp(mono, -8.0F, 8.0F) : 0.0F);
    }
}

void SpectrumAnalyzer::pushSilence(std::size_t frames) {
    if (!m_fft) {
        return;
    }
    frames = std::min(frames, m_samples.size());
    for (std::size_t i = 0; i < frames; ++i) {
        push(0.0F);
    }
}

void SpectrumAnalyzer::analyze(double dtSeconds) {
    if (!m_fft) {
        return;
    }
    const std::size_t size = m_samples.size();

    // Oldest sample first, windowed.
    for (std::size_t i = 0; i < size; ++i) {
        std::size_t index = m_head + i;
        if (index >= size) {
            index -= size;
        }
        m_fft->input[i] = m_samples[index] * m_hann[i];
    }
    kiss_fftr(m_fft->cfg, m_fft->input.data(), m_fft->output.data());
    for (std::size_t k = 0; k < m_amplitude.size(); ++k) {
        const kiss_fft_cpx& c = m_fft->output[k];
        m_amplitude[k] = m_amplitudeScale * std::hypot(c.r, c.i);
    }

    const float range = m_config.maxDb - m_config.minDb;
    const double step = std::clamp(dtSeconds, 0.0, kMaxStep);
    const auto fall = static_cast<float>(
        std::pow(static_cast<double>(m_config.smoothing), step * kReferenceRate));
    for (std::size_t b = 0; b < m_bands.size(); ++b) {
        const BandMap& map = m_map[b];
        float amplitude = 0.0F;
        if (map.interpolate) {
            amplitude = m_amplitude[map.first] +
                        map.fraction * (m_amplitude[map.first + 1] - m_amplitude[map.first]);
        } else {
            for (std::size_t k = map.first; k <= map.last; ++k) {
                amplitude = std::max(amplitude, m_amplitude[k]);
            }
        }
        const float db = 20.0F * std::log10(std::max(amplitude, kFloorAmplitude)) + map.tiltDb;
        const float target = std::clamp((db - m_config.minDb) / range, 0.0F, 1.0F);
        float value = std::max(target, m_bands[b] * fall);
        if (value < kRest) {
            value = 0.0F;
        }
        m_bands[b] = value;
    }

    const std::size_t scope = m_waveform.size();
    for (std::size_t i = 0; i < scope; ++i) {
        std::size_t index = m_head + size - scope + i;
        if (index >= size) {
            index -= size;
        }
        m_waveform[i] = m_samples[index];
    }
}

bool SpectrumAnalyzer::isSilent() const {
    return std::all_of(m_bands.begin(), m_bands.end(), [](float v) { return v <= 0.0F; });
}

} // namespace pulse::audio

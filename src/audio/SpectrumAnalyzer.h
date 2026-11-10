#pragma once

#include <cstddef>
#include <memory>
#include <vector>

namespace pulse::audio {

/// How the spectrum is computed and presented. Every field is validated by `sanitized()`; the
/// analyzer and the service only ever work with sanitized values.
struct SpectrumConfig {
    /// FFT length in samples, a power of two in [256, 16384]. Longer = finer frequency
    /// resolution, slower reaction (2048 at 48 kHz = 43 ms window, 23 Hz bins).
    int fftSize = 2048;
    /// Number of bars, in [1, 256], spaced evenly on a logarithmic frequency axis.
    int bandCount = 32;
    /// Frequency range covered by the bars, in Hz. The upper end is capped at the Nyquist limit.
    float minFrequency = 40.0F;
    float maxFrequency = 16000.0F;
    /// Level range mapped to 0..1, in dBFS (a full-scale sine is 0 dB).
    float minDb = -80.0F;
    float maxDb = -10.0F;
    /// Boost per octave above 1 kHz (cut below), in dB. Music falls off at about 3 dB per octave,
    /// so without it the right half of the display stays flat.
    float tiltDbPerOctave = 3.0F;
    /// How slowly a bar falls, in [0, 0.99]: each 1/60 s it keeps this fraction of its value
    /// (0 = no smoothing). Bars always rise at once; peak-hold belongs to the drawing code.
    float smoothing = 0.8F;
    /// Number of samples of the waveform (oscilloscope) published with every frame, in
    /// [64, fftSize].
    int scopeSize = 512;

    [[nodiscard]] SpectrumConfig sanitized() const;
    friend bool operator==(const SpectrumConfig&, const SpectrumConfig&) = default;
};

/// Turns a stream of stereo samples into bar levels (FFT) and a short waveform. Pure computation:
/// no threads, no Qt, no device — the caller decides when to push samples and when to analyze.
/// Not thread-safe: one thread at a time.
class SpectrumAnalyzer {
public:
    SpectrumAnalyzer();
    ~SpectrumAnalyzer();
    SpectrumAnalyzer(const SpectrumAnalyzer&) = delete;
    SpectrumAnalyzer& operator=(const SpectrumAnalyzer&) = delete;

    /// Applies @p config (sanitized) for audio at @p sampleRate and clears the window and the
    /// smoothing. A sample rate <= 0 leaves the analyzer unusable (`bands()` stays empty).
    void configure(const SpectrumConfig& config, int sampleRate);
    /// Forgets everything pushed so far (window and smoothing); keeps the configuration.
    void reset();

    /// Appends @p frames interleaved stereo frames (mixed down to mono). Non-finite samples count
    /// as silence.
    void pushStereo(const float* interleaved, std::size_t frames);
    /// Appends @p frames frames of silence (capped at one window: more cannot be seen).
    void pushSilence(std::size_t frames);

    /// Computes the bars from the current window. @p dtSeconds is the time since the previous call
    /// and only drives the smoothing (the fall speed does not depend on how often it is called).
    void analyze(double dtSeconds);

    /// Bar levels in 0..1, `config().bandCount` of them (empty until configured).
    [[nodiscard]] const std::vector<float>& bands() const { return m_bands; }
    /// The newest `config().scopeSize` samples (mono, -1..1), oldest first, as of the last
    /// `analyze`.
    [[nodiscard]] const std::vector<float>& waveform() const { return m_waveform; }
    /// Frequencies in Hz of the band borders: `bandCount + 1` ascending values. Empty until
    /// configured.
    [[nodiscard]] const std::vector<float>& bandEdges() const { return m_edges; }
    /// True when every bar is at zero (nothing left to show or to decay).
    [[nodiscard]] bool isSilent() const;

    [[nodiscard]] const SpectrumConfig& config() const { return m_config; }
    [[nodiscard]] int sampleRate() const { return m_sampleRate; }

private:
    struct Fft; // KissFFT state, hidden from this header
    /// How one bar reads the spectrum: the bins [first, last] when it contains some, otherwise an
    /// interpolation between bin `first` and `first + 1` at `fraction` (bars narrower than a bin).
    struct BandMap {
        std::size_t first = 0;
        std::size_t last = 0;
        bool interpolate = false;
        float fraction = 0.0F;
        float tiltDb = 0.0F;
    };

    void push(float mono);

    SpectrumConfig m_config;
    int m_sampleRate = 0;
    std::unique_ptr<Fft> m_fft;
    std::vector<float> m_hann;      ///< window function
    float m_amplitudeScale = 0.0F;  ///< bin magnitude -> amplitude of a sine (2 / sum of window)
    std::vector<float> m_samples;   ///< circular window of the last `fftSize` mono samples
    std::size_t m_head = 0;         ///< where the next sample goes (= the oldest one)
    std::vector<float> m_amplitude; ///< per bin, scratch for `analyze`
    std::vector<BandMap> m_map;
    std::vector<float> m_edges;
    std::vector<float> m_bands;
    std::vector<float> m_waveform;
};

} // namespace pulse::audio

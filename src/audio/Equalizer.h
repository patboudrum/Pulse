#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace pulse::audio {

inline constexpr int kEqualizerBands = 10;
/// Centre frequencies of the ten bands, in Hz.
inline constexpr std::array<float, kEqualizerBands> kEqualizerCentresHz = {
    60.0F, 170.0F, 310.0F, 600.0F, 1000.0F, 3000.0F, 6000.0F, 12000.0F, 14000.0F, 16000.0F};
/// Gains (bands and preamp) are limited to +/- this many dB. The user interface offers +/-12 dB
/// by default and may widen its range up to this value.
inline constexpr float kEqualizerMaxDb = 20.0F;

/// What the user asks of the equaliser.
struct EqualizerSettings {
    bool enabled = false;                            ///< off: the sound is passed through untouched
    float preampDb = 0.0F;                           ///< applied before the bands
    std::array<float, kEqualizerBands> bandsDb = {}; ///< one gain per band, all 0 = flat

    friend bool operator==(const EqualizerSettings&, const EqualizerSettings&) = default;
};

/// Clamps every gain to +/- `kEqualizerMaxDb`; NaN becomes 0. The equaliser applies this itself,
/// the function exists so callers can show what will really be used.
[[nodiscard]] EqualizerSettings sanitized(const EqualizerSettings& settings);

/// Ten peaking biquads (RBJ cookbook) and a preamp on interleaved stereo audio. Each band is as
/// wide as the distance to its neighbours (half the octaves between the bands on either side; the
/// two end bands use their one neighbour): Q = 0.9 at 60 Hz, 1.7 at 600 Hz, 2.3 at 12 kHz, 7 at 14
/// and 16 kHz. A single width for all would pile the closely-spaced top bands up (+26 dB at 14 kHz
/// when 12, 14 and 16 kHz are all raised by 12 dB).
///
/// Threading: `setSettings` and `setSampleRate` are called from the control thread, `process` and
/// `reset` from the real-time thread (or when no callback runs). The two sides share only atomics;
/// `process` never allocates, locks or blocks.
///
/// Behaviour:
///  - disabled and settled, `process` does not touch the samples (bit-exact);
///  - switching on/off cross-fades the processed and untouched signals over 20 ms;
///  - a change of gain is ramped (400 dB/s) and the coefficients follow it every 32 frames, so
///    that dragging a slider or loading a preset does not click;
///  - a band at or above 0.45 x the sample rate is left out (the filter degenerates there).
class Equalizer {
public:
    Equalizer();

    /// Control thread. Takes effect within a few milliseconds.
    void setSettings(const EqualizerSettings& settings);
    /// Control thread: the rate of the audio that `process` will receive. The filters are rebuilt
    /// (and their memory cleared) at the next `process` after a change.
    void setSampleRate(int sampleRate);
    /// Real-time thread, or any thread while no callback runs: forgets the audio heard so far
    /// (after a seek, a device change). Gains are not affected.
    void reset();

    /// Equalises @p frames interleaved stereo frames in place.
    void process(float* samples, std::size_t frames);

    /// Magnitude of the response of @p settings at @p frequencyHz for audio at @p sampleRate, in dB
    /// (preamp included, `enabled` ignored). The same coefficients as `process` uses, so it is what
    /// the user interface draws as the response curve.
    [[nodiscard]] static double responseDb(const EqualizerSettings& settings, double frequencyHz,
                                           int sampleRate);

private:
    struct Biquad {
        double b0 = 1.0;
        double b1 = 0.0;
        double b2 = 0.0;
        double a1 = 0.0;
        double a2 = 0.0;
    };
    struct State {
        double z1 = 0.0;
        double z2 = 0.0;
    };

    void syncTarget();
    void rebuildFor(int sampleRate);
    void stepRamps(std::size_t frames);
    void clearState();

    // Control thread -> real-time thread.
    std::atomic<std::uint32_t> m_version{0};
    std::atomic<bool> m_enabledIn{false};
    std::atomic<float> m_preampIn{0.0F};
    std::array<std::atomic<float>, kEqualizerBands> m_bandsIn{};
    std::atomic<int> m_rateIn{0};

    // Real-time thread only.
    std::uint32_t m_seenVersion = 0;
    int m_rate = 0;
    bool m_enabled = false;
    bool m_idle = true; ///< disabled and faded out: the filters are not running
    double m_mix = 0.0; ///< 0 = untouched signal, 1 = fully equalised
    float m_targetPreampDb = 0.0F;
    float m_preampDb = 0.0F;
    std::array<float, kEqualizerBands> m_targetDb = {};
    std::array<float, kEqualizerBands> m_currentDb = {};
    std::array<float, kEqualizerBands> m_appliedDb{}; ///< gain the coefficients stand for
    std::array<Biquad, kEqualizerBands> m_filter;
    std::array<std::array<State, 2>, kEqualizerBands> m_state{};
};

} // namespace pulse::audio

#pragma once

#include "audio/SpectrumAnalyzer.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>
#include <vector>

namespace pulse::audio {

class AudioEngine;

/// One picture of the sound, as the UI wants it.
struct SpectrumFrame {
    std::vector<float> bands;    ///< 0..1, one per bar (see `SpectrumConfig::bandCount`)
    std::vector<float> waveform; ///< -1..1, mono, newest last (oscilloscope)
    /// Grows with every published frame; 0 for "nothing published yet". Lets a reader tell a new
    /// frame from the one it already has.
    std::uint64_t sequence = 0;
};

struct SpectrumServiceOptions {
    /// Start the analysis thread. Tests turn it off and call `process` themselves.
    bool runThread = true;
    /// Time between two analyses (the UI draws at 60 Hz; this keeps a fresh frame ready).
    int periodMs = 10;
};

/// The analysis stage of the pipeline: pulls the samples the engine's callback tapped, runs the
/// FFT on its own thread and keeps the latest result ready for the UI.
///
///   device callback ──(lock-free tap)──> analysis thread ──(mutex, copy of ~600 floats)──> UI
///
/// While inactive (`setActive(false)`, the default) the tap is switched off and the thread sleeps:
/// a hidden or minimised display costs nothing. The service must be destroyed before the engine.
class SpectrumService {
public:
    explicit SpectrumService(AudioEngine& engine, const SpectrumConfig& config = {},
                             const SpectrumServiceOptions& options = {});
    ~SpectrumService();
    SpectrumService(const SpectrumService&) = delete;
    SpectrumService& operator=(const SpectrumService&) = delete;

    /// Starts or stops the analysis. Stopping publishes one last all-zero frame so that a display
    /// shown again later does not flash an old picture. Any thread.
    void setActive(bool active);
    [[nodiscard]] bool active() const { return m_active.load(std::memory_order_acquire); }

    /// Changes the configuration (sanitized); takes effect on the next analysis. Any thread.
    void setConfig(const SpectrumConfig& config);
    /// The configuration in force (sanitized). Any thread.
    [[nodiscard]] SpectrumConfig config() const;

    /// Copies the latest frame into @p out if it is newer than @p lastSequence. Returns whether it
    /// did. Any thread; holds a lock for the time of a small copy.
    bool latest(SpectrumFrame& out, std::uint64_t lastSequence = 0) const;

    /// One analysis step, as the thread does it every period: take what the tap holds, analyze,
    /// publish. @p elapsedSeconds is the time since the previous step (smoothing, silence). Public
    /// so that tests can drive the service deterministically (with `runThread = false`); never
    /// call it while the thread runs.
    void process(double elapsedSeconds);

private:
    void run();
    void applyPendingConfig(int sampleRate);
    void publish();

    AudioEngine& m_engine;
    SpectrumServiceOptions m_options;
    SpectrumAnalyzer m_analyzer; ///< analysis thread (or the caller of `process`) only
    std::vector<float> m_chunk;  ///< scratch for the frames taken from the tap
    int m_analyzerRate = 0;
    double m_starvedSeconds = 0.0; ///< how long the tap has been empty
    bool m_wasActive = false;

    mutable std::mutex m_mutex; ///< guards `m_pending`, `m_frame`
    SpectrumConfig m_pending;
    std::atomic<bool> m_configDirty{false};
    SpectrumFrame m_frame;

    std::atomic<bool> m_active{false};
    std::atomic<bool> m_quit{false};
    std::condition_variable m_wake;
    std::mutex m_wakeMutex;
    std::thread m_thread;
};

} // namespace pulse::audio

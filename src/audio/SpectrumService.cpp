#include "audio/SpectrumService.h"

#include "audio/AudioEngine.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace pulse::audio {

namespace {

constexpr std::size_t kChunkFrames = 4096;
/// While the engine says "playing", the tap may stay empty for this long (a device that delivers
/// big, rare buffers) before the display is told that the sound has stopped.
constexpr double kStarvedSeconds = 0.1;

} // namespace

SpectrumService::SpectrumService(AudioEngine& engine, const SpectrumConfig& config,
                                 const SpectrumServiceOptions& options)
    : m_engine(engine), m_options(options), m_chunk(kChunkFrames * 2),
      m_pending(config.sanitized()) {
    m_configDirty.store(true, std::memory_order_release); // the first step applies it
    if (m_options.runThread) {
        m_thread = std::thread([this] { run(); });
    }
}

SpectrumService::~SpectrumService() {
    m_quit.store(true, std::memory_order_release);
    {
        std::lock_guard lock(m_wakeMutex);
    }
    m_wake.notify_all();
    if (m_thread.joinable()) {
        m_thread.join();
    }
    m_engine.setAnalysisEnabled(false);
}

void SpectrumService::setActive(bool active) {
    m_active.store(active, std::memory_order_release);
    {
        std::lock_guard lock(m_wakeMutex); // so that a thread about to sleep cannot miss it
    }
    m_wake.notify_all();
}

void SpectrumService::setConfig(const SpectrumConfig& config) {
    std::lock_guard lock(m_mutex);
    m_pending = config.sanitized();
    m_configDirty.store(true, std::memory_order_release);
}

SpectrumConfig SpectrumService::config() const {
    std::lock_guard lock(m_mutex);
    return m_pending;
}

bool SpectrumService::latest(SpectrumFrame& out, std::uint64_t lastSequence) const {
    std::lock_guard lock(m_mutex);
    if (m_frame.sequence == 0 || m_frame.sequence == lastSequence) {
        return false;
    }
    out = m_frame;
    return true;
}

void SpectrumService::applyPendingConfig(int sampleRate) {
    const bool dirty = m_configDirty.exchange(false, std::memory_order_acq_rel);
    if (!dirty && sampleRate == m_analyzerRate) {
        return;
    }
    SpectrumConfig config = m_analyzer.config();
    if (dirty) {
        std::lock_guard lock(m_mutex);
        config = m_pending;
    }
    // A new rate means a new output device: what the tap still holds was made at the old one.
    m_analyzer.configure(config, sampleRate);
    m_analyzerRate = sampleRate;
    m_engine.clearAnalysis();
}

void SpectrumService::publish() {
    std::lock_guard lock(m_mutex);
    m_frame.bands = m_analyzer.bands();
    m_frame.waveform = m_analyzer.waveform();
    ++m_frame.sequence;
}

void SpectrumService::process(double elapsedSeconds) {
    if (!m_active.load(std::memory_order_acquire)) {
        if (m_wasActive) {
            m_wasActive = false;
            m_engine.setAnalysisEnabled(false);
            m_analyzer.reset();
            publish(); // all zeros
        }
        return;
    }
    if (!m_wasActive) {
        m_wasActive = true;
        m_starvedSeconds = 0.0;
        m_engine.setAnalysisEnabled(true);
        m_engine.clearAnalysis();
        m_analyzer.reset();
    }

    const int rate = m_engine.analysisSampleRate();
    applyPendingConfig(rate);
    if (m_analyzer.bands().empty()) {
        return; // no output device: nothing to analyze
    }

    std::size_t pulled = 0;
    for (;;) {
        const std::size_t frames = m_engine.readAnalysisFrames(m_chunk.data(), kChunkFrames);
        if (frames == 0) {
            break;
        }
        m_analyzer.pushStereo(m_chunk.data(), frames);
        pulled += frames;
        if (frames < kChunkFrames) {
            break;
        }
    }

    if (pulled > 0) {
        m_starvedSeconds = 0.0;
    } else {
        m_starvedSeconds += elapsedSeconds;
        // Paused, stopped or stalled: the sound is over, let the window drain and the bars fall.
        if (m_engine.state() != PlaybackState::Playing || m_starvedSeconds > kStarvedSeconds) {
            m_analyzer.pushSilence(
                static_cast<std::size_t>(std::llround(std::max(0.0, elapsedSeconds) * rate)));
        } else {
            return; // a gap between two device buffers: keep the picture
        }
        if (m_analyzer.isSilent()) {
            return; // already at rest: nothing new to publish
        }
    }

    m_analyzer.analyze(elapsedSeconds);
    publish();
}

void SpectrumService::run() {
    using Clock = std::chrono::steady_clock;
    auto last = Clock::now();
    while (!m_quit.load(std::memory_order_acquire)) {
        if (!m_active.load(std::memory_order_acquire) && !m_wasActive) {
            std::unique_lock lock(m_wakeMutex);
            m_wake.wait(lock, [this] {
                return m_quit.load(std::memory_order_acquire) ||
                       m_active.load(std::memory_order_acquire);
            });
            last = Clock::now();
            continue;
        }
        const auto now = Clock::now();
        const std::chrono::duration<double> elapsed = now - last;
        last = now;
        process(elapsed.count());

        std::unique_lock lock(m_wakeMutex);
        m_wake.wait_for(lock, std::chrono::milliseconds(m_options.periodMs),
                        [this] { return m_quit.load(std::memory_order_acquire); });
    }
}

} // namespace pulse::audio

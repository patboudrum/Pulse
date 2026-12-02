#include "audio/AudioEngine.h"

#include "audio/ChannelGains.h"

#include <miniaudio.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <vector>

namespace pulse::audio {

namespace {

constexpr std::size_t kChannels = 2;
/// ~1.4 s at 48 kHz: enough to ride out decoder hiccups without adding audible seek latency.
constexpr std::size_t kRingFrames = 1U << 16;
constexpr std::size_t kChunkFrames = 2048;
/// Analysis tap: ~340 ms at 48 kHz; the analysis thread drains it every 10 ms or so.
constexpr std::size_t kAnalysisFrames = 1U << 14;
/// Fade length for play / pause / seek transitions.
constexpr float kFadeSeconds = 0.01F;
/// When the current track is fully decoded and nothing follows, playback is declared over once no
/// more than this much audio remains in the ring (before that, a successor can still be added).
constexpr std::size_t kSealMs = 50;
/// How long the decoder thread sleeps when its ring is full: the ring holds ~1.4 s, so while
/// playing a check every 20 ms refills it long before it runs dry; while paused, stopped or at
/// the end of the stream nothing drains the ring, and what could change (a seek, a successor, a
/// quit) wakes the thread by itself through `m_wake`.
constexpr std::chrono::milliseconds kRingFullWait{20};
constexpr std::chrono::milliseconds kParkedWait{100};
/// Manual mode (no device: the test, not the sound card, pulls the audio) is drained far faster
/// than real time, so its decoder keeps the short wait it always had.
constexpr std::chrono::milliseconds kManualWait{5};

const char* backendTag(ma_backend backend) {
    switch (backend) {
    case ma_backend_wasapi:
        return "wasapi";
    case ma_backend_dsound:
        return "dsound";
    case ma_backend_winmm:
        return "winmm";
    case ma_backend_coreaudio:
        return "coreaudio";
    case ma_backend_sndio:
        return "sndio";
    case ma_backend_audio4:
        return "audio4";
    case ma_backend_oss:
        return "oss";
    case ma_backend_pulseaudio:
        return "pulse";
    case ma_backend_alsa:
        return "alsa";
    case ma_backend_jack:
        return "jack";
    case ma_backend_aaudio:
        return "aaudio";
    case ma_backend_opensl:
        return "opensl";
    case ma_backend_webaudio:
        return "webaudio";
    case ma_backend_null:
        return "null";
    default:
        break;
    }
    return "other";
}

/// "<backend>:<hex of the platform's device id, without its trailing zero bytes>". The id is only
/// ever compared as text with the ids of the enumerated devices: the bytes are never parsed back
/// into a `ma_device_id`, so a hand-edited preference cannot reach the backend as raw data.
std::string deviceIdText(ma_backend backend, const ma_device_id& id) {
    const auto* bytes = reinterpret_cast<const unsigned char*>(&id);
    std::size_t size = sizeof(ma_device_id);
    while (size > 0 && bytes[size - 1] == 0) {
        --size;
    }
    static constexpr char kDigits[] = "0123456789abcdef";
    std::string text = backendTag(backend);
    text += ':';
    for (std::size_t i = 0; i < size; ++i) {
        text += kDigits[bytes[i] >> 4];
        text += kDigits[bytes[i] & 0x0F];
    }
    return text;
}

} // namespace

struct AudioEngine::Device {
    ma_context context{};
    ma_device device{};
    bool contextInitialised = false;
    bool deviceInitialised = false;
};

/// Trampoline: lets the C callback reach the private `render`.
struct DeviceAccess {
    static void callback(ma_device* device, void* output, const void* /*input*/,
                         ma_uint32 frameCount) {
        auto* engine = static_cast<AudioEngine*>(device->pUserData);
        engine->render(static_cast<float*>(output), frameCount);
    }
};

AudioEngine::AudioEngine(const EngineOptions& options)
    : m_device(std::make_unique<Device>()), m_ring(kRingFrames * kChannels),
      m_analysisRing(kAnalysisFrames * kChannels) {
    if (options.manualSampleRate > 0) {
        m_manual = true;
        m_sampleRate = options.manualSampleRate;
        m_analysisRate.store(m_sampleRate, std::memory_order_release);
        m_equalizer.setSampleRate(m_sampleRate);
        m_ready = true;
        return;
    }
    ma_result result = MA_SUCCESS;
    if (options.useNullBackend) {
        const ma_backend backends[] = {ma_backend_null};
        result = ma_context_init(backends, 1, nullptr, &m_device->context);
    } else {
        result = ma_context_init(nullptr, 0, nullptr, &m_device->context);
    }
    if (result != MA_SUCCESS) {
        m_deviceError = ma_result_description(result);
        return;
    }
    m_device->contextInitialised = true;

    m_ready = openDevice(options.outputDeviceId, m_deviceError);
    if (!m_ready && !options.outputDeviceId.empty()) {
        // The chosen device is gone (or belongs to another backend): play on the default one.
        m_fallback = true;
        m_ready = openDevice({}, m_deviceError);
    }
    if (m_ready) {
        m_deviceError.clear();
    }
}

AudioEngine::~AudioEngine() {
    stopDecoderThread();
    closeDevice();
    if (m_device->contextInitialised) {
        ma_context_uninit(&m_device->context);
    }
}

// --- Output device ----------------------------------------------------------------------------

std::vector<OutputDevice> AudioEngine::outputDevices() {
    std::vector<OutputDevice> devices;
    if (!m_device->contextInitialised) {
        return devices;
    }
    ma_device_info* infos = nullptr;
    ma_uint32 count = 0;
    if (ma_context_get_devices(&m_device->context, &infos, &count, nullptr, nullptr) !=
        MA_SUCCESS) {
        return devices;
    }
    devices.reserve(count);
    for (ma_uint32 i = 0; i < count; ++i) {
        OutputDevice device;
        device.id = deviceIdText(m_device->context.backend, infos[i].id);
        device.name = infos[i].name;
        device.isDefault = infos[i].isDefault != 0;
        devices.push_back(std::move(device));
    }
    return devices;
}

bool AudioEngine::outputLost() const {
    return m_device->deviceInitialised && !m_parked &&
           ma_device_get_state(&m_device->device) != ma_device_state_started;
}

void AudioEngine::parkOutput() {
    if (m_manual || m_parked || !m_device->deviceInitialised || !m_ready) {
        return;
    }
    // The callback serves seek flushes and the decoder thread waits for it: only stop it when
    // nothing is pending (a seek is always requested from this thread, so nothing can start one
    // behind our back).
    if (m_state.load(std::memory_order_acquire) == PlaybackState::Playing || seeking() ||
        m_flushRequest.load(std::memory_order_acquire)) {
        return;
    }
    if (ma_device_stop(&m_device->device) == MA_SUCCESS) { // waits for the callback to return
        m_parked = true;
    }
}

void AudioEngine::ensureOutputRunning() {
    if (!m_parked) {
        return;
    }
    m_parked = false;
    // If it does not start (device gone while parked) the device is not "started" and
    // `outputLost` says so: the controller's recovery takes over.
    (void)ma_device_start(&m_device->device);
}

void AudioEngine::closeDevice() {
    if (m_device->deviceInitialised) {
        ma_device_uninit(&m_device->device); // waits for the callback to return
        m_device->deviceInitialised = false;
    }
}

bool AudioEngine::openDevice(const std::string& id, std::string& error) {
    ma_device_id chosen{};
    bool useChosen = false;
    if (!id.empty()) {
        ma_device_info* infos = nullptr;
        ma_uint32 count = 0;
        if (ma_context_get_devices(&m_device->context, &infos, &count, nullptr, nullptr) ==
            MA_SUCCESS) {
            for (ma_uint32 i = 0; i < count && !useChosen; ++i) {
                if (deviceIdText(m_device->context.backend, infos[i].id) == id) {
                    chosen = infos[i].id;
                    useChosen = true;
                }
            }
        }
        if (!useChosen) {
            error = "output device not found";
            return false;
        }
    }

    ma_device_config config = ma_device_config_init(ma_device_type_playback);
    config.playback.format = ma_format_f32;
    config.playback.channels = kChannels;
    config.playback.pDeviceID = useChosen ? &chosen : nullptr;
    config.sampleRate = 0; // the device's native rate; the decoder resamples to it
    config.dataCallback = &DeviceAccess::callback;
    config.pUserData = this;
    ma_result result = ma_device_init(&m_device->context, &config, &m_device->device);
    if (result != MA_SUCCESS) {
        error = ma_result_description(result);
        return false;
    }
    m_device->deviceInitialised = true;
    m_parked = false;

    // The device keeps running while a file is loaded (silent when paused / stopped): the callback
    // is what services seek flushes, so it must stay alive. `parkOutput` stops it after a long
    // pause, and `ensureOutputRunning` starts it again before anything needs the callback.
    result = ma_device_start(&m_device->device);
    if (result != MA_SUCCESS) {
        error = ma_result_description(result);
        closeDevice();
        return false;
    }
    m_sampleRate = static_cast<int>(m_device->device.sampleRate);
    m_analysisRate.store(m_sampleRate, std::memory_order_release);
    m_equalizer.setSampleRate(m_sampleRate);
    m_deviceId = id;
    return true;
}

AudioEngine::Session AudioEngine::suspend() {
    // No callback may run from here on: the pipeline is rebuilt from scratch.
    closeDevice();
    m_ready = false;

    Session session;
    session.state = m_state.load(std::memory_order_acquire);
    session.needsRewind = m_needsRewind.load();
    session.positionSeconds = positionSeconds(); // still in units of the old sample rate
    joinDecoderThread();
    if (m_hasMedia) {
        // The audio being heard belongs to the finished track, not to the one decoded after it,
        // when the decoder has already moved on to the successor.
        const auto heard = m_currentSerial.load(std::memory_order_acquire);
        const Track& track =
            (m_previous.decoder && m_previous.serial == heard) ? m_previous : m_current;
        session.hasMedia = true;
        session.path = track.path;
        session.serial = track.serial;
    }
    stopDecoderThread(); // forgets the tracks, including the prepared one

    // Leftovers of the old pipeline; nobody else touches them now.
    m_flushRequest.store(false, std::memory_order_relaxed);
    m_ring.discardAll();
    m_boundaries.clear();
    m_state.store(PlaybackState::Stopped, std::memory_order_release);
    m_envelope = 0.0F;
    m_equalizer.reset();
    return session;
}

bool AudioEngine::resume(const Session& session) {
    m_ready = m_manual || m_device->deviceInitialised;
    // Start from the current volume rather than ramping up from the old device's last gain.
    const ChannelGains gains = channelGains(m_volume.load(std::memory_order_relaxed),
                                            m_balance.load(std::memory_order_relaxed));
    m_gainLeft = gains.left;
    m_gainRight = gains.right;
    if (!session.hasMedia) {
        return true;
    }
    OpenResult opened = openDecoder(session.path, m_sampleRate);
    if (!opened.decoder) {
        return false;
    }
    beginTrack(std::move(opened.decoder), session.path, session.serial);
    if (session.positionSeconds > 0.0) {
        auto frame =
            static_cast<std::int64_t>(std::llround(session.positionSeconds * m_sampleRate));
        const auto total = m_totalFrames.load(std::memory_order_relaxed);
        if (total > 0) {
            frame = std::min(frame, total);
        }
        requestSeek(frame);
    }
    m_needsRewind.store(session.needsRewind);
    m_state.store(session.state, std::memory_order_release);
    return true;
}

DeviceResult AudioEngine::setOutputDevice(const std::string& id) {
    DeviceResult result;
    if (m_manual || !m_device->contextInitialised) {
        result.error = "no output device to choose from";
        return result;
    }
    if (m_ready && id == m_deviceId && !outputLost()) {
        m_fallback = false; // choosing the default while a start-up fallback plays on it settles it
        result.ok = true;   // already there
        return result;
    }

    const std::string previous = m_deviceId;
    Session session = suspend();
    bool opened = openDevice(id, result.error);
    if (!opened) {
        // Keep playing somewhere: back to what was in use, else to the system default.
        std::string ignored;
        if (!openDevice(previous, ignored) && !openDevice({}, ignored)) {
            m_deviceError = result.error;
            result.mediaLost = session.hasMedia;
            return result; // no device at all: the engine is not ready until one can be opened
        }
    } else {
        m_deviceError.clear();
    }
    result.ok = opened;
    if (opened) {
        m_fallback = false; // an explicit choice replaces whatever start-up fell back from
    }
    result.mediaLost = !resume(session);
    return result;
}

void AudioEngine::changeManualSampleRate(int sampleRate) {
    if (!m_manual || sampleRate <= 0) {
        return;
    }
    const Session session = suspend();
    m_sampleRate = sampleRate;
    m_analysisRate.store(sampleRate, std::memory_order_release);
    m_equalizer.setSampleRate(sampleRate);
    (void)resume(session);
}

// --- Control thread ---------------------------------------------------------------------------

LoadResult AudioEngine::load(const std::filesystem::path& path) {
    if (!m_ready) {
        return {false, "audio output unavailable: " + m_deviceError, LoadError::DeviceUnavailable,
                0};
    }
    LoadResult result;
    OpenResult opened = openDecoder(path, m_sampleRate);
    if (!opened.decoder) {
        // The current file, if any, is left untouched.
        result.error = std::move(opened.message);
        result.code = opened.error;
        return result;
    }

    beginTrack(std::move(opened.decoder), path, ++m_serialCounter);
    result.ok = true;
    result.serial = m_serialCounter;
    return result;
}

void AudioEngine::beginTrack(std::unique_ptr<IDecoder> decoder, const std::filesystem::path& path,
                             std::uint64_t serial) {
    ensureOutputRunning(); // the decoder thread's first flush needs the callback
    stopDecoderThread();   // also forgets the prepared next track
    m_state.store(PlaybackState::Stopped, std::memory_order_release);
    m_current.totalFrames = decoder->totalFrames();
    m_current.decoder = std::move(decoder);
    m_current.path = path;
    m_current.serial = serial;
    m_totalFrames.store(m_current.totalFrames, std::memory_order_relaxed);
    m_currentSerial.store(serial, std::memory_order_release);
    m_committedSerial.store(serial, std::memory_order_release);
    m_hasMedia = true;
    m_finished.store(false);
    m_needsRewind.store(false);
    m_seekCompleted.store(m_seekRequested.load()); // forget any seek of the previous file
    m_positionFrames.store(0, std::memory_order_relaxed);
    m_eof.store(false, std::memory_order_release);
    m_primed.store(false, std::memory_order_release);
    m_quit.store(false, std::memory_order_release);
    m_thread = std::thread([this] { decodeLoop(); });

    // Wait (bounded) for the first decoded audio so that `play` starts without an initial gap.
    // Without a device (manual mode) this thread is the "callback" the decoder thread waits for.
    float unused = 0.0F;
    for (int i = 0; i < 1000 && !m_primed.load(std::memory_order_acquire); ++i) {
        if (m_manual) {
            render(&unused, 0);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

NextResult AudioEngine::prepareNext(const std::filesystem::path& path) {
    NextResult result;
    if (!m_ready) {
        result.error = "audio output unavailable: " + m_deviceError;
        result.code = LoadError::DeviceUnavailable;
        return result;
    }
    if (!m_hasMedia) {
        result.error = "no current track to follow";
        return result;
    }
    {
        std::lock_guard lock(m_nextMutex);
        if (m_sealed || successorCommitted()) {
            result.status = NextStatus::TooLate;
            return result;
        }
        if (m_next.decoder && m_next.path == path) {
            result.status = NextStatus::Ready;
            result.serial = m_next.serial;
            return result;
        }
    }

    // Opening takes a few milliseconds and must not hold the lock the decoder thread waits on.
    OpenResult opened = openDecoder(path, m_sampleRate);

    std::lock_guard lock(m_nextMutex);
    if (m_sealed || successorCommitted()) { // the decoder thread moved on in the meantime
        result.status = NextStatus::TooLate;
        return result;
    }
    if (!opened.decoder) {
        m_next = {};
        result.error = std::move(opened.message);
        result.code = opened.error;
        return result;
    }
    m_next.totalFrames = opened.decoder->totalFrames();
    m_next.decoder = std::move(opened.decoder);
    m_next.path = path;
    m_next.serial = ++m_serialCounter;
    result.status = NextStatus::Ready;
    result.serial = m_next.serial;
    wakeDecoder(); // a decoder waiting at the end of the current track can move on now
    return result;
}

bool AudioEngine::cancelNext() {
    std::lock_guard lock(m_nextMutex);
    if (successorCommitted()) {
        return false;
    }
    m_next = {};
    return true;
}

void AudioEngine::play() {
    if (!m_hasMedia) {
        return;
    }
    ensureOutputRunning();
    if (m_needsRewind.exchange(false)) {
        requestSeek(0);
    }
    m_state.store(PlaybackState::Playing, std::memory_order_release);
}

void AudioEngine::pause() {
    if (m_state.load(std::memory_order_acquire) == PlaybackState::Playing) {
        m_state.store(PlaybackState::Paused, std::memory_order_release);
    }
}

void AudioEngine::stop() {
    if (!m_hasMedia) {
        return;
    }
    m_state.store(PlaybackState::Stopped, std::memory_order_release);
    m_needsRewind.store(false);
    requestSeek(0);
    m_finished.store(false);
}

void AudioEngine::seek(double seconds) {
    if (!m_hasMedia || m_sampleRate <= 0) {
        return;
    }
    const auto total = m_totalFrames.load(std::memory_order_relaxed);
    auto frame = static_cast<std::int64_t>(std::llround(std::max(0.0, seconds) * m_sampleRate));
    if (total > 0) {
        frame = std::min(frame, total);
    }
    m_needsRewind.store(false);
    requestSeek(frame);
}

void AudioEngine::setVolume(float volume) {
    m_volume.store(std::clamp(volume, 0.0F, 1.0F), std::memory_order_relaxed);
}

void AudioEngine::setBalance(float balance) {
    m_balance.store(std::clamp(balance, -1.0F, 1.0F), std::memory_order_relaxed);
}

double AudioEngine::positionSeconds() const {
    if (m_sampleRate <= 0) {
        return 0.0;
    }
    const auto frames = seeking() ? m_seekTarget.load(std::memory_order_relaxed)
                                  : m_positionFrames.load(std::memory_order_relaxed);
    return static_cast<double>(frames) / m_sampleRate;
}

double AudioEngine::durationSeconds() const {
    if (m_sampleRate <= 0) {
        return 0.0;
    }
    return static_cast<double>(m_totalFrames.load(std::memory_order_relaxed)) / m_sampleRate;
}

void AudioEngine::renderOffline(float* out, std::uint32_t frames) {
    if (m_manual) {
        render(out, frames);
    }
}

void AudioEngine::setEqualizer(const EqualizerSettings& settings) {
    m_equalizerSettings = sanitized(settings);
    m_equalizer.setSettings(m_equalizerSettings);
}

void AudioEngine::setAnalysisEnabled(bool enabled) {
    m_analysisEnabled.store(enabled, std::memory_order_relaxed);
}

std::size_t AudioEngine::readAnalysisFrames(float* dst, std::size_t maxFrames) {
    return m_analysisRing.read(dst, maxFrames * kChannels) / kChannels;
}

void AudioEngine::clearAnalysis() {
    m_analysisRing.discardAll();
}

void AudioEngine::requestSeek(std::int64_t frame) {
    ensureOutputRunning(); // the flush that follows a seek is done by the callback
    {
        // Under the lock so that the decoder thread, deciding at the end of a track whether
        // anything follows, sees either the whole request or none of it.
        std::lock_guard lock(m_nextMutex);
        m_sealed = false; // the track will play again from the new position: a successor can join
        m_seekTarget.store(frame, std::memory_order_relaxed);
        m_seekRequested.fetch_add(1, std::memory_order_release);
    }
    wakeDecoder();
}

void AudioEngine::wakeDecoder() {
    {
        std::lock_guard lock(m_wakeMutex);
    } // pairs with the predicate of the decoder's wait
    m_wake.notify_all();
}

void AudioEngine::joinDecoderThread() {
    if (m_thread.joinable()) {
        m_quit.store(true, std::memory_order_release);
        wakeDecoder();
        m_thread.join();
    }
}

void AudioEngine::stopDecoderThread() {
    joinDecoderThread();
    m_current = {};
    m_previous = {};
    {
        std::lock_guard lock(m_nextMutex);
        m_next = {};
        m_sealed = false;
    }
    m_hasMedia = false;
    m_totalFrames.store(0, std::memory_order_relaxed);
}

// --- Decoder thread ---------------------------------------------------------------------------

void AudioEngine::flushRing(std::int64_t baseFrame) {
    m_flushBase.store(baseFrame, std::memory_order_relaxed);
    m_flushSerial.store(m_current.serial, std::memory_order_relaxed);
    m_flushTotal.store(m_current.totalFrames, std::memory_order_relaxed);
    m_flushRequest.store(true, std::memory_order_release);
    // The callback performs the flush (it is the ring's only reader). It runs every few ms while
    // the device is up; `m_quit` breaks the wait if the device is gone.
    while (m_flushRequest.load(std::memory_order_acquire) &&
           !m_quit.load(std::memory_order_acquire)) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

void AudioEngine::handleSeek(std::uint64_t requested) {
    const auto target = m_seekTarget.load(std::memory_order_relaxed);
    {
        std::lock_guard lock(m_nextMutex);
        if (m_previous.decoder && successorCommitted()) {
            // The decoder already moved on to the next track, but the callback is still playing
            // the end of this one: the seek is inside the previous track. Put the following one
            // back in the "prepared" slot (rewound, it has been read from) and go back.
            m_current.decoder->seek(0);
            m_next = std::move(m_current);
            m_current = std::move(m_previous);
            m_previous = {};
            m_committedSerial.store(m_current.serial, std::memory_order_release);
        }
    }
    // A failed seek (e.g. past an unknown end) is treated as the end of the stream.
    const bool seeked = m_current.decoder->seek(target);
    m_eof.store(!seeked, std::memory_order_release);
    if (!seeked) {
        std::lock_guard lock(m_nextMutex);
        m_sealed = true;
    }
    flushRing(target);
    m_seekCompleted.store(requested, std::memory_order_release);
}

bool AudioEngine::advanceToNextTrack(std::uint64_t handledSeeks, bool& atEnd) {
    std::lock_guard lock(m_nextMutex);
    if (m_seekRequested.load(std::memory_order_acquire) != handledSeeks) {
        return true; // a seek came in: the main loop serves it first (and clears `atEnd`)
    }
    if (!m_next.decoder) {
        // Nothing follows (yet). The decision is postponed until little audio is left to play, so
        // that a successor can still be prepared during the whole of the track's playback, even
        // when it is shorter than the ring buffer and was decoded in one go; pausing never ends it.
        const std::size_t framesLeft = m_ring.readAvailable() / kChannels;
        if (framesLeft > static_cast<std::size_t>(m_sampleRate) * kSealMs / 1000) {
            return false;
        }
        // Sealing under the lock settles the race with `prepareNext`: either it got in before and
        // we take its track, or it is told it is too late.
        m_sealed = true;
        m_eof.store(true, std::memory_order_release);
        atEnd = false;
        return true;
    }
    if (!m_boundaries.hasSpace()) {
        return false; // the callback has not consumed the previous boundaries yet
    }
    m_committedSerial.store(m_next.serial, std::memory_order_release);
    m_boundaries.push({m_ring.writeIndex(), m_next.serial, m_next.totalFrames});
    m_previous = std::move(m_current);
    m_current = std::move(m_next);
    m_next = {};
    atEnd = false;
    return true;
}

void AudioEngine::decodeLoop() {
    std::vector<float> chunk(kChunkFrames * kChannels);
    std::uint64_t handled = m_seekCompleted.load(std::memory_order_acquire);
    bool atEnd = false; // the current track is fully decoded and awaits its successor

    flushRing(0); // start from an empty buffer (position 0)

    while (!m_quit.load(std::memory_order_acquire)) {
        if (m_previous.decoder &&
            m_currentSerial.load(std::memory_order_acquire) == m_current.serial) {
            m_previous = {}; // its audio has been heard: nobody can seek back into it any more
        }

        const auto requested = m_seekRequested.load(std::memory_order_acquire);
        if (requested != handled) {
            handleSeek(requested);
            handled = requested;
            atEnd = false;
            continue;
        }

        if (atEnd) {
            if (!advanceToNextTrack(handled, atEnd)) {
                std::unique_lock lock(m_wakeMutex);
                m_wake.wait_for(lock, std::chrono::milliseconds(5));
            }
            continue;
        }

        const bool eof = m_eof.load(std::memory_order_relaxed);
        if (eof || m_ring.writeAvailable() < chunk.size()) {
            const bool draining =
                !eof && m_state.load(std::memory_order_relaxed) == PlaybackState::Playing;
            std::unique_lock lock(m_wakeMutex);
            // The predicate is read under the lock `wakeDecoder` takes before notifying, so a
            // seek or a quit cannot slip between the check and the wait (a parked thread would
            // otherwise sleep its whole 100 ms).
            const auto wait = m_manual ? kManualWait : (draining ? kRingFullWait : kParkedWait);
            m_wake.wait_for(lock, wait, [&] {
                return m_quit.load(std::memory_order_acquire) ||
                       m_seekRequested.load(std::memory_order_acquire) != handled;
            });
            continue;
        }

        const std::size_t frames = m_current.decoder->read(chunk.data(), kChunkFrames);
        if (frames == 0) {
            atEnd = true;
        } else {
            m_ring.write(chunk.data(), frames * kChannels);
        }
        m_primed.store(true, std::memory_order_release);
    }
}

// --- Real-time thread -------------------------------------------------------------------------

void AudioEngine::render(float* out, std::uint32_t frames) {
    const std::size_t samples = static_cast<std::size_t>(frames) * kChannels;

    if (m_flushRequest.load(std::memory_order_acquire)) {
        // The decoder thread is parked waiting for us, so nothing is being written right now.
        m_ring.discardAll();
        m_boundaries.clear();
        m_equalizer.reset(); // the filters remember audio from before the jump
        m_positionFrames.store(m_flushBase.load(std::memory_order_relaxed),
                               std::memory_order_relaxed);
        m_totalFrames.store(m_flushTotal.load(std::memory_order_relaxed),
                            std::memory_order_relaxed);
        m_currentSerial.store(m_flushSerial.load(std::memory_order_relaxed),
                              std::memory_order_release);
        m_flushRequest.store(false, std::memory_order_release);
    }

    const bool want =
        m_state.load(std::memory_order_acquire) == PlaybackState::Playing && !seeking();

    if (!want && m_envelope <= 0.0F) {
        std::memset(out, 0, samples * sizeof(float));
        return;
    }

    // Read the end-of-stream flag *before* the data: if it was already set, whatever the ring
    // holds now is the last of it.
    const bool eofBeforeRead = m_eof.load(std::memory_order_acquire);
    const std::size_t readStart = m_ring.readIndex();
    const std::size_t got = m_ring.read(out, samples);
    const std::size_t gotFrames = got / kChannels;
    // Equaliser, in front of the tap: the display shows the equalised sound, not the knobs.
    m_equalizer.process(out, gotFrames);
    // Analysis tap: the decoded audio as it is about to be heard, before the gains. A full tap
    // drops the newest frames (`write` copies what fits); nothing here blocks.
    if (got > 0 && m_analysisEnabled.load(std::memory_order_relaxed)) {
        m_analysisRing.write(out, got);
    }
    if (got < samples) {
        std::memset(out + got, 0, (samples - got) * sizeof(float));
        if (want) {
            if (eofBeforeRead) {
                m_state.store(PlaybackState::Stopped, std::memory_order_release);
                m_needsRewind.store(true, std::memory_order_relaxed);
                m_finished.store(true, std::memory_order_release);
            } else {
                m_underruns.fetch_add(1, std::memory_order_relaxed);
            }
        }
    }

    // Position within the track being heard; crossing a track boundary switches to the next one.
    auto position =
        m_positionFrames.load(std::memory_order_relaxed) + static_cast<std::int64_t>(gotFrames);
    const std::size_t readEnd = readStart + got;
    while (const TrackBoundary* boundary = m_boundaries.front()) {
        if (boundary->sampleIndex > readEnd) {
            break;
        }
        position = static_cast<std::int64_t>((readEnd - boundary->sampleIndex) / kChannels);
        m_totalFrames.store(boundary->totalFrames, std::memory_order_relaxed);
        m_currentSerial.store(boundary->serial, std::memory_order_release);
        m_boundaries.pop();
    }
    m_positionFrames.store(position, std::memory_order_relaxed);

    // Volume + balance (ramped across the buffer) and the play / pause fade envelope.
    const ChannelGains target = channelGains(m_volume.load(std::memory_order_relaxed),
                                             m_balance.load(std::memory_order_relaxed));
    const float inv = 1.0F / static_cast<float>(std::max<std::uint32_t>(frames, 1));
    const float stepLeft = (target.left - m_gainLeft) * inv;
    const float stepRight = (target.right - m_gainRight) * inv;
    const float envTarget = want ? 1.0F : 0.0F;
    const float envStep = 1.0F / (kFadeSeconds * static_cast<float>(m_sampleRate));

    for (std::uint32_t i = 0; i < frames; ++i) {
        m_gainLeft += stepLeft;
        m_gainRight += stepRight;
        if (m_envelope < envTarget) {
            m_envelope = std::min(envTarget, m_envelope + envStep);
        } else if (m_envelope > envTarget) {
            m_envelope = std::max(envTarget, m_envelope - envStep);
        }
        out[2 * i] *= m_gainLeft * m_envelope;
        out[2 * i + 1] *= m_gainRight * m_envelope;
    }
    m_gainLeft = target.left;
    m_gainRight = target.right;
}

} // namespace pulse::audio

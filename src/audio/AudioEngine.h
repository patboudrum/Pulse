#pragma once

#include "audio/Decoder.h"
#include "audio/Equalizer.h"
#include "audio/RingBuffer.h"
#include "audio/SpscQueue.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace pulse::audio {

enum class PlaybackState { Stopped, Playing, Paused };

struct EngineOptions {
    /// Use miniaudio's silent "null" backend instead of a real device (tests, headless CI).
    bool useNullBackend = false;
    /// When > 0: no device at all. The engine runs at this sample rate and only produces audio when
    /// the caller asks for it with `renderOffline`, which makes sample-exact tests possible. The
    /// calling thread then plays the role of the device's real-time thread.
    int manualSampleRate = 0;
    /// Output device to open, as returned in `OutputDevice::id`; empty for the system default. A
    /// device that is not there (unplugged, other backend) is not an error: the engine falls back
    /// to the system default and reports it through `outputFallback`.
    std::string outputDeviceId;
};

/// An audio output the user can choose.
struct OutputDevice {
    /// Stable text identifier, "<backend>:<hex>" (e.g. "pulse:616c73615f…"): safe to store in the
    /// preferences, and meaningless to other backends. Never empty (the system default is "").
    std::string id;
    std::string name;       ///< as the platform names it, for display
    bool isDefault = false; ///< the device the system would use for `outputDeviceId() == ""`
};

struct DeviceResult {
    bool ok = false;   ///< the requested device is now in use
    std::string error; ///< English, for logs; set when !ok
    /// Playback had to be rebuilt on the new device but the current file could not be reopened:
    /// nothing is loaded any more (the caller should say so and reload).
    bool mediaLost = false;
};

struct LoadResult {
    bool ok = false;
    std::string error; ///< English, for logs; the UI layer shows a translated message.
    LoadError code = LoadError::None; ///< machine-readable reason, drives that message
    std::uint64_t serial = 0;         ///< identifies the loaded track, see `currentSerial`
};

enum class NextStatus {
    Ready,   ///< the track will start right after the current one
    Failed,  ///< it could not be opened (see `error` / `code`); nothing is queued
    TooLate, ///< the engine has already committed to what follows (or is at the end): unchanged
};

struct NextResult {
    NextStatus status = NextStatus::Failed;
    std::uint64_t serial = 0; ///< valid when Ready
    std::string error;
    LoadError code = LoadError::None;
};

/// Plays audio files through the default output device, one after the other without a gap.
///
/// Threading (see docs/ARCHITECTURE.md §5):
///  - all public functions are called from ONE control thread (the UI thread);
///  - a decoder thread (one per `load`) decodes into a lock-free ring buffer, and moves on to the
///    prepared next track by itself when the current one ends (gapless);
///  - the device's real-time callback drains the ring buffer, applies volume / balance and never
///    allocates, locks or blocks. It also runs the equaliser, in front of the analysis tap.
/// Communication is through atomics (plus one mutex between the control and decoder threads, never
/// touched by the callback); state getters are cheap and safe to poll every frame.
class AudioEngine {
public:
    explicit AudioEngine(const EngineOptions& options = {});
    ~AudioEngine();
    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    /// False when no output device could be opened (see `deviceError`); every other call is then a
    /// harmless no-op and `load` fails.
    [[nodiscard]] bool isReady() const { return m_ready; }
    [[nodiscard]] const std::string& deviceError() const { return m_deviceError; }
    /// Output sample rate in Hz (0 when not ready).
    [[nodiscard]] int sampleRate() const { return m_sampleRate; }

    /// The playback devices of the platform (enumerated now: call it when a device list is about to
    /// be shown, not every frame). Empty when the backend cannot enumerate.
    [[nodiscard]] std::vector<OutputDevice> outputDevices();
    /// Identifier of the device in use; empty when following the system default.
    [[nodiscard]] const std::string& outputDeviceId() const { return m_deviceId; }
    /// True when `EngineOptions::outputDeviceId` named a device that could not be opened and the
    /// system default is used instead.
    [[nodiscard]] bool outputFallback() const { return m_fallback; }
    /// True when the device in use stopped by itself (unplugged, server gone). Poll it while
    /// playing; the answer to it is `setOutputDevice("")`.
    [[nodiscard]] bool outputLost() const;
    /// Stops the output device while nothing is played (paused, stopped, no file), so that the
    /// sound server and this process stop waking up for silence (≈ 1-2 % of a core on PipeWire /
    /// PulseAudio). Call it once the pause has lasted a while (the fade-out is long over); it does
    /// nothing while playing or while a seek is being served. The device starts again by itself
    /// on `play`, `seek`, `stop` and `load` (a few ms), so nothing else needs to know. Control
    /// thread only. No effect without a device.
    void parkOutput();
    /// True while the device is stopped by `parkOutput` (not a loss: `outputLost` is false).
    [[nodiscard]] bool outputParked() const { return m_parked; }
    /// Switches to @p id (empty: system default), also while playing. The track being heard keeps
    /// its identity (`currentSerial`), position and play / pause state; it is reopened at the new
    /// device's sample rate. A track prepared with `prepareNext` is forgotten (prepare it again).
    /// Playback pauses for a short moment. If the device cannot be opened the previous one (or the
    /// system default) is restored and `ok` is false. Not available without a device.
    DeviceResult setOutputDevice(const std::string& id);

    /// Loads @p path, replacing the current file (and any prepared next one) only on success. The
    /// engine is left stopped at the start of the new file. Blocks briefly (opens the file, reads
    /// its header and waits for the first decoded audio) so that `play` can start instantly.
    LoadResult load(const std::filesystem::path& path);

    /// Prepares the track that must follow the current one without a gap, replacing a previously
    /// prepared one. Opens the file on the calling thread (a few ms). The decoder starts on it as
    /// soon as the current file is fully decoded, up to ~1.4 s before it is heard. Once it has,
    /// or when the current file has already been decoded to its end without a successor, the call
    /// returns `TooLate` and changes nothing. Preparing the same file again is free. A failure
    /// also discards a previously prepared track.
    NextResult prepareNext(const std::filesystem::path& path);
    /// Drops the prepared next track. False when it is too late (the decoder already moved on to
    /// it); true when nothing will follow the current file.
    bool cancelNext();
    /// Identifies the track being heard: changes when playback crosses into the prepared next
    /// track, and on every `load`. 0 before the first load. Compare it with the `serial` returned
    /// by `load` / `prepareNext`.
    [[nodiscard]] std::uint64_t currentSerial() const {
        return m_currentSerial.load(std::memory_order_acquire);
    }

    void
    play(); ///< From Stopped: starts at 0 (or resumes after a natural end); from Paused: resumes.
    void pause();
    void stop(); ///< Stops and rewinds the current track to 0.
    /// Seeks to @p seconds (clamped to the file). Allowed in every state.
    void seek(double seconds);

    /// Master volume, linear 0..1 (clamped). Changes are ramped to avoid clicks.
    void setVolume(float volume);
    /// Stereo balance, -1 (left) .. +1 (right) (clamped).
    void setBalance(float balance);
    [[nodiscard]] float volume() const { return m_volume.load(std::memory_order_relaxed); }
    [[nodiscard]] float balance() const { return m_balance.load(std::memory_order_relaxed); }

    [[nodiscard]] bool hasMedia() const { return m_hasMedia; }
    [[nodiscard]] PlaybackState state() const { return m_state.load(std::memory_order_acquire); }
    /// Playback position in seconds, within the track being heard. During a seek, already reports
    /// the requested target.
    [[nodiscard]] double positionSeconds() const;
    /// Length in seconds of the track being heard; 0 when unknown or nothing is loaded.
    [[nodiscard]] double durationSeconds() const;
    /// True from a seek request until the audio of the new position is ready (output is silent).
    [[nodiscard]] bool seeking() const {
        return m_seekRequested.load(std::memory_order_acquire) !=
               m_seekCompleted.load(std::memory_order_acquire);
    }

    /// True once after the last track played to its natural end (state is then Stopped, the
    /// position stays at the end until `stop` / `play` / `seek`). Not raised while a prepared
    /// next track keeps playback going.
    [[nodiscard]] bool consumeFinished() { return m_finished.exchange(false); }
    /// Number of times the device ran out of decoded audio while playing (diagnostics).
    [[nodiscard]] std::uint64_t underrunCount() const {
        return m_underruns.load(std::memory_order_relaxed);
    }

    // --- Equaliser (phase 4.1) ----------------------------------------------------------------

    /// Sets the equaliser (ten bands + preamp, see `Equalizer`). Gains are clamped to +/-20 dB. It
    /// acts on the sound before the analysis tap and before volume and balance, so the spectrum
    /// shows the equalised sound and the volume knob does not change the equalisation. Changes are
    /// ramped (no clicks) and kept across tracks and output-device changes.
    void setEqualizer(const EqualizerSettings& settings);
    /// What `setEqualizer` last stored, after clamping.
    [[nodiscard]] const EqualizerSettings& equalizer() const { return m_equalizerSettings; }

    // --- Analysis tap (phase 2.5) ----------------------------------------------------------------

    /// Switches the analysis tap on or off. Off (the default) the device callback copies nothing,
    /// so an engine nobody analyses pays nothing. Callable from the control thread.
    void setAnalysisEnabled(bool enabled);
    /// Takes up to @p maxFrames stereo frames (interleaved) of what the device callback has played
    /// since the last call, *before* volume, balance and the play / pause fade: the picture does
    /// not move with the volume knob. Meant for ONE analysis thread. When it falls too far behind
    /// the newest frames are dropped. Returns the number of frames written to @p dst.
    std::size_t readAnalysisFrames(float* dst, std::size_t maxFrames);
    /// Drops what the tap holds (analysis thread; call it after enabling the tap).
    void clearAnalysis();
    /// Sample rate of the frames `readAnalysisFrames` returns (changes when the output device
    /// does); 0 when there is no output. Safe from any thread.
    [[nodiscard]] int analysisSampleRate() const {
        return m_analysisRate.load(std::memory_order_acquire);
    }

    /// Produces @p frames stereo frames exactly like the device callback would. Only for engines
    /// created with `EngineOptions::manualSampleRate`; ignored otherwise.
    void renderOffline(float* out, std::uint32_t frames);
    /// Manual engines only: behaves as if the output device had been replaced by one running at
    /// @p sampleRate (what `setOutputDevice` does to playback, minus the device itself).
    void changeManualSampleRate(int sampleRate);

private:
    struct Device; // miniaudio context + device, hidden from this header
    friend struct DeviceAccess;

    /// A decoder with what the engine needs to know about its file.
    struct Track {
        std::unique_ptr<IDecoder> decoder;
        std::filesystem::path path;
        std::uint64_t serial = 0;
        std::int64_t totalFrames = 0;
    };
    /// "From ring position `sampleIndex` on, the audio belongs to track `serial`."
    struct TrackBoundary {
        std::size_t sampleIndex = 0;
        std::uint64_t serial = 0;
        std::int64_t totalFrames = 0;
    };

    /// What must survive a change of output device.
    struct Session {
        bool hasMedia = false;
        std::filesystem::path path; ///< the track being heard
        std::uint64_t serial = 0;
        double positionSeconds = 0.0;
        PlaybackState state = PlaybackState::Stopped;
        bool needsRewind = false;
    };

    bool openDevice(const std::string& id, std::string& error);
    void closeDevice();
    Session suspend();
    [[nodiscard]] bool resume(const Session& session);
    void beginTrack(std::unique_ptr<IDecoder> decoder, const std::filesystem::path& path,
                    std::uint64_t serial);
    void joinDecoderThread();

    void render(float* out, std::uint32_t frames); // real-time thread
    void decodeLoop();                             // decoder thread
    /// Starts the device again if `parkOutput` stopped it. Control thread; call before anything
    /// that needs the real-time callback to run (it also serves seek flushes).
    void ensureOutputRunning();
    /// Wakes the decoder thread out of its sleep (after its predicate's inputs changed).
    void wakeDecoder();
    void requestSeek(std::int64_t frame);
    void flushRing(std::int64_t baseFrame); // decoder thread: waits for the callback to flush
    void handleSeek(std::uint64_t requested);
    [[nodiscard]] bool advanceToNextTrack(std::uint64_t handledSeeks, bool& atEnd);
    void stopDecoderThread();
    /// True while the decoder has moved on to the next track but the callback is still playing
    /// (or about to play) the end of the previous one.
    [[nodiscard]] bool successorCommitted() const {
        return m_committedSerial.load(std::memory_order_acquire) !=
               m_currentSerial.load(std::memory_order_acquire);
    }

    std::unique_ptr<Device> m_device;
    bool m_ready = false;
    bool m_manual = false;
    bool m_fallback = false;
    std::string m_deviceError;
    std::string m_deviceId; ///< device in use ("" = system default)
    int m_sampleRate = 0;

    // Media (written by the control thread while the decoder thread is stopped).
    std::thread m_thread;
    bool m_hasMedia = false;
    bool m_parked = false; ///< the device is stopped on purpose (`parkOutput`); control thread
    std::atomic<std::int64_t> m_totalFrames{0}; ///< of the track being heard
    std::uint64_t m_serialCounter = 0;          ///< control thread: source of track serials

    // Tracks. `m_current` and `m_previous` belong to the decoder thread (the control thread only
    // touches them while that thread is stopped). `m_next`, `m_sealed` and the commit protocol are
    // guarded by `m_nextMutex`; the real-time callback never takes it.
    Track m_current;  ///< being decoded
    Track m_previous; ///< fully decoded, its audio may still be in the ring (kept for seeks)
    std::mutex m_nextMutex;
    Track m_next;          ///< prepared by the control thread, taken by the decoder thread
    bool m_sealed = false; ///< current track ended with nothing prepared: playback will end
    std::atomic<std::uint64_t> m_currentSerial{0};   ///< track being heard (callback / flush)
    std::atomic<std::uint64_t> m_committedSerial{0}; ///< track being decoded (decoder thread)
    SpscQueue<TrackBoundary, 8> m_boundaries;        ///< decoder thread -> callback

    // Control thread -> real-time thread.
    std::atomic<PlaybackState> m_state{PlaybackState::Stopped};
    std::atomic<float> m_volume{1.0F};
    std::atomic<float> m_balance{0.0F};

    // Seek protocol: the control thread publishes a target and bumps `m_seekRequested`; the decoder
    // thread seeks, asks the callback to flush the ring buffer, then sets `m_seekCompleted`. The
    // callback outputs silence while the two counters differ. The flush also tells the callback
    // which track the new position belongs to.
    std::atomic<std::int64_t> m_seekTarget{0};
    std::atomic<std::uint64_t> m_seekRequested{0};
    std::atomic<std::uint64_t> m_seekCompleted{0};
    std::atomic<bool> m_flushRequest{false};
    std::atomic<std::int64_t> m_flushBase{0};
    std::atomic<std::uint64_t> m_flushSerial{0};
    std::atomic<std::int64_t> m_flushTotal{0};

    // Decoder thread <-> real-time thread.
    RingBuffer m_ring;
    std::atomic<bool> m_eof{false};
    std::atomic<bool> m_primed{false}; ///< first decoded audio is in the ring (or end of stream)
    std::atomic<bool> m_quit{false};
    std::condition_variable m_wake;
    std::mutex m_wakeMutex;

    // Real-time thread -> control thread.
    std::atomic<std::int64_t> m_positionFrames{0};
    std::atomic<bool> m_finished{false};
    std::atomic<bool> m_needsRewind{false};
    std::atomic<std::uint64_t> m_underruns{0};

    // Equaliser: configured by the control thread, run by the real-time thread (see `Equalizer`).
    Equalizer m_equalizer;
    EqualizerSettings m_equalizerSettings; ///< control thread's copy, for the getter

    // Analysis tap: real-time thread (producer) -> analysis thread (consumer).
    RingBuffer m_analysisRing;
    std::atomic<bool> m_analysisEnabled{false};
    std::atomic<int> m_analysisRate{0}; ///< mirror of `m_sampleRate`, readable from any thread

    // Touched by the real-time callback only.
    float m_gainLeft = 0.0F;
    float m_gainRight = 0.0F;
    float m_envelope = 0.0F; ///< 0..1 fade used for click-free play / pause / seek
};

} // namespace pulse::audio

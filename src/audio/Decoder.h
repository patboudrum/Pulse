#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

namespace pulse::audio {

/// Source of decoded audio: always interleaved **stereo float32** at a sample rate chosen by the
/// caller (the decoder converts channels and resamples). Used from the decoder thread only.
///
/// Implementations: FFmpeg (every format, preferred) and miniaudio's built-in WAV / FLAC / MP3
/// decoders (fallback if FFmpeg cannot open a file).
class IDecoder {
public:
    virtual ~IDecoder() = default;

    /// Reads up to @p frames stereo frames into @p out. Returns the number of frames read; 0 means
    /// end of stream (or an unrecoverable error).
    virtual std::size_t read(float* out, std::size_t frames) = 0;

    /// Moves to @p frame (in output frames). Returns false on failure.
    virtual bool seek(std::int64_t frame) = 0;

    /// Length in output frames; 0 when unknown.
    [[nodiscard]] virtual std::int64_t totalFrames() const = 0;
};

/// Why a file could not be loaded. The UI maps each value to a translated message.
enum class LoadError {
    None,
    DeviceUnavailable, ///< no audio output device
    NotFound,          ///< path does not exist
    Unreadable,        ///< exists but is not a regular file, or cannot be read (permissions)
    Unsupported,       ///< empty, damaged, unknown format or codec
    NoAudio,           ///< a valid container without any audio stream (image, video-only…)
};

struct OpenResult {
    std::unique_ptr<IDecoder> decoder; ///< null on failure
    LoadError error = LoadError::None;
    std::string message; ///< English, for logs / diagnostics
};

/// Opens @p path with the best available decoder, producing stereo float32 at @p sampleRate. Never
/// throws; every failure is reported through the result.
[[nodiscard]] OpenResult openDecoder(const std::filesystem::path& path, int sampleRate);

/// FFmpeg implementation (Ogg/Vorbis, Opus, AAC/M4A, WMA, ALAC, APE, … and WAV / FLAC / MP3).
/// Only the `file` protocol is allowed: a path can never turn into a network request.
[[nodiscard]] OpenResult openFfmpegDecoder(const std::filesystem::path& path, int sampleRate);

/// miniaudio implementation (WAV / FLAC / MP3 only). Returns null and fills @p error on failure.
[[nodiscard]] std::unique_ptr<IDecoder> openMiniaudioDecoder(const std::filesystem::path& path,
                                                             int sampleRate, std::string& error);

} // namespace pulse::audio

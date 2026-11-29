#pragma once

#include <atomic>
#include <filesystem>
#include <optional>
#include <vector>

namespace pulse::audio {

/// The loudness of a whole track along its length, for a waveform display: `peaks[i]` is the
/// largest absolute sample (either channel) in the i-th equal slice of the track, normalised so
/// that the loudest slice is 1 (an entirely silent track stays 0).
struct Waveform {
    std::vector<float> peaks;
    double durationSeconds = 0.0; ///< what was decoded, not what the tags announced
};

/// What `analyzeWaveform` may spend: the decoding rate (peaks do not need more than a few kHz) and
/// the longest track it accepts (a longer one — a radio recording, a day-long mix — is refused
/// rather than decoded for minutes).
inline constexpr int kWaveformSampleRate = 8000;
inline constexpr double kWaveformMaxSeconds = 4.0 * 3600.0;
inline constexpr std::size_t kWaveformDefaultBuckets = 2000;

/// Decodes @p path from end to end and reduces it to at most @p maxBuckets peaks (fewer for a very
/// short track: never more than one per 32 ms). Reads the file as it is, so it is as slow as
/// decoding it (a few seconds for an hour of audio): call it from a worker thread. @p cancel, when
/// not null, is looked at between two reads: once it is set the function gives up at once.
///
/// Returns nothing when the file cannot be decoded, holds no audio, is longer than
/// `kWaveformMaxSeconds`, or the analysis was cancelled. Never throws. The slices are cut from what
/// was actually decoded, so a header that lies about the length (VBR MP3 estimates) does not shift
/// the picture.
[[nodiscard]] std::optional<Waveform>
analyzeWaveform(const std::filesystem::path& path, std::size_t maxBuckets = kWaveformDefaultBuckets,
                const std::atomic<bool>* cancel = nullptr);

/// The reduction `analyzeWaveform` ends with, on its own: @p blockPeaks (one absolute peak per
/// equal block of decoded audio) is cut into at most @p maxBuckets equal slices, each keeping the
/// largest of its blocks, and normalised so the loudest slice is 1. Fewer blocks than buckets:
/// one slice per block. Empty in, empty out.
[[nodiscard]] std::vector<float> reduceToPeaks(const std::vector<float>& blockPeaks,
                                               std::size_t maxBuckets);

} // namespace pulse::audio

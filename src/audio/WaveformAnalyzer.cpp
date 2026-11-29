#include "audio/WaveformAnalyzer.h"

#include "audio/Decoder.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace pulse::audio {

namespace {

/// 32 ms at the analysis rate: the finest picture the display could ask for is about one bar per
/// 30 ms on a track of a few minutes.
constexpr std::size_t kBlockFrames = 256;
constexpr std::size_t kReadFrames = 4096; // a multiple of the block: a read never ends mid-block
static_assert(kReadFrames % kBlockFrames == 0);

} // namespace

std::vector<float> reduceToPeaks(const std::vector<float>& blockPeaks, std::size_t maxBuckets) {
    std::vector<float> out;
    const std::size_t blocks = blockPeaks.size();
    if (blocks == 0 || maxBuckets == 0) {
        return out;
    }
    const std::size_t buckets = std::min(blocks, maxBuckets);
    out.reserve(buckets);
    float loudest = 0.0F;
    for (std::size_t i = 0; i < buckets; ++i) {
        // Slice i takes blocks [i * blocks / buckets, (i + 1) * blocks / buckets): never empty,
        // and together they cover every block once.
        const std::size_t first = i * blocks / buckets;
        const std::size_t last = std::max(first + 1, (i + 1) * blocks / buckets);
        float peak = 0.0F;
        for (std::size_t b = first; b < last && b < blocks; ++b) {
            peak = std::max(peak, blockPeaks[b]);
        }
        out.push_back(peak);
        loudest = std::max(loudest, peak);
    }
    if (loudest > 0.0F) {
        for (float& v : out) {
            v = std::min(1.0F, v / loudest);
        }
    }
    return out;
}

std::optional<Waveform> analyzeWaveform(const std::filesystem::path& path, std::size_t maxBuckets,
                                        const std::atomic<bool>* cancel) {
    const auto cancelled = [cancel] {
        return cancel != nullptr && cancel->load(std::memory_order_relaxed);
    };
    if (cancelled()) {
        return std::nullopt;
    }
    OpenResult opened = openDecoder(path, kWaveformSampleRate);
    if (!opened.decoder) {
        return std::nullopt;
    }

    const auto maxFrames = static_cast<std::size_t>(kWaveformMaxSeconds * kWaveformSampleRate);
    std::vector<float> blockPeaks;
    // A length that is known sizes the vector at once (and one that lies costs nothing worse).
    if (const std::int64_t total = opened.decoder->totalFrames(); total > 0) {
        blockPeaks.reserve(
            std::min<std::size_t>(static_cast<std::size_t>(total), maxFrames) / kBlockFrames + 1);
    }

    std::vector<float> buffer(kReadFrames * 2);
    std::size_t frames = 0;
    float blockPeak = 0.0F;
    std::size_t inBlock = 0;
    while (true) {
        if (cancelled()) {
            return std::nullopt;
        }
        const std::size_t n = opened.decoder->read(buffer.data(), kReadFrames);
        if (n == 0) {
            break;
        }
        frames += n;
        if (frames > maxFrames) {
            return std::nullopt;
        }
        for (std::size_t i = 0; i < n; ++i) {
            const float l = std::abs(buffer[2 * i]);
            const float r = std::abs(buffer[2 * i + 1]);
            // NaN (a broken decoder) compares false: it is dropped, not propagated.
            blockPeak = std::max(blockPeak, std::max(l, r));
            if (++inBlock == kBlockFrames) {
                blockPeaks.push_back(std::min(blockPeak, 1.0F));
                blockPeak = 0.0F;
                inBlock = 0;
            }
        }
    }
    if (inBlock > 0) {
        blockPeaks.push_back(std::min(blockPeak, 1.0F)); // the last, shorter block
    }
    if (blockPeaks.empty()) {
        return std::nullopt; // nothing decoded: no audio
    }

    Waveform result;
    result.peaks = reduceToPeaks(blockPeaks, maxBuckets);
    result.durationSeconds = static_cast<double>(frames) / kWaveformSampleRate;
    return result;
}

} // namespace pulse::audio

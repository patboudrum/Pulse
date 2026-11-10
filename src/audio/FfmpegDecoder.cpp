#include "audio/Decoder.h"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/channel_layout.h>
#include <libavutil/dict.h>
#include <libavutil/error.h>
#include <libavutil/log.h>
#include <libavutil/mathematics.h>
#include <libavutil/samplefmt.h>
#include <libswresample/swresample.h>
}

namespace pulse::audio {

namespace {

constexpr std::size_t kChannels = 2;
/// Consecutive undecodable packets / frames tolerated before the stream is considered over. A
/// damaged file then plays what is readable instead of failing outright or looping forever.
constexpr int kMaxConsecutiveErrors = 200;

struct FormatDeleter {
    void operator()(AVFormatContext* context) const { avformat_close_input(&context); }
};
struct CodecDeleter {
    void operator()(AVCodecContext* context) const { avcodec_free_context(&context); }
};
struct PacketDeleter {
    void operator()(AVPacket* packet) const { av_packet_free(&packet); }
};
struct FrameDeleter {
    void operator()(AVFrame* frame) const { av_frame_free(&frame); }
};
struct SwrDeleter {
    void operator()(SwrContext* context) const { swr_free(&context); }
};

/// FFmpeg wants UTF-8 paths on every platform (on Windows it converts to UTF-16 itself).
std::string toUtf8(const std::filesystem::path& path) {
#ifdef _WIN32
    const std::u8string text = path.u8string();
    return {reinterpret_cast<const char*>(text.data()), text.size()};
#else
    return path.string(); // POSIX file names are raw bytes: pass them through untouched
#endif
}

class FfmpegDecoder final : public IDecoder {
public:
    explicit FfmpegDecoder(int sampleRate) : m_rate(sampleRate) {}
    FfmpegDecoder(const FfmpegDecoder&) = delete;
    FfmpegDecoder& operator=(const FfmpegDecoder&) = delete;
    ~FfmpegDecoder() override { av_channel_layout_uninit(&m_inLayout); }

    /// Opens (or reopens) @p path from the start; also used to rewind.
    OpenResult open(const std::filesystem::path& path);

    std::size_t read(float* out, std::size_t frames) override {
        if (m_limit > 0) {
            // Gapless: nothing past the length the container declares (encoder padding).
            if (m_position >= m_limit) {
                return 0;
            }
            frames = std::min<std::size_t>(frames, static_cast<std::size_t>(m_limit - m_position));
        }
        std::size_t done = 0;
        while (done < frames) {
            if (m_pendingPos >= m_pending.size()) {
                m_pending.clear();
                m_pendingPos = 0;
                if (!decodeNext()) {
                    break;
                }
                continue; // the decoded frame may have been skipped entirely (after a seek)
            }
            const std::size_t available = (m_pending.size() - m_pendingPos) / kChannels;
            const std::size_t count = std::min(available, frames - done);
            std::memcpy(out + done * kChannels, m_pending.data() + m_pendingPos,
                        count * kChannels * sizeof(float));
            m_pendingPos += count * kChannels;
            done += count;
        }
        m_position += static_cast<std::int64_t>(done);
        return done;
    }

    bool seek(std::int64_t frame) override {
        frame = std::max<std::int64_t>(frame, 0);
        if (frame == 0) {
            // Rewinding (stop, repeat, restart) reopens the file: container timestamps right after
            // a seek are unreliable for several formats (Ogg, ASF), whereas a fresh start is exact
            // and identical to the first playback. Opening costs a few milliseconds.
            return open(m_path).error == LoadError::None;
        }
        const AVStream* stream = m_format->streams[m_stream];
        const std::int64_t target =
            m_origin + av_rescale_q(frame, AVRational{1, m_rate}, stream->time_base);

        int result = av_seek_frame(m_format.get(), m_stream, target, AVSEEK_FLAG_BACKWARD);
        if (result < 0 && frame == 0 && m_format->pb != nullptr) {
            // Formats without timestamp seeking (raw ADTS…) can still be rewound byte-wise.
            result = avio_seek(m_format->pb, 0, SEEK_SET) >= 0 ? 0 : -1;
            if (result == 0) {
                avformat_flush(m_format.get());
            }
        }
        if (result < 0) {
            return false;
        }
        avcodec_flush_buffers(m_codec.get());
        m_swr.reset();
        m_pending.clear();
        m_pendingPos = 0;
        m_draining = false;
        m_done = false;
        m_errors = 0;
        // Seeking lands on or before the target (for some formats, well before it): the first
        // decoded frame tells where, and the surplus is dropped so that playback resumes at the
        // requested frame. Also done for frame 0, e.g. to drop an Opus pre-skip.
        m_seekTarget = frame;
        m_aligning = true;
        m_skip = 0;
        m_position = frame;
        return true;
    }

    [[nodiscard]] std::int64_t totalFrames() const override { return m_totalFrames; }

private:
    void reset();

    /// Decodes one more frame into `m_pending`. Returns false at the end of the stream; true means
    /// "progress was made" (`m_pending` may still be empty if the frame was skipped).
    bool decodeNext() {
        while (!m_done) {
            const int result = avcodec_receive_frame(m_codec.get(), m_frame.get());
            if (result == 0) {
                m_errors = 0;
                convert(m_frame.get());
                av_frame_unref(m_frame.get());
                return true;
            }
            if (result == AVERROR_EOF) {
                m_done = true;
                flushResampler();
                return !m_pending.empty();
            }
            if (result == AVERROR(EAGAIN)) {
                if (m_draining) {
                    m_done = true;
                    break;
                }
                feed();
                continue;
            }
            // The decoder rejected some data: carry on with the next packet, within limits.
            if (++m_errors > kMaxConsecutiveErrors) {
                m_done = true;
            }
        }
        return false;
    }

    /// Sends the next packet of the audio stream to the decoder, or the end-of-stream marker.
    void feed() {
        int bad = 0;
        while (true) {
            if (av_read_frame(m_format.get(), m_packet.get()) < 0) {
                avcodec_send_packet(m_codec.get(), nullptr); // end of file or unrecoverable read
                m_draining = true;
                return;
            }
            if (m_packet->stream_index != m_stream) {
                av_packet_unref(m_packet.get());
                continue;
            }
            const int result = avcodec_send_packet(m_codec.get(), m_packet.get());
            av_packet_unref(m_packet.get());
            if (result == 0) {
                return;
            }
            if (++bad > kMaxConsecutiveErrors) { // too much garbage in a row: stop here
                avcodec_send_packet(m_codec.get(), nullptr);
                m_draining = true;
                return;
            }
        }
    }

    /// (Re)creates the resampler whenever the decoded format differs from the previous one.
    bool ensureResampler(const AVFrame* frame) {
        AVChannelLayout layout{};
        if (frame->ch_layout.nb_channels > 0 && frame->ch_layout.order != AV_CHANNEL_ORDER_UNSPEC) {
            av_channel_layout_copy(&layout, &frame->ch_layout);
        } else if (frame->ch_layout.nb_channels > 0) {
            av_channel_layout_default(&layout, frame->ch_layout.nb_channels);
        } else {
            return false;
        }
        if (frame->sample_rate <= 0) {
            av_channel_layout_uninit(&layout);
            return false;
        }

        if (m_swr && m_inFormat == frame->format && m_inRate == frame->sample_rate &&
            av_channel_layout_compare(&m_inLayout, &layout) == 0) {
            av_channel_layout_uninit(&layout);
            return true;
        }

        AVChannelLayout stereo{};
        av_channel_layout_default(&stereo, 2);
        SwrContext* raw = nullptr;
        const int allocated = swr_alloc_set_opts2(&raw, &stereo, AV_SAMPLE_FMT_FLT, m_rate, &layout,
                                                  static_cast<AVSampleFormat>(frame->format),
                                                  frame->sample_rate, 0, nullptr);
        av_channel_layout_uninit(&stereo);
        if (allocated < 0 || swr_init(raw) < 0) {
            swr_free(&raw);
            av_channel_layout_uninit(&layout);
            return false;
        }
        m_swr.reset(raw);
        m_inFormat = frame->format;
        m_inRate = frame->sample_rate;
        av_channel_layout_uninit(&m_inLayout);
        m_inLayout = layout; // takes ownership
        return true;
    }

    void convert(const AVFrame* frame) {
        if (frame->nb_samples <= 0) {
            return;
        }
        if (!ensureResampler(frame)) {
            m_done = true; // a frame we cannot interpret: end the stream rather than guess
            return;
        }
        const std::int64_t pts = frameTimestamp(frame);
        if (!m_originKnown) {
            // Timestamps are only meaningful relative to the first frame decoded sequentially:
            // Ogg starts at a few samples in, ASF at its pre-roll, and so on.
            m_origin = pts != AV_NOPTS_VALUE ? pts : 0;
            m_originKnown = true;
        }
        if (m_aligning) {
            alignAfterSeek(pts);
        }
        const int capacity = swr_get_out_samples(m_swr.get(), frame->nb_samples);
        if (capacity <= 0) {
            return;
        }
        m_scratch.resize(static_cast<std::size_t>(capacity) * kChannels);
        std::uint8_t* output[1] = {reinterpret_cast<std::uint8_t*>(m_scratch.data())};
        const int produced =
            swr_convert(m_swr.get(), output, capacity,
                        const_cast<const std::uint8_t**>(frame->extended_data), frame->nb_samples);
        if (produced > 0) {
            append(produced);
        }
    }

    void flushResampler() {
        if (!m_swr) {
            return;
        }
        // Drain what the resampler still buffers (its filter tail).
        const int capacity = swr_get_out_samples(m_swr.get(), 0);
        if (capacity <= 0) {
            return;
        }
        m_scratch.resize(static_cast<std::size_t>(capacity) * kChannels);
        std::uint8_t* output[1] = {reinterpret_cast<std::uint8_t*>(m_scratch.data())};
        const int produced = swr_convert(m_swr.get(), output, capacity, nullptr, 0);
        if (produced > 0) {
            append(produced);
        }
    }

    static std::int64_t frameTimestamp(const AVFrame* frame) {
        return frame->best_effort_timestamp != AV_NOPTS_VALUE ? frame->best_effort_timestamp
                                                              : frame->pts;
    }

    /// Computes how many leading output frames to drop so that decoding resumes at `m_seekTarget`.
    void alignAfterSeek(std::int64_t pts) {
        m_aligning = false;
        if (pts == AV_NOPTS_VALUE) {
            return;
        }
        const AVStream* stream = m_format->streams[m_stream];
        const std::int64_t startFrame =
            av_rescale_q(pts - m_origin, stream->time_base, AVRational{1, m_rate});
        m_skip = std::max<std::int64_t>(m_seekTarget - startFrame, 0);
    }

    /// Appends `count` converted frames from the scratch buffer, honouring a pending seek skip.
    void append(int count) {
        std::int64_t first = 0;
        if (m_skip > 0) {
            first = std::min<std::int64_t>(m_skip, count);
            m_skip -= first;
        }
        const float* begin = m_scratch.data() + static_cast<std::size_t>(first) * kChannels;
        const float* end = m_scratch.data() + static_cast<std::size_t>(count) * kChannels;
        m_pending.insert(m_pending.end(), begin, end);
    }

    int m_rate;
    std::filesystem::path m_path;
    std::unique_ptr<AVFormatContext, FormatDeleter> m_format;
    std::unique_ptr<AVCodecContext, CodecDeleter> m_codec;
    std::unique_ptr<AVPacket, PacketDeleter> m_packet;
    std::unique_ptr<AVFrame, FrameDeleter> m_frame;
    std::unique_ptr<SwrContext, SwrDeleter> m_swr;
    int m_stream = -1;
    std::int64_t m_totalFrames = 0;

    // Format the resampler was configured for (frames may change format mid-stream).
    int m_inFormat = AV_SAMPLE_FMT_NONE;
    int m_inRate = 0;
    AVChannelLayout m_inLayout{};

    std::vector<float> m_scratch; ///< resampler output
    std::vector<float> m_pending; ///< converted audio not yet handed to the caller
    std::size_t m_pendingPos = 0;
    bool m_draining = false; ///< end-of-stream marker sent to the codec
    bool m_done = false;     ///< nothing more will be produced
    int m_errors = 0;

    std::int64_t m_position = 0; ///< output frames delivered so far (the stream position)
    std::int64_t m_limit = 0;    ///< when > 0, the stream ends after this many frames

    bool m_originKnown = false;
    std::int64_t m_origin = 0; ///< timestamp (stream time base) of the first decoded frame
    bool m_aligning = false;
    std::int64_t m_seekTarget = 0;
    std::int64_t m_skip = 0;
};

LoadError classifyOpenFailure(int code) {
    if (code == AVERROR(ENOENT)) {
        return LoadError::NotFound;
    }
    if (code == AVERROR(EACCES) || code == AVERROR(EISDIR) || code == AVERROR(EPERM)) {
        return LoadError::Unreadable;
    }
    return LoadError::Unsupported;
}

std::string describe(int code) {
    char buffer[AV_ERROR_MAX_STRING_SIZE] = {};
    av_strerror(code, buffer, sizeof buffer);
    return buffer;
}

OpenResult fail(LoadError error, std::string message) {
    return {nullptr, error, std::move(message)};
}

void FfmpegDecoder::reset() {
    m_swr.reset();
    m_codec.reset();
    m_format.reset();
    m_packet.reset();
    m_frame.reset();
    m_stream = -1;
    m_totalFrames = 0;
    m_pending.clear();
    m_pendingPos = 0;
    m_draining = false;
    m_done = false;
    m_errors = 0;
    m_position = 0;
    m_limit = 0;
    m_originKnown = false;
    m_origin = 0;
    m_aligning = false;
    m_seekTarget = 0;
    m_skip = 0;
}

OpenResult FfmpegDecoder::open(const std::filesystem::path& path) {
    reset();
    m_path = path;
    // Never print FFmpeg's diagnostics: a damaged file is an expected situation, reported through
    // the result. (Process-wide setting; PULSE does not use FFmpeg for anything else.)
    static std::once_flag logFlag;
    std::call_once(logFlag, [] { av_log_set_level(AV_LOG_QUIET); });

    // "file:" forces the local-file protocol and the whitelist forbids every other one, so neither
    // a crafted file name ("http://…") nor a playlist-like container can start a network request.
    AVDictionary* options = nullptr;
    av_dict_set(&options, "protocol_whitelist", "file", 0);
    const std::string url = "file:" + toUtf8(path);
    AVFormatContext* rawFormat = nullptr;
    int result = avformat_open_input(&rawFormat, url.c_str(), nullptr, &options);
    av_dict_free(&options);
    if (result < 0) { // on failure FFmpeg has already freed `rawFormat`
        return fail(classifyOpenFailure(result), "cannot open: " + describe(result));
    }
    m_format.reset(rawFormat);

    result = avformat_find_stream_info(m_format.get(), nullptr);
    if (result < 0) {
        return fail(LoadError::Unsupported, "unrecognised stream: " + describe(result));
    }

    m_stream = av_find_best_stream(m_format.get(), AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (m_stream == AVERROR_STREAM_NOT_FOUND) {
        return fail(LoadError::NoAudio, "no audio stream");
    }
    if (m_stream < 0) {
        return fail(LoadError::Unsupported, "no decoder for the audio stream");
    }
    for (unsigned i = 0; i < m_format->nb_streams; ++i) {
        if (static_cast<int>(i) != m_stream) {
            m_format->streams[i]->discard = AVDISCARD_ALL; // cover art, video…
        }
    }

    AVStream* stream = m_format->streams[m_stream];
    const AVCodec* codec = avcodec_find_decoder(stream->codecpar->codec_id);
    if (codec == nullptr) {
        return fail(LoadError::Unsupported, std::string("codec not available: ") +
                                                avcodec_get_name(stream->codecpar->codec_id));
    }
    m_codec.reset(avcodec_alloc_context3(codec));
    if (!m_codec || avcodec_parameters_to_context(m_codec.get(), stream->codecpar) < 0) {
        return fail(LoadError::Unsupported, "cannot configure the decoder");
    }
    m_codec->pkt_timebase = stream->time_base;
    result = avcodec_open2(m_codec.get(), codec, nullptr);
    if (result < 0) {
        return fail(LoadError::Unsupported, "cannot open the decoder: " + describe(result));
    }

    m_packet.reset(av_packet_alloc());
    m_frame.reset(av_frame_alloc());
    if (!m_packet || !m_frame) {
        return fail(LoadError::Unsupported, "out of memory");
    }

    double seconds = 0.0;
    if (stream->duration != AV_NOPTS_VALUE && stream->duration > 0) {
        seconds = static_cast<double>(stream->duration) * av_q2d(stream->time_base);
    } else if (m_format->duration != AV_NOPTS_VALUE && m_format->duration > 0) {
        seconds = static_cast<double>(m_format->duration) / AV_TIME_BASE;
    }
    const AVCodecParameters* parameters = stream->codecpar;
    if (parameters->codec_id == AV_CODEC_ID_OPUS && parameters->initial_padding > 0 &&
        parameters->sample_rate > 0) {
        // The container's duration counts the decoder's pre-skip (312 samples = 6.5 ms by
        // default), which is never heard.
        seconds -= static_cast<double>(parameters->initial_padding) / parameters->sample_rate;
    }
    m_totalFrames = static_cast<std::int64_t>(std::llround(std::max(seconds, 0.0) * m_rate));
    // MP4 / M4A: the declared length excludes the encoder's start and end padding, but FFmpeg only
    // drops the start one (~20 ms of silence would be left between two tracks). The declared length
    // is authoritative here, so the stream is cut there. Not done for formats whose duration may be
    // an estimate (MP3 without a Xing / LAME header, for one), where it could cut real audio.
    const char* container = m_format->iformat != nullptr ? m_format->iformat->name : "";
    if (std::strstr(container, "mp4") != nullptr && m_totalFrames > 0) {
        m_limit = m_totalFrames;
    }

    // Decode the first frame now: it fixes the timestamp origin (needed by `seek`) and rejects
    // files whose header is fine but that contain nothing decodable (e.g. cut right after it).
    if (!decodeNext() && m_pending.empty()) {
        return fail(LoadError::Unsupported, "no decodable audio");
    }
    return {};
}

} // namespace

OpenResult openFfmpegDecoder(const std::filesystem::path& path, int sampleRate) {
    auto decoder = std::make_unique<FfmpegDecoder>(sampleRate);
    OpenResult result = decoder->open(path);
    if (result.error == LoadError::None) {
        result.decoder = std::move(decoder);
    }
    return result;
}

} // namespace pulse::audio

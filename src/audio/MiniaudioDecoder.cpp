#include "audio/Decoder.h"

#include <miniaudio.h>

#include <system_error>

namespace pulse::audio {

namespace {

class MiniaudioDecoder final : public IDecoder {
public:
    MiniaudioDecoder() = default;
    MiniaudioDecoder(const MiniaudioDecoder&) = delete;
    MiniaudioDecoder& operator=(const MiniaudioDecoder&) = delete;
    ~MiniaudioDecoder() override {
        if (m_open) {
            ma_decoder_uninit(&m_decoder);
        }
    }

    ma_result open(const std::filesystem::path& path, int sampleRate) {
        const ma_decoder_config config =
            ma_decoder_config_init(ma_format_f32, 2, static_cast<ma_uint32>(sampleRate));
#ifdef _WIN32
        const ma_result result = ma_decoder_init_file_w(path.c_str(), &config, &m_decoder);
#else
        const ma_result result = ma_decoder_init_file(path.c_str(), &config, &m_decoder);
#endif
        m_open = result == MA_SUCCESS;
        if (m_open) {
            ma_uint64 length = 0;
            if (ma_decoder_get_length_in_pcm_frames(&m_decoder, &length) == MA_SUCCESS) {
                m_totalFrames = static_cast<std::int64_t>(length);
            }
        }
        return result;
    }

    std::size_t read(float* out, std::size_t frames) override {
        ma_uint64 framesRead = 0;
        // MA_AT_END is the normal end of stream; any other error also ends playback of this file.
        ma_decoder_read_pcm_frames(&m_decoder, out, frames, &framesRead);
        return static_cast<std::size_t>(framesRead);
    }

    bool seek(std::int64_t frame) override {
        return ma_decoder_seek_to_pcm_frame(&m_decoder, static_cast<ma_uint64>(frame)) ==
               MA_SUCCESS;
    }

    [[nodiscard]] std::int64_t totalFrames() const override { return m_totalFrames; }

private:
    ma_decoder m_decoder{};
    bool m_open = false;
    std::int64_t m_totalFrames = 0;
};

} // namespace

std::unique_ptr<IDecoder> openMiniaudioDecoder(const std::filesystem::path& path, int sampleRate,
                                               std::string& error) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) {
        error = "file not found";
        return nullptr;
    }
    auto decoder = std::make_unique<MiniaudioDecoder>();
    const ma_result result = decoder->open(path, sampleRate);
    if (result != MA_SUCCESS) {
        error = result == MA_NO_BACKEND ? std::string("unsupported or invalid audio format")
                                        : std::string(ma_result_description(result));
        return nullptr;
    }
    return decoder;
}

} // namespace pulse::audio

#include "audio/Decoder.h"

#include <fstream>
#include <system_error>
#include <utility>

namespace pulse::audio {

OpenResult openDecoder(const std::filesystem::path& path, int sampleRate) {
    namespace fs = std::filesystem;

    // Checks shared by every decoder. Only regular files are opened: no devices, pipes or
    // directories (reading /dev/zero or a FIFO would hang the decoder thread).
    std::error_code ec;
    if (!fs::exists(path, ec)) {
        return {nullptr, LoadError::NotFound, "file not found"};
    }
    if (!fs::is_regular_file(path, ec)) {
        return {nullptr, LoadError::Unreadable, "not a regular file"};
    }
    if (fs::file_size(path, ec) == 0 && !ec) {
        return {nullptr, LoadError::Unsupported, "file is empty"};
    }
    if (!std::ifstream(path, std::ios::binary)) {
        return {nullptr, LoadError::Unreadable, "file cannot be read (permission denied?)"};
    }

    OpenResult ffmpeg = openFfmpegDecoder(path, sampleRate);
    if (ffmpeg.decoder) {
        return ffmpeg;
    }
    // Safety net: miniaudio's own WAV / FLAC / MP3 decoders. If it fails too, report FFmpeg's
    // reason, which is the more precise one (it knows many more formats).
    std::string ignored;
    if (auto fallback = openMiniaudioDecoder(path, sampleRate, ignored)) {
        return {std::move(fallback), LoadError::None, {}};
    }
    return ffmpeg;
}

} // namespace pulse::audio

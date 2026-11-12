#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace pulse::metadata {

/// A picture stored inside an audio file's tags (ID3v2 APIC, FLAC / Vorbis picture block, MP4 covr,
/// ASF WM/Picture, APE binary item…): the file's bytes as they are, not decoded.
struct EmbeddedCover {
    std::vector<unsigned char> data;
    std::string
        mimeType; ///< as the tag says ("image/jpeg"…); may be empty or wrong: sniff the bytes
};

/// Pictures larger than this are ignored (a tag that big is a damaged file or an attack, not a
/// cover).
inline constexpr std::size_t kMaxEmbeddedCoverBytes = 24U * 1024U * 1024U;

/// The cover picture of @p path: the one typed "Front Cover" if there is one, otherwise the first
/// picture of the file. Nothing when the file has no picture, is not readable or not recognised;
/// never throws, whatever the file contains.
[[nodiscard]] std::optional<EmbeddedCover> readEmbeddedCover(const std::filesystem::path& path);

} // namespace pulse::metadata

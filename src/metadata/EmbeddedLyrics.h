#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace pulse::metadata {

/// One line of synchronised lyrics: the text sung from @p timeMs on.
struct SyncedLyricLine {
    long long timeMs = 0;
    std::string text; ///< UTF-8, no line break
};

/// The lyrics stored in the tags of an audio file.
struct EmbeddedLyrics {
    /// ID3v2 SYLT with millisecond time stamps, in the order stored. Empty when the file has none.
    std::vector<SyncedLyricLine> synced;
    /// Unsynchronised text, UTF-8, as stored (line breaks included): ID3v2 USLT, Vorbis / APE
    /// `LYRICS` or `UNSYNCEDLYRICS`, MP4 `©lyr`, ASF `WM/Lyrics`. Some taggers put an LRC text
    /// here: the caller decides. Empty when the file has none.
    std::string text;

    [[nodiscard]] bool empty() const { return synced.empty() && text.empty(); }
};

/// What is read from a file's tags is bounded: a tag bigger than this is a damaged file or an
/// attack, not lyrics.
inline constexpr std::size_t kMaxEmbeddedLyricsBytes = 1024U * 1024U;
inline constexpr std::size_t kMaxEmbeddedLyricLines = 20000;

/// The lyrics in the tags of @p path. Nothing when the file has none, is not readable or not
/// recognised; never throws, whatever the file contains. SYLT frames are looked for in MP3, FLAC,
/// WAV and AIFF files (the formats that carry ID3v2 tags); a SYLT whose time stamps count MPEG
/// frames (not milliseconds) or that is not typed "lyrics" is ignored.
[[nodiscard]] std::optional<EmbeddedLyrics> readEmbeddedLyrics(const std::filesystem::path& path);

} // namespace pulse::metadata

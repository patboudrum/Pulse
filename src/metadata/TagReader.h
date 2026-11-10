#pragma once

#include <filesystem>
#include <optional>
#include <string>

namespace pulse::metadata {

/// Tags and technical properties of an audio file. Text is UTF-8; absent values are empty / 0.
struct TrackMetadata {
    std::string title;
    std::string artist;
    std::string album;
    std::string albumArtist;
    std::string genre;
    int year = 0;
    int track = 0;
    int disc = 0;

    int durationMs = 0;  ///< as reported by the container (may be an estimate for VBR MP3)
    int bitrateKbps = 0; ///< average bitrate of the file
    int sampleRateHz = 0;
    int channels = 0;

    /// True when the file carries at least a title, artist or album tag.
    [[nodiscard]] bool hasTags() const {
        return !title.empty() || !artist.empty() || !album.empty();
    }
};

/// Reads @p path. Returns nothing when the format is not recognised or the file is unreadable;
/// never throws, whatever the file contains. A recognised file without tags yields a value with
/// empty text fields (its properties are still filled in).
[[nodiscard]] std::optional<TrackMetadata> readMetadata(const std::filesystem::path& path);

} // namespace pulse::metadata

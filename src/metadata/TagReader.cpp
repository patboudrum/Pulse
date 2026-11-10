#include "metadata/TagReader.h"

#include <fileref.h>
#include <tag.h>
#include <tpropertymap.h>
#include <tstring.h>
#include <tstringlist.h>

#include <algorithm>
#include <cctype>
#include <exception>

namespace pulse::metadata {

namespace {

std::string toUtf8(const TagLib::String& text) {
    return text.to8Bit(true);
}

/// Leading integer of values like "3", "3/12" or " 2 of 4"; 0 when there is none.
int leadingNumber(const std::string& text) {
    std::size_t i = 0;
    while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i])) != 0) {
        ++i;
    }
    long value = 0;
    bool any = false;
    for (; i < text.size() && std::isdigit(static_cast<unsigned char>(text[i])) != 0; ++i) {
        value = std::min(value * 10 + (text[i] - '0'), 1'000'000L); // clamp: absurd tags
        any = true;
    }
    return any ? static_cast<int>(value) : 0;
}

/// First value of a normalised property key (ALBUMARTIST, DISCNUMBER…), or empty.
std::string firstProperty(const TagLib::PropertyMap& properties, const char* key) {
    const auto found = properties.find(key);
    if (found == properties.end() || found->second.isEmpty()) {
        return {};
    }
    return toUtf8(found->second.front());
}

} // namespace

std::optional<TrackMetadata> readMetadata(const std::filesystem::path& path) {
    try {
        // Fast: audio properties come from headers (and Xing/VBRI), no full-file scan.
        const TagLib::FileRef file(path.c_str(), true, TagLib::AudioProperties::Fast);
        if (file.isNull()) {
            return std::nullopt;
        }

        TrackMetadata data;
        if (const TagLib::Tag* tag = file.tag(); tag != nullptr) {
            data.title = toUtf8(tag->title());
            data.artist = toUtf8(tag->artist());
            data.album = toUtf8(tag->album());
            data.genre = toUtf8(tag->genre());
            data.year = static_cast<int>(std::min(tag->year(), 9999U));
            data.track = static_cast<int>(std::min(tag->track(), 99999U));
        }
        if (const TagLib::File* handle = file.file(); handle != nullptr) {
            const TagLib::PropertyMap properties = handle->properties();
            data.albumArtist = firstProperty(properties, "ALBUMARTIST");
            data.disc = leadingNumber(firstProperty(properties, "DISCNUMBER"));
        }
        if (const TagLib::AudioProperties* audio = file.audioProperties(); audio != nullptr) {
            data.durationMs = audio->lengthInMilliseconds();
            data.bitrateKbps = audio->bitrate();
            data.sampleRateHz = audio->sampleRate();
            data.channels = audio->channels();
        }
        return data;
    } catch (const std::exception&) {
        return std::nullopt; // damaged file that TagLib could not cope with
    } catch (...) {
        return std::nullopt;
    }
}

} // namespace pulse::metadata

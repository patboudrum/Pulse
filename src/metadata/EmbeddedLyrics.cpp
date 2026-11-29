#include "metadata/EmbeddedLyrics.h"

#include <aifffile.h>
#include <fileref.h>
#include <flacfile.h>
#include <id3v2frame.h>
#include <id3v2tag.h>
#include <mpegfile.h>
#include <synchronizedlyricsframe.h>
#include <tlist.h>
#include <tmap.h>
#include <tpropertymap.h>
#include <tstring.h>
#include <tstringlist.h>
#include <wavfile.h>

#include <exception>

namespace pulse::metadata {

namespace {

using TagLib::ID3v2::SynchronizedLyricsFrame;

/// The ID3v2 tag of a file that carries one (nullptr for the other formats, which keep their
/// lyrics in a text field the property map reaches).
TagLib::ID3v2::Tag* id3v2Tag(TagLib::File* file) {
    if (auto* mpeg = dynamic_cast<TagLib::MPEG::File*>(file)) {
        return mpeg->ID3v2Tag(false);
    }
    if (auto* flac = dynamic_cast<TagLib::FLAC::File*>(file)) {
        return flac->ID3v2Tag(false);
    }
    if (auto* wav = dynamic_cast<TagLib::RIFF::WAV::File*>(file)) {
        return wav->hasID3v2Tag() ? wav->ID3v2Tag() : nullptr;
    }
    if (auto* aiff = dynamic_cast<TagLib::RIFF::AIFF::File*>(file)) {
        return aiff->hasID3v2Tag() ? aiff->tag() : nullptr;
    }
    return nullptr;
}

/// A SYLT line's text: the taggers differ on where they put the line break (before or after the
/// text); neither belongs to the line.
std::string lineText(const TagLib::String& text) {
    std::string utf8 = text.to8Bit(true);
    const auto first = utf8.find_first_not_of("\r\n");
    if (first == std::string::npos) {
        return {};
    }
    const auto last = utf8.find_last_not_of("\r\n");
    return utf8.substr(first, last - first + 1);
}

void readSynced(TagLib::ID3v2::Tag& tag, EmbeddedLyrics& out) {
    const TagLib::ID3v2::FrameList frames = tag.frameList("SYLT");
    for (const TagLib::ID3v2::Frame* frame : frames) {
        const auto* sylt = dynamic_cast<const SynchronizedLyricsFrame*>(frame);
        if (sylt == nullptr ||
            sylt->timestampFormat() != SynchronizedLyricsFrame::AbsoluteMilliseconds ||
            sylt->type() != SynchronizedLyricsFrame::Lyrics) {
            continue;
        }
        const SynchronizedLyricsFrame::SynchedTextList list = sylt->synchedText();
        if (list.isEmpty()) {
            continue;
        }
        std::size_t bytes = 0;
        for (const auto& entry : list) {
            if (out.synced.size() >= kMaxEmbeddedLyricLines) {
                break;
            }
            SyncedLyricLine line;
            line.timeMs = static_cast<long long>(entry.time);
            line.text = lineText(entry.text);
            bytes += line.text.size();
            if (bytes > kMaxEmbeddedLyricsBytes) {
                out.synced.clear();
                return;
            }
            out.synced.push_back(std::move(line));
        }
        return; // the first usable frame (a file with several languages: the first one stored)
    }
}

void readText(const TagLib::PropertyMap& properties, EmbeddedLyrics& out) {
    for (const char* key : {"LYRICS", "UNSYNCEDLYRICS"}) {
        const auto found = properties.find(key);
        if (found == properties.end()) {
            continue;
        }
        for (const TagLib::String& value : found->second) {
            std::string text = value.to8Bit(true);
            if (text.find_first_not_of(" \t\r\n") != std::string::npos &&
                text.size() <= kMaxEmbeddedLyricsBytes) {
                out.text = std::move(text);
                return;
            }
        }
    }
}

} // namespace

std::optional<EmbeddedLyrics> readEmbeddedLyrics(const std::filesystem::path& path) {
    try {
        const TagLib::FileRef file(path.c_str(), false);
        if (file.isNull() || file.file() == nullptr) {
            return std::nullopt;
        }
        EmbeddedLyrics lyrics;
        if (TagLib::ID3v2::Tag* tag = id3v2Tag(file.file()); tag != nullptr) {
            readSynced(*tag, lyrics);
        }
        readText(file.file()->properties(), lyrics);
        if (lyrics.empty()) {
            return std::nullopt;
        }
        return lyrics;
    } catch (const std::exception&) {
        return std::nullopt; // damaged file that TagLib could not cope with
    } catch (...) {
        return std::nullopt;
    }
}

} // namespace pulse::metadata

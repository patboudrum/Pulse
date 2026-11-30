#include "metadata/EmbeddedCover.h"

#include <fileref.h>
#include <tbytevector.h>
#include <tfilestream.h>
#include <tlist.h>
#include <tmap.h>
#include <tstring.h>
#include <tvariant.h>

#include <exception>

namespace pulse::metadata {

namespace {

/// Picture type of a "PICTURE" complex property ("Front Cover", "Back Cover"…), empty if absent.
std::string pictureType(const TagLib::VariantMap& picture) {
    const auto found = picture.find("pictureType");
    if (found == picture.end()) {
        return {};
    }
    return found->second.toString().to8Bit(true);
}

} // namespace

std::optional<EmbeddedCover> readEmbeddedCover(const std::filesystem::path& path) {
    try {
        // Opened read-only on purpose: TagLib's default read-write open takes the file with write
        // access, and on Windows that makes every other thread's open of the same file fail (a
        // cover then looks absent).
        TagLib::FileStream stream(path.c_str(), true);
        // No audio properties: only the tags are wanted.
        const TagLib::FileRef file(&stream, false);
        if (file.isNull()) {
            return std::nullopt;
        }
        const TagLib::List<TagLib::VariantMap> pictures = file.complexProperties("PICTURE");

        const TagLib::VariantMap* chosen = nullptr;
        for (const TagLib::VariantMap& picture : pictures) {
            const auto data = picture.find("data");
            if (data == picture.end()) {
                continue;
            }
            const TagLib::ByteVector bytes = data->second.toByteVector();
            if (bytes.isEmpty() || bytes.size() > kMaxEmbeddedCoverBytes) {
                continue;
            }
            if (pictureType(picture) == "Front Cover") {
                chosen = &picture;
                break; // the cover itself
            }
            if (chosen == nullptr) {
                chosen = &picture; // the first picture will do if nothing is typed as the cover
            }
        }
        if (chosen == nullptr) {
            return std::nullopt;
        }

        const TagLib::ByteVector bytes = chosen->find("data")->second.toByteVector();
        EmbeddedCover cover;
        cover.data.assign(bytes.begin(), bytes.end());
        if (const auto mime = chosen->find("mimeType"); mime != chosen->end()) {
            cover.mimeType = mime->second.toString().to8Bit(true);
        }
        return cover;
    } catch (const std::exception&) {
        return std::nullopt; // damaged file that TagLib could not cope with
    } catch (...) {
        return std::nullopt;
    }
}

} // namespace pulse::metadata

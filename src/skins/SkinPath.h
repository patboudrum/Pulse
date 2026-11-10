#pragma once

#include <QString>
#include <QStringView>

namespace pulse::skins {

/// Longest relative path (in UTF-16 units) and longest single segment a skin may use.
inline constexpr qsizetype kMaxSkinPathLength = 200;
inline constexpr qsizetype kMaxSkinPathSegment = 100;

/// True if @p path is a safe relative path inside a skin package: forward slashes only, no empty,
/// `.` or `..` segment, no leading or trailing `/`, no drive letter / colon, no backslash and no
/// control character. A path that passes can never leave the package directory (zip-slip, `..`,
/// absolute paths, Windows device names with a colon).
[[nodiscard]] inline bool isSafeSkinPath(QStringView path) {
    if (path.isEmpty() || path.size() > kMaxSkinPathLength) {
        return false;
    }
    qsizetype segmentStart = 0;
    for (qsizetype i = 0; i <= path.size(); ++i) {
        const bool end = i == path.size();
        if (!end) {
            const char16_t c = path[i].unicode();
            if (c < 0x20 || c == 0x7f || c == u'\\' || c == u':') {
                return false;
            }
        }
        if (end || path[i] == u'/') {
            const QStringView segment = path.mid(segmentStart, i - segmentStart);
            if (segment.isEmpty() || segment == u"." || segment == u".." ||
                segment.size() > kMaxSkinPathSegment) {
                return false;
            }
            segmentStart = i + 1;
        }
    }
    return true;
}

} // namespace pulse::skins

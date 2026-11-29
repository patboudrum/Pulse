#include "playlist/MediaFiles.h"

#include "playlist/NaturalCollator.h"
#include "playlist/PlaylistFile.h"

#include <QCollator>
#include <QDir>
#include <QFileInfo>
#include <QSet>

#include <algorithm>

namespace pulse::playlist {

const QStringList& audioExtensions() {
    static const QStringList extensions{
        QStringLiteral("mp3"),  QStringLiteral("mp2"), QStringLiteral("flac"),
        QStringLiteral("ogg"),  QStringLiteral("oga"), QStringLiteral("opus"),
        QStringLiteral("spx"),  QStringLiteral("wav"), QStringLiteral("w64"),
        QStringLiteral("m4a"),  QStringLiteral("m4b"), QStringLiteral("aac"),
        QStringLiteral("ac3"),  QStringLiteral("wma"), QStringLiteral("ape"),
        QStringLiteral("wv"),   QStringLiteral("mpc"), QStringLiteral("tta"),
        QStringLiteral("mka"),  QStringLiteral("aif"), QStringLiteral("aiff"),
        QStringLiteral("aifc"), QStringLiteral("caf"), QStringLiteral("au"),
        QStringLiteral("dsf"),  QStringLiteral("dff"),
    };
    return extensions;
}

bool hasAudioExtension(const QString& path) {
    return audioExtensions().contains(QFileInfo(path).suffix().toLower());
}

namespace {

/// Natural, case-insensitive order of file names ("2" < "10", "a" == "A" for the comparison).
class NameOrder {
public:
    NameOrder() : m_collator(naturalCollator()) {}
    [[nodiscard]] bool operator()(const QFileInfo& a, const QFileInfo& b) const {
        const int order = m_collator.compare(a.fileName(), b.fileName());
        // Names that only differ by case keep a stable, total order.
        return order != 0 ? order < 0 : a.fileName() < b.fileName();
    }

private:
    QCollator m_collator;
};

class Scanner {
public:
    Scanner(const ScanLimits& limits, ExpandResult& result) : m_limits(limits), m_result(result) {}

    void scanFolder(const QDir& folder, int depth) {
        if (m_result.truncated) {
            return;
        }
        // The same folder reached again through a link (or a loop) is entered once.
        const QString canonical = QFileInfo(folder.absolutePath()).canonicalFilePath();
        if (canonical.isEmpty() || m_visited.contains(canonical)) {
            return;
        }
        m_visited.insert(canonical);

        // Hidden entries are left out (QDir's default, plus every ".name": on Windows QDir only
        // knows the "hidden" attribute); links are followed (a `~/Music/link` to another disk is
        // common), which is why loops are guarded above.
        QList<QFileInfo> files =
            folder.entryInfoList(QDir::Files | QDir::NoDotAndDotDot | QDir::Readable);
        files.removeIf([](const QFileInfo& f) {
            return f.fileName().startsWith(u'.') || !hasAudioExtension(f.fileName());
        });
        std::sort(files.begin(), files.end(), m_order);
        for (const QFileInfo& file : files) {
            if (!take(file.absoluteFilePath())) {
                return;
            }
        }
        if (depth >= m_limits.maxDepth) {
            return;
        }
        QList<QFileInfo> folders =
            folder.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable);
        folders.removeIf([](const QFileInfo& f) { return f.fileName().startsWith(u'.'); });
        std::sort(folders.begin(), folders.end(), m_order);
        for (const QFileInfo& sub : folders) {
            scanFolder(QDir(sub.absoluteFilePath()), depth + 1);
            if (m_result.truncated) {
                return;
            }
        }
    }

    /// Adds one file; false once the limit is reached (the file that would exceed it is not added).
    bool take(const QString& path) {
        if (m_result.files.size() >= m_limits.maxFiles) {
            m_result.truncated = true;
            return false;
        }
        m_result.files.append(path);
        return true;
    }

    /// Adds the files that the playlist at @p path lists and that exist; the others are counted.
    void takePlaylist(const QString& path) {
        const ReadResult list = readPlaylist(path);
        if (list.error != IoError::None) {
            ++m_result.skippedInPlaylists;
            return;
        }
        m_result.skippedInPlaylists += list.ignored;
        for (const QString& entry : list.files) {
            const QFileInfo info(entry);
            if (!info.isFile() || isPlaylistFile(entry)) {
                ++m_result.skippedInPlaylists; // missing, a folder, or a playlist inside a playlist
            } else if (!take(info.absoluteFilePath())) {
                return;
            }
        }
        if (list.truncated) {
            m_result.truncated = true;
        }
    }

private:
    const ScanLimits& m_limits;
    ExpandResult& m_result;
    NameOrder m_order;
    QSet<QString> m_visited;
};

} // namespace

ExpandResult expandPaths(const QStringList& paths, bool audioOnly, const ScanLimits& limits) {
    ExpandResult result;
    Scanner scanner(limits, result);
    for (const QString& path : paths) {
        if (result.truncated) {
            break;
        }
        const QFileInfo info(path);
        if (path.isEmpty() || !info.exists()) {
            ++result.ignored;
        } else if (info.isDir()) {
            scanner.scanFolder(QDir(info.absoluteFilePath()), 0);
        } else if (info.isFile() && isPlaylistFile(path)) {
            scanner.takePlaylist(info.absoluteFilePath());
        } else if (info.isFile()) {
            if (audioOnly && !hasAudioExtension(path)) {
                ++result.ignored;
            } else {
                scanner.take(info.absoluteFilePath());
            }
        } else {
            ++result.ignored;
        }
    }
    return result;
}

QList<QUrl> urlsFromArguments(const QStringList& arguments, const QString& workingDir) {
    QList<QUrl> urls;
    for (const QString& argument : arguments) {
        if (argument.isEmpty()) {
            continue;
        }
        const QUrl url = QUrl::fromUserInput(argument, workingDir, QUrl::AssumeLocalFile);
        if (url.isLocalFile()) {
            urls.append(url);
        }
    }
    return urls;
}

} // namespace pulse::playlist

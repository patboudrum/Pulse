#include "skins/SkinPackage.h"

#include "skins/SkinPath.h"
#include "skins/ZipArchive.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace pulse::skins {

namespace {

void setError(QString* error, const QString& message) {
    if (error != nullptr) {
        *error = message;
    }
}

class DirectoryPackage final : public SkinPackage {
public:
    explicit DirectoryPackage(const QString& root)
        : m_root(QDir::cleanPath(root)), m_resource(root.startsWith(u":/")),
          m_canonicalRoot(m_resource ? m_root : QFileInfo(root).canonicalFilePath()) {}

    bool contains(const QString& path) const override {
        const QFileInfo info = resolve(path);
        return !info.filePath().isEmpty() && info.isFile();
    }

    std::optional<QByteArray> read(const QString& path, qint64 maxBytes,
                                   QString* error) const override {
        const QFileInfo info = resolve(path);
        if (info.filePath().isEmpty()) {
            setError(error, QStringLiteral("unsafe path \"%1\"").arg(path.left(80)));
            return std::nullopt;
        }
        if (!info.isFile()) {
            setError(error, QStringLiteral("\"%1\" is not a file of the skin").arg(path));
            return std::nullopt;
        }
        if (info.size() > maxBytes) {
            setError(error, QStringLiteral("\"%1\" is too large (%2 bytes, limit %3)")
                                .arg(path)
                                .arg(info.size())
                                .arg(maxBytes));
            return std::nullopt;
        }
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly)) {
            setError(error, QStringLiteral("cannot read \"%1\": %2").arg(path, file.errorString()));
            return std::nullopt;
        }
        // One byte more than allowed: a file that grew since the size check is still refused.
        QByteArray data = file.read(maxBytes + 1);
        if (data.size() > maxBytes) {
            setError(error,
                     QStringLiteral("\"%1\" is too large (limit %2)").arg(path).arg(maxBytes));
            return std::nullopt;
        }
        return data;
    }

private:
    /// The file for @p path, or an empty info if the path is unsafe or leads out of the skin
    /// (e.g. through a symbolic link).
    [[nodiscard]] QFileInfo resolve(const QString& path) const {
        if (!isSafeSkinPath(path)) {
            return {};
        }
        const QFileInfo info(m_root + u'/' + path);
        if (!m_resource) {
            const QString canonical = info.canonicalFilePath(); // empty if it does not exist
            if (canonical.isEmpty()) {
                return info;
            }
            if (!canonical.startsWith(m_canonicalRoot + u'/')) {
                return {};
            }
        }
        return info;
    }

    QString m_root;
    bool m_resource;
    QString m_canonicalRoot;
};

/// A zipped skin. `skin.json` may sit at the archive root or inside the single top-level folder
/// (what "zip this folder" produces); every path is looked up under that prefix.
class ArchivePackage final : public SkinPackage {
public:
    ArchivePackage(std::unique_ptr<ZipArchive> archive, QString prefix)
        : m_archive(std::move(archive)), m_prefix(std::move(prefix)) {}

    bool contains(const QString& path) const override {
        return isSafeSkinPath(path) && m_archive->contains(m_prefix + path);
    }

    std::optional<QByteArray> read(const QString& path, qint64 maxBytes,
                                   QString* error) const override {
        if (!isSafeSkinPath(path)) {
            setError(error, QStringLiteral("unsafe path \"%1\"").arg(path.left(80)));
            return std::nullopt;
        }
        return m_archive->read(m_prefix + path, maxBytes, error);
    }

private:
    std::unique_ptr<ZipArchive> m_archive;
    QString m_prefix;
};

} // namespace

std::unique_ptr<SkinPackage> openSkinPackage(const QString& location, QString* error) {
    const QFileInfo info(location);
    if (info.isDir()) {
        return std::make_unique<DirectoryPackage>(location);
    }
    if (!info.isFile()) {
        setError(error, QStringLiteral("\"%1\" is neither a folder nor a file").arg(location));
        return nullptr;
    }
    if (info.suffix().compare(QLatin1StringView(kSkinArchiveSuffix), Qt::CaseInsensitive) != 0) {
        setError(error, QStringLiteral("\"%1\" is not a .%2 file")
                            .arg(info.fileName(), QLatin1StringView(kSkinArchiveSuffix)));
        return nullptr;
    }
    auto archive = ZipArchive::open(location, error);
    if (archive == nullptr) {
        return nullptr;
    }
    const QString manifest = QLatin1StringView(kSkinManifestName);
    if (archive->contains(manifest)) {
        return std::make_unique<ArchivePackage>(std::move(archive), QString());
    }
    // Not at the root: accept it inside one top-level folder, and only then.
    QStringList folders;
    for (const QString& name : archive->fileNames()) {
        const qsizetype slash = name.indexOf(u'/');
        if (slash > 0 && name.mid(slash + 1) == manifest) {
            folders.push_back(name.left(slash + 1));
        }
    }
    if (folders.size() != 1) {
        setError(error, folders.isEmpty()
                            ? QStringLiteral("skin.json not found at the root of the archive")
                            : QStringLiteral("more than one folder holds a skin.json"));
        return nullptr;
    }
    const QString folder = folders.front();
    return std::make_unique<ArchivePackage>(std::move(archive), folder);
}

} // namespace pulse::skins

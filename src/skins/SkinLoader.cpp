#include "skins/SkinLoader.h"

#include "core/PortableMode.h"
#include "skins/SkinPackage.h"

#include <QBuffer>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QXmlStreamReader>

#include <algorithm>
#include <cstring>

namespace pulse::skins {

namespace {

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcSkins, "pulse.skins")

constexpr qsizetype kMaxScannedSkins = 200;

void setError(QString* error, const QString& message) {
    if (error != nullptr) {
        *error = message;
    }
}

bool startsWith(const QByteArray& data, const char* magic, qsizetype length) {
    return data.size() >= length && std::memcmp(data.constData(), magic, size_t(length)) == 0;
}

/// A PNG that decodes to a bounded size (the decoder is only asked for the header).
bool checkPreview(const QByteArray& png, QString& error) {
    if (!startsWith(png, "\x89PNG\r\n\x1a\n", 8)) {
        error = u"preview: not a PNG file"_s;
        return false;
    }
    QBuffer buffer;
    buffer.setData(png);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer, "png");
    const QSize size = reader.size();
    if (!size.isValid() || size.width() > kMaxPreviewPixels || size.height() > kMaxPreviewPixels) {
        error = QStringLiteral("preview: the image must be a PNG of at most %1x%1 pixels")
                    .arg(kMaxPreviewPixels);
        return false;
    }
    return true;
}

/// TrueType (0x00010000, "true") or OpenType/CFF ("OTTO"); font collections are not accepted.
bool checkFont(const QByteArray& data) {
    return startsWith(data, "\x00\x01\x00\x00", 4) || startsWith(data, "true", 4) ||
           startsWith(data, "OTTO", 4);
}

/// A well-formed SVG that cannot run or fetch anything: no DTD / entities, no script, no
/// `foreignObject`, no reference other than to an element of the same file.
bool checkSvg(const QByteArray& data, QString& problem) {
    QXmlStreamReader xml(data);
    bool sawRoot = false;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isDTD() || xml.isEntityReference()) {
            problem = u"DTD and entities are not allowed"_s;
            return false;
        }
        if (!xml.isStartElement()) {
            continue;
        }
        const QStringView tag = xml.name();
        if (!sawRoot) {
            sawRoot = true;
            if (tag != u"svg") {
                problem = u"the root element is not <svg>"_s;
                return false;
            }
        }
        // Nothing that can run code or pull another file in; <use> is checked through its href.
        if (tag == u"script" || tag == u"foreignObject" || tag == u"iframe" || tag == u"image" ||
            tag == u"a" || tag == u"style") {
            problem = QStringLiteral("<%1> is not allowed").arg(tag);
            return false;
        }
        for (const QXmlStreamAttribute& attribute : xml.attributes()) {
            const QStringView attributeName = attribute.name();
            if (attributeName.startsWith(u"on")) {
                problem = u"event attributes are not allowed"_s;
                return false;
            }
            if (attributeName == u"href" && !attribute.value().startsWith(u'#')) {
                problem = u"only references to elements of the same file are allowed"_s;
                return false;
            }
        }
    }
    if (xml.hasError() || !sawRoot) {
        problem = xml.hasError() ? xml.errorString() : u"empty document"_s;
        return false;
    }
    return true;
}

std::optional<ParsedSkin> readManifest(const SkinPackage& package, QString* error) {
    QString readError;
    const auto json =
        package.read(QLatin1StringView(kSkinManifestName), kMaxManifestBytes, &readError);
    if (!json) {
        setError(error, QStringLiteral("skin.json: %1").arg(readError));
        return std::nullopt;
    }
    ParsedSkin parsed = parseSkinManifest(*json);
    if (!parsed.ok()) {
        setError(error, QStringLiteral("skin.json: %1").arg(parsed.error));
        return std::nullopt;
    }
    return parsed;
}

} // namespace

bool isValidSkinId(const QString& id) {
    static const QRegularExpression pattern(u"^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$"_s);
    return pattern.match(id).hasMatch();
}

std::optional<QByteArray> loadSkinPreviewFromLocation(const QString& location, QString* error) {
    QString failure;
    const auto package = openSkinPackage(location, &failure);
    if (package == nullptr) {
        setError(error, failure);
        return std::nullopt;
    }
    const std::optional<ParsedSkin> parsed = readManifest(*package, &failure);
    if (!parsed) {
        setError(error, failure);
        return std::nullopt;
    }
    if (parsed->assets.preview.isEmpty()) {
        setError(error, u"the skin has no preview"_s);
        return std::nullopt;
    }
    auto data = package->read(parsed->assets.preview, kMaxPreviewBytes, &failure);
    if (!data || !checkPreview(*data, failure)) {
        setError(error, QStringLiteral("%1: %2").arg(parsed->assets.preview, failure));
        return std::nullopt;
    }
    return data;
}

std::optional<Skin> loadSkinFromLocation(const QString& location, const QString& id, bool builtin,
                                         QString* error) {
    QString failure;
    const auto package = openSkinPackage(location, &failure);
    if (package == nullptr) {
        setError(error, failure);
        return std::nullopt;
    }
    const std::optional<ParsedSkin> parsed = readManifest(*package, &failure);
    if (!parsed) {
        setError(error, failure);
        return std::nullopt;
    }

    Skin skin;
    skin.id = id;
    skin.location = location;
    skin.builtin = builtin;
    skin.metadata = parsed->metadata;
    skin.tokens = parsed->tokens;
    skin.layout = parsed->layout;

    const auto fileProblem = [&](const QString& path, const QString& problem) {
        setError(error, QStringLiteral("%1: %2").arg(path, problem));
        return std::nullopt;
    };

    if (!parsed->assets.preview.isEmpty()) {
        const auto data = package->read(parsed->assets.preview, kMaxPreviewBytes, &failure);
        if (!data) {
            return fileProblem(parsed->assets.preview, failure);
        }
        if (!checkPreview(*data, failure)) {
            return fileProblem(parsed->assets.preview, failure);
        }
        skin.preview = *data;
    }
    for (const QString& path : parsed->assets.fonts) {
        const auto data = package->read(path, kMaxFontBytes, &failure);
        if (!data) {
            return fileProblem(path, failure);
        }
        if (!checkFont(*data)) {
            return fileProblem(path, u"not a TrueType / OpenType font file"_s);
        }
        skin.fonts.push_back({path, *data});
    }
    for (const auto& [name, path] : parsed->assets.icons) {
        const auto data = package->read(path, kMaxIconBytes, &failure);
        if (!data) {
            return fileProblem(path, failure);
        }
        if (!checkSvg(*data, failure)) {
            return fileProblem(path, failure);
        }
        skin.icons.push_back({name, *data});
    }
    return skin;
}

SkinCatalog::SkinCatalog(QString builtinDir, QString userDir)
    : m_builtinDir(std::move(builtinDir)), m_userDir(std::move(userDir)) {}

QString SkinCatalog::defaultUserDir() {
    if (const std::string portable = core::portableDataDirUtf8(); !portable.empty()) {
        return QString::fromStdString(portable) + u"/skins"_s; // a portable copy (ADR-0051)
    }
    const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (base.isEmpty()) {
        return {};
    }
#ifdef Q_OS_WIN
    // GenericDataLocation is %LOCALAPPDATA% on Windows; the roaming folder is where users expect
    // it.
    const QString roaming = qEnvironmentVariable("APPDATA");
    return QDir::cleanPath((roaming.isEmpty() ? base : roaming) + u"/PULSE/skins"_s);
#else
    return QDir::cleanPath(base + u"/pulse/skins"_s);
#endif
}

void SkinCatalog::rescan() {
    m_skins.clear();

    const auto scan = [this](const QString& dir, bool builtin) {
        if (dir.isEmpty()) {
            return;
        }
        const QDir root(dir);
        const QFileInfoList entries =
            root.entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo& entry : entries) {
            if (m_skins.size() >= kMaxScannedSkins) {
                qCWarning(lcSkins) << "too many skins, ignoring the rest of" << dir;
                return;
            }
            const bool isArchive =
                entry.isFile() && entry.suffix().compare(QLatin1StringView(kSkinArchiveSuffix),
                                                         Qt::CaseInsensitive) == 0;
            if (!entry.isDir() && !isArchive) {
                continue; // not a skin (a stray file)
            }
            const QString id = isArchive ? entry.completeBaseName() : entry.fileName();
            if (!isValidSkinId(id)) {
                qCWarning(lcSkins) << "ignoring" << entry.filePath() << ": not a valid skin id";
                continue;
            }
            if (find(id)) {
                qCWarning(lcSkins)
                    << "ignoring" << entry.filePath() << ": id" << id << "is already taken";
                continue;
            }
            SkinInfo info;
            info.id = id;
            info.location = entry.filePath();
            info.builtin = builtin;
            QString error;
            if (const auto package = openSkinPackage(info.location, &error)) {
                if (const auto parsed = readManifest(*package, &error)) {
                    info.metadata = parsed->metadata;
                    info.tokens = parsed->tokens;
                    info.hasPreview = !parsed->assets.preview.isEmpty();
                }
            }
            info.error = error;
            if (!info.valid()) {
                qCWarning(lcSkins) << "skin" << id << "is unusable:" << info.error;
            }
            m_skins.push_back(std::move(info));
        }
    };
    scan(m_builtinDir, true);
    scan(m_userDir, false);
}

std::optional<SkinInfo> SkinCatalog::find(const QString& id) const {
    const auto it = std::ranges::find(m_skins, id, &SkinInfo::id);
    if (it == m_skins.end()) {
        return std::nullopt;
    }
    return *it;
}

std::optional<Skin> SkinCatalog::load(const QString& id, QString* error) const {
    const auto info = find(id);
    if (!info) {
        setError(error, QStringLiteral("no skin named \"%1\"").arg(id.left(64)));
        return std::nullopt;
    }
    if (!info->valid()) {
        setError(error, info->error);
        return std::nullopt;
    }
    return loadSkinFromLocation(info->location, info->id, info->builtin, error);
}

std::optional<QByteArray> SkinCatalog::loadPreview(const QString& id, QString* error) const {
    const auto info = find(id);
    if (!info) {
        setError(error, QStringLiteral("no skin named \"%1\"").arg(id.left(64)));
        return std::nullopt;
    }
    if (!info->valid()) {
        setError(error, info->error);
        return std::nullopt;
    }
    return loadSkinPreviewFromLocation(info->location, error);
}

ResolvedSkin SkinCatalog::resolve(const QString& id) const {
    QString reason;
    if (auto skin = load(id, &reason)) {
        return {std::move(*skin), false, {}};
    }
    qCWarning(lcSkins) << "skin" << id << "cannot be used, falling back to the default:" << reason;

    const QString defaultId = QLatin1StringView(kDefaultSkinId);
    QString defaultReason;
    if (auto skin = load(defaultId, &defaultReason)) {
        return {std::move(*skin), true, reason};
    }
    qCWarning(lcSkins) << "the built-in skin cannot be read, using the compiled-in tokens:"
                       << defaultReason;
    Skin compiledIn;
    compiledIn.id = defaultId;
    compiledIn.builtin = true;
    compiledIn.metadata.name = u"Pulse Glass Dark"_s;
    return {std::move(compiledIn), true, reason};
}

} // namespace pulse::skins

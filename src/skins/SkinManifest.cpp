#include "skins/SkinManifest.h"

#include "skins/SkinPath.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRegularExpression>

#include <algorithm>

namespace pulse::skins {

namespace {

using namespace Qt::StringLiterals;

constexpr qsizetype kMaxName = 60;
constexpr qsizetype kMaxAuthor = 100;
constexpr qsizetype kMaxLicense = 64;
constexpr qsizetype kMaxDescription = 300;

bool hasControlCharacter(const QString& text) {
    return std::ranges::any_of(text,
                               [](QChar c) { return c.unicode() < 0x20 || c.unicode() == 0x7f; });
}

bool hasSuffix(const QString& path, std::initializer_list<QLatin1StringView> suffixes) {
    return std::ranges::any_of(
        suffixes, [&path](QLatin1StringView s) { return path.endsWith(s, Qt::CaseInsensitive); });
}

/// Reads the optional text field @p key (trimmed, single line, at most @p maxLength characters).
bool readText(const QJsonObject& root, QLatin1StringView key, qsizetype maxLength, QString& out,
              QString& error) {
    const QJsonValue value = root.value(key);
    if (value.isUndefined()) {
        return true;
    }
    const QString text = value.toString().trimmed();
    if (!value.isString() || text.size() > maxLength || hasControlCharacter(text)) {
        error = QStringLiteral("%1: expected a single-line text of at most %2 characters")
                    .arg(key)
                    .arg(maxLength);
        return false;
    }
    out = text;
    return true;
}

/// Validates the asset path @p value of @p what.
bool checkAssetPath(const QJsonValue& value, const QString& what,
                    std::initializer_list<QLatin1StringView> suffixes, QString& path,
                    QString& error) {
    path = value.toString();
    if (!value.isString() || !isSafeSkinPath(path) || !hasSuffix(path, suffixes)) {
        QStringList wanted;
        for (const QLatin1StringView suffix : suffixes) {
            wanted.push_back(QString(suffix));
        }
        error = QStringLiteral("%1: expected a safe relative path (forward slashes, no \"..\") "
                               "ending in %2")
                    .arg(what, wanted.join(u" or "_s));
        return false;
    }
    return true;
}

bool readAssets(const QJsonObject& root, SkinAssetRefs& refs, QString& error) {
    if (const QJsonValue preview = root.value("preview"_L1); !preview.isUndefined()) {
        if (!checkAssetPath(preview, u"preview"_s, {".png"_L1}, refs.preview, error)) {
            return false;
        }
    }

    const QJsonValue assetsValue = root.value("assets"_L1);
    if (assetsValue.isUndefined()) {
        return true;
    }
    if (!assetsValue.isObject()) {
        error = u"assets: expected an object"_s;
        return false;
    }
    const QJsonObject assets = assetsValue.toObject();

    if (const QJsonValue fonts = assets.value("fonts"_L1); !fonts.isUndefined()) {
        if (!fonts.isArray() || fonts.toArray().size() > kMaxSkinFonts) {
            error = QStringLiteral("assets.fonts: expected an array of at most %1 paths")
                        .arg(kMaxSkinFonts);
            return false;
        }
        for (const QJsonValue& item : fonts.toArray()) {
            QString path;
            if (!checkAssetPath(item, u"assets.fonts[]"_s, {".ttf"_L1, ".otf"_L1}, path, error)) {
                return false;
            }
            if (!refs.fonts.contains(path)) {
                refs.fonts.push_back(path);
            }
        }
    }

    if (const QJsonValue icons = assets.value("icons"_L1); !icons.isUndefined()) {
        if (!icons.isObject() || icons.toObject().size() > kMaxSkinIcons) {
            error = QStringLiteral("assets.icons: expected an object of at most %1 icons")
                        .arg(kMaxSkinIcons);
            return false;
        }
        const QJsonObject object = icons.toObject();
        for (auto it = object.begin(); it != object.end(); ++it) {
            if (!isValidIconName(it.key())) {
                error = QStringLiteral("assets.icons: \"%1\" is not a valid icon name "
                                       "(lowercase letters, digits and \"-\")")
                            .arg(it.key().left(40));
                return false;
            }
            QString path;
            if (!checkAssetPath(it.value(), QStringLiteral("assets.icons.%1").arg(it.key()),
                                {".svg"_L1}, path, error)) {
                return false;
            }
            refs.icons.emplace_back(it.key(), path);
        }
    }
    return true;
}

} // namespace

bool isValidIconName(const QString& name) {
    static const QRegularExpression pattern(u"^[a-z0-9-]{1,40}$"_s);
    return pattern.match(name).hasMatch();
}

ParsedSkin parseSkinManifest(const QByteArray& json) {
    const auto fail = [](const QString& message) {
        ParsedSkin failed;
        failed.error = message;
        return failed;
    };

    if (json.size() > kMaxManifestBytes) {
        return fail(
            QStringLiteral("skin.json is too large (limit %1 bytes)").arg(kMaxManifestBytes));
    }
    // Reuses the token parser: it checks the schema version and every token.
    const ParsedTheme theme = parseTheme(json);
    if (!theme.ok()) {
        return fail(theme.error);
    }

    // parseTheme accepted the document, so it is a JSON object.
    QJsonParseError parseError;
    const QJsonObject root = QJsonDocument::fromJson(json, &parseError).object();

    ParsedSkin parsed;
    parsed.tokens = theme.tokens;
    QString error;
    SkinMetadata& meta = parsed.metadata;
    if (!readText(root, "name"_L1, kMaxName, meta.name, error) ||
        !readText(root, "author"_L1, kMaxAuthor, meta.author, error) ||
        !readText(root, "version"_L1, 20, meta.version, error) ||
        !readText(root, "license"_L1, kMaxLicense, meta.license, error) ||
        !readText(root, "description"_L1, kMaxDescription, meta.description, error)) {
        return fail(error);
    }
    if (meta.name.isEmpty()) {
        return fail(u"name: required (1-60 characters)"_s);
    }
    static const QRegularExpression versionPattern(
        u"^[0-9]{1,4}(\\.[0-9]{1,4}){0,2}(-[0-9A-Za-z.-]{1,10})?$"_s);
    if (!meta.version.isEmpty() && !versionPattern.match(meta.version).hasMatch()) {
        return fail(
            u"version: expected \"1\", \"1.2\" or \"1.2.3\" (optionally with a \"-suffix\")"_s);
    }
    if (!parsePlayerLayout(root, parsed.layout, error)) {
        return fail(error);
    }
    if (!readAssets(root, parsed.assets, error)) {
        return fail(error);
    }
    return parsed;
}

} // namespace pulse::skins

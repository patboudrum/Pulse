#pragma once

#include "skins/SkinLayout.h"
#include "skins/ThemeTokens.h"

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <utility>
#include <vector>

namespace pulse::skins {

/// Descriptive fields of a skin, shown by the skin selector.
struct SkinMetadata {
    QString name;        ///< required, 1-60 characters
    QString author;      ///< optional
    QString version;     ///< optional, "1", "1.2" or "1.2.3" (+ optional "-suffix")
    QString license;     ///< optional, free text or SPDX identifier
    QString description; ///< optional, one line
};

/// Files a skin declares (paths relative to the skin root; not read at this stage).
struct SkinAssetRefs {
    QString preview;                                ///< PNG thumbnail, may be empty
    QStringList fonts;                              ///< .ttf / .otf
    std::vector<std::pair<QString, QString>> icons; ///< icon name → .svg path
};

/// Limits of the manifest, shared with the loader and the documentation.
inline constexpr qsizetype kMaxManifestBytes = 256 * 1024;
inline constexpr qsizetype kMaxSkinFonts = 6;
inline constexpr qsizetype kMaxSkinIcons = 64;

/// Outcome of parsing `skin.json`.
struct ParsedSkin {
    SkinMetadata metadata;
    ThemeTokens tokens;
    PlayerLayout layout; ///< `layout.player`, the default arrangement if the skin has none
    SkinAssetRefs assets;
    /// Empty on success, otherwise a human-readable reason (the other fields are then defaults).
    QString error;

    [[nodiscard]] bool ok() const { return error.isEmpty(); }
};

/// Parses and validates a skin manifest (schema version 1).
///
/// ```
/// { "schemaVersion": 1, "name": "…", "author": "…", "version": "1.0.0", "license": "…",
///   "description": "…", "preview": "preview.png",
///   "assets": { "fonts": ["fonts/X.ttf"], "icons": { "play": "icons/play.svg" } },
///   "tokens": { "colors": {…}, "metrics": {…}, "fonts": {…} },
///   "layout": { "player": { "zones": ["display", "seek", "levels", "controls"], … } } }
/// ```
/// `schemaVersion`, `name` and `tokens` (possibly empty: `{}`) are required, everything else is
/// optional (`layout`: see `parsePlayerLayout`). As for the tokens (see `parseTheme`): strict on
/// what is present, lenient on unknown keys. Asset paths must be safe relative paths
/// (`isSafeSkinPath`) with the right extension; that they exist is the loader's concern.
/// Never throws.
[[nodiscard]] ParsedSkin parseSkinManifest(const QByteArray& json);

/// True if @p name is a valid icon name (`[a-z0-9-]{1,40}`, the same rule as the icon provider).
[[nodiscard]] bool isValidIconName(const QString& name);

} // namespace pulse::skins

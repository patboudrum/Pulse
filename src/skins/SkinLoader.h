#pragma once

#include "skins/SkinManifest.h"
#include "skins/ThemeTokens.h"

#include <QByteArray>
#include <QList>
#include <QString>

#include <optional>

namespace pulse::skins {

/// Identifier of the skin that is built in and used as the fallback of every failure.
inline constexpr auto kDefaultSkinId = "pulse-glass-dark";

/// Size limits of the files of a skin (in bytes).
inline constexpr qint64 kMaxPreviewBytes = 1024 * 1024;
inline constexpr int kMaxPreviewPixels = 1024;
inline constexpr qint64 kMaxFontBytes = 3 * 1024 * 1024;
inline constexpr qint64 kMaxIconBytes = 64 * 1024;

struct SkinFont {
    QString path;
    QByteArray data; ///< a TrueType / OpenType file, signature checked
};

struct SkinIcon {
    QString name;
    QByteArray svg; ///< a well-formed, script-free, self-contained SVG
};

/// A skin fully read from its package: everything is validated and held in memory, so applying it
/// (`SkinManager`) cannot fail half-way and does not touch the disk again.
struct Skin {
    QString id;       ///< folder name / file name without `.pulseskin`
    QString location; ///< folder or archive it was read from
    bool builtin = false;
    SkinMetadata metadata;
    ThemeTokens tokens;
    PlayerLayout layout;
    QByteArray preview; ///< PNG, empty if the skin has none
    QList<SkinFont> fonts;
    QList<SkinIcon> icons;
};

/// One skin found by `SkinCatalog::rescan()`: its manifest, or why it cannot be used.
struct SkinInfo {
    QString id;
    QString location;
    bool builtin = false;
    SkinMetadata metadata;   ///< valid only if `error` is empty
    ThemeTokens tokens;      ///< the manifest's tokens (what the selector draws its preview from)
    bool hasPreview = false; ///< the manifest names a preview image (`loadPreview()` reads it)
    QString error;

    [[nodiscard]] bool valid() const { return error.isEmpty(); }
};

/// A skin ready to use, and whether it is the one that was asked for.
struct ResolvedSkin {
    Skin skin;
    bool fallback = false; ///< true: the requested skin could not be used, @p reason says why
    QString reason;
};

/// True if @p id is a well-formed skin identifier (same rule as `Settings::isValidSkinId`).
[[nodiscard]] bool isValidSkinId(const QString& id);

/// The skins on disk: the built-in ones and those the user dropped in the skins folder.
///
/// Skins are data only (ADR-0003/0031): nothing in a skin is ever executed, and every file read is
/// bounded and checked. A broken skin never throws and never takes the application down: it is
/// listed with its error, and `resolve()` falls back to the built-in default.
class SkinCatalog {
public:
    /// Folder holding the built-in skins, one sub-folder each (a Qt resource folder in the
    /// application), and the user's skins folder (sub-folders and `.pulseskin` files; may not
    /// exist). Built-in ids win over a user skin of the same id.
    SkinCatalog(QString builtinDir, QString userDir);

    /// `~/.local/share/pulse/skins` (Linux), `%APPDATA%/PULSE/skins` (Windows).
    [[nodiscard]] static QString defaultUserDir();

    /// Lists the skins again (reads the manifests, not the assets).
    void rescan();
    [[nodiscard]] const QList<SkinInfo>& skins() const { return m_skins; }
    [[nodiscard]] std::optional<SkinInfo> find(const QString& id) const;
    [[nodiscard]] const QString& userDir() const { return m_userDir; }

    /// Reads the skin @p id completely. On failure returns nullopt and the reason in @p error.
    [[nodiscard]] std::optional<Skin> load(const QString& id, QString* error = nullptr) const;

    /// Reads only the preview image (PNG) of the skin @p id, without its fonts and icons: what the
    /// selector needs for each row. Fails if the skin has none, or if it is unusable.
    [[nodiscard]] std::optional<QByteArray> loadPreview(const QString& id,
                                                        QString* error = nullptr) const;

    /// Like `load()` but never fails: an unknown or invalid skin gives the built-in default, and
    /// if even that cannot be read, the compiled-in default tokens.
    [[nodiscard]] ResolvedSkin resolve(const QString& id) const;

private:
    QString m_builtinDir;
    QString m_userDir;
    QList<SkinInfo> m_skins;
};

/// Reads and validates only the preview image of the skin in @p location.
[[nodiscard]] std::optional<QByteArray> loadSkinPreviewFromLocation(const QString& location,
                                                                    QString* error);

/// Reads and validates the skin in @p location (folder or `.pulseskin`). Used by the catalog;
/// exposed for tests and for a future "import skin" action.
[[nodiscard]] std::optional<Skin> loadSkinFromLocation(const QString& location, const QString& id,
                                                       bool builtin, QString* error);

} // namespace pulse::skins

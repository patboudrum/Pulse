#pragma once

#include <QByteArray>
#include <QString>

#include <memory>
#include <optional>

namespace pulse::skins {

/// File name of the manifest at the root of every skin.
inline constexpr auto kSkinManifestName = "skin.json";
/// Extension of a zipped skin.
inline constexpr auto kSkinArchiveSuffix = "pulseskin";

/// Read-only view of a skin's files, whatever they are stored in (a folder or a `.pulseskin`
/// archive). Paths are always relative to the skin root, with forward slashes; a path that is not
/// safe (`isSafeSkinPath`) is refused and cannot reach outside the skin.
class SkinPackage {
public:
    virtual ~SkinPackage() = default;

    /// True if the file exists (regular file, inside the skin).
    [[nodiscard]] virtual bool contains(const QString& path) const = 0;
    /// Reads the whole file. Fails (nullopt + @p error) if it is absent, unsafe, a link leading
    /// outside the skin, larger than @p maxBytes or corrupt.
    [[nodiscard]] virtual std::optional<QByteArray> read(const QString& path, qint64 maxBytes,
                                                         QString* error) const = 0;
};

/// Opens @p location: a folder (also a Qt resource folder, `:/…`) or a `.pulseskin` file.
/// Returns nullptr and a reason when it is neither, or when the archive is refused. The manifest
/// is not read here.
[[nodiscard]] std::unique_ptr<SkinPackage> openSkinPackage(const QString& location, QString* error);

} // namespace pulse::skins

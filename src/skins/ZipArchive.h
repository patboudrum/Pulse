#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <memory>
#include <optional>
#include <vector>

namespace pulse::skins {

/// Hard limits applied to an untrusted archive before anything is inflated.
struct ZipLimits {
    qint64 maxArchiveBytes = 48 * 1024 * 1024;
    qint64 maxEntryBytes = 8 * 1024 * 1024;
    qint64 maxTotalBytes = 40 * 1024 * 1024;
    qsizetype maxEntries = 256;
};

/// Minimal, strict, read-only ZIP reader for skin packages (`.pulseskin`).
///
/// Written for hostile input rather than for generality, and it never writes to disk: entries are
/// inflated into memory, so there is nothing to "extract" outside a directory (zip-slip is
/// impossible by construction); entry names are nevertheless validated (`isSafeSkinPath`) and the
/// whole archive is refused if one is not. Supported: "stored" and "deflate" entries, single-disk
/// archives. Refused: encryption, ZIP64, multi-disk, other compression methods, symbolic links,
/// duplicate names (also differing only by case), more entries / bytes than `ZipLimits`, entries
/// whose offsets fall outside the archive, and entries whose inflated size or CRC-32 differs from
/// the declared one (so a "zip bomb" cannot inflate past the size announced and checked up front).
class ZipArchive {
public:
    /// Parses the central directory of @p data. On failure returns nullptr and, if @p error is not
    /// null, a human-readable reason.
    [[nodiscard]] static std::unique_ptr<ZipArchive> fromData(QByteArray data, QString* error,
                                                              const ZipLimits& limits = {});
    /// Reads and parses the file @p path (refused above `limits.maxArchiveBytes`).
    [[nodiscard]] static std::unique_ptr<ZipArchive> open(const QString& path, QString* error,
                                                          const ZipLimits& limits = {});

    ~ZipArchive();
    ZipArchive(const ZipArchive&) = delete;
    ZipArchive& operator=(const ZipArchive&) = delete;

    /// Names of the file entries (directories excluded), in archive order.
    [[nodiscard]] QStringList fileNames() const;
    [[nodiscard]] bool contains(const QString& name) const;
    /// Declared (inflated) size of @p name.
    [[nodiscard]] std::optional<qint64> size(const QString& name) const;
    /// Inflates @p name. Fails (null optional + @p error) if absent, larger than @p maxBytes, or
    /// corrupt (bad stream, size or CRC mismatch).
    [[nodiscard]] std::optional<QByteArray> read(const QString& name, qint64 maxBytes,
                                                 QString* error) const;

private:
    struct Entry {
        QString name;
        quint16 method = 0;
        quint32 crc = 0;
        quint32 compressedSize = 0;
        quint32 size = 0;
        quint32 localOffset = 0;
    };

    ZipArchive() = default;
    [[nodiscard]] const Entry* find(const QString& name) const;

    QByteArray m_data;
    std::vector<Entry> m_entries;
};

} // namespace pulse::skins

#include "skins/ZipArchive.h"

#include "skins/SkinPath.h"

#include <QFile>
#include <QSet>

#include <zlib.h>

#include <algorithm>

namespace pulse::skins {

namespace {

constexpr quint32 kEndSignature = 0x06054b50;
constexpr quint32 kCentralSignature = 0x02014b50;
constexpr quint32 kLocalSignature = 0x04034b50;
constexpr qsizetype kEndSize = 22;
constexpr qsizetype kCentralSize = 46;
constexpr qsizetype kLocalSize = 30;
constexpr quint16 kFlagEncrypted = 0x0001;
constexpr quint16 kMethodStored = 0;
constexpr quint16 kMethodDeflate = 8;

quint16 u16(const QByteArray& data, qsizetype offset) {
    const auto* p = reinterpret_cast<const uchar*>(data.constData()) + offset;
    return static_cast<quint16>(p[0] | (p[1] << 8));
}

quint32 u32(const QByteArray& data, qsizetype offset) {
    const auto* p = reinterpret_cast<const uchar*>(data.constData()) + offset;
    return static_cast<quint32>(p[0]) | (static_cast<quint32>(p[1]) << 8) |
           (static_cast<quint32>(p[2]) << 16) | (static_cast<quint32>(p[3]) << 24);
}

std::nullptr_t fail(QString* error, const QString& message) {
    if (error != nullptr) {
        *error = message;
    }
    return nullptr;
}

/// Offset of the end-of-central-directory record, or -1.
qsizetype findEnd(const QByteArray& data) {
    if (data.size() < kEndSize) {
        return -1;
    }
    const qsizetype lowest = std::max<qsizetype>(0, data.size() - kEndSize - 0xFFFF);
    for (qsizetype pos = data.size() - kEndSize; pos >= lowest; --pos) {
        if (u32(data, pos) == kEndSignature &&
            pos + kEndSize + u16(data, pos + 20) <= data.size()) {
            return pos;
        }
    }
    return -1;
}

} // namespace

ZipArchive::~ZipArchive() = default;

std::unique_ptr<ZipArchive> ZipArchive::open(const QString& path, QString* error,
                                             const ZipLimits& limits) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return fail(error, QStringLiteral("cannot open the archive: %1").arg(file.errorString()));
    }
    if (file.size() > limits.maxArchiveBytes) {
        return fail(error, QStringLiteral("the archive is too large (limit %1 bytes)")
                               .arg(limits.maxArchiveBytes));
    }
    return fromData(file.readAll(), error, limits);
}

std::unique_ptr<ZipArchive> ZipArchive::fromData(QByteArray data, QString* error,
                                                 const ZipLimits& limits) {
    if (data.size() > limits.maxArchiveBytes) {
        return fail(error, QStringLiteral("the archive is too large (limit %1 bytes)")
                               .arg(limits.maxArchiveBytes));
    }
    const qsizetype end = findEnd(data);
    if (end < 0) {
        return fail(error, QStringLiteral("not a ZIP archive (no end-of-directory record)"));
    }
    const quint16 diskNumber = u16(data, end + 4);
    const quint16 directoryDisk = u16(data, end + 6);
    const quint16 entriesOnDisk = u16(data, end + 8);
    const quint16 entryCount = u16(data, end + 10);
    const quint32 directorySize = u32(data, end + 12);
    const quint32 directoryOffset = u32(data, end + 16);
    if (diskNumber != 0 || directoryDisk != 0 || entriesOnDisk != entryCount) {
        return fail(error, QStringLiteral("multi-disk archives are not supported"));
    }
    if (entryCount == 0xFFFF || directorySize == 0xFFFFFFFF || directoryOffset == 0xFFFFFFFF) {
        return fail(error, QStringLiteral("ZIP64 archives are not supported"));
    }
    if (entryCount > limits.maxEntries) {
        return fail(error, QStringLiteral("too many entries (%1, limit %2)")
                               .arg(entryCount)
                               .arg(limits.maxEntries));
    }
    if (static_cast<qint64>(directoryOffset) + directorySize > end) {
        return fail(error, QStringLiteral("the central directory lies outside the archive"));
    }

    std::unique_ptr<ZipArchive> archive(new ZipArchive());
    archive->m_entries.reserve(entryCount);
    QSet<QString> seen;
    qint64 total = 0;
    qsizetype pos = directoryOffset;
    const qsizetype directoryEnd = qsizetype(directoryOffset) + directorySize;

    for (quint16 index = 0; index < entryCount; ++index) {
        if (pos + kCentralSize > directoryEnd || u32(data, pos) != kCentralSignature) {
            return fail(error, QStringLiteral("corrupt central directory (entry %1)").arg(index));
        }
        const quint16 madeBy = u16(data, pos + 4);
        const quint16 flags = u16(data, pos + 8);
        const quint16 method = u16(data, pos + 10);
        const quint32 crc = u32(data, pos + 16);
        const quint32 compressedSize = u32(data, pos + 20);
        const quint32 size = u32(data, pos + 24);
        const quint16 nameLength = u16(data, pos + 28);
        const quint16 extraLength = u16(data, pos + 30);
        const quint16 commentLength = u16(data, pos + 32);
        const quint16 startDisk = u16(data, pos + 34);
        const quint32 externalAttributes = u32(data, pos + 38);
        const quint32 localOffset = u32(data, pos + 42);
        const qsizetype next = pos + kCentralSize + nameLength + extraLength + commentLength;
        if (next > directoryEnd) {
            return fail(error, QStringLiteral("corrupt central directory (entry %1)").arg(index));
        }

        const QString rawName =
            QString::fromUtf8(data.constData() + pos + kCentralSize, nameLength);
        if (rawName.contains(QChar::ReplacementCharacter)) {
            return fail(error, QStringLiteral("an entry name is not valid UTF-8"));
        }
        const bool isDirectory = rawName.endsWith(u'/');
        const QString name = isDirectory ? rawName.chopped(1) : rawName;
        if (!isSafeSkinPath(name)) {
            return fail(error, QStringLiteral("unsafe entry name \"%1\"").arg(rawName.left(80)));
        }
        const QString folded = name.toCaseFolded();
        if (seen.contains(folded)) {
            return fail(error, QStringLiteral("duplicate entry \"%1\"").arg(name));
        }
        seen.insert(folded);
        if (startDisk != 0 || compressedSize == 0xFFFFFFFF || size == 0xFFFFFFFF ||
            localOffset == 0xFFFFFFFF) {
            return fail(error, QStringLiteral("ZIP64 / multi-disk entries are not supported"));
        }
        // Made on Unix (high byte 3) and marked as a symbolic link in the mode bits.
        if ((madeBy >> 8) == 3 && ((externalAttributes >> 16) & 0xF000) == 0xA000) {
            return fail(error, QStringLiteral("symbolic link \"%1\" is not allowed").arg(name));
        }
        if (!isDirectory) {
            if ((flags & kFlagEncrypted) != 0) {
                return fail(error, QStringLiteral("encrypted entry \"%1\"").arg(name));
            }
            if (method != kMethodStored && method != kMethodDeflate) {
                return fail(error, QStringLiteral("unsupported compression method %1 in \"%2\"")
                                       .arg(method)
                                       .arg(name));
            }
            if (method == kMethodStored && compressedSize != size) {
                return fail(error, QStringLiteral("corrupt sizes for \"%1\"").arg(name));
            }
            if (size > limits.maxEntryBytes) {
                return fail(error, QStringLiteral("\"%1\" is too large (%2 bytes, limit %3)")
                                       .arg(name)
                                       .arg(size)
                                       .arg(limits.maxEntryBytes));
            }
            total += size;
            if (total > limits.maxTotalBytes) {
                return fail(error, QStringLiteral("the archive inflates to more than %1 bytes")
                                       .arg(limits.maxTotalBytes));
            }
            // The local header must be inside the file area (before the central directory), and
            // so must the data it announces.
            if (qint64(localOffset) + kLocalSize > directoryOffset ||
                u32(data, localOffset) != kLocalSignature) {
                return fail(error, QStringLiteral("corrupt local header for \"%1\"").arg(name));
            }
            const qint64 dataStart = qint64(localOffset) + kLocalSize +
                                     u16(data, localOffset + 26) + u16(data, localOffset + 28);
            if (u16(data, localOffset + 8) != method ||
                dataStart + compressedSize > directoryOffset) {
                return fail(error, QStringLiteral("corrupt local header for \"%1\"").arg(name));
            }
            archive->m_entries.push_back(
                Entry{name, method, crc, compressedSize, size, localOffset});
        }
        pos = next;
    }
    archive->m_data = std::move(data);
    return archive;
}

QStringList ZipArchive::fileNames() const {
    QStringList names;
    names.reserve(static_cast<qsizetype>(m_entries.size()));
    for (const Entry& entry : m_entries) {
        names.push_back(entry.name);
    }
    return names;
}

const ZipArchive::Entry* ZipArchive::find(const QString& name) const {
    const auto it = std::ranges::find(m_entries, name, &Entry::name);
    return it == m_entries.end() ? nullptr : &*it;
}

bool ZipArchive::contains(const QString& name) const {
    return find(name) != nullptr;
}

std::optional<qint64> ZipArchive::size(const QString& name) const {
    const Entry* entry = find(name);
    if (entry == nullptr) {
        return std::nullopt;
    }
    return entry->size;
}

std::optional<QByteArray> ZipArchive::read(const QString& name, qint64 maxBytes,
                                           QString* error) const {
    const auto failed = [error](const QString& message) -> std::optional<QByteArray> {
        if (error != nullptr) {
            *error = message;
        }
        return std::nullopt;
    };
    const Entry* entry = find(name);
    if (entry == nullptr) {
        return failed(QStringLiteral("\"%1\" is not in the archive").arg(name));
    }
    if (entry->size > maxBytes) {
        return failed(QStringLiteral("\"%1\" is too large (%2 bytes, limit %3)")
                          .arg(name)
                          .arg(entry->size)
                          .arg(maxBytes));
    }
    // Bounds were checked when the archive was opened.
    const qsizetype dataStart = qsizetype(entry->localOffset) + kLocalSize +
                                u16(m_data, entry->localOffset + 26) +
                                u16(m_data, entry->localOffset + 28);
    const auto* input = reinterpret_cast<const Bytef*>(m_data.constData() + dataStart);

    QByteArray output;
    if (entry->method == kMethodStored) {
        output = QByteArray(m_data.constData() + dataStart, entry->size);
    } else {
        // One spare byte: a stream longer than announced then shows as a size mismatch instead of
        // being cut off silently, and the output can never exceed `size + 1` bytes.
        output.resize(qsizetype(entry->size) + 1);
        z_stream stream{};
        if (inflateInit2(&stream, -MAX_WBITS) != Z_OK) {
            return failed(QStringLiteral("cannot initialise the inflater"));
        }
        stream.next_in = const_cast<Bytef*>(input);
        stream.avail_in = entry->compressedSize;
        stream.next_out = reinterpret_cast<Bytef*>(output.data());
        stream.avail_out = static_cast<uInt>(output.size());
        const int status = inflate(&stream, Z_FINISH);
        const uLong produced = stream.total_out;
        inflateEnd(&stream);
        if (status != Z_STREAM_END || produced != entry->size) {
            return failed(
                QStringLiteral("\"%1\" is corrupt (bad deflate stream or wrong size)").arg(name));
        }
        output.resize(qsizetype(entry->size));
    }
    const uLong crc = crc32(0, reinterpret_cast<const Bytef*>(output.constData()),
                            static_cast<uInt>(output.size()));
    if (static_cast<quint32>(crc) != entry->crc) {
        return failed(QStringLiteral("\"%1\" is corrupt (CRC mismatch)").arg(name));
    }
    return output;
}

} // namespace pulse::skins

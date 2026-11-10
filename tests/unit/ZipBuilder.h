#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

#include <zlib.h>

#include <optional>

/// Builds ZIP archives for tests, including deliberately broken ones (the fields that matter are
/// overridable). Not a general writer: no ZIP64, no comments.
struct ZipBuilder {
    struct Entry {
        QString name;
        QByteArray data;
        quint16 method = 8; ///< 0 stored, 8 deflate
        quint16 flags = 0;
        quint16 madeBy = 20;
        quint32 externalAttributes = 0;
        std::optional<quint32> crc;          ///< override the CRC-32
        std::optional<quint32> declaredSize; ///< override the inflated size
        QByteArray rawStream;                ///< if not empty: the stored bytes, used as is
    };

    QList<Entry> entries;

    ZipBuilder& add(const QString& name, const QByteArray& data, quint16 method = 8) {
        Entry entry;
        entry.name = name;
        entry.data = data;
        entry.method = method;
        entries.push_back(entry);
        return *this;
    }
    ZipBuilder& addDirectory(const QString& name) {
        Entry entry;
        entry.name = name.endsWith(u'/') ? name : name + u'/';
        entry.method = 0;
        entries.push_back(entry);
        return *this;
    }

    static QByteArray rawDeflate(const QByteArray& data) {
        z_stream stream{};
        deflateInit2(&stream, 9, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
        QByteArray out(
            static_cast<qsizetype>(deflateBound(&stream, static_cast<uLong>(data.size()))),
            Qt::Uninitialized);
        stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(data.constData()));
        stream.avail_in = static_cast<uInt>(data.size());
        stream.next_out = reinterpret_cast<Bytef*>(out.data());
        stream.avail_out = static_cast<uInt>(out.size());
        deflate(&stream, Z_FINISH);
        out.resize(static_cast<qsizetype>(stream.total_out));
        deflateEnd(&stream);
        return out;
    }

    static void put16(QByteArray& out, quint16 v) {
        out.append(char(v & 0xff)).append(char(v >> 8));
    }
    static void put32(QByteArray& out, quint32 v) {
        put16(out, quint16(v & 0xffff));
        put16(out, quint16(v >> 16));
    }

    [[nodiscard]] QByteArray build() const {
        QByteArray out;
        QByteArray directory;
        for (const Entry& entry : entries) {
            const QByteArray name = entry.name.toUtf8();
            const QByteArray stream = !entry.rawStream.isEmpty() ? entry.rawStream
                                      : entry.method == 8        ? rawDeflate(entry.data)
                                                                 : entry.data;
            const quint32 crc = entry.crc.value_or(static_cast<quint32>(
                crc32(0, reinterpret_cast<const Bytef*>(entry.data.constData()),
                      static_cast<uInt>(entry.data.size()))));
            const quint32 size = entry.declaredSize.value_or(quint32(entry.data.size()));
            const quint32 offset = quint32(out.size());

            put32(out, 0x04034b50);
            put16(out, 20);
            put16(out, entry.flags);
            put16(out, entry.method);
            put32(out, 0); // time, date
            put32(out, crc);
            put32(out, quint32(stream.size()));
            put32(out, size);
            put16(out, quint16(name.size()));
            put16(out, 0);
            out.append(name).append(stream);

            put32(directory, 0x02014b50);
            put16(directory, entry.madeBy);
            put16(directory, 20);
            put16(directory, entry.flags);
            put16(directory, entry.method);
            put32(directory, 0);
            put32(directory, crc);
            put32(directory, quint32(stream.size()));
            put32(directory, size);
            put16(directory, quint16(name.size()));
            put16(directory, 0);
            put16(directory, 0);
            put16(directory, 0); // disk
            put16(directory, 0); // internal attributes
            put32(directory, entry.externalAttributes);
            put32(directory, offset);
            directory.append(name);
        }
        const quint32 directoryOffset = quint32(out.size());
        out.append(directory);
        put32(out, 0x06054b50);
        put16(out, 0);
        put16(out, 0);
        put16(out, quint16(entries.size()));
        put16(out, quint16(entries.size()));
        put32(out, quint32(directory.size()));
        put32(out, directoryOffset);
        put16(out, 0);
        return out;
    }
};

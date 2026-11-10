#include "playlist/PlaylistFile.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStringConverter>
#include <QUrl>

#include <cmath>

namespace pulse::playlist {

const QStringList& playlistExtensions() {
    static const QStringList extensions{
        QStringLiteral("m3u"),
        QStringLiteral("m3u8"),
        QStringLiteral("pls"),
    };
    return extensions;
}

std::optional<PlaylistFormat> formatForPath(const QString& path) {
    const QString extension = QFileInfo(path).suffix().toLower();
    if (extension == QLatin1String("m3u")) {
        return PlaylistFormat::M3u;
    }
    if (extension == QLatin1String("m3u8")) {
        return PlaylistFormat::M3u8;
    }
    if (extension == QLatin1String("pls")) {
        return PlaylistFormat::Pls;
    }
    return std::nullopt;
}

bool isPlaylistFile(const QString& path) {
    return formatForPath(path).has_value();
}

namespace {

/// UTF-8 (with or without a BOM) when the bytes are valid UTF-8, otherwise Latin-1: the encoding
/// of the old `.m3u` files that Windows players wrote in their "ANSI" code page is not recorded,
/// and Latin-1 is right for Western European text and never fails.
QString decodeText(QByteArray data) {
    if (data.startsWith("\xEF\xBB\xBF")) {
        data.remove(0, 3);
    }
    QStringDecoder decoder(QStringConverter::Utf8, QStringConverter::Flag::Stateless);
    const QString text = decoder.decode(data);
    return decoder.hasError() ? QString::fromLatin1(data) : text;
}

/// The path an entry names, made absolute against @p baseDir. No check that it exists.
QString placeEntry(const QString& entry, const QString& baseDir) {
    QString path = entry;
    // A Windows-style relative path ("Album\01 Song.mp3"): a Linux path with folders always has a
    // slash, so a backslash with no slash at all can only be a separator.
    if (path.contains(QLatin1Char('\\')) && !path.contains(QLatin1Char('/'))) {
        path.replace(QLatin1Char('\\'), QLatin1Char('/'));
    }
    if (QDir::isAbsolutePath(path)) {
        return path;
    }
    return QDir::cleanPath(QDir(baseDir).absoluteFilePath(path));
}

/// The local path behind one entry, or nullopt for what the player cannot open (a stream URL, an
/// empty line).
std::optional<QString> resolveEntry(const QString& raw, const QString& baseDir) {
    const QString text = raw.trimmed();
    if (text.isEmpty()) {
        return std::nullopt;
    }
    if (text.startsWith(QLatin1String("file:"), Qt::CaseInsensitive)) {
        const QUrl url(text);
        if (url.isLocalFile() && !url.toLocalFile().isEmpty()) {
            return url.toLocalFile();
        }
        return std::nullopt;
    }
    // "http://…", "mms://…": two letters or more, so that a drive letter ("C:\…") is not a scheme.
    static const QRegularExpression scheme(QStringLiteral(R"(^[A-Za-z][A-Za-z0-9+.\-]+://)"));
    if (scheme.matchView(text).hasMatch()) {
        return std::nullopt;
    }
    return placeEntry(text, baseDir);
}

ReadResult parseM3u(const QString& text, const QString& baseDir) {
    ReadResult result;
    const QList<QStringView> lines = QStringView(text).split(QLatin1Char('\n'));
    for (const QStringView line : lines) {
        const QStringView trimmed = line.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char('#'))) {
            continue; // blank, `#EXTM3U`, `#EXTINF` and other comments
        }
        if (result.files.size() >= kMaxPlaylistEntries) {
            result.truncated = true;
            break;
        }
        if (const auto path = resolveEntry(trimmed.toString(), baseDir)) {
            result.files.append(*path);
        } else {
            ++result.ignored;
        }
    }
    return result;
}

ReadResult parsePls(const QString& text, const QString& baseDir) {
    static const QRegularExpression fileKey(QStringLiteral(R"(^file(\d{1,9})$)"),
                                            QRegularExpression::CaseInsensitiveOption);
    QMap<int, QString> byNumber; // `File3=` may come before `File1=`: the numbers give the order
    const QList<QStringView> lines = QStringView(text).split(QLatin1Char('\n'));
    for (const QStringView line : lines) {
        const QStringView trimmed = line.trimmed();
        const qsizetype equals = trimmed.indexOf(QLatin1Char('='));
        if (equals <= 0) {
            continue; // blank, `[playlist]`, a comment, a line without a value
        }
        const QStringView key = trimmed.left(equals).trimmed();
        const QRegularExpressionMatch match = fileKey.matchView(key);
        if (match.hasMatch()) {
            byNumber.insert(match.captured(1).toInt(), trimmed.mid(equals + 1).toString());
        }
    }
    ReadResult result;
    for (auto it = byNumber.cbegin(); it != byNumber.cend(); ++it) {
        if (result.files.size() >= kMaxPlaylistEntries) {
            result.truncated = true;
            break;
        }
        if (const auto path = resolveEntry(it.value(), baseDir)) {
            result.files.append(*path);
        } else {
            ++result.ignored;
        }
    }
    return result;
}

/// How @p path is written in a playlist living in @p baseDir: relative when it is inside that
/// folder, otherwise as it is.
QString entryText(const QString& path, const QString& baseDir) {
    if (!baseDir.isEmpty() && QDir::isAbsolutePath(path)) {
        const QString relative = QDir(baseDir).relativeFilePath(path);
        if (!QDir::isAbsolutePath(relative) && relative != QLatin1String("..") &&
            !relative.startsWith(QLatin1String("../"))) {
            return relative;
        }
    }
    return path;
}

/// A title on one line.
QString oneLine(QString text) {
    text.replace(QLatin1Char('\r'), QLatin1Char(' '));
    text.replace(QLatin1Char('\n'), QLatin1Char(' '));
    return text.trimmed();
}

bool hasLineBreak(const QString& text) {
    return text.contains(QLatin1Char('\n')) || text.contains(QLatin1Char('\r'));
}

int wholeSeconds(double seconds) {
    return seconds >= 0.0 && std::isfinite(seconds) ? static_cast<int>(std::lround(seconds)) : -1;
}

} // namespace

ReadResult parsePlaylist(const QByteArray& data, PlaylistFormat format, const QString& baseDir) {
    const QString text = decodeText(data);
    return format == PlaylistFormat::Pls ? parsePls(text, baseDir) : parseM3u(text, baseDir);
}

ReadResult readPlaylist(const QString& path) {
    ReadResult result;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        result.error = IoError::Unreadable;
        return result;
    }
    const QByteArray data = file.read(static_cast<qint64>(kMaxPlaylistBytes) + 1);
    if (file.error() != QFileDevice::NoError) {
        result.error = IoError::Unreadable;
        return result;
    }
    if (static_cast<std::size_t>(data.size()) > kMaxPlaylistBytes) {
        result.error = IoError::TooLarge;
        return result;
    }
    return parsePlaylist(data, formatForPath(path).value_or(PlaylistFormat::M3u),
                         QFileInfo(path).absolutePath());
}

QByteArray serializePlaylist(const QList<PlaylistEntry>& entries, PlaylistFormat format,
                             const QString& baseDir, int* omitted) {
    QString text;
    int left = 0;
    if (format == PlaylistFormat::Pls) {
        QString body;
        int number = 0;
        for (const PlaylistEntry& entry : entries) {
            if (entry.path.isEmpty() || hasLineBreak(entry.path)) {
                ++left;
                continue;
            }
            ++number;
            body += QStringLiteral("File%1=%2\n").arg(number).arg(entryText(entry.path, baseDir));
            const QString title = oneLine(entry.title);
            if (!title.isEmpty() || entry.seconds >= 0.0) {
                if (!title.isEmpty()) {
                    body += QStringLiteral("Title%1=%2\n").arg(number).arg(title);
                }
                body +=
                    QStringLiteral("Length%1=%2\n").arg(number).arg(wholeSeconds(entry.seconds));
            }
        }
        text = QStringLiteral("[playlist]\n") + body +
               QStringLiteral("NumberOfEntries=%1\nVersion=2\n").arg(number);
    } else {
        text = QStringLiteral("#EXTM3U\n");
        for (const PlaylistEntry& entry : entries) {
            if (entry.path.isEmpty() || hasLineBreak(entry.path)) {
                ++left;
                continue;
            }
            const QString title = oneLine(entry.title);
            if (!title.isEmpty() || entry.seconds >= 0.0) {
                text +=
                    QStringLiteral("#EXTINF:%1,%2\n").arg(wholeSeconds(entry.seconds)).arg(title);
            }
            text += entryText(entry.path, baseDir) + QLatin1Char('\n');
        }
    }
    if (omitted != nullptr) {
        *omitted = left;
    }
    return text.toUtf8();
}

WriteResult writePlaylist(const QString& path, const QList<PlaylistEntry>& entries) {
    WriteResult result;
    const PlaylistFormat format = formatForPath(path).value_or(PlaylistFormat::M3u8);
    const QByteArray data =
        serializePlaylist(entries, format, QFileInfo(path).absolutePath(), &result.omitted);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
        result.error = IoError::NotWritable;
    }
    return result;
}

} // namespace pulse::playlist

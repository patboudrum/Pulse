#include "lyrics/Lyrics.h"

#include "metadata/EmbeddedLyrics.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStringConverter>
#include <QStringView>

#include <algorithm>
#include <filesystem>

namespace pulse::lyrics {

namespace {

std::filesystem::path toFilesystemPath(const QString& path) {
#ifdef Q_OS_WIN
    return std::filesystem::path(path.toStdU16String());
#else
    return std::filesystem::path(QFile::encodeName(path).toStdString());
#endif
}

// ---- Text decoding ---------------------------------------------------------------------------

/// The characters Windows-1252 puts in 0x80..0x9F, where Latin-1 has control codes (0 = unused).
constexpr char16_t kWindows1252High[32] = {
    0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
    0x2039, 0x0152, 0,      0x017D, 0,      0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022,
    0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0,      0x017E, 0x0178};

QString fromWindows1252(const QByteArray& bytes) {
    QString out;
    out.reserve(bytes.size());
    for (const char c : bytes) {
        const auto b = static_cast<unsigned char>(c);
        if (b >= 0x80 && b < 0xA0 && kWindows1252High[b - 0x80] != 0) {
            out.append(QChar(kWindows1252High[b - 0x80]));
        } else {
            out.append(QChar(b));
        }
    }
    return out;
}

bool startsWith(const QByteArray& bytes, std::initializer_list<unsigned char> prefix) {
    if (bytes.size() < static_cast<qsizetype>(prefix.size())) {
        return false;
    }
    qsizetype i = 0;
    for (const unsigned char b : prefix) {
        if (static_cast<unsigned char>(bytes.at(i++)) != b) {
            return false;
        }
    }
    return true;
}

QString decodeWith(QStringConverter::Encoding encoding, const QByteArray& bytes) {
    QStringDecoder decoder(encoding, QStringConverter::Flag::Stateless);
    const QString text = decoder.decode(bytes);
    return decoder.hasError() ? QString() : text;
}

// ---- LRC ----------------------------------------------------------------------------------------

/// "mm:ss", "mm:ss.xx", "mm:ss.xxx" (the separator before the fraction may also be ':' or ',').
bool parseTimeTag(QStringView tag, qint64& ms) {
    qsizetype i = 0;
    const auto number = [&](int maxDigits, qint64& value, int& digits) {
        value = 0;
        digits = 0;
        while (i < tag.size() && tag[i].isDigit() && tag[i].unicode() < 128 && digits < maxDigits) {
            value = value * 10 + (tag[i].unicode() - u'0');
            ++digits;
            ++i;
        }
        return digits > 0;
    };
    qint64 minutes = 0;
    qint64 seconds = 0;
    qint64 fraction = 0;
    int digits = 0;
    if (!number(3, minutes, digits) || i >= tag.size() || tag[i] != u':') {
        return false;
    }
    ++i;
    if (!number(2, seconds, digits) || seconds > 99) {
        return false;
    }
    qint64 fractionMs = 0;
    if (i < tag.size()) {
        if (tag[i] != u'.' && tag[i] != u':' && tag[i] != u',') {
            return false;
        }
        ++i;
        if (!number(3, fraction, digits)) {
            return false;
        }
        fractionMs = digits == 1 ? fraction * 100 : digits == 2 ? fraction * 10 : fraction;
    }
    if (i != tag.size()) {
        return false;
    }
    ms = (minutes * 60 + seconds) * 1000 + fractionMs;
    return true;
}

/// "ar:Queen", "offset:+250": an LRC information tag (a name of letters, a colon).
bool isInfoTag(QStringView tag) {
    const qsizetype colon = tag.indexOf(u':');
    if (colon < 1 || colon > 12) {
        return false;
    }
    return std::all_of(tag.begin(), tag.begin() + colon,
                       [](QChar c) { return c.unicode() < 128 && c.isLetter(); });
}

QStringList splitLines(QString text) {
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    return text.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
}

QString clipped(QString text) {
    if (text.size() > kMaxLyricLineLength) {
        text.truncate(kMaxLyricLineLength);
    }
    return text;
}

} // namespace

int Lyrics::lineAt(qint64 positionMs) const {
    if (!synced) {
        return -1;
    }
    const auto after = std::upper_bound(lines.begin(), lines.end(), positionMs,
                                        [](qint64 t, const Line& line) { return t < line.timeMs; });
    return static_cast<int>(after - lines.begin()) - 1;
}

QString decodeText(const QByteArray& bytes) {
    if (bytes.isEmpty()) {
        return {};
    }
    // A byte-order mark says what the file is.
    if (startsWith(bytes, {0xFF, 0xFE, 0x00, 0x00})) {
        return decodeWith(QStringConverter::Utf32LE, bytes.mid(4));
    }
    if (startsWith(bytes, {0x00, 0x00, 0xFE, 0xFF})) {
        return decodeWith(QStringConverter::Utf32BE, bytes.mid(4));
    }
    if (startsWith(bytes, {0xFF, 0xFE})) {
        return decodeWith(QStringConverter::Utf16LE, bytes.mid(2));
    }
    if (startsWith(bytes, {0xFE, 0xFF})) {
        return decodeWith(QStringConverter::Utf16BE, bytes.mid(2));
    }
    // 8-bit text has no NUL bytes: a file that has some is something else.
    if (bytes.contains('\0')) {
        return {};
    }
    if (startsWith(bytes, {0xEF, 0xBB, 0xBF})) {
        return decodeWith(QStringConverter::Utf8, bytes.mid(3));
    }
    const QString utf8 = decodeWith(QStringConverter::Utf8, bytes);
    return utf8.isEmpty() ? fromWindows1252(bytes) : utf8;
}

Lyrics parseLrc(const QString& text, Source source) {
    static const QRegularExpression wordTime(
        QStringLiteral(R"(<\d{1,3}:\d{1,2}(?:[.:,]\d{1,3})?>)"));

    Lyrics result;
    result.source = source;
    qint64 offsetMs = 0;
    bool hasText = false;

    for (const QString& rawLine : splitLines(text)) {
        if (result.lines.size() >= kMaxLyricLines) {
            break;
        }
        QStringView rest = QStringView(rawLine).trimmed();
        QList<qint64> times;
        while (rest.startsWith(u'[')) {
            const qsizetype close = rest.indexOf(u']');
            if (close < 0) {
                break;
            }
            const QStringView tag = rest.mid(1, close - 1);
            qint64 ms = 0;
            if (parseTimeTag(tag, ms)) {
                times.append(ms);
                rest = rest.mid(close + 1).trimmed();
            } else if (times.isEmpty() && isInfoTag(tag)) {
                if (tag.startsWith(u"offset:", Qt::CaseInsensitive)) {
                    bool ok = false;
                    const int value = tag.mid(7).trimmed().toInt(&ok);
                    if (ok) {
                        offsetMs = value;
                    }
                }
                rest = {};
                break;
            } else {
                break; // "[Chorus]" after the time stamps: part of the text
            }
        }
        if (times.isEmpty()) {
            continue; // information, or a line of a text that is not synchronised
        }
        QString lineText = rest.toString();
        if (lineText.contains(u'<')) {
            lineText.remove(wordTime);
        }
        lineText = clipped(lineText.simplified().isEmpty() ? QString() : lineText.trimmed());
        hasText = hasText || !lineText.isEmpty();
        for (const qint64 ms : times) {
            if (result.lines.size() >= kMaxLyricLines) {
                break;
            }
            result.lines.append({ms, lineText});
        }
    }

    if (!hasText) {
        return {};
    }
    for (Line& line : result.lines) {
        line.timeMs = std::max<qint64>(0, line.timeMs - offsetMs);
    }
    std::stable_sort(result.lines.begin(), result.lines.end(),
                     [](const Line& a, const Line& b) { return a.timeMs < b.timeMs; });
    result.synced = true;
    return result;
}

Lyrics parsePlain(const QString& text, Source source) {
    Lyrics result;
    result.source = source;
    bool previousBlank = true; // drops the blank lines that open the text
    for (const QString& rawLine : splitLines(text)) {
        if (result.lines.size() >= kMaxLyricLines) {
            break;
        }
        QString line = rawLine;
        while (!line.isEmpty() && line.back().isSpace()) {
            line.chop(1);
        }
        const bool blank = line.isEmpty();
        if (blank && previousBlank) {
            continue;
        }
        previousBlank = blank;
        result.lines.append({-1, clipped(line)});
    }
    while (!result.lines.isEmpty() && result.lines.last().text.isEmpty()) {
        result.lines.removeLast();
    }
    return result;
}

Lyrics parseAny(const QString& text, Source source) {
    Lyrics synced = parseLrc(text, source);
    return synced.isEmpty() ? parsePlain(text, source) : synced;
}

namespace {

/// The text of a lyrics file next to the audio file (`<name>.<extension>`, the extension in lower
/// or upper case); empty when there is none, it is too big or it is no text.
QString readSidecar(const QFileInfo& audio, const QString& extension) {
    for (const QString& ext : {extension.toLower(), extension.toUpper()}) {
        const QFileInfo candidate(
            audio.dir().filePath(audio.completeBaseName() + QLatin1Char('.') + ext));
        // Regular files only: opening a named pipe would wait for ever.
        if (!candidate.isFile() || candidate.size() > kMaxLyricsFileBytes) {
            continue;
        }
        QFile file(candidate.filePath());
        if (!file.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QString text = decodeText(file.read(kMaxLyricsFileBytes));
        if (!text.trimmed().isEmpty()) {
            return text;
        }
    }
    return {};
}

} // namespace

Lyrics findLyrics(const QString& audioPath) {
    if (audioPath.isEmpty()) {
        return {};
    }
    const QFileInfo audio(audioPath);

    // 1. an .lrc file next to the audio file (kept for later when it has no time stamps)
    const QString lrcText = readSidecar(audio, QStringLiteral("lrc"));
    if (!lrcText.isEmpty()) {
        if (Lyrics lyrics = parseLrc(lrcText, Source::LrcFile); !lyrics.isEmpty()) {
            return lyrics;
        }
    }

    // 2. and 3. the tags
    const auto embedded = pulse::metadata::readEmbeddedLyrics(toFilesystemPath(audioPath));
    QString tagText;
    if (embedded) {
        if (!embedded->synced.empty()) {
            Lyrics lyrics;
            lyrics.source = Source::TagSynced;
            lyrics.synced = true;
            bool hasText = false;
            for (const auto& line : embedded->synced) {
                const QString text = clipped(
                    QString::fromUtf8(line.text.data(), static_cast<qsizetype>(line.text.size()))
                        .trimmed());
                hasText = hasText || !text.isEmpty();
                lyrics.lines.append({std::max<qint64>(0, line.timeMs), text});
            }
            if (hasText) {
                std::stable_sort(lyrics.lines.begin(), lyrics.lines.end(),
                                 [](const Line& a, const Line& b) { return a.timeMs < b.timeMs; });
                return lyrics;
            }
        }
        tagText =
            QString::fromUtf8(embedded->text.data(), static_cast<qsizetype>(embedded->text.size()));
        if (!tagText.isEmpty()) {
            if (Lyrics lyrics = parseLrc(tagText, Source::TagText); !lyrics.isEmpty()) {
                return lyrics;
            }
        }
    }

    // 4. the .lrc file, as plain text
    if (!lrcText.isEmpty()) {
        if (Lyrics lyrics = parsePlain(lrcText, Source::LrcFile); !lyrics.isEmpty()) {
            return lyrics;
        }
    }
    // 5. a .txt file next to the audio file
    if (const QString txt = readSidecar(audio, QStringLiteral("txt")); !txt.isEmpty()) {
        if (Lyrics lyrics = parsePlain(txt, Source::TextFile); !lyrics.isEmpty()) {
            return lyrics;
        }
    }
    // 6. the text of the tags
    if (!tagText.isEmpty()) {
        return parsePlain(tagText, Source::TagText);
    }
    return {};
}

} // namespace pulse::lyrics

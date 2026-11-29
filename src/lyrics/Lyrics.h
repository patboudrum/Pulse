#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

namespace pulse::lyrics {

/// One line of lyrics. In synchronised lyrics `timeMs` is when the line starts being sung; in plain
/// lyrics it is -1. An empty `text` is a gap (an instrumental part, a blank between verses).
struct Line {
    qint64 timeMs = -1;
    QString text;
};

/// Where the lyrics of a track came from.
enum class Source {
    None,
    LrcFile,   ///< `<name>.lrc` next to the audio file
    TagSynced, ///< a time-stamped ID3v2 SYLT frame
    TagText,   ///< the text field of the tags (USLT, LYRICS, ©lyr…)
    TextFile,  ///< `<name>.txt` next to the audio file
    Online, ///< fetched from an online service, with the user's consent (phase 9.3); never found by
            ///< `findLyrics`
};

/// The lyrics of a track. `synced` lines are sorted by time; plain lines are in reading order.
struct Lyrics {
    Source source = Source::None;
    bool synced = false;
    QList<Line> lines;

    [[nodiscard]] bool isEmpty() const { return lines.isEmpty(); }
    /// The row of the line being sung at @p positionMs: the last one that has started; -1 before
    /// the first line, and always -1 for plain lyrics.
    [[nodiscard]] int lineAt(qint64 positionMs) const;
};

/// Bounds on what is taken in: a lyrics file is a few kilobytes; more is not lyrics.
inline constexpr qint64 kMaxLyricsFileBytes = 1024 * 1024;
inline constexpr int kMaxLyricLines = 5000;
inline constexpr int kMaxLyricLineLength = 2000;

/// Turns the bytes of a text file into text: UTF-8 / UTF-16 / UTF-32 with a byte-order mark, UTF-8
/// without one, otherwise Windows-1252 (what an old .lrc or .txt file is, most of the time).
/// Returns an empty string for something that is not text (a NUL byte in an 8-bit file).
[[nodiscard]] QString decodeText(const QByteArray& bytes);

/// Reads LRC text: lines starting with one or more `[mm:ss.xx]` time stamps (`[mm:ss]` and
/// `[mm:ss.xxx]` too, `[mm:ss:xx]` as some editors write it); `[offset:±ms]` shifts every time
/// (positive: the lines come earlier); the other `[tag:value]` lines (`ar`, `ti`, `al`, `by`…) are
/// information, not lyrics; the word time stamps of the "enhanced" format (`<mm:ss.xx>`) are
/// dropped, the line keeps its own. A line without a time stamp is not part of synchronised lyrics
/// and is ignored. Returns nothing (`isEmpty`) when no line has a time stamp: the text is not LRC.
/// @p source is only recorded in the result.
[[nodiscard]] Lyrics parseLrc(const QString& text, Source source = Source::LrcFile);

/// Plain lyrics: the lines as written, trailing spaces removed, the blank lines around the text
/// dropped and runs of blank lines inside it reduced to one.
[[nodiscard]] Lyrics parsePlain(const QString& text, Source source = Source::TextFile);

/// The lyrics of @p text, whatever it is: LRC when it has time stamps, plain otherwise.
[[nodiscard]] Lyrics parseAny(const QString& text, Source source);

/// Looks for the lyrics of the audio file @p audioPath and returns the best found, or an empty
/// result. Synchronised beats plain; what sits next to the file beats what is in its tags (it was
/// put there on purpose); so, in order:
///
///   1. `<name>.lrc` next to the file, when it has time stamps
///   2. the time-stamped SYLT frame of the tags
///   3. the text field of the tags when it is LRC text
///   4. `<name>.lrc` without time stamps, as plain text
///   5. `<name>.txt` next to the file
///   6. the text field of the tags
///
/// (`<name>` is the file's name without its extension; the extension of the lyrics file is looked
/// for in lower and upper case.) Blocking: reads files; call it off the UI thread. Never throws,
/// whatever the files contain.
[[nodiscard]] Lyrics findLyrics(const QString& audioPath);

} // namespace pulse::lyrics

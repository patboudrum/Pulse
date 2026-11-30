// Local lyrics (phase 9.2): the LRC and plain-text readers, the text decoder, the lyrics in the
// tags (ID3v2 USLT / SYLT, Vorbis LYRICS, MP4 ©lyr) and the search that picks the best source. The
// audio files are the fixtures of tests/data, given lyrics with TagLib itself.

#include "lyrics/Lyrics.h"
#include "metadata/EmbeddedLyrics.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

#include <fileref.h>
#include <flacfile.h>
#include <id3v2tag.h>
#include <mpegfile.h>
#include <synchronizedlyricsframe.h>
#include <tpropertymap.h>
#include <tstring.h>
#include <tstringlist.h>
#include <unsynchronizedlyricsframe.h>

#ifndef Q_OS_WIN
#include <sys/stat.h>
#endif

using namespace pulse::lyrics;
using pulse::metadata::readEmbeddedLyrics;

namespace {

QString fixture(const char* name) {
    return QString::fromUtf8(PULSE_SOURCE_DIR) + "/tests/data/" + name;
}

std::filesystem::path toPath(const QString& s) {
    return std::filesystem::path(QFile::encodeName(s).toStdString());
}

bool writeFile(const QString& path, const QByteArray& bytes) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

/// A copy of a fixture in @p dir under @p name.
QString copyFixture(const char* fixtureName, const QString& dir, const QString& name) {
    const QString target = QDir(dir).filePath(name);
    QFile::remove(target);
    return QFile::copy(fixture(fixtureName), target) ? target : QString();
}

QStringList texts(const Lyrics& lyrics) {
    QStringList out;
    for (const Line& line : lyrics.lines) {
        out << line.text;
    }
    return out;
}

QList<qint64> times(const Lyrics& lyrics) {
    QList<qint64> out;
    for (const Line& line : lyrics.lines) {
        out << line.timeMs;
    }
    return out;
}

// ---- tags
// --------------------------------------------------------------------------------------------------

/// Gives the MP3 @p path an ID3v2 USLT frame with @p text.
bool setUsltFrame(const QString& path, const QString& text) {
    TagLib::MPEG::File file(path.toLocal8Bit().constData());
    if (!file.isValid()) {
        return false;
    }
    auto* frame = new TagLib::ID3v2::UnsynchronizedLyricsFrame(TagLib::String::UTF8);
    frame->setText(TagLib::String(text.toUtf8().constData(), TagLib::String::UTF8));
    file.ID3v2Tag(true)->addFrame(frame);
    return file.save();
}

struct Sylt {
    unsigned int ms;
    QString text;
};

/// Gives the MP3 @p path an ID3v2 SYLT frame.
bool setSyltFrame(const QString& path, const QList<Sylt>& entries,
                  TagLib::ID3v2::SynchronizedLyricsFrame::TimestampFormat format =
                      TagLib::ID3v2::SynchronizedLyricsFrame::AbsoluteMilliseconds,
                  TagLib::ID3v2::SynchronizedLyricsFrame::Type type =
                      TagLib::ID3v2::SynchronizedLyricsFrame::Lyrics) {
    TagLib::MPEG::File file(path.toLocal8Bit().constData());
    if (!file.isValid()) {
        return false;
    }
    auto* frame = new TagLib::ID3v2::SynchronizedLyricsFrame(TagLib::String::UTF8);
    TagLib::ID3v2::SynchronizedLyricsFrame::SynchedTextList list;
    for (const Sylt& e : entries) {
        list.append({e.ms, TagLib::String(e.text.toUtf8().constData(), TagLib::String::UTF8)});
    }
    frame->setSynchedText(list);
    frame->setTimestampFormat(format);
    frame->setType(type);
    frame->setLanguage("eng");
    file.ID3v2Tag(true)->addFrame(frame);
    return file.save();
}

/// Sets the generic LYRICS property (Vorbis comment, MP4 ©lyr…).
bool setLyricsProperty(const QString& path, const QString& text, const char* key = "LYRICS") {
    TagLib::FileRef file(path.toLocal8Bit().constData());
    if (file.isNull()) {
        return false;
    }
    TagLib::PropertyMap properties = file.properties();
    properties.replace(
        key, TagLib::StringList(TagLib::String(text.toUtf8().constData(), TagLib::String::UTF8)));
    file.setProperties(properties);
    return file.save();
}

const QString kLrc =
    QStringLiteral("[ar:Queen]\n[ti:Song]\n[00:01.00]First\n[00:05.50]Second\n[00:09.25]Third\n");

} // namespace

class TestLyrics : public QObject {
    Q_OBJECT

private slots:
    // LRC
    void lrcLinesAndTimes();
    void lrcTimeFormats_data();
    void lrcTimeFormats();
    void lrcSeveralTimeStampsOnALine();
    void lrcLinesAreSortedByTime();
    void lrcOffsetShiftsEveryLine();
    void lrcInformationTagsAreNotLyrics();
    void lrcEnhancedWordTimesAreDropped();
    void lrcLinesWithoutTimeStampsAreIgnored();
    void lrcEmptyLinesAreGaps();
    void lrcWithoutTimeStampsIsNotLrc();
    void lrcOnlyEmptyLinesIsNothing();
    void lrcBadTagsAreText();
    void lrcIsBounded();
    void lineAtFindsTheLineBeingSung();
    // plain
    void plainKeepsLinesAndTidiesBlanks();
    void parseAnyChoosesTheFormat();
    // decoding
    void decodeUtf8WithAndWithoutBom();
    void decodeUtf16AndUtf32WithBom();
    void decodeFallsBackToWindows1252();
    void decodeRefusesBinary();
    // tags
    void readsTheUsltFrameOfAnMp3();
    void readsTheSyltFrameOfAnMp3();
    void ignoresASyltThatIsNotInMillisecondsOrNotLyrics();
    void readsTheLyricsOfOtherFormats_data();
    void readsTheLyricsOfOtherFormats();
    void filesWithoutLyricsGiveNothing();
    void damagedFilesDoNotThrow();
    // finding
    void findsAnLrcFileNextToTheTrack();
    void anUpperCaseExtensionIsFound();
    void syncedBeatsPlainAndSidecarBeatsTags();
    void aTextFileIsUsedWhenNothingIsSynced();
    void tagsAreUsedWhenNothingIsNextToTheTrack();
    void lrcTextInTheTagsIsSynced();
    void anLrcFileWithoutTimeStampsIsPlainText();
    void nothingFoundIsEmpty();
    void notTextAndHugeFilesAreIgnored();
    void aDirectoryOrAPipeNamedLikeALyricsFileIsIgnored();
    void aFileNameWithSpecialCharacters();
};

// ---- LRC
// ----------------------------------------------------------------------------------------------------

void TestLyrics::lrcLinesAndTimes() {
    const Lyrics lyrics = parseLrc(kLrc);
    QVERIFY(lyrics.synced);
    QCOMPARE(lyrics.source, Source::LrcFile);
    QCOMPARE(texts(lyrics), (QStringList{"First", "Second", "Third"}));
    QCOMPARE(times(lyrics), (QList<qint64>{1000, 5500, 9250}));
}

void TestLyrics::lrcTimeFormats_data() {
    QTest::addColumn<QString>("tag");
    QTest::addColumn<qint64>("ms");
    QTest::newRow("mm:ss") << "[01:02]" << qint64(62000);
    QTest::newRow("centiseconds") << "[01:02.34]" << qint64(62340);
    QTest::newRow("milliseconds") << "[01:02.345]" << qint64(62345);
    QTest::newRow("one digit of fraction") << "[00:07.5]" << qint64(7500);
    QTest::newRow("colon before the fraction") << "[00:07:25]" << qint64(7250);
    QTest::newRow("comma before the fraction") << "[00:07,25]" << qint64(7250);
    QTest::newRow("minutes beyond 59") << "[100:00.00]" << qint64(6000000);
    QTest::newRow("short fields") << "[1:2]" << qint64(62000);
    QTest::newRow("spaces around the line") << "  [00:03.00]" << qint64(3000);
}

void TestLyrics::lrcTimeFormats() {
    QFETCH(QString, tag);
    QFETCH(qint64, ms);
    const Lyrics lyrics = parseLrc(tag + "la la");
    QCOMPARE(lyrics.lines.size(), 1);
    QCOMPARE(lyrics.lines.first().timeMs, ms);
    QCOMPARE(lyrics.lines.first().text, QStringLiteral("la la"));
}

void TestLyrics::lrcSeveralTimeStampsOnALine() {
    const Lyrics lyrics = parseLrc("[00:10.00][00:30.00] [01:00.00]Chorus\n[00:20.00]Verse");
    QCOMPARE(texts(lyrics), (QStringList{"Chorus", "Verse", "Chorus", "Chorus"}));
    QCOMPARE(times(lyrics), (QList<qint64>{10000, 20000, 30000, 60000}));
}

void TestLyrics::lrcLinesAreSortedByTime() {
    // Same time: the order of the file is kept.
    const Lyrics lyrics = parseLrc("[00:09.00]c\n[00:01.00]a\n[00:01.00]b\n");
    QCOMPARE(texts(lyrics), (QStringList{"a", "b", "c"}));
}

void TestLyrics::lrcOffsetShiftsEveryLine() {
    // A positive offset makes the lyrics come earlier; nothing goes before 0.
    Lyrics lyrics = parseLrc("[offset:+500]\n[00:01.00]a\n[00:00.20]b");
    QCOMPARE(times(lyrics), (QList<qint64>{0, 500}));
    lyrics = parseLrc("[00:01.00]a\n[Offset: -250]");
    QCOMPARE(times(lyrics), (QList<qint64>{1250}));
    lyrics = parseLrc("[offset:abc]\n[00:01.00]a"); // not a number: ignored
    QCOMPARE(times(lyrics), (QList<qint64>{1000}));
}

void TestLyrics::lrcInformationTagsAreNotLyrics() {
    const Lyrics lyrics = parseLrc(
        "[ti:Title]\n[ar:Artist]\n[al:Album]\n[by:me]\n[length: 03:20]\n[00:01.00]Only this");
    QCOMPARE(texts(lyrics), (QStringList{"Only this"}));
}

void TestLyrics::lrcEnhancedWordTimesAreDropped() {
    const Lyrics lyrics =
        parseLrc("[00:01.00]<00:01.00>Hel<00:01.40>lo <00:02.00>world\n[00:05.00]a < b > c");
    QCOMPARE(texts(lyrics), (QStringList{"Hello world", "a < b > c"}));
}

void TestLyrics::lrcLinesWithoutTimeStampsAreIgnored() {
    const Lyrics lyrics = parseLrc("Intro text\n[00:01.00]a\n[Chorus]\n[00:02.00]b\nthe end");
    QCOMPARE(texts(lyrics), (QStringList{"a", "b"}));
}

void TestLyrics::lrcEmptyLinesAreGaps() {
    const Lyrics lyrics = parseLrc("[00:01.00]a\n[00:04.00]\n[00:08.00]b\r\n");
    QCOMPARE(texts(lyrics), (QStringList{"a", "", "b"}));
    QCOMPARE(lyrics.lineAt(5000), 1); // the gap is a line: nothing is highlighted in it
}

void TestLyrics::lrcWithoutTimeStampsIsNotLrc() {
    QVERIFY(parseLrc("Just words\nand more words").isEmpty());
    QVERIFY(parseLrc("").isEmpty());
    QVERIFY(parseLrc("[ar:Someone]\n[ti:Something]").isEmpty());
}

void TestLyrics::lrcOnlyEmptyLinesIsNothing() {
    QVERIFY(parseLrc("[00:01.00]\n[00:02.00]  \n").isEmpty());
}

void TestLyrics::lrcBadTagsAreText() {
    // None of these is a time stamp: they are not synchronised lines.
    QVERIFY(parseLrc("[00:99.00]a").lines.size() == 1); // 99 s is tolerated
    QVERIFY(parseLrc("[00:100]a").isEmpty());
    QVERIFY(parseLrc("[1234:00]a").isEmpty());
    QVERIFY(parseLrc("[00:1x]a").isEmpty());
    QVERIFY(parseLrc("[00:01.]a").isEmpty());
    QVERIFY(parseLrc("[00:01.2345]a").isEmpty());
    QVERIFY(parseLrc("[00:01").isEmpty()); // no closing bracket
    QVERIFY(parseLrc("[:01.00]a").isEmpty());
    // A tag after the time stamps stays in the text.
    const Lyrics lyrics = parseLrc("[00:01.00][Chorus] la");
    QCOMPARE(texts(lyrics), (QStringList{"[Chorus] la"}));
}

void TestLyrics::lrcIsBounded() {
    QString big;
    for (int i = 0; i < kMaxLyricLines + 500; ++i) {
        big += QStringLiteral("[%1:%2.00]line %3\n")
                   .arg(i / 60, 2, 10, QLatin1Char('0'))
                   .arg(i % 60, 2, 10, QLatin1Char('0'))
                   .arg(i);
    }
    QCOMPARE(parseLrc(big).lines.size(), kMaxLyricLines);

    const Lyrics longLine =
        parseLrc("[00:01.00]" + QString(kMaxLyricLineLength + 500, QLatin1Char('x')));
    QCOMPARE(longLine.lines.first().text.size(), kMaxLyricLineLength);

    // Ten thousand time stamps on one line do not make ten thousand lines.
    QString stamps;
    for (int i = 0; i < 10000; ++i) {
        stamps += QStringLiteral("[00:01.00]");
    }
    QVERIFY(parseLrc(stamps + "x").lines.size() <= kMaxLyricLines);
}

void TestLyrics::lineAtFindsTheLineBeingSung() {
    const Lyrics lyrics = parseLrc(kLrc);
    QCOMPARE(lyrics.lineAt(0), -1);
    QCOMPARE(lyrics.lineAt(999), -1);
    QCOMPARE(lyrics.lineAt(1000), 0);
    QCOMPARE(lyrics.lineAt(5499), 0);
    QCOMPARE(lyrics.lineAt(5500), 1);
    QCOMPARE(lyrics.lineAt(9250), 2);
    QCOMPARE(lyrics.lineAt(3600000), 2);
    QCOMPARE(parsePlain("a\nb").lineAt(5000), -1); // plain lyrics have no time
    QCOMPARE(Lyrics().lineAt(5000), -1);
}

// ---- plain text
// ---------------------------------------------------------------------------------------------

void TestLyrics::plainKeepsLinesAndTidiesBlanks() {
    const Lyrics lyrics = parsePlain("\n\n  First line  \r\nSecond\t\n\n\n\nThird\n\n");
    QVERIFY(!lyrics.synced);
    QCOMPARE(lyrics.source, Source::TextFile);
    QCOMPARE(texts(lyrics), (QStringList{"  First line", "Second", "", "Third"}));
    QCOMPARE(times(lyrics), (QList<qint64>{-1, -1, -1, -1}));
    QVERIFY(parsePlain("  \n\n \r\n").isEmpty());
    QCOMPARE(parsePlain("a\rb").lines.size(), 2); // an old Mac line break
}

void TestLyrics::parseAnyChoosesTheFormat() {
    QVERIFY(parseAny(kLrc, Source::TagText).synced);
    QCOMPARE(parseAny(kLrc, Source::TagText).source, Source::TagText);
    const Lyrics plain = parseAny("one\ntwo", Source::TagText);
    QVERIFY(!plain.synced);
    QCOMPARE(plain.source, Source::TagText);
}

// ---- decoding
// -----------------------------------------------------------------------------------------------

void TestLyrics::decodeUtf8WithAndWithoutBom() {
    const QString text = QString::fromUtf8("café — « ça » ☺");
    QCOMPARE(decodeText(text.toUtf8()), text);
    QCOMPARE(decodeText(QByteArray("\xEF\xBB\xBF") + text.toUtf8()), text);
}

void TestLyrics::decodeUtf16AndUtf32WithBom() {
    const QString text = QString::fromUtf8("naïve 日本語 ☺");
    QByteArray le("\xFF\xFE", 2);
    QByteArray be("\xFE\xFF", 2);
    for (const QChar c : text) {
        le.append(char(c.unicode() & 0xFF)).append(char(c.unicode() >> 8));
        be.append(char(c.unicode() >> 8)).append(char(c.unicode() & 0xFF));
    }
    QCOMPARE(decodeText(le), text);
    QCOMPARE(decodeText(be), text);
    QByteArray utf32("\xFF\xFE\x00\x00", 4);
    for (const char32_t c : text.toStdU32String()) {
        for (int shift = 0; shift < 32; shift += 8) {
            utf32.append(char((c >> shift) & 0xFF));
        }
    }
    QCOMPARE(decodeText(utf32), text);
}

void TestLyrics::decodeFallsBackToWindows1252() {
    // "Café ’quoted’ — 5€": not UTF-8 (a lone 0xE9), with the cp1252 punctuation of 0x80..0x9F.
    const QByteArray bytes("Caf\xE9 \x91quoted\x92 \x97 5\x80");
    QCOMPARE(decodeText(bytes), QString::fromUtf8("Café ‘quoted’ — 5€"));
    // An undefined position stays what Latin-1 says.
    QCOMPARE(decodeText(QByteArray("a\x81z")),
             QString(QStringLiteral("a") + QChar(0x81) + QStringLiteral("z")));
}

void TestLyrics::decodeRefusesBinary() {
    QVERIFY(decodeText(QByteArray("ab\0cd", 5)).isEmpty());
    QVERIFY(decodeText(QByteArray()).isEmpty());
    (void)decodeText(
        QByteArray("\xFF\xFE\x00", 3)); // a UTF-16 file cut in the middle of a character: no crash
}

// ---- tags
// ---------------------------------------------------------------------------------------------------

void TestLyrics::readsTheUsltFrameOfAnMp3() {
    QTemporaryDir dir;
    const QString mp3 = copyFixture("sine.mp3", dir.path(), "a.mp3");
    QVERIFY(!mp3.isEmpty());
    QVERIFY(!readEmbeddedLyrics(toPath(mp3))); // none yet
    QVERIFY(setUsltFrame(mp3, QString::fromUtf8("Première ligne\nSeconde ligne")));
    const auto lyrics = readEmbeddedLyrics(toPath(mp3));
    QVERIFY(lyrics);
    QVERIFY(lyrics->synced.empty());
    QCOMPARE(QString::fromStdString(lyrics->text),
             QString::fromUtf8("Première ligne\nSeconde ligne"));
}

void TestLyrics::readsTheSyltFrameOfAnMp3() {
    QTemporaryDir dir;
    const QString mp3 = copyFixture("sine.mp3", dir.path(), "a.mp3");
    QVERIFY(setSyltFrame(mp3,
                         {{1000, "One\n"}, {4000, "\nTwo"}, {9000, QString::fromUtf8("Trois é")}}));
    const auto lyrics = readEmbeddedLyrics(toPath(mp3));
    QVERIFY(lyrics);
    QCOMPARE(lyrics->synced.size(), size_t(3));
    QCOMPARE(lyrics->synced[0].timeMs, 1000);
    QCOMPARE(QString::fromStdString(lyrics->synced[0].text),
             QStringLiteral("One")); // the line break is not the text
    QCOMPARE(QString::fromStdString(lyrics->synced[1].text), QStringLiteral("Two"));
    QCOMPARE(QString::fromStdString(lyrics->synced[2].text), QString::fromUtf8("Trois é"));
}

void TestLyrics::ignoresASyltThatIsNotInMillisecondsOrNotLyrics() {
    QTemporaryDir dir;
    const QString frames = copyFixture("sine.mp3", dir.path(), "frames.mp3");
    QVERIFY(setSyltFrame(frames, {{10, "x"}},
                         TagLib::ID3v2::SynchronizedLyricsFrame::AbsoluteMpegFrames));
    QVERIFY(!readEmbeddedLyrics(toPath(frames)));
    const QString chords = copyFixture("sine.mp3", dir.path(), "chords.mp3");
    QVERIFY(setSyltFrame(chords, {{10, "Am"}},
                         TagLib::ID3v2::SynchronizedLyricsFrame::AbsoluteMilliseconds,
                         TagLib::ID3v2::SynchronizedLyricsFrame::Chord));
    QVERIFY(!readEmbeddedLyrics(toPath(chords)));
}

void TestLyrics::readsTheLyricsOfOtherFormats_data() {
    QTest::addColumn<QString>("fixtureName");
    QTest::newRow("flac (Vorbis comment)") << "sine.flac";
    QTest::newRow("ogg (Vorbis comment)") << "sine.ogg";
    QTest::newRow("opus") << "sine.opus";
    QTest::newRow("m4a (©lyr)") << "sine.m4a";
    QTest::newRow("wma (WM/Lyrics)") << "sine.wma";
    QTest::newRow("mp3 (USLT, through the generic property)") << "sine.mp3";
}

void TestLyrics::readsTheLyricsOfOtherFormats() {
    QFETCH(QString, fixtureName);
    QTemporaryDir dir;
    const QString file = copyFixture(fixtureName.toUtf8().constData(), dir.path(),
                                     "a." + QFileInfo(fixtureName).suffix());
    QVERIFY(!file.isEmpty());
    QVERIFY(!readEmbeddedLyrics(toPath(file)));
    QVERIFY(setLyricsProperty(file, QString::fromUtf8("Ligne un\nLigne deux")));
    const auto lyrics = readEmbeddedLyrics(toPath(file));
    QVERIFY2(lyrics, "the lyrics written with TagLib are not read back");
    QCOMPARE(QString::fromStdString(lyrics->text), QString::fromUtf8("Ligne un\nLigne deux"));
}

void TestLyrics::filesWithoutLyricsGiveNothing() {
    for (const char* name : {"sine.mp3", "sine.flac", "sine.ogg", "sine.m4a", "mono_22k.ogg"}) {
        QVERIFY2(!readEmbeddedLyrics(toPath(fixture(name))), name);
    }
    QVERIFY(!readEmbeddedLyrics(toPath(fixture("generate_fixtures.sh")))); // not audio
    QVERIFY(!readEmbeddedLyrics(toPath(fixture("missing.mp3"))));
    QVERIFY(!readEmbeddedLyrics(std::filesystem::path()));
}

void TestLyrics::damagedFilesDoNotThrow() {
    QTemporaryDir dir;
    const QString mp3 = copyFixture("sine.mp3", dir.path(), "a.mp3");
    QVERIFY(setSyltFrame(mp3, {{1000, "One"}, {2000, "Two"}}));
    QFile file(mp3);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray good = file.readAll();
    file.close();
    // Cut at every length the tag could be cut at, and with bytes of the tag scrambled: whatever
    // TagLib makes of it, reading must neither throw nor crash.
    for (int cut = 0; cut < qMin<int>(good.size(), 600); cut += 7) {
        QVERIFY(writeFile(mp3, good.left(cut)));
        (void)readEmbeddedLyrics(toPath(mp3));
    }
    for (int at = 10; at < 300; at += 3) {
        QByteArray bad = good;
        bad[at] = char(bad[at] ^ 0xFF);
        QVERIFY(writeFile(mp3, bad));
        (void)readEmbeddedLyrics(toPath(mp3));
    }
}

// ---- finding
// ------------------------------------------------------------------------------------------------

void TestLyrics::findsAnLrcFileNextToTheTrack() {
    QTemporaryDir dir;
    const QString mp3 = copyFixture("sine.mp3", dir.path(), "song.mp3");
    QVERIFY(writeFile(dir.filePath("song.lrc"), kLrc.toUtf8()));
    const Lyrics lyrics = findLyrics(mp3);
    QVERIFY(lyrics.synced);
    QCOMPARE(lyrics.source, Source::LrcFile);
    QCOMPARE(texts(lyrics), (QStringList{"First", "Second", "Third"}));
}

void TestLyrics::anUpperCaseExtensionIsFound() {
    QTemporaryDir dir;
    const QString mp3 = copyFixture("sine.mp3", dir.path(), "song.mp3");
    QVERIFY(writeFile(dir.filePath("song.LRC"), kLrc.toUtf8()));
    QVERIFY(findLyrics(mp3).synced);
}

void TestLyrics::syncedBeatsPlainAndSidecarBeatsTags() {
    QTemporaryDir dir;
    const QString mp3 = copyFixture("sine.mp3", dir.path(), "song.mp3");
    QVERIFY(setSyltFrame(mp3, {{1000, "From the SYLT"}}));
    QVERIFY(setUsltFrame(mp3, "From the USLT"));
    QVERIFY(writeFile(dir.filePath("song.txt"), "From the txt"));

    // The SYLT frame is synchronised: it beats the text file and the USLT.
    Lyrics lyrics = findLyrics(mp3);
    QCOMPARE(lyrics.source, Source::TagSynced);
    QCOMPARE(texts(lyrics), (QStringList{"From the SYLT"}));

    // An .lrc file is synchronised and next to the track: it beats the SYLT frame.
    QVERIFY(writeFile(dir.filePath("song.lrc"), "[00:02.00]From the lrc"));
    lyrics = findLyrics(mp3);
    QCOMPARE(lyrics.source, Source::LrcFile);
    QCOMPARE(texts(lyrics), (QStringList{"From the lrc"}));
}

void TestLyrics::aTextFileIsUsedWhenNothingIsSynced() {
    QTemporaryDir dir;
    const QString mp3 = copyFixture("sine.mp3", dir.path(), "song.mp3");
    QVERIFY(setUsltFrame(mp3, "From the USLT"));
    // The text file is next to the track: it beats the tag's text.
    QVERIFY(writeFile(dir.filePath("song.txt"), "From the txt\nline two"));
    Lyrics lyrics = findLyrics(mp3);
    QVERIFY(!lyrics.synced);
    QCOMPARE(lyrics.source, Source::TextFile);
    QCOMPARE(texts(lyrics), (QStringList{"From the txt", "line two"}));
    // Without it, the tag's.
    QFile::remove(dir.filePath("song.txt"));
    lyrics = findLyrics(mp3);
    QCOMPARE(lyrics.source, Source::TagText);
    QCOMPARE(texts(lyrics), (QStringList{"From the USLT"}));
}

void TestLyrics::tagsAreUsedWhenNothingIsNextToTheTrack() {
    QTemporaryDir dir;
    const QString flac = copyFixture("sine.flac", dir.path(), "song.flac");
    QVERIFY(setLyricsProperty(flac, "Sung in the tags"));
    const Lyrics lyrics = findLyrics(flac);
    QCOMPARE(lyrics.source, Source::TagText);
    QCOMPARE(texts(lyrics), (QStringList{"Sung in the tags"}));
}

void TestLyrics::lrcTextInTheTagsIsSynced() {
    QTemporaryDir dir;
    const QString flac = copyFixture("sine.flac", dir.path(), "song.flac");
    QVERIFY(setLyricsProperty(flac, kLrc));
    QVERIFY(writeFile(dir.filePath("song.txt"), "plain text next to it"));
    const Lyrics lyrics = findLyrics(flac);
    QVERIFY(lyrics.synced); // an LRC text in the tags beats a plain text file
    QCOMPARE(lyrics.source, Source::TagText);
    QCOMPARE(texts(lyrics), (QStringList{"First", "Second", "Third"}));
}

void TestLyrics::anLrcFileWithoutTimeStampsIsPlainText() {
    QTemporaryDir dir;
    const QString mp3 = copyFixture("sine.mp3", dir.path(), "song.mp3");
    QVERIFY(writeFile(dir.filePath("song.lrc"), "no stamps\nat all"));
    Lyrics lyrics = findLyrics(mp3);
    QVERIFY(!lyrics.synced);
    QCOMPARE(lyrics.source, Source::LrcFile);
    QCOMPARE(texts(lyrics), (QStringList{"no stamps", "at all"}));
    // Plain, so a time-stamped SYLT wins over it.
    QVERIFY(setSyltFrame(mp3, {{500, "synced"}}));
    lyrics = findLyrics(mp3);
    QCOMPARE(lyrics.source, Source::TagSynced);
}

void TestLyrics::nothingFoundIsEmpty() {
    QTemporaryDir dir;
    const QString mp3 = copyFixture("sine.mp3", dir.path(), "song.mp3");
    QVERIFY(findLyrics(mp3).isEmpty());
    QCOMPARE(findLyrics(mp3).source, Source::None);
    QVERIFY(findLyrics(QString()).isEmpty());
    QVERIFY(findLyrics(dir.filePath("missing.mp3")).isEmpty());
    QVERIFY(findLyrics(dir.path()).isEmpty()); // a folder
    // Files next to the track that say nothing.
    QVERIFY(writeFile(dir.filePath("song.lrc"), "  \n\n"));
    QVERIFY(writeFile(dir.filePath("song.txt"), "\n"));
    QVERIFY(findLyrics(mp3).isEmpty());
}

void TestLyrics::notTextAndHugeFilesAreIgnored() {
    QTemporaryDir dir;
    const QString mp3 = copyFixture("sine.mp3", dir.path(), "song.mp3");
    QVERIFY(writeFile(dir.filePath("song.lrc"), QByteArray("[00:01.00]a\0b", 13)));
    QVERIFY(findLyrics(mp3).isEmpty()); // a NUL byte: not text
    QVERIFY(writeFile(dir.filePath("song.lrc"), QByteArray(int(kMaxLyricsFileBytes) + 10, 'x')));
    QVERIFY(findLyrics(mp3).isEmpty()); // too big to be lyrics
    QVERIFY(writeFile(dir.filePath("song.txt"), "the text file is still used"));
    QCOMPARE(findLyrics(mp3).source, Source::TextFile);
}

void TestLyrics::aDirectoryOrAPipeNamedLikeALyricsFileIsIgnored() {
    QTemporaryDir dir;
    const QString mp3 = copyFixture("sine.mp3", dir.path(), "song.mp3");
    QVERIFY(QDir().mkdir(dir.filePath("song.lrc")));
#ifndef Q_OS_WIN
    // Opening a named pipe for reading would wait for ever.
    QVERIFY(::mkfifo(QFile::encodeName(dir.filePath("song.txt")).constData(), 0600) == 0);
#endif
    QVERIFY(findLyrics(mp3).isEmpty());
}

void TestLyrics::aFileNameWithSpecialCharacters() {
    QTemporaryDir dir;
#ifdef Q_OS_WIN
    // `*` and `?` cannot be in a file name on Windows.
    const QString name = QString::fromUtf8("01 - [Intro] wow é.v2");
#else
    const QString name = QString::fromUtf8("01 - [Intro] *wow* ? é.v2");
#endif
    const QString mp3 = copyFixture("sine.mp3", dir.path(), name + ".mp3");
    QVERIFY(!mp3.isEmpty());
    QVERIFY(writeFile(dir.filePath(name + ".lrc"), kLrc.toUtf8()));
    QVERIFY(findLyrics(mp3).synced);
}

QTEST_APPLESS_MAIN(TestLyrics)
#include "test_lyrics.moc"

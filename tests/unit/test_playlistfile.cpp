#include "playlist/PlaylistFile.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace pulse::playlist;

namespace {

QByteArray readAll(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

void writeAll(const QString& path, const QByteArray& data) {
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(data);
}

} // namespace

class TestPlaylistFile : public QObject {
    Q_OBJECT

private slots:
    void recognisesThePlaylistExtensions();
    void m3uEntriesAreResolvedAgainstTheFolder();
    void m3uCommentsBlankLinesAndLineEndingsAreHandled();
    void streamsAreIgnoredAndFileUrlsAreDecoded();
    void windowsPathsWithBackslashesBecomeSlashes();
    void textIsUtf8AndFallsBackToLatin1();
    void plsEntriesFollowTheirNumbers();
    void plsIgnoresEverythingButTheFileKeys();
    void missingFilesAreNotFilteredByTheReader();
    void writingM3u8KeepsTitlesLengthsAndAccents();
    void writingPlsKeepsTitlesAndLengths();
    void tracksBelowThePlaylistAreWrittenRelative();
    void everyFormatReadsBackWhatWasWritten_data();
    void everyFormatReadsBackWhatWasWritten();
    void unknownExtensionIsWrittenAsM3u8();
    void pathsWithLineBreaksAreOmitted();
    void unwritableOrUnreadableFilesReportAnError();
    void failedWriteLeavesTheOldFileAlone();
    void aHugeListIsCut();
};

void TestPlaylistFile::recognisesThePlaylistExtensions() {
    QVERIFY(isPlaylistFile("a.m3u"));
    QVERIFY(isPlaylistFile("/x/Mix.M3U8"));
    QVERIFY(isPlaylistFile("b.PLS"));
    QVERIFY(!isPlaylistFile("a.mp3"));
    QVERIFY(!isPlaylistFile("m3u"));
    QVERIFY(!isPlaylistFile(""));
    QCOMPARE(formatForPath("a.m3u8"), std::optional(PlaylistFormat::M3u8));
    QCOMPARE(formatForPath("a.txt"), std::nullopt);
}

void TestPlaylistFile::m3uEntriesAreResolvedAgainstTheFolder() {
    const ReadResult r =
        parsePlaylist("#EXTM3U\n#EXTINF:12,A - B\nsong.mp3\nsub/dir/other.flac\n../up.ogg\n"
                      "/abs/path/x.wav\n",
                      PlaylistFormat::M3u, "/music/album");
    QCOMPARE(r.error, IoError::None);
    QCOMPARE(r.files, (QStringList{"/music/album/song.mp3", "/music/album/sub/dir/other.flac",
                                   "/music/up.ogg", "/abs/path/x.wav"}));
    QCOMPARE(r.ignored, 0);
}

void TestPlaylistFile::m3uCommentsBlankLinesAndLineEndingsAreHandled() {
    const ReadResult r = parsePlaylist("\xEF\xBB\xBF#EXTM3U\r\n\r\n# a comment\r\n  a.mp3  \r\n\r\n"
                                       "b.mp3\r\n\n\n   \nc.mp3",
                                       PlaylistFormat::M3u8, "/m");
    QCOMPARE(r.files, (QStringList{"/m/a.mp3", "/m/b.mp3", "/m/c.mp3"}));
}

void TestPlaylistFile::streamsAreIgnoredAndFileUrlsAreDecoded() {
    const ReadResult r = parsePlaylist("http://radio.example/stream\nmms://x/y\n"
                                       "file:///home/me/My%20Music/a%C3%A9.mp3\n"
                                       "ftp://host/file.mp3\nreal.mp3\n",
                                       PlaylistFormat::M3u, "/m");
    QCOMPARE(r.files, (QStringList{QString::fromUtf8("/home/me/My Music/aé.mp3"), "/m/real.mp3"}));
    QCOMPARE(r.ignored, 3);
}

void TestPlaylistFile::windowsPathsWithBackslashesBecomeSlashes() {
    const ReadResult r = parsePlaylist("Album\\01 Song.mp3\r\n..\\Other\\02.mp3\r\n"
                                       "/mnt/disk/odd\\name.mp3\r\n",
                                       PlaylistFormat::M3u, "/m/pl");
    // A path that has a slash is a Linux path: its backslash is part of a name.
    QCOMPARE(r.files, (QStringList{"/m/pl/Album/01 Song.mp3", "/m/Other/02.mp3",
                                   "/mnt/disk/odd\\name.mp3"}));
}

void TestPlaylistFile::textIsUtf8AndFallsBackToLatin1() {
    const QByteArray utf8 = QString::fromUtf8("é/ça.mp3\n").toUtf8();
    QCOMPARE(parsePlaylist(utf8, PlaylistFormat::M3u, "/m").files,
             (QStringList{QString::fromUtf8("/m/é/ça.mp3")}));
    // The same text in Latin-1 is not valid UTF-8: it is read as Latin-1.
    const QByteArray latin1 = QString::fromUtf8("é/ça.mp3\n").toLatin1();
    QCOMPARE(parsePlaylist(latin1, PlaylistFormat::M3u, "/m").files,
             (QStringList{QString::fromUtf8("/m/é/ça.mp3")}));
}

void TestPlaylistFile::plsEntriesFollowTheirNumbers() {
    const ReadResult r = parsePlaylist("[playlist]\nNumberOfEntries=3\nFile3=c.mp3\nTitle3=C\n"
                                       "File1=a.mp3\nLength1=10\nfile2 = b.mp3 \nVersion=2\n",
                                       PlaylistFormat::Pls, "/m");
    QCOMPARE(r.files, (QStringList{"/m/a.mp3", "/m/b.mp3", "/m/c.mp3"}));
}

void TestPlaylistFile::plsIgnoresEverythingButTheFileKeys() {
    const ReadResult r = parsePlaylist("; comment\n[playlist]\nFileX=no.mp3\nFile=no.mp3\n"
                                       "File1\nTitle1=t\nFile2=http://a/b\nFile4=ok.mp3\n"
                                       "garbage\n=x\n",
                                       PlaylistFormat::Pls, "/m");
    QCOMPARE(r.files, (QStringList{"/m/ok.mp3"}));
    QCOMPARE(r.ignored, 1); // the stream
}

void TestPlaylistFile::missingFilesAreNotFilteredByTheReader() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString list = dir.filePath("list.m3u8");
    writeAll(list, "gone/forever.mp3\n/nonexistent/disk/x.flac\n");
    const ReadResult r = readPlaylist(list);
    QCOMPARE(r.error, IoError::None);
    QCOMPARE(r.files, (QStringList{dir.filePath("gone/forever.mp3"), "/nonexistent/disk/x.flac"}));
}

void TestPlaylistFile::writingM3u8KeepsTitlesLengthsAndAccents() {
    const QList<PlaylistEntry> entries{
        {QString::fromUtf8("/music/Éloïse/01 Été.mp3"), QString::fromUtf8("Éloïse – Été"), 183.4},
        {"/music/b.flac", "Untitled\nwith a line break", -1.0},
        {"/music/c.wav", "", 59.6},
        {"/music/d.ogg", "", -1.0},
    };
    const QByteArray data = serializePlaylist(entries, PlaylistFormat::M3u8, "/elsewhere");
    QCOMPARE(data, QString::fromUtf8("#EXTM3U\n"
                                     "#EXTINF:183,Éloïse – Été\n/music/Éloïse/01 Été.mp3\n"
                                     "#EXTINF:-1,Untitled with a line break\n/music/b.flac\n"
                                     "#EXTINF:60,\n/music/c.wav\n"
                                     "/music/d.ogg\n")
                       .toUtf8());
}

void TestPlaylistFile::writingPlsKeepsTitlesAndLengths() {
    const QList<PlaylistEntry> entries{
        {"/music/a.mp3", "A – One", 61.0},
        {"/music/b.mp3", "", -1.0},
        {"/music/c.mp3", "C", -1.0},
    };
    const QByteArray data = serializePlaylist(entries, PlaylistFormat::Pls, "/elsewhere");
    QCOMPARE(data, QByteArray("[playlist]\n"
                              "File1=/music/a.mp3\nTitle1=A – One\nLength1=61\n"
                              "File2=/music/b.mp3\n"
                              "File3=/music/c.mp3\nTitle3=C\nLength3=-1\n"
                              "NumberOfEntries=3\nVersion=2\n"));
}

void TestPlaylistFile::tracksBelowThePlaylistAreWrittenRelative() {
    const QList<PlaylistEntry> entries{
        {"/music/album/01.mp3", {}, -1.0},
        {"/music/album/cd 2/02.mp3", {}, -1.0},
        {"/music/other/03.mp3", {}, -1.0},
        {"/music/album.mp3", {}, -1.0}, // the folder's name is only a prefix of this one
    };
    const QByteArray data = serializePlaylist(entries, PlaylistFormat::M3u8, "/music/album");
    QCOMPARE(data, QByteArray("#EXTM3U\n01.mp3\ncd 2/02.mp3\n/music/other/03.mp3\n"
                              "/music/album.mp3\n"));
}

void TestPlaylistFile::everyFormatReadsBackWhatWasWritten_data() {
    QTest::addColumn<QString>("name");
    QTest::newRow("m3u") << "list.m3u";
    QTest::newRow("m3u8") << "list.m3u8";
    QTest::newRow("pls") << "list.pls";
}

void TestPlaylistFile::everyFormatReadsBackWhatWasWritten() {
    QFETCH(QString, name);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString list = dir.filePath(name);
    const QStringList files{
        dir.filePath("inside/01 – Été.mp3"),
        dir.filePath("02 with = sign, and # hash.flac"),
        QString::fromUtf8("/elsewhere/日本語/ça va.ogg"),
        QStringLiteral("/elsewhere/a b/c.wav"),
    };
    QList<PlaylistEntry> entries;
    for (const QString& file : files) {
        entries.append({file, "Title", 12.0});
    }
    const WriteResult written = writePlaylist(list, entries);
    QVERIFY(written.ok());
    QCOMPARE(written.omitted, 0);

    const ReadResult back = readPlaylist(list);
    QCOMPARE(back.error, IoError::None);
    QCOMPARE(back.files, files);
    QCOMPARE(back.ignored, 0);
    QVERIFY(!readAll(list).contains(dir.path().toUtf8())); // inside the folder: relative
}

void TestPlaylistFile::unknownExtensionIsWrittenAsM3u8() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString list = dir.filePath("noextension");
    QVERIFY(writePlaylist(list, {{"/a/b.mp3", "T", 1.0}}).ok());
    QCOMPARE(readAll(list), QByteArray("#EXTM3U\n#EXTINF:1,T\n/a/b.mp3\n"));
}

void TestPlaylistFile::pathsWithLineBreaksAreOmitted() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const WriteResult written = writePlaylist(
        dir.filePath("l.m3u8"), {{"/a/ok.mp3", {}, -1.0}, {"/a/bad\nname.mp3", {}, -1.0}});
    QVERIFY(written.ok());
    QCOMPARE(written.omitted, 1);
    QCOMPARE(readPlaylist(dir.filePath("l.m3u8")).files, (QStringList{"/a/ok.mp3"}));
}

void TestPlaylistFile::unwritableOrUnreadableFilesReportAnError() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QCOMPARE(readPlaylist(dir.filePath("missing.m3u")).error, IoError::Unreadable);
    QCOMPARE(readPlaylist(dir.path()).error, IoError::Unreadable); // a folder
    QCOMPARE(writePlaylist(dir.filePath("no/such/folder/x.m3u8"), {}).error, IoError::NotWritable);
}

void TestPlaylistFile::failedWriteLeavesTheOldFileAlone() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString list = dir.filePath("keep.m3u8");
    writeAll(list, "old content\n");
    QVERIFY(QFile::setPermissions(dir.path(), QFileDevice::ReadOwner | QFileDevice::ExeOwner));
    const bool wrote = writePlaylist(list, {{"/a.mp3", {}, -1.0}}).ok();
    QVERIFY(QFile::setPermissions(dir.path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                                                  QFileDevice::ExeOwner));
    if (wrote) {
        QSKIP("the directory permissions are not enforced here (running as root?)");
    }
    QCOMPARE(readAll(list), QByteArray("old content\n"));
}

void TestPlaylistFile::aHugeListIsCut() {
    QByteArray text;
    for (qsizetype i = 0; i < kMaxPlaylistEntries + 5; ++i) {
        text += "t" + QByteArray::number(i) + ".mp3\n";
    }
    const ReadResult r = parsePlaylist(text, PlaylistFormat::M3u, "/m");
    QVERIFY(r.truncated);
    QCOMPARE(r.files.size(), kMaxPlaylistEntries);
    QCOMPARE(r.files.first(), QStringLiteral("/m/t0.mp3"));
}

QTEST_GUILESS_MAIN(TestPlaylistFile)
#include "test_playlistfile.moc"

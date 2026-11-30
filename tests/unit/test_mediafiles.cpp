#include "playlist/MediaFiles.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace pulse::playlist;

namespace {

void touch(const QString& path) {
    QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("x");
}

/// The paths of @p files relative to @p root, for readable comparisons.
QStringList relative(const QDir& root, const QStringList& files) {
    QStringList list;
    for (const QString& file : files) {
        list.append(root.relativeFilePath(file));
    }
    return list;
}

} // namespace

class TestMediaFiles : public QObject {
    Q_OBJECT

private slots:
    void recognisesAudioExtensionsWhateverTheCase();
    void aFolderGivesItsAudioFilesInNaturalOrder();
    void filesComeBeforeSubFoldersAndEachLevelIsOrdered();
    void hiddenEntriesAreSkipped();
    void explicitFilesKeepTheirOrderAndAreOnlyFilteredOnRequest();
    void missingAndEmptyEntriesAreCounted();
    void duplicatesAreKept();
    void aLinkLoopIsEnteredOnce();
    void theLimitsCutTheScanShort();
    void argumentsBecomeLocalUrls();
    void aPlaylistFileIsReplacedByTheExistingFilesItLists();
    void playlistEntriesThatCannotBeQueuedAreCounted();
    void aPlaylistAmongOtherPathsKeepsItsPlace();
    void aPlaylistIsNotFilteredAsAudioAndNotPickedUpFromAFolder();
    void playlistsRespectTheLimit();
};

void TestMediaFiles::recognisesAudioExtensionsWhateverTheCase() {
    QVERIFY(hasAudioExtension("a.mp3"));
    QVERIFY(hasAudioExtension("/x/y/A.FLAC"));
    QVERIFY(hasAudioExtension("b.Opus"));
    QVERIFY(!hasAudioExtension("cover.jpg"));
    QVERIFY(!hasAudioExtension("mp3")); // a name, not an extension
    QVERIFY(!hasAudioExtension("notes.txt"));
    QVERIFY(!hasAudioExtension(""));
}

void TestMediaFiles::aFolderGivesItsAudioFilesInNaturalOrder() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QDir root(tmp.path());
    for (const char* name :
         {"track 10.mp3", "track 2.mp3", "Track 1.mp3", "cover.jpg", "notes.txt", "track 3.FLAC"}) {
        touch(root.filePath(name));
    }
    const ExpandResult result = expandPaths({tmp.path()}, false);
    QCOMPARE(relative(root, result.files),
             (QStringList{"Track 1.mp3", "track 2.mp3", "track 3.FLAC", "track 10.mp3"}));
    QVERIFY(!result.truncated);
    QCOMPARE(result.ignored, 0); // files inside a folder that are not audio are not "ignored"
    QVERIFY(QDir::isAbsolutePath(result.files.first()));
}

void TestMediaFiles::filesComeBeforeSubFoldersAndEachLevelIsOrdered() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QDir root(tmp.path());
    for (const char* name : {"z-loose.mp3", "a-loose.mp3", "Album 10/01.mp3", "Album 2/02.mp3",
                             "Album 2/01.mp3", "Album 2/Disc 2/01.mp3", "album 1/01.mp3"}) {
        touch(root.filePath(name));
    }
    const ExpandResult result = expandPaths({tmp.path()}, false);
    QCOMPARE(relative(root, result.files),
             (QStringList{"a-loose.mp3", "z-loose.mp3", "album 1/01.mp3", "Album 2/01.mp3",
                          "Album 2/02.mp3", "Album 2/Disc 2/01.mp3", "Album 10/01.mp3"}));
}

void TestMediaFiles::hiddenEntriesAreSkipped() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QDir root(tmp.path());
    touch(root.filePath("visible.mp3"));
    touch(root.filePath(".hidden.mp3"));
    touch(root.filePath(".cache/inside.mp3"));
    const ExpandResult result = expandPaths({tmp.path()}, false);
    QCOMPARE(relative(root, result.files), (QStringList{"visible.mp3"}));
}

void TestMediaFiles::explicitFilesKeepTheirOrderAndAreOnlyFilteredOnRequest() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QDir root(tmp.path());
    const QString b = root.filePath("b.mp3");
    const QString a = root.filePath("a.flac");
    const QString odd = root.filePath("sound.xyz");
    const QString image = root.filePath("cover.jpg");
    for (const QString& path : {b, a, odd, image}) {
        touch(path);
    }
    // The order given is the order kept (a file dialog or a drop decides it), not alphabetical.
    ExpandResult result = expandPaths({b, a}, true);
    QCOMPARE(result.files, (QStringList{b, a}));

    // The user's explicit choice is respected unless asked otherwise (drops).
    result = expandPaths({odd, image}, false);
    QCOMPARE(result.files, (QStringList{odd, image}));
    QCOMPARE(result.ignored, 0);
    result = expandPaths({b, odd, image, a}, true);
    QCOMPARE(result.files, (QStringList{b, a}));
    QCOMPARE(result.ignored, 2);

    // A file and a folder mix in the order given.
    touch(root.filePath("album/1.mp3"));
    result = expandPaths({a, root.filePath("album"), b}, true);
    QCOMPARE(relative(root, result.files), (QStringList{"a.flac", "album/1.mp3", "b.mp3"}));
}

void TestMediaFiles::missingAndEmptyEntriesAreCounted() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const ExpandResult result =
        expandPaths({QString(), tmp.filePath("nope.mp3"), tmp.filePath("gone/")}, false);
    QVERIFY(result.files.isEmpty());
    QCOMPARE(result.ignored, 3);
    QVERIFY(expandPaths({}, false).files.isEmpty());
    // An empty folder is not an error: it simply holds nothing.
    const ExpandResult empty = expandPaths({tmp.path()}, false);
    QVERIFY(empty.files.isEmpty());
    QCOMPARE(empty.ignored, 0);
}

void TestMediaFiles::duplicatesAreKept() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString a = tmp.filePath("a.mp3");
    touch(a);
    QCOMPARE(expandPaths({a, a, tmp.path()}, false).files, (QStringList{a, a, a}));
}

void TestMediaFiles::aLinkLoopIsEnteredOnce() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QDir root(tmp.path());
    touch(root.filePath("album/1.mp3"));
    // album/loop -> the root: following it naively would never end.
    if (!QFile::link(tmp.path(), root.filePath("album/loop"))) {
        QSKIP("cannot create a symbolic link here");
    }
    const ExpandResult result = expandPaths({tmp.path()}, false);
    QCOMPARE(relative(root, result.files), (QStringList{"album/1.mp3"}));
    QVERIFY(!result.truncated);
}

void TestMediaFiles::theLimitsCutTheScanShort() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QDir root(tmp.path());
    for (int i = 1; i <= 5; ++i) {
        touch(root.filePath(QString("%1.mp3").arg(i)));
    }
    touch(root.filePath("sub/6.mp3"));

    ScanLimits limits;
    limits.maxFiles = 3;
    ExpandResult result = expandPaths({tmp.path()}, false, limits);
    QCOMPARE(relative(root, result.files), (QStringList{"1.mp3", "2.mp3", "3.mp3"}));
    QVERIFY(result.truncated);

    limits.maxFiles = 6; // exactly what there is: nothing is cut
    result = expandPaths({tmp.path()}, false, limits);
    QCOMPARE(result.files.size(), 6);
    QVERIFY(!result.truncated);

    limits = {};
    limits.maxDepth = 0; // the folder itself, but not its sub-folders
    result = expandPaths({tmp.path()}, false, limits);
    QCOMPARE(result.files.size(), 5);
}

void TestMediaFiles::argumentsBecomeLocalUrls() {
    const QString dir = QStringLiteral("/home/me/music");
    const QList<QUrl> urls =
        urlsFromArguments({"song.mp3", "/abs/other.flac", "sub/x y.ogg", "file:///tmp/z.wav",
                           "https://example.org/a.mp3", QString()},
                          dir);
    QCOMPARE(urls.size(), 4);
    // On Windows a path starting with "/" belongs to the current drive ("D:/home/me/..."): a
    // relative argument, resolved against the working directory, gets the drive; an absolute one is
    // kept as given.
    const auto absolute = [](const QString& path) { return QFileInfo(path).absoluteFilePath(); };
    QCOMPARE(urls[0].toLocalFile(), absolute(QStringLiteral("/home/me/music/song.mp3")));
    QCOMPARE(urls[1].toLocalFile(), QStringLiteral("/abs/other.flac"));
    QCOMPARE(urls[2].toLocalFile(), absolute(QStringLiteral("/home/me/music/sub/x y.ogg")));
    QCOMPARE(urls[3].toLocalFile(), QStringLiteral("/tmp/z.wav"));
}

void TestMediaFiles::aPlaylistFileIsReplacedByTheExistingFilesItLists() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QDir root(tmp.path());
    for (const char* name : {"b.mp3", "a.mp3", "sub/c.flac"}) {
        touch(root.filePath(name));
    }
    QFile list(root.filePath("mix.m3u8"));
    QVERIFY(list.open(QIODevice::WriteOnly));
    list.write("#EXTM3U\nsub/c.flac\nb.mp3\na.mp3\nb.mp3\n"); // in this order, a repeat kept
    list.close();

    const ExpandResult result = expandPaths({root.filePath("mix.m3u8")}, true);
    QCOMPARE(relative(root, result.files), (QStringList{"sub/c.flac", "b.mp3", "a.mp3", "b.mp3"}));
    QCOMPARE(result.skippedInPlaylists, 0);
    QCOMPARE(result.ignored, 0);
    QVERIFY(QDir::isAbsolutePath(result.files.first()));
}

void TestMediaFiles::playlistEntriesThatCannotBeQueuedAreCounted() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QDir root(tmp.path());
    touch(root.filePath("here.mp3"));
    touch(root.filePath("other.m3u"));
    QVERIFY(root.mkpath("folder"));
    QFile list(root.filePath("mix.pls"));
    QVERIFY(list.open(QIODevice::WriteOnly));
    list.write("[playlist]\nFile1=gone.mp3\nFile2=here.mp3\nFile3=http://radio.example/s\n"
               "File4=folder\nFile5=other.m3u\nVersion=2\n");
    list.close();

    const ExpandResult result = expandPaths({root.filePath("mix.pls")}, false);
    QCOMPARE(relative(root, result.files), (QStringList{"here.mp3"}));
    // gone, the stream, the folder, the playlist inside the playlist
    QCOMPARE(result.skippedInPlaylists, 4);

    // A playlist that cannot be read counts as one skipped entry, not as a crash.
    QFile broken(root.filePath("broken.m3u"));
    QVERIFY(broken.open(QIODevice::WriteOnly));
    broken.close();
#ifdef Q_OS_WIN
    QSKIP("a file cannot be made unreadable with permissions on Windows");
#endif
    QVERIFY(broken.setPermissions({}));
    const ExpandResult unreadable = expandPaths({root.filePath("broken.m3u")}, false);
    QVERIFY(unreadable.files.isEmpty());
    if (QFile(root.filePath("broken.m3u")).open(QIODevice::ReadOnly)) {
        return; // running as root: the file can be read after all (and it is empty)
    }
    QCOMPARE(unreadable.skippedInPlaylists, 1);
}

void TestMediaFiles::aPlaylistAmongOtherPathsKeepsItsPlace() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QDir root(tmp.path());
    touch(root.filePath("first.mp3"));
    touch(root.filePath("in list.mp3"));
    touch(root.filePath("last.mp3"));
    QFile list(root.filePath("l.m3u"));
    QVERIFY(list.open(QIODevice::WriteOnly));
    list.write("in list.mp3\n");
    list.close();

    const ExpandResult result = expandPaths(
        {root.filePath("first.mp3"), root.filePath("l.m3u"), root.filePath("last.mp3")}, false);
    QCOMPARE(relative(root, result.files), (QStringList{"first.mp3", "in list.mp3", "last.mp3"}));
}

void TestMediaFiles::aPlaylistIsNotFilteredAsAudioAndNotPickedUpFromAFolder() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QDir root(tmp.path());
    touch(root.filePath("song.mp3"));
    touch(root.filePath("not-audio.txt"));
    QFile list(root.filePath("l.m3u"));
    QVERIFY(list.open(QIODevice::WriteOnly));
    list.write("song.mp3\nnot-audio.txt\n");
    list.close();

    // A drop (audio only) still opens a playlist, and what the playlist names is the user's choice.
    const ExpandResult dropped = expandPaths({root.filePath("l.m3u")}, true);
    QCOMPARE(relative(root, dropped.files), (QStringList{"song.mp3", "not-audio.txt"}));
    // A folder yields its audio, not the playlists lying in it.
    const ExpandResult folder = expandPaths({tmp.path()}, true);
    QCOMPARE(relative(root, folder.files), (QStringList{"song.mp3"}));
}

void TestMediaFiles::playlistsRespectTheLimit() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QDir root(tmp.path());
    QByteArray text;
    for (int i = 1; i <= 5; ++i) {
        touch(root.filePath(QString("%1.mp3").arg(i)));
        text += QByteArray::number(i) + ".mp3\n";
    }
    QFile list(root.filePath("l.m3u"));
    QVERIFY(list.open(QIODevice::WriteOnly));
    list.write(text);
    list.close();

    ScanLimits limits;
    limits.maxFiles = 3;
    const ExpandResult result = expandPaths({root.filePath("l.m3u")}, false, limits);
    QCOMPARE(relative(root, result.files), (QStringList{"1.mp3", "2.mp3", "3.mp3"}));
    QVERIFY(result.truncated);
}

QTEST_GUILESS_MAIN(TestMediaFiles)
#include "test_mediafiles.moc"

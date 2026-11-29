#include "library/FolderScan.h"
#include "library/FolderWatcher.h"
#include "library/LibraryDatabase.h"
#include "library/LibraryFolders.h"
#include "library/LibraryMissing.h"
#include "library/LibraryQuery.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtTest>

using namespace pulse::library;
using namespace Qt::StringLiterals;

namespace {

QVariant scalar(QSqlDatabase db, const QString& sql, const QVariantList& args = {}) {
    QSqlQuery query(db);
    query.prepare(sql);
    for (const QVariant& arg : args) {
        query.addBindValue(arg);
    }
    if (!query.exec() || !query.next()) {
        return {};
    }
    return query.value(0);
}

bool touch(const QString& path, const QByteArray& bytes = "x") {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

/// A database with one folder and tracks inserted by hand (the files do not exist unless a test
/// makes them): what the queries and the maintenance functions need.
struct Library {
    Library() : path(dir.filePath(u"library.db"_s)) {
        ok = db.open(path);
        if (ok) {
            run(u"INSERT INTO folders(id, path, added_at) VALUES (1, '/m', 1)"_s);
        }
    }
    bool run(const QString& sql, const QVariantList& args = {}) {
        QSqlQuery query(db.database());
        query.prepare(sql);
        for (const QVariant& arg : args) {
            query.addBindValue(arg);
        }
        if (!query.exec()) {
            qWarning() << query.lastError().text();
            return false;
        }
        return true;
    }
    /// A track; @p missing flags it as gone.
    qint64 add(const QString& trackPath, const QString& title, const QString& artist,
               qint64 durationMs, qint64 size = 1000, bool missing = false,
               const QString& album = QString(u""_s)) {
        QSqlQuery query(db.database());
        query.prepare(
            u"INSERT INTO tracks(folder_id, path, size_bytes, mtime_ms, title, artist, "
            "album, duration_ms, added_at, missing) VALUES (1, ?, ?, 1, ?, ?, ?, ?, 5, ?)"_s);
        query.addBindValue(trackPath);
        query.addBindValue(size);
        query.addBindValue(title);
        query.addBindValue(artist);
        query.addBindValue(album);
        query.addBindValue(durationMs);
        query.addBindValue(missing ? 1 : 0);
        return query.exec() ? query.lastInsertId().toLongLong() : -1;
    }
    QSqlDatabase handle() { return db.database(); }

    QTemporaryDir dir;
    QString path;
    LibraryDatabase db;
    bool ok = false;
};

QStringList paths(const QList<TrackRow>& rows) {
    QStringList out;
    for (const TrackRow& row : rows) {
        out.append(row.path);
    }
    return out;
}

} // namespace

class TestLibraryWatch : public QObject {
    Q_OBJECT

private slots:
    // FolderWatcher
    void aFileCreatedInAWatchedDirectoryIsReportedAfterAQuietMoment();
    void aSteadyStreamOfEventsIsReportedAtTheLatestAfterTheMaximumWait();
    void eachFolderIsReportedOnItsOwn();
    void aDisabledWatcherSaysNothingAndWatchesAgainWhenEnabled();
    void aForgottenFolderIsNotWatchedAnyMore();
    void replacingTheDirectoriesWatchesTheNewOnesOnly();

    // what a scan hands to the watcher
    void aScanListsTheDirectoriesItWalkedAndNothingWhenCancelled();

    // missing files
    void aMovedFileTakesOverThePlaysOfTheMissingOne();
    void anAmbiguousOrAlreadyPlayedPairIsLeftAlone();
    void aDeletedCopyFoldsIntoTheCopyThatIsStillThere();
    void aScanJoinsAFileMovedToAnotherFolder();
    void forgettingDeletesOnlyMissingTracksAndTheirHistory();
    void theMissingViewListsOnlyMissingTracksWithTheirPlace();

    // duplicates
    void duplicatesAreTracksWithTheSameTitleArtistAndNearlyTheSameLength();
    void duplicatesAreListedCopyByCopyAndCounted();
    void theMigrationAddsTheIndexTheDuplicateQueryUses();
};

// --- FolderWatcher
// --------------------------------------------------------------------------------

void TestLibraryWatch::aFileCreatedInAWatchedDirectoryIsReportedAfterAQuietMoment() {
    QTemporaryDir root;
    QVERIFY(QDir().mkpath(root.filePath(u"sub"_s)));
    FolderWatcher watcher;
    watcher.setTiming(300, 5000);
    QSignalSpy changed(&watcher, &FolderWatcher::folderChanged);
    watcher.setDirectories(7, {root.path(), root.filePath(u"sub"_s)});
    QCOMPARE(watcher.watchedCount(), 2);
    QVERIFY(!watcher.limited());

    QVERIFY(touch(root.filePath(u"sub/a.mp3"_s)));
    QTest::qWait(150);
    QCOMPARE(changed.count(), 0); // not yet: it must be quiet for 300 ms
    QTRY_COMPARE_WITH_TIMEOUT(changed.count(), 1, 3000);
    QCOMPARE(changed.first().first().toLongLong(), qint64(7));
    QTest::qWait(500);
    QCOMPARE(changed.count(), 1); // said once

    // A deletion and a rename are events too.
    QVERIFY(QFile::rename(root.filePath(u"sub/a.mp3"_s), root.filePath(u"sub/b.mp3"_s)));
    QTRY_COMPARE_WITH_TIMEOUT(changed.count(), 2, 3000);
    QVERIFY(QFile::remove(root.filePath(u"sub/b.mp3"_s)));
    QTRY_COMPARE_WITH_TIMEOUT(changed.count(), 3, 3000);
}

void TestLibraryWatch::aSteadyStreamOfEventsIsReportedAtTheLatestAfterTheMaximumWait() {
    QTemporaryDir root;
    FolderWatcher watcher;
    watcher.setTiming(400, 1200); // events every 100 ms never leave 400 ms of quiet
    QSignalSpy changed(&watcher, &FolderWatcher::folderChanged);
    watcher.setDirectories(1, {root.path()});

    QElapsedTimer clock;
    clock.start();
    int n = 0;
    while (changed.count() == 0 && clock.elapsed() < 4000) {
        QVERIFY(touch(root.filePath(u"f%1.mp3"_s.arg(n++))));
        QTest::qWait(100);
    }
    QCOMPARE(changed.count(), 1);
    QVERIFY2(clock.elapsed() >= 1100 && clock.elapsed() < 2500,
             qPrintable(QString::number(clock.elapsed())));
}

void TestLibraryWatch::eachFolderIsReportedOnItsOwn() {
    QTemporaryDir one;
    QTemporaryDir two;
    FolderWatcher watcher;
    watcher.setTiming(100, 1000);
    QSignalSpy changed(&watcher, &FolderWatcher::folderChanged);
    watcher.setDirectories(1, {one.path()});
    watcher.setDirectories(2, {two.path()});

    QVERIFY(touch(two.filePath(u"x.mp3"_s)));
    QTRY_COMPARE_WITH_TIMEOUT(changed.count(), 1, 3000);
    QCOMPARE(changed.first().first().toLongLong(), qint64(2));
    QTest::qWait(400);
    QCOMPARE(changed.count(), 1); // folder 1 saw nothing
}

void TestLibraryWatch::aDisabledWatcherSaysNothingAndWatchesAgainWhenEnabled() {
    QTemporaryDir root;
    FolderWatcher watcher;
    watcher.setTiming(100, 1000);
    QSignalSpy changed(&watcher, &FolderWatcher::folderChanged);
    watcher.setDirectories(1, {root.path()});
    QCOMPARE(watcher.watchedCount(), 1);

    watcher.setEnabled(false);
    QVERIFY(!watcher.enabled());
    QCOMPARE(watcher.watchedCount(), 0);
    QVERIFY(touch(root.filePath(u"x.mp3"_s)));
    QTest::qWait(500);
    QCOMPARE(changed.count(), 0);

    // Asking while it is off is remembered; enabling arms it.
    watcher.setDirectories(2, {root.path()});
    watcher.setEnabled(true);
    QCOMPARE(watcher.watchedCount(), 1); // the same directory, once
    QVERIFY(touch(root.filePath(u"y.mp3"_s)));
    QTRY_VERIFY_WITH_TIMEOUT(changed.count() >= 2, 3000); // both folders hold that directory
}

void TestLibraryWatch::aForgottenFolderIsNotWatchedAnyMore() {
    QTemporaryDir one;
    QTemporaryDir two;
    FolderWatcher watcher;
    watcher.setTiming(100, 1000);
    QSignalSpy changed(&watcher, &FolderWatcher::folderChanged);
    watcher.setDirectories(1, {one.path()});
    watcher.setDirectories(2, {two.path()});
    QCOMPARE(watcher.watchedCount(), 2);

    watcher.retainFolders({2});
    QCOMPARE(watcher.watchedCount(), 1);
    QVERIFY(touch(one.filePath(u"x.mp3"_s)));
    QTest::qWait(500);
    QCOMPARE(changed.count(), 0);
    watcher.retainFolders({});
    QCOMPARE(watcher.watchedCount(), 0);
}

void TestLibraryWatch::replacingTheDirectoriesWatchesTheNewOnesOnly() {
    QTemporaryDir root;
    QVERIFY(QDir().mkpath(root.filePath(u"old"_s)));
    QVERIFY(QDir().mkpath(root.filePath(u"new"_s)));
    FolderWatcher watcher;
    watcher.setTiming(100, 1000);
    QSignalSpy changed(&watcher, &FolderWatcher::folderChanged);
    watcher.setDirectories(1, {root.path(), root.filePath(u"old"_s)});
    QCOMPARE(watcher.watchedCount(), 2);
    watcher.setDirectories(1, {root.path(), root.filePath(u"new"_s)}); // "old" was removed
    QCOMPARE(watcher.watchedCount(), 2);
    watcher.setDirectories(1,
                           {root.path(), root.filePath(u"new"_s)}); // again: no change, no failure
    QCOMPARE(watcher.watchedCount(), 2);
    QVERIFY(!watcher.limited());

    QVERIFY(touch(root.filePath(u"old/x.mp3"_s)));
    QTest::qWait(500);
    QCOMPARE(changed.count(), 0);
    QVERIFY(touch(root.filePath(u"new/x.mp3"_s)));
    QTRY_COMPARE_WITH_TIMEOUT(changed.count(), 1, 3000);
}

// --- what a scan hands to the watcher
// ----------------------------------------------------------------

void TestLibraryWatch::aScanListsTheDirectoriesItWalkedAndNothingWhenCancelled() {
    Library lib;
    QVERIFY(lib.ok);
    QTemporaryDir music;
    QVERIFY(QDir().mkpath(music.filePath(u"a/b"_s)));
    QVERIFY(QDir().mkpath(music.filePath(u"c"_s)));
    QVERIFY(QDir().mkpath(music.filePath(u".hidden"_s)));
    const AddFolderResult added = addWatchedFolder(lib.handle(), music.path());
    QVERIFY(added.ok());

    const ScanSummary done = scanFolder(lib.handle(), added.id, added.path);
    QCOMPARE(done.folderId, added.id);
    QVERIFY(done.error.isEmpty());
    QStringList expected{QDir::cleanPath(music.path()), music.filePath(u"a"_s),
                         music.filePath(u"a/b"_s), music.filePath(u"c"_s)};
    QStringList got = done.directories;
    expected.sort();
    got.sort();
    QCOMPARE(got, expected); // the root too; the hidden folder was not walked

    const ScanSummary stopped = scanFolder(lib.handle(), added.id, added.path, [] { return true; });
    QVERIFY(stopped.cancelled);
    QVERIFY(stopped.directories.isEmpty()); // it has not seen them all: the watch stays as it was
}

// --- missing files
// ---------------------------------------------------------------------------------

void TestLibraryWatch::aMovedFileTakesOverThePlaysOfTheMissingOne() {
    Library lib;
    QVERIFY(lib.ok);
    const qint64 old =
        lib.add(u"/m/old/song.mp3"_s, u"Song"_s, u"Artist"_s, 200000, 5000, true, u"Album"_s);
    const qint64 fresh =
        lib.add(u"/m/new/Song.mp3"_s, u"song"_s, u"ARTIST"_s, 200000, 5000, false, u"album"_s);
    QVERIFY(old > 0 && fresh > 0);
    QVERIFY(lib.run(
        u"UPDATE tracks SET play_count = 4, last_played_at = 900, added_at = 3 WHERE id = ?"_s,
        {old}));
    QVERIFY(lib.run(u"INSERT INTO play_history(track_id, played_at) VALUES (?, 100), (?, 900)"_s,
                    {old, old}));

    QCOMPARE(adoptMovedFiles(lib.handle()), 1);
    QCOMPARE(scalar(lib.handle(), u"SELECT COUNT(*) FROM tracks"_s).toInt(),
             1); // the old row is gone
    QSqlQuery query(lib.handle());
    QVERIFY(query.exec(
        u"SELECT id, path, play_count, last_played_at, added_at, missing FROM tracks"_s));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toLongLong(), fresh);
    QCOMPARE(query.value(1).toString(), u"/m/new/Song.mp3"_s);
    QCOMPARE(query.value(2).toInt(), 4);
    QCOMPARE(query.value(3).toLongLong(), qint64(900));
    QCOMPARE(query.value(4).toLongLong(), qint64(3)); // when the track first came in
    QCOMPARE(query.value(5).toInt(), 0);
    QCOMPARE(
        scalar(lib.handle(), u"SELECT COUNT(*) FROM play_history WHERE track_id = ?"_s, {fresh})
            .toInt(),
        2);
    QCOMPARE(scalar(lib.handle(), u"SELECT COUNT(*) FROM play_history"_s).toInt(), 2); // none lost
    // The search index follows: one row for the surviving track.
    QCOMPARE(scalar(lib.handle(),
                    u"SELECT COUNT(*) FROM tracks_fts WHERE tracks_fts MATCH '\"song\"*'"_s)
                 .toInt(),
             1);

    QCOMPARE(adoptMovedFiles(lib.handle()), 0); // nothing left to do
}

void TestLibraryWatch::anAmbiguousOrAlreadyPlayedPairIsLeftAlone() {
    Library lib;
    QVERIFY(lib.ok);
    // Two missing rows with one live candidate: which one is it? Neither.
    lib.add(u"/m/gone1.mp3"_s, u"Same"_s, u"A"_s, 1000, 10, true);
    lib.add(u"/m/gone2.mp3"_s, u"Same"_s, u"A"_s, 1000, 10, true);
    lib.add(u"/m/here.mp3"_s, u"Same"_s, u"A"_s, 1000, 10);
    QCOMPARE(adoptMovedFiles(lib.handle()), 0);

    // A live track that was already played keeps what it counted.
    const qint64 gone = lib.add(u"/m/gone3.mp3"_s, u"Other"_s, u"B"_s, 2000, 20, true);
    const qint64 played = lib.add(u"/m/played.mp3"_s, u"Other"_s, u"B"_s, 2000, 20);
    QVERIFY(
        lib.run(u"UPDATE tracks SET play_count = 2, last_played_at = 5 WHERE id = ?"_s, {played}));
    QCOMPARE(adoptMovedFiles(lib.handle()), 0);
    QCOMPARE(scalar(lib.handle(), u"SELECT COUNT(*) FROM tracks WHERE id = ?"_s, {gone}).toInt(),
             1);

    // Another size, length or title is another file.
    lib.add(u"/m/gone4.mp3"_s, u"Third"_s, u"C"_s, 3000, 30, true);
    lib.add(u"/m/bigger.mp3"_s, u"Third"_s, u"C"_s, 3000, 31);
    lib.add(u"/m/longer.mp3"_s, u"Third"_s, u"C"_s, 3001, 30);
    lib.add(u"/m/retitled.mp3"_s, u"Thirds"_s, u"C"_s, 3000, 30);
    QCOMPARE(adoptMovedFiles(lib.handle()), 0);
}

void TestLibraryWatch::aDeletedCopyFoldsIntoTheCopyThatIsStillThere() {
    // Two copies of a track; the one the user played is deleted: its plays go to the survivor (an
    // unplayed live twin is indistinguishable from a moved file) and no missing row is left.
    Library lib;
    QVERIFY(lib.ok);
    const qint64 played = lib.add(u"/m/copy1.mp3"_s, u"Twin"_s, u"A"_s, 1000, 10, true);
    const qint64 survivor = lib.add(u"/m/copy2.mp3"_s, u"Twin"_s, u"A"_s, 1000, 10);
    QVERIFY(
        lib.run(u"UPDATE tracks SET play_count = 6, last_played_at = 50 WHERE id = ?"_s, {played}));
    QCOMPARE(adoptMovedFiles(lib.handle()), 1);
    QCOMPARE(scalar(lib.handle(), u"SELECT COUNT(*) FROM tracks"_s).toInt(), 1);
    QCOMPARE(
        scalar(lib.handle(), u"SELECT play_count FROM tracks WHERE id = ?"_s, {survivor}).toInt(),
        6);
}

void TestLibraryWatch::aScanJoinsAFileMovedToAnotherFolder() {
    // The whole path with real files: a file is moved from one watched folder to another. The scan
    // of the first flags it missing, the scan of the second finds it new, and the later one joins
    // them whatever the order.
    Library lib;
    QVERIFY(lib.ok);
    QTemporaryDir music;
    const QString fixture = QString::fromUtf8(PULSE_SOURCE_DIR) + "/tests/data/sine.flac";
    QVERIFY(QFile::exists(fixture));
    QVERIFY(QDir().mkpath(music.filePath(u"a"_s)));
    QVERIFY(QDir().mkpath(music.filePath(u"b"_s)));
    QVERIFY(QFile::copy(fixture, music.filePath(u"a/sine.flac"_s)));
    const AddFolderResult a = addWatchedFolder(lib.handle(), music.filePath(u"a"_s));
    const AddFolderResult b = addWatchedFolder(lib.handle(), music.filePath(u"b"_s));
    QVERIFY(a.ok() && b.ok());

    QVERIFY(scanFolder(lib.handle(), a.id, a.path).added == 1);
    QVERIFY(scanFolder(lib.handle(), b.id, b.path).seen == 0);
    const qint64 id = scalar(lib.handle(), u"SELECT id FROM tracks"_s).toLongLong();
    QVERIFY(lib.run(u"UPDATE tracks SET play_count = 3, last_played_at = 77 WHERE id = ?"_s, {id}));

    // Moved to the other folder; the scan of "b" runs first, then "a".
    QVERIFY(QFile::rename(music.filePath(u"a/sine.flac"_s), music.filePath(u"b/renamed.flac"_s)));
    const ScanSummary second = scanFolder(lib.handle(), b.id, b.path);
    QCOMPARE(second.added, 1);
    QCOMPARE(second.adopted, 0); // the old file is not known to be gone yet
    const ScanSummary first = scanFolder(lib.handle(), a.id, a.path);
    QCOMPARE(first.missing, 1);
    QCOMPARE(first.adopted, 1);
    QVERIFY(first.changedLibrary());

    QCOMPARE(scalar(lib.handle(), u"SELECT COUNT(*) FROM tracks"_s).toInt(), 1);
    QCOMPARE(scalar(lib.handle(), u"SELECT play_count FROM tracks"_s).toInt(), 3);
    QCOMPARE(scalar(lib.handle(), u"SELECT folder_id FROM tracks"_s).toLongLong(), b.id);
    QCOMPARE(scalar(lib.handle(), u"SELECT COUNT(*) FROM tracks WHERE missing = 1"_s).toInt(), 0);
}

void TestLibraryWatch::forgettingDeletesOnlyMissingTracksAndTheirHistory() {
    Library lib;
    QVERIFY(lib.ok);
    const qint64 gone = lib.add(u"/m/gone.mp3"_s, u"Gone"_s, u"A"_s, 1000, 1, true);
    lib.add(u"/m/gone2.mp3"_s, u"Gone2"_s, u"A"_s, 1000, 2, true);
    lib.add(u"/m/here.mp3"_s, u"Here"_s, u"A"_s, 1000, 3);
    QVERIFY(lib.run(u"INSERT INTO play_history(track_id, played_at) VALUES (?, 1)"_s, {gone}));

    QCOMPARE(forgetMissingTracks(lib.handle(), {}), 0);
    // A live track named by mistake is not touched, an unknown path is nothing.
    QCOMPARE(forgetMissingTracks(lib.handle(), {u"/m/here.mp3"_s, u"/m/never.mp3"_s}), 0);
    QCOMPARE(scalar(lib.handle(), u"SELECT COUNT(*) FROM tracks"_s).toInt(), 3);

    QCOMPARE(forgetMissingTracks(lib.handle(), {u"/m/gone.mp3"_s, u"/m/here.mp3"_s}), 1);
    QCOMPARE(scalar(lib.handle(), u"SELECT COUNT(*) FROM tracks"_s).toInt(), 2);
    QCOMPARE(scalar(lib.handle(), u"SELECT COUNT(*) FROM play_history"_s).toInt(), 0);
    QCOMPARE(scalar(lib.handle(),
                    u"SELECT COUNT(*) FROM tracks_fts WHERE tracks_fts MATCH '\"gone\"*'"_s)
                 .toInt(),
             1); // only "Gone2"
}

void TestLibraryWatch::theMissingViewListsOnlyMissingTracksWithTheirPlace() {
    Library lib;
    QVERIFY(lib.ok);
    lib.add(u"/m/gone.mp3"_s, u"Gone"_s, u"A"_s, 1000, 1, true);
    lib.add(u"/m/here.mp3"_s, u"Here"_s, u"A"_s, 1000, 3);

    LibraryFilter filter;
    filter.view = LibraryView::Missing;
    QCOMPARE(viewStat(LibraryView::Missing), ViewStat::Path);
    QCOMPARE(paths(queryTracks(lib.handle(), filter)), QStringList{u"/m/gone.mp3"_s});
    QCOMPARE(queryArtists(lib.handle(), filter).size(), 1); // the panes follow
    filter.view = LibraryView::None;
    QCOMPARE(paths(queryTracks(lib.handle(), filter)), QStringList{u"/m/here.mp3"_s});
    // Every other view leaves them out.
    for (const LibraryView view : {LibraryView::RecentlyAdded, LibraryView::NeverPlayed}) {
        filter.view = view;
        QCOMPARE(paths(queryTracks(lib.handle(), filter)), QStringList{u"/m/here.mp3"_s});
    }
    const ViewCounts counts = queryViewCounts(lib.handle());
    QCOMPARE(counts.missing, 1);
    QCOMPARE(counts.neverPlayed, 1);
    QCOMPARE(counts.recentlyAdded, 1);
}

// --- duplicates
// ------------------------------------------------------------------------------------

void TestLibraryWatch::duplicatesAreTracksWithTheSameTitleArtistAndNearlyTheSameLength() {
    Library lib;
    QVERIFY(lib.ok);
    lib.add(u"/m/1.mp3"_s, u"Bohemian Rhapsody"_s, u"Queen"_s, 354000);
    lib.add(u"/m/2.flac"_s, u"BOHEMIAN RHAPSODY"_s, u"queen"_s, 355900); // case, 1.9 s: a copy
    lib.add(u"/m/3.mp3"_s, u"Bohemian Rhapsody"_s, u"Queen"_s, 356100); // 2.1 s from the first: not
    lib.add(u"/m/4.mp3"_s, u"Bohemian Rhapsody"_s, u"Brian May"_s, 354000);    // another artist
    lib.add(u"/m/5.mp3"_s, u"Bohemian Rhapsody (Live)"_s, u"Queen"_s, 354000); // another title
    lib.add(u"/m/6.mp3"_s, u""_s, u"Queen"_s, 100000);                         // no title: never
    lib.add(u"/m/7.mp3"_s, u""_s, u"Queen"_s, 100000);
    lib.add(u"/m/8.mp3"_s, u"Bohemian Rhapsody"_s, u"Queen"_s, 354000, 1,
            true); // missing: not counted

    LibraryFilter filter;
    filter.view = LibraryView::Duplicates;
    // 1 and 2 are copies; 3 is within 2 s of 2 (356100 − 355900) and so a copy of it too.
    QCOMPARE(paths(queryTracks(lib.handle(), filter)),
             (QStringList{u"/m/1.mp3"_s, u"/m/2.flac"_s, u"/m/3.mp3"_s}));
    QCOMPARE(queryViewCounts(lib.handle()).duplicates, 3);
    QCOMPARE(queryViewCounts(lib.handle(), false).duplicates, 0); // skipped on request
}

void TestLibraryWatch::duplicatesAreListedCopyByCopyAndCounted() {
    Library lib;
    QVERIFY(lib.ok);
    lib.add(u"/m/z.mp3"_s, u"Zebra"_s, u"A"_s, 1000);
    lib.add(u"/m/a2.mp3"_s, u"Alpha"_s, u"B"_s, 5000, 1, false, u"Hits"_s);
    lib.add(u"/m/z2.mp3"_s, u"Zebra"_s, u"A"_s, 1000);
    lib.add(u"/m/a1.mp3"_s, u"Alpha"_s, u"B"_s, 5000, 1, false, u"Album"_s);
    lib.add(u"/m/solo.mp3"_s, u"Solo"_s, u"A"_s, 1000);
    lib.add(u"/m/émile1.mp3"_s, u"Émile"_s, u"C"_s, 1000);
    lib.add(u"/m/émile2.mp3"_s, u"Émile"_s, u"C"_s, 1000);

    LibraryFilter filter;
    filter.view = LibraryView::Duplicates;
    // By title (Émile sorts with the E's), the copies of a title together.
    QCOMPARE(paths(queryTracks(lib.handle(), filter)),
             (QStringList{u"/m/a1.mp3"_s, u"/m/a2.mp3"_s, u"/m/émile1.mp3"_s, u"/m/émile2.mp3"_s,
                          u"/m/z.mp3"_s, u"/m/z2.mp3"_s}));
    QCOMPARE(queryViewCounts(lib.handle()).duplicates, 6);

    // The view takes the other filters like the others do: an artist, a search.
    filter.anyArtist = false;
    filter.artist = u"B"_s;
    QCOMPARE(queryTracks(lib.handle(), filter).size(), 2);
    filter.anyArtist = true;
    filter.search = u"zeb"_s;
    QCOMPARE(queryTracks(lib.handle(), filter).size(), 2);
    filter.search = u"solo"_s;
    QCOMPARE(queryTracks(lib.handle(), filter).size(), 0); // a track with no twin is not here
}

void TestLibraryWatch::theMigrationAddsTheIndexTheDuplicateQueryUses() {
    Library lib;
    QVERIFY(lib.ok);
    QCOMPARE(lib.db.schemaVersion(), 3);
    QSqlQuery query(lib.handle());
    QVERIFY(query.exec(
        u"EXPLAIN QUERY PLAN SELECT 1 FROM tracks o WHERE o.title = 'x' AND o.artist = 'y'"_s));
    QString plan;
    while (query.next()) {
        plan += query.value(3).toString();
    }
    QVERIFY2(plan.contains(u"idx_tracks_title_artist"_s), qPrintable(plan));
}

QTEST_MAIN(TestLibraryWatch)
#include "test_librarywatch.moc"

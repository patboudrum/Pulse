#include "library/LibraryDatabase.h"
#include "library/LibrarySchema.h"

#include <QDir>
#include <QFile>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QThread>
#include <QtTest>

#include <atomic>

using namespace pulse::library;
using namespace Qt::StringLiterals;

namespace {

/// First column of the first row of @p sql (bound with @p args), or an invalid QVariant when it
/// fails.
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

/// Runs @p sql; returns whether it succeeded (the error text goes to @p error).
bool exec(QSqlDatabase db, const QString& sql, const QVariantList& args = {},
          QString* error = nullptr) {
    QSqlQuery query(db);
    query.prepare(sql);
    for (const QVariant& arg : args) {
        query.addBindValue(arg);
    }
    const bool ok = query.exec();
    if (!ok && error != nullptr) {
        *error = query.lastError().text();
    }
    return ok;
}

int folderId(QSqlDatabase db, const QString& path) {
    QSqlQuery query(db);
    query.prepare(u"INSERT INTO folders(path, added_at) VALUES(?, 1)"_s);
    query.addBindValue(path);
    return query.exec() ? query.lastInsertId().toInt() : -1;
}

int trackId(QSqlDatabase db, int folder, const QString& path, const QString& artist = {},
            const QString& album = {}) {
    QSqlQuery query(db);
    query.prepare(
        u"INSERT INTO tracks(folder_id, path, size_bytes, mtime_ms, artist, album, added_at) "
        "VALUES(?, ?, 1, 1, ?, ?, 1)"_s);
    query.addBindValue(folder);
    query.addBindValue(path);
    // A default-constructed (null) QString is bound as SQL NULL, which the NOT NULL columns refuse:
    // the scanner (8.2) must bind "" for an unknown tag.
    query.addBindValue(artist.isNull() ? QStringLiteral("") : artist);
    query.addBindValue(album.isNull() ? QStringLiteral("") : album);
    return query.exec() ? query.lastInsertId().toInt() : -1;
}

Migration migration(int version, const QString& description, const QStringList& statements) {
    Migration step;
    step.version = version;
    step.description = description;
    step.statements = statements;
    return step;
}

/// The shipped migrations followed by a test step that adds a column.
QList<Migration> withExtraStep() {
    QList<Migration> list = libraryMigrations();
    list.append(migration(list.size() + 1, u"test: add a column"_s,
                          {u"ALTER TABLE tracks ADD COLUMN rating INTEGER NOT NULL DEFAULT 0"_s}));
    return list;
}

QString queryPlan(QSqlDatabase db, const QString& sql) {
    QSqlQuery query(db);
    if (!query.exec(u"EXPLAIN QUERY PLAN "_s + sql)) {
        return u"ERROR: "_s + query.lastError().text();
    }
    QStringList details;
    while (query.next()) {
        details << query.value(3).toString(); // columns: id, parent, notused, detail
    }
    return details.join(u" | "_s);
}

} // namespace

class TestLibraryDatabase : public QObject {
    Q_OBJECT

private slots:
    void sqliteDriverIsAvailable();
    void shippedMigrationsAreNumberedFromOne();

    void aNewDatabaseIsAtTheLatestVersionWithItsTables();
    void foreignKeysAreEnabledAndFilesUseWal();
    void theFolderOfTheFileIsCreated();
    void reopeningKeepsTheData();
    void defaultPathIsInTheUserDataFolder();
    void closedDatabaseGivesAnInvalidConnection();

    void upgradesAnOlderDatabaseKeepingItsData();
    void aFailedMigrationIsRolledBackCompletely();
    void aNewerDatabaseIsRefusedAndLeftAlone();
    void aBadMigrationListIsRefused();
    void twoConnectionsRacingToUpgradeApplyTheStepOnce();

    void aDamagedFileIsSetAsideAndReplaced();
    void aDirectoryIsNotMistakenForADamagedFile();

    void deletingAFolderRemovesItsTracksAndTheirHistory();
    void constraintsRejectBadRows();
    void artistsAndAlbumsGroupWithoutRegardToCase();
    void theMainQueriesUseTheirIndexes();

    void aReaderIsNotBlockedByAWriterAndSeesCommits();
    void anotherThreadCanOpenItsOwnConnection();
};

void TestLibraryDatabase::sqliteDriverIsAvailable() {
    QVERIFY2(QSqlDatabase::isDriverAvailable(u"QSQLITE"_s),
             "Qt's SQLite plugin (sqldrivers/libqsqlite) is not installed");
}

void TestLibraryDatabase::shippedMigrationsAreNumberedFromOne() {
    const QList<Migration>& all = libraryMigrations();
    QVERIFY(!all.isEmpty());
    for (qsizetype i = 0; i < all.size(); ++i) {
        QCOMPARE(all.at(i).version, int(i + 1));
        QVERIFY(!all.at(i).description.isEmpty());
        QVERIFY(!all.at(i).statements.isEmpty());
    }
    QCOMPARE(latestSchemaVersion(), all.constLast().version);
}

void TestLibraryDatabase::aNewDatabaseIsAtTheLatestVersionWithItsTables() {
    LibraryDatabase library;
    QVERIFY2(library.open(LibraryDatabase::memoryPath()), qPrintable(library.errorString()));
    QCOMPARE(library.error(), DatabaseError::None);
    QCOMPARE(library.schemaVersion(), latestSchemaVersion());

    const QSqlDatabase db = library.database();
    QCOMPARE(scalar(db, u"PRAGMA user_version"_s).toInt(), latestSchemaVersion());

    for (const QString& table : {u"folders"_s, u"tracks"_s, u"play_history"_s}) {
        QCOMPARE(scalar(db, u"SELECT COUNT(*) FROM sqlite_master WHERE type='table' AND name=?"_s,
                        {table})
                     .toInt(),
                 1);
    }
    for (const QString& index :
         {u"idx_tracks_folder"_s, u"idx_tracks_artist_album"_s, u"idx_tracks_albumartist"_s,
          u"idx_tracks_added"_s, u"idx_tracks_most_played"_s, u"idx_tracks_last_played"_s,
          u"idx_play_history_track"_s, u"idx_play_history_time"_s}) {
        QCOMPARE(scalar(db, u"SELECT COUNT(*) FROM sqlite_master WHERE type='index' AND name=?"_s,
                        {index})
                     .toInt(),
                 1);
    }
}

void TestLibraryDatabase::foreignKeysAreEnabledAndFilesUseWal() {
    LibraryDatabase memory;
    QVERIFY(memory.open(LibraryDatabase::memoryPath()));
    QCOMPARE(scalar(memory.database(), u"PRAGMA foreign_keys"_s).toInt(), 1);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    LibraryDatabase file;
    QVERIFY2(file.open(dir.filePath(u"library.db"_s)), qPrintable(file.errorString()));
    QCOMPARE(scalar(file.database(), u"PRAGMA foreign_keys"_s).toInt(), 1);
    QCOMPARE(scalar(file.database(), u"PRAGMA journal_mode"_s).toString().toLower(), u"wal"_s);
}

void TestLibraryDatabase::theFolderOfTheFileIsCreated() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(u"a/b/library.db"_s);
    LibraryDatabase library;
    QVERIFY2(library.open(path), qPrintable(library.errorString()));
    QVERIFY(QFile::exists(path));
    QCOMPARE(library.path(), path);
}

void TestLibraryDatabase::reopeningKeepsTheData() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(u"library.db"_s);
    {
        LibraryDatabase library;
        QVERIFY(library.open(path));
        const int folder = folderId(library.database(), u"/music"_s);
        QVERIFY(folder > 0);
        QVERIFY(trackId(library.database(), folder, u"/music/a.flac"_s, u"Artist"_s, u"Album"_s) >
                0);
    }
    LibraryDatabase again;
    QVERIFY2(again.open(path), qPrintable(again.errorString()));
    QCOMPARE(again.schemaVersion(), latestSchemaVersion());
    QCOMPARE(scalar(again.database(), u"SELECT artist FROM tracks WHERE path='/music/a.flac'"_s)
                 .toString(),
             u"Artist"_s);
    QCOMPARE(again.recoveredFrom(), QString());
}

void TestLibraryDatabase::defaultPathIsInTheUserDataFolder() {
    const QString path = LibraryDatabase::defaultPath();
    QVERIFY(!path.isEmpty());
    QVERIFY(path.endsWith(u"library.db"_s));
}

void TestLibraryDatabase::closedDatabaseGivesAnInvalidConnection() {
    LibraryDatabase library;
    QVERIFY(!library.isOpen());
    QVERIFY(!library.database().isValid());
    QVERIFY(library.open(LibraryDatabase::memoryPath()));
    QVERIFY(library.isOpen());
    QVERIFY(library.database().isOpen());
    library.close();
    QVERIFY(!library.isOpen());
    QVERIFY(!library.database().isValid());
    QCOMPARE(library.schemaVersion(), 0);
    // Opening again on the same object works (and closes what was open).
    QVERIFY(library.open(LibraryDatabase::memoryPath()));
    QVERIFY(library.open(LibraryDatabase::memoryPath()));
    QVERIFY(library.isOpen());
}

void TestLibraryDatabase::upgradesAnOlderDatabaseKeepingItsData() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(u"library.db"_s);
    {
        LibraryDatabase old;
        QVERIFY(old.open(path)); // the shipped schema
        const int folder = folderId(old.database(), u"/music"_s);
        QVERIFY(trackId(old.database(), folder, u"/music/a.flac"_s) > 0);
    }
    const QList<Migration> newer = withExtraStep();
    LibraryDatabase library;
    QVERIFY2(library.open(path, newer), qPrintable(library.errorString()));
    QCOMPARE(library.schemaVersion(), int(newer.size()));
    QCOMPARE(scalar(library.database(), u"PRAGMA user_version"_s).toInt(), int(newer.size()));
    // The old row is still there and has the new column's default.
    QCOMPARE(scalar(library.database(), u"SELECT rating FROM tracks WHERE path='/music/a.flac'"_s)
                 .toInt(),
             0);
}

void TestLibraryDatabase::aFailedMigrationIsRolledBackCompletely() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(u"library.db"_s);
    {
        LibraryDatabase old;
        QVERIFY(old.open(path));
        QVERIFY(folderId(old.database(), u"/music"_s) > 0);
    }
    QList<Migration> broken = libraryMigrations();
    broken.append(
        migration(broken.size() + 1, u"test: half works"_s,
                  {u"CREATE TABLE half_done (id INTEGER)"_s,
                   u"ALTER TABLE tracks ADD COLUMN ok_column INTEGER"_s, u"THIS IS NOT SQL"_s}));
    {
        LibraryDatabase library;
        QVERIFY(!library.open(path, broken));
        QCOMPARE(library.error(), DatabaseError::MigrationFailed);
        QVERIFY2(library.errorString().contains(u"migration %1"_s.arg(broken.size())),
                 qPrintable(library.errorString()));
        QVERIFY2(library.errorString().contains(u"THIS IS NOT SQL"_s),
                 qPrintable(library.errorString()));
        QVERIFY(!library.isOpen());
    }
    // Nothing of the failed step remains, and the data is intact.
    LibraryDatabase after;
    QVERIFY2(after.open(path), qPrintable(after.errorString()));
    QCOMPARE(after.schemaVersion(), latestSchemaVersion());
    QCOMPARE(
        scalar(after.database(), u"SELECT COUNT(*) FROM sqlite_master WHERE name='half_done'"_s)
            .toInt(),
        0);
    QCOMPARE(scalar(after.database(),
                    u"SELECT COUNT(*) FROM pragma_table_info('tracks') WHERE name='ok_column'"_s)
                 .toInt(),
             0);
    QCOMPARE(scalar(after.database(), u"SELECT COUNT(*) FROM folders"_s).toInt(), 1);
}

void TestLibraryDatabase::aNewerDatabaseIsRefusedAndLeftAlone() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(u"library.db"_s);
    const QList<Migration> future = withExtraStep();
    {
        LibraryDatabase newer;
        QVERIFY(newer.open(path, future)); // as a later PULSE would have left it
        QVERIFY(folderId(newer.database(), u"/music"_s) > 0);
    }
    {
        LibraryDatabase library; // this PULSE only knows the shipped schema
        QVERIFY(!library.open(path));
        QCOMPARE(library.error(), DatabaseError::NewerSchema);
        QVERIFY2(library.errorString().contains(QString::number(future.size())),
                 qPrintable(library.errorString()));
        QVERIFY(!library.isOpen());
        QCOMPARE(library.recoveredFrom(), QString()); // a newer file is not a damaged file
    }
    QVERIFY(!QFile::exists(path + u".bad"_s));
    LibraryDatabase later;
    QVERIFY2(later.open(path, future), qPrintable(later.errorString()));
    QCOMPARE(later.schemaVersion(), int(future.size()));
    QCOMPARE(scalar(later.database(), u"SELECT COUNT(*) FROM folders"_s).toInt(), 1);
}

void TestLibraryDatabase::aBadMigrationListIsRefused() {
    QList<Migration> gap = libraryMigrations();
    gap.append(migration(gap.size() + 2, u"test: skips a number"_s, {u"SELECT 1"_s}));
    LibraryDatabase library;
    QVERIFY(!library.open(LibraryDatabase::memoryPath(), gap));
    QCOMPARE(library.error(), DatabaseError::MigrationFailed);
    QVERIFY2(library.errorString().contains(u"numbered"_s), qPrintable(library.errorString()));
}

void TestLibraryDatabase::twoConnectionsRacingToUpgradeApplyTheStepOnce() {
    for (int round = 0; round < 5; ++round) {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(u"library.db"_s);
        std::atomic<bool> go{false};
        std::atomic<int> opened{0};
        std::atomic<int> version{0};
        const auto work = [&] {
            while (!go.load()) {
                QThread::yieldCurrentThread();
            }
            LibraryDatabase library;
            if (library.open(path)) {
                ++opened;
                version = library.schemaVersion();
            }
        };
        QThread* a = QThread::create(work);
        QThread* b = QThread::create(work);
        a->start();
        b->start();
        go = true;
        QVERIFY(a->wait(20000));
        QVERIFY(b->wait(20000));
        delete a;
        delete b;
        QCOMPARE(opened.load(), 2);
        QCOMPARE(version.load(), latestSchemaVersion());
        // Switching to WAL can lose the race (the file is locked by the other upgrade); the next
        // opening does it, and the mode then sticks to the file.
        LibraryDatabase later;
        QVERIFY(later.open(path));
        QCOMPARE(scalar(later.database(), u"PRAGMA journal_mode"_s).toString().toLower(), u"wal"_s);
    }
}

void TestLibraryDatabase::aDamagedFileIsSetAsideAndReplaced() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(u"library.db"_s);
    const QByteArray junk(8192, 'x');
    for (const QString& file : {path, path + u"-wal"_s}) {
        QFile f(file);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(junk);
    }

    LibraryDatabase library;
    QVERIFY2(library.open(path), qPrintable(library.errorString()));
    QCOMPARE(library.error(), DatabaseError::None);
    QCOMPARE(library.recoveredFrom(), path + u".bad"_s);
    QCOMPARE(library.schemaVersion(), latestSchemaVersion());

    QFile bad(path + u".bad"_s);
    QVERIFY(bad.open(QIODevice::ReadOnly));
    QCOMPARE(bad.readAll(), junk);                          // the old content is kept for the user
    QVERIFY(folderId(library.database(), u"/music"_s) > 0); // and the new database works
}

void TestLibraryDatabase::aDirectoryIsNotMistakenForADamagedFile() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(u"library.db"_s);
    QVERIFY(QDir().mkpath(path)); // a folder where the file should be
    LibraryDatabase library;
    QVERIFY(!library.open(path));
    QCOMPARE(library.error(), DatabaseError::CannotOpen);
    QVERIFY(QFileInfo(path).isDir()); // not renamed
    QVERIFY(!QFile::exists(path + u".bad"_s));
}

void TestLibraryDatabase::deletingAFolderRemovesItsTracksAndTheirHistory() {
    LibraryDatabase library;
    QVERIFY(library.open(LibraryDatabase::memoryPath()));
    const QSqlDatabase db = library.database();
    const int keep = folderId(db, u"/keep"_s);
    const int drop = folderId(db, u"/drop"_s);
    const int keptTrack = trackId(db, keep, u"/keep/a.mp3"_s);
    const int droppedTrack = trackId(db, drop, u"/drop/b.mp3"_s);
    QVERIFY(keptTrack > 0 && droppedTrack > 0);
    QVERIFY(
        exec(db, u"INSERT INTO play_history(track_id, played_at) VALUES(?, 10)"_s, {keptTrack}));
    QVERIFY(
        exec(db, u"INSERT INTO play_history(track_id, played_at) VALUES(?, 11)"_s, {droppedTrack}));
    QVERIFY(
        exec(db, u"INSERT INTO play_history(track_id, played_at) VALUES(?, 12)"_s, {droppedTrack}));

    QVERIFY(exec(db, u"DELETE FROM folders WHERE id=?"_s, {drop}));
    QCOMPARE(scalar(db, u"SELECT COUNT(*) FROM tracks"_s).toInt(), 1);
    QCOMPARE(scalar(db, u"SELECT COUNT(*) FROM play_history"_s).toInt(), 1);
    QCOMPARE(scalar(db, u"SELECT path FROM tracks"_s).toString(), u"/keep/a.mp3"_s);
}

void TestLibraryDatabase::constraintsRejectBadRows() {
    LibraryDatabase library;
    QVERIFY(library.open(LibraryDatabase::memoryPath()));
    const QSqlDatabase db = library.database();
    const int folder = folderId(db, u"/music"_s);
    QVERIFY(folder > 0);

    QVERIFY(trackId(db, folder, u"/music/a.mp3"_s) > 0);
    QCOMPARE(trackId(db, folder, u"/music/a.mp3"_s), -1);           // path is unique
    QCOMPARE(folderId(db, u"/music"_s), -1);                        // so is the folder's
    QCOMPARE(trackId(db, folder + 100, u"/elsewhere/b.mp3"_s), -1); // unknown folder
    QVERIFY(!exec(
        db, u"INSERT INTO play_history(track_id, played_at) VALUES(999, 1)"_s)); // unknown track
    QVERIFY(!exec(db, u"UPDATE tracks SET missing = 2"_s));                      // flag is 0 or 1

    // Unknown tags default to empty / 0, "never played" to NULL.
    QCOMPARE(scalar(db, u"SELECT title || '|' || genre FROM tracks"_s).toString(), u"|"_s);
    QCOMPARE(scalar(db, u"SELECT year + track_no + disc_no + play_count + missing FROM tracks"_s)
                 .toInt(),
             0);
    QVERIFY(scalar(db, u"SELECT last_played_at IS NULL FROM tracks"_s).toBool());
}

void TestLibraryDatabase::artistsAndAlbumsGroupWithoutRegardToCase() {
    LibraryDatabase library;
    QVERIFY(library.open(LibraryDatabase::memoryPath()));
    const QSqlDatabase db = library.database();
    const int folder = folderId(db, u"/music"_s);
    QVERIFY(trackId(db, folder, u"/music/1.mp3"_s, u"AC/DC"_s, u"Back in Black"_s) > 0);
    QVERIFY(trackId(db, folder, u"/music/2.mp3"_s, u"ac/dc"_s, u"BACK IN BLACK"_s) > 0);
    QCOMPARE(scalar(db, u"SELECT COUNT(DISTINCT artist) FROM tracks"_s).toInt(), 1);
    QCOMPARE(
        scalar(db, u"SELECT COUNT(*) FROM (SELECT 1 FROM tracks GROUP BY artist, album)"_s).toInt(),
        1);
    QCOMPARE(scalar(db, u"SELECT COUNT(*) FROM tracks WHERE artist = 'Ac/Dc'"_s).toInt(), 2);
}

void TestLibraryDatabase::theMainQueriesUseTheirIndexes() {
    LibraryDatabase library;
    QVERIFY(library.open(LibraryDatabase::memoryPath()));
    const QSqlDatabase db = library.database();

    const auto uses = [&](const QString& sql, const QString& index) {
        const QString plan = queryPlan(db, sql);
        QVERIFY2(plan.contains(index), qPrintable(u"%1 -> %2"_s.arg(sql, plan)));
    };
    uses(u"SELECT id FROM tracks ORDER BY added_at DESC LIMIT 100"_s, u"idx_tracks_added"_s);
    uses(u"SELECT id FROM tracks WHERE play_count > 0 ORDER BY play_count DESC LIMIT 100"_s,
         u"idx_tracks_most_played"_s);
    uses(
        u"SELECT id FROM tracks WHERE last_played_at IS NOT NULL ORDER BY last_played_at DESC LIMIT 100"_s,
        u"idx_tracks_last_played"_s);
    uses(u"SELECT artist, album, COUNT(*) FROM tracks GROUP BY artist, album"_s,
         u"idx_tracks_artist_album"_s);
    uses(u"SELECT album_artist, album, COUNT(*) FROM tracks GROUP BY album_artist, album"_s,
         u"idx_tracks_albumartist"_s);
    uses(u"SELECT id FROM tracks WHERE folder_id = 1"_s, u"idx_tracks_folder"_s);
    uses(u"SELECT id FROM play_history WHERE track_id = 1"_s, u"idx_play_history_track"_s);
    uses(u"SELECT track_id FROM play_history ORDER BY played_at DESC LIMIT 100"_s,
         u"idx_play_history_time"_s);
}

void TestLibraryDatabase::aReaderIsNotBlockedByAWriterAndSeesCommits() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(u"library.db"_s);
    LibraryDatabase writer;
    LibraryDatabase reader;
    QVERIFY2(writer.open(path), qPrintable(writer.errorString()));
    QVERIFY2(reader.open(path), qPrintable(reader.errorString()));

    QSqlDatabase w = writer.database();
    QVERIFY(w.transaction());
    QVERIFY(folderId(w, u"/music"_s) > 0);
    // The writer holds an open transaction: the reader still reads, and does not see the row yet.
    QCOMPARE(scalar(reader.database(), u"SELECT COUNT(*) FROM folders"_s).toInt(), 0);
    QVERIFY(w.commit());
    QCOMPARE(scalar(reader.database(), u"SELECT COUNT(*) FROM folders"_s).toInt(), 1);
}

void TestLibraryDatabase::anotherThreadCanOpenItsOwnConnection() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(u"library.db"_s);
    LibraryDatabase library;
    QVERIFY(library.open(path));
    QVERIFY(folderId(library.database(), u"/music"_s) > 0);

    std::atomic<int> seen{-1};
    QThread* thread = QThread::create([&] {
        LibraryDatabase mine;
        if (mine.open(path)) {
            seen = scalar(mine.database(), u"SELECT COUNT(*) FROM folders"_s).toInt();
        }
    });
    thread->start();
    QVERIFY(thread->wait(20000));
    delete thread;
    QCOMPARE(seen.load(), 1);
}

QTEST_GUILESS_MAIN(TestLibraryDatabase)
#include "test_librarydatabase.moc"

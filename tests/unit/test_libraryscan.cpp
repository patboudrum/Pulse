#include "library/FolderScan.h"
#include "library/LibraryDatabase.h"
#include "library/LibraryFolders.h"
#include "library/LibraryScanner.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSignalSpy>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtTest>

using namespace pulse::library;
using namespace Qt::StringLiterals;

namespace {

QString fixture(const char* name) {
    return QString::fromUtf8(PULSE_SOURCE_DIR) + "/tests/data/" + QString::fromUtf8(name);
}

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

bool exec(QSqlDatabase db, const QString& sql, const QVariantList& args = {}) {
    QSqlQuery query(db);
    query.prepare(sql);
    for (const QVariant& arg : args) {
        query.addBindValue(arg);
    }
    return query.exec();
}

int trackCount(QSqlDatabase db) {
    return scalar(db, u"SELECT COUNT(*) FROM tracks"_s).toInt();
}

/// A mono 8 kHz 16-bit PCM WAV of @p samples samples (silence): small, valid, tagless; different
/// lengths give different sizes.
QByteArray wavBytes(int samples) {
    const quint32 dataSize = static_cast<quint32>(samples) * 2;
    QByteArray bytes;
    const auto le32 = [&](quint32 v) {
        for (int i = 0; i < 4; ++i) {
            bytes.append(static_cast<char>((v >> (8 * i)) & 0xff));
        }
    };
    const auto le16 = [&](quint16 v) {
        bytes.append(static_cast<char>(v & 0xff));
        bytes.append(static_cast<char>(v >> 8));
    };
    bytes.append("RIFF");
    le32(36 + dataSize);
    bytes.append("WAVEfmt ");
    le32(16);
    le16(1);     // PCM
    le16(1);     // mono
    le32(8000);  // sample rate
    le32(16000); // byte rate
    le16(2);     // block align
    le16(16);    // bits
    bytes.append("data");
    le32(dataSize);
    bytes.append(QByteArray(static_cast<qsizetype>(dataSize), '\0'));
    return bytes;
}

bool writeFile(const QString& path, const QByteArray& bytes) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

bool copyFixture(const char* name, const QString& to) {
    QDir().mkpath(QFileInfo(to).absolutePath());
    QFile::remove(to);
    return QFile::copy(fixture(name), to);
}

} // namespace

class TestLibraryScan : public QObject {
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    // scanFolder
    void readsTagsOfFilesInTheWholeTree();
    void aFileWithoutTagsIsStoredWithEmptyTextNotNull();
    void aSecondScanReadsNothing();
    void aChangedFileIsReadAgainAndKeepsItsHistory();
    void aVanishedFileIsFlaggedMissingAndRestoredWhenItComesBack();
    void aFileThatCannotBeReadIsSkipped();
    void aCancelledScanFlagsNothing();
    void anUnavailableFolderFlagsNothing();
    void linksAreFollowedOnceEach();
    void progressIsReportedAndEndsWithTheTotals();

    // folders
    void pathsAreNormalizedAndComparedByComponent();
    void addingFoldersHandlesOverlap();
    void removingAFolderRemovesItsTracks();

    // LibraryScanner (thread)
    void theScannerFillsTheLibraryInTheBackground();
    void theScannerRescansIncrementally();
    void cancelStopsTheScanButNotARemoval();
    void destroyingTheScannerWhileItWorksIsSafe();
    void anUnopenableDatabaseIsReported();

private:
    QString path(const QString& relative) const { return m_music.filePath(relative); }
    ScanSummary scan(qint64 folderId, const ScanCancelFn& cancel = {}) {
        return scanFolder(m_db.database(), folderId, m_music.path(), cancel);
    }
    qint64 addRoot() {
        const AddFolderResult added = addWatchedFolder(m_db.database(), m_music.path());
        return added.ok() ? added.id : -1;
    }
    void buildTree() {
        QVERIFY(copyFixture("sine.mp3", path(u"a.mp3"_s)));
        QVERIFY(copyFixture("sine.flac", path(u"rock/b.flac"_s)));
        QVERIFY(copyFixture("sine.ogg", path(u"rock/live/c.ogg"_s)));
        QVERIFY(writeFile(path(u"rock/cover.jpg"_s), "not audio"));
        QVERIFY(writeFile(path(u"readme.txt"_s), "not audio"));
        QVERIFY(copyFixture("sine.mp3", path(u".hidden/h.mp3"_s)));
    }

    QTemporaryDir m_root;
    QDir m_music;
    QString m_dbPath;
    LibraryDatabase m_db;
};

void TestLibraryScan::init() {
    QVERIFY(m_root.isValid());
    QVERIFY(QDir(m_root.path()).mkpath(u"music"_s));
    m_music = QDir(m_root.filePath(u"music"_s));
    m_dbPath = m_root.filePath(u"library.db"_s);
    QVERIFY2(m_db.open(m_dbPath), qPrintable(m_db.errorString()));
}

void TestLibraryScan::cleanup() {
    m_db.close();
    QDir(m_root.filePath(u"music"_s)).removeRecursively();
    QFile::remove(m_dbPath);
    QFile::remove(m_dbPath + u"-wal"_s);
    QFile::remove(m_dbPath + u"-shm"_s);
}

void TestLibraryScan::readsTagsOfFilesInTheWholeTree() {
    buildTree();
    const qint64 id = addRoot();
    QVERIFY(id > 0);

    const ScanSummary result = scan(id);
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QCOMPARE(result.seen, 3); // hidden folder, cover and text file are not audio of the library
    QCOMPARE(result.added, 3);
    QCOMPARE(result.updated, 0);
    QVERIFY(!result.cancelled);
    QCOMPARE(trackCount(m_db.database()), 3);

    QSqlQuery query(m_db.database());
    query.prepare(u"SELECT title, artist, album, duration_ms, sample_rate_hz, channels, size_bytes,"
                  " mtime_ms, added_at, missing, play_count, last_played_at, folder_id"
                  " FROM tracks WHERE path = ?"_s);
    query.addBindValue(path(u"rock/live/c.ogg"_s));
    QVERIFY(query.exec() && query.next());
    QCOMPARE(query.value(0).toString(), u"Test Title Éloïse"_s);
    QCOMPARE(query.value(1).toString(), u"Test Artist"_s);
    QVERIFY(query.value(3).toInt() > 0);
    QVERIFY(query.value(4).toInt() > 0);
    QVERIFY(query.value(5).toInt() > 0);
    QCOMPARE(query.value(6).toLongLong(), QFileInfo(path(u"rock/live/c.ogg"_s)).size());
    QCOMPARE(query.value(7).toLongLong(),
             QFileInfo(path(u"rock/live/c.ogg"_s)).lastModified().toMSecsSinceEpoch());
    QVERIFY(query.value(8).toLongLong() > 0);
    QCOMPARE(query.value(9).toInt(), 0);
    QCOMPARE(query.value(10).toInt(), 0);
    QVERIFY(query.value(11).isNull());
    QCOMPARE(query.value(12).toLongLong(), id);

    // The folder remembers when it was scanned.
    QVERIFY(scalar(m_db.database(), u"SELECT last_scan_at FROM folders WHERE id = ?"_s, {id})
                .toLongLong() > 0);
}

void TestLibraryScan::aFileWithoutTagsIsStoredWithEmptyTextNotNull() {
    QVERIFY(copyFixture("mono_22k.ogg", path(u"plain.ogg"_s)));
    QVERIFY(writeFile(path(u"silence.wav"_s), wavBytes(800)));
    const qint64 id = addRoot();
    const ScanSummary result = scan(id);
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QCOMPARE(result.added, 2);

    QCOMPARE(scalar(m_db.database(),
                    u"SELECT COUNT(*) FROM tracks WHERE title = '' AND artist = '' AND album = ''"
                    " AND album_artist = '' AND genre = '' AND year = 0 AND track_no = 0"_s)
                 .toInt(),
             2);
    QCOMPARE(scalar(m_db.database(), u"SELECT sample_rate_hz FROM tracks WHERE path = ?"_s,
                    {path(u"silence.wav"_s)})
                 .toInt(),
             8000);
}

void TestLibraryScan::aSecondScanReadsNothing() {
    buildTree();
    const qint64 id = addRoot();
    QCOMPARE(scan(id).added, 3);

    // Prove that an unchanged file is not read: replace its content by a different file of exactly
    // the same size and give back the modification time. A re-read would show the new title.
    const QString target = path(u"rock/b.flac"_s);
    const QFileInfo before(target);
    const QDateTime mtime = before.lastModified();
    QByteArray bytes;
    {
        QFile in(fixture("sine.flac"));
        QVERIFY(in.open(QIODevice::ReadOnly));
        bytes = in.readAll();
    }
    // Damage the tag area without changing the size: the file would no longer give its old title.
    bytes.replace("Test Title", "XXXX XXXXX");
    QVERIFY(writeFile(target, bytes));
    QFile file(target);
    QVERIFY(file.open(QIODevice::ReadWrite));
    QVERIFY(file.setFileTime(mtime, QFileDevice::FileModificationTime));
    file.close();
    QCOMPARE(QFileInfo(target).size(), before.size());

    const ScanSummary again = scan(id);
    QCOMPARE(again.seen, 3);
    QCOMPARE(again.unchanged, 3);
    QCOMPARE(again.added, 0);
    QCOMPARE(again.updated, 0);
    QVERIFY(!again.changedLibrary());
    QCOMPARE(
        scalar(m_db.database(), u"SELECT title FROM tracks WHERE path = ?"_s, {target}).toString(),
        u"Test Title Éloïse"_s);
}

void TestLibraryScan::aChangedFileIsReadAgainAndKeepsItsHistory() {
    buildTree();
    const qint64 id = addRoot();
    QCOMPARE(scan(id).added, 3);

    const QString target = path(u"a.mp3"_s);
    const QVariant trackId =
        scalar(m_db.database(), u"SELECT id FROM tracks WHERE path = ?"_s, {target});
    const QVariant addedAt =
        scalar(m_db.database(), u"SELECT added_at FROM tracks WHERE path = ?"_s, {target});
    QVERIFY(exec(m_db.database(),
                 u"UPDATE tracks SET play_count = 7, last_played_at = 123 WHERE id = ?"_s,
                 {trackId}));
    QVERIFY(exec(m_db.database(), u"INSERT INTO play_history(track_id, played_at) VALUES(?, 1)"_s,
                 {trackId}));

    QThread::msleep(20);
    QVERIFY(copyFixture("sine.ogg", target)); // different content, size and modification time
    const ScanSummary again = scan(id);
    QCOMPARE(again.updated, 1);
    QCOMPARE(again.unchanged, 2);
    QCOMPARE(again.added, 0);

    QCOMPARE(trackCount(m_db.database()), 3);
    QCOMPARE(scalar(m_db.database(), u"SELECT id FROM tracks WHERE path = ?"_s, {target}), trackId);
    QCOMPARE(scalar(m_db.database(), u"SELECT added_at FROM tracks WHERE path = ?"_s, {target}),
             addedAt);
    QCOMPARE(
        scalar(m_db.database(), u"SELECT play_count FROM tracks WHERE id = ?"_s, {trackId}).toInt(),
        7);
    QCOMPARE(scalar(m_db.database(), u"SELECT COUNT(*) FROM play_history WHERE track_id = ?"_s,
                    {trackId})
                 .toInt(),
             1);
    QCOMPARE(scalar(m_db.database(), u"SELECT size_bytes FROM tracks WHERE id = ?"_s, {trackId})
                 .toLongLong(),
             QFileInfo(target).size());
}

void TestLibraryScan::aVanishedFileIsFlaggedMissingAndRestoredWhenItComesBack() {
    buildTree();
    const qint64 id = addRoot();
    QCOMPARE(scan(id).added, 3);
    const QString target = path(u"rock/b.flac"_s);
    const QVariant trackId =
        scalar(m_db.database(), u"SELECT id FROM tracks WHERE path = ?"_s, {target});
    QVERIFY(exec(m_db.database(), u"INSERT INTO play_history(track_id, played_at) VALUES(?, 1)"_s,
                 {trackId}));

    const QByteArray content = [&] {
        QFile in(target);
        return in.open(QIODevice::ReadOnly) ? in.readAll() : QByteArray();
    }();
    const QDateTime mtime = QFileInfo(target).lastModified();
    QVERIFY(QFile::remove(target));

    const ScanSummary gone = scan(id);
    QCOMPARE(gone.missing, 1);
    QCOMPARE(gone.seen, 2);
    // Flagged, not deleted: its history is safe.
    QCOMPARE(trackCount(m_db.database()), 3);
    QCOMPARE(
        scalar(m_db.database(), u"SELECT missing FROM tracks WHERE id = ?"_s, {trackId}).toInt(),
        1);
    QCOMPARE(scalar(m_db.database(), u"SELECT COUNT(*) FROM play_history"_s).toInt(), 1);

    // A further scan does not count it again.
    QCOMPARE(scan(id).missing, 0);

    // The file comes back unchanged (an unplugged disk plugged in again): same row, flag cleared.
    QVERIFY(writeFile(target, content));
    QFile file(target);
    QVERIFY(file.open(QIODevice::ReadWrite));
    QVERIFY(file.setFileTime(mtime, QFileDevice::FileModificationTime));
    file.close();
    const ScanSummary back = scan(id);
    QCOMPARE(back.restored, 1);
    QCOMPARE(back.unchanged, 3);
    QCOMPARE(
        scalar(m_db.database(), u"SELECT missing FROM tracks WHERE id = ?"_s, {trackId}).toInt(),
        0);
}

void TestLibraryScan::aFileThatCannotBeReadIsSkipped() {
    QVERIFY(copyFixture("sine.mp3", path(u"good.mp3"_s)));
    QVERIFY(writeFile(path(u"empty.flac"_s), {}));
    QVERIFY(writeFile(path(u"garbage.ogg"_s), QByteArray(5000, '\x7f')));
    const qint64 id = addRoot();
    const ScanSummary result = scan(id);
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QCOMPARE(result.seen, 3);
    QVERIFY(result.unreadable >= 1);
    QCOMPARE(result.added + result.unreadable, 3);
    QCOMPARE(trackCount(m_db.database()), result.added);
    QCOMPARE(scalar(m_db.database(), u"SELECT COUNT(*) FROM tracks WHERE path = ?"_s,
                    {path(u"good.mp3"_s)})
                 .toInt(),
             1);
}

void TestLibraryScan::aCancelledScanFlagsNothing() {
    buildTree();
    const qint64 id = addRoot();
    QCOMPARE(scan(id).added, 3);
    QVERIFY(QFile::remove(path(u"a.mp3"_s)));

    const ScanSummary stopped = scan(id, [] { return true; });
    QVERIFY(stopped.cancelled);
    QCOMPARE(stopped.missing, 0);
    QCOMPARE(scalar(m_db.database(), u"SELECT COUNT(*) FROM tracks WHERE missing = 1"_s).toInt(),
             0);

    // Cancelling halfway keeps what was read so far.
    QVERIFY(copyFixture("sine.ogg", path(u"new1.ogg"_s)));
    QVERIFY(copyFixture("sine.ogg", path(u"rock/new2.ogg"_s)));
    int polls = 0;
    const ScanSummary partial = scan(id, [&polls] { return ++polls > 2; });
    QVERIFY(partial.cancelled);
    QCOMPARE(partial.missing, 0);
    QVERIFY(trackCount(m_db.database()) >= 3);

    // A complete scan afterwards settles everything.
    const ScanSummary full = scan(id);
    QVERIFY(!full.cancelled);
    QCOMPARE(full.missing, 1);
    QCOMPARE(trackCount(m_db.database()), 5);
}

void TestLibraryScan::anUnavailableFolderFlagsNothing() {
    buildTree();
    const qint64 id = addRoot();
    QCOMPARE(scan(id).added, 3);

    QVERIFY(QDir(m_music.path()).removeRecursively());
    const ScanSummary result = scan(id);
    QVERIFY(!result.error.isEmpty());
    QCOMPARE(result.missing, 0);
    QCOMPARE(scalar(m_db.database(), u"SELECT COUNT(*) FROM tracks WHERE missing = 1"_s).toInt(),
             0);
    QCOMPARE(trackCount(m_db.database()), 3);
}

void TestLibraryScan::linksAreFollowedOnceEach() {
#ifdef Q_OS_WIN
    QSKIP("symbolic links need privileges on Windows");
#else
    QTemporaryDir elsewhere;
    QVERIFY(elsewhere.isValid());
    QVERIFY(copyFixture("sine.flac", elsewhere.filePath(u"linked.flac"_s)));
    QVERIFY(copyFixture("sine.mp3", path(u"real/a.mp3"_s)));
    // A link to a folder outside the root is followed; a link back to the root's own folder is a
    // loop that must end; two links to the same folder walk it once.
    QVERIFY(QFile::link(elsewhere.path(), path(u"ext"_s)));
    QVERIFY(QFile::link(elsewhere.path(), path(u"ext2"_s)));
    QVERIFY(QFile::link(m_music.path(), path(u"real/loop"_s)));

    const qint64 id = addRoot();
    const ScanSummary result = scan(id);
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QCOMPARE(result.seen, 2); // real/a.mp3 once, linked.flac once
    QCOMPARE(trackCount(m_db.database()), 2);
#endif
}

void TestLibraryScan::progressIsReportedAndEndsWithTheTotals() {
    for (int i = 0; i < 30; ++i) {
        QVERIFY(writeFile(path(u"d%1/%2.wav"_s.arg(i % 3).arg(i)), wavBytes(100 + i)));
    }
    const qint64 id = addRoot();
    QList<ScanSummary> reports;
    const ScanSummary result = scanFolder(m_db.database(), id, m_music.path(), {},
                                          [&reports](const ScanSummary& s) { reports.append(s); });
    QCOMPARE(result.added, 30);
    QVERIFY(!reports.isEmpty());
    QCOMPARE(reports.last().added, 30); // the last report is the final one
    for (qsizetype i = 1; i < reports.size(); ++i) {
        QVERIFY(reports.at(i).seen >= reports.at(i - 1).seen);
    }
}

void TestLibraryScan::pathsAreNormalizedAndComparedByComponent() {
    // On Windows a path starting with "/" belongs to the current drive ("D:/music/pop").
    QCOMPARE(normalizedFolderPath(u"/music/rock/../pop/"_s),
             QFileInfo(u"/music/pop"_s).absoluteFilePath());
    QCOMPARE(normalizedFolderPath(u""_s), QString());
    QVERIFY(isInsideFolder(u"/music/rock"_s, u"/music"_s));
    QVERIFY(isInsideFolder(u"/music"_s, u"/music"_s));
    QVERIFY(!isInsideFolder(u"/music2"_s, u"/music"_s));
    QVERIFY(!isInsideFolder(u"/music"_s, u"/music/rock"_s));
    QVERIFY(isInsideFolder(u"/music"_s, u"/"_s));
}

void TestLibraryScan::addingFoldersHandlesOverlap() {
    QVERIFY(QDir(m_music.path()).mkpath(u"rock"_s));
    QVERIFY(QDir(m_music.path()).mkpath(u"pop"_s));
    QVERIFY(QDir(m_music.path()).mkpath(u"rock2"_s));
    const QSqlDatabase db = m_db.database();

    QCOMPARE(addWatchedFolder(db, path(u"nowhere"_s)).status, AddFolderStatus::NotAFolder);
    QVERIFY(writeFile(path(u"file.txt"_s), "x"));
    QCOMPARE(addWatchedFolder(db, path(u"file.txt"_s)).status, AddFolderStatus::NotAFolder);
    QCOMPARE(addWatchedFolder(db, QString()).status, AddFolderStatus::NotAFolder);

    const AddFolderResult rock = addWatchedFolder(db, path(u"rock/"_s)); // trailing slash
    QCOMPARE(rock.status, AddFolderStatus::Added);
    QCOMPARE(rock.path, path(u"rock"_s));
    const AddFolderResult again = addWatchedFolder(db, path(u"rock"_s));
    QCOMPARE(again.status, AddFolderStatus::AlreadyWatched);
    QCOMPARE(again.id, rock.id);

    // A neighbour whose name starts the same is not "inside".
    QCOMPARE(addWatchedFolder(db, path(u"rock2"_s)).status, AddFolderStatus::Added);

    // A sub-folder of a watched folder is covered by it.
    QVERIFY(QDir(m_music.path()).mkpath(u"rock/live"_s));
    const AddFolderResult covered = addWatchedFolder(db, path(u"rock/live"_s));
    QCOMPARE(covered.status, AddFolderStatus::Covered);
    QCOMPARE(covered.id, rock.id);
    QCOMPARE(watchedFolders(db).size(), 2);

    // The parent of watched folders absorbs them, keeping their tracks, ids and history.
    QVERIFY(copyFixture("sine.mp3", path(u"rock/a.mp3"_s)));
    QVERIFY(copyFixture("sine.mp3", path(u"rock2/z.mp3"_s)));
    const ScanSummary rockScan = scanFolder(db, rock.id, path(u"rock"_s));
    QCOMPARE(rockScan.added, 1);
    const QVariant trackId =
        scalar(db, u"SELECT id FROM tracks WHERE path = ?"_s, {path(u"rock/a.mp3"_s)});
    QVERIFY(exec(db, u"INSERT INTO play_history(track_id, played_at) VALUES(?, 1)"_s, {trackId}));

    const AddFolderResult parent = addWatchedFolder(db, m_music.path());
    QCOMPARE(parent.status, AddFolderStatus::Added);
    QCOMPARE(parent.merged, 2);
    const QList<WatchedFolder> folders = watchedFolders(db);
    QCOMPARE(folders.size(), 1);
    QCOMPARE(folders.first().id, parent.id);
    QCOMPARE(scalar(db, u"SELECT folder_id FROM tracks WHERE id = ?"_s, {trackId}).toLongLong(),
             parent.id);
    QCOMPARE(scalar(db, u"SELECT COUNT(*) FROM play_history"_s).toInt(), 1);

    // Scanning the parent now finds the file already known (not read again, not duplicated).
    const ScanSummary parentScan = scanFolder(db, parent.id, m_music.path());
    QCOMPARE(parentScan.unchanged, 1);
    QCOMPARE(parentScan.added, 1); // rock2/z.mp3 was never scanned
    QCOMPARE(trackCount(db), 2);
}

void TestLibraryScan::removingAFolderRemovesItsTracks() {
    buildTree();
    const qint64 id = addRoot();
    QCOMPARE(scan(id).added, 3);
    const QVariant trackId = scalar(m_db.database(), u"SELECT id FROM tracks LIMIT 1"_s);
    QVERIFY(exec(m_db.database(), u"INSERT INTO play_history(track_id, played_at) VALUES(?, 1)"_s,
                 {trackId}));

    QVERIFY(removeWatchedFolder(m_db.database(), id));
    QCOMPARE(trackCount(m_db.database()), 0);
    QCOMPARE(scalar(m_db.database(), u"SELECT COUNT(*) FROM play_history"_s).toInt(), 0);
    QVERIFY(watchedFolders(m_db.database()).isEmpty());
    QVERIFY(!removeWatchedFolder(m_db.database(), id)); // unknown now
    // The files themselves are untouched.
    QVERIFY(QFileInfo::exists(path(u"a.mp3"_s)));
}

void TestLibraryScan::theScannerFillsTheLibraryInTheBackground() {
    buildTree();
    m_db.close(); // the scanner opens its own connection on the same file
    {
        LibraryScanner scanner(m_dbPath);
        QSignalSpy started(&scanner, &LibraryScanner::started);
        QSignalSpy finished(&scanner, &LibraryScanner::finished);
        QSignalSpy added(&scanner, &LibraryScanner::folderAdded);
        QSignalSpy scanned(&scanner, &LibraryScanner::folderScanned);
        QSignalSpy changed(&scanner, &LibraryScanner::libraryChanged);

        QVERIFY(!scanner.isScanning());
        scanner.addFolder(m_music.path());
        QVERIFY(scanner.isScanning()); // returns at once; the work is in the other thread
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 20000);
        QVERIFY(!scanner.isScanning());
        QCOMPARE(started.size(), 1);

        QCOMPARE(added.size(), 1);
        const auto result = qvariant_cast<AddFolderResult>(added.first().first());
        QCOMPARE(result.status, AddFolderStatus::Added);
        QCOMPARE(scanned.size(), 1);
        const auto summary = qvariant_cast<ScanSummary>(scanned.first().first());
        QVERIFY2(summary.error.isEmpty(), qPrintable(summary.error));
        QCOMPARE(summary.added, 3);
        QCOMPARE(changed.size(), 1);

        // This thread reads what the worker wrote, through its own connection.
        LibraryDatabase reader;
        QVERIFY(reader.open(m_dbPath));
        QCOMPARE(trackCount(reader.database()), 3);
    }
    QVERIFY2(m_db.open(m_dbPath), qPrintable(m_db.errorString()));
}

void TestLibraryScan::theScannerRescansIncrementally() {
    buildTree();
    m_db.close();
    {
        LibraryScanner scanner(m_dbPath);
        QSignalSpy finished(&scanner, &LibraryScanner::finished);
        QSignalSpy scanned(&scanner, &LibraryScanner::folderScanned);
        QSignalSpy changed(&scanner, &LibraryScanner::libraryChanged);

        scanner.addFolder(m_music.path());
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 20000);
        QCOMPARE(changed.size(), 1);

        // Nothing changed on disk: reported, but the library is not said to have changed.
        scanner.rescanAll();
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 2, 20000);
        QCOMPARE(scanned.size(), 2);
        const auto second = qvariant_cast<ScanSummary>(scanned.last().first());
        QCOMPARE(second.unchanged, 3);
        QCOMPARE(second.added, 0);
        QCOMPARE(changed.size(), 1);

        // A new file shows up in a rescan of that folder.
        QVERIFY(copyFixture("sine.opus", path(u"new.opus"_s)));
        LibraryDatabase reader;
        QVERIFY(reader.open(m_dbPath));
        const QList<WatchedFolder> folders = watchedFolders(reader.database());
        QCOMPARE(folders.size(), 1);
        scanner.rescanFolder(folders.first().id);
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 3, 20000);
        const auto third = qvariant_cast<ScanSummary>(scanned.last().first());
        QCOMPARE(third.added, 1);
        QCOMPARE(third.unchanged, 3);
        QCOMPARE(changed.size(), 2);

        // Several requests queue up and run in order, with one `started` / `finished` pair.
        QSignalSpy started(&scanner, &LibraryScanner::started);
        scanner.rescanAll();
        scanner.rescanAll();
        QTRY_VERIFY_WITH_TIMEOUT(!scanner.isScanning(), 20000);
        QTRY_COMPARE_WITH_TIMEOUT(scanned.size(), 5, 20000);
        QVERIFY(started.size() >= 1);
    }
    QVERIFY2(m_db.open(m_dbPath), qPrintable(m_db.errorString()));
}

void TestLibraryScan::cancelStopsTheScanButNotARemoval() {
    for (int i = 0; i < 300; ++i) {
        QVERIFY(writeFile(path(u"d%1/%2.wav"_s.arg(i % 10).arg(i)), wavBytes(50 + i)));
    }
    m_db.close();
    {
        LibraryScanner scanner(m_dbPath);
        QSignalSpy finished(&scanner, &LibraryScanner::finished);
        QSignalSpy scanned(&scanner, &LibraryScanner::folderScanned);
        QSignalSpy removed(&scanner, &LibraryScanner::folderRemoved);

        scanner.addFolder(m_music.path());
        scanner.rescanAll(); // queued behind it: dropped by the cancel below
        scanner.cancel();
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 20000);
        // The scan was stopped (or the cancel came after it ended: then it is complete) and the
        // queued request never ran.
        QVERIFY(scanned.size() <= 1);
        if (scanned.size() == 1) {
            const auto summary = qvariant_cast<ScanSummary>(scanned.first().first());
            QCOMPARE(summary.missing, 0);
            QVERIFY(summary.cancelled || summary.added == 300);
        }

        // Requests made after a cancel work normally (the first addFolder may have been dropped
        // before it ran, or stopped halfway: asking again finishes the job).
        const qsizetype before = scanned.size();
        scanner.addFolder(m_music.path());
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 2, 20000);
        QCOMPARE(scanned.size(), before + 1);
        const auto full = qvariant_cast<ScanSummary>(scanned.last().first());
        QVERIFY(!full.cancelled);
        QCOMPARE(full.seen, 300);

        // A removal is not dropped by a cancel.
        LibraryDatabase reader;
        QVERIFY(reader.open(m_dbPath));
        const QList<WatchedFolder> folders = watchedFolders(reader.database());
        QCOMPARE(folders.size(), 1);
        scanner.removeFolder(folders.first().id);
        scanner.cancel();
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 3, 20000);
        QCOMPARE(removed.size(), 1);
        QVERIFY(removed.first().at(1).toBool());
        QCOMPARE(trackCount(reader.database()), 0);
    }
    QVERIFY2(m_db.open(m_dbPath), qPrintable(m_db.errorString()));
}

void TestLibraryScan::destroyingTheScannerWhileItWorksIsSafe() {
    for (int i = 0; i < 300; ++i) {
        QVERIFY(writeFile(path(u"d%1/%2.wav"_s.arg(i % 10).arg(i)), wavBytes(50 + i)));
    }
    m_db.close();
    for (int round = 0; round < 3; ++round) {
        LibraryScanner scanner(m_dbPath);
        scanner.addFolder(m_music.path());
        scanner.rescanAll();
        if (round > 0) {
            QTest::qWait(round * 15);
        }
        // Leaving the scope destroys it: no hang, no crash, the connection is closed.
    }
    QVERIFY2(m_db.open(m_dbPath), qPrintable(m_db.errorString()));
    // Whatever was written is consistent.
    QCOMPARE(scalar(m_db.database(), u"PRAGMA integrity_check"_s).toString(), u"ok"_s);
}

void TestLibraryScan::anUnopenableDatabaseIsReported() {
    m_db.close();
    // A directory cannot be a database file.
    LibraryScanner scanner(m_root.path());
    QSignalSpy unavailable(&scanner, &LibraryScanner::unavailable);
    QSignalSpy finished(&scanner, &LibraryScanner::finished);
    scanner.addFolder(m_music.path());
    QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 20000);
    QCOMPARE(unavailable.size(), 1);
    QVERIFY(!unavailable.first().first().toString().isEmpty());
    QVERIFY2(m_db.open(m_dbPath), qPrintable(m_db.errorString()));
}

QTEST_MAIN(TestLibraryScan)
#include "test_libraryscan.moc"

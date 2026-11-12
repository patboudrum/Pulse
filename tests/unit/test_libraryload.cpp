// The load test of the library (phase 8.5): 50 000 real, tagged files scanned, listed, searched,
// played, watched and queried the way the application does it, with the time each step takes.
//
// It writes the files itself (tiny WAVs with a RIFF INFO tag block: real tags for TagLib to read,
// a few hundred bytes each), so nothing is needed on the disk beforehand; set `PULSE_LOAD_TRACKS`
// to try another size (the budgets below are for 50 000 and are scaled with it). The times are
// printed (`ctest -V`, or run the program) — they are the figures quoted in docs/PROGRESS.md.
#include "audio/AudioEngine.h"
#include "library/FolderScan.h"
#include "library/LibraryDatabase.h"
#include "library/LibraryFolders.h"
#include "library/LibraryMissing.h"
#include "library/LibraryPlays.h"
#include "library/LibraryQuery.h"
#include "library/LibraryScanner.h"
#include "ui/LibraryController.h"
#include "ui/LibraryModels.h"
#include "ui/PlayerController.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QSignalSpy>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QUrl>
#include <QtTest>

#include <cstdint>
#include <memory>

using namespace pulse::library;
using namespace pulse::ui;
using namespace Qt::StringLiterals;

namespace {

int trackTarget() {
    bool ok = false;
    const int n = qEnvironmentVariableIntValue("PULSE_LOAD_TRACKS", &ok);
    return ok && n > 0 ? n : 50000;
}

/// One RIFF INFO sub-chunk (padded to an even length).
QByteArray infoChunk(const char* id, const QString& value) {
    QByteArray data = value.toUtf8();
    data.append('\0');
    QByteArray chunk(id, 4);
    const auto size = static_cast<std::uint32_t>(data.size());
    for (int i = 0; i < 4; ++i) {
        chunk.append(static_cast<char>((size >> (8 * i)) & 0xff));
    }
    chunk.append(data);
    if (data.size() % 2 != 0) {
        chunk.append('\0');
    }
    return chunk;
}

/// A mono 8 kHz 16-bit WAV of @p samples samples of silence with title, artist, album and track
/// number in a RIFF INFO list.
QByteArray taggedWav(int samples, const QString& title, const QString& artist, const QString& album,
                     int track) {
    const auto le32 = [](QByteArray& out, std::uint32_t v) {
        for (int i = 0; i < 4; ++i) {
            out.append(static_cast<char>((v >> (8 * i)) & 0xff));
        }
    };
    const auto le16 = [](QByteArray& out, std::uint16_t v) {
        out.append(static_cast<char>(v & 0xff));
        out.append(static_cast<char>(v >> 8));
    };
    QByteArray info = "INFO";
    info += infoChunk("INAM", title);
    info += infoChunk("IART", artist);
    info += infoChunk("IPRD", album);
    info += infoChunk("ITRK", QString::number(track));
    const auto dataSize = static_cast<std::uint32_t>(samples) * 2;

    QByteArray body = "WAVEfmt ";
    le32(body, 16);
    le16(body, 1);
    le16(body, 1);
    le32(body, 8000);
    le32(body, 16000);
    le16(body, 2);
    le16(body, 16);
    body += "LIST";
    le32(body, static_cast<std::uint32_t>(info.size()));
    body += info;
    body += "data";
    le32(body, dataSize);
    body += QByteArray(static_cast<qsizetype>(dataSize), '\0');

    QByteArray bytes = "RIFF";
    le32(bytes, static_cast<std::uint32_t>(body.size()));
    return bytes + body;
}

bool writeFile(const QString& path, const QByteArray& bytes) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

/// Where track @p i of `writeLibrary` is.
QString trackPath(const QString& root, int i) {
    const int album = i / 10;
    const int artist = album / 2;
    return u"%1/Artist %2/Album %3 of %4/%5.wav"_s.arg(root)
        .arg(artist, 5, 10, QChar(u'0'))
        .arg(album % 2 + 1)
        .arg(artist)
        .arg(i % 10 + 1, 2, 10, QChar(u'0'));
}

/// A library of ten tracks per album, two albums per artist; every 100th track also sits in a
/// "copies" folder (a duplicate). Returns the number of files written.
int writeLibrary(const QString& root, int tracks) {
    int written = 0;
    for (int i = 0; i < tracks; ++i) {
        const int album = i / 10;
        const int artist = album / 2;
        const int number = i % 10 + 1;
        const QString artistName = u"Artist %1"_s.arg(artist, 5, 10, QChar(u'0'));
        const QString albumName = u"Album %1 of %2"_s.arg(album % 2 + 1).arg(artist);
        const QString title =
            u"Track %1 %2"_s.arg(i, 6, 10, QChar(u'0')).arg(i % 7 == 0 ? u"émile"_s : u"song"_s);
        const int samples = 8000 + (i % 400) * 40; // one to three seconds
        const QByteArray bytes = taggedWav(samples, title, artistName, albumName, number);
        if (!writeFile(u"%1/%2/%3/%4.wav"_s.arg(root, artistName, albumName)
                           .arg(number, 2, 10, QChar(u'0')),
                       bytes)) {
            return -1;
        }
        ++written;
        if (i % 100 == 0) {
            if (!writeFile(u"%1/copies/%2/%3.wav"_s.arg(root, artistName).arg(i), bytes)) {
                return -1;
            }
            ++written;
        }
    }
    return written;
}

QVariant scalar(QSqlDatabase db, const QString& sql, const QVariantList& args = {}) {
    QSqlQuery query(db);
    query.prepare(sql);
    for (const QVariant& arg : args) {
        query.addBindValue(arg);
    }
    return query.exec() && query.next() ? query.value(0) : QVariant();
}

QString ms(qint64 value) {
    return QString::number(value) + u" ms"_s;
}

} // namespace

class TestLibraryLoad : public QObject {
    Q_OBJECT

private slots:
    void aBigLibraryIsScannedListedSearchedAndFollowed();
};

void TestLibraryLoad::aBigLibraryIsScannedListedSearchedAndFollowed() {
    const int tracks = trackTarget();
    const double scale = std::max(1.0, tracks / 50000.0); // the budgets are for 50 000
    const auto budget = [scale](qint64 base) {
        return static_cast<qint64>(static_cast<double>(base) * scale);
    };

    QTemporaryDir music;
    QTemporaryDir data;
    QElapsedTimer clock;

    clock.start();
    const int files = writeLibrary(music.path(), tracks);
    QVERIFY(files >= tracks);
    qInfo().noquote() << "files written:" << files << "in" << ms(clock.elapsed());

    pulse::audio::EngineOptions options;
    options.useNullBackend = true;
    PlayerController player(std::make_unique<pulse::audio::AudioEngine>(options));
    const QString dbPath = data.filePath(u"library.db"_s);
    LibraryController lib(player, dbPath);
    QVERIFY(lib.available());
    lib.watcher()->setTiming(300, 3000);

    // --- the first scan: every file read ---------------------------------------------------------
    QSignalSpy idle(lib.scanner(), &LibraryScanner::finished);
    clock.start();
    lib.addFolder(QUrl::fromLocalFile(music.path()));
    QTRY_VERIFY_WITH_TIMEOUT(idle.count() >= 1, 600000);
    const qint64 firstScan = clock.elapsed();
    QCOMPARE(lib.tracks()->count(), files);
    qInfo().noquote() << "first scan of" << files << "files:" << ms(firstScan);

    // --- the second scan: nothing changed, nothing is read
    // ----------------------------------------
    clock.start();
    lib.rescanAll();
    QTRY_VERIFY_WITH_TIMEOUT(idle.count() >= 2, 600000);
    const qint64 secondScan = clock.elapsed();
    qInfo().noquote() << "scan with nothing changed:" << ms(secondScan);
    QVERIFY2(secondScan < firstScan, "an incremental scan must beat a full one");
    QTRY_VERIFY_WITH_TIMEOUT(lib.watcher()->watchedCount() > 0, 10000);
    qInfo().noquote() << "directories watched:" << lib.watcher()->watchedCount()
                      << (lib.watcher()->limited() ? "(LIMITED)" : "");
    QVERIFY(!lib.watcher()->limited());

    // --- what the UI thread does
    // ------------------------------------------------------------------
    LibraryDatabase read;
    QVERIFY(read.open(dbPath));
    QSqlDatabase db = read.database();
    LibraryFilter filter;
    const auto timed = [&](const char* what, qint64 limitMs, auto&& work) {
        QElapsedTimer t;
        t.start();
        work();
        const qint64 took = t.elapsed();
        qInfo().noquote() << QString::fromLatin1(what).leftJustified(46, u'.') << ms(took);
        QVERIFY2(took <= limitMs, qPrintable(QStringLiteral("%1 took %2 ms (budget %3 ms)")
                                                 .arg(QString::fromLatin1(what))
                                                 .arg(took)
                                                 .arg(limitMs)));
    };
    timed("folders and view counts (with duplicates)", budget(600), [&] {
        QVERIFY(!queryFolders(db).isEmpty());
        const ViewCounts counts = queryViewCounts(db);
        QVERIFY(counts.duplicates >= (tracks / 100) * 2);
    });
    timed("view counts without duplicates (after a play)", budget(100),
          [&] { (void)queryViewCounts(db, false); });
    timed("artists", budget(600), [&] { QVERIFY(queryArtists(db, filter).size() >= tracks / 20); });
    timed("albums", budget(900), [&] { QVERIFY(queryAlbums(db, filter).size() >= tracks / 10); });
    timed("the whole track table (sorted)", budget(2500),
          [&] { QCOMPARE(queryTracks(db, filter).size(), files); });
    filter.search = u"track 0000"_s;
    timed("search, a few words (tracks)", budget(400),
          [&] { QVERIFY(!queryTracks(db, filter).isEmpty()); });
    filter.search = u"t"_s;
    timed("search, one letter, everything matches (tracks)", budget(2500),
          [&] { QVERIFY(queryTracks(db, filter).size() >= tracks); });
    filter.search = u"emile"_s;
    timed("search, a word that 1 track in 7 has (tracks)", budget(1500),
          [&] { QVERIFY(queryTracks(db, filter).size() >= tracks / 8); });
    filter.search.clear();
    for (const LibraryView view :
         {LibraryView::RecentlyAdded, LibraryView::NeverPlayed, LibraryView::Duplicates}) {
        filter.view = view;
        timed(view == LibraryView::RecentlyAdded
                  ? "view: recently added"
                  : (view == LibraryView::NeverPlayed ? "view: never played" : "view: duplicates"),
              budget(2500), [&] { QVERIFY(!queryTracks(db, filter).isEmpty()); });
    }
    filter.view = LibraryView::None;

    // --- through the controller: the lists and models, as a click does
    // ----------------------------
    timed("controller: choose a source (3 lists + table)", budget(3500),
          [&] { lib.selectSource(0); });
    timed("controller: choose the Duplicates view", budget(3500), [&] {
        const int row =
            lib.sources()->find([](const LibraryEntry& e) { return e.key == u"duplicates"_s; });
        QVERIFY(row >= 0);
        lib.selectSource(row);
        QVERIFY(lib.tracks()->count() >= (tracks / 100) * 2);
    });
    lib.selectSource(0);
    QSignalSpy applied(&lib, &LibraryController::searchChanged);
    clock.start();
    lib.setSearchText(u"track 0000"_s);
    QTRY_COMPARE_WITH_TIMEOUT(applied.count(), 1, 10000);
    qInfo().noquote() << QStringLiteral(
                             "controller: search typed → applied (150 ms wait included):")
                             .leftJustified(46, u'.')
                      << ms(clock.elapsed());
    lib.setSearchText(QString());
    QTRY_COMPARE_WITH_TIMEOUT(lib.tracks()->count(), files, 10000);

    // --- a play is written while the library is this big
    // ------------------------------------------
    const QString somePath = lib.tracks()->pathsOf({tracks / 2}).value(0);
    QVERIFY(!somePath.isEmpty());
    timed("recording one play", budget(100), [&] { QVERIFY(lib.recordPlay(somePath)); });

    // --- following the folder: a file added, a file removed
    // ---------------------------------------
    clock.start();
    QVERIFY(writeFile(music.filePath(u"new/added.wav"_s),
                      taggedWav(8000, u"Added later"_s, u"Newcomer"_s, u"New"_s, 1)));
    QTRY_COMPARE_WITH_TIMEOUT(lib.tracks()->count(), files + 1, 60000);
    qInfo().noquote() << QStringLiteral(
                             "watcher: a file added → listed (300 ms quiet time included):")
                             .leftJustified(46, u'.')
                      << ms(clock.elapsed());

    // A file that goes (one that has no twin: a deleted copy would be folded into the surviving
    // one, see ADR-0039) is listed as missing, and forgetting it is quick too.
    clock.start();
    QVERIFY(QFile::remove(trackPath(music.path(), 3)));
    QTRY_COMPARE_WITH_TIMEOUT(lib.tracks()->count(), files, 60000);
    qInfo().noquote()
        << QStringLiteral("watcher: a file removed → gone from the list:").leftJustified(46, u'.')
        << ms(clock.elapsed());
    const auto missingEntry = [&lib] {
        return lib.sources()->find([](const LibraryEntry& e) { return e.key == u"missing"_s; });
    };
    QTRY_VERIFY_WITH_TIMEOUT(missingEntry() >= 0, 10000);
    lib.selectSource(missingEntry());
    QCOMPARE(lib.tracks()->count(), 1);
    QSignalSpy forgotten(&lib, &LibraryController::missingForgotten);
    lib.forgetSelected();
    QTRY_COMPARE_WITH_TIMEOUT(forgotten.count(), 1, 10000);
    QTRY_VERIFY_WITH_TIMEOUT(missingEntry() < 0, 10000);
    QCOMPARE(lib.sourceRow(), 0);

    // --- moved files keep their history, with many files missing
    // ---------------------------------- 500 files moved at once (none of them has a twin): 500
    // rows go missing, 500 new ones appear, and each pair has to be found again. Five of them were
    // played before the move.
    const QString moved = music.filePath(u"moved"_s);
    QVERIFY(QDir().mkpath(moved));
    QList<int> movedIds;
    for (int i = 1; i < tracks && movedIds.size() < 500; i += 97) {
        if (i % 100 != 0) {
            movedIds.append(i);
        }
    }
    for (int k = 0; k < 5; ++k) {
        QVERIFY(lib.recordPlay(QDir::cleanPath(trackPath(music.path(), movedIds.at(k)))));
    }
    clock.start();
    for (const int i : std::as_const(movedIds)) {
        QVERIFY(QFile::rename(trackPath(music.path(), i), u"%1/m%2.wav"_s.arg(moved).arg(i)));
    }
    // The watcher sees the moves, scans, and the scan joins the pairs: nothing is left missing.
    const QString movedPrefix = QDir::cleanPath(moved) + u"/%"_s;
    QTRY_VERIFY_WITH_TIMEOUT(
        scalar(db, u"SELECT COUNT(*) FROM tracks WHERE path LIKE ? AND missing = 0"_s,
               {movedPrefix})
                    .toInt() == movedIds.size() &&
            scalar(db, u"SELECT COUNT(*) FROM tracks WHERE missing = 1"_s).toInt() == 0 &&
            !lib.scanning(),
        120000);
    qInfo().noquote() << QStringLiteral("watcher: %1 files moved → rows joined again:")
                             .arg(movedIds.size())
                             .leftJustified(46, u'.')
                      << ms(clock.elapsed());
    QTRY_COMPARE_WITH_TIMEOUT(lib.tracks()->count(), files, 10000);
    QTRY_VERIFY_WITH_TIMEOUT(missingEntry() < 0, 10000);
    for (int k = 0; k < 5; ++k) {
        const QString now = QDir::cleanPath(u"%1/m%2.wav"_s.arg(moved).arg(movedIds.at(k)));
        QCOMPARE(scalar(db, u"SELECT play_count FROM tracks WHERE path = ?"_s, {now}).toInt(), 1);
    }
    QCOMPARE(scalar(db, u"SELECT COUNT(*) FROM tracks WHERE missing = 1"_s).toInt(), 0);
}

QTEST_MAIN(TestLibraryLoad)
#include "test_libraryload.moc"

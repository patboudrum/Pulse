#include "library/LibraryDatabase.h"
#include "library/LibraryQuery.h"

#include <QElapsedTimer>
#include <QLocale>
#include <QSqlError>
#include <QSqlQuery>
#include <QtTest>

// The test data is written as designated initializers that name only what matters to a case.
#if defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif

using namespace pulse::library;
using namespace Qt::StringLiterals;

namespace {

struct Seed {
    qint64 folder = 1;
    QString path;
    QString title;
    QString artist;
    QString album;
    QString albumArtist;
    int trackNo = 0;
    int discNo = 0;
    int year = 0;
    qint64 durationMs = 180000;
    bool missing = false;
};

class TestLibraryQuery : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates)); }
    void init() {
        QVERIFY(m_db.open(LibraryDatabase::memoryPath()));
        run(u"INSERT INTO folders(id, path, added_at) VALUES (1, '/music/a', 1), (2, '/music/b', "
            u"2), "
            "(3, '/music/empty', 3)"_s);
        m_next = 0;
    }
    void cleanup() { m_db.close(); }

    void foldersAreListedWithTheirTrackCounts();
    void artistsFollowTheAlbumArtistAndMergeCaseVariants();
    void artistsAreSortedForTheUserNotByByteValue();
    void albumsOfTwoArtistsWithTheSameNameStayApart();
    void albumsCanBeNarrowedByArtistAndFolder();
    void tracksComeInRecordCollectionOrder();
    void tracksAreFilteredByFolderArtistAndAlbum();
    void anUntaggedTrackIsShownByItsFileName();
    void missingTracksAreNeverListed();
    void anEmptyLibraryAnswersWithEmptyLists();
    void aBigLibraryIsQueriedInReasonableTime();

private:
    void run(const QString& sql) {
        QSqlQuery query(m_db.database());
        QVERIFY2(query.exec(sql), qPrintable(query.lastError().text()));
    }
    void add(Seed t) {
        if (t.path.isEmpty()) {
            t.path = u"/music/f%1.mp3"_s.arg(m_next);
        }
        ++m_next;
        QSqlQuery query(m_db.database());
        query.prepare(
            u"INSERT INTO tracks(folder_id, path, size_bytes, mtime_ms, title, artist, album, "
            "album_artist, track_no, disc_no, year, duration_ms, added_at, missing) "
            "VALUES (?, ?, 1, 1, ?, ?, ?, ?, ?, ?, ?, ?, 1, ?)"_s);
        query.addBindValue(t.folder);
        query.addBindValue(t.path);
        query.addBindValue(text(t.title));
        query.addBindValue(text(t.artist));
        query.addBindValue(text(t.album));
        query.addBindValue(text(t.albumArtist));
        query.addBindValue(t.trackNo);
        query.addBindValue(t.discNo);
        query.addBindValue(t.year);
        query.addBindValue(t.durationMs);
        query.addBindValue(t.missing ? 1 : 0);
        QVERIFY2(query.exec(), qPrintable(query.lastError().text()));
    }
    // A null QString would be bound as SQL NULL, which the NOT NULL tag columns refuse (ADR-0035).
    static QString text(const QString& s) { return s.isNull() ? QString(u""_s) : s; }
    static QStringList titles(const QList<TrackRow>& rows) {
        QStringList out;
        for (const auto& row : rows) {
            out.append(row.title);
        }
        return out;
    }

    LibraryDatabase m_db;
    int m_next = 0;
};

void TestLibraryQuery::foldersAreListedWithTheirTrackCounts() {
    add({.folder = 1, .title = u"a"_s});
    add({.folder = 1, .title = u"b"_s});
    add({.folder = 1, .title = u"gone"_s, .missing = true});
    add({.folder = 2, .title = u"c"_s});
    const QList<FolderRow> folders = queryFolders(m_db.database());
    QCOMPARE(folders.size(), 3);
    QCOMPARE(folders[0].path, u"/music/a"_s);
    QCOMPARE(folders[0].tracks, 2); // the missing one is not counted
    QCOMPARE(folders[1].tracks, 1);
    QCOMPARE(folders[2].tracks, 0); // a folder with nothing in it is still listed
    QCOMPARE(folders[2].lastScanAt, qint64(0));
}

void TestLibraryQuery::artistsFollowTheAlbumArtistAndMergeCaseVariants() {
    // A compilation: the performers differ, the album artist is one.
    add({.title = u"1"_s, .artist = u"Alice"_s, .album = u"Mix"_s, .albumArtist = u"Various"_s});
    add({.title = u"2"_s, .artist = u"Bob"_s, .album = u"Mix"_s, .albumArtist = u"Various"_s});
    // No album artist: the track's artist.
    add({.title = u"3"_s, .artist = u"AC/DC"_s, .album = u"Back in Black"_s});
    add({.title = u"4"_s, .artist = u"ac/dc"_s, .album = u"Highway to Hell"_s});
    add({.title = u"5"_s, .album = u"Orphans"_s}); // no artist at all
    const QList<ArtistRow> artists = queryArtists(m_db.database(), {});
    QStringList names;
    for (const auto& a : artists) {
        names.append(a.name);
    }
    QCOMPARE(artists.size(), 3); // Various, AC/DC, and "no artist"
    QVERIFY(names.contains(u"Various"_s));
    QVERIFY(!names.contains(u"Alice"_s));
    QCOMPARE(names.last(), QString()); // "no artist" comes last
    const auto acdc = std::find_if(artists.begin(), artists.end(), [](const ArtistRow& a) {
        return a.name.toLower() == u"ac/dc"_s;
    });
    QVERIFY(acdc != artists.end());
    QCOMPARE(acdc->tracks, 2); // "AC/DC" and "ac/dc" are one artist
    QCOMPARE(acdc->albums, 2);
    const auto various = std::find_if(artists.begin(), artists.end(),
                                      [](const ArtistRow& a) { return a.name == u"Various"_s; });
    QCOMPARE(various->tracks, 2);
    QCOMPARE(various->albums, 1);
}

void TestLibraryQuery::artistsAreSortedForTheUserNotByByteValue() {
    for (const QString& name : {u"Zoé"_s, u"Émile"_s, u"Eric"_s, u"adele"_s, u"Bob"_s}) {
        add({.title = name, .artist = name, .album = u"x"_s});
    }
    QStringList names;
    for (const auto& a : queryArtists(m_db.database(), {})) {
        names.append(a.name);
    }
    // Case does not matter and É sorts with the E's (a byte-wise sort would put it after Zoé).
    QCOMPARE(names, (QStringList{u"adele"_s, u"Bob"_s, u"Émile"_s, u"Eric"_s, u"Zoé"_s}));
}

void TestLibraryQuery::albumsOfTwoArtistsWithTheSameNameStayApart() {
    add({.title = u"1"_s, .artist = u"Abba"_s, .album = u"Greatest Hits"_s, .year = 1992});
    add({.title = u"2"_s, .artist = u"Abba"_s, .album = u"Greatest Hits"_s, .year = 1993});
    add({.title = u"3"_s, .artist = u"Queen"_s, .album = u"Greatest Hits"_s, .year = 1981});
    add({.title = u"4"_s, .artist = u"Queen"_s, .album = u"Jazz"_s, .year = 1978});
    add({.title = u"5"_s, .artist = u"Queen"_s}); // no album
    const QList<AlbumRow> albums = queryAlbums(m_db.database(), {});
    QCOMPARE(albums.size(), 4);
    QCOMPARE(albums[0].album, u"Greatest Hits"_s);
    QCOMPARE(albums[0].artist, u"Abba"_s); // same name: by artist
    QCOMPARE(albums[0].tracks, 2);
    QCOMPARE(albums[0].year, 1993); // the latest year the tags give
    QCOMPARE(albums[1].artist, u"Queen"_s);
    QCOMPARE(albums[2].album, u"Jazz"_s);
    QCOMPARE(albums[3].album, QString()); // "no album" last
}

void TestLibraryQuery::albumsCanBeNarrowedByArtistAndFolder() {
    add({.folder = 1, .title = u"1"_s, .artist = u"Queen"_s, .album = u"Jazz"_s});
    add({.folder = 2, .title = u"2"_s, .artist = u"Queen"_s, .album = u"Sheer Heart Attack"_s});
    add({.folder = 2, .title = u"3"_s, .artist = u"Abba"_s, .album = u"Arrival"_s});

    LibraryFilter queen;
    queen.anyArtist = false;
    queen.artist = u"QUEEN"_s; // the match ignores case
    QCOMPARE(queryAlbums(m_db.database(), queen).size(), 2);

    queen.folderId = 2;
    const QList<AlbumRow> inFolder = queryAlbums(m_db.database(), queen);
    QCOMPARE(inFolder.size(), 1);
    QCOMPARE(inFolder[0].album, u"Sheer Heart Attack"_s);

    // The artists list ignores the artist choice (it is there to make it) but honours the folder.
    LibraryFilter folderOnly;
    folderOnly.folderId = 1;
    folderOnly.anyArtist = false;
    folderOnly.artist = u"Abba"_s;
    QCOMPARE(queryArtists(m_db.database(), folderOnly).size(), 1);
}

void TestLibraryQuery::tracksComeInRecordCollectionOrder() {
    add({.title = u"B-side"_s, .artist = u"Zed"_s, .album = u"First"_s, .trackNo = 2});
    add({.title = u"Opener"_s, .artist = u"Zed"_s, .album = u"First"_s, .trackNo = 1});
    add({.title = u"Disc two"_s,
         .artist = u"Zed"_s,
         .album = u"First"_s,
         .trackNo = 1,
         .discNo = 2});
    add({.title = u"Disc one"_s,
         .artist = u"Zed"_s,
         .album = u"First"_s,
         .trackNo = 9,
         .discNo = 1});
    add({.title = u"Other album"_s, .artist = u"Zed"_s, .album = u"Alpha"_s, .trackNo = 1});
    add({.title = u"Earlier artist"_s, .artist = u"Abe"_s, .album = u"Zzz"_s, .trackNo = 1});
    add({.title = u"Nobody"_s}); // no artist: last
    // Same track number (or none): by title, numbers read as numbers.
    add({.title = u"Track 10"_s, .artist = u"Zed"_s, .album = u"Untracked"_s});
    add({.title = u"Track 2"_s, .artist = u"Zed"_s, .album = u"Untracked"_s});

    QCOMPARE(titles(queryTracks(m_db.database(), {})),
             (QStringList{u"Earlier artist"_s, u"Other album"_s, u"Opener"_s, u"B-side"_s,
                          u"Disc one"_s, u"Disc two"_s, u"Track 2"_s, u"Track 10"_s, u"Nobody"_s}));
}

void TestLibraryQuery::tracksAreFilteredByFolderArtistAndAlbum() {
    add({.folder = 1, .title = u"q-jazz"_s, .artist = u"Queen"_s, .album = u"Jazz"_s});
    add({.folder = 2, .title = u"q-news"_s, .artist = u"Queen"_s, .album = u"News"_s});
    add({.folder = 2, .title = u"a-hits1"_s, .artist = u"Abba"_s, .album = u"Hits"_s});
    add({.folder = 2,
         .title = u"a-hits2"_s,
         .artist = u"Queen"_s,
         .album = u"Hits"_s,
         .albumArtist = u"Abba"_s});
    add({.folder = 2, .title = u"anon"_s});

    LibraryFilter f;
    f.folderId = 2;
    QCOMPARE(queryTracks(m_db.database(), f).size(), 4);

    f = {};
    f.anyArtist = false;
    f.artist = u"queen"_s;
    QCOMPARE(titles(queryTracks(m_db.database(), f)), (QStringList{u"q-jazz"_s, u"q-news"_s}));

    // The artist is the *grouping* artist: a track by Queen on an Abba album is Abba's.
    f.artist = u"Abba"_s;
    QCOMPARE(queryTracks(m_db.database(), f).size(), 2);

    f.anyAlbum = false;
    f.album = u"HITS"_s;
    QCOMPARE(queryTracks(m_db.database(), f).size(), 2);

    // "No artist" is a choice of its own (the empty name), not "any".
    f = {};
    f.anyArtist = false;
    f.artist = QString(); // a null string must not become SQL NULL
    QCOMPARE(titles(queryTracks(m_db.database(), f)), (QStringList{u"anon"_s}));

    f = {};
    f.anyAlbum = false;
    f.album = QString();
    QCOMPARE(titles(queryTracks(m_db.database(), f)), (QStringList{u"anon"_s}));
}

void TestLibraryQuery::anUntaggedTrackIsShownByItsFileName() {
    add({.path = u"/music/Some Song.flac"_s});
    const QList<TrackRow> tracks = queryTracks(m_db.database(), {});
    QCOMPARE(tracks.size(), 1);
    QCOMPARE(tracks[0].title, u"Some Song"_s);
    QCOMPARE(tracks[0].path, u"/music/Some Song.flac"_s);
    QCOMPARE(tracks[0].durationMs, qint64(180000));
}

void TestLibraryQuery::missingTracksAreNeverListed() {
    add({.title = u"here"_s, .artist = u"A"_s, .album = u"X"_s});
    add({.title = u"gone"_s, .artist = u"Ghost"_s, .album = u"Y"_s, .missing = true});
    QCOMPARE(titles(queryTracks(m_db.database(), {})), (QStringList{u"here"_s}));
    QCOMPARE(queryArtists(m_db.database(), {}).size(), 1);
    QCOMPARE(queryAlbums(m_db.database(), {}).size(), 1);
}

void TestLibraryQuery::anEmptyLibraryAnswersWithEmptyLists() {
    QVERIFY(queryTracks(m_db.database(), {}).isEmpty());
    QVERIFY(queryArtists(m_db.database(), {}).isEmpty());
    QVERIFY(queryAlbums(m_db.database(), {}).isEmpty());
    QCOMPARE(queryFolders(m_db.database()).size(), 3);
}

void TestLibraryQuery::aBigLibraryIsQueriedInReasonableTime() {
    // 20 000 tracks, 400 artists, 2 000 (artist, album) pairs: the lists must not take seconds (the
    // real load test, 50 000 tracks on a file database, is phase 8.5).
    QVERIFY(m_db.database().transaction());
    for (int i = 0; i < 20000; ++i) {
        add({.title = u"Track %1"_s.arg(i),
             .artist = u"Artist %1"_s.arg(i % 400),
             .album = u"Album %1"_s.arg(i % 1000),
             .trackNo = i % 20 + 1});
    }
    QVERIFY(m_db.database().commit());

    QElapsedTimer timer;
    timer.start();
    const auto tracks = queryTracks(m_db.database(), {});
    const qint64 tracksMs = timer.elapsed();
    timer.restart();
    const auto artists = queryArtists(m_db.database(), {});
    const auto albums = queryAlbums(m_db.database(), {});
    const qint64 listsMs = timer.elapsed();
    qInfo() << "20000 tracks: tracks" << tracksMs << "ms, artists + albums" << listsMs << "ms";
    QCOMPARE(tracks.size(), 20000);
    QCOMPARE(artists.size(), 400);
    QCOMPARE(albums.size(), 2000); // lcm(400, 1000) distinct pairs
    QVERIFY2(tracksMs < 5000, "queryTracks is far too slow");
    QVERIFY2(listsMs < 2000, "the artist / album lists are far too slow");
}

} // namespace

QTEST_GUILESS_MAIN(TestLibraryQuery)
#include "test_libraryquery.moc"

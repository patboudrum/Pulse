#include "library/LibraryDatabase.h"
#include "library/LibraryPlays.h"
#include "library/LibraryQuery.h"
#include "library/LibrarySchema.h"

#include <QElapsedTimer>
#include <QLocale>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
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
    QString genre;
    qint64 addedAt = 1;
    int playCount = 0;
    qint64 lastPlayedAt = 0; ///< 0 = never (stored as NULL)
    bool missing = false;
};

class TestLibrarySearch : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates)); }
    void init() {
        QVERIFY(m_db.open(LibraryDatabase::memoryPath()));
        run(u"INSERT INTO folders(id, path, added_at) VALUES (1, '/music/a', 1), (2, '/music/b', 2)"_s);
        m_next = 0;
    }
    void cleanup() { m_db.close(); }

    // --- the search expression
    void searchWordsBecomeQuotedPrefixTerms();
    void nothingTheUserTypesIsTakenForSearchSyntax();
    // --- the full-text index
    void aLibraryFromBeforeTheSearchIsIndexedByTheUpgrade();
    void searchIgnoresCaseAndAccents();
    void everyWordMustMatchAsTheStartOfAWord();
    void wordsMayBeInDifferentFields();
    void theIndexFollowsEditsAndDeletions();
    void removingAFolderRemovesItsTracksFromTheIndex();
    void anUntitledTrackIsFoundByItsFileOnly();
    void playsDoNotTouchTheIndex();
    void searchNarrowsTheThreeListsAndRespectsTheFolder();
    void aSearchWithoutWordsListsEverything();
    // --- the smart views
    void recentlyAddedIsTheNewestFirstAndCapped();
    void mostPlayedListsOnlyPlayedTracksMostFirst();
    void neverPlayedIsTheComplementOfPlayed();
    void historyIsTheLastPlayedFirst();
    void aViewKeepsTheCollectionOrderToBreakTies();
    void viewsCombineWithFolderSearchAndArtist();
    void theViewCountsMatchTheViews();
    void missingTracksAreInNoView();
    // --- counting plays
    void aPlayIsRecordedInTheCounterTheDateAndTheHistory();
    void aFileOutsideTheLibraryIsNotRecorded();
    void libraryPathsAreCleanedAndUrlsDecoded();
    void aTrackCountsWhenHalfIsListenedToAtMostFourMinutes();
    void onlyTimeSpentPlayingCounts();
    void aTrackCountsOnceUntilItIsLoadedAgain();
    // --- speed
    void searchingABigLibraryIsFast();

private:
    void run(const QString& sql) {
        QSqlQuery query(m_db.database());
        QVERIFY2(query.exec(sql), qPrintable(query.lastError().text()));
    }
    qint64 add(const Seed& t) { return addTo(m_db.database(), t); }
    qint64 addTo(QSqlDatabase db, Seed t) {
        if (t.path.isEmpty()) {
            t.path = u"/music/f%1.mp3"_s.arg(m_next);
        }
        ++m_next;
        QSqlQuery query(db);
        query.prepare(
            u"INSERT INTO tracks(folder_id, path, size_bytes, mtime_ms, title, artist, album, "
            "album_artist, genre, duration_ms, added_at, play_count, last_played_at, missing) "
            "VALUES (?, ?, 1, 1, ?, ?, ?, ?, ?, 180000, ?, ?, ?, ?)"_s);
        query.addBindValue(t.folder);
        query.addBindValue(t.path);
        query.addBindValue(text(t.title));
        query.addBindValue(text(t.artist));
        query.addBindValue(text(t.album));
        query.addBindValue(text(t.albumArtist));
        query.addBindValue(text(t.genre));
        query.addBindValue(t.addedAt);
        query.addBindValue(t.playCount);
        query.addBindValue(t.lastPlayedAt == 0 ? QVariant(QMetaType::fromType<qint64>())
                                               : QVariant(t.lastPlayedAt));
        query.addBindValue(t.missing ? 1 : 0);
        if (!query.exec()) {
            qWarning() << query.lastError().text();
            return 0;
        }
        return query.lastInsertId().toLongLong();
    }
    // A null QString would be bound as SQL NULL, which the NOT NULL tag columns refuse (ADR-0035).
    static QString text(const QString& s) { return s.isNull() ? QString(u""_s) : s; }

    QStringList found(const LibraryFilter& filter) {
        QStringList out;
        for (const TrackRow& row : queryTracks(m_db.database(), filter)) {
            out.append(row.title);
        }
        return out;
    }
    QStringList found(const QString& search) {
        LibraryFilter filter;
        filter.search = search;
        return found(filter);
    }
    QStringList foundIn(LibraryView view) {
        LibraryFilter filter;
        filter.view = view;
        return found(filter);
    }
    QVariant scalar(const QString& sql) {
        QSqlQuery query(m_db.database());
        return query.exec(sql) && query.next() ? query.value(0) : QVariant();
    }

    LibraryDatabase m_db;
    int m_next = 0;
    static inline int s_warnings = 0;
};

// --- the search expression
// ------------------------------------------------------------------------

void TestLibrarySearch::searchWordsBecomeQuotedPrefixTerms() {
    QCOMPARE(searchExpression(u"queen"_s), u"\"queen\"*"_s);
    QCOMPARE(searchExpression(u"  Queen   Bohemian "_s), u"\"Queen\"* \"Bohemian\"*"_s);
    QCOMPARE(searchExpression(u"AC/DC"_s), u"\"AC\"* \"DC\"*"_s); // punctuation separates
    QCOMPARE(searchExpression(u"Mötley Crüe"_s), u"\"Mötley\"* \"Crüe\"*"_s);
    QCOMPARE(searchExpression(u"1984"_s), u"\"1984\"*"_s);
    // A decomposed accent (e + U+0301) is one letter, as in the tags of files made on a Mac.
    QCOMPARE(searchExpression(u"Émile"_s), u"\"Émile\"*"_s);
    QVERIFY(hasSearchTerms(u"a"_s));
}

void TestLibrarySearch::nothingTheUserTypesIsTakenForSearchSyntax() {
    for (const QString& text : {u""_s, u"   "_s, u"\"\""_s, u"* - + ( ) :"_s, u"^ ~ ."_s}) {
        QVERIFY2(searchExpression(text).isEmpty(), qPrintable(text));
        QVERIFY(!hasSearchTerms(text));
    }
    // FTS5 operators and column filters are just words (quoted) or separators.
    QCOMPARE(searchExpression(u"title:queen"_s), u"\"title\"* \"queen\"*"_s);
    QCOMPARE(searchExpression(u"a OR b"_s), u"\"a\"* \"OR\"* \"b\"*"_s);
    QCOMPARE(searchExpression(u"NEAR(a b)"_s), u"\"NEAR\"* \"a\"* \"b\"*"_s);
    QCOMPARE(searchExpression(u"\"unbalanced"_s), u"\"unbalanced\"*"_s);
    // …and they run: none of these may make the query fail.
    add({.title = u"Queen"_s});
    // (A query that SQLite refuses is reported with `qWarning`: count them.)
    s_warnings = 0;
    const QtMessageHandler previous =
        qInstallMessageHandler([](QtMsgType type, const QMessageLogContext&, const QString&) {
            s_warnings += type == QtWarningMsg ? 1 : 0;
        });
    for (const QString& text :
         {u"title:queen"_s, u"a OR b"_s, u"NEAR(a b)"_s, u"\"unbalanced"_s, u"queen*"_s,
          u"-queen"_s, u"queen AND"_s, u"{queen}"_s, u"col:\"x"_s, u"a^b"_s}) {
        LibraryFilter filter;
        filter.search = text;
        const auto rows = queryTracks(m_db.database(), filter);
        Q_UNUSED(rows)
    }
    qInstallMessageHandler(previous);
    QCOMPARE(s_warnings, 0);
    QCOMPARE(found(u"-queen"_s), QStringList{u"Queen"_s});
}

// --- the full-text index ----------------------------------------------------------------------

void TestLibrarySearch::aLibraryFromBeforeTheSearchIsIndexedByTheUpgrade() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(u"library.db"_s);
    {
        // A database as 8.3 left it: schema 1 only, no index.
        LibraryDatabase old;
        QVERIFY2(old.open(path, libraryMigrations().mid(0, 1)), qPrintable(old.errorString()));
        QCOMPARE(old.schemaVersion(), 1);
        QSqlQuery query(old.database());
        QVERIFY(query.exec(u"INSERT INTO folders(id, path, added_at) VALUES (1, '/m', 1)"_s));
        QVERIFY(query.exec(
            u"INSERT INTO tracks(folder_id, path, size_bytes, mtime_ms, title, artist, added_at) "
            "VALUES (1, '/m/a.mp3', 1, 1, 'Bohemian Rhapsody', 'Queen', 1), "
            "(1, '/m/b.mp3', 1, 1, '', 'Nobody', 1)"_s));
    }
    LibraryDatabase library;
    QVERIFY2(library.open(path), qPrintable(library.errorString()));
    QCOMPARE(library.schemaVersion(), latestSchemaVersion());
    LibraryFilter filter;
    filter.search = u"rhapsody"_s;
    QCOMPARE(queryTracks(library.database(), filter).size(), 1);
    filter.search = u"nobody"_s; // the untitled one, by its artist
    QCOMPARE(queryTracks(library.database(), filter).size(), 1);
}

void TestLibrarySearch::searchIgnoresCaseAndAccents() {
    add({.title = u"Émile"_s});
    add({.title = u"Zoé"_s});
    add({.title = u"Ça ira"_s});
    add({.title = u"Naïve"_s});
    QCOMPARE(found(u"emile"_s), QStringList{u"Émile"_s});
    QCOMPARE(found(u"EMILE"_s), QStringList{u"Émile"_s});
    QCOMPARE(found(u"Émile"_s), QStringList{u"Émile"_s}); // accented query, accented tag
    QCOMPARE(found(u"zoe"_s), QStringList{u"Zoé"_s});
    QCOMPARE(found(u"ZOÉ"_s), QStringList{u"Zoé"_s});
    QCOMPARE(found(u"ca ira"_s), QStringList{u"Ça ira"_s});
    QCOMPARE(found(u"naive"_s), QStringList{u"Naïve"_s});
    QCOMPARE(found(u"naïve"_s), QStringList{u"Naïve"_s});
    // A tag written in decomposed form (e + combining accent) is found the same way.
    add({.title = u"Réve"_s});
    QCOMPARE(found(u"reve"_s), QStringList{u"Réve"_s});
    QCOMPARE(found(u"réve"_s), QStringList{u"Réve"_s});
}

void TestLibrarySearch::everyWordMustMatchAsTheStartOfAWord() {
    add({.title = u"Bohemian Rhapsody"_s, .artist = u"Queen"_s});
    add({.title = u"Radio Ga Ga"_s, .artist = u"Queen"_s});
    add({.title = u"Rhapsody in Blue"_s, .artist = u"Gershwin"_s});
    QCOMPARE(found(u"que"_s).size(), 2); // a prefix
    QCOMPARE(found(u"queen bohe"_s), QStringList{u"Bohemian Rhapsody"_s});
    QCOMPARE(found(u"rhap"_s).size(), 2);
    QCOMPARE(found(u"rhap queen"_s), QStringList{u"Bohemian Rhapsody"_s});
    QCOMPARE(found(u"hemian"_s), QStringList{}); // the middle of a word is not the start of one
    QCOMPARE(found(u"queen zzz"_s), QStringList{});
}

void TestLibrarySearch::wordsMayBeInDifferentFields() {
    add({.title = u"Intro"_s,
         .artist = u"Alice"_s,
         .album = u"Wonderland"_s,
         .albumArtist = u"Various"_s,
         .genre = u"Ambient"_s});
    add({.title = u"Other"_s, .artist = u"Bob"_s});
    QCOMPARE(found(u"alice wonder"_s), QStringList{u"Intro"_s});  // artist + album
    QCOMPARE(found(u"various"_s), QStringList{u"Intro"_s});       // the album artist
    QCOMPARE(found(u"ambient intro"_s), QStringList{u"Intro"_s}); // the genre + the title
    QCOMPARE(found(u"bob alice"_s), QStringList{});
}

void TestLibrarySearch::theIndexFollowsEditsAndDeletions() {
    const qint64 id = add({.title = u"Old Name"_s, .artist = u"Someone"_s});
    QCOMPARE(found(u"old"_s), QStringList{u"Old Name"_s});
    // The scanner re-tags a file with an upsert.
    run(u"UPDATE tracks SET title = 'New Name', artist = 'Another' WHERE id = %1"_s.arg(id));
    QCOMPARE(found(u"old"_s), QStringList{});
    QCOMPARE(found(u"someone"_s), QStringList{});
    QCOMPARE(found(u"new another"_s), QStringList{u"New Name"_s});
    run(u"DELETE FROM tracks WHERE id = %1"_s.arg(id));
    QCOMPARE(found(u"new"_s), QStringList{});
    QCOMPARE(scalar(u"SELECT COUNT(*) FROM tracks_fts WHERE tracks_fts MATCH '\"new\"*'"_s).toInt(),
             0);
    // The scanner's real statement: an upsert on the path.
    add({.path = u"/music/x.mp3"_s, .title = u"First"_s});
    run(u"INSERT INTO tracks(folder_id, path, size_bytes, mtime_ms, title, added_at) "
        "VALUES (1, '/music/x.mp3', 2, 2, 'Second', 1) "
        "ON CONFLICT(path) DO UPDATE SET title = excluded.title"_s);
    QCOMPARE(found(u"first"_s), QStringList{});
    QCOMPARE(found(u"second"_s), QStringList{u"Second"_s});
}

void TestLibrarySearch::removingAFolderRemovesItsTracksFromTheIndex() {
    add({.folder = 1, .title = u"Keeps"_s});
    add({.folder = 2, .title = u"Goes"_s});
    QCOMPARE(found(u"goes"_s).size(), 1);
    run(u"DELETE FROM folders WHERE id = 2"_s); // ON DELETE CASCADE
    QCOMPARE(scalar(u"SELECT COUNT(*) FROM tracks"_s).toInt(), 1);
    QCOMPARE(found(u"goes"_s), QStringList{});
    // The index has really forgotten it (not only the join): a new track may reuse the word.
    QCOMPARE(
        scalar(u"SELECT COUNT(*) FROM tracks_fts WHERE tracks_fts MATCH '\"goes\"*'"_s).toInt(), 0);
    QCOMPARE(found(u"keeps"_s), QStringList{u"Keeps"_s});
}

void TestLibrarySearch::anUntitledTrackIsFoundByItsFileOnly() {
    add({.path = u"/music/Rock Classics/Blue Monday.flac"_s}); // no tags: shown as "Blue Monday"
    add({.path = u"/music/Rock Classics/x.mp3"_s, .title = u"Titled"_s});
    QCOMPARE(found(u"blue monday"_s).size(), 1);
    // The folder name finds the untitled file (the only name it has) but not the titled one.
    QCOMPARE(found(u"classics"_s).size(), 1);
    QCOMPARE(found(u"titled"_s), QStringList{u"Titled"_s});
    QCOMPARE(found(u"blue monday"_s), QStringList{u"Blue Monday"_s});
}

void TestLibrarySearch::playsDoNotTouchTheIndex() {
    const qint64 id = add({.path = u"/music/p.mp3"_s, .title = u"Played"_s});
    QVERIFY(recordPlay(m_db.database(), u"/music/p.mp3"_s, 1000));
    QVERIFY(recordPlay(m_db.database(), u"/music/p.mp3"_s, 2000));
    QCOMPARE(found(u"played"_s), QStringList{u"Played"_s});
    QCOMPARE(scalar(u"SELECT play_count FROM tracks WHERE id = %1"_s.arg(id)).toInt(), 2);
    // Marking a file missing (the scanner) does not unindex it either; the query hides it.
    run(u"UPDATE tracks SET missing = 1 WHERE id = %1"_s.arg(id));
    QCOMPARE(found(u"played"_s), QStringList{});
    run(u"UPDATE tracks SET missing = 0 WHERE id = %1"_s.arg(id));
    QCOMPARE(found(u"played"_s), QStringList{u"Played"_s});
}

void TestLibrarySearch::searchNarrowsTheThreeListsAndRespectsTheFolder() {
    add({.folder = 1,
         .title = u"Love Me Do"_s,
         .artist = u"Beatles"_s,
         .album = u"Please Please Me"_s});
    add({.folder = 1, .title = u"Help"_s, .artist = u"Beatles"_s, .album = u"Help!"_s});
    add({.folder = 2, .title = u"Love Story"_s, .artist = u"Taylor"_s, .album = u"Fearless"_s});
    add({.folder = 2, .title = u"Other"_s, .artist = u"Zed"_s, .album = u"Z"_s});

    LibraryFilter filter;
    filter.search = u"love"_s;
    const auto artists = queryArtists(m_db.database(), filter);
    QCOMPARE(artists.size(), 2);
    QCOMPARE(artists[0].name, u"Beatles"_s);
    QCOMPARE(artists[0].tracks, 1); // only its matching track is counted
    QCOMPARE(queryAlbums(m_db.database(), filter).size(), 2);
    QCOMPARE(found(filter).size(), 2);

    filter.folderId = 2; // a search stays inside the chosen source
    QCOMPARE(found(filter), QStringList{u"Love Story"_s});
    QCOMPARE(queryArtists(m_db.database(), filter).size(), 1);

    filter.folderId = 0;
    filter.anyArtist = false;
    filter.artist = u"Beatles"_s;
    QCOMPARE(found(filter), QStringList{u"Love Me Do"_s}); // …and an artist
}

void TestLibrarySearch::aSearchWithoutWordsListsEverything() {
    add({.title = u"One"_s});
    add({.title = u"Two"_s});
    QCOMPARE(found(u""_s).size(), 2);
    QCOMPARE(found(u"  - * "_s).size(), 2);
}

// --- the smart views
// ------------------------------------------------------------------------------

void TestLibrarySearch::recentlyAddedIsTheNewestFirstAndCapped() {
    for (int i = 1; i <= 250; ++i) {
        add({.title = u"t%1"_s.arg(i, 3, 10, QLatin1Char('0')), .addedAt = i});
    }
    LibraryFilter filter;
    filter.view = LibraryView::RecentlyAdded;
    const QList<TrackRow> rows = queryTracks(m_db.database(), filter);
    QCOMPARE(rows.size(), kViewLimit);
    QCOMPARE(rows.first().title, u"t250"_s);
    QCOMPARE(rows.first().stat, qint64(250)); // the date it was added
    QCOMPARE(rows.last().title, u"t051"_s);
    QCOMPARE(viewStat(LibraryView::RecentlyAdded), ViewStat::Added);
    // The lists agree with the table.
    int tracks = 0;
    for (const auto& artist : queryArtists(m_db.database(), filter)) {
        tracks += artist.tracks;
    }
    QCOMPARE(tracks, kViewLimit);
}

void TestLibrarySearch::mostPlayedListsOnlyPlayedTracksMostFirst() {
    add({.title = u"never"_s});
    add({.title = u"twice"_s, .playCount = 2, .lastPlayedAt = 50});
    add({.title = u"five"_s, .playCount = 5, .lastPlayedAt = 10});
    add({.title = u"twice-later"_s, .playCount = 2, .lastPlayedAt = 90});
    QCOMPARE(foundIn(LibraryView::MostPlayed),
             (QStringList{u"five"_s, u"twice-later"_s, u"twice"_s})); // a tie: the latest first
    LibraryFilter filter;
    filter.view = LibraryView::MostPlayed;
    QCOMPARE(queryTracks(m_db.database(), filter).first().stat, qint64(5)); // the play count
    QCOMPARE(viewStat(LibraryView::MostPlayed), ViewStat::Plays);
}

void TestLibrarySearch::neverPlayedIsTheComplementOfPlayed() {
    add({.title = u"b"_s, .artist = u"X"_s});
    add({.title = u"played"_s, .playCount = 1, .lastPlayedAt = 5});
    add({.title = u"a"_s, .artist = u"X"_s});
    QCOMPARE(foundIn(LibraryView::NeverPlayed), (QStringList{u"a"_s, u"b"_s})); // collection order
    QCOMPARE(viewStat(LibraryView::NeverPlayed), ViewStat::None);
}

void TestLibrarySearch::historyIsTheLastPlayedFirst() {
    add({.title = u"old"_s, .playCount = 1, .lastPlayedAt = 10});
    add({.title = u"new"_s, .playCount = 1, .lastPlayedAt = 30});
    add({.title = u"mid"_s, .playCount = 9, .lastPlayedAt = 20});
    add({.title = u"unplayed"_s});
    QCOMPARE(foundIn(LibraryView::History), (QStringList{u"new"_s, u"mid"_s, u"old"_s}));
    LibraryFilter filter;
    filter.view = LibraryView::History;
    QCOMPARE(queryTracks(m_db.database(), filter).first().stat, qint64(30)); // when it was played
    QCOMPARE(viewStat(LibraryView::History), ViewStat::LastPlayed);
    QCOMPARE(viewStat(LibraryView::None), ViewStat::None);
}

void TestLibrarySearch::aViewKeepsTheCollectionOrderToBreakTies() {
    // Added by one scan (same instant): the view must not look random.
    add({.title = u"b2"_s, .artist = u"B"_s, .album = u"X"_s, .addedAt = 7});
    add({.title = u"a1"_s, .artist = u"A"_s, .album = u"X"_s, .addedAt = 7});
    add({.title = u"b1"_s, .artist = u"B"_s, .album = u"X"_s, .addedAt = 7});
    QCOMPARE(foundIn(LibraryView::RecentlyAdded), (QStringList{u"a1"_s, u"b1"_s, u"b2"_s}));
}

void TestLibrarySearch::viewsCombineWithFolderSearchAndArtist() {
    add({.folder = 1,
         .title = u"alpha one"_s,
         .artist = u"A"_s,
         .playCount = 3,
         .lastPlayedAt = 3});
    add({.folder = 1, .title = u"beta two"_s, .artist = u"B"_s, .playCount = 4, .lastPlayedAt = 4});
    add({.folder = 2,
         .title = u"alpha three"_s,
         .artist = u"A"_s,
         .playCount = 9,
         .lastPlayedAt = 9});

    LibraryFilter filter;
    filter.view = LibraryView::MostPlayed;
    QCOMPARE(found(filter), (QStringList{u"alpha three"_s, u"beta two"_s, u"alpha one"_s}));
    filter.folderId = 1; // the folder is chosen first, then the ranking
    QCOMPARE(found(filter), (QStringList{u"beta two"_s, u"alpha one"_s}));
    filter.folderId = 0;
    filter.search = u"alpha"_s; // a search looks inside the view
    QCOMPARE(found(filter), (QStringList{u"alpha three"_s, u"alpha one"_s}));
    filter.anyArtist = false;
    filter.artist = u"B"_s;
    QCOMPARE(found(filter), QStringList{});
    QCOMPARE(queryArtists(m_db.database(), {.view = LibraryView::NeverPlayed}).size(), 0);

    // A ranking is taken *within* the folder: 200 newer tracks elsewhere do not push it out.
    for (int i = 0; i < 250; ++i) {
        add({.folder = 2, .title = u"filler"_s, .addedAt = 1000 + i});
    }
    LibraryFilter inFolder;
    inFolder.view = LibraryView::RecentlyAdded;
    inFolder.folderId = 1;
    QCOMPARE(found(inFolder).size(), 2);
}

void TestLibrarySearch::theViewCountsMatchTheViews() {
    QCOMPARE(queryViewCounts(m_db.database()).recentlyAdded, 0);
    for (int i = 0; i < 230; ++i) {
        add({.title = u"u"_s});
    }
    for (int i = 0; i < 3; ++i) {
        add({.title = u"p"_s, .playCount = 1, .lastPlayedAt = 5});
    }
    add({.title = u"gone"_s, .playCount = 1, .lastPlayedAt = 5, .missing = true});
    const ViewCounts counts = queryViewCounts(m_db.database());
    QCOMPARE(counts.recentlyAdded, kViewLimit);
    QCOMPARE(counts.mostPlayed, 3);
    QCOMPARE(counts.history, 3);
    QCOMPARE(counts.neverPlayed, 230);
    QCOMPARE(foundIn(LibraryView::NeverPlayed).size(), counts.neverPlayed);
    QCOMPARE(foundIn(LibraryView::MostPlayed).size(), counts.mostPlayed);
}

void TestLibrarySearch::missingTracksAreInNoView() {
    add({.title = u"gone"_s, .playCount = 5, .lastPlayedAt = 5, .missing = true});
    for (const LibraryView view : {LibraryView::RecentlyAdded, LibraryView::MostPlayed,
                                   LibraryView::NeverPlayed, LibraryView::History}) {
        QVERIFY(foundIn(view).isEmpty());
    }
}

// --- counting plays
// -------------------------------------------------------------------------------

void TestLibrarySearch::aPlayIsRecordedInTheCounterTheDateAndTheHistory() {
    const qint64 id = add({.path = u"/music/p.mp3"_s, .title = u"P"_s});
    QVERIFY(recordPlay(m_db.database(), u"/music/p.mp3"_s, 1000));
    QCOMPARE(scalar(u"SELECT play_count FROM tracks WHERE id = %1"_s.arg(id)).toInt(), 1);
    QCOMPARE(scalar(u"SELECT last_played_at FROM tracks WHERE id = %1"_s.arg(id)).toLongLong(),
             qint64(1000));
    QVERIFY(recordPlay(m_db.database(), u"/music/p.mp3"_s, 5000));
    QCOMPARE(scalar(u"SELECT play_count FROM tracks WHERE id = %1"_s.arg(id)).toInt(), 2);
    QCOMPARE(scalar(u"SELECT last_played_at FROM tracks WHERE id = %1"_s.arg(id)).toLongLong(),
             qint64(5000));
    QCOMPARE(scalar(u"SELECT COUNT(*) FROM play_history WHERE track_id = %1"_s.arg(id)).toInt(), 2);
    QCOMPARE(scalar(u"SELECT MAX(played_at) FROM play_history"_s).toLongLong(), qint64(5000));
    // The views see it at once.
    QCOMPARE(foundIn(LibraryView::History), QStringList{u"P"_s});
    QCOMPARE(foundIn(LibraryView::NeverPlayed), QStringList{});
}

void TestLibrarySearch::aFileOutsideTheLibraryIsNotRecorded() {
    add({.path = u"/music/in.mp3"_s, .title = u"In"_s});
    QVERIFY(!recordPlay(m_db.database(), u"/elsewhere/out.mp3"_s, 1000));
    QVERIFY(!recordPlay(m_db.database(), QString(), 1000));
    QCOMPARE(scalar(u"SELECT COUNT(*) FROM play_history"_s).toInt(), 0);
    QCOMPARE(scalar(u"SELECT SUM(play_count) FROM tracks"_s).toInt(), 0);
    // …and the connection is still usable (no transaction left open).
    QVERIFY(recordPlay(m_db.database(), u"/music/in.mp3"_s, 1000));
}

void TestLibrarySearch::libraryPathsAreCleanedAndUrlsDecoded() {
    QCOMPARE(libraryPathOf(u"/music/a/b.mp3"_s), u"/music/a/b.mp3"_s);
    QCOMPARE(libraryPathOf(u"/music//a/../b.mp3"_s), u"/music/b.mp3"_s);
    QCOMPARE(libraryPathOf(u"file:///music/a%20b/c.mp3"_s), u"/music/a b/c.mp3"_s);
}

void TestLibrarySearch::aTrackCountsWhenHalfIsListenedToAtMostFourMinutes() {
    QCOMPARE(PlayTracker::thresholdMs(200000), qint64(100000));
    QCOMPARE(PlayTracker::thresholdMs(20 * 60 * 1000),
             PlayTracker::kMaxListenMs); // a long track: 4 minutes
    QCOMPARE(PlayTracker::thresholdMs(0), PlayTracker::kUnknownLengthListenMs);
    QCOMPARE(PlayTracker::thresholdMs(-5), PlayTracker::kUnknownLengthListenMs);

    PlayTracker tracker;
    tracker.trackLoaded(u"/a.mp3"_s, 200000);
    tracker.setPlaying(true);
    QVERIFY(!tracker.advance(99999)); // just short of half
    const auto counted = tracker.advance(1);
    QVERIFY(counted.has_value());
    QCOMPARE(*counted, u"/a.mp3"_s);
}

void TestLibrarySearch::onlyTimeSpentPlayingCounts() {
    PlayTracker tracker;
    tracker.trackLoaded(u"/a.mp3"_s, 100000); // 50 s
    QVERIFY(!tracker.advance(60000));         // loaded but not playing (paused, stopped)
    QCOMPARE(tracker.listenedMs(), qint64(0));
    tracker.setPlaying(true);
    QVERIFY(!tracker.advance(30000));
    tracker.setPlaying(false); // paused: the time that goes by is not listening
    QVERIFY(!tracker.advance(600000));
    QCOMPARE(tracker.listenedMs(), qint64(30000));
    tracker.setPlaying(true);
    QVERIFY(!tracker.advance(0)); // nothing elapsed
    QVERIFY(!tracker.advance(-5));
    QVERIFY(tracker.advance(20000).has_value()); // 30 s + 20 s = half
}

void TestLibrarySearch::aTrackCountsOnceUntilItIsLoadedAgain() {
    PlayTracker tracker;
    tracker.setPlaying(true);
    tracker.trackLoaded(u"/a.mp3"_s, 10000);
    QVERIFY(tracker.advance(5000).has_value());
    QVERIFY(!tracker.advance(60000)); // still the same track: counted already
    // Skipping: the next track starts from zero, and one that is left early is not counted.
    tracker.trackLoaded(u"/b.mp3"_s, 200000);
    QVERIFY(!tracker.advance(3000));
    tracker.trackLoaded(u"/c.mp3"_s, 200000);
    QCOMPARE(tracker.listenedMs(), qint64(0));
    // The same track loaded again (repeat) counts again.
    tracker.trackLoaded(u"/a.mp3"_s, 10000);
    QVERIFY(tracker.advance(5000).has_value());
    // Nothing loaded: nothing to count.
    tracker.trackLoaded(QString(), 0);
    QVERIFY(!tracker.advance(600000));
}

// --- speed
// -------------------------------------------------------------------------------------------

void TestLibrarySearch::searchingABigLibraryIsFast() {
    constexpr int kTracks = 20000;
    QVERIFY(m_db.database().transaction());
    const QStringList firstNames = {u"Alice"_s, u"Bob"_s,   u"Émile"_s,
                                    u"Zoé"_s,   u"Queen"_s, u"Björk"_s};
    for (int i = 0; i < kTracks; ++i) {
        add({.title = u"Song %1 %2"_s.arg(i).arg(firstNames[i % firstNames.size()]),
             .artist = u"Artist %1"_s.arg(i % 500),
             .album = u"Album %1"_s.arg(i % 2000)});
    }
    QVERIFY(m_db.database().commit());

    LibraryFilter filter;
    filter.search = u"emile"_s;
    QElapsedTimer timer;
    timer.start();
    const auto rows = queryTracks(m_db.database(), filter);
    const auto artists = queryArtists(m_db.database(), filter);
    const auto albums = queryAlbums(m_db.database(), filter);
    const qint64 ms = timer.elapsed();
    QCOMPARE(rows.size(), (kTracks - 3) / int(firstNames.size()) + 1); // i % 6 == 2
    qInfo() << "search" << rows.size() << "of" << kTracks
            << "tracks, with the artist and album lists:" << ms << "ms";
    QVERIFY2(ms < 300, qPrintable(u"%1 ms"_s.arg(ms)));

    // A one-letter prefix is the worst case: it matches a lot.
    filter.search = u"s"_s;
    timer.restart();
    const auto many = queryTracks(m_db.database(), filter);
    qInfo() << "search 's':" << many.size() << "tracks," << timer.elapsed() << "ms";
    QCOMPARE(many.size(), kTracks);
}

} // namespace

QTEST_GUILESS_MAIN(TestLibrarySearch)
#include "test_librarysearch.moc"

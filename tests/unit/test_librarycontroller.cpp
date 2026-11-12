#include "audio/AudioEngine.h"
#include "library/LibraryDatabase.h"
#include "library/LibraryScanner.h"
#include "ui/LibraryController.h"
#include "ui/LibraryModels.h"
#include "ui/PlayerController.h"

#include <QAbstractItemModelTester>
#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QUrl>
#include <QtTest>

#include <cstdint>
#include <memory>

using namespace pulse::ui;
using namespace pulse::library;
using namespace Qt::StringLiterals;

namespace {

/// The smart views listed after the folders in the sources.
constexpr int kViews = 5; // recent, most, never, history, duplicates (*Missing* only when needed)

/// A mono 8 kHz 16-bit PCM WAV of silence, @p samples long: small, valid, tagless.
QByteArray wavBytes(int samples) {
    const auto dataSize = static_cast<std::uint32_t>(samples) * 2;
    QByteArray bytes;
    const auto le32 = [&](std::uint32_t v) {
        for (int i = 0; i < 4; ++i) {
            bytes.append(static_cast<char>((v >> (8 * i)) & 0xff));
        }
    };
    const auto le16 = [&](std::uint16_t v) {
        bytes.append(static_cast<char>(v & 0xff));
        bytes.append(static_cast<char>(v >> 8));
    };
    bytes.append("RIFF");
    le32(36 + dataSize);
    bytes.append("WAVEfmt ");
    le32(16);
    le16(1);
    le16(1);
    le32(8000);
    le32(16000);
    le16(2);
    le16(16);
    bytes.append("data");
    le32(dataSize);
    bytes.append(QByteArray(static_cast<qsizetype>(dataSize), '\0'));
    return bytes;
}

bool writeWav(const QString& path, int samples) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(wavBytes(samples)) > 0;
}

TrackRow track(qint64 id, const QString& title) {
    TrackRow row;
    row.id = id;
    row.title = title;
    row.path = u"/x/%1.mp3"_s.arg(id);
    row.durationMs = 1000;
    return row;
}

/// The player on the null audio backend, a library file in a temporary folder.
struct Fixture {
    Fixture() : dbPath(dir.filePath(u"library.db"_s)) {
        pulse::audio::EngineOptions options;
        options.useNullBackend = true;
        player = std::make_unique<PlayerController>(
            std::make_unique<pulse::audio::AudioEngine>(options));
    }
    void makeLibrary() { library = std::make_unique<LibraryController>(*player, dbPath); }
    /// Runs the initial scan and waits for it (the scanner reports `finished` when idle again).
    void startAndWait() {
        QVERIFY(library->available());
        QSignalSpy finished(library->scanner(), &LibraryScanner::finished);
        library->start();
        QTRY_VERIFY(finished.count() >= 1);
    }
    ~Fixture() {
        library.reset(); // before the player it plays through
    }

    QTemporaryDir dir;
    QString dbPath;
    std::unique_ptr<PlayerController> player;
    std::unique_ptr<LibraryController> library;
};

QStringList column(const LibraryEntryModel& model, int role) {
    QStringList out;
    for (int row = 0; row < model.rowCount(); ++row) {
        out.append(model.data(model.index(row), role).toString());
    }
    return out;
}

QStringList titlesOf(const LibraryTrackModel& model) {
    QStringList out;
    for (int row = 0; row < model.rowCount(); ++row) {
        out.append(model.data(model.index(row), LibraryTrackModel::TitleRole).toString());
    }
    return out;
}

} // namespace

class TestLibraryController : public QObject {
    Q_OBJECT

private slots:
    // LibraryTrackModel / LibraryEntryModel
    void trackModelSelectionFollowsTheClicks();
    void trackModelKeepsTheSelectionOfTracksThatAreStillThere();
    void trackModelsAreWellBehavedModels();

    // LibraryController
    void anUnusableDatabaseMakesTheLibraryUnavailable();
    void aFolderIsScannedAndItsTracksListed();
    void choosingSourceArtistAndAlbumNarrowsTheTracks();
    void aChoiceThatNoLongerExistsFallsBackToAll();
    void foldersAreAnsweredWithNotices();
    void playingReplacesThePlaylistAndAddingAppendsToIt();
    void startingScansWhatWasWatchedBefore();

    // search, smart views, play counting (8.4)
    void searchNarrowsTheListsAfterAPause();
    void theSmartViewsAreEntriesOfTheSources();
    void aCountedPlayMovesTheTrackThroughTheViews();
    void aTrackPlayedThroughThePlayerIsCounted();
    void aTrackLeftEarlyIsNotCounted();

    // following the folders, missing files, duplicates (8.5)
    void aFileThatArrivesInAWatchedFolderIsPickedUp();
    void turningTheWatchOffStopsFollowing();
    void aFileThatLeavesIsListedAsMissingAndCanBeForgotten();
    void theDuplicatesViewListsTheCopiesWithTheirPlace();
};

// --- models -------------------------------------------------------------------------------------

void TestLibraryController::trackModelSelectionFollowsTheClicks() {
    LibraryTrackModel model;
    QList<TrackRow> rows;
    for (int i = 0; i < 6; ++i) {
        rows.append(track(i + 1, u"t%1"_s.arg(i)));
    }
    model.setTracks(rows);
    QCOMPARE(model.count(), 6);
    QCOMPARE(model.totalSeconds(), 6.0);
    QCOMPARE(model.selectedCount(), 0);

    QSignalSpy selection(&model, &LibraryTrackModel::selectionChanged);
    model.click(2);
    QCOMPARE(model.selectedRows(), (QList<int>{2}));
    model.click(4, true); // Ctrl: add
    QCOMPARE(model.selectedRows(), (QList<int>{2, 4}));
    model.click(2, true); // Ctrl on a selected row: remove
    QCOMPARE(model.selectedRows(), (QList<int>{4}));
    model.click(
        4); // a plain click sets the anchor (a Ctrl-click moves it too, like in the playlist)
    model.click(1, false, true); // Shift from the anchor (4): the range replaces the selection
    QCOMPARE(model.selectedRows(), (QList<int>{1, 2, 3, 4}));
    model.click(5, false, true); // stretched from the same anchor
    QCOMPARE(model.selectedRows(), (QList<int>{4, 5}));
    model.selectAll();
    QCOMPARE(model.selectedCount(), 6);
    model.clearSelection();
    QCOMPARE(model.selectedCount(), 0);
    QVERIFY(selection.count() >= 6);
    model.click(99); // out of range: ignored
    QCOMPARE(model.selectedCount(), 0);

    QCOMPARE(model.pathsOf({3, 0, 99}), (QStringList{u"/x/4.mp3"_s, u"/x/1.mp3"_s}));
    QCOMPARE(model.allPaths().size(), 6);
}

void TestLibraryController::trackModelKeepsTheSelectionOfTracksThatAreStillThere() {
    LibraryTrackModel model;
    model.setTracks({track(1, u"a"_s), track(2, u"b"_s), track(3, u"c"_s)});
    model.click(1);
    model.click(2, true);
    QCOMPARE(model.selectedCount(), 2);

    // A rescan added a track in front and removed "b": "c" is still selected, wherever it is now.
    model.setTracks({track(9, u"new"_s), track(1, u"a"_s), track(3, u"c"_s)});
    QCOMPARE(titlesOf(model), (QStringList{u"new"_s, u"a"_s, u"c"_s}));
    QCOMPARE(model.selectedRows(), (QList<int>{2}));
    QCOMPARE(model.selectedCount(), 1);

    model.setTracks({});
    QCOMPARE(model.count(), 0);
    QCOMPARE(model.selectedCount(), 0);
    QCOMPARE(model.totalSeconds(), 0.0);
}

void TestLibraryController::trackModelsAreWellBehavedModels() {
    LibraryTrackModel tracks;
    QAbstractItemModelTester testTracks(&tracks);
    tracks.setTracks({track(1, u"a"_s), track(2, u"b"_s)});
    tracks.click(0);
    tracks.setTracks({});

    LibraryEntryModel entries;
    QAbstractItemModelTester testEntries(&entries);
    QSignalSpy count(&entries, &LibraryEntryModel::countChanged);
    LibraryEntry one;
    one.label = u"x"_s;
    entries.setEntries({one, one});
    QCOMPARE(entries.count(), 2);
    QCOMPARE(count.count(), 1);
    entries.setEntries({one, one}); // same size: the view is reset, the count did not change
    QCOMPARE(count.count(), 1);
    QCOMPARE(entries.find([](const LibraryEntry& e) { return e.label == u"x"_s; }), 0);
    QCOMPARE(entries.find([](const LibraryEntry& e) { return e.label == u"y"_s; }), -1);
    QCOMPARE(entries.entry(7).label, QString()); // out of range: an empty entry, never a crash
}

// --- controller ---------------------------------------------------------------------------------

void TestLibraryController::anUnusableDatabaseMakesTheLibraryUnavailable() {
    Fixture f;
    QVERIFY(QDir().mkpath(f.dbPath)); // a directory where the file should be
    f.makeLibrary();
    QVERIFY(!f.library->available());
    QVERIFY(!f.library->errorString().isEmpty());
    QVERIFY(f.library->scanner() == nullptr);
    // Everything is a harmless no-op.
    f.library->start();
    f.library->addFolder(QUrl::fromLocalFile(f.dir.path()));
    f.library->selectArtist(1);
    QVERIFY(!f.library->playSelected());
    QCOMPARE(f.library->addSelected(), 0);
    QCOMPARE(f.library->tracks()->count(), 0);

    LibraryController none(*f.player, QString());
    QVERIFY(!none.available());
    QVERIFY(!none.errorString().isEmpty());
}

void TestLibraryController::aFolderIsScannedAndItsTracksListed() {
    Fixture f;
    f.makeLibrary();
    QVERIFY(f.library->available());
    QVERIFY(f.library->hasFolders() == false);

    QTemporaryDir music;
    QVERIFY(writeWav(music.filePath(u"b.wav"_s), 800));
    QVERIFY(writeWav(music.filePath(u"sub/a.wav"_s), 1600));
    QVERIFY(writeWav(music.filePath(u"sub/c.wav"_s), 2400));

    QSignalSpy notices(f.library.get(), &LibraryController::folderNotice);
    QSignalSpy scanning(f.library.get(), &LibraryController::scanningChanged);
    f.library->addFolder(QUrl::fromLocalFile(music.path()));

    QTRY_COMPARE(f.library->tracks()->count(), 3);
    QTRY_VERIFY(!f.library->scanning());
    QVERIFY(scanning.count() >= 2); // went busy, then idle
    QCOMPARE(notices.at(0).at(0).toString(), u"added"_s);
    QVERIFY(f.library->hasFolders());

    // Untagged files are listed by their file names; the source list shows the folder with its
    // count.
    QCOMPARE(titlesOf(*f.library->tracks()), (QStringList{u"a"_s, u"b"_s, u"c"_s}));
    const LibraryEntryModel& sources = *f.library->sources();
    QCOMPARE(sources.count(), 2 + kViews); // all, the folder, the smart views
    QCOMPARE(sources.entry(0).kind, u"all"_s);
    QCOMPARE(sources.entry(0).count, 3);
    QCOMPARE(sources.entry(1).label, QFileInfo(music.path()).fileName());
    QCOMPARE(sources.entry(1).count, 3);
    QCOMPARE(sources.entry(1).detail, QDir::cleanPath(music.path()));
    // No tags: one "no artist" entry and one "no album" entry after the "all" row.
    QCOMPARE(column(*f.library->artists(), LibraryEntryModel::KindRole),
             (QStringList{u"all"_s, u"unknown"_s}));
    QCOMPARE(column(*f.library->albums(), LibraryEntryModel::KindRole),
             (QStringList{u"all"_s, u"unknown"_s}));
    QCOMPARE(f.library->tracks()->totalSeconds(), (800 + 1600 + 2400) / 8000.0);
}

// Seeds a library file with tracks of known tags (the scanner is not involved: the paths do not
// exist, and a scan of a folder that cannot be read changes nothing).
static void seed(const QString& dbPath) {
    LibraryDatabase db;
    QVERIFY(db.open(dbPath));
    QSqlQuery query(db.database());
    QVERIFY2(
        query.exec(
            u"INSERT INTO folders(id, path, added_at) VALUES (1, '/nowhere/a', 1), (2, '/nowhere/b', 2)"_s),
        qPrintable(query.lastError().text()));
    struct T {
        int folder;
        const char* title;
        const char* artist;
        const char* album;
        int no;
    };
    const T rows[] = {
        {1, "Bohemian", "Queen", "Opera", 1},
        {1, "Death on Two Legs", "Queen", "Opera", 2},
        {1, "Mustapha", "Queen", "Jazz", 1},
        {2, "Dancing Queen", "Abba", "Arrival", 1},
        {2, "Fernando", "Abba", "Greatest Hits", 1},
        {2, "Waterloo", "Abba", "Waterloo", 1},
        {2, "Mixtape", "", "", 0},
    };
    int n = 0;
    for (const T& t : rows) {
        query.prepare(
            u"INSERT INTO tracks(folder_id, path, size_bytes, mtime_ms, title, artist, album, "
            "album_artist, track_no, added_at) VALUES (?, ?, 1, 1, ?, ?, ?, '', ?, 1)"_s);
        query.addBindValue(t.folder);
        query.addBindValue(u"/nowhere/f%1.mp3"_s.arg(n++));
        query.addBindValue(QString::fromUtf8(t.title));
        query.addBindValue(QString::fromUtf8(t.artist));
        query.addBindValue(QString::fromUtf8(t.album));
        query.addBindValue(t.no);
        QVERIFY2(query.exec(), qPrintable(query.lastError().text()));
    }
}

void TestLibraryController::choosingSourceArtistAndAlbumNarrowsTheTracks() {
    Fixture f;
    seed(f.dbPath);
    f.makeLibrary();
    f.startAndWait();

    LibraryController& lib = *f.library;
    QCOMPARE(lib.tracks()->count(), 7);
    QCOMPARE(column(*lib.sources(), LibraryEntryModel::LabelRole),
             (QStringList{u""_s, u"a"_s, u"b"_s, u""_s, u""_s, u""_s, u""_s, u""_s}));
    // Abba, Queen, then "no artist".
    QCOMPARE(column(*lib.artists(), LibraryEntryModel::LabelRole),
             (QStringList{u""_s, u"Abba"_s, u"Queen"_s, u""_s}));
    QCOMPARE(lib.artists()->entry(0).count, 7);
    QCOMPARE(lib.artists()->entry(2).count, 3);
    QCOMPARE(lib.artists()->entry(2).extra, 2); // Opera, Jazz

    // An artist narrows the albums and the tracks.
    lib.selectArtist(2); // Queen
    QCOMPARE(lib.artistRow(), 2);
    QCOMPARE(column(*lib.albums(), LibraryEntryModel::LabelRole),
             (QStringList{u""_s, u"Jazz"_s, u"Opera"_s}));
    QCOMPARE(titlesOf(*lib.tracks()),
             (QStringList{u"Mustapha"_s, u"Bohemian"_s, u"Death on Two Legs"_s}));

    // An album narrows the tracks (and picking another artist forgets the album).
    lib.selectAlbum(2); // Opera
    QCOMPARE(lib.albumRow(), 2);
    QCOMPARE(titlesOf(*lib.tracks()), (QStringList{u"Bohemian"_s, u"Death on Two Legs"_s}));
    lib.selectArtist(1); // Abba
    QCOMPARE(lib.albumRow(), 0);
    QCOMPARE(lib.tracks()->count(), 3);

    // A source narrows the artists as well; it resets the artist.
    lib.selectSource(1); // folder a: Queen only
    QCOMPARE(lib.sourceRow(), 1);
    QCOMPARE(lib.folderId(), qint64(1));
    QCOMPARE(lib.artistRow(), 0);
    QCOMPARE(column(*lib.artists(), LibraryEntryModel::LabelRole),
             (QStringList{u""_s, u"Queen"_s}));
    QCOMPARE(lib.tracks()->count(), 3);
    lib.selectSource(0);
    QCOMPARE(lib.folderId(), qint64(0));
    QCOMPARE(lib.tracks()->count(), 7);

    // "No artist" is a choice of its own.
    lib.selectArtist(3);
    QCOMPARE(titlesOf(*lib.tracks()), (QStringList{u"Mixtape"_s}));

    // Rows out of range change nothing.
    lib.selectArtist(99);
    lib.selectAlbum(-1);
    lib.selectSource(42);
    QCOMPARE(lib.artistRow(), 3);
}

void TestLibraryController::aChoiceThatNoLongerExistsFallsBackToAll() {
    Fixture f;
    seed(f.dbPath);
    f.makeLibrary();
    f.startAndWait();
    LibraryController& lib = *f.library;

    lib.selectSource(2); // folder b
    lib.selectArtist(1); // Abba
    QCOMPARE(lib.tracks()->count(), 3);

    // Stop watching folder b: its tracks go, and with them the choice.
    QSignalSpy selection(&lib, &LibraryController::selectionChanged);
    lib.removeFolder(2);
    QTRY_COMPARE(lib.sources()->count(), 2 + kViews);
    QCOMPARE(lib.folderId(), qint64(0));
    QCOMPARE(lib.sourceRow(), 0);
    QCOMPARE(lib.artistRow(), 0);
    QCOMPARE(lib.tracks()->count(), 3); // what is left: Queen's
    QVERIFY(selection.count() >= 1);
    QCOMPARE(column(*lib.artists(), LibraryEntryModel::LabelRole),
             (QStringList{u""_s, u"Queen"_s}));
}

void TestLibraryController::foldersAreAnsweredWithNotices() {
    Fixture f;
    f.makeLibrary();
    QTemporaryDir music;
    QVERIFY(writeWav(music.filePath(u"sub/a.wav"_s), 800));
    QSignalSpy notices(f.library.get(), &LibraryController::folderNotice);

    f.library->addFolder(QUrl::fromLocalFile(music.path() + u"/missing"_s));
    QTRY_COMPARE(notices.count(), 1);
    QCOMPARE(notices.at(0).at(0).toString(), u"notAFolder"_s);

    f.library->addFolder(QUrl::fromLocalFile(music.path()));
    QTRY_COMPARE(notices.count(), 2);
    QCOMPARE(notices.at(1).at(0).toString(), u"added"_s);
    QTRY_VERIFY(!f.library->scanning());

    f.library->addFolder(QUrl::fromLocalFile(music.path()));
    QTRY_COMPARE(notices.count(), 3);
    QCOMPARE(notices.at(2).at(0).toString(), u"alreadyWatched"_s);

    // A folder inside a watched one is already in the library: the notice names the watched one.
    f.library->addFolder(QUrl::fromLocalFile(music.path() + u"/sub"_s));
    QTRY_COMPARE(notices.count(), 4);
    QCOMPARE(notices.at(3).at(0).toString(), u"covered"_s);
    QCOMPARE(notices.at(3).at(1).toString(), QDir::cleanPath(music.path()));
    QCOMPARE(f.library->sources()->count(), 2 + kViews); // still one folder
}

void TestLibraryController::playingReplacesThePlaylistAndAddingAppendsToIt() {
    Fixture f;
    f.makeLibrary();
    QTemporaryDir music;
    for (const char* name : {"a.wav", "b.wav", "c.wav", "d.wav"}) {
        QVERIFY(writeWav(music.filePath(QString::fromLatin1(name)), 800));
    }
    f.library->addFolder(QUrl::fromLocalFile(music.path()));
    QTRY_COMPARE(f.library->tracks()->count(), 4);
    QTRY_VERIFY(!f.library->scanning());

    LibraryTrackModel& tracks = *f.library->tracks();
    // Nothing selected: "play" means everything that is listed.
    QVERIFY(f.library->playSelected());
    QCOMPARE(f.player->queueLength(), 4);
    QVERIFY(f.player->hasMedia());

    // The selected tracks replace the playlist.
    tracks.click(1);
    tracks.click(2, true);
    QVERIFY(f.library->playSelected());
    QCOMPARE(f.player->queueLength(), 2);
    QCOMPARE(QFileInfo(f.player->trackPath(0)).fileName(), u"b.wav"_s);
    QCOMPARE(QFileInfo(f.player->trackPath(1)).fileName(), u"c.wav"_s);

    // Adding appends and leaves what plays alone.
    tracks.click(3);
    QCOMPARE(f.library->addSelected(), 1);
    QCOMPARE(f.player->queueLength(), 3);
    QCOMPARE(QFileInfo(f.player->trackPath(2)).fileName(), u"d.wav"_s);
    tracks.clearSelection();
    QCOMPARE(f.library->addSelected(), 4);
    QCOMPARE(f.player->queueLength(), 7);

    // An empty list has nothing to play.
    f.library->selectArtist(0);
    tracks.setTracks({});
    QVERIFY(!f.library->playSelected());
    QCOMPARE(f.library->addSelected(), 0);
}

void TestLibraryController::startingScansWhatWasWatchedBefore() {
    QTemporaryDir music;
    QVERIFY(writeWav(music.filePath(u"one.wav"_s), 800));
    Fixture f;
    {
        // Another run of the application watched the folder...
        f.makeLibrary();
        f.library->addFolder(QUrl::fromLocalFile(music.path()));
        QTRY_COMPARE(f.library->tracks()->count(), 1);
        QTRY_VERIFY(!f.library->scanning());
        f.library.reset();
    }
    // ...and a file arrived while PULSE was closed.
    QVERIFY(writeWav(music.filePath(u"two.wav"_s), 1600));
    f.makeLibrary();
    f.startAndWait(); // lists what is stored at once, and rescans
    QTRY_COMPARE(f.library->tracks()->count(), 2);
    QCOMPARE(f.library->sources()->entry(1).count, 2);
}

QTEST_MAIN(TestLibraryController)
#include "test_librarycontroller.moc"

// --- 8.4: search, smart views, play counting
// -------------------------------------------------------

namespace {

/// A library of three one-second WAV files (no tags: listed by their file names).
struct ThreeTracks {
    ThreeTracks() {
        for (const char* name : {"alpha.wav", "beta.wav", "gamma.wav"}) {
            QVERIFY(writeWav(music.filePath(QString::fromLatin1(name)), 8000));
        }
        f.makeLibrary();
        f.library->addFolder(QUrl::fromLocalFile(music.path()));
        QTRY_COMPARE(f.library->tracks()->count(), 3);
        QTRY_VERIFY(!f.library->scanning());
    }
    /// The row of the source whose view key is @p key.
    int viewRow(const QString& key) {
        return f.library->sources()->find(
            [&key](const LibraryEntry& e) { return e.kind == u"view"_s && e.key == key; });
    }
    QString pathOf(const QString& name) { return QDir::cleanPath(music.filePath(name)); }

    QTemporaryDir music;
    Fixture f;
};

} // namespace

void TestLibraryController::searchNarrowsTheListsAfterAPause() {
    ThreeTracks t;
    LibraryController& lib = *t.f.library;
    QVERIFY(!lib.searching());
    QSignalSpy applied(&lib, &LibraryController::searchChanged);

    lib.setSearchText(u"AL"_s);
    QCOMPARE(lib.searchText(), u"AL"_s);
    QCOMPARE(lib.tracks()->count(), 3); // not yet: the user is still typing
    lib.setSearchText(u"alp"_s);
    QTRY_COMPARE(lib.tracks()->count(), 1);
    QCOMPARE(applied.count(), 1); // one search for the two keystrokes
    QVERIFY(lib.searching());
    QCOMPARE(titlesOf(*lib.tracks()), QStringList{u"alpha"_s});
    // The lists narrow with it: one artist-less group holding the one track.
    QCOMPARE(lib.artists()->entry(0).count, 1);

    lib.setSearchText(u"nothing like it"_s);
    QTRY_COMPARE(lib.tracks()->count(), 0);
    QVERIFY(lib.searching());

    // Clearing the box restores everything at once, without waiting.
    lib.setSearchText(QString());
    QCOMPARE(lib.tracks()->count(), 3);
    QVERIFY(!lib.searching());

    // Punctuation alone is not a search.
    lib.setSearchText(u" - "_s);
    QTRY_COMPARE(applied.count(), 4);
    QVERIFY(!lib.searching());
    QCOMPARE(lib.tracks()->count(), 3);

    // The search stays when the source changes, and is looked for inside it.
    lib.setSearchText(u"beta"_s);
    QTRY_COMPARE(lib.tracks()->count(), 1);
    lib.selectSource(1); // the folder
    QCOMPARE(titlesOf(*lib.tracks()), QStringList{u"beta"_s});
}

void TestLibraryController::theSmartViewsAreEntriesOfTheSources() {
    ThreeTracks t;
    LibraryController& lib = *t.f.library;
    const LibraryEntryModel& sources = *lib.sources();
    // All music, the folder, then the views.
    QCOMPARE(sources.count(), 2 + kViews);
    QCOMPARE(sources.entry(0).kind, u"all"_s);
    QCOMPARE(sources.entry(1).kind, u"item"_s);
    for (const QString& key : {u"recent"_s, u"most"_s, u"never"_s, u"history"_s, u"duplicates"_s}) {
        QVERIFY2(t.viewRow(key) >= 2, qPrintable(key));
    }
    QCOMPARE(sources.entry(t.viewRow(u"never"_s)).count, 3);
    QCOMPARE(sources.entry(t.viewRow(u"most"_s)).count, 0);
    QCOMPARE(lib.viewKey(), QString());
    QCOMPARE(lib.statKind(), QString());

    lib.selectSource(t.viewRow(u"recent"_s));
    QCOMPARE(lib.viewKey(), u"recent"_s);
    QCOMPARE(lib.statKind(), u"added"_s);
    QCOMPARE(lib.sourceRow(), t.viewRow(u"recent"_s));
    QCOMPARE(lib.folderId(), qint64(0)); // a view is not a folder: nothing to remove
    QCOMPARE(lib.folderName(), QString());
    QCOMPARE(lib.tracks()->count(), 3);
    QVERIFY(lib.tracks()->data(lib.tracks()->index(0), LibraryTrackModel::StatRole).toLongLong() >
            0);

    lib.selectSource(t.viewRow(u"history"_s));
    QCOMPARE(lib.statKind(), u"played"_s);
    QCOMPARE(lib.tracks()->count(), 0); // nothing was played yet
    lib.selectSource(t.viewRow(u"most"_s));
    QCOMPARE(lib.statKind(), u"plays"_s);
    lib.selectSource(t.viewRow(u"never"_s));
    QCOMPARE(lib.statKind(), QString());
    QCOMPARE(lib.tracks()->count(), 3);

    // The choice survives a reload (a scan finishing, a rescan), and going back to a folder leaves
    // the view.
    lib.rescanAll();
    QTRY_VERIFY(!lib.scanning());
    QCOMPARE(lib.viewKey(), u"never"_s);
    QCOMPARE(lib.sourceRow(), t.viewRow(u"never"_s));
    lib.selectSource(1);
    QCOMPARE(lib.viewKey(), QString());
    QCOMPARE(lib.statKind(), QString());
    QVERIFY(lib.folderId() != 0);
    lib.selectSource(0);
    QCOMPARE(lib.sourceRow(), 0);
}

void TestLibraryController::aCountedPlayMovesTheTrackThroughTheViews() {
    ThreeTracks t;
    LibraryController& lib = *t.f.library;
    QSignalSpy recorded(&lib, &LibraryController::playRecorded);
    lib.selectSource(t.viewRow(u"never"_s));
    QCOMPARE(lib.tracks()->count(), 3);

    QVERIFY(!lib.recordPlay(u"/not/in/the/library.mp3"_s));
    QCOMPARE(recorded.count(), 0);
    QVERIFY(lib.recordPlay(t.pathOf(u"beta.wav"_s)));
    QCOMPARE(recorded.count(), 1);
    QVERIFY(lib.recordPlay(t.pathOf(u"beta.wav"_s)));
    QTest::qWait(5); // plays are timed to the millisecond: keep their order unambiguous
    QVERIFY(lib.recordPlay(t.pathOf(u"gamma.wav"_s)));

    // The view the user is looking at follows (after the coalescing delay).
    QTRY_COMPARE(titlesOf(*lib.tracks()), QStringList{u"alpha"_s});
    QCOMPARE(lib.sources()->entry(t.viewRow(u"never"_s)).count, 1);
    QCOMPARE(lib.sources()->entry(t.viewRow(u"most"_s)).count, 2);
    QCOMPARE(lib.viewKey(), u"never"_s); // still on the same view

    lib.selectSource(t.viewRow(u"most"_s));
    QCOMPARE(titlesOf(*lib.tracks()), (QStringList{u"beta"_s, u"gamma"_s}));
    QCOMPARE(lib.tracks()->data(lib.tracks()->index(0), LibraryTrackModel::StatRole).toLongLong(),
             qint64(2));
    lib.selectSource(t.viewRow(u"history"_s));
    QCOMPARE(titlesOf(*lib.tracks()), (QStringList{u"gamma"_s, u"beta"_s})); // the latest first
    // The counts next to the views are current even when another source is shown.
    lib.selectSource(0);
    QVERIFY(lib.recordPlay(t.pathOf(u"alpha.wav"_s)));
    QTRY_COMPARE(lib.sources()->entry(t.viewRow(u"never"_s)).count, 0);
}

void TestLibraryController::aTrackPlayedThroughThePlayerIsCounted() {
    ThreeTracks t;
    LibraryController& lib = *t.f.library;
    QSignalSpy recorded(&lib, &LibraryController::playRecorded);
    // alpha.wav lasts one second: it counts after half of it.
    lib.tracks()->click(0);
    QVERIFY(lib.playSelected());
    QCOMPARE(t.f.player->state(), PlayerController::Playing);
    QTRY_COMPARE_WITH_TIMEOUT(recorded.count(), 1, 5000);
    QCOMPARE(recorded.first().first().toString(), t.pathOf(u"alpha.wav"_s));
    // It does not count twice while it keeps playing.
    QTest::qWait(700);
    QCOMPARE(recorded.count(), 1);
    lib.selectSource(t.viewRow(u"history"_s));
    QCOMPARE(titlesOf(*lib.tracks()), QStringList{u"alpha"_s});
}

void TestLibraryController::aTrackLeftEarlyIsNotCounted() {
    ThreeTracks t;
    LibraryController& lib = *t.f.library;
    QSignalSpy recorded(&lib, &LibraryController::playRecorded);
    lib.tracks()->click(0);
    QVERIFY(lib.playSelected());
    QTest::qWait(150); // well under half a second
    t.f.player->stop();
    QTest::qWait(900); // stopped time is not listening time
    QCOMPARE(recorded.count(), 0);
    // Paused likewise: play again, pause at once, wait.
    QVERIFY(lib.playSelected());
    t.f.player->togglePlayPause();
    QCOMPARE(t.f.player->state(), PlayerController::Paused);
    QTest::qWait(900);
    QCOMPARE(recorded.count(), 0);
}

// --- following the folders, missing files, duplicates (8.5)
// ---------------------------------------

void TestLibraryController::aFileThatArrivesInAWatchedFolderIsPickedUp() {
    ThreeTracks t;
    LibraryController& lib = *t.f.library;
    QVERIFY(lib.watching());
    lib.watcher()->setTiming(100, 1000);
    QTRY_VERIFY(lib.watcher()->watchedCount() >= 1); // the scan that listed the folder armed it

    // A new file in a new sub-folder, as a copy would bring it: no rescan is asked for.
    QVERIFY(writeWav(t.music.filePath(u"later/delta.wav"_s), 4000));
    QTRY_COMPARE_WITH_TIMEOUT(lib.tracks()->count(), 4, 8000);

    // The scan that found the sub-folder watches it too: a file added there is seen in turn.
    QTRY_VERIFY(lib.watcher()->watchedCount() >= 2);
    QVERIFY(writeWav(t.music.filePath(u"later/epsilon.wav"_s), 4800));
    QTRY_COMPARE_WITH_TIMEOUT(lib.tracks()->count(), 5, 8000);
}

void TestLibraryController::turningTheWatchOffStopsFollowing() {
    ThreeTracks t;
    LibraryController& lib = *t.f.library;
    lib.watcher()->setTiming(100, 1000);
    QTRY_VERIFY(lib.watcher()->watchedCount() >= 1);

    QSignalSpy changed(&lib, &LibraryController::watchingChanged);
    lib.setWatching(false);
    QVERIFY(!lib.watching());
    QCOMPARE(changed.count(), 1);
    QCOMPARE(lib.watcher()->watchedCount(), 0);
    QVERIFY(writeWav(t.music.filePath(u"unseen.wav"_s), 4000));
    QTest::qWait(700);
    QCOMPARE(lib.tracks()->count(), 3); // nobody looked

    // Turning it on again looks at the folders at once: what came meanwhile is found.
    lib.setWatching(true);
    QTRY_COMPARE_WITH_TIMEOUT(lib.tracks()->count(), 4, 8000);
    QTRY_VERIFY(lib.watcher()->watchedCount() >= 1);
}

void TestLibraryController::aFileThatLeavesIsListedAsMissingAndCanBeForgotten() {
    ThreeTracks t;
    LibraryController& lib = *t.f.library;
    QCOMPARE(t.viewRow(u"missing"_s), -1); // nothing is missing: no such place in the list

    QVERIFY(QFile::remove(t.music.filePath(u"beta.wav"_s)));
    lib.rescanAll();
    QTRY_VERIFY(t.viewRow(u"missing"_s) >= 0);
    QTRY_COMPARE(lib.tracks()->count(), 2);
    QCOMPARE(lib.sources()->entry(t.viewRow(u"missing"_s)).count, 1);

    lib.selectSource(t.viewRow(u"missing"_s));
    QCOMPARE(lib.viewKey(), u"missing"_s);
    QCOMPARE(lib.statKind(), u"path"_s); // the table says where each file was
    QCOMPARE(titlesOf(*lib.tracks()), QStringList{u"beta"_s});
    QCOMPARE(lib.tracks()->data(lib.tracks()->index(0), LibraryTrackModel::PathRole).toString(),
             t.pathOf(u"beta.wav"_s));
    // The file is not there: neither playing nor queueing does anything.
    QVERIFY(!lib.playSelected());
    QCOMPARE(lib.addSelected(), 0);

    QSignalSpy forgotten(&lib, &LibraryController::missingForgotten);
    lib.forgetSelected(); // nothing selected: every listed track
    QTRY_COMPARE(forgotten.count(), 1);
    QCOMPARE(forgotten.first().first().toInt(), 1);
    // The view has nothing left and leaves the list; the choice falls back to all music.
    QTRY_COMPARE(t.viewRow(u"missing"_s), -1);
    QCOMPARE(lib.viewKey(), QString());
    QCOMPARE(lib.sourceRow(), 0);
    QCOMPARE(lib.tracks()->count(), 2);

    // Anywhere else it does nothing (a live track is never forgotten).
    lib.forgetSelected();
    QTest::qWait(200);
    QCOMPARE(lib.tracks()->count(), 2);
}

void TestLibraryController::theDuplicatesViewListsTheCopiesWithTheirPlace() {
    Fixture f;
    {
        LibraryDatabase db;
        QVERIFY(db.open(f.dbPath));
        QSqlQuery query(db.database());
        QVERIFY(query.exec(u"INSERT INTO folders(id, path, added_at) VALUES (1, '/nowhere', 1)"_s));
        const struct {
            const char* path;
            const char* title;
            const char* artist;
            int durationMs;
        } rows[] = {
            {"/nowhere/a/Bohemian.mp3", "Bohemian Rhapsody", "Queen", 354000},
            {"/nowhere/b/Bohemian.flac", "bohemian rhapsody", "QUEEN", 354900},
            {"/nowhere/c/Bohemian live.mp3", "Bohemian Rhapsody", "Queen", 421000}, // another take
            {"/nowhere/a/Fernando.mp3", "Fernando", "Abba", 250000},
        };
        for (const auto& row : rows) {
            query.prepare(
                u"INSERT INTO tracks(folder_id, path, size_bytes, mtime_ms, title, artist,"
                " duration_ms, added_at) VALUES (1, ?, 1, 1, ?, ?, ?, 1)"_s);
            query.addBindValue(QString::fromUtf8(row.path));
            query.addBindValue(QString::fromUtf8(row.title));
            query.addBindValue(QString::fromUtf8(row.artist));
            query.addBindValue(row.durationMs);
            QVERIFY2(query.exec(), qPrintable(query.lastError().text()));
        }
    }
    f.makeLibrary();
    QVERIFY(f.library->available());
    f.library->start(); // the folder cannot be read: nothing changes
    LibraryController& lib = *f.library;
    const int row = lib.sources()->find(
        [](const LibraryEntry& e) { return e.kind == u"view"_s && e.key == u"duplicates"_s; });
    QVERIFY(row >= 0);
    QCOMPARE(lib.sources()->entry(row).count, 2); // the two copies, not the other take

    lib.selectSource(row);
    QCOMPARE(lib.viewKey(), u"duplicates"_s);
    QCOMPARE(lib.statKind(), u"path"_s);
    QCOMPARE(lib.tracks()->count(), 2);
    QCOMPARE(lib.tracks()->data(lib.tracks()->index(0), LibraryTrackModel::PathRole).toString(),
             u"/nowhere/a/Bohemian.mp3"_s);
    QCOMPARE(lib.tracks()->data(lib.tracks()->index(1), LibraryTrackModel::PathRole).toString(),
             u"/nowhere/b/Bohemian.flac"_s);
}

#pragma once

#include "library/FolderWatcher.h"
#include "library/LibraryDatabase.h"
#include "library/LibraryPlays.h"
#include "library/LibraryQuery.h"
#include "ui/LibraryModels.h"

#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QUrl>

#include <QtQml/qqmlregistration.h>

#include <memory>

class QJSEngine;
class QQmlEngine;

namespace pulse::library {
class LibraryScanner;
}

namespace pulse::ui {

class PlayerController;

/// The media library as the library module sees it (singleton `Library`, module `Pulse.Ui`).
///
/// It owns the background scanner (phase 8.2) and a connection of its own to the database, used
/// by the UI thread only to *read*: the folders, the artists, the albums and the tracks the module
/// lists, as models. What is listed follows three choices, each narrowing the next:
///
///     source (all music, a watched folder, or a smart view)  →  artist  →  album
///
/// The smart views — *Recently added*, *Most played*, *Never played*, *History* — are entries of
/// the sources list like the folders; choosing one lists its tracks (and its artists and albums) in
/// the view's own order, with an extra column (`statKind`: when added, how many plays, when last
/// played).
///
/// What the user types in the search box (`searchText`) narrows all three lists at once, to the
/// tracks whose title, artist, album, album artist or genre contain every typed word as the start
/// of a word, ignoring case and accents. It is applied a moment after the last keystroke
/// (`searchDelayMs`), within the chosen source or view; clearing it brings everything back.
///
/// The library also counts what is played: when the player has played a track of the library for
/// half its length (at most four minutes; 30 seconds when the length is unknown) the track's
/// `play_count`, `last_played_at` and a row of `play_history` are written (`PlayTracker`).
///
/// Choosing a row of the sources, Artist or Album list (`selectSource` / `selectArtist` /
/// `selectAlbum`, by row, 0 = "all") refreshes what is below it. The lists are reloaded when the
/// scanner reports that rows changed (at most twice a second, so that a long scan does not make the
/// lists flicker); a choice that no longer exists (its folder was removed, its last track went
/// away) falls back to "all".
///
/// Tracks are played or queued through the player: `playSelected` replaces the playlist by the
/// selected tracks (or by every listed track when nothing is selected) and starts it; `addSelected`
/// appends them.
///
/// The database is opened when the object is built. If that fails (`available` is false,
/// `errorString` says why) every operation is a no-op and the models stay empty.
class LibraryController : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Library)
    QML_SINGLETON

    /// The database is open. False when it could not be opened (driver missing, file unusable,
    /// written by a newer PULSE): the module then shows `errorString`.
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY availableChanged)
    /// A scan is queued or running; `scanSeen` is how many audio files the running one has found.
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)
    Q_PROPERTY(int scanSeen READ scanSeen NOTIFY scanProgressChanged)
    /// At least one folder is watched.
    Q_PROPERTY(bool hasFolders READ hasFolders NOTIFY foldersChanged)

    /// What the user typed in the search box. Setting it applies it after `searchDelayMs`.
    Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY searchTextChanged)
    /// A search is applied (the typed text holds at least one word): the lists are narrowed.
    Q_PROPERTY(bool searching READ searching NOTIFY searchChanged)
    /// The smart view chosen: "" (none), "recent", "most", "never", "history", "duplicates" or
    /// "missing".
    Q_PROPERTY(QString view READ viewKey NOTIFY selectionChanged)
    /// What the track table's extra column shows in this view: "" (nothing: no extra column),
    /// "added", "plays" or "played" (the `stat` role), or "path" (the `path` role).
    Q_PROPERTY(QString statKind READ statKind NOTIFY selectionChanged)

    /// The watched folders are followed while PULSE runs (a file that appears, goes or moves is
    /// picked up after a quiet moment). `watchLimited`: the system would not let every directory
    /// be watched (its limit); the rest is only seen by a rescan.
    Q_PROPERTY(bool watching READ watching WRITE setWatching NOTIFY watchingChanged)
    Q_PROPERTY(bool watchLimited READ watchLimited NOTIFY watchingChanged)

    Q_PROPERTY(pulse::ui::LibraryEntryModel* sources READ sources CONSTANT)
    Q_PROPERTY(pulse::ui::LibraryEntryModel* artists READ artists CONSTANT)
    Q_PROPERTY(pulse::ui::LibraryEntryModel* albums READ albums CONSTANT)
    Q_PROPERTY(pulse::ui::LibraryTrackModel* tracks READ tracks CONSTANT)

    /// The row chosen in each list (0 = "all"), and the watched folder behind the source (0 = all
    /// music).
    Q_PROPERTY(int sourceRow READ sourceRow NOTIFY selectionChanged)
    Q_PROPERTY(int artistRow READ artistRow NOTIFY selectionChanged)
    Q_PROPERTY(int albumRow READ albumRow NOTIFY selectionChanged)
    Q_PROPERTY(qint64 folderId READ folderId NOTIFY selectionChanged)
    /// The name of that folder (its last path component); empty for "all music".
    Q_PROPERTY(QString folderName READ folderName NOTIFY selectionChanged)

public:
    /// @param databasePath the library file (`LibraryDatabase::defaultPath()`).
    explicit LibraryController(PlayerController& player, const QString& databasePath,
                               QObject* parent = nullptr);
    ~LibraryController() override;

    /// Singleton factory used by the QML engine: returns the application instance.
    static LibraryController* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    /// Loads the lists and starts an incremental scan of every watched folder (cheap when nothing
    /// changed). Called once, when the application is up.
    void start();

    [[nodiscard]] bool available() const { return m_available; }
    [[nodiscard]] QString errorString() const { return m_error; }
    [[nodiscard]] bool scanning() const { return m_scanning; }
    [[nodiscard]] int scanSeen() const { return m_scanSeen; }
    [[nodiscard]] bool hasFolders() const { return m_folderCount > 0; }
    [[nodiscard]] LibraryEntryModel* sources() { return &m_sources; }
    [[nodiscard]] LibraryEntryModel* artists() { return &m_artists; }
    [[nodiscard]] LibraryEntryModel* albums() { return &m_albums; }
    [[nodiscard]] LibraryTrackModel* tracks() { return &m_tracks; }
    [[nodiscard]] int sourceRow() const { return m_sourceRow; }
    [[nodiscard]] int artistRow() const { return m_artistRow; }
    [[nodiscard]] int albumRow() const { return m_albumRow; }
    [[nodiscard]] qint64 folderId() const { return m_folderId; }
    [[nodiscard]] QString folderName() const;
    [[nodiscard]] QString searchText() const { return m_searchText; }
    [[nodiscard]] bool searching() const;
    [[nodiscard]] QString viewKey() const;
    [[nodiscard]] QString statKind() const;
    void setSearchText(const QString& text);
    [[nodiscard]] bool watching() const { return m_watcher.enabled(); }
    [[nodiscard]] bool watchLimited() const { return m_watcher.limited(); }
    /// Turning it on scans every folder again: what happened while it was off is not known.
    void setWatching(bool watching);
    /// The folder watcher (for tests, which set its timing).
    [[nodiscard]] pulse::library::FolderWatcher* watcher() { return &m_watcher; }

    /// How long after the last keystroke the search is run (ms).
    static constexpr int searchDelayMs = 150;

    /// The scanner (for tests that wait for it); null when the database is unavailable.
    [[nodiscard]] pulse::library::LibraryScanner* scanner() { return m_scanner.get(); }

    /// Picks a row of the sources / Artist / Album list (0 = "all"; a row out of range is
    /// ignored). Choosing a source resets the artist and the album, choosing an artist resets the
    /// album.
    Q_INVOKABLE void selectSource(int row);
    Q_INVOKABLE void selectArtist(int row);
    Q_INVOKABLE void selectAlbum(int row);

    /// Starts watching a folder (a `file:` URL or a plain path) and scans it. The answer is
    /// `folderNotice`.
    Q_INVOKABLE void addFolder(const QUrl& folder);
    /// Stops watching folder @p id: its tracks leave the library (the files are not touched).
    Q_INVOKABLE void removeFolder(qint64 id);
    /// Incremental scan of every watched folder.
    Q_INVOKABLE void rescanAll();
    /// Stops the scan that runs (what it already read is kept).
    Q_INVOKABLE void cancelScan();

    /// Replaces the playlist by the selected tracks (every listed track when none is selected) and
    /// plays the first. False when there is nothing to play or the player refuses.
    Q_INVOKABLE bool playSelected();
    /// Appends the selected tracks (every listed track when none is selected) to the playlist.
    /// Returns how many were added.
    Q_INVOKABLE int addSelected();

    /// Forgets the selected tracks of the *Missing* view (every listed one when none is selected):
    /// their rows and play history are deleted. Nothing happens in any other view. The answer is
    /// `missingForgotten`.
    Q_INVOKABLE void forgetSelected();

    /// Counts one play of the track stored under @p path now (what `PlayTracker` triggers; public
    /// for tests). False when the library does not hold it.
    bool recordPlay(const QString& path);

signals:
    void availableChanged();
    void searchTextChanged();
    /// The search that is applied changed (the typed text is `searchText`, applied a moment later).
    void searchChanged();
    /// A play was counted for the track at @p path.
    void playRecorded(const QString& path);
    void scanningChanged();
    void scanProgressChanged();
    void foldersChanged();
    void watchingChanged();
    /// How many tracks `forgetSelected()` deleted (-1: the database refused).
    void missingForgotten(int count);
    void selectionChanged();
    /// Something about a folder the user should be told. @p kind: "added" (new folder; @p path
    /// is it, @p merged the folders it absorbed), "alreadyWatched", "covered" (@p path is the
    /// watched folder that already contains it), "notAFolder", "unreadable" (a scan could not
    /// read it), "error" (the database refused).
    void folderNotice(const QString& kind, const QString& path, int merged);

private:
    /// @p withDuplicates false keeps the last count of duplicates (a play cannot change it).
    void reloadFolders(bool withDuplicates = true);
    void reloadArtists();
    void reloadAlbums();
    void reloadTracks();
    void reloadAll();
    void scheduleReload();
    void applySearch();
    /// Adds the listening time since the last call to the tracker, and counts the play if that
    /// made the track reach its threshold.
    void flushListening();
    void onPlayerMediaChanged();
    void onPlayerStateChanged();
    /// The filter of the current choices (artist and album included only if chosen).
    [[nodiscard]] pulse::library::LibraryFilter filter() const;
    /// `filter()` for the track table: an album picked while "all artists" is chosen belongs to
    /// its own artist (two artists may have a "Greatest Hits").
    [[nodiscard]] pulse::library::LibraryFilter trackFilter() const;
    void setScanning(bool scanning);
    void markUnavailable(const QString& message);
    QStringList chosenPaths() const;

    PlayerController& m_player;
    pulse::library::LibraryDatabase m_db;
    std::unique_ptr<pulse::library::LibraryScanner> m_scanner;
    bool m_available = false;
    QString m_error;
    bool m_scanning = false;
    int m_scanSeen = 0;
    int m_folderCount = 0;
    int m_duplicateCount = 0;
    pulse::library::FolderWatcher m_watcher;
    pulse::library::LibraryView m_view = pulse::library::LibraryView::None;
    QString m_searchText; ///< what the box says
    QString m_search;     ///< what the lists are narrowed by (the box's text, a moment later)
    QTimer m_searchTimer;

    pulse::library::PlayTracker m_tracker;
    QTimer m_listenTimer; ///< runs while a track plays: feeds the tracker the time that went by
    QElapsedTimer m_listenClock;

    LibraryEntryModel m_sources;
    LibraryEntryModel m_artists;
    LibraryEntryModel m_albums;
    LibraryTrackModel m_tracks;

    // The choices. Artist and album are the names the lists filter by, not rows (rows move when
    // the lists are reloaded).
    qint64 m_folderId = 0;
    bool m_anyArtist = true;
    QString m_artist;
    bool m_anyAlbum = true;
    QString m_album;
    QString m_albumArtist; ///< the artist of the chosen album (an album is "by" someone)
    int m_sourceRow = 0;
    int m_artistRow = 0;
    int m_albumRow = 0;

    QTimer m_reloadTimer; ///< single shot: coalesces the reloads asked for during a scan
};

} // namespace pulse::ui

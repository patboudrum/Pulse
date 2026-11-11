#pragma once

#include "library/LibraryDatabase.h"
#include "library/LibraryQuery.h"
#include "ui/LibraryModels.h"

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
///     source (all music, or one watched folder)  →  artist  →  album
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

signals:
    void availableChanged();
    void scanningChanged();
    void scanProgressChanged();
    void foldersChanged();
    void selectionChanged();
    /// Something about a folder the user should be told. @p kind: "added" (new folder; @p path
    /// is it, @p merged the folders it absorbed), "alreadyWatched", "covered" (@p path is the
    /// watched folder that already contains it), "notAFolder", "unreadable" (a scan could not
    /// read it), "error" (the database refused).
    void folderNotice(const QString& kind, const QString& path, int merged);

private:
    void reloadFolders();
    void reloadArtists();
    void reloadAlbums();
    void reloadTracks();
    void reloadAll();
    void scheduleReload();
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

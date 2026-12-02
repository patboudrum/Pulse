#include "ui/LibraryController.h"

#include "core/MemoryTrim.h"
#include "library/LibraryFolders.h"
#include "library/LibraryScanner.h"
#include "ui/PlayerController.h"

#include <QDateTime>
#include <QDir>
#include <QJSEngine>
#include <QSet>

#include <algorithm>

using namespace Qt::StringLiterals;
using pulse::library::AddFolderStatus;
using pulse::library::LibraryFilter;
using pulse::library::LibraryView;

namespace pulse::ui {

namespace {

LibraryController* g_instance = nullptr;

/// How long reloads asked for during a scan are held back: a scan reports every batch, and the
/// lists should not be rebuilt twenty times a second.
constexpr int kReloadDelayMs = 500;
/// After a scan, how long before the memory it freed is handed back to the system.
constexpr int kTrimDelayMs = 2000;

/// How often the time spent playing is added up (a play is counted within this of its threshold).
constexpr int kListenTickMs = 250;

/// The sources-list key of each smart view (the model's `key` for the entry; also `Library.view`).
QString viewKeyOf(LibraryView view) {
    switch (view) {
    case LibraryView::RecentlyAdded:
        return u"recent"_s;
    case LibraryView::MostPlayed:
        return u"most"_s;
    case LibraryView::NeverPlayed:
        return u"never"_s;
    case LibraryView::History:
        return u"history"_s;
    case LibraryView::Duplicates:
        return u"duplicates"_s;
    case LibraryView::Missing:
        return u"missing"_s;
    case LibraryView::None:
        break;
    }
    return {};
}

LibraryView viewOfKey(const QString& key) {
    for (const LibraryView view :
         {LibraryView::RecentlyAdded, LibraryView::MostPlayed, LibraryView::NeverPlayed,
          LibraryView::History, LibraryView::Duplicates, LibraryView::Missing}) {
        if (viewKeyOf(view) == key) {
            return view;
        }
    }
    return LibraryView::None;
}

/// Whether what a view lists changes when a track is played.
bool followsPlays(LibraryView view) {
    return view == LibraryView::MostPlayed || view == LibraryView::NeverPlayed ||
           view == LibraryView::History;
}

QString folderLabel(const QString& path) {
    const QString name = QDir(path).dirName();
    return name.isEmpty() ? path : name; // a root ("/", "C:/") has no name
}

} // namespace

LibraryController::LibraryController(PlayerController& player, const QString& databasePath,
                                     QObject* parent)
    : QObject(parent), m_player(player) {
    g_instance = this;
    m_reloadTimer.setSingleShot(true);
    m_reloadTimer.setInterval(kReloadDelayMs);
    connect(&m_reloadTimer, &QTimer::timeout, this, &LibraryController::reloadAll);
    m_searchTimer.setSingleShot(true);
    m_searchTimer.setInterval(searchDelayMs);
    connect(&m_searchTimer, &QTimer::timeout, this, &LibraryController::applySearch);
    m_listenTimer.setInterval(kListenTickMs);
    connect(&m_listenTimer, &QTimer::timeout, this, &LibraryController::flushListening);

    if (databasePath.isEmpty()) {
        m_error = tr("No data folder is available for the library.");
        return;
    }
    if (!m_db.open(databasePath)) {
        m_error = m_db.errorString();
        return;
    }
    m_available = true;

    // Counting plays: what the player loads and whether it is playing.
    connect(&m_player, &PlayerController::mediaChanged, this,
            &LibraryController::onPlayerMediaChanged);
    connect(&m_player, &PlayerController::stateChanged, this,
            &LibraryController::onPlayerStateChanged);

    m_scanner = std::make_unique<pulse::library::LibraryScanner>(databasePath);
    auto* scanner = m_scanner.get();

    // Following the folders: what the watcher hears becomes a scan of that folder; what a scan
    // walked becomes what is watched.
    connect(&m_watcher, &pulse::library::FolderWatcher::folderChanged, this,
            [this](qint64 id) { m_scanner->rescanFolder(id); });
    connect(&m_watcher, &pulse::library::FolderWatcher::limitedChanged, this,
            &LibraryController::watchingChanged);
    connect(scanner, &pulse::library::LibraryScanner::started, this, [this] {
        m_scanSeen = 0;
        emit scanProgressChanged();
        setScanning(true);
    });
    connect(scanner, &pulse::library::LibraryScanner::finished, this, [this] {
        setScanning(false);
        m_reloadTimer.stop();
        reloadAll(); // the lists are final now: counts, scan dates
        // The scan held every path and tag it met: once the queued results have been dealt with,
        // give what it freed back to the system.
        QTimer::singleShot(kTrimDelayMs, this, [] { pulse::core::releaseFreedMemory(); });
    });
    connect(scanner, &pulse::library::LibraryScanner::progress, this,
            [this](const pulse::library::ScanSummary& summary) {
                if (summary.seen != m_scanSeen) {
                    m_scanSeen = summary.seen;
                    emit scanProgressChanged();
                }
            });
    connect(scanner, &pulse::library::LibraryScanner::folderScanned, this,
            [this](const pulse::library::ScanSummary& summary) {
                if (!summary.error.isEmpty()) {
                    emit folderNotice(u"unreadable"_s, summary.folder, 0);
                } else if (!summary.cancelled && !summary.directories.isEmpty()) {
                    m_watcher.setDirectories(summary.folderId, summary.directories);
                }
            });
    connect(scanner, &pulse::library::LibraryScanner::missingForgotten, this,
            &LibraryController::missingForgotten);
    connect(scanner, &pulse::library::LibraryScanner::folderAdded, this,
            [this](const pulse::library::AddFolderResult& result) {
                switch (result.status) {
                case AddFolderStatus::Added:
                    reloadFolders(); // the folder is in the tree at once, empty until scanned
                    emit folderNotice(u"added"_s, result.path, result.merged);
                    break;
                case AddFolderStatus::AlreadyWatched:
                    emit folderNotice(u"alreadyWatched"_s, result.path, 0);
                    break;
                case AddFolderStatus::Covered: {
                    QString covering = result.path;
                    for (const auto& folder : pulse::library::queryFolders(m_db.database())) {
                        if (folder.id == result.id) {
                            covering = folder.path;
                        }
                    }
                    emit folderNotice(u"covered"_s, covering, 0);
                    break;
                }
                case AddFolderStatus::NotAFolder:
                    emit folderNotice(u"notAFolder"_s, result.path, 0);
                    break;
                case AddFolderStatus::DatabaseError:
                    emit folderNotice(u"error"_s, result.message, 0);
                    break;
                }
            });
    connect(scanner, &pulse::library::LibraryScanner::folderRemoved, this,
            [this](qint64 /*id*/, bool ok) {
                if (ok) {
                    m_reloadTimer.stop();
                    reloadAll();
                } else {
                    emit folderNotice(u"error"_s, QString(), 0);
                }
            });
    connect(scanner, &pulse::library::LibraryScanner::libraryChanged, this,
            &LibraryController::scheduleReload);
    connect(scanner, &pulse::library::LibraryScanner::unavailable, this,
            &LibraryController::markUnavailable);
}

LibraryController::~LibraryController() {
    if (g_instance == this) {
        g_instance = nullptr;
    }
    // The scanner stops its worker and closes the worker's connection; the models and the UI
    // connection go after it (member order).
    m_scanner.reset();
}

LibraryController* LibraryController::create(QQmlEngine* /*qmlEngine*/, QJSEngine* /*jsEngine*/) {
    if (g_instance != nullptr) {
        QJSEngine::setObjectOwnership(g_instance, QJSEngine::CppOwnership);
    }
    return g_instance;
}

QString LibraryController::folderName() const {
    return m_folderId == 0 ? QString() : m_sources.entry(m_sourceRow).label;
}

bool LibraryController::searching() const {
    return pulse::library::hasSearchTerms(m_search);
}

QString LibraryController::viewKey() const {
    return viewKeyOf(m_view);
}

QString LibraryController::statKind() const {
    switch (pulse::library::viewStat(m_view)) {
    case pulse::library::ViewStat::Added:
        return u"added"_s;
    case pulse::library::ViewStat::Plays:
        return u"plays"_s;
    case pulse::library::ViewStat::LastPlayed:
        return u"played"_s;
    case pulse::library::ViewStat::Path:
        return u"path"_s;
    case pulse::library::ViewStat::None:
        break;
    }
    return {};
}

void LibraryController::start() {
    if (!m_available) {
        return;
    }
    reloadAll();
    m_scanner->rescanAll();
}

void LibraryController::markUnavailable(const QString& message) {
    if (!m_available) {
        return;
    }
    m_available = false;
    m_error = message;
    m_sources.setEntries({});
    m_artists.setEntries({});
    m_albums.setEntries({});
    m_tracks.setTracks({});
    emit availableChanged();
}

void LibraryController::setScanning(bool scanning) {
    if (scanning != m_scanning) {
        m_scanning = scanning;
        emit scanningChanged();
    }
}

// --- the lists ---------------------------------------------------------------------------------

LibraryFilter LibraryController::filter() const {
    LibraryFilter f;
    f.folderId = m_folderId;
    f.view = m_view;
    f.search = m_search;
    f.anyArtist = m_anyArtist;
    f.artist = m_artist;
    f.anyAlbum = m_anyAlbum;
    f.album = m_album;
    return f;
}

LibraryFilter LibraryController::trackFilter() const {
    LibraryFilter f = filter();
    if (!f.anyAlbum && f.anyArtist) {
        f.anyArtist = false;
        f.artist = m_albumArtist;
    }
    return f;
}

void LibraryController::reloadFolders(bool withDuplicates) {
    const QList<pulse::library::FolderRow> folders = pulse::library::queryFolders(m_db.database());
    const bool hadFolders = m_folderCount > 0;
    m_folderCount = static_cast<int>(folders.size());
    QList<qint64> folderIds;
    for (const auto& folder : folders) {
        folderIds.append(folder.id);
    }
    m_watcher.retainFolders(folderIds); // a removed folder is no longer followed

    std::vector<LibraryEntry> entries;
    LibraryEntry all;
    all.kind = u"all"_s;
    entries.push_back(all);
    int total = 0;
    for (const auto& folder : folders) {
        LibraryEntry entry;
        entry.label = folderLabel(folder.path);
        entry.key = folder.path;
        entry.detail = folder.path;
        entry.id = folder.id;
        entry.count = folder.tracks;
        total += folder.tracks;
        entries.push_back(entry);
    }
    entries.front().count = total;

    // The smart views follow the folders.
    const pulse::library::ViewCounts counts =
        pulse::library::queryViewCounts(m_db.database(), withDuplicates);
    if (withDuplicates) {
        m_duplicateCount = counts.duplicates;
    }
    // *Duplicates* is always there (an empty answer is an answer); *Missing* only while a file is
    // missing: it is an exception, not a place to go.
    std::vector<std::pair<LibraryView, int>> views = {
        {LibraryView::RecentlyAdded, counts.recentlyAdded},
        {LibraryView::MostPlayed, counts.mostPlayed},
        {LibraryView::NeverPlayed, counts.neverPlayed},
        {LibraryView::History, counts.history},
        {LibraryView::Duplicates, m_duplicateCount},
    };
    if (counts.missing > 0) {
        views.emplace_back(LibraryView::Missing, counts.missing);
    }
    if (m_view == LibraryView::Missing && counts.missing == 0) {
        m_view = LibraryView::None; // the last missing track was forgotten, or came back
    }
    for (const auto& [view, count] : views) {
        LibraryEntry entry;
        entry.kind = u"view"_s;
        entry.key = viewKeyOf(view);
        entry.count = count;
        entries.push_back(entry);
    }

    const bool known =
        m_folderId == 0 || std::any_of(folders.begin(), folders.end(),
                                       [this](const auto& f) { return f.id == m_folderId; });
    if (!known) {
        m_folderId = 0; // the folder was removed
    }
    m_sources.setEntries(std::move(entries));
    m_sourceRow = std::max(0, m_sources.find([this](const LibraryEntry& e) {
        if (m_view != LibraryView::None) {
            return e.kind == u"view" && e.key == viewKeyOf(m_view);
        }
        return m_folderId == 0 ? e.kind == u"all" : (e.kind == u"item" && e.id == m_folderId);
    }));
    if (hadFolders != (m_folderCount > 0)) {
        emit foldersChanged();
    }
}

void LibraryController::reloadArtists() {
    const QList<pulse::library::ArtistRow> rows =
        pulse::library::queryArtists(m_db.database(), filter());
    std::vector<LibraryEntry> entries;
    LibraryEntry all;
    all.kind = u"all"_s;
    entries.push_back(all);
    int total = 0;
    for (const auto& row : rows) {
        LibraryEntry entry;
        entry.kind = row.name.isEmpty() ? u"unknown"_s : u"item"_s;
        entry.label = row.name;
        entry.key = row.name;
        entry.count = row.tracks;
        entry.extra = row.albums;
        total += row.tracks;
        entries.push_back(entry);
    }
    entries.front().count = total;
    m_artists.setEntries(std::move(entries));

    m_artistRow = 0;
    if (!m_anyArtist) {
        const int row = m_artists.find(
            [this](const LibraryEntry& e) { return e.kind != u"all" && e.key == m_artist; });
        if (row < 0) { // its last track went away (or the folder changed)
            m_anyArtist = true;
            m_artist.clear();
            m_anyAlbum = true;
            m_album.clear();
        } else {
            m_artistRow = row;
        }
    }
}

void LibraryController::reloadAlbums() {
    const QList<pulse::library::AlbumRow> rows =
        pulse::library::queryAlbums(m_db.database(), filter());
    std::vector<LibraryEntry> entries;
    LibraryEntry all;
    all.kind = u"all"_s;
    entries.push_back(all);
    int total = 0;
    for (const auto& row : rows) {
        LibraryEntry entry;
        entry.kind = row.album.isEmpty() ? u"unknown"_s : u"item"_s;
        entry.label = row.album;
        entry.key = row.album;
        entry.detail = row.artist;
        entry.count = row.tracks;
        entry.year = row.year;
        total += row.tracks;
        entries.push_back(entry);
    }
    entries.front().count = total;
    m_albums.setEntries(std::move(entries));

    m_albumRow = 0;
    if (!m_anyAlbum) {
        const int row = m_albums.find([this](const LibraryEntry& e) {
            return e.kind != u"all" && e.key.compare(m_album, Qt::CaseInsensitive) == 0 &&
                   (!m_anyArtist || e.detail.compare(m_albumArtist, Qt::CaseInsensitive) == 0);
        });
        if (row < 0) {
            m_anyAlbum = true;
            m_album.clear();
        } else {
            m_albumRow = row;
        }
    }
}

void LibraryController::reloadTracks() {
    m_tracks.setTracks(pulse::library::queryTracks(m_db.database(), trackFilter()));
}

void LibraryController::reloadAll() {
    if (!m_available) {
        return;
    }
    reloadFolders();
    reloadArtists();
    reloadAlbums();
    reloadTracks();
    emit selectionChanged();
}

void LibraryController::scheduleReload() {
    if (!m_reloadTimer.isActive()) {
        m_reloadTimer.start();
    }
}

// --- choices -----------------------------------------------------------------------------------

void LibraryController::selectSource(int row) {
    if (!m_available || row < 0 || row >= m_sources.count()) {
        return;
    }
    const LibraryEntry& entry = m_sources.entry(row);
    // A view lists tracks of the whole library, a folder only its own.
    m_view = entry.kind == u"view" ? viewOfKey(entry.key) : LibraryView::None;
    m_folderId = entry.kind == u"item" ? entry.id : 0;
    m_sourceRow = row;
    m_anyArtist = true;
    m_artist.clear();
    m_anyAlbum = true;
    m_album.clear();
    m_albumArtist.clear();
    reloadArtists();
    reloadAlbums();
    reloadTracks();
    emit selectionChanged();
}

void LibraryController::selectArtist(int row) {
    if (!m_available || row < 0 || row >= m_artists.count()) {
        return;
    }
    const LibraryEntry& entry = m_artists.entry(row);
    m_anyArtist = entry.kind == u"all";
    m_artist = m_anyArtist ? QString() : entry.key;
    m_artistRow = row;
    m_anyAlbum = true;
    m_album.clear();
    m_albumArtist.clear();
    reloadAlbums();
    reloadTracks();
    emit selectionChanged();
}

void LibraryController::selectAlbum(int row) {
    if (!m_available || row < 0 || row >= m_albums.count()) {
        return;
    }
    const LibraryEntry& entry = m_albums.entry(row);
    m_anyAlbum = entry.kind == u"all";
    m_album = m_anyAlbum ? QString() : entry.key;
    m_albumArtist = m_anyAlbum ? QString() : entry.detail;
    m_albumRow = row;
    reloadTracks();
    emit selectionChanged();
}

// --- search ------------------------------------------------------------------------------------

void LibraryController::setSearchText(const QString& text) {
    if (text == m_searchText) {
        return;
    }
    m_searchText = text;
    emit searchTextChanged();
    if (!m_available) {
        return;
    }
    // Typing is applied once it pauses; clearing the box needs no waiting.
    if (text.isEmpty()) {
        m_searchTimer.stop();
        applySearch();
    } else {
        m_searchTimer.start();
    }
}

void LibraryController::applySearch() {
    if (!m_available || m_searchText == m_search) {
        return;
    }
    m_search = m_searchText;
    reloadArtists();
    reloadAlbums();
    reloadTracks();
    emit selectionChanged();
    emit searchChanged();
}

// --- folders -----------------------------------------------------------------------------------

void LibraryController::addFolder(const QUrl& folder) {
    if (!m_available) {
        return;
    }
    const QString path = folder.isLocalFile() ? folder.toLocalFile() : folder.toString();
    if (path.isEmpty()) {
        return;
    }
    m_scanner->addFolder(path);
}

void LibraryController::removeFolder(qint64 id) {
    if (m_available && id != 0) {
        m_scanner->removeFolder(id);
    }
}

void LibraryController::rescanAll() {
    if (m_available) {
        m_scanner->rescanAll();
    }
}

void LibraryController::setWatching(bool watching) {
    if (watching == m_watcher.enabled()) {
        return;
    }
    m_watcher.setEnabled(watching);
    emit watchingChanged();
    if (watching && m_available) {
        m_scanner->rescanAll(); // what happened while it was off is unknown
    }
}

void LibraryController::forgetSelected() {
    if (!m_available || m_view != LibraryView::Missing) {
        return;
    }
    m_scanner->forgetMissing(chosenPaths());
}

void LibraryController::cancelScan() {
    if (m_available) {
        m_scanner->cancel();
    }
}

// --- counting plays ----------------------------------------------------------------------------

void LibraryController::onPlayerMediaChanged() {
    flushListening(); // the time so far belongs to the track that is leaving
    const QString source = m_player.source();
    m_tracker.trackLoaded(source.isEmpty() ? QString() : pulse::library::libraryPathOf(source),
                          static_cast<qint64>(m_player.duration() * 1000.0));
}

void LibraryController::onPlayerStateChanged() {
    flushListening();
    const bool playing = m_player.state() == PlayerController::Playing;
    m_tracker.setPlaying(playing);
    if (playing) {
        m_listenClock.restart();
        m_listenTimer.start();
    } else {
        m_listenTimer.stop();
    }
}

void LibraryController::flushListening() {
    if (!m_listenTimer.isActive()) {
        return;
    }
    const qint64 elapsed = m_listenClock.restart();
    if (const auto path = m_tracker.advance(elapsed)) {
        recordPlay(*path);
    }
}

bool LibraryController::recordPlay(const QString& path) {
    if (!m_available ||
        !pulse::library::recordPlay(m_db.database(), path, QDateTime::currentMSecsSinceEpoch())) {
        return false;
    }
    emit playRecorded(path);
    if (followsPlays(m_view)) {
        scheduleReload(); // the track may enter or leave the list, or move in it
    } else {
        reloadFolders(false); // only the counts next to the smart views changed
    }
    return true;
}

// --- playing -----------------------------------------------------------------------------------

QStringList LibraryController::chosenPaths() const {
    const QList<int> selected = m_tracks.selectedRows();
    return selected.isEmpty() ? m_tracks.allPaths() : m_tracks.pathsOf(selected);
}

bool LibraryController::playSelected() {
    if (m_view == LibraryView::Missing) {
        return false; // the files are not there
    }
    const QStringList paths = chosenPaths();
    if (paths.isEmpty()) {
        return false;
    }
    QList<QUrl> urls;
    urls.reserve(paths.size());
    for (const QString& path : paths) {
        urls.append(QUrl::fromLocalFile(path));
    }
    return m_player.openMedia(urls);
}

int LibraryController::addSelected() {
    if (m_view == LibraryView::Missing) {
        return 0;
    }
    const QStringList paths = chosenPaths();
    if (paths.isEmpty()) {
        return 0;
    }
    QList<QUrl> urls;
    urls.reserve(paths.size());
    for (const QString& path : paths) {
        urls.append(QUrl::fromLocalFile(path));
    }
    return m_player.addMedia(urls);
}

} // namespace pulse::ui

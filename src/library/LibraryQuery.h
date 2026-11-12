#pragma once

#include <QList>
#include <QSqlDatabase>
#include <QString>

namespace pulse::library {

/// A "smart view": a ready-made selection of the library that follows what the user listens to.
/// Each picks from the tracks of `LibraryFilter::folderId` (every folder when 0).
enum class LibraryView {
    None,          ///< no view: every track
    RecentlyAdded, ///< the `kViewLimit` tracks added last, newest first
    MostPlayed,    ///< the `kViewLimit` most played tracks (played at least once), most first
    NeverPlayed,   ///< the tracks that were never played, in the order of a record collection
    History,       ///< the `kViewLimit` tracks played last, the latest first
    /// The tracks that have a twin: same title and artist (any case) and a length within
    /// `kDuplicateToleranceMs`, wherever they are in the library, the copies side by side. A track
    /// with no title is never a duplicate (nothing says what it is).
    Duplicates,
    /// The tracks whose file is gone (flagged `missing` by a scan): the only view that lists them.
    Missing,
};

/// How many tracks the ranking views (`RecentlyAdded`, `MostPlayed`, `History`) keep.
inline constexpr int kViewLimit = 200;

/// How far apart the lengths of two tracks may be for them to be the same recording (a re-encode
/// or a different tag block changes the length by a few milliseconds, a radio edit by far more).
inline constexpr qint64 kDuplicateToleranceMs = 2000;

/// What the extra column of the track table says, which depends on the view: when the track was
/// added, how many times it was played, when it was last played — or where the file is (`Path`:
/// the `path` role; the views of tracks that need telling apart by their file).
enum class ViewStat { None, Added, Plays, LastPlayed, Path };

[[nodiscard]] ViewStat viewStat(LibraryView view);

/// What the library module shows: every query below applies the same filter. Tracks flagged
/// `missing` (their file is gone) are not listed, except by the `Missing` view.
struct LibraryFilter {
    qint64 folderId = 0; ///< only the tracks of this watched folder; 0 = every folder
    LibraryView view = LibraryView::None;
    /// What the user typed in the search box ("" = no search). Only the tracks that match every
    /// word (as the start of a word, ignoring case and accents) in their title, artist, album,
    /// album artist or genre are listed — and counted by the artist and album lists.
    QString search;
    bool anyArtist = true; ///< false: only the artist named by `artist` ("" = unknown artist)
    QString artist;
    bool anyAlbum = true; ///< false: only the album named by `album` ("" = unknown album)
    QString album;
};

/// A watched folder and how many tracks it holds.
struct FolderRow {
    qint64 id = 0;
    QString path;
    int tracks = 0;
    qint64 lastScanAt = 0; ///< 0 = never scanned
};

/// An artist as the Artist pane groups them: the *album artist* when the tags give one (so that
/// a compilation is one entry, not one per performer), the track's artist otherwise. "" stands
/// for "no artist in the tags".
struct ArtistRow {
    QString name;
    int albums = 0; ///< distinct albums
    int tracks = 0;
};

/// An album (by the same grouping artist: two artists' "Greatest Hits" are two albums).
struct AlbumRow {
    QString artist; ///< the grouping artist (see `ArtistRow`)
    QString album;  ///< "" = tracks with no album tag
    int year = 0;   ///< the most recent year the tags give, 0 = none
    int tracks = 0;
};

struct TrackRow {
    qint64 id = 0;
    QString path;
    QString title; ///< never empty: the file name without extension when the tags have no title
    QString artist;
    QString album;
    int trackNo = 0;
    int discNo = 0;
    int year = 0;
    qint64 durationMs = 0;
    int bitrateKbps = 0;
    /// What `viewStat(view)` says: ms since the epoch (added / last played) or a play count; 0 when
    /// the view has none.
    qint64 stat = 0;
};

/// How many tracks each smart view holds (what the sources list shows next to its name).
struct ViewCounts {
    int recentlyAdded = 0;
    int mostPlayed = 0;
    int neverPlayed = 0;
    int history = 0;
    int duplicates = 0; ///< tracks that have a twin (both copies count)
    int missing = 0;    ///< tracks whose file is gone
};

/// The FTS5 `MATCH` expression for what the user typed: every word becomes a quoted prefix term
/// (`"que"*`), all of them required. Punctuation separates words ("AC/DC" is `"ac"* "dc"*`) and
/// nothing the user types can be taken for FTS syntax. Empty when there is no word to look for.
[[nodiscard]] QString searchExpression(const QString& text);

/// True when @p text holds at least one word to search for.
[[nodiscard]] inline bool hasSearchTerms(const QString& text) {
    return !searchExpression(text).isEmpty();
}

/// The watched folders with their track counts, in the order they were added.
[[nodiscard]] QList<FolderRow> queryFolders(QSqlDatabase db);

/// How many tracks each smart view holds (the other views leave missing tracks out). Finding the
/// duplicates is the dearest part (a self-join, tens of ms on 50 000 tracks): pass
/// @p withDuplicates false to skip it (`duplicates` is then 0).
[[nodiscard]] ViewCounts queryViewCounts(QSqlDatabase db, bool withDuplicates = true);

/// The artists of the tracks that match @p filter's folder (its artist and album are ignored: the
/// pane lists every artist so that another can be picked), sorted for the user's language
/// (`QCollator`, case-insensitive), "no artist" last.
[[nodiscard]] QList<ArtistRow> queryArtists(QSqlDatabase db, const LibraryFilter& filter);

/// The albums of the tracks that match @p filter's folder and artist (its album is ignored),
/// sorted by name (then by artist when several artists are listed), "no album" last.
[[nodiscard]] QList<AlbumRow> queryAlbums(QSqlDatabase db, const LibraryFilter& filter);

/// The tracks that match @p filter, in the order of a record collection: artist, album, disc,
/// track number, then title — or, for a ranking view, in the view's own order (newest first, most
/// played first, last played first). Names are compared with `QCollator` (accents, case: "Émile"
/// sorts with the E's), not with SQLite's ASCII-only folding.
[[nodiscard]] QList<TrackRow> queryTracks(QSqlDatabase db, const LibraryFilter& filter);

} // namespace pulse::library

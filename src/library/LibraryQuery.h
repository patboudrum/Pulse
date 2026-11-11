#pragma once

#include <QList>
#include <QSqlDatabase>
#include <QString>

namespace pulse::library {

/// What the library module shows: every query below applies the same filter. Tracks flagged
/// `missing` (their file is gone) are never listed.
struct LibraryFilter {
    qint64 folderId = 0;   ///< only the tracks of this watched folder; 0 = every folder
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
};

/// The watched folders with their track counts, in the order they were added.
[[nodiscard]] QList<FolderRow> queryFolders(QSqlDatabase db);

/// The artists of the tracks that match @p filter's folder (its artist and album are ignored: the
/// pane lists every artist so that another can be picked), sorted for the user's language
/// (`QCollator`, case-insensitive), "no artist" last.
[[nodiscard]] QList<ArtistRow> queryArtists(QSqlDatabase db, const LibraryFilter& filter);

/// The albums of the tracks that match @p filter's folder and artist (its album is ignored),
/// sorted by name (then by artist when several artists are listed), "no album" last.
[[nodiscard]] QList<AlbumRow> queryAlbums(QSqlDatabase db, const LibraryFilter& filter);

/// The tracks that match @p filter, in the order of a record collection: artist, album, disc,
/// track number, then title. Names are compared with `QCollator` (accents, case: "Émile" sorts
/// with the E's), not with SQLite's ASCII-only folding.
[[nodiscard]] QList<TrackRow> queryTracks(QSqlDatabase db, const LibraryFilter& filter);

} // namespace pulse::library

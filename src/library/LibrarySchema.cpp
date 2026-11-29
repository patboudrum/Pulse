#include "library/LibrarySchema.h"

using namespace Qt::StringLiterals;

namespace pulse::library {

namespace {

// Conventions of the schema:
//  - Times are milliseconds since the Unix epoch (UTC), as INTEGER. NULL means "never".
//  - An unknown tag is '' (text) or 0 (numbers), never NULL: grouping, sorting and comparing stay
//  simple.
//  - Text that the user sees and groups by (artist, album, …) is COLLATE NOCASE: "AC/DC" and
//  "ac/dc" are one
//    artist. SQLite folds ASCII only; the UI sorts and compares non-ASCII text with QCollator
//    (phase 8.3).
//  - Paths are the absolute, cleaned path as the scanner saw it, compared byte for byte (BINARY).
//
// Version 1 is the schema of phase 8.1, version 2 adds the full-text index of phase 8.4, version 3
// the index that duplicate detection of phase 8.5 looks tracks up by.
Migration schemaV1() {
    Migration step;
    step.version = 1;
    step.description = u"Initial schema: watched folders, tracks, play history"_s;
    step.statements = {
        // A root folder the user asked PULSE to watch.
        u"CREATE TABLE folders ("
        "  id           INTEGER PRIMARY KEY,"
        "  path         TEXT    NOT NULL UNIQUE,"
        "  added_at     INTEGER NOT NULL,"
        "  last_scan_at INTEGER"
        ")"_s,

        // One audio file. `mtime_ms` + `size_bytes` tell the incremental scan (8.2) whether the
        // tags must be
        // read again; `missing` is set when the file is no longer there (8.5) so that its play
        // history survives
        // an unplugged disk. Removing a folder removes its tracks, and with them their history.
        u"CREATE TABLE tracks ("
        "  id             INTEGER PRIMARY KEY,"
        "  folder_id      INTEGER NOT NULL REFERENCES folders(id) ON DELETE CASCADE,"
        "  path           TEXT    NOT NULL UNIQUE,"
        "  size_bytes     INTEGER NOT NULL,"
        "  mtime_ms       INTEGER NOT NULL,"
        "  title          TEXT    NOT NULL DEFAULT '' COLLATE NOCASE,"
        "  artist         TEXT    NOT NULL DEFAULT '' COLLATE NOCASE,"
        "  album          TEXT    NOT NULL DEFAULT '' COLLATE NOCASE,"
        "  album_artist   TEXT    NOT NULL DEFAULT '' COLLATE NOCASE,"
        "  genre          TEXT    NOT NULL DEFAULT '' COLLATE NOCASE,"
        "  track_no       INTEGER NOT NULL DEFAULT 0,"
        "  disc_no        INTEGER NOT NULL DEFAULT 0,"
        "  year           INTEGER NOT NULL DEFAULT 0,"
        "  duration_ms    INTEGER NOT NULL DEFAULT 0,"
        "  bitrate_kbps   INTEGER NOT NULL DEFAULT 0,"
        "  sample_rate_hz INTEGER NOT NULL DEFAULT 0,"
        "  channels       INTEGER NOT NULL DEFAULT 0,"
        "  added_at       INTEGER NOT NULL,"
        "  play_count     INTEGER NOT NULL DEFAULT 0,"
        "  last_played_at INTEGER,"
        "  missing        INTEGER NOT NULL DEFAULT 0 CHECK (missing IN (0, 1))"
        ")"_s,

        // The Artist → Album tree, the "recently added" / "most played" / "recently played" views,
        // and the
        // foreign key (without it, deleting a folder scans the whole table).
        u"CREATE INDEX idx_tracks_folder       ON tracks(folder_id)"_s,
        u"CREATE INDEX idx_tracks_artist_album ON tracks(artist, album)"_s,
        u"CREATE INDEX idx_tracks_albumartist  ON tracks(album_artist, album)"_s,
        u"CREATE INDEX idx_tracks_added        ON tracks(added_at DESC)"_s,
        u"CREATE INDEX idx_tracks_most_played  ON tracks(play_count DESC) WHERE play_count > 0"_s,
        u"CREATE INDEX idx_tracks_last_played  ON tracks(last_played_at DESC) WHERE last_played_at IS NOT NULL"_s,

        // Every time a track was played ("History" view); `tracks.play_count` / `last_played_at`
        // are the
        // denormalised totals, kept in step by the code that records a play (8.4).
        u"CREATE TABLE play_history ("
        "  id        INTEGER PRIMARY KEY,"
        "  track_id  INTEGER NOT NULL REFERENCES tracks(id) ON DELETE CASCADE,"
        "  played_at INTEGER NOT NULL"
        ")"_s,
        u"CREATE INDEX idx_play_history_track ON play_history(track_id)"_s,
        u"CREATE INDEX idx_play_history_time  ON play_history(played_at DESC)"_s,
    };
    return step;
}

// What the full-text index holds for a track, spelled once so that the three triggers and the first
// fill cannot drift apart (a `'delete'` that does not repeat exactly what was indexed corrupts the
// index). `name` is the path of a track that has no title tag — the title the user sees is then the
// file name — and nothing for the others (their path would make every search for "music" match
// everything).
QString ftsValues(const QString& row) {
    return u"%1.title, %1.artist, %1.album, %1.album_artist, %1.genre,"
           " CASE WHEN %1.title = '' THEN %1.path ELSE '' END"_s.arg(row);
}

constexpr auto kFtsColumns = "title, artist, album, album_artist, genre, name";

// Version 2: full-text search (phase 8.4).
//
// A *contentless* FTS5 table: it keeps the index and not a second copy of the text (the tracks
// table has the text), and the triggers below keep it in step with `tracks`, so the scanner needs
// no knowledge of it. `unicode61 remove_diacritics 2` folds case and accents ("Émile", "emile" and
// "EMILE" are one word); `prefix` indexes make "que" → "Queen" instant on a big library. Letters
// that are not an accented form of another (ø, ß, æ) are not folded.
//
// The play counters (`play_count`, `last_played_at`) are not indexed, and `UPDATE OF` keeps a play
// from touching the index.
Migration schemaV2() {
    Migration step;
    step.version = 2;
    step.description = u"Full-text search index over the tags"_s;
    step.statements = {
        u"CREATE VIRTUAL TABLE tracks_fts USING fts5("_s + QString::fromLatin1(kFtsColumns) +
            u", content='', tokenize='unicode61 remove_diacritics 2', prefix='2 3')"_s,

        u"CREATE TRIGGER tracks_fts_insert AFTER INSERT ON tracks BEGIN"
        "  INSERT INTO tracks_fts(rowid, "_s +
            QString::fromLatin1(kFtsColumns) + u") SELECT new.id, "_s + ftsValues(u"new"_s) +
            u"; END"_s,

        u"CREATE TRIGGER tracks_fts_delete AFTER DELETE ON tracks BEGIN"
        "  INSERT INTO tracks_fts(tracks_fts, rowid, "_s +
            QString::fromLatin1(kFtsColumns) + u") SELECT 'delete', old.id, "_s +
            ftsValues(u"old"_s) + u"; END"_s,

        u"CREATE TRIGGER tracks_fts_update AFTER UPDATE OF title, artist, album, album_artist, "
        u"genre, path"
        " ON tracks BEGIN"
        "  INSERT INTO tracks_fts(tracks_fts, rowid, "_s +
            QString::fromLatin1(kFtsColumns) + u") SELECT 'delete', old.id, "_s +
            ftsValues(u"old"_s) +
            u";"_s
            "  INSERT INTO tracks_fts(rowid, "_s +
            QString::fromLatin1(kFtsColumns) + u") SELECT new.id, "_s + ftsValues(u"new"_s) +
            u"; END"_s,

        // The tracks of a database that already holds some (a library made by 8.2 / 8.3).
        u"INSERT INTO tracks_fts(rowid, "_s + QString::fromLatin1(kFtsColumns) +
            u") SELECT t.id, "_s + ftsValues(u"t"_s) + u" FROM tracks t"_s,
    };
    return step;
}

// Version 3: duplicate detection (phase 8.5).
//
// Two tracks are duplicates when they have the same title and artist (case-insensitively, the
// columns' NOCASE) and lengths within two seconds of each other: `(title, artist)` is what finds
// the other copies of a track without reading the whole table for each one. No column is added: a
// stored "duplicate key" would go stale each time the scanner re-tags a file, a query cannot.
Migration schemaV3() {
    Migration step;
    step.version = 3;
    step.description = u"Index for duplicate detection"_s;
    step.statements = {
        u"CREATE INDEX idx_tracks_title_artist ON tracks(title, artist)"_s,
    };
    return step;
}

QList<Migration> buildMigrations() {
    return {schemaV1(), schemaV2(), schemaV3()};
}

} // namespace

const QList<Migration>& libraryMigrations() {
    static const QList<Migration> all = buildMigrations();
    return all;
}

int latestSchemaVersion() {
    return libraryMigrations().constLast().version;
}

} // namespace pulse::library

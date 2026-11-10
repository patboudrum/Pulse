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
// Version 1 is the schema of phase 8.1. Full-text search (8.4) and duplicate detection (8.5) are
// later steps.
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

QList<Migration> buildMigrations() {
    return {schemaV1()};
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

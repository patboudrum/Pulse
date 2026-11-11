#include "library/LibraryQuery.h"

#include <QCollator>
#include <QDebug>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QVariantList>

#include <algorithm>
#include <limits>
#include <numeric>
#include <vector>

using namespace Qt::StringLiterals;

namespace pulse::library {

namespace {

// The artist a track is filed under: the album artist when the tags give one, else the artist.
// `COLLATE NOCASE` must be spelled out: a CASE expression has no collation of its own (it would
// group "AC/DC" and "ac/dc" apart).
const QString kGroupExpr = u"CASE WHEN album_artist <> '' THEN album_artist ELSE artist END"_s;
const QString kGroupNoCase = u"(" + kGroupExpr + u") COLLATE NOCASE";

QCollator makeCollator() {
    QCollator collator; // the user's locale
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    collator.setNumericMode(true); // "Track 2" before "Track 10"
    return collator;
}

/// `WHERE` clause (and its values) for the tracks @p filter selects. @p withArtist / @p withAlbum
/// tell which parts of the filter apply (each pane ignores the choice it is there to make).
struct Where {
    QString sql;
    QVariantList args;
};

Where buildWhere(const LibraryFilter& filter, bool withArtist, bool withAlbum) {
    Where where;
    where.sql = u"WHERE missing = 0"_s;
    if (filter.folderId != 0) {
        where.sql += u" AND folder_id = ?"_s;
        where.args.append(filter.folderId);
    }
    if (withArtist && !filter.anyArtist) {
        where.sql += u" AND " + kGroupNoCase + u" = ?";
        // A QString that is null would be bound as NULL: "no artist" is the empty string.
        where.args.append(filter.artist.isNull() ? QString(u""_s) : filter.artist);
    }
    if (withAlbum && !filter.anyAlbum) {
        where.sql += u" AND album = ?"_s;
        where.args.append(filter.album.isNull() ? QString(u""_s) : filter.album);
    }
    return where;
}

bool run(QSqlQuery& query, const QString& sql, const QVariantList& args) {
    query.setForwardOnly(true);
    if (!query.prepare(sql)) {
        qWarning() << "Library query:" << query.lastError().text();
        return false;
    }
    for (const QVariant& arg : args) {
        query.addBindValue(arg);
    }
    if (!query.exec()) {
        qWarning() << "Library query:" << query.lastError().text();
        return false;
    }
    return true;
}

/// Position of each distinct name once the names are sorted for the user (case-insensitively: the
/// key is the case-folded name); the empty name ("unknown") comes last.
QHash<QString, int> rankNames(const QCollator& collator, const QStringList& names) {
    QStringList distinct;
    {
        QSet<QString> seen;
        for (const QString& name : names) {
            const QString key = name.toCaseFolded();
            if (!key.isEmpty() && !seen.contains(key)) {
                seen.insert(key);
                distinct.append(key);
            }
        }
    }
    std::sort(distinct.begin(), distinct.end(), [&collator](const QString& a, const QString& b) {
        return collator.compare(a, b) < 0;
    });
    QHash<QString, int> ranks;
    for (int i = 0; i < distinct.size(); ++i) {
        ranks.insert(distinct.at(i), i);
    }
    ranks.insert(QString(), std::numeric_limits<int>::max()); // unknown: last
    return ranks;
}

int rankOf(const QHash<QString, int>& ranks, const QString& name) {
    return ranks.value(name.toCaseFolded(), std::numeric_limits<int>::max());
}

} // namespace

QList<FolderRow> queryFolders(QSqlDatabase db) {
    QList<FolderRow> rows;
    QSqlQuery query(db);
    if (!run(query,
             u"SELECT f.id, f.path, f.last_scan_at, COUNT(t.id) "
             "FROM folders f LEFT JOIN tracks t ON t.folder_id = f.id AND t.missing = 0 "
             "GROUP BY f.id ORDER BY f.id"_s,
             {})) {
        return rows;
    }
    while (query.next()) {
        FolderRow row;
        row.id = query.value(0).toLongLong();
        row.path = query.value(1).toString();
        row.lastScanAt = query.value(2).toLongLong(); // NULL (never scanned) reads as 0
        row.tracks = query.value(3).toInt();
        rows.append(row);
    }
    return rows;
}

QList<ArtistRow> queryArtists(QSqlDatabase db, const LibraryFilter& filter) {
    QList<ArtistRow> rows;
    const Where where = buildWhere(filter, false, false);
    QSqlQuery query(db);
    if (!run(query,
             u"SELECT MIN(" + kGroupExpr + u"), COUNT(DISTINCT album), COUNT(*) FROM tracks " +
                 where.sql + u" GROUP BY " + kGroupNoCase,
             where.args)) {
        return rows;
    }
    while (query.next()) {
        ArtistRow row;
        row.name = query.value(0).toString();
        row.albums = query.value(1).toInt();
        row.tracks = query.value(2).toInt();
        rows.append(row);
    }
    const QCollator collator = makeCollator();
    std::stable_sort(rows.begin(), rows.end(), [&collator](const ArtistRow& a, const ArtistRow& b) {
        if (a.name.isEmpty() != b.name.isEmpty()) {
            return b.name.isEmpty(); // unknown last
        }
        return collator.compare(a.name, b.name) < 0;
    });
    return rows;
}

QList<AlbumRow> queryAlbums(QSqlDatabase db, const LibraryFilter& filter) {
    QList<AlbumRow> rows;
    const Where where = buildWhere(filter, true, false);
    QSqlQuery query(db);
    if (!run(query,
             u"SELECT MIN(" + kGroupExpr + u"), MIN(album), MAX(year), COUNT(*) FROM tracks " +
                 where.sql + u" GROUP BY " + kGroupNoCase + u", album",
             where.args)) {
        return rows;
    }
    while (query.next()) {
        AlbumRow row;
        row.artist = query.value(0).toString();
        row.album = query.value(1).toString();
        row.year = query.value(2).toInt();
        row.tracks = query.value(3).toInt();
        rows.append(row);
    }
    const QCollator collator = makeCollator();
    std::stable_sort(rows.begin(), rows.end(), [&collator](const AlbumRow& a, const AlbumRow& b) {
        if (a.album.isEmpty() != b.album.isEmpty()) {
            return b.album.isEmpty(); // no album last
        }
        if (const int byName = collator.compare(a.album, b.album); byName != 0) {
            return byName < 0;
        }
        return collator.compare(a.artist, b.artist) < 0;
    });
    return rows;
}

QList<TrackRow> queryTracks(QSqlDatabase db, const LibraryFilter& filter) {
    struct Raw {
        TrackRow row;
        QString group; // the artist the track is filed under
    };
    std::vector<Raw> raws;

    const Where where = buildWhere(filter, true, true);
    {
        QSqlQuery query(db);
        if (!run(query,
                 u"SELECT id, path, title, artist, album, album_artist, track_no, disc_no, year, "
                 "duration_ms, bitrate_kbps FROM tracks " +
                     where.sql,
                 where.args)) {
            return {};
        }
        while (query.next()) {
            Raw raw;
            TrackRow& row = raw.row;
            row.id = query.value(0).toLongLong();
            row.path = query.value(1).toString();
            row.title = query.value(2).toString();
            if (row.title.isEmpty()) {
                row.title = QFileInfo(row.path).completeBaseName();
            }
            row.artist = query.value(3).toString();
            row.album = query.value(4).toString();
            const QString albumArtist = query.value(5).toString();
            raw.group = albumArtist.isEmpty() ? row.artist : albumArtist;
            row.trackNo = query.value(6).toInt();
            row.discNo = query.value(7).toInt();
            row.year = query.value(8).toInt();
            row.durationMs = query.value(9).toLongLong();
            row.bitrateKbps = query.value(10).toInt();
            raws.push_back(std::move(raw));
        }
    }

    // Artists and albums are ranked once (a few thousand distinct names), then the tracks are
    // sorted on integers: sorting 50 000 tracks with the collator itself would cost seconds.
    const QCollator collator = makeCollator();
    QStringList groups;
    QStringList albums;
    groups.reserve(static_cast<qsizetype>(raws.size()));
    albums.reserve(static_cast<qsizetype>(raws.size()));
    for (const Raw& raw : raws) {
        groups.append(raw.group);
        albums.append(raw.row.album);
    }
    const QHash<QString, int> groupRank = rankNames(collator, groups);
    const QHash<QString, int> albumRank = rankNames(collator, albums);

    struct Key {
        int artist;
        int album;
    };
    std::vector<Key> keys;
    keys.reserve(raws.size());
    for (const Raw& raw : raws) {
        keys.push_back({rankOf(groupRank, raw.group), rankOf(albumRank, raw.row.album)});
    }
    std::vector<std::size_t> order(raws.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        const Key& ka = keys[a];
        const Key& kb = keys[b];
        if (ka.artist != kb.artist) {
            return ka.artist < kb.artist;
        }
        if (ka.album != kb.album) {
            return ka.album < kb.album;
        }
        const TrackRow& ra = raws[a].row;
        const TrackRow& rb = raws[b].row;
        if (ra.discNo != rb.discNo) {
            return ra.discNo < rb.discNo;
        }
        if (ra.trackNo != rb.trackNo) {
            return ra.trackNo < rb.trackNo;
        }
        return collator.compare(ra.title, rb.title) < 0;
    });

    QList<TrackRow> rows;
    rows.reserve(static_cast<qsizetype>(order.size()));
    for (const std::size_t index : order) {
        rows.append(std::move(raws[index].row));
    }
    return rows;
}

} // namespace pulse::library

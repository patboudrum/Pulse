#include "library/LibraryQuery.h"

#include "playlist/NaturalCollator.h"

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
const QString kGroupNoCase = u"("_s + kGroupExpr + u") COLLATE NOCASE"_s;

QCollator makeCollator() {
    return playlist::naturalCollator(); // the user's locale, case-insensitive, "Track 2" before
                                        // "Track 10"
}

/// `WHERE` clause (and its values) for the tracks @p filter selects. @p withArtist / @p withAlbum
/// tell which parts of the filter apply (each pane ignores the choice it is there to make).
struct Where {
    QString sql;
    QVariantList args;
};

/// The ids of the tracks that have a twin. The twin is looked up by the `(title, artist)` index.
QString duplicateIdsSql() {
    return u"SELECT t.id FROM tracks t WHERE t.missing = 0 AND t.title <> '' AND EXISTS ("
           "SELECT 1 FROM tracks o WHERE o.title = t.title AND o.artist = t.artist"
           " AND o.id <> t.id AND o.missing = 0"
           " AND ABS(o.duration_ms - t.duration_ms) <= "_s +
           QString::number(kDuplicateToleranceMs) + u")"_s;
}

Where buildWhere(const LibraryFilter& filter, bool withArtist, bool withAlbum) {
    Where where;
    // What every track of the library must satisfy, and the folder it belongs to; the view's inner
    // selection (the "last 200") starts from the same set.
    QString base = filter.view == LibraryView::Missing ? u"missing = 1"_s : u"missing = 0"_s;
    QVariantList baseArgs;
    if (filter.folderId != 0) {
        base += u" AND folder_id = ?"_s;
        baseArgs.append(filter.folderId);
    }
    where.sql = u"WHERE "_s + base;
    where.args = baseArgs;

    // A ranking view is a "top N" inside the folder: the subquery picks the N, the outer query then
    // applies the artist, album and search on top of them (a search looks *within* the view).
    const auto ranking = [&](const QString& condition, const QString& order) {
        where.sql += u" AND id IN (SELECT id FROM tracks WHERE "_s + base + condition +
                     u" ORDER BY "_s + order + u" LIMIT "_s + QString::number(kViewLimit) + u")"_s;
        where.args.append(baseArgs);
    };
    switch (filter.view) {
    case LibraryView::None:
        break;
    case LibraryView::RecentlyAdded:
        ranking({}, u"added_at DESC, id DESC"_s);
        break;
    case LibraryView::MostPlayed:
        ranking(u" AND play_count > 0"_s, u"play_count DESC, last_played_at DESC, id"_s);
        break;
    case LibraryView::NeverPlayed:
        where.sql += u" AND play_count = 0"_s;
        break;
    case LibraryView::History:
        ranking(u" AND last_played_at IS NOT NULL"_s, u"last_played_at DESC, id DESC"_s);
        break;
    case LibraryView::Duplicates:
        where.sql += u" AND id IN ("_s + duplicateIdsSql() + u")"_s;
        break;
    case LibraryView::Missing:
        break; // `base` is all it takes
    }

    if (withArtist && !filter.anyArtist) {
        where.sql += u" AND "_s + kGroupNoCase + u" = ?"_s;
        // A QString that is null would be bound as NULL: "no artist" is the empty string.
        where.args.append(filter.artist.isNull() ? QString(u""_s) : filter.artist);
    }
    if (withAlbum && !filter.anyAlbum) {
        where.sql += u" AND album = ?"_s;
        where.args.append(filter.album.isNull() ? QString(u""_s) : filter.album);
    }
    if (const QString match = searchExpression(filter.search); !match.isEmpty()) {
        where.sql += u" AND id IN (SELECT rowid FROM tracks_fts WHERE tracks_fts MATCH ?)"_s;
        where.args.append(match);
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

ViewStat viewStat(LibraryView view) {
    switch (view) {
    case LibraryView::RecentlyAdded:
        return ViewStat::Added;
    case LibraryView::MostPlayed:
        return ViewStat::Plays;
    case LibraryView::History:
        return ViewStat::LastPlayed;
    case LibraryView::Duplicates:
    case LibraryView::Missing:
        return ViewStat::Path;
    case LibraryView::None:
    case LibraryView::NeverPlayed:
        break;
    }
    return ViewStat::None;
}

QString searchExpression(const QString& text) {
    // Words are runs of letters, digits and the marks of decomposed accents; anything else
    // (spaces, punctuation, quotes, `*`, `-`, `:` … everything FTS5 gives a meaning to) separates.
    const QString normalized = text.normalized(QString::NormalizationForm_C);
    QStringList terms;
    QString word;
    const auto flush = [&] {
        if (!word.isEmpty()) {
            terms.append(u"\""_s + word + u"\"*"_s);
            word.clear();
        }
    };
    for (const QChar ch : normalized) {
        if (ch.isLetterOrNumber() || ch.isMark()) {
            word += ch;
        } else {
            flush();
        }
    }
    flush();
    return terms.join(u' ');
}

ViewCounts queryViewCounts(QSqlDatabase db, bool withDuplicates) {
    ViewCounts counts;
    QSqlQuery query(db);
    if (!run(query,
             u"SELECT SUM(missing = 0), SUM(missing = 0 AND play_count > 0),"
             " SUM(missing = 0 AND last_played_at IS NOT NULL), SUM(missing = 1) FROM tracks"_s,
             {}) ||
        !query.next()) {
        return counts;
    }
    const int total = query.value(0).toInt(); // NULL (no rows) reads as 0
    const int played = query.value(1).toInt();
    const int everPlayed = query.value(2).toInt();
    counts.missing = query.value(3).toInt();
    counts.recentlyAdded = std::min(total, kViewLimit);
    counts.mostPlayed = std::min(played, kViewLimit);
    counts.neverPlayed = total - played;
    counts.history = std::min(everPlayed, kViewLimit);
    if (withDuplicates && total > 1) {
        QSqlQuery dup(db);
        if (run(dup, u"SELECT COUNT(*) FROM ("_s + duplicateIdsSql() + u")"_s, {}) && dup.next()) {
            counts.duplicates = dup.value(0).toInt();
        }
    }
    return counts;
}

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
             u"SELECT MIN("_s + kGroupExpr + u"), COUNT(DISTINCT album), COUNT(*) FROM tracks "_s +
                 where.sql + u" GROUP BY "_s + kGroupNoCase,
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
             u"SELECT MIN("_s + kGroupExpr + u"), MIN(album), MAX(year), COUNT(*) FROM tracks "_s +
                 where.sql + u" GROUP BY "_s + kGroupNoCase + u", album"_s,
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
        qint64 lastPlayed = 0;
    };
    std::vector<Raw> raws;

    const ViewStat stat = viewStat(filter.view);
    const Where where = buildWhere(filter, true, true);
    {
        QSqlQuery query(db);
        if (!run(query,
                 u"SELECT id, path, title, artist, album, album_artist, track_no, disc_no, year, "
                 "duration_ms, bitrate_kbps, added_at, play_count, last_played_at FROM tracks "_s +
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
            raw.lastPlayed = query.value(13).toLongLong(); // NULL (never) reads as 0
            switch (stat) {
            case ViewStat::Added:
                row.stat = query.value(11).toLongLong();
                break;
            case ViewStat::Plays:
                row.stat = query.value(12).toLongLong();
                break;
            case ViewStat::LastPlayed:
                row.stat = raw.lastPlayed;
                break;
            case ViewStat::Path: // the `path` role says it
            case ViewStat::None:
                break;
            }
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

    // The duplicates are listed copy by copy: by title, then artist (so that twins are side by
    // side), then length, then where they are.
    const bool byTitle = filter.view == LibraryView::Duplicates;
    QHash<QString, int> titleRank;
    if (byTitle) {
        QStringList titles;
        titles.reserve(static_cast<qsizetype>(raws.size()));
        for (const Raw& raw : raws) {
            titles.append(raw.row.title);
        }
        titleRank = rankNames(collator, titles);
    }

    struct Key {
        int title;
        int artist;
        int album;
    };
    std::vector<Key> keys;
    keys.reserve(raws.size());
    for (const Raw& raw : raws) {
        keys.push_back({byTitle ? rankOf(titleRank, raw.row.title) : 0,
                        rankOf(groupRank, raw.group), rankOf(albumRank, raw.row.album)});
    }
    std::vector<std::size_t> order(raws.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        const TrackRow& ra = raws[a].row;
        const TrackRow& rb = raws[b].row;
        // A ranking view puts its own order first (the usual one breaks ties).
        if (stat != ViewStat::None && ra.stat != rb.stat) {
            return ra.stat > rb.stat;
        }
        if (stat == ViewStat::Plays && raws[a].lastPlayed != raws[b].lastPlayed) {
            return raws[a].lastPlayed > raws[b].lastPlayed;
        }
        const Key& ka = keys[a];
        const Key& kb = keys[b];
        if (byTitle) {
            if (ka.title != kb.title) {
                return ka.title < kb.title;
            }
            if (ka.artist != kb.artist) {
                return ka.artist < kb.artist;
            }
            if (ra.durationMs != rb.durationMs) {
                return ra.durationMs < rb.durationMs;
            }
            return ra.path < rb.path;
        }
        if (ka.artist != kb.artist) {
            return ka.artist < kb.artist;
        }
        if (ka.album != kb.album) {
            return ka.album < kb.album;
        }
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

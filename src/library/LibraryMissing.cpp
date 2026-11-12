#include "library/LibraryMissing.h"

#include <QHash>
#include <QList>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

using namespace Qt::StringLiterals;

namespace pulse::library {

namespace {

struct Candidate {
    qint64 id = 0;
    qint64 playCount = 0;
    QVariant lastPlayedAt;
    qint64 addedAt = 0;
};

/// What makes two rows "the same file": numbers exactly, texts without case (the columns are
/// NOCASE too), joined by a separator that cannot be in a tag.
QString identityOf(const QSqlQuery& query, int first) {
    return query.value(first).toString() + QChar(0x1F) + query.value(first + 1).toString() +
           QChar(0x1F) + query.value(first + 2).toString().toCaseFolded() + QChar(0x1F) +
           query.value(first + 3).toString().toCaseFolded() + QChar(0x1F) +
           query.value(first + 4).toString().toCaseFolded();
}

} // namespace

int adoptMovedFiles(QSqlDatabase db) {
    // The rows that lost their file, by what identifies them.
    QHash<QString, QList<Candidate>> gone;
    {
        QSqlQuery query(db);
        query.setForwardOnly(true);
        if (!query.exec(u"SELECT size_bytes, duration_ms, title, artist, album, id, play_count,"
                        " last_played_at, added_at FROM tracks WHERE missing = 1"_s)) {
            return 0;
        }
        while (query.next()) {
            gone[identityOf(query, 0)].append({query.value(5).toLongLong(),
                                               query.value(6).toLongLong(), query.value(7),
                                               query.value(8).toLongLong()});
        }
    }
    if (gone.isEmpty()) {
        return 0;
    }

    // The live rows that could be their new home: never played, so that there is nothing to lose.
    QHash<QString, QList<qint64>> candidates;
    {
        QSqlQuery query(db);
        query.setForwardOnly(true);
        if (!query.exec(u"SELECT size_bytes, duration_ms, title, artist, album, id FROM tracks"
                        " WHERE missing = 0 AND play_count = 0 AND last_played_at IS NULL"_s)) {
            return 0;
        }
        while (query.next()) {
            const QString key = identityOf(query, 0);
            if (gone.contains(key)) { // keep memory to what can match
                candidates[key].append(query.value(5).toLongLong());
            }
        }
    }

    struct Pair {
        Candidate from;
        qint64 to = 0;
    };
    QList<Pair> pairs;
    for (auto it = gone.cbegin(); it != gone.cend(); ++it) {
        const QList<qint64> homes = candidates.value(it.key());
        if (it.value().size() == 1 && homes.size() == 1) { // ambiguous pairings are left alone
            pairs.append({it.value().constFirst(), homes.constFirst()});
        }
    }
    if (pairs.isEmpty() || !db.transaction()) {
        return 0;
    }
    QSqlQuery history(db);
    QSqlQuery update(db);
    QSqlQuery remove(db);
    history.prepare(u"UPDATE play_history SET track_id = ? WHERE track_id = ?"_s);
    update.prepare(u"UPDATE tracks SET play_count = ?, last_played_at = ?, added_at = ?"
                   " WHERE id = ?"_s);
    remove.prepare(u"DELETE FROM tracks WHERE id = ?"_s);
    for (const Pair& pair : std::as_const(pairs)) {
        // Explicit positions: a reused query would keep appending with addBindValue.
        history.bindValue(0, pair.to);
        history.bindValue(1, pair.from.id);
        update.bindValue(0, pair.from.playCount);
        update.bindValue(1, pair.from.lastPlayedAt);
        update.bindValue(2, pair.from.addedAt);
        update.bindValue(3, pair.to);
        remove.bindValue(0, pair.from.id);
        // The history moves first: deleting the old row would delete it with it (ON DELETE
        // CASCADE).
        if (!history.exec() || !update.exec() || !remove.exec()) {
            db.rollback();
            return 0;
        }
    }
    return db.commit() ? static_cast<int>(pairs.size()) : 0;
}

int forgetMissingTracks(QSqlDatabase db, const QStringList& paths) {
    if (paths.isEmpty()) {
        return 0;
    }
    if (!db.transaction()) {
        return -1;
    }
    QSqlQuery remove(db);
    remove.prepare(u"DELETE FROM tracks WHERE path = ? AND missing = 1"_s);
    int removed = 0;
    for (const QString& path : paths) {
        remove.bindValue(0, path);
        if (!remove.exec()) {
            db.rollback();
            return -1;
        }
        removed += remove.numRowsAffected();
    }
    return db.commit() ? removed : -1;
}

} // namespace pulse::library

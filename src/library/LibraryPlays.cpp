#include "library/LibraryPlays.h"

#include <QDebug>
#include <QDir>
#include <QSqlError>
#include <QSqlQuery>
#include <QUrl>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace pulse::library {

qint64 PlayTracker::thresholdMs(qint64 durationMs) {
    if (durationMs <= 0) {
        return kUnknownLengthListenMs;
    }
    return std::min(durationMs / 2, kMaxListenMs);
}

void PlayTracker::trackLoaded(const QString& path, qint64 durationMs) {
    m_path = path;
    m_thresholdMs = thresholdMs(durationMs);
    m_listenedMs = 0;
    m_counted = path.isEmpty();
}

std::optional<QString> PlayTracker::advance(qint64 ms) {
    if (!m_playing || m_counted || ms <= 0) {
        return std::nullopt;
    }
    m_listenedMs += ms;
    if (m_listenedMs < m_thresholdMs) {
        return std::nullopt;
    }
    m_counted = true;
    return m_path;
}

QString libraryPathOf(const QString& source) {
    const QUrl url(source);
    const QString local = url.isLocalFile() ? url.toLocalFile() : source;
    return QDir::cleanPath(local);
}

bool recordPlay(QSqlDatabase db, const QString& path, qint64 playedAtMs) {
    if (path.isEmpty()) {
        return false;
    }
    const auto fail = [&db](const QString& what) {
        qWarning() << "Library: recording a play —" << what;
        QSqlQuery rollback(db);
        rollback.exec(u"ROLLBACK"_s);
        return false;
    };

    QSqlQuery query(db);
    // The write lock is taken at once: a play must not fail half way because the scanner got in.
    if (!query.exec(u"BEGIN IMMEDIATE"_s)) {
        qWarning() << "Library: recording a play —" << query.lastError().text();
        return false;
    }
    query.prepare(u"UPDATE tracks SET play_count = play_count + 1, last_played_at = ? "
                  "WHERE path = ?"_s);
    query.addBindValue(playedAtMs);
    query.addBindValue(path);
    if (!query.exec()) {
        return fail(query.lastError().text());
    }
    if (query.numRowsAffected() != 1) {
        QSqlQuery rollback(db); // not in the library: nothing to record
        rollback.exec(u"ROLLBACK"_s);
        return false;
    }
    QSqlQuery history(db);
    history.prepare(u"INSERT INTO play_history(track_id, played_at) "
                    "SELECT id, ? FROM tracks WHERE path = ?"_s);
    history.addBindValue(playedAtMs);
    history.addBindValue(path);
    if (!history.exec()) {
        return fail(history.lastError().text());
    }
    if (!QSqlQuery(db).exec(u"COMMIT"_s)) {
        return fail(db.lastError().text());
    }
    return true;
}

} // namespace pulse::library

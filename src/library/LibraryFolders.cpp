#include "library/LibraryFolders.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

using namespace Qt::StringLiterals;

namespace pulse::library {

namespace {

#ifdef Q_OS_WIN
constexpr Qt::CaseSensitivity kPathCase = Qt::CaseInsensitive;
#else
constexpr Qt::CaseSensitivity kPathCase = Qt::CaseSensitive;
#endif

bool run(QSqlDatabase db, const QString& sql, const QVariantList& args, QString* error) {
    QSqlQuery query(db);
    query.prepare(sql);
    for (const QVariant& arg : args) {
        query.addBindValue(arg);
    }
    if (!query.exec()) {
        if (error != nullptr) {
            *error = query.lastError().text();
        }
        return false;
    }
    return true;
}

AddFolderResult databaseError(const QString& path, const QString& message) {
    AddFolderResult result;
    result.status = AddFolderStatus::DatabaseError;
    result.path = path;
    result.message = message;
    return result;
}

} // namespace

QString normalizedFolderPath(const QString& path) {
    if (path.isEmpty()) {
        return {};
    }
    return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

bool isInsideFolder(const QString& child, const QString& parent) {
    if (child.compare(parent, kPathCase) == 0) {
        return true;
    }
    const QString prefix = parent.endsWith(u'/') ? parent : parent + u'/';
    return child.startsWith(prefix, kPathCase);
}

QList<WatchedFolder> watchedFolders(QSqlDatabase db) {
    QList<WatchedFolder> folders;
    QSqlQuery query(db);
    if (!query.exec(u"SELECT id, path, added_at, last_scan_at FROM folders ORDER BY id"_s)) {
        return folders;
    }
    while (query.next()) {
        folders.append({query.value(0).toLongLong(), query.value(1).toString(),
                        query.value(2).toLongLong(), query.value(3).toLongLong()});
    }
    return folders;
}

AddFolderResult addWatchedFolder(QSqlDatabase db, const QString& path) {
    const QString normalized = normalizedFolderPath(path);
    const QFileInfo info(normalized);
    if (normalized.isEmpty() || !info.isDir() || !info.isReadable()) {
        AddFolderResult result;
        result.status = AddFolderStatus::NotAFolder;
        result.path = normalized;
        return result;
    }

    QString error;
    // One writer at a time: take the write lock before looking, so that what is checked is still
    // true when it is written.
    if (!run(db, u"BEGIN IMMEDIATE"_s, {}, &error)) {
        return databaseError(normalized, error);
    }
    const auto abort = [&](const QString& message) {
        QString ignored;
        run(db, u"ROLLBACK"_s, {}, &ignored);
        return databaseError(normalized, message);
    };

    const QList<WatchedFolder> existing = watchedFolders(db);
    QList<qint64> inside; // watched folders that the new one contains
    for (const WatchedFolder& folder : existing) {
        if (folder.path.compare(normalized, kPathCase) == 0 ||
            isInsideFolder(normalized, folder.path)) {
            QString ignored;
            run(db, u"ROLLBACK"_s, {}, &ignored);
            AddFolderResult result;
            result.status = folder.path.compare(normalized, kPathCase) == 0
                                ? AddFolderStatus::AlreadyWatched
                                : AddFolderStatus::Covered;
            result.id = folder.id;
            result.path = folder.path;
            return result;
        }
        if (isInsideFolder(folder.path, normalized)) {
            inside.append(folder.id);
        }
    }

    if (!run(db, u"INSERT INTO folders(path, added_at) VALUES(?, ?)"_s,
             {normalized, QDateTime::currentMSecsSinceEpoch()}, &error)) {
        return abort(error);
    }
    QSqlQuery idQuery(db);
    if (!idQuery.exec(u"SELECT last_insert_rowid()"_s) || !idQuery.next()) {
        return abort(idQuery.lastError().text());
    }
    const qint64 newId = idQuery.value(0).toLongLong();
    idQuery.finish();

    // The tracks of the absorbed folders move under the new one (their rows, ids and history are
    // kept), then the empty old folders go.
    for (const qint64 oldId : inside) {
        if (!run(db, u"UPDATE tracks SET folder_id = ? WHERE folder_id = ?"_s, {newId, oldId},
                 &error) ||
            !run(db, u"DELETE FROM folders WHERE id = ?"_s, {oldId}, &error)) {
            return abort(error);
        }
    }
    if (!run(db, u"COMMIT"_s, {}, &error)) {
        return abort(error);
    }

    AddFolderResult result;
    result.status = AddFolderStatus::Added;
    result.id = newId;
    result.path = normalized;
    result.merged = static_cast<int>(inside.size());
    return result;
}

bool removeWatchedFolder(QSqlDatabase db, qint64 id) {
    QSqlQuery query(db);
    query.prepare(u"DELETE FROM folders WHERE id = ?"_s);
    query.addBindValue(id);
    return query.exec() && query.numRowsAffected() > 0;
}

} // namespace pulse::library

#pragma once

#include <QList>
#include <QSqlDatabase>
#include <QString>

namespace pulse::library {

struct WatchedFolder {
    qint64 id = 0;
    QString path;
    qint64 addedAt = 0;
    qint64 lastScanAt = 0; ///< 0 = never scanned
};

enum class AddFolderStatus {
    Added,          ///< a new row was created
    AlreadyWatched, ///< the very same folder is already there: `id` is its row
    Covered,        ///< an already watched folder contains it: `id` is that folder's row
    NotAFolder,     ///< not an existing, readable directory
    DatabaseError,
};

struct AddFolderResult {
    AddFolderStatus status = AddFolderStatus::DatabaseError;
    qint64 id = 0;
    QString path;    ///< the cleaned absolute path that is (or would have been) stored
    int merged = 0;  ///< watched folders inside the new one that it absorbed
    QString message; ///< database error text
    [[nodiscard]] bool ok() const {
        return status == AddFolderStatus::Added || status == AddFolderStatus::AlreadyWatched;
    }
};

/// The absolute, cleaned path under which a folder is stored (no trailing separator, `.` and `..`
/// resolved; links are not resolved, the user keeps the path they chose).
[[nodiscard]] QString normalizedFolderPath(const QString& path);

/// Whether @p child is @p parent or lies below it (whole path components: "/music2" is not inside
/// "/music"). Case-insensitive on Windows.
[[nodiscard]] bool isInsideFolder(const QString& child, const QString& parent);

/// Starts watching @p path. The rows of `tracks` hold unique paths, so two watched folders must not
/// overlap:
///  - a folder inside one that is already watched is not added (`Covered`);
///  - a folder that contains watched folders replaces them: their tracks (and so their history) are
///    moved under the new folder and the old rows are removed (`merged` counts them).
/// Nothing is scanned here.
[[nodiscard]] AddFolderResult addWatchedFolder(QSqlDatabase db, const QString& path);

/// Stops watching folder @p id: its tracks and their history go with it (`ON DELETE CASCADE`).
/// Returns false if the folder is unknown or the database refuses.
[[nodiscard]] bool removeWatchedFolder(QSqlDatabase db, qint64 id);

/// Every watched folder, in the order they were added.
[[nodiscard]] QList<WatchedFolder> watchedFolders(QSqlDatabase db);

} // namespace pulse::library

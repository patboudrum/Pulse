#pragma once

#include "library/LibrarySchema.h"

#include <QList>
#include <QSqlDatabase>
#include <QString>

namespace pulse::library {

enum class DatabaseError {
    None,
    DriverMissing,   ///< Qt's SQLite driver (plugin `qsqlite`) is not installed / deployed
    CannotOpen,      ///< the file cannot be created, opened or set aside
    NewerSchema,     ///< written by a newer PULSE: left untouched, the library stays unavailable
    MigrationFailed, ///< a migration step failed and was rolled back; the database keeps its old
                     ///< version
};

struct MigrationResult {
    DatabaseError error = DatabaseError::None;
    int version = 0; ///< the schema version the database is at when this returns
    QString message; ///< what failed (empty on success)
};

/// Brings @p db (an open SQLite connection) up to the last of @p migrations. Each step runs in one
/// `BEGIN IMMEDIATE` transaction with the bump of `PRAGMA user_version`, so it is applied
/// completely or not at all, and two connections racing to upgrade the same file apply it once (the
/// loser sees the new version once it holds the write lock and skips). A database whose version is
/// above the last step is refused without being touched. @p migrations must number 1, 2, 3… without
/// a gap.
[[nodiscard]] MigrationResult applyMigrations(QSqlDatabase db, const QList<Migration>& migrations);

/// The library database: one SQLite file (or `:memory:`), opened with the project's settings and
/// brought to the current schema.
///
/// **Threads.** A `QSqlDatabase` connection may only be used by the thread that opened it. The
/// scanner (phase 8.2) and the UI each own a `LibraryDatabase` on the same file; WAL mode lets the
/// UI read while the scanner writes. Every `QSqlQuery` made from `database()` must be gone before
/// `close()` (or the destructor), or Qt warns that the connection is still in use.
///
/// **Foreign keys** are enabled on every connection (SQLite leaves them off by default).
///
/// **A damaged file** (not a database, or malformed) is renamed to `<path>.bad` and a new, empty
/// database is created, like the preferences file (`recoveredFrom()` tells the caller, who rescans
/// the folders). Only the file's header is checked at opening: a full integrity check would cost
/// seconds on a large library.
class LibraryDatabase {
public:
    LibraryDatabase() = default;
    ~LibraryDatabase();
    LibraryDatabase(const LibraryDatabase&) = delete;
    LibraryDatabase& operator=(const LibraryDatabase&) = delete;

    /// Path meaning "a private database in memory, gone at close()" (tests).
    static QString memoryPath();
    /// `~/.local/share/pulse/library.db`, `%LOCALAPPDATA%\PULSE\library.db`; empty if Qt knows no
    /// data folder. (Local, not roaming: the file is large, rebuildable and full of this machine's
    /// paths.)
    static QString defaultPath();

    /// Opens (creating it and its folder if needed) and migrates. Closes a database that is already
    /// open. Returns false on failure: see `error()` / `errorString()`.
    bool open(const QString& path, const QList<Migration>& migrations = libraryMigrations());
    void close();

    [[nodiscard]] bool isOpen() const { return !m_connection.isEmpty(); }
    /// The connection (invalid when not open). Use it only from the thread that called `open()`.
    [[nodiscard]] QSqlDatabase database() const;
    [[nodiscard]] QString path() const { return m_path; }
    /// The schema version of the open database.
    [[nodiscard]] int schemaVersion() const { return m_version; }

    [[nodiscard]] DatabaseError error() const { return m_error; }
    [[nodiscard]] QString errorString() const { return m_errorString; }
    /// Where the damaged previous file was moved to (empty when the file was fine).
    [[nodiscard]] QString recoveredFrom() const { return m_recoveredFrom; }

private:
    QString m_connection;
    QString m_path;
    int m_version = 0;
    DatabaseError m_error = DatabaseError::None;
    QString m_errorString;
    QString m_recoveredFrom;
};

} // namespace pulse::library

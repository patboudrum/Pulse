#include "library/LibraryDatabase.h"

#include "core/PortableMode.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QVariant>

#include <atomic>

using namespace Qt::StringLiterals;

namespace pulse::library {

namespace {

Q_LOGGING_CATEGORY(lcLibraryDb, "pulse.library.db")

constexpr int kBusyTimeoutMs = 5000;
// SQLite result codes (sqlite3.h) that mean "this file is not a usable database".
constexpr int kSqliteCorrupt = 11;
constexpr int kSqliteNotADatabase = 26;

/// Runs one statement that returns no rows we care about.
bool run(QSqlDatabase& db, const QString& sql, QString* error) {
    QSqlQuery query(db);
    if (!query.exec(sql)) {
        if (error != nullptr) {
            *error = query.lastError().text();
        }
        return false;
    }
    return true;
}

bool isCorruption(const QSqlError& error) {
    bool ok = false;
    const int code = error.nativeErrorCode().toInt(&ok);
    return ok && (code == kSqliteCorrupt || code == kSqliteNotADatabase);
}

/// `PRAGMA user_version`, or -1 with @p error filled (and @p corrupt set when the file is not a
/// database).
int readUserVersion(QSqlDatabase& db, QString* error, bool* corrupt = nullptr) {
    QSqlQuery query(db);
    if (!query.exec(u"PRAGMA user_version"_s) || !query.next()) {
        if (error != nullptr) {
            *error = query.lastError().text();
        }
        if (corrupt != nullptr) {
            *corrupt = isCorruption(query.lastError());
        }
        return -1;
    }
    return query.value(0).toInt();
}

MigrationResult failure(DatabaseError error, int version, const QString& message) {
    MigrationResult result;
    result.error = error;
    result.version = version;
    result.message = message;
    return result;
}

bool isNumbered(const QList<Migration>& migrations) {
    for (qsizetype i = 0; i < migrations.size(); ++i) {
        if (migrations.at(i).version != i + 1) {
            return false;
        }
    }
    return true;
}

void dropConnection(const QString& name) {
    {
        QSqlDatabase db = QSqlDatabase::database(name, false);
        if (db.isValid() && db.isOpen()) {
            db.close();
        }
    } // `db` must be gone before the connection can be removed
    QSqlDatabase::removeDatabase(name);
}

QString newConnectionName() {
    static std::atomic<quint64> counter{0};
    return u"pulse-library-%1"_s.arg(counter.fetch_add(1));
}

/// Moves a damaged database (and the journal files that belong to it, which must not be replayed
/// over a new file) out of the way. Returns the new name of the main file, empty on failure.
QString setAside(const QString& path) {
    const QString bad = path + u".bad"_s;
    QFile::remove(bad);
    if (!QFile::rename(path, bad)) {
        return {};
    }
    QFile::remove(path + u"-wal"_s);
    QFile::remove(path + u"-shm"_s);
    QFile::remove(path + u"-journal"_s);
    return bad;
}

enum class Attempt { Opened, Damaged, Failed };

} // namespace

MigrationResult applyMigrations(QSqlDatabase db, const QList<Migration>& migrations) {
    QString error;
    int current = readUserVersion(db, &error);
    if (current < 0) {
        return failure(DatabaseError::MigrationFailed, 0, error);
    }
    if (!isNumbered(migrations)) {
        return failure(DatabaseError::MigrationFailed, current,
                       u"the migration list is not numbered 1, 2, 3… without a gap"_s);
    }
    const int latest = migrations.isEmpty() ? 0 : migrations.constLast().version;
    if (current > latest) {
        return failure(
            DatabaseError::NewerSchema, current,
            u"the database is at schema version %1, this version of PULSE knows up to %2"_s
                .arg(current)
                .arg(latest));
    }

    for (const Migration& step : migrations) {
        if (step.version <= current) {
            continue;
        }
        const auto fail = [&](const QString& what) {
            QString ignored;
            run(db, u"ROLLBACK"_s, &ignored);
            return failure(
                DatabaseError::MigrationFailed, current,
                u"migration %1 (%2): %3"_s.arg(step.version).arg(step.description, what));
        };

        // The write lock is taken first, then the version is read again: a second connection that
        // was waiting to upgrade the same file finds the work done and moves on.
        if (!run(db, u"BEGIN IMMEDIATE"_s, &error)) {
            return failure(
                DatabaseError::MigrationFailed, current,
                u"migration %1 (%2): %3"_s.arg(step.version).arg(step.description, error));
        }
        const int seen = readUserVersion(db, &error);
        if (seen < 0) {
            return fail(error);
        }
        if (seen > latest) {
            QString ignored;
            run(db, u"ROLLBACK"_s, &ignored);
            return failure(
                DatabaseError::NewerSchema, seen,
                u"the database is at schema version %1, this version of PULSE knows up to %2"_s
                    .arg(seen)
                    .arg(latest));
        }
        if (seen >= step.version) {
            QString ignored;
            run(db, u"ROLLBACK"_s, &ignored);
            current = seen;
            continue;
        }

        for (const QString& statement : step.statements) {
            if (!run(db, statement, &error)) {
                return fail(u"%1 — in: %2"_s.arg(error, statement.simplified().left(80)));
            }
        }
        // `user_version` lives in the file header and is part of the transaction.
        if (!run(db, u"PRAGMA user_version = %1"_s.arg(step.version), &error) ||
            !run(db, u"COMMIT"_s, &error)) {
            return fail(error);
        }
        current = step.version;
        qCInfo(lcLibraryDb) << "library schema is now at version" << current << "-"
                            << step.description;
    }

    MigrationResult ok;
    ok.version = current;
    return ok;
}

LibraryDatabase::~LibraryDatabase() {
    close();
}

QString LibraryDatabase::memoryPath() {
    return u":memory:"_s;
}

QString LibraryDatabase::defaultPath() {
    if (const std::string portable = core::portableDataDirUtf8(); !portable.empty()) {
        return QString::fromStdString(portable) + u"/library.db"_s; // a portable copy (ADR-0051)
    }
    const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (base.isEmpty()) {
        return {};
    }
#ifdef Q_OS_WIN
    return QDir::cleanPath(base + u"/PULSE/library.db"_s);
#else
    return QDir::cleanPath(base + u"/pulse/library.db"_s);
#endif
}

QSqlDatabase LibraryDatabase::database() const {
    return m_connection.isEmpty() ? QSqlDatabase() : QSqlDatabase::database(m_connection, false);
}

void LibraryDatabase::close() {
    if (!m_connection.isEmpty()) {
        dropConnection(m_connection);
        m_connection.clear();
    }
    m_version = 0;
}

bool LibraryDatabase::open(const QString& path, const QList<Migration>& migrations) {
    close();
    m_path = path;
    m_error = DatabaseError::None;
    m_errorString.clear();
    m_recoveredFrom.clear();

    const auto fail = [this](DatabaseError error, const QString& message) {
        m_error = error;
        m_errorString = message;
        qCWarning(lcLibraryDb) << "cannot open the library" << m_path << "-" << message;
        return false;
    };

    if (!QSqlDatabase::isDriverAvailable(u"QSQLITE"_s)) {
        return fail(DatabaseError::DriverMissing,
                    u"Qt's SQLite driver (plugin \"qsqlite\") is not available"_s);
    }
    const bool inMemory = path == memoryPath();
    if (path.isEmpty()) {
        return fail(DatabaseError::CannotOpen, u"no path"_s);
    }
    if (!inMemory && !QDir().mkpath(QFileInfo(path).absolutePath())) {
        return fail(DatabaseError::CannotOpen, u"cannot create the folder of %1"_s.arg(path));
    }

    // One attempt on the file as it is; if it turns out not to be a database, set it aside and try
    // once on a new file.
    for (int pass = 0; pass < 2; ++pass) {
        const QString name = newConnectionName();
        QString message;
        Attempt attempt = Attempt::Failed;
        MigrationResult migrated;
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(u"QSQLITE"_s, name);
            db.setDatabaseName(path);
            db.setConnectOptions(u"QSQLITE_BUSY_TIMEOUT=%1"_s.arg(kBusyTimeoutMs));
            if (!db.open()) {
                message = db.lastError().text();
                attempt = isCorruption(db.lastError()) ? Attempt::Damaged : Attempt::Failed;
            } else {
                // Reading the header is what tells a damaged file from a good one.
                bool corrupt = false;
                if (readUserVersion(db, &message, &corrupt) < 0) {
                    attempt = corrupt ? Attempt::Damaged : Attempt::Failed;
                } else {
                    QString ignored;
                    run(db, u"PRAGMA foreign_keys = ON"_s, &ignored);
                    if (!inMemory) {
                        // WAL: readers (the UI) do not block the writer (the scanner). Not fatal
                        // when it is refused (a network share, or "database is locked" while
                        // another connection creates the file): SQLite keeps its rollback journal
                        // and the next opening tries again.
                        if (!run(db, u"PRAGMA journal_mode = WAL"_s, &ignored)) {
                            qCWarning(lcLibraryDb) << "WAL mode refused:" << ignored;
                        }
                        run(db, u"PRAGMA synchronous = NORMAL"_s, &ignored);
                    }
                    migrated = applyMigrations(db, migrations);
                    attempt = Attempt::Opened;
                }
            }
        }

        if (attempt == Attempt::Opened) {
            if (migrated.error != DatabaseError::None) {
                dropConnection(name);
                return fail(migrated.error, migrated.message);
            }
            m_connection = name;
            m_version = migrated.version;
            return true;
        }

        dropConnection(name);
        if (attempt == Attempt::Damaged && pass == 0 && !inMemory) {
            const QString bad = setAside(path);
            if (bad.isEmpty()) {
                return fail(DatabaseError::CannotOpen,
                            u"%1 is not a valid database and cannot be moved aside"_s.arg(path));
            }
            qCWarning(lcLibraryDb) << "damaged library database moved to" << bad << "-" << message;
            m_recoveredFrom = bad;
            continue;
        }
        return fail(DatabaseError::CannotOpen, message);
    }
    return fail(DatabaseError::CannotOpen, u"unreachable"_s);
}

} // namespace pulse::library

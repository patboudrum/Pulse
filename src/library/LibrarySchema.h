#pragma once

#include <QList>
#include <QString>
#include <QStringList>

namespace pulse::library {

/// One step of the database schema history. `statements` are run in order, each on its own, inside
/// a single transaction together with the bump of `PRAGMA user_version` to `version`: a step is
/// applied completely or not at all.
struct Migration {
    int version = 0; ///< the schema version once this step is applied (1, 2, 3… with no gap)
    QString description;
    QStringList statements;
};

/// Every migration of the library database, oldest first. **Never edit a step that has shipped**:
/// add a new one (a database in the field has already run the old text).
[[nodiscard]] const QList<Migration>& libraryMigrations();

/// The schema version a database has once all of `libraryMigrations()` is applied.
[[nodiscard]] int latestSchemaVersion();

} // namespace pulse::library

#include "library/FolderScan.h"

#include "library/LibraryMissing.h"
#include "metadata/TagReader.h"
#include "playlist/MediaFiles.h"

#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QList>
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

#include <filesystem>

using namespace Qt::StringLiterals;

namespace pulse::library {

namespace {

constexpr int kBatchSize = 200; ///< rows per transaction: short write locks, few fsyncs
constexpr int kProgressEveryMs = 100;
constexpr int kMaxDepth = 64; ///< folders nested deeper than this are not entered

/// A Qt path as a `std::filesystem::path`, byte-exact on Linux, UTF-16 on Windows.
std::filesystem::path toFilesystemPath(const QString& path) {
#ifdef Q_OS_WIN
    return std::filesystem::path(path.toStdU16String());
#else
    return std::filesystem::path(QFile::encodeName(path).toStdString());
#endif
}

/// UTF-8 tag text as a QString that is never null: a null QString is bound as SQL NULL, which the
/// NOT NULL columns of `tracks` refuse (see ADR-0035).
QString text(const std::string& utf8) {
    QString value = QString::fromUtf8(utf8.data(), static_cast<qsizetype>(utf8.size()));
    return value.isNull() ? QString(u""_s) : value;
}

struct KnownTrack {
    qint64 id = 0;
    qint64 sizeBytes = 0;
    qint64 mtimeMs = 0;
    bool missing = false;
};

/// Groups writes into transactions of `kBatchSize` rows.
class WriteBatch {
public:
    explicit WriteBatch(QSqlDatabase db) : m_db(db) {}
    ~WriteBatch() {
        if (m_open) {
            m_db.rollback();
        }
    }
    WriteBatch(const WriteBatch&) = delete;
    WriteBatch& operator=(const WriteBatch&) = delete;

    /// To call before a write; false when the transaction cannot be started.
    bool begin() {
        if (!m_open) {
            m_open = m_db.transaction();
        }
        return m_open;
    }
    /// To call after a write: commits when the batch is full.
    bool written() { return ++m_count < kBatchSize || commit(); }
    bool commit() {
        if (!m_open) {
            return true;
        }
        m_open = false;
        m_count = 0;
        return m_db.commit();
    }

private:
    QSqlDatabase m_db;
    bool m_open = false;
    int m_count = 0;
};

bool runSimple(QSqlDatabase db, const QString& sql, const QVariantList& args, QString* error) {
    QSqlQuery query(db);
    query.prepare(sql);
    for (const QVariant& arg : args) {
        query.addBindValue(arg);
    }
    if (!query.exec()) {
        *error = query.lastError().text();
        return false;
    }
    return true;
}

const QString& upsertSql() {
    static const QString sql =
        u"INSERT INTO tracks(folder_id, path, size_bytes, mtime_ms, title, artist, album,"
        "  album_artist, genre, track_no, disc_no, year, duration_ms, bitrate_kbps,"
        "  sample_rate_hz, channels, added_at, missing)"
        " VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, 0)"
        " ON CONFLICT(path) DO UPDATE SET"
        "  folder_id = excluded.folder_id, size_bytes = excluded.size_bytes,"
        "  mtime_ms = excluded.mtime_ms, title = excluded.title, artist = excluded.artist,"
        "  album = excluded.album, album_artist = excluded.album_artist, genre = excluded.genre,"
        "  track_no = excluded.track_no, disc_no = excluded.disc_no, year = excluded.year,"
        "  duration_ms = excluded.duration_ms, bitrate_kbps = excluded.bitrate_kbps,"
        "  sample_rate_hz = excluded.sample_rate_hz, channels = excluded.channels,"
        "  missing = 0"_s; // `added_at`, `play_count`, `last_played_at` and the id are kept
    return sql;
}

} // namespace

ScanSummary scanFolder(QSqlDatabase db, qint64 folderId, const QString& rootPath,
                       const ScanCancelFn& cancelled, const ScanProgressFn& progress) {
    QElapsedTimer clock;
    clock.start();

    const QString root = QDir::cleanPath(rootPath);
    ScanSummary summary;
    summary.folderId = folderId;
    summary.folder = root;

    const auto isCancelled = [&] { return cancelled && cancelled(); };
    const auto finish = [&]() -> ScanSummary {
        summary.elapsedMs = clock.elapsed();
        if (progress) {
            progress(summary);
        }
        return summary;
    };

    const QFileInfo rootInfo(root);
    if (!rootInfo.isDir() || !rootInfo.isReadable()) {
        summary.error = u"The folder is not available: "_s + root;
        return finish();
    }
    if (!db.isOpen()) {
        summary.error = u"The library database is not open"_s;
        return finish();
    }

    // What the database already knows of this folder, by path.
    QHash<QString, KnownTrack> known;
    {
        QSqlQuery query(db);
        query.prepare(
            u"SELECT id, path, size_bytes, mtime_ms, missing FROM tracks WHERE folder_id = ?"_s);
        query.addBindValue(folderId);
        if (!query.exec()) {
            summary.error = query.lastError().text();
            return finish();
        }
        while (query.next()) {
            known.insert(query.value(1).toString(),
                         {query.value(0).toLongLong(), query.value(2).toLongLong(),
                          query.value(3).toLongLong(), query.value(4).toInt() != 0});
        }
    }

    WriteBatch batch(db);
    QSqlQuery upsert(db);
    upsert.prepare(upsertSql());

    QElapsedTimer sinceProgress;
    sinceProgress.start();
    const auto reportProgress = [&] {
        if (progress && sinceProgress.elapsed() >= kProgressEveryMs) {
            sinceProgress.restart();
            summary.elapsedMs = clock.elapsed();
            progress(summary);
        }
    };

    const auto fail = [&](const QString& message) {
        summary.error = message;
        return finish();
    };

    // Walk the tree: files of a folder first, then its sub-folders. Each real folder once.
    struct Pending {
        QString dir;
        int depth;
    };
    QList<Pending> stack{{root, 0}};
    QSet<QString> visited;
    QStringList walked;
    bool stopped = false;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    while (!stack.isEmpty() && !stopped) {
        const Pending current = stack.takeLast();
        const QString canonical = QFileInfo(current.dir).canonicalFilePath();
        if (canonical.isEmpty() || visited.contains(canonical)) {
            continue; // not readable any more, or already walked through another link
        }
        visited.insert(canonical);
        walked.append(current.dir);

        const QFileInfoList entries =
            QDir(current.dir)
                .entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable,
                               QDir::NoSort);
        QList<Pending> subfolders;
        for (const QFileInfo& entry : entries) {
            if (isCancelled()) {
                stopped = true;
                break;
            }
            if (entry.fileName().startsWith(u'.')) {
                continue; // hidden (on Windows QDir only knows the "hidden" attribute, not dot
                          // names)
            }
            if (entry.isDir()) {
                if (current.depth < kMaxDepth) {
                    subfolders.append({entry.filePath(), current.depth + 1});
                }
                continue;
            }
            const QString path = entry.filePath();
            if (!playlist::hasAudioExtension(path)) {
                continue;
            }
            ++summary.seen;
            const qint64 size = entry.size();
            const qint64 mtime = entry.lastModified().toMSecsSinceEpoch();

            const auto row = known.constFind(path);
            const bool isKnown = row != known.constEnd();
            const KnownTrack previous = isKnown ? *row : KnownTrack{};
            if (isKnown) {
                known.erase(row); // what is left at the end is gone from the disk
            }

            if (isKnown && previous.sizeBytes == size && previous.mtimeMs == mtime) {
                ++summary.unchanged;
                if (previous.missing) {
                    if (!batch.begin() ||
                        !runSimple(db, u"UPDATE tracks SET missing = 0 WHERE id = ?"_s,
                                   {previous.id}, &summary.error) ||
                        !batch.written()) {
                        return fail(summary.error.isEmpty() ? db.lastError().text()
                                                            : summary.error);
                    }
                    ++summary.restored;
                }
                reportProgress();
                continue;
            }

            const auto meta = metadata::readMetadata(toFilesystemPath(path));
            if (!meta) {
                ++summary.unreadable; // an existing row, if any, stays as it was
                reportProgress();
                continue;
            }

            if (!batch.begin()) {
                return fail(db.lastError().text());
            }
            int column = 0; // explicit positions: a reused query must not keep appending
            upsert.bindValue(column++, folderId);
            upsert.bindValue(column++, path);
            upsert.bindValue(column++, size);
            upsert.bindValue(column++, mtime);
            upsert.bindValue(column++, text(meta->title));
            upsert.bindValue(column++, text(meta->artist));
            upsert.bindValue(column++, text(meta->album));
            upsert.bindValue(column++, text(meta->albumArtist));
            upsert.bindValue(column++, text(meta->genre));
            upsert.bindValue(column++, meta->track);
            upsert.bindValue(column++, meta->disc);
            upsert.bindValue(column++, meta->year);
            upsert.bindValue(column++, meta->durationMs);
            upsert.bindValue(column++, meta->bitrateKbps);
            upsert.bindValue(column++, meta->sampleRateHz);
            upsert.bindValue(column++, meta->channels);
            upsert.bindValue(column++, now);
            if (!upsert.exec()) {
                return fail(upsert.lastError().text());
            }
            if (!batch.written()) {
                return fail(db.lastError().text());
            }
            ++(isKnown ? summary.updated : summary.added);
            reportProgress();
        }
        for (qsizetype i = subfolders.size() - 1; i >= 0; --i) {
            stack.append(subfolders.at(i)); // popped from the end: the first sub-folder goes first
        }
    }

    // Only a scan that saw everything may conclude that the files left over are gone.
    if (stopped || isCancelled()) {
        summary.cancelled = true;
    } else {
        for (const KnownTrack& gone : std::as_const(known)) {
            if (gone.missing) {
                continue;
            }
            if (!batch.begin() ||
                !runSimple(db, u"UPDATE tracks SET missing = 1 WHERE id = ?"_s, {gone.id},
                           &summary.error) ||
                !batch.written()) {
                return fail(summary.error.isEmpty() ? db.lastError().text() : summary.error);
            }
            ++summary.missing;
        }
    }
    if (!summary.cancelled) {
        if (!batch.begin() ||
            !runSimple(db, u"UPDATE folders SET last_scan_at = ? WHERE id = ?"_s,
                       {QDateTime::currentMSecsSinceEpoch(), folderId}, &summary.error)) {
            return fail(summary.error.isEmpty() ? db.lastError().text() : summary.error);
        }
    }
    if (!batch.commit()) {
        return fail(db.lastError().text());
    }
    upsert.finish();
    if (!summary.cancelled) {
        summary.directories = std::move(walked);
        // A file that was moved shows up as a new row here and a missing one there: join them. Only
        // a scan that added or lost files can have made such a pair.
        if (summary.added > 0 || summary.missing > 0) {
            summary.adopted = adoptMovedFiles(db);
        }
    }
    return finish();
}

} // namespace pulse::library

#include "online/OnlineCache.h"

#include "core/PortableMode.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>
#include <vector>

namespace pulse::online {

namespace {

constexpr int kVersion = 1;

/// The entry in @p path, or an empty object when it is absent, too large, damaged or of another
/// version.
QJsonObject readEntry(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QFileInfo info(path);
    if (!info.isFile() || info.size() > OnlineCache::kMaxEntryBytes) {
        return {};
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject() || doc.object().value(QStringLiteral("v")).toInt() != kVersion) {
        return {};
    }
    return doc.object();
}

void writeEntry(const QString& directory, const QString& path, QJsonObject entry) {
    if (!QDir().mkpath(directory)) {
        return;
    }
    entry.insert(QStringLiteral("v"), kVersion);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return;
    }
    file.write(QJsonDocument(entry).toJson(QJsonDocument::Compact));
    if (!file.commit()) {
        file.cancelWriting();
    }
}

/// Whether a "not found" written at @p at is still to be believed.
bool fresh(const QJsonObject& entry, qint64 nowSec, qint64 ttlSec) {
    const qint64 at = static_cast<qint64>(entry.value(QStringLiteral("at")).toDouble(0));
    return at > 0 && nowSec >= at && nowSec - at < ttlSec;
}

} // namespace

OnlineCache::OnlineCache(QString directory) : m_directory(std::move(directory)) {}

QString OnlineCache::defaultDirectory() {
    if (const std::string portable = core::portableDataDirUtf8(); !portable.empty()) {
        return QString::fromStdString(portable) + QStringLiteral("/online"); // portable (ADR-0051)
    }
    const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
    if (base.isEmpty()) {
        return {};
    }
#ifdef Q_OS_WIN
    return QDir::cleanPath(base + QStringLiteral("/PULSE/online"));
#else
    return QDir::cleanPath(base + QStringLiteral("/pulse/online"));
#endif
}

QString OnlineCache::lyricsFile(const TrackQuery& query) const {
    return QDir(m_directory)
        .filePath(QStringLiteral("lyrics-%1.json").arg(digest(lyricsKey(query))));
}

QString OnlineCache::coverFile(const TrackQuery& query) const {
    return QDir(m_directory).filePath(QStringLiteral("cover-%1.json").arg(digest(coverKey(query))));
}

OnlineCache::LyricsEntry OnlineCache::lyrics(const TrackQuery& query, qint64 nowSec) const {
    LyricsEntry out;
    if (m_directory.isEmpty()) {
        return out;
    }
    const QJsonObject entry = readEntry(lyricsFile(query));
    if (entry.isEmpty()) {
        return out;
    }
    if (entry.value(QStringLiteral("found")).toBool()) {
        lyrics::Lyrics found = lyricsFromText(entry.value(QStringLiteral("text")).toString(),
                                              entry.value(QStringLiteral("synced")).toBool());
        if (!found.isEmpty()) {
            out.state = State::Found;
            out.lyrics = std::move(found);
        }
    } else if (fresh(entry, nowSec, kLyricsNotFoundTtlSec)) {
        out.state = State::NotFound;
    }
    return out;
}

void OnlineCache::storeLyrics(const TrackQuery& query, const LyricsResult& result,
                              qint64 nowSec) const {
    if (m_directory.isEmpty() ||
        (result.status != Status::Ok && result.status != Status::NotFound)) {
        return;
    }
    QJsonObject entry;
    entry.insert(QStringLiteral("at"), static_cast<double>(nowSec));
    entry.insert(QStringLiteral("found"), result.status == Status::Ok);
    if (result.status == Status::Ok) {
        entry.insert(QStringLiteral("synced"), result.lyrics.synced);
        entry.insert(QStringLiteral("text"), result.text);
    }
    writeEntry(m_directory, lyricsFile(query), entry);
}

OnlineCache::CoverEntry OnlineCache::cover(const TrackQuery& query, qint64 nowSec) const {
    CoverEntry out;
    if (m_directory.isEmpty()) {
        return out;
    }
    const QJsonObject entry = readEntry(coverFile(query));
    if (entry.isEmpty()) {
        return out;
    }
    const QString thumb = entry.value(QStringLiteral("thumb")).toString();
    // A thumbnail is a plain file name in the cover store's directory: nothing else is believed.
    if (!thumb.isEmpty()) {
        if (thumb == QFileInfo(thumb).fileName() && !thumb.startsWith(QLatin1Char('.'))) {
            out.state = State::Found;
            out.thumb = thumb;
        }
    } else if (fresh(entry, nowSec, kCoverNotFoundTtlSec)) {
        out.state = State::NotFound;
    }
    return out;
}

void OnlineCache::storeCover(const TrackQuery& query, const QString& thumb, qint64 nowSec) const {
    if (m_directory.isEmpty()) {
        return;
    }
    QJsonObject entry;
    entry.insert(QStringLiteral("at"), static_cast<double>(nowSec));
    entry.insert(QStringLiteral("thumb"), thumb);
    writeEntry(m_directory, coverFile(query), entry);
}

int OnlineCache::trim(qint64 maxBytes) const {
    struct Item {
        QString path;
        qint64 size;
        QDateTime when;
    };
    std::vector<Item> items;
    qint64 total = 0;
    QDirIterator it(m_directory, {QStringLiteral("*.json")}, QDir::Files);
    while (it.hasNext()) {
        it.next();
        const QFileInfo info = it.fileInfo();
        items.push_back({info.absoluteFilePath(), info.size(), info.lastModified()});
        total += info.size();
    }
    if (total <= maxBytes) {
        return 0;
    }
    std::sort(items.begin(), items.end(),
              [](const Item& a, const Item& b) { return a.when < b.when; });
    int removed = 0;
    for (const Item& item : items) {
        if (total <= maxBytes) {
            break;
        }
        if (QFile::remove(item.path)) {
            total -= item.size;
            ++removed;
        }
    }
    return removed;
}

} // namespace pulse::online

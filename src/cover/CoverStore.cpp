#include "cover/CoverStore.h"

#include "core/PortableMode.h"
#include "metadata/EmbeddedCover.h"

#include <QBuffer>
#include <QByteArray>
#include <QCryptographicHash>
#include <QDataStream>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QMutexLocker>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QStringList>

#include <algorithm>
#include <filesystem>
#include <vector>

namespace pulse::cover {

namespace {

constexpr quint32 kIndexMagic = 0x50434F56; // "PCOV"
constexpr quint32 kIndexVersion = 1;
constexpr quint32 kMaxIndexEntries = 5'000'000; // a bigger count is a damaged file
constexpr auto kIndexFile = "index.bin";

/// A picture file next to the audio is not read beyond this (a cover is a few hundred kilobytes).
constexpr qint64 kMaxImageFileBytes = 24LL * 1024 * 1024;
/// Decoding allocates width x height x 4 bytes: a bigger picture (a 40-megapixel scan is the most
/// any cover is) is refused before it is decoded.
constexpr qint64 kMaxPixels = 40LL * 1000 * 1000;
/// A cover is close to square: a thin strip is not one.
constexpr int kMaxAspect = 10;
/// ... and not a speck: the QML side takes a 1-pixel answer to mean "no cover".
constexpr int kMinSide = 8;
constexpr int kJpegQuality = 88;

/// Names of the pictures looked for in a folder, best first, and the extensions tried for each.
const QStringList kFolderStems = {QStringLiteral("cover"), QStringLiteral("folder"),
                                  QStringLiteral("front"), QStringLiteral("album"),
                                  QStringLiteral("albumart")};
const QStringList kFolderExtensions = {QStringLiteral("jpg"), QStringLiteral("jpeg"),
                                       QStringLiteral("png"), QStringLiteral("webp"),
                                       QStringLiteral("bmp")};

/// What a thumbnail's file name looks like (it comes out of the index file: nothing else may be
/// opened).
bool validThumbName(const QString& name) {
    static const QRegularExpression pattern(QStringLiteral("^[0-9a-f]{40}\\.(jpg|png)$"));
    return pattern.match(name).hasMatch();
}

qint64 mtimeMs(const QFileInfo& info) {
    return info.lastModified().toMSecsSinceEpoch();
}

std::filesystem::path toFilesystemPath(const QString& path) {
#ifdef Q_OS_WIN
    return std::filesystem::path(path.toStdU16String());
#else
    return std::filesystem::path(QFile::encodeName(path).toStdString());
#endif
}

/// The picture of @p bytes as a thumbnail-sized image; null when it is not an image we accept.
QImage decodeThumbnail(const QByteArray& bytes) {
    if (bytes.isEmpty() || bytes.size() > kMaxImageFileBytes) {
        return {};
    }
    QBuffer buffer;
    buffer.setData(bytes);
    if (!buffer.open(QIODevice::ReadOnly)) {
        return {};
    }
    QImageReader reader(&buffer);
    reader.setAutoTransform(true); // the camera's rotation of a JPEG
    const QSize size = reader.size();
    if (size.isValid()) {
        if (size.width() < kMinSide || size.height() < kMinSide ||
            static_cast<qint64>(size.width()) * size.height() > kMaxPixels ||
            size.width() > kMaxAspect * size.height() ||
            size.height() > kMaxAspect * size.width()) {
            return {};
        }
        if (size.width() > CoverStore::kThumbnailSize ||
            size.height() > CoverStore::kThumbnailSize) {
            // Formats that can (JPEG) decode straight to the smaller size.
            reader.setScaledSize(size.scaled(CoverStore::kThumbnailSize, CoverStore::kThumbnailSize,
                                             Qt::KeepAspectRatio));
        }
    }
    QImage image = reader.read();
    if (image.isNull() || image.width() < 1 || image.height() < 1) {
        return {};
    }
    if (image.width() > kMaxAspect * image.height() ||
        image.height() > kMaxAspect * image.width()) {
        return {}; // the size was not known before decoding
    }
    if (image.width() > CoverStore::kThumbnailSize || image.height() > CoverStore::kThumbnailSize) {
        image = image.scaled(CoverStore::kThumbnailSize, CoverStore::kThumbnailSize,
                             Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    return image;
}

/// The content of a picture file, empty if it is not a regular readable file of a sane size.
QByteArray readImageFile(const QFileInfo& info) {
    if (!info.isFile() || info.size() <= 0 || info.size() > kMaxImageFileBytes) {
        return {};
    }
    QFile file(info.absoluteFilePath());
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return file.read(kMaxImageFileBytes + 1);
}

/// The picture files of @p dirPath that can be a cover, best first.
QList<QFileInfo> folderCandidates(const QString& dirPath) {
    const QDir dir(dirPath);
    QHash<QString, QString> byLowerName; // "cover.jpg" -> the name as it is on the disk
    const QStringList names = dir.entryList(QDir::Files | QDir::Readable);
    for (const QString& name : names) {
        byLowerName.insert(name.toLower(), name);
    }
    QList<QFileInfo> found;
    for (const QString& stem : kFolderStems) {
        for (const QString& extension : kFolderExtensions) {
            const auto hit = byLowerName.constFind(stem + QLatin1Char('.') + extension);
            if (hit != byLowerName.constEnd()) {
                found.append(QFileInfo(dir.filePath(*hit)));
            }
        }
    }
    return found;
}

} // namespace

CoverStore::CoverStore(QString directory) : m_directory(std::move(directory)) {
    m_sinceFlush.start();
    load();
}

CoverStore::~CoverStore() {
    flush();
}

QString CoverStore::defaultDirectory() {
    if (const std::string portable = core::portableDataDirUtf8(); !portable.empty()) {
        return QString::fromStdString(portable) + QStringLiteral("/covers"); // portable (ADR-0051)
    }
    const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
    if (base.isEmpty()) {
        return {};
    }
#ifdef Q_OS_WIN
    return QDir::cleanPath(base + QStringLiteral("/PULSE/covers"));
#else
    return QDir::cleanPath(base + QStringLiteral("/pulse/covers"));
#endif
}

QString CoverStore::thumbPath(const QString& name) const {
    return QDir(m_directory).filePath(name);
}

bool CoverStore::thumbExists(const QString& name) const {
    return QFileInfo::exists(thumbPath(name));
}

// --- lookup
// -----------------------------------------------------------------------------------------------

QString CoverStore::thumbnailFile(const QString& audioPath) {
    if (m_directory.isEmpty() || audioPath.isEmpty()) {
        return {};
    }
    const QFileInfo info(audioPath);
    if (!info.isFile()) {
        return {};
    }
    const QString key = QDir::cleanPath(info.absoluteFilePath());

    QString name = embeddedThumbnail(key, key, info.size(), mtimeMs(info));
    if (name.isEmpty()) {
        name = folderThumbnail(info.absolutePath());
    }
    return name.isEmpty() ? QString() : thumbPath(name);
}

QImage CoverStore::thumbnail(const QString& audioPath) {
    const QString file = thumbnailFile(audioPath);
    return file.isEmpty() ? QImage() : QImage(file);
}

QString CoverStore::embeddedThumbnail(const QString& key, const QString& nativePath, qint64 size,
                                      qint64 mtime) {
    {
        const QMutexLocker lock(&m_mutex);
        const auto hit = m_tracks.constFind(key);
        if (hit != m_tracks.constEnd() && hit->size == size && hit->mtimeMs == mtime &&
            (hit->thumb.isEmpty() || thumbExists(hit->thumb))) {
            return hit->thumb;
        }
    }

    TrackEntry entry;
    entry.size = size;
    entry.mtimeMs = mtime;
    if (const auto cover = pulse::metadata::readEmbeddedCover(toFilesystemPath(nativePath))) {
        entry.thumb = storeThumbnail(QByteArray(reinterpret_cast<const char*>(cover->data.data()),
                                                static_cast<qsizetype>(cover->data.size())));
    }
    {
        const QMutexLocker lock(&m_mutex);
        m_tracks.insert(key, entry);
        m_dirty = true;
    }
    return entry.thumb;
}

QString CoverStore::folderThumbnail(const QString& dirPath) {
    const QFileInfo dir(dirPath);
    const qint64 dirMtime = mtimeMs(dir);

    FolderEntry old;
    bool haveOld = false;
    {
        const QMutexLocker lock(&m_mutex);
        const auto hit = m_folders.constFind(dirPath);
        if (hit != m_folders.constEnd()) {
            old = *hit;
            haveOld = true;
        }
    }
    // The image the old answer was made from is still the same file.
    const auto sourceUnchanged = [&old](const QFileInfo& src) {
        return src.isFile() && src.absoluteFilePath() == old.srcPath && src.size() == old.srcSize &&
               mtimeMs(src) == old.srcMtimeMs;
    };
    if (haveOld && old.dirMtimeMs == dirMtime &&
        (old.srcPath.isEmpty() || sourceUnchanged(QFileInfo(old.srcPath))) &&
        (old.thumb.isEmpty() || thumbExists(old.thumb))) {
        return old.thumb;
    }

    // Something in the folder moved (or the answer is new): look for the best picture again.
    FolderEntry entry;
    entry.dirMtimeMs = dirMtime;
    const QList<QFileInfo> candidates = folderCandidates(dirPath);
    if (haveOld && !old.srcPath.isEmpty() && !candidates.isEmpty() &&
        sourceUnchanged(candidates.first()) && thumbExists(old.thumb)) {
        entry = old; // same best picture as before: no need to decode it again
        entry.dirMtimeMs = dirMtime;
    } else {
        for (const QFileInfo& candidate : candidates) {
            const QString name = storeThumbnail(readImageFile(candidate));
            if (!name.isEmpty()) {
                entry.srcPath = candidate.absoluteFilePath();
                entry.srcSize = candidate.size();
                entry.srcMtimeMs = mtimeMs(candidate);
                entry.thumb = name;
                break;
            }
        }
    }
    {
        const QMutexLocker lock(&m_mutex);
        m_folders.insert(dirPath, entry);
        m_dirty = true;
    }
    return entry.thumb;
}

// --- thumbnails
// -------------------------------------------------------------------------------------------

QString CoverStore::storeThumbnail(const QByteArray& bytes) {
    if (bytes.isEmpty() || bytes.size() > kMaxImageFileBytes) {
        return {};
    }
    // Named after the source picture: the tracks of an album carrying the same one share a
    // thumbnail.
    const QString stem = QString::fromLatin1(
        QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex().left(40));
    for (const QString& extension : {QStringLiteral(".jpg"), QStringLiteral(".png")}) {
        if (thumbExists(stem + extension)) {
            return stem + extension;
        }
    }

    QImage image = decodeThumbnail(bytes);
    if (image.isNull()) {
        return {};
    }
    if (!QDir().mkpath(m_directory)) {
        return {};
    }
    const bool alpha = image.hasAlphaChannel();
    if (!alpha) {
        image = image.convertToFormat(QImage::Format_RGB32);
    }
    // JPEG for photographs, PNG for what has transparency (and when no JPEG writer is installed).
    for (const bool png : {alpha, true}) {
        const QString name = stem + (png ? QStringLiteral(".png") : QStringLiteral(".jpg"));
        QSaveFile file(thumbPath(name));
        if (!file.open(QIODevice::WriteOnly)) {
            return {};
        }
        if (image.save(&file, png ? "PNG" : "JPEG", png ? -1 : kJpegQuality) && file.commit()) {
            return name;
        }
        file.cancelWriting();
        // Another thread may have stored this very picture meanwhile: its file is complete (it was
        // written aside and renamed), and on Windows two renames onto the same name can collide.
        if (thumbExists(name)) {
            return name;
        }
    }
    return {};
}

QString CoverStore::addPicture(const QByteArray& bytes) {
    return m_directory.isEmpty() ? QString() : storeThumbnail(bytes);
}

QString CoverStore::pathOfThumbnail(const QString& name) const {
    // A plain file name of the cache, never a path out of it.
    if (m_directory.isEmpty() || name.isEmpty() || name != QFileInfo(name).fileName() ||
        name.startsWith(QLatin1Char('.')) || name == QLatin1String(kIndexFile) ||
        !thumbExists(name)) {
        return {};
    }
    return thumbPath(name);
}

int CoverStore::trim(qint64 maxBytes) {
    struct Item {
        QString path;
        qint64 size;
        QDateTime when;
    };
    std::vector<Item> items;
    qint64 total = 0;
    QDirIterator it(m_directory, {QStringLiteral("*.jpg"), QStringLiteral("*.png")}, QDir::Files);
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

// --- index
// ------------------------------------------------------------------------------------------------

void CoverStore::load() {
    if (m_directory.isEmpty()) {
        return;
    }
    QFile file(thumbPath(QString::fromLatin1(kIndexFile)));
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    QDataStream in(&file);
    in.setVersion(QDataStream::Qt_6_0);
    quint32 magic = 0;
    quint32 version = 0;
    quint32 trackCount = 0;
    in >> magic >> version >> trackCount;
    if (in.status() != QDataStream::Ok || magic != kIndexMagic || version != kIndexVersion ||
        trackCount > kMaxIndexEntries) {
        return; // not ours, a newer one, or damaged: start empty (it is only a cache)
    }

    QHash<QString, TrackEntry> tracks;
    for (quint32 i = 0; i < trackCount; ++i) {
        QString key;
        TrackEntry entry;
        in >> key >> entry.size >> entry.mtimeMs >> entry.thumb;
        if (in.status() != QDataStream::Ok ||
            (!entry.thumb.isEmpty() && !validThumbName(entry.thumb))) {
            return;
        }
        tracks.insert(key, entry);
    }
    quint32 folderCount = 0;
    in >> folderCount;
    if (in.status() != QDataStream::Ok || folderCount > kMaxIndexEntries) {
        return;
    }
    QHash<QString, FolderEntry> folders;
    for (quint32 i = 0; i < folderCount; ++i) {
        QString key;
        FolderEntry entry;
        in >> key >> entry.dirMtimeMs >> entry.srcPath >> entry.srcSize >> entry.srcMtimeMs >>
            entry.thumb;
        if (in.status() != QDataStream::Ok ||
            (!entry.thumb.isEmpty() && !validThumbName(entry.thumb))) {
            return;
        }
        folders.insert(key, entry);
    }
    m_tracks = std::move(tracks);
    m_folders = std::move(folders);
}

void CoverStore::flush() {
    if (m_directory.isEmpty()) {
        return;
    }
    const QMutexLocker flushing(&m_flushMutex);
    QByteArray bytes;
    {
        const QMutexLocker lock(&m_mutex);
        if (!m_dirty) {
            return;
        }
        QDataStream out(&bytes, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        out << kIndexMagic << kIndexVersion << static_cast<quint32>(m_tracks.size());
        for (auto it = m_tracks.constBegin(); it != m_tracks.constEnd(); ++it) {
            out << it.key() << it->size << it->mtimeMs << it->thumb;
        }
        out << static_cast<quint32>(m_folders.size());
        for (auto it = m_folders.constBegin(); it != m_folders.constEnd(); ++it) {
            out << it.key() << it->dirMtimeMs << it->srcPath << it->srcSize << it->srcMtimeMs
                << it->thumb;
        }
        m_dirty = false;
    }
    bool written = false;
    if (QDir().mkpath(m_directory)) {
        QSaveFile file(thumbPath(QString::fromLatin1(kIndexFile)));
        written =
            file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit();
    }
    {
        const QMutexLocker lock(&m_mutex);
        if (!written) {
            m_dirty = true; // try again next time
        }
    }
    m_sinceFlush.restart();
}

void CoverStore::flushIfDue(int minIntervalMs) {
    bool due = false;
    {
        const QMutexLocker lock(&m_mutex);
        due = m_dirty && m_sinceFlush.hasExpired(minIntervalMs);
    }
    if (due) {
        flush();
    }
}

} // namespace pulse::cover

// Covers (phase 9.1): the picture inside the tags, the picture next to the file, the thumbnail
// cache. The audio files are the fixtures of tests/data, given a picture with TagLib itself.

#include "cover/CoverStore.h"
#include "metadata/EmbeddedCover.h"

#include <QBuffer>
#include <QByteArray>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QPainter>
#include <QTemporaryDir>
#include <QtTest>

#include <fileref.h>
#include <tbytevector.h>
#include <tlist.h>
#include <tmap.h>
#include <tpropertymap.h>
#include <tstring.h>
#include <tvariant.h>

#include <atomic>
#include <filesystem>
#include <thread>
#include <vector>

using pulse::cover::CoverStore;
using pulse::metadata::readEmbeddedCover;

namespace {

QString fixture(const char* name) {
    return QString::fromUtf8(PULSE_SOURCE_DIR) + "/tests/data/" + name;
}

std::filesystem::path toPath(const QString& s) {
    return std::filesystem::path(QFile::encodeName(s).toStdString());
}

/// A picture of @p size whose look depends on @p seed (so two seeds never give the same bytes).
QImage picture(int w, int h, int seed) {
    QImage image(w, h, QImage::Format_RGB32);
    image.fill(QColor::fromHsv((seed * 47) % 360, 200, 220));
    QPainter painter(&image);
    painter.setPen(Qt::white);
    painter.drawLine(0, 0, w - 1, h - 1);
    return image;
}

QByteArray encode(const QImage& image, const char* format) {
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, format);
    return bytes;
}

QByteArray png(int w, int h, int seed) {
    return encode(picture(w, h, seed), "PNG");
}

bool writeFile(const QString& path, const QByteArray& bytes) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

/// Gives @p path the pictures of @p list ({bytes, mime, type}) through TagLib's generic "PICTURE"
/// property.
struct Picture {
    QByteArray bytes;
    const char* mime = "image/png";
    const char* type = "Front Cover";
};
bool setPictures(const QString& path, const std::vector<Picture>& list) {
    TagLib::FileRef file(path.toLocal8Bit().constData());
    if (file.isNull()) {
        return false;
    }
    TagLib::List<TagLib::VariantMap> pictures;
    for (const Picture& p : list) {
        TagLib::VariantMap map;
        map["data"] =
            TagLib::ByteVector(p.bytes.constData(), static_cast<unsigned int>(p.bytes.size()));
        map["mimeType"] = TagLib::String(p.mime);
        map["pictureType"] = TagLib::String(p.type);
        pictures.append(map);
    }
    return file.setComplexProperties("PICTURE", pictures) && file.save();
}

/// A copy of a fixture in @p dir under @p name.
QString copyFixture(const char* fixtureName, const QString& dir, const QString& name) {
    const QString target = QDir(dir).filePath(name);
    QFile::remove(target);
    return QFile::copy(fixture(fixtureName), target) ? target : QString();
}

int countThumbnails(const QString& dir) {
    return static_cast<int>(QDir(dir).entryList({"*.jpg", "*.png"}, QDir::Files).size());
}

/// A PNG that claims to be @p w x @p h with nothing behind it (a decompression bomb's header).
QByteArray pngHeaderOnly(quint32 w, quint32 h) {
    const auto be32 = [](quint32 v) {
        QByteArray b;
        for (int shift = 24; shift >= 0; shift -= 8) {
            b.append(static_cast<char>((v >> shift) & 0xFF));
        }
        return b;
    };
    const auto crc32 = [](const QByteArray& data) {
        quint32 crc = 0xFFFFFFFFU;
        for (const char c : data) {
            crc ^= static_cast<quint8>(c);
            for (int i = 0; i < 8; ++i) {
                crc = (crc & 1U) != 0 ? (crc >> 1) ^ 0xEDB88320U : crc >> 1;
            }
        }
        return ~crc;
    };
    QByteArray ihdr = "IHDR" + be32(w) + be32(h);
    ihdr.append(char(8)).append(char(2)).append(char(0)).append(char(0)).append(
        char(0)); // 8 bit RGB
    QByteArray out = QByteArray::fromHex("89504e470d0a1a0a");
    out += be32(13) + ihdr + be32(crc32(ihdr));
    return out;
}

} // namespace

class TestCover : public QObject {
    Q_OBJECT

private slots:
    void init();

    void embeddedCoverOfEveryFormat_data();
    void embeddedCoverOfEveryFormat();
    void frontCoverIsPreferred();
    void firstPictureWhenNoneIsTheFrontCover();
    void noPictureGivesNothing();
    void unreadableFilesGiveNothing();

    void thumbnailIsScaledDownNeverUp();
    void embeddedBeatsTheFolder();
    void folderNamesAndTheirOrder_data();
    void folderNamesAndTheirOrder();
    void noCoverAtAll();
    void aCoverAddedLaterIsSeen();
    void aReplacedFolderImageIsSeen();
    void aRemovedFolderImageIsForgotten();
    void tracksOfAnAlbumShareOneThumbnail();
    void goneOrNotAFileGivesNothing();

    void unusableImagesAreRefused_data();
    void unusableImagesAreRefused();
    void anUndecodableEmbeddedPictureFallsBackToTheFolder();

    void theIndexSurvivesARestart();
    void aTamperedIndexIsIgnored_data();
    void aTamperedIndexIsIgnored();
    void aMissingThumbnailIsRebuilt();
    void trimDeletesTheOldestFirst();
    void severalThreadsAtOnce();

private:
    QTemporaryDir m_dir;
    QString m_music; ///< audio files and pictures
    QString m_cache; ///< the store's directory
};

void TestCover::init() {
    QVERIFY(m_dir.isValid());
    QDir(m_dir.path()).removeRecursively();
    m_music = m_dir.filePath("music");
    m_cache = m_dir.filePath("cache");
    QVERIFY(QDir().mkpath(m_music));
}

// --- the picture inside the tags
// -----------------------------------------------------------------------------

void TestCover::embeddedCoverOfEveryFormat_data() {
    QTest::addColumn<QString>("file");
    QTest::newRow("flac") << "sine.flac";
    QTest::newRow("mp3 (ID3v2 APIC)") << "sine.mp3";
    QTest::newRow("ogg vorbis") << "sine.ogg";
    QTest::newRow("m4a (covr)") << "sine.m4a";
    QTest::newRow("opus") << "sine.opus";
}

void TestCover::embeddedCoverOfEveryFormat() {
    QFETCH(QString, file);
    const QString path = copyFixture(file.toUtf8().constData(), m_music, file);
    QVERIFY(!path.isEmpty());
    const QByteArray image = png(40, 30, 1);
    QVERIFY2(setPictures(path, {{image, "image/png", "Front Cover"}}),
             "TagLib could not write the picture");

    const auto cover = readEmbeddedCover(toPath(path));
    QVERIFY(cover.has_value());
    QCOMPARE(QByteArray(reinterpret_cast<const char*>(cover->data.data()),
                        static_cast<qsizetype>(cover->data.size())),
             image);
}

void TestCover::frontCoverIsPreferred() {
    const QString path = copyFixture("sine.mp3", m_music, "a.mp3");
    const QByteArray back = png(40, 30, 1);
    const QByteArray front = png(40, 30, 2);
    QVERIFY(setPictures(path,
                        {{back, "image/png", "Back Cover"}, {front, "image/png", "Front Cover"}}));

    const auto cover = readEmbeddedCover(toPath(path));
    QVERIFY(cover.has_value());
    QCOMPARE(QByteArray(reinterpret_cast<const char*>(cover->data.data()),
                        static_cast<qsizetype>(cover->data.size())),
             front);
}

void TestCover::firstPictureWhenNoneIsTheFrontCover() {
    const QString path = copyFixture("sine.mp3", m_music, "a.mp3");
    const QByteArray artist = png(40, 30, 3);
    const QByteArray leaflet = png(40, 30, 4);
    QVERIFY(setPictures(path,
                        {{artist, "image/png", "Artist"}, {leaflet, "image/png", "Leaflet Page"}}));

    const auto cover = readEmbeddedCover(toPath(path));
    QVERIFY(cover.has_value());
    QCOMPARE(QByteArray(reinterpret_cast<const char*>(cover->data.data()),
                        static_cast<qsizetype>(cover->data.size())),
             artist);
}

void TestCover::noPictureGivesNothing() {
    QVERIFY(!readEmbeddedCover(toPath(fixture("sine.flac"))).has_value());
    QVERIFY(!readEmbeddedCover(toPath(fixture("sine.mp3"))).has_value());
}

void TestCover::unreadableFilesGiveNothing() {
    QVERIFY(!readEmbeddedCover(toPath(m_music + "/missing.flac")).has_value());
    const QString text = m_music + "/notes.txt";
    QVERIFY(writeFile(text, "not audio at all"));
    QVERIFY(!readEmbeddedCover(toPath(text)).has_value());
    const QString empty = m_music + "/empty.mp3";
    QVERIFY(writeFile(empty, {}));
    QVERIFY(!readEmbeddedCover(toPath(empty)).has_value());
    QVERIFY(!readEmbeddedCover(toPath(m_music)).has_value()); // a directory
}

// --- the store
// --------------------------------------------------------------------------------------------

void TestCover::thumbnailIsScaledDownNeverUp() {
    CoverStore store(m_cache);
    const QString big = copyFixture("sine.flac", m_music, "big.flac");
    const QString small = copyFixture("sine.mp3", m_music, "small.mp3");
    QVERIFY(setPictures(big, {{png(1200, 600, 5), "image/png", "Front Cover"}}));
    QVERIFY(setPictures(small, {{png(100, 80, 6), "image/png", "Front Cover"}}));

    const QImage a = store.thumbnail(big);
    QVERIFY(!a.isNull());
    QCOMPARE(a.width(), CoverStore::kThumbnailSize);
    QCOMPARE(a.height(), CoverStore::kThumbnailSize / 2); // the shape is kept
    const QImage b = store.thumbnail(small);
    QCOMPARE(b.size(), QSize(100, 80)); // not enlarged

    const QString file = store.thumbnailFile(big);
    QVERIFY(file.startsWith(m_cache));
    QVERIFY(QFileInfo::exists(file));
}

void TestCover::embeddedBeatsTheFolder() {
    CoverStore store(m_cache);
    const QString track = copyFixture("sine.flac", m_music, "t.flac");
    QVERIFY(setPictures(track, {{png(64, 64, 7), "image/png", "Front Cover"}}));
    QVERIFY(picture(64, 64, 8).save(m_music + "/cover.jpg"));

    const QImage thumb = store.thumbnail(track);
    QVERIFY(!thumb.isNull());
    // Told apart by its colour: the picture of seed 7, not the folder's seed 8 (the thumbnail is a
    // JPEG: lossy).
    const QColor expected = QColor::fromHsv((7 * 47) % 360, 200, 220);
    QVERIFY(qAbs(thumb.pixelColor(thumb.width() - 6, 4).hue() - expected.hue()) < 12);
}

void TestCover::folderNamesAndTheirOrder_data() {
    QTest::addColumn<QStringList>(
        "names"); // every file is a picture of a different seed: names[0] is seed 1…
    QTest::addColumn<int>("winner"); // index in `names` of the one used

    QTest::newRow("cover.jpg") << QStringList{"cover.jpg"} << 0;
    QTest::newRow("folder.jpg") << QStringList{"folder.jpg"} << 0;
    QTest::newRow("front.png") << QStringList{"front.png"} << 0;
    QTest::newRow("album.jpeg") << QStringList{"album.jpeg"} << 0;
    QTest::newRow("AlbumArt.PNG (any case)") << QStringList{"AlbumArt.PNG"} << 0;
    QTest::newRow("Folder.JPG (any case)") << QStringList{"Folder.JPG"} << 0;
    QTest::newRow("cover beats folder") << QStringList{"folder.jpg", "cover.png"} << 1;
    QTest::newRow("folder beats front") << QStringList{"front.jpg", "folder.png"} << 1;
    QTest::newRow("jpg beats png") << QStringList{"cover.png", "cover.jpg"} << 1;
    QTest::newRow("other names are not covers") << QStringList{"holiday.jpg", "cover.jpg"} << 1;
}

void TestCover::folderNamesAndTheirOrder() {
    QFETCH(QStringList, names);
    QFETCH(int, winner);
    CoverStore store(m_cache);
    const QString track = copyFixture("sine.flac", m_music, "t.flac");
    for (int i = 0; i < names.size(); ++i) {
        const QString file = m_music + "/" + names[i];
        const QByteArray bytes = names[i].endsWith("png", Qt::CaseInsensitive)
                                     ? png(50, 50, i + 1)
                                     : encode(picture(50, 50, i + 1), "JPEG");
        QVERIFY(writeFile(file, bytes));
    }
    const QImage thumb = store.thumbnail(track);
    QVERIFY(!thumb.isNull());
    // The winner is told apart by its colour (the seed).
    const QColor expected = QColor::fromHsv(((winner + 1) * 47) % 360, 200, 220);
    const QColor got = thumb.pixelColor(thumb.width() - 6, 4);
    QVERIFY2(qAbs(got.hue() - expected.hue()) < 12,
             qPrintable(QString("hue %1 expected %2").arg(got.hue()).arg(expected.hue())));
}

void TestCover::noCoverAtAll() {
    CoverStore store(m_cache);
    const QString track = copyFixture("sine.flac", m_music, "t.flac");
    QVERIFY(writeFile(m_music + "/holiday.jpg", encode(picture(50, 50, 1), "JPEG")));
    QVERIFY(store.thumbnailFile(track).isEmpty());
    QVERIFY(store.thumbnail(track).isNull());
    QVERIFY(!QDir(m_cache).exists() || countThumbnails(m_cache) == 0);
}

void TestCover::aCoverAddedLaterIsSeen() {
    CoverStore store(m_cache);
    const QString track = copyFixture("sine.flac", m_music, "t.flac");
    QVERIFY(store.thumbnailFile(track).isEmpty()); // remembered as "none"
    QTest::qSleep(60);                             // the folder's date has to differ
    QVERIFY(writeFile(m_music + "/cover.png", png(50, 50, 1)));
    QVERIFY(!store.thumbnailFile(track).isEmpty());
}

void TestCover::aReplacedFolderImageIsSeen() {
    CoverStore store(m_cache);
    const QString track = copyFixture("sine.flac", m_music, "t.flac");
    QVERIFY(writeFile(m_music + "/cover.png", png(50, 50, 1)));
    const QString first = store.thumbnailFile(track);
    QVERIFY(!first.isEmpty());
    QTest::qSleep(60);
    QVERIFY(writeFile(m_music + "/cover.png", png(60, 60, 2)));
    const QString second = store.thumbnailFile(track);
    QVERIFY(!second.isEmpty());
    QVERIFY(first != second);
}

void TestCover::aRemovedFolderImageIsForgotten() {
    CoverStore store(m_cache);
    const QString track = copyFixture("sine.flac", m_music, "t.flac");
    QVERIFY(writeFile(m_music + "/cover.png", png(50, 50, 1)));
    QVERIFY(!store.thumbnailFile(track).isEmpty());
    QTest::qSleep(60);
    QVERIFY(QFile::remove(m_music + "/cover.png"));
    QVERIFY(store.thumbnailFile(track).isEmpty());
}

void TestCover::tracksOfAnAlbumShareOneThumbnail() {
    CoverStore store(m_cache);
    const QByteArray image = png(200, 200, 9);
    QStringList thumbs;
    for (int i = 0; i < 4; ++i) {
        const QString track = copyFixture("sine.mp3", m_music, QString("%1.mp3").arg(i));
        QVERIFY(setPictures(track, {{image, "image/png", "Front Cover"}}));
        thumbs << store.thumbnailFile(track);
    }
    QVERIFY(!thumbs.first().isEmpty());
    QCOMPARE(thumbs.count(thumbs.first()), 4);
    QCOMPARE(countThumbnails(m_cache), 1);
}

void TestCover::goneOrNotAFileGivesNothing() {
    CoverStore store(m_cache);
    QVERIFY(writeFile(m_music + "/cover.png", png(50, 50, 1)));
    QVERIFY(store.thumbnailFile(m_music + "/gone.flac").isEmpty());
    QVERIFY(store.thumbnailFile(m_music).isEmpty()); // a directory
    QVERIFY(store.thumbnailFile(QString()).isEmpty());
}

// --- what we refuse
// -----------------------------------------------------------------------------------------

void TestCover::unusableImagesAreRefused_data() {
    QTest::addColumn<QByteArray>("bytes");
    QTest::newRow("text") << QByteArray("this is not a picture");
    QTest::newRow("truncated png") << png(300, 300, 1).left(80);
    QTest::newRow("png header of a 100000 x 100000 picture") << pngHeaderOnly(100000, 100000);
    // A real, valid picture (flat grey: a few kilobytes of PNG) that is over the pixel limit: only
    // the limit refuses it.
    {
        QImage huge(6400, 6400, QImage::Format_Grayscale8);
        huge.fill(Qt::gray);
        QTest::newRow("41 megapixels") << encode(huge, "PNG");
    }
    QTest::newRow("a speck") << png(4, 4, 1);
    QTest::newRow("a thin strip") << png(2000, 20, 1);
    QTest::newRow("a thin column") << png(20, 2000, 1);
    QTest::newRow("random bytes") << QByteArray(5000, '\x5a');
    QTest::newRow("larger than the limit") << QByteArray(25 * 1024 * 1024, '\0');
}

void TestCover::unusableImagesAreRefused() {
    QFETCH(QByteArray, bytes);
    CoverStore store(m_cache);
    const QString track = copyFixture("sine.flac", m_music, "t.flac");
    QVERIFY(writeFile(m_music + "/cover.jpg", bytes));
    QVERIFY(writeFile(m_music + "/folder.png", bytes));
    QVERIFY(store.thumbnailFile(track).isEmpty());
    QVERIFY(!QDir(m_cache).exists() || countThumbnails(m_cache) == 0);
}

void TestCover::anUndecodableEmbeddedPictureFallsBackToTheFolder() {
    CoverStore store(m_cache);
    const QString track = copyFixture("sine.flac", m_music, "t.flac");
    QVERIFY(
        setPictures(track, {{QByteArray("garbage, not an image"), "image/jpeg", "Front Cover"}}));
    QVERIFY(writeFile(m_music + "/cover.png", png(50, 50, 1)));
    QVERIFY(!store.thumbnailFile(track).isEmpty());
}

// --- the cache
// --------------------------------------------------------------------------------------------

void TestCover::theIndexSurvivesARestart() {
    const QString track = copyFixture("sine.flac", m_music, "t.flac");
    QVERIFY(setPictures(track, {{png(64, 64, 1), "image/png", "Front Cover"}}));
    const QString other = copyFixture("sine.mp3", m_music, "o.mp3");
    QVERIFY(writeFile(m_music + "/cover.png", png(64, 64, 2)));

    QString first;
    QString firstOther;
    {
        CoverStore store(m_cache);
        first = store.thumbnailFile(track);
        firstOther = store.thumbnailFile(other);
        QVERIFY(!first.isEmpty());
        QVERIFY(!firstOther.isEmpty());
    } // written when the store goes away
    QVERIFY(QFileInfo::exists(m_cache + "/index.bin"));

    // Damage the files in a way that keeps their size and date: only the index can still say what
    // they hold.
    for (const QString& path : {track, other}) {
        const QFileInfo info(path);
        const QDateTime when = info.lastModified();
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadWrite));
        QVERIFY(file.write(QByteArray(static_cast<qsizetype>(info.size()), '\0')) == info.size());
        QVERIFY(file.flush());
        QVERIFY(file.setFileTime(when, QFileDevice::FileModificationTime));
        file.close();
    }
    QFile::remove(m_music +
                  "/cover.png"); // the folder's image is gone too, and the folder has changed

    CoverStore again(m_cache);
    QCOMPARE(again.thumbnailFile(track), first); // not read again
    // (the second file had no picture of its own: the folder is looked at again, now empty)
    QVERIFY(again.thumbnailFile(other).isEmpty());
}

void TestCover::aTamperedIndexIsIgnored_data() {
    QTest::addColumn<QByteArray>("index");

    const auto stream = [](auto fill) {
        QByteArray bytes;
        QDataStream out(&bytes, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        fill(out);
        return bytes;
    };
    const QString track = QStringLiteral("TRACK");
    // A thumbnail name that climbs out of the cache directory.
    QTest::newRow("path in a thumbnail name") << stream([&](QDataStream& out) {
        out << quint32(0x50434F56) << quint32(1) << quint32(1) << track << qint64(1) << qint64(1)
            << QStringLiteral("../../outside.jpg") << quint32(0);
    });
    QTest::newRow("absolute thumbnail name") << stream([&](QDataStream& out) {
        out << quint32(0x50434F56) << quint32(1) << quint32(1) << track << qint64(1) << qint64(1)
            << QStringLiteral("/etc/passwd") << quint32(0);
    });
    QTest::newRow("absurd count") << stream([&](QDataStream& out) {
        out << quint32(0x50434F56) << quint32(1) << quint32(0xFFFFFFFFU);
    });
    QTest::newRow("newer version") << stream([&](QDataStream& out) {
        out << quint32(0x50434F56) << quint32(99) << quint32(0) << quint32(0);
    });
    QTest::newRow("truncated") << stream(
        [&](QDataStream& out) { out << quint32(0x50434F56) << quint32(1) << quint32(5); });
    QTest::newRow("not an index") << QByteArray("hello, I am not an index file at all");
    QTest::newRow("empty") << QByteArray();
}

void TestCover::aTamperedIndexIsIgnored() {
    QFETCH(QByteArray, index);
    QVERIFY(QDir().mkpath(m_cache));
    QVERIFY(writeFile(m_cache + "/index.bin", index));
    const QString outside = m_dir.filePath("outside.jpg");
    QVERIFY(writeFile(outside, "secret"));

    CoverStore store(m_cache);
    const QString track = copyFixture("sine.flac", m_music, "t.flac");
    QVERIFY(setPictures(track, {{png(64, 64, 1), "image/png", "Front Cover"}}));
    const QString file = store.thumbnailFile(track);
    QVERIFY(!file.isEmpty());
    QVERIFY2(file.startsWith(m_cache + "/"), qPrintable(file)); // never a path out of the cache
    QCOMPARE(QFile(outside).size(), qint64(6));
}

void TestCover::aMissingThumbnailIsRebuilt() {
    CoverStore store(m_cache);
    const QString track = copyFixture("sine.flac", m_music, "t.flac");
    QVERIFY(setPictures(track, {{png(64, 64, 1), "image/png", "Front Cover"}}));
    const QString file = store.thumbnailFile(track);
    QVERIFY(QFile::remove(file));
    QCOMPARE(store.thumbnailFile(track), file);
    QVERIFY(QFileInfo::exists(file));
}

void TestCover::trimDeletesTheOldestFirst() {
    QVERIFY(QDir().mkpath(m_cache));
    const QDateTime base = QDateTime::currentDateTime().addDays(-10);
    QStringList names;
    for (int i = 0; i < 6; ++i) {
        const QString name = QString("%1.jpg").arg(QString(40, QChar('a' + i)));
        QVERIFY(writeFile(m_cache + "/" + name, QByteArray(1000, 'x')));
        QFile file(m_cache + "/" + name);
        QVERIFY(file.open(QIODevice::ReadWrite));
        QVERIFY(file.setFileTime(base.addDays(i),
                                 QFileDevice::FileModificationTime)); // 'a' is the oldest
        names << name;
    }
    CoverStore store(m_cache);
    QCOMPARE(store.trim(100'000), 0); // fits
    QCOMPARE(store.trim(3500), 3);    // 6000 -> 3000 bytes: the three oldest go
    for (int i = 0; i < 6; ++i) {
        QCOMPARE(QFileInfo::exists(m_cache + "/" + names[i]), i >= 3);
    }
}

void TestCover::severalThreadsAtOnce() {
    CoverStore store(m_cache);
    QStringList tracks;
    for (int album = 0; album < 5; ++album) {
        const QString dir = m_music + QString("/album%1").arg(album);
        QVERIFY(QDir().mkpath(dir));
        const QByteArray image = png(400, 400, album + 10);
        for (int t = 0; t < 6; ++t) {
            const QString track = copyFixture("sine.mp3", dir, QString("%1.mp3").arg(t));
            // Half of the albums carry the picture in the tags, the others have a cover.png.
            if (album % 2 == 0) {
                QVERIFY(setPictures(track, {{image, "image/png", "Front Cover"}}));
            }
            tracks << track;
        }
        if (album % 2 != 0) {
            QVERIFY(writeFile(dir + "/cover.png", image));
        }
    }

    std::atomic<int> empty{0};
    std::vector<std::thread> threads;
    for (int n = 0; n < 4; ++n) {
        threads.emplace_back([&, n] {
            for (int round = 0; round < 3; ++round) {
                for (int i = 0; i < tracks.size(); ++i) {
                    const QString& track = tracks[(i + n * 7) % tracks.size()];
                    if (store.thumbnailFile(track).isEmpty()) {
                        ++empty;
                    }
                    store.flushIfDue(1);
                }
            }
        });
    }
    for (std::thread& t : threads) {
        t.join();
    }
    QCOMPARE(empty.load(), 0);
    QCOMPARE(countThumbnails(m_cache), 5); // one per album, however many threads asked
}

QTEST_GUILESS_MAIN(TestCover)
#include "test_cover.moc"

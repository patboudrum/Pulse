#include "ZipBuilder.h"
#include "skins/SkinPath.h"
#include "skins/ZipArchive.h"

#include <QTemporaryDir>
#include <QtTest>

using pulse::skins::ZipArchive;
using pulse::skins::ZipLimits;

using namespace Qt::StringLiterals;

class TestZip : public QObject {
    Q_OBJECT

private slots:
    void roundTripStoredAndDeflated();
    void directoriesAreNotListed();
    void opensAFileFromDisk();
    void readRespectsTheCallersLimit();
    void unsafePathsAreRejected_data();
    void unsafePathsAreRejected();
    void rejectedArchives_data();
    void rejectedArchives();
    void limitsAreEnforced();
    void corruptDataIsDetectedOnRead_data();
    void corruptDataIsDetectedOnRead();
    void garbageIsRejected();
    void corruptedArchivesNeverCrash();
    void safePathRules_data();
    void safePathRules();
};

namespace {

QByteArray sample() {
    return QByteArray("PULSE skin data, repeated: ") + QByteArray(2000, 'x');
}

std::unique_ptr<ZipArchive> parse(const QByteArray& zip, QString* error = nullptr,
                                  const ZipLimits& limits = {}) {
    return ZipArchive::fromData(zip, error, limits);
}

} // namespace

void TestZip::roundTripStoredAndDeflated() {
    ZipBuilder zip;
    zip.add(u"a.txt"_s, sample(), 8).add(u"dir/b.bin"_s, sample(), 0).add(u"empty"_s, {}, 0);
    QString error;
    const auto archive = parse(zip.build(), &error);
    QVERIFY2(archive, qPrintable(error));
    QCOMPARE(archive->fileNames(), (QStringList{u"a.txt"_s, u"dir/b.bin"_s, u"empty"_s}));
    QCOMPARE(archive->read(u"a.txt"_s, 1 << 20, &error).value(), sample());
    QCOMPARE(archive->read(u"dir/b.bin"_s, 1 << 20, &error).value(), sample());
    QCOMPARE(archive->read(u"empty"_s, 10, &error).value(), QByteArray());
    QCOMPARE(archive->size(u"a.txt"_s).value(), qint64(sample().size()));
    QVERIFY(!archive->contains(u"nope"_s));
    QVERIFY(!archive->read(u"nope"_s, 100, &error));
}

void TestZip::directoriesAreNotListed() {
    ZipBuilder zip;
    zip.addDirectory(u"fonts"_s).add(u"fonts/x.ttf"_s, "abc", 0);
    const auto archive = parse(zip.build());
    QVERIFY(archive);
    QCOMPARE(archive->fileNames(), QStringList{u"fonts/x.ttf"_s});
}

void TestZip::opensAFileFromDisk() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QFile file(dir.filePath(u"s.pulseskin"_s));
    QVERIFY(file.open(QIODevice::WriteOnly));
    ZipBuilder zip;
    zip.add(u"skin.json"_s, "{}");
    file.write(zip.build());
    file.close();

    QString error;
    const auto archive = ZipArchive::open(file.fileName(), &error);
    QVERIFY2(archive, qPrintable(error));
    QVERIFY(archive->contains(u"skin.json"_s));

    QVERIFY(!ZipArchive::open(dir.filePath(u"missing.pulseskin"_s), &error));
    QVERIFY(!error.isEmpty());
    ZipLimits tiny;
    tiny.maxArchiveBytes = 10;
    QVERIFY(!ZipArchive::open(file.fileName(), &error, tiny));
    QVERIFY(error.contains(u"too large"_s));
}

void TestZip::readRespectsTheCallersLimit() {
    ZipBuilder zip;
    zip.add(u"a"_s, sample());
    const auto archive = parse(zip.build());
    QVERIFY(archive);
    QString error;
    QVERIFY(!archive->read(u"a"_s, 100, &error));
    QVERIFY(error.contains(u"too large"_s));
}

void TestZip::unsafePathsAreRejected_data() {
    QTest::addColumn<QString>("name");
    QTest::newRow("parent") << "../evil.txt";
    QTest::newRow("nested-parent") << "a/../../evil.txt";
    QTest::newRow("absolute") << "/etc/passwd";
    QTest::newRow("backslash") << "a\\b.txt";
    QTest::newRow("backslash-parent") << "..\\evil.txt";
    QTest::newRow("drive") << "C:evil.txt";
    QTest::newRow("dot-segment") << "./a.txt";
    QTest::newRow("empty-segment") << "a//b.txt";
    QTest::newRow("nul") << QString::fromLatin1("a\0b", 3);
    QTest::newRow("control") << "a\nb";
    QTest::newRow("long-segment") << QString(101, u'a');
}

void TestZip::unsafePathsAreRejected() {
    QFETCH(QString, name);
    ZipBuilder zip;
    zip.add(u"skin.json"_s, "{}").add(name, "x", 0);
    QString error;
    QVERIFY(!parse(zip.build(), &error));
    QVERIFY2(error.contains(u"unsafe"_s), qPrintable(error));
}

void TestZip::rejectedArchives_data() {
    QTest::addColumn<QByteArray>("zip");
    QTest::addColumn<QString>("fragment");

    {
        ZipBuilder zip;
        zip.add(u"A.txt"_s, "x", 0).add(u"a.TXT"_s, "y", 0);
        QTest::newRow("duplicate-case-insensitive") << zip.build() << "duplicate";
    }
    {
        ZipBuilder zip;
        zip.add(u"a"_s, "x", 0).add(u"a"_s, "y", 0);
        QTest::newRow("duplicate") << zip.build() << "duplicate";
    }
    {
        ZipBuilder zip;
        zip.add(u"a"_s, "x", 0);
        zip.entries.back().flags = 1;
        QTest::newRow("encrypted") << zip.build() << "encrypted";
    }
    {
        ZipBuilder zip;
        zip.add(u"a"_s, "x", 0);
        zip.entries.back().method = 12; // bzip2
        QTest::newRow("method") << zip.build() << "unsupported compression";
    }
    {
        ZipBuilder zip;
        zip.add(u"link"_s, "/etc/passwd", 0);
        zip.entries.back().madeBy = (3 << 8) | 20;
        zip.entries.back().externalAttributes = quint32(0120777) << 16;
        QTest::newRow("symlink") << zip.build() << "symbolic link";
    }
    {
        // Same Unix host, but a regular file: allowed.
        ZipBuilder zip;
        zip.add(u"file"_s, "x", 0);
        zip.entries.back().madeBy = (3 << 8) | 20;
        zip.entries.back().externalAttributes = quint32(0100644) << 16;
        QTest::newRow("regular-unix-file-is-fine") << zip.build() << "";
    }
}

void TestZip::rejectedArchives() {
    QFETCH(QByteArray, zip);
    QFETCH(QString, fragment);
    QString error;
    const auto archive = parse(zip, &error);
    if (fragment.isEmpty()) {
        QVERIFY2(archive, qPrintable(error));
    } else {
        QVERIFY(!archive);
        QVERIFY2(error.contains(fragment), qPrintable(error));
    }
}

void TestZip::limitsAreEnforced() {
    QString error;
    {
        // A "zip bomb": 10 MiB of zeros deflate to ~10 KiB. The declared size is above the
        // entry limit, so it is refused before anything is inflated.
        ZipBuilder zip;
        zip.add(u"bomb"_s, QByteArray(10 * 1024 * 1024, '\0'));
        QVERIFY(!parse(zip.build(), &error));
        QVERIFY2(error.contains(u"too large"_s), qPrintable(error));
    }
    {
        // A lie: declares 10 bytes but the stream inflates to far more. Detected on read, and the
        // output never exceeds the declared size + 1.
        ZipBuilder zip;
        zip.add(u"liar"_s, QByteArray(100000, 'a'));
        zip.entries.back().declaredSize = 10;
        const auto archive = parse(zip.build(), &error);
        QVERIFY2(archive, qPrintable(error));
        QVERIFY(!archive->read(u"liar"_s, 1 << 20, &error));
        QVERIFY2(error.contains(u"corrupt"_s), qPrintable(error));
    }
    {
        ZipLimits limits;
        limits.maxEntries = 2;
        ZipBuilder zip;
        zip.add(u"a"_s, "1", 0).add(u"b"_s, "2", 0).add(u"c"_s, "3", 0);
        QVERIFY(!parse(zip.build(), &error, limits));
        QVERIFY2(error.contains(u"too many"_s), qPrintable(error));
    }
    {
        ZipLimits limits;
        limits.maxTotalBytes = 100;
        ZipBuilder zip;
        zip.add(u"a"_s, QByteArray(60, 'a')).add(u"b"_s, QByteArray(60, 'b'));
        QVERIFY(!parse(zip.build(), &error, limits));
        QVERIFY2(error.contains(u"inflates to more"_s), qPrintable(error));
    }
}

void TestZip::corruptDataIsDetectedOnRead_data() {
    QTest::addColumn<int>("method");
    QTest::addColumn<bool>("wrongCrc");
    QTest::newRow("stored-crc") << 0 << true;
    QTest::newRow("deflate-crc") << 8 << true;
    QTest::newRow("deflate-garbage-stream") << 8 << false;
}

void TestZip::corruptDataIsDetectedOnRead() {
    QFETCH(int, method);
    QFETCH(bool, wrongCrc);
    ZipBuilder zip;
    zip.add(u"a"_s, sample(), quint16(method));
    if (wrongCrc) {
        zip.entries.back().crc = 0x12345678;
    } else {
        zip.entries.back().rawStream = QByteArray(40, '\xff');
    }
    QString error;
    const auto archive = parse(zip.build(), &error);
    QVERIFY2(archive, qPrintable(error));
    QVERIFY(!archive->read(u"a"_s, 1 << 20, &error));
    QVERIFY2(error.contains(u"corrupt"_s), qPrintable(error));
}

void TestZip::garbageIsRejected() {
    QString error;
    QVERIFY(!parse({}, &error));
    QVERIFY(!parse("not a zip at all, just some text", &error));
    QVERIFY(!parse(QByteArray(100000, '\x50'), &error));
    // Truncated: the end record is gone.
    ZipBuilder zip;
    zip.add(u"a"_s, sample());
    QByteArray bytes = zip.build();
    bytes.chop(10);
    QVERIFY(!parse(bytes, &error));
    // The central directory points past the archive.
    bytes = zip.build();
    bytes.replace(bytes.size() - 6, 4, QByteArray("\xff\xff\x00\x00", 4));
    QVERIFY(!parse(bytes, &error));
}

void TestZip::corruptedArchivesNeverCrash() {
    // Deterministic mutation test: flip, overwrite and truncate bytes of a valid archive. Whatever
    // the damage, opening and reading must end in a clean success or failure (run under ASan /
    // UBSan to catch out-of-bounds reads).
    ZipBuilder zip;
    zip.add(u"skin.json"_s, sample()).add(u"fonts/a.ttf"_s, sample(), 0).addDirectory(u"icons"_s);
    zip.add(u"icons/play.svg"_s, QByteArray(500, 's'));
    const QByteArray original = zip.build();

    QRandomGenerator random(12345);
    int opened = 0;
    for (int round = 0; round < 4000; ++round) {
        QByteArray bytes = original;
        const int edits = 1 + random.bounded(4);
        for (int i = 0; i < edits; ++i) {
            bytes[random.bounded(int(bytes.size()))] = char(random.bounded(256));
        }
        if (random.bounded(8) == 0) {
            bytes.truncate(random.bounded(int(bytes.size())));
        }
        const auto archive = parse(bytes);
        if (!archive) {
            continue;
        }
        ++opened;
        for (const QString& name : archive->fileNames()) {
            QString error;
            (void)archive->read(name, 1 << 20, &error);
        }
    }
    QVERIFY(opened > 0); // some mutations hit data only, so the loop does exercise read()
}

void TestZip::safePathRules_data() {
    QTest::addColumn<QString>("path");
    QTest::addColumn<bool>("safe");
    QTest::newRow("file") << "skin.json" << true;
    QTest::newRow("nested") << "icons/play.svg" << true;
    QTest::newRow("dots-in-name") << "a..b/c.d" << true;
    QTest::newRow("empty") << "" << false;
    QTest::newRow("slash-end") << "a/" << false;
    QTest::newRow("slash-start") << "/a" << false;
    QTest::newRow("dotdot") << ".." << false;
    QTest::newRow("dotdot-mid") << "a/../b" << false;
    QTest::newRow("backslash") << "a\\b" << false;
    QTest::newRow("colon") << "c:/a" << false;
    QTest::newRow("too-long") << QString(201, u'a') << false;
}

void TestZip::safePathRules() {
    QFETCH(QString, path);
    QFETCH(bool, safe);
    QCOMPARE(pulse::skins::isSafeSkinPath(path), safe);
}

QTEST_APPLESS_MAIN(TestZip)
#include "test_zip.moc"

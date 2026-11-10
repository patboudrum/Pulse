#include "metadata/TagReader.h"

#include <QByteArray>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include <filesystem>

using pulse::metadata::readMetadata;
using pulse::metadata::TrackMetadata;

namespace {

QString fixture(const char* name) {
    return QString::fromUtf8(PULSE_SOURCE_DIR) + "/tests/data/" + name;
}

std::filesystem::path toPath(const QString& s) {
    return std::filesystem::path(QFile::encodeName(s).toStdString());
}

} // namespace

class TestMetadata : public QObject {
    Q_OBJECT

private slots:
    void readsTagsOfEveryFormat_data();
    void readsTagsOfEveryFormat();
    void readsTechnicalProperties_data();
    void readsTechnicalProperties();
    void fileWithoutTagsStillHasProperties();
    void missingFileGivesNothing();
    void textFileGivesNothing();
    void emptyFileGivesNothing();
    void damagedFilesNeverCrash_data();
    void damagedFilesNeverCrash();

private:
    QTemporaryDir m_dir;
    QString writeTemp(const QString& name, const QByteArray& bytes) const {
        const QString path = m_dir.filePath(name);
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly)) {
            qFatal("cannot create test file");
        }
        file.write(bytes);
        return path;
    }
};

void TestMetadata::readsTagsOfEveryFormat_data() {
    QTest::addColumn<QString>("file");
    QTest::newRow("ogg/vorbis") << "sine.ogg";
    QTest::newRow("opus") << "sine.opus";
    QTest::newRow("aac/m4a") << "sine.m4a";
    QTest::newRow("mp3 (ID3v2)") << "sine.mp3";
    QTest::newRow("flac") << "sine.flac";
    QTest::newRow("wma") << "sine.wma";
}

void TestMetadata::readsTagsOfEveryFormat() {
    QFETCH(QString, file);
    const auto meta = readMetadata(toPath(fixture(file.toUtf8())));
    QVERIFY(meta.has_value());
    QVERIFY(meta->hasTags());
    // Accented characters survive as UTF-8.
    QCOMPARE(QString::fromStdString(meta->title), QString::fromUtf8("Test Title Éloïse"));
    QCOMPARE(QString::fromStdString(meta->artist), QString("Test Artist"));
    QCOMPARE(QString::fromStdString(meta->album), QString("Test Album"));
    QCOMPARE(QString::fromStdString(meta->genre), QString("Rock"));
    QCOMPARE(meta->year, 2021);
    QCOMPARE(meta->track, 3);
    QCOMPARE(QString::fromStdString(meta->albumArtist), QString("Test Album Artist"));
    QCOMPARE(meta->disc, 1);
}

void TestMetadata::readsTechnicalProperties_data() {
    QTest::addColumn<QString>("file");
    QTest::addColumn<int>("rate"); // 0 = only check it is reported
    QTest::newRow("ogg/vorbis") << "sine.ogg" << 44100;
    QTest::newRow("opus") << "sine.opus" << 0;
    QTest::newRow("aac/m4a") << "sine.m4a" << 44100;
    QTest::newRow("mp3") << "sine.mp3" << 44100;
    QTest::newRow("flac") << "sine.flac" << 44100;
    QTest::newRow("wma") << "sine.wma" << 44100;
    QTest::newRow("mono 22 kHz") << "mono_22k.ogg" << 22050;
}

void TestMetadata::readsTechnicalProperties() {
    QFETCH(QString, file);
    QFETCH(int, rate);
    const auto meta = readMetadata(toPath(fixture(file.toUtf8())));
    QVERIFY(meta.has_value());
    QVERIFY2(qAbs(meta->durationMs - 1000) < 80, qPrintable(QString::number(meta->durationMs)));
    QVERIFY(meta->bitrateKbps > 0);
    QVERIFY(meta->sampleRateHz > 0);
    if (rate != 0) {
        QCOMPARE(meta->sampleRateHz, rate);
    }
    QCOMPARE(meta->channels, file == "mono_22k.ogg" ? 1 : 2);
}

void TestMetadata::fileWithoutTagsStillHasProperties() {
    const auto meta = readMetadata(toPath(fixture("mono_22k.ogg")));
    QVERIFY(meta.has_value());
    QVERIFY(!meta->hasTags());
    QVERIFY(meta->title.empty());
    QCOMPARE(meta->year, 0);
    QCOMPARE(meta->disc, 0);
    QVERIFY(meta->durationMs > 0);
}

void TestMetadata::missingFileGivesNothing() {
    QVERIFY(!readMetadata(toPath(m_dir.filePath("nope.mp3"))).has_value());
}

void TestMetadata::textFileGivesNothing() {
    const QString path = writeTemp("notes.mp3", QByteArray("just some text\n").repeated(200));
    const auto meta = readMetadata(toPath(path));
    QVERIFY(!meta.has_value() || !meta->hasTags());
}

void TestMetadata::emptyFileGivesNothing() {
    const auto meta = readMetadata(toPath(writeTemp("empty.flac", {})));
    QVERIFY(!meta.has_value() || !meta->hasTags());
}

void TestMetadata::damagedFilesNeverCrash_data() {
    QTest::addColumn<QString>("file");
    QTest::addColumn<int>("percent");
    for (const char* name :
         {"sine.ogg", "sine.opus", "sine.m4a", "sine.mp3", "sine.flac", "sine.wma"}) {
        for (const int percent : {1, 10, 50, 90}) {
            QTest::addRow("%s@%d%%", name, percent) << name << percent;
        }
    }
}

// Truncated and bit-flipped files must give "nothing" or partial data, never crash or hang.
void TestMetadata::damagedFilesNeverCrash() {
    QFETCH(QString, file);
    QFETCH(int, percent);
    QFile source(fixture(file.toUtf8()));
    QVERIFY(source.open(QIODevice::ReadOnly));
    QByteArray bytes = source.readAll();

    const QString cut = writeTemp("cut_" + file, bytes.left(bytes.size() * percent / 100));
    (void)readMetadata(toPath(cut));

    quint32 state = static_cast<quint32>(percent) * 2654435761U + 7U;
    for (int i = 0; i < bytes.size() / 20; ++i) {
        state = state * 1664525U + 1013904223U;
        bytes[static_cast<qsizetype>((state >> 8) % static_cast<quint32>(bytes.size()))] =
            static_cast<char>(state);
    }
    (void)readMetadata(toPath(writeTemp("rot_" + file, bytes)));
}

QTEST_GUILESS_MAIN(TestMetadata)
#include "test_metadata.moc"

// A copy of PULSE is "portable" when a marker file sits next to its executable (phase 11.3,
// ADR-0051): the rule is a pure function of a folder, tested here on temporary ones.
#include "core/PortableMode.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include <filesystem>

namespace {

std::filesystem::path pathOf(const QTemporaryDir& dir) {
    return std::filesystem::path(dir.path().toStdU16String());
}

void touch(const QString& path) {
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("x");
}

} // namespace

class TestPortableMode : public QObject {
    Q_OBJECT

private slots:
    void withoutTheMarkerThereIsNoPortableFolder();
    void theMarkerPointsAtTheDataFolderNextToIt();
    void aFolderNamedLikeTheMarkerDoesNotCount();
    void anUnknownFolderIsNotPortable();
    void thisTestIsNotPortable();
};

void TestPortableMode::withoutTheMarkerThereIsNoPortableFolder() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QVERIFY(pulse::core::portableDataDir(pathOf(dir)).empty());
}

void TestPortableMode::theMarkerPointsAtTheDataFolderNextToIt() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    touch(dir.filePath(QString::fromLatin1(pulse::core::kPortableMarker)));
    const std::filesystem::path data = pulse::core::portableDataDir(pathOf(dir));
    QCOMPARE(data, pathOf(dir) / "data");
    QVERIFY(!std::filesystem::exists(data)); // looking does not create anything
}

void TestPortableMode::aFolderNamedLikeTheMarkerDoesNotCount() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QVERIFY(QDir(dir.path()).mkpath(QString::fromLatin1(pulse::core::kPortableMarker)));
    QVERIFY(pulse::core::portableDataDir(pathOf(dir)).empty());
}

void TestPortableMode::anUnknownFolderIsNotPortable() {
    QVERIFY(pulse::core::portableDataDir(std::filesystem::path()).empty());
    QVERIFY(pulse::core::portableDataDir(std::filesystem::path("/no/such/folder/at/all")).empty());
}

void TestPortableMode::thisTestIsNotPortable() {
    // The test executable has no marker beside it: the running program's answer is "not portable",
    // and the UTF-8 form agrees.
    QVERIFY(pulse::core::portableDataDir().empty());
    QVERIFY(pulse::core::portableDataDirUtf8().empty());
}

QTEST_MAIN(TestPortableMode)
#include "test_portablemode.moc"

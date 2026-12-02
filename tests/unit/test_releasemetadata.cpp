// Release preparation (phase 11.4, ADR-0052): the version is written in several files that no
// tool keeps in step, and the user guide must name every keyboard shortcut of the player.
// Both are checked here so that a release cannot go out with a stale number or an undocumented key.
#include "core/AppInfo.h"

#include <QFile>
#include <QRegularExpression>
#include <QSet>
#include <QtTest>

namespace {

QString readFile(const QString& relative) {
    QFile file(QString::fromUtf8(PULSE_SOURCE_DIR) + QLatin1Char('/') + relative);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QString::fromUtf8(file.readAll());
}

QString firstCapture(const QString& text, const QString& pattern) {
    const auto match = QRegularExpression(pattern, QRegularExpression::MultilineOption).match(text);
    return match.hasMatch() ? match.captured(1) : QString();
}

QString version() {
    return QString::fromUtf8(pulse::core::appVersion().data(),
                             static_cast<qsizetype>(pulse::core::appVersion().size()));
}

/// "Ctrl+Shift+O" as the guide writes it for an English reader: `Ctrl+Shift+O`; arrows as symbols.
QString englishKey(QString sequence) {
    sequence.replace(QStringLiteral("Left"), QStringLiteral("←"));
    sequence.replace(QStringLiteral("Right"), QStringLiteral("→"));
    sequence.replace(QStringLiteral("Up"), QStringLiteral("↑"));
    sequence.replace(QStringLiteral("Down"), QStringLiteral("↓"));
    return sequence;
}

QString frenchKey(QString sequence) {
    sequence = englishKey(sequence);
    sequence.replace(QStringLiteral("Shift"), QStringLiteral("Maj"));
    return sequence;
}

} // namespace

class TestReleaseMetadata : public QObject {
    Q_OBJECT

private slots:
    void theVersionIsTheSameEverywhere();
    void theChangelogStartsWithThisVersion();
    void theMetainfoLinksTheGuideAndHasNoStaleRelease();
    void theUserGuidesNameEveryShortcut_data();
    void theUserGuidesNameEveryShortcut();
    void theGuidesAreInBothLanguagesAndLinkEachOther();
    void everyScreenshotOfTheMetainfoIsAFileOfTheRepository();
};

void TestReleaseMetadata::theVersionIsTheSameEverywhere() {
    const QString expected = version();
    QVERIFY(!expected.isEmpty());
    QCOMPARE(firstCapture(readFile(QStringLiteral("vcpkg.json")),
                          QStringLiteral("\"version-string\":\\s*\"([^\"]+)\"")),
             expected);
    QCOMPARE(firstCapture(readFile(QStringLiteral("packaging/windows/pulse.iss")),
                          QStringLiteral("#define MyAppVersion \"([^\"]+)\"")),
             expected);
    QCOMPARE(firstCapture(readFile(QStringLiteral("packaging/rpm/pulse-player.spec")),
                          QStringLiteral("^Version:\\s*(\\S+)")),
             expected);
    QCOMPARE(
        firstCapture(readFile(QStringLiteral("resources/linux/org.pulseplayer.Pulse.metainfo.xml")),
                     QStringLiteral("<release version=\"([^\"]+)\"")),
        expected);
}

void TestReleaseMetadata::theChangelogStartsWithThisVersion() {
    const QString text = readFile(QStringLiteral("CHANGELOG.md"));
    QVERIFY2(!text.isEmpty(), "CHANGELOG.md is missing");
    QCOMPARE(firstCapture(text, QStringLiteral("^## \\[([^\\]]+)\\]")), version());
}

void TestReleaseMetadata::theMetainfoLinksTheGuideAndHasNoStaleRelease() {
    const QString text =
        readFile(QStringLiteral("resources/linux/org.pulseplayer.Pulse.metainfo.xml"));
    QVERIFY(text.contains(QStringLiteral("type=\"help\"")));
    QVERIFY2(!text.contains(QStringLiteral("Development build")),
             "the release note still describes a development build");
    // The newest release is the first one listed.
    QCOMPARE(text.count(QStringLiteral("<release ")), 1);
}

void TestReleaseMetadata::theUserGuidesNameEveryShortcut_data() {
    QTest::addColumn<QString>("guide");
    QTest::addColumn<bool>("french");
    QTest::newRow("english") << QStringLiteral("docs/USER_GUIDE.md") << false;
    QTest::newRow("french") << QStringLiteral("docs/USER_GUIDE.fr.md") << true;
}

void TestReleaseMetadata::theUserGuidesNameEveryShortcut() {
    QFETCH(QString, guide);
    QFETCH(bool, french);
    const QString guideText = readFile(guide);
    QVERIFY2(!guideText.isEmpty(), qPrintable(guide + " is missing"));

    const QString actions = readFile(QStringLiteral("qml/PlayerActions.qml"));
    QVERIFY(!actions.isEmpty());
    static const QRegularExpression shortcut(QStringLiteral("shortcut:\\s*\"([^\"]+)\""));
    auto it = shortcut.globalMatch(actions);
    int seen = 0;
    while (it.hasNext()) {
        const QString sequence = it.next().captured(1);
        ++seen;
        // The guide writes keys in code spans; the letters of the transport keys are upper-case.
        const QString written = french ? frenchKey(sequence) : englishKey(sequence);
        QVERIFY2(
            guideText.contains(written),
            qPrintable(QStringLiteral("%1 does not name the shortcut %2").arg(guide, written)));
    }
    QVERIFY2(seen > 20, "the shortcuts of PlayerActions.qml were not found");
}

void TestReleaseMetadata::theGuidesAreInBothLanguagesAndLinkEachOther() {
    QVERIFY(readFile(QStringLiteral("docs/USER_GUIDE.md"))
                .contains(QStringLiteral("USER_GUIDE.fr.md")));
    QVERIFY(readFile(QStringLiteral("docs/USER_GUIDE.fr.md"))
                .contains(QStringLiteral("USER_GUIDE.md")));
    QVERIFY(readFile(QStringLiteral("README.md")).contains(QStringLiteral("docs/USER_GUIDE.md")));
}

void TestReleaseMetadata::everyScreenshotOfTheMetainfoIsAFileOfTheRepository() {
    const QString text =
        readFile(QStringLiteral("resources/linux/org.pulseplayer.Pulse.metainfo.xml"));
    static const QRegularExpression image(QStringLiteral(
        "<image[^>]*>https://raw\\.githubusercontent\\.com/patboudrum/Pulse/main/([^<]+)</image>"));
    auto it = image.globalMatch(text);
    QSet<QString> paths;
    while (it.hasNext()) {
        paths.insert(it.next().captured(1));
    }
    for (const QString& path : std::as_const(paths)) {
        QVERIFY2(QFile::exists(QString::fromUtf8(PULSE_SOURCE_DIR) + QLatin1Char('/') + path),
                 qPrintable(path + " is named by the metainfo but is not in the repository"));
    }
}

QTEST_MAIN(TestReleaseMetadata)
#include "test_releasemetadata.moc"

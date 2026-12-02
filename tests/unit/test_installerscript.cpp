// The Windows installer script (phase 11.3, ADR-0051) is only compiled on a Windows runner, so what
// can be checked anywhere is checked here: it registers every file type the player reads, its
// shortcuts carry the application id, and it installs for the user without administrator rights.
#include "core/AppInfo.h"
#include "playlist/MediaFiles.h"

#include <QFile>
#include <QStringList>
#include <QtTest>

namespace {

QString scriptText() {
    QFile file(QString::fromUtf8(PULSE_SOURCE_DIR) +
               QStringLiteral("/packaging/windows/pulse.iss"));
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QString::fromUtf8(file.readAll());
}

/// The file types the installer registers: what the player plays, and the playlist formats it
/// opens.
QStringList readTypes() {
    QStringList types = pulse::playlist::audioExtensions();
    types << QStringLiteral("m3u") << QStringLiteral("m3u8") << QStringLiteral("pls");
    return types;
}

} // namespace

class TestInstallerScript : public QObject {
    Q_OBJECT

private slots:
    void theScriptIsThere();
    void everyFileTypeIsRegisteredInThreePlaces();
    void noTypeIsRegisteredThatThePlayerDoesNotRead();
    void theShortcutsCarryTheApplicationId();
    void filesOpenThroughTheCommandLineAndCanBeEnqueued();
    void itInstallsForTheUserAndNeverShipsThePortableMarker();
};

void TestInstallerScript::theScriptIsThere() {
    QVERIFY2(!scriptText().isEmpty(), "packaging/windows/pulse.iss is missing or empty");
}

void TestInstallerScript::everyFileTypeIsRegisteredInThreePlaces() {
    const QString text = scriptText();
    for (const QString& ext : readTypes()) {
        // "Open with", the types the program supports, and the Default apps capabilities.
        QVERIFY2(
            text.contains(QStringLiteral("Software\\Classes\\.%1\\OpenWithProgids\"").arg(ext)),
            qPrintable(QStringLiteral("no OpenWithProgids for .%1").arg(ext)));
        QVERIFY2(
            text.contains(QStringLiteral("SupportedTypes\"; ValueType: string; ValueName: \".%1\";")
                              .arg(ext)),
            qPrintable(QStringLiteral("no SupportedTypes for .%1").arg(ext)));
        QVERIFY2(text.contains(
                     QStringLiteral("FileAssociations\"; ValueType: string; ValueName: \".%1\";")
                         .arg(ext)),
                 qPrintable(QStringLiteral("no FileAssociations for .%1").arg(ext)));
    }
}

void TestInstallerScript::noTypeIsRegisteredThatThePlayerDoesNotRead() {
    const QString text = scriptText();
    const QStringList known = readTypes();
    static const QRegularExpression association(QStringLiteral("ValueName: \"\\.([a-z0-9]+)\""));
    auto it = association.globalMatch(text);
    int seen = 0;
    while (it.hasNext()) {
        const QString ext = it.next().captured(1);
        QVERIFY2(known.contains(ext),
                 qPrintable(QStringLiteral("the installer registers .%1").arg(ext)));
        ++seen;
    }
    QCOMPARE(seen, 2 * known.size()); // SupportedTypes and FileAssociations
}

void TestInstallerScript::theShortcutsCarryTheApplicationId() {
    const QString text = scriptText();
    const QString id = QString::fromUtf8(pulse::core::appId().data(),
                                         static_cast<qsizetype>(pulse::core::appId().size()));
    QVERIFY(text.contains(QStringLiteral("#define MyAppUserModelId \"%1\"").arg(id)));
    // Both shortcuts (Start menu, desktop) carry it.
    QCOMPARE(text.count(QStringLiteral("AppUserModelID: \"{#MyAppUserModelId}\"")), 2);
}

void TestInstallerScript::filesOpenThroughTheCommandLineAndCanBeEnqueued() {
    const QString text = scriptText();
    QVERIFY(text.contains(QStringLiteral("ValueData: \"\"\"{app}\\{#MyAppExe}\"\" \"\"%1\"\"\"")));
    QVERIFY(text.contains(QStringLiteral("--enqueue \"\"%1\"\"\"")));
    QVERIFY(text.contains(QStringLiteral("ChangesAssociations=yes")));
}

void TestInstallerScript::itInstallsForTheUserAndNeverShipsThePortableMarker() {
    const QString text = scriptText();
    QVERIFY(text.contains(QStringLiteral("PrivilegesRequired=lowest")));
    QVERIFY(text.contains(QStringLiteral("Excludes: \"pulse.portable\"")));
}

QTEST_MAIN(TestInstallerScript)
#include "test_installerscript.moc"

// The `.desktop` file that makes PULSE an "Open with" choice for audio files (phase 10.4): it must
// name the application's id, hand files over as URLs, and list a type for every extension the
// player plays.
#include "core/AppInfo.h"
#include "playlist/MediaFiles.h"

#include <QFile>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QMimeType>
#include <QStringList>
#include <QtTest>

#include <algorithm>

namespace {

QString desktopFilePath() {
    return QString::fromUtf8(PULSE_SOURCE_DIR) +
           QStringLiteral("/resources/linux/org.pulseplayer.Pulse.desktop");
}

/// The value of @p key in the group @p group of the file ("" when absent). A `.desktop` file is
/// simple enough to read by hand: QSettings would read `;` lists and `%U` its own way.
QString value(const QString& group, const QString& key) {
    QFile file(desktopFilePath());
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    QString current;
    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine()).trimmed();
        if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
            current = line.mid(1, line.size() - 2);
        } else if (current == group && line.startsWith(key + QLatin1Char('='))) {
            return line.mid(key.size() + 1);
        }
    }
    return {};
}

QStringList listed() {
    return value(QStringLiteral("Desktop Entry"), QStringLiteral("MimeType"))
        .split(QLatin1Char(';'), Qt::SkipEmptyParts);
}

} // namespace

class TestDesktopFile : public QObject {
    Q_OBJECT

private slots:
    void itIsNamedAfterTheApplicationId();
    void filesComeAsUrlsAndEnqueueIsAnAction();
    void everyPlayableExtensionHasAListedType();
    void playlistsAreListed();
};

void TestDesktopFile::itIsNamedAfterTheApplicationId() {
    const QString id = QString::fromUtf8(pulse::core::appId().data(),
                                         static_cast<qsizetype>(pulse::core::appId().size()));
    QCOMPARE(QFileInfo(desktopFilePath()).completeBaseName(), id); // what `setDesktopFileName` says
    const QString group = QStringLiteral("Desktop Entry");
    QCOMPARE(value(group, QStringLiteral("Icon")), id);
    QCOMPARE(value(group, QStringLiteral("Type")), QStringLiteral("Application"));
    QCOMPARE(value(group, QStringLiteral("Name")), QStringLiteral("PULSE"));
}

void TestDesktopFile::filesComeAsUrlsAndEnqueueIsAnAction() {
    const QString group = QStringLiteral("Desktop Entry");
    QCOMPARE(value(group, QStringLiteral("Exec")), QStringLiteral("pulse %U"));
    QVERIFY(value(group, QStringLiteral("Actions"))
                .split(QLatin1Char(';'))
                .contains(QStringLiteral("Enqueue")));
    const QString enqueue = value(QStringLiteral("Desktop Action Enqueue"), QStringLiteral("Exec"));
    QVERIFY(enqueue.contains(QStringLiteral("--enqueue")));
    QVERIFY(enqueue.contains(QStringLiteral("%U")));
}

/// Whether the types the machine knows for @p fileName (by its extension) include one the file
/// lists.
static bool listedFor(const QString& fileName, const QStringList& types, QString* name = nullptr) {
    QMimeDatabase database;
    const QMimeType type = database.mimeTypeForFile(fileName, QMimeDatabase::MatchExtension);
    if (!type.isValid() || type.isDefault()) {
        return true; // this machine's database does not know the extension: nothing to check
                     // against
    }
    QStringList names = type.aliases();
    names.prepend(type.name());
    if (name != nullptr) {
        *name = type.name();
    }
    return std::any_of(names.cbegin(), names.cend(),
                       [&types](const QString& n) { return types.contains(n); });
}

void TestDesktopFile::everyPlayableExtensionHasAListedType() {
    const QStringList types = listed();
    QVERIFY(types.size() > 10);
    QStringList missing;
    for (const QString& extension : pulse::playlist::audioExtensions()) {
        QString name;
        if (!listedFor(QStringLiteral("x.") + extension, types, &name)) {
            missing << QStringLiteral("%1 (%2)").arg(extension, name);
        }
    }
    QVERIFY2(missing.isEmpty(), qPrintable(missing.join(QStringLiteral(", "))));
}

void TestDesktopFile::playlistsAreListed() {
    const QStringList types = listed();
    for (const char* name : {"x.m3u", "x.m3u8", "x.pls"}) {
        QVERIFY2(listedFor(QString::fromLatin1(name), types), name);
    }
}

QTEST_GUILESS_MAIN(TestDesktopFile)
#include "test_desktopfile.moc"

// The `.desktop` file that makes PULSE an "Open with" choice for audio files (phase 10.4): it must
// name the application's id, hand files over as URLs, and list a type for every extension the
// player plays.
#include "core/AppInfo.h"
#include "playlist/MediaFiles.h"

#include <QFile>
#include <QFileInfo>
#include <QMap>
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
    void theAppStreamDescriptionAgreesWithTheDesktopFile();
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

namespace {

/// What each extension the player reads is called by the MIME databases (shared-mime-info on Linux,
/// Qt's own copy of it elsewhere: they disagree on a few, so any of the names will do). An empty
/// list: no registered type.
const QMap<QString, QStringList>& typesOf() {
    static const QMap<QString, QStringList> types{
        {"mp3", {"audio/mpeg"}},
        {"mp2", {"audio/mp2", "audio/mpeg"}},
        {"flac", {"audio/flac", "audio/x-flac"}},
        {"ogg", {"audio/ogg", "audio/x-vorbis+ogg"}},
        {"oga", {"audio/ogg", "audio/x-vorbis+ogg"}},
        {"opus", {"audio/ogg", "audio/x-opus+ogg", "audio/opus"}},
        {"spx", {"audio/x-speex", "audio/x-speex+ogg", "audio/speex"}},
        {"wav", {"audio/vnd.wave", "audio/x-wav", "audio/wav"}},
        {"w64", {}},
        {"m4a", {"audio/mp4", "audio/x-m4a"}},
        {"m4b", {"audio/x-m4b", "audio/m4b", "audio/mp4"}},
        {"aac", {"audio/aac", "audio/x-aac"}},
        {"ac3", {"audio/ac3"}},
        {"wma", {"audio/x-ms-wma"}},
        {"ape", {"audio/x-ape"}},
        {"wv", {"audio/x-wavpack"}},
        {"mpc", {"audio/x-musepack"}},
        {"tta", {"audio/x-tta"}},
        {"mka", {"audio/x-matroska"}},
        {"aif", {"audio/x-aiff", "audio/aiff"}},
        {"aiff", {"audio/x-aiff", "audio/aiff"}},
        {"aifc", {"audio/x-aifc", "audio/x-aiff"}},
        {"caf", {"audio/x-caf"}},
        {"au", {"audio/basic"}},
        {"dsf", {"audio/x-dsf"}},
        {"dff", {"audio/x-dff"}},
        {"m3u", {"audio/x-mpegurl", "audio/mpegurl"}},
        {"m3u8", {"audio/x-mpegurl", "audio/mpegurl"}},
        {"pls", {"audio/x-scpls", "application/pls+xml"}},
    };
    return types;
}

bool anyListed(const QStringList& candidates, const QStringList& types) {
    return candidates.isEmpty() ||
           std::any_of(candidates.cbegin(), candidates.cend(),
                       [&types](const QString& name) { return types.contains(name); });
}

} // namespace

void TestDesktopFile::everyPlayableExtensionHasAListedType() {
    const QStringList types = listed();
    QVERIFY(types.size() > 10);
    // The table above must name every extension the player plays: a new one makes this fail until
    // it is added there (and to the `.desktop` file).
    QStringList unnamed;
    QStringList missing;
    for (const QString& extension : pulse::playlist::audioExtensions()) {
        if (!typesOf().contains(extension)) {
            unnamed << extension;
        } else if (!anyListed(typesOf().value(extension), types)) {
            missing << extension;
        }
    }
    QVERIFY2(unnamed.isEmpty(),
             qPrintable(QStringLiteral("not in the table: ") + unnamed.join(QStringLiteral(", "))));
    QVERIFY2(missing.isEmpty(),
             qPrintable(QStringLiteral("no listed type: ") + missing.join(QStringLiteral(", "))));
}

void TestDesktopFile::playlistsAreListed() {
    const QStringList types = listed();
    for (const char* extension : {"m3u", "m3u8", "pls"}) {
        QVERIFY2(anyListed(typesOf().value(QString::fromLatin1(extension)), types), extension);
    }
}

void TestDesktopFile::theAppStreamDescriptionAgreesWithTheDesktopFile() {
    // The software centres read this file (phase 11.3): it must name the same application.
    QFile file(QString::fromUtf8(PULSE_SOURCE_DIR) +
               QStringLiteral("/resources/linux/org.pulseplayer.Pulse.metainfo.xml"));
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QString xml = QString::fromUtf8(file.readAll());
    const QString id = QString::fromUtf8(pulse::core::appId().data(),
                                         static_cast<qsizetype>(pulse::core::appId().size()));
    QVERIFY(xml.contains(QStringLiteral("<id>%1</id>").arg(id)));
    QVERIFY(xml.contains(
        QStringLiteral("<launchable type=\"desktop-id\">%1.desktop</launchable>").arg(id)));
    QVERIFY(xml.contains(QStringLiteral("<binary>pulse</binary>")));
}

QTEST_GUILESS_MAIN(TestDesktopFile)
#include "test_desktopfile.moc"

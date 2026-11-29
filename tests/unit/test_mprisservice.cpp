// The media player the desktop sees (MPRIS2, phase 10.2): `org.mpris.MediaPlayer2` and its `Player`
// interface, served over Qt D-Bus. The test runs a private session bus (`dbus-daemon`; skipped if
// there is none) and, on a second connection, plays the part of the desktop's media widget: it
// reads the properties, listens for `PropertiesChanged` and `Seeked`, calls the methods and sets
// the writable properties.
//
// Calls are asynchronous: a call from this thread to a service this same thread answers would
// otherwise wait for itself.
#include "platform/linux/MprisService.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusVariant>
#include <QProcess>
#include <QSignalSpy>
#include <QtTest>

#include <memory>

using pulse::platform::MediaPlayback;
using pulse::platform::MediaRepeat;
using pulse::platform::MediaSessionState;
using pulse::platform::MprisService;

namespace {

const QString kName = QStringLiteral("org.mpris.MediaPlayer2.pulsetest");
const QString kPath = QStringLiteral("/org/mpris/MediaPlayer2");
const QString kRoot = QStringLiteral("org.mpris.MediaPlayer2");
const QString kPlayer = QStringLiteral("org.mpris.MediaPlayer2.Player");
const QString kProps = QStringLiteral("org.freedesktop.DBus.Properties");

QDBusMessage call(QDBusConnection& bus, const QString& service, const QString& iface,
                  const QString& method, const QVariantList& args = {}) {
    QDBusMessage message = QDBusMessage::createMethodCall(service, kPath, iface, method);
    message.setArguments(args);
    QDBusPendingCall pending = bus.asyncCall(message, 5000);
    QDBusPendingCallWatcher watcher(pending);
    QSignalSpy done(&watcher, &QDBusPendingCallWatcher::finished);
    if (!pending.isFinished()) {
        done.wait(6000);
    }
    return pending.reply();
}

/// What `GetAll` says, the values unboxed (a dictionary comes back as a `QVariantMap`).
QVariantMap allProperties(QDBusConnection& bus, const QString& service, const QString& iface) {
    const QDBusMessage reply = call(bus, service, kProps, QStringLiteral("GetAll"), {iface});
    QVariantMap out;
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
        return out;
    }
    const QDBusArgument arg = reply.arguments().at(0).value<QDBusArgument>();
    arg.beginMap();
    while (!arg.atEnd()) {
        arg.beginMapEntry();
        QString key;
        QDBusVariant value;
        arg >> key >> value;
        arg.endMapEntry();
        out.insert(key, value.variant());
    }
    arg.endMap();
    return out;
}

/// A dictionary property (`a{sv}`) of a `GetAll` answer.
QVariantMap dictionary(const QVariant& value) {
    QVariantMap out;
    const QDBusArgument arg = value.value<QDBusArgument>();
    arg.beginMap();
    while (!arg.atEnd()) {
        arg.beginMapEntry();
        QString key;
        QDBusVariant item;
        arg >> key >> item;
        arg.endMapEntry();
        out.insert(key, item.variant());
    }
    arg.endMap();
    return out;
}

QStringList strings(const QVariant& value) {
    if (value.metaType() == QMetaType::fromType<QStringList>()) {
        return value.toStringList();
    }
    return qdbus_cast<QStringList>(value.value<QDBusArgument>());
}

/// Records every `PropertiesChanged` and `Seeked` the service sends.
class Listener : public QObject {
    Q_OBJECT
public:
    struct Change {
        QString interface;
        QVariantMap changed;
    };
    QList<Change> changes;
    QList<qlonglong> seeks;

public slots:
    void onChanged(const QString& interface, const QVariantMap& changed,
                   const QStringList& /*invalidated*/) {
        changes.append({interface, changed});
    }
    void onSeeked(qlonglong position) { seeks.append(position); }
};

MediaSessionState sampleState() {
    MediaSessionState s;
    s.hasTrack = true;
    s.track.id = QStringLiteral("7");
    s.track.title = QStringLiteral("Bohemian Rhapsody");
    s.track.artists = {QStringLiteral("Queen")};
    s.track.album = QStringLiteral("A Night at the Opera");
    s.track.albumArtists = {QStringLiteral("Queen")};
    s.track.genres = {QStringLiteral("Rock")};
    s.track.artFile = QStringLiteral("/tmp/some cover.jpg");
    s.track.url = QUrl::fromLocalFile(QStringLiteral("/music/queen.flac"));
    s.track.lengthUs = 354'000'000;
    s.track.trackNumber = 11;
    s.track.discNumber = 1;
    s.playback = MediaPlayback::Playing;
    s.volume = 0.5;
    s.canPlay = s.canPause = s.canGoPrevious = s.canSeek = true;
    return s;
}

} // namespace

class TestMprisService : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void init();
    void cleanup();

    void takesItsNameAndAnotherPulseTakesTheInstanceName();
    void givesUpItsNameWhenGone();
    void theRootInterfaceDescribesTheApplication();
    void withoutATrackTheStateIsEmptyAndStopped();
    void aTrackIsDescribedWithTheStandardKeysAndTypes();
    void aTrackWithLittleTagsLeavesTheMissingKeysOut();
    void onlyWhatChangedIsAnnounced();
    void theSameStateTwiceAnnouncesNothing();
    void positionIsReadOnRequestAndNeverAnnounced();
    void aSeekIsAnnouncedWithSeeked();
    void theMethodsBecomeRequests();
    void setPositionNamesATrackByItsPath();
    void openUriOnlyTakesLocalFiles();
    void writablePropertiesBecomeRequests();
    void theRateCannotBeChanged();
    void unknownPropertyValuesAreIgnored();

private:
    /// The desktop's side: one connection of its own for the whole run.
    QDBusConnection client() {
        QDBusConnection bus(m_clientName);
        return bus.isConnected() ? bus : QDBusConnection::connectToBus(m_address, m_clientName);
    }

    std::unique_ptr<QProcess> m_daemon;
    QString m_address;
    QByteArray m_savedAddress;
    const QString m_clientName = QStringLiteral("fake-desktop");
    std::unique_ptr<MprisService> m_service;
    std::unique_ptr<Listener> m_listener;
};

void TestMprisService::initTestCase() {
    const QString daemon = QStandardPaths::findExecutable(QStringLiteral("dbus-daemon"));
    if (daemon.isEmpty()) {
        QSKIP("dbus-daemon is not installed: no bus to test on");
    }
    m_daemon = std::make_unique<QProcess>();
    m_daemon->start(daemon, {QStringLiteral("--session"), QStringLiteral("--nofork"),
                             QStringLiteral("--print-address")});
    if (!m_daemon->waitForStarted(5000) || !m_daemon->waitForReadyRead(5000)) {
        QSKIP("could not start a private session bus");
    }
    m_address = QString::fromUtf8(m_daemon->readLine()).trimmed();
    QVERIFY2(!m_address.isEmpty(), "dbus-daemon printed no address");
    // Must precede the first use of QDBusConnection::sessionBus().
    m_savedAddress = qgetenv("DBUS_SESSION_BUS_ADDRESS");
    qputenv("DBUS_SESSION_BUS_ADDRESS", m_address.toUtf8());
}

void TestMprisService::cleanupTestCase() {
    QDBusConnection::disconnectFromBus(m_clientName);
    if (m_daemon) {
        m_daemon->terminate();
        m_daemon->waitForFinished(3000);
    }
    if (m_savedAddress.isEmpty()) {
        qunsetenv("DBUS_SESSION_BUS_ADDRESS");
    } else {
        qputenv("DBUS_SESSION_BUS_ADDRESS", m_savedAddress);
    }
}

void TestMprisService::init() {
    m_service = std::make_unique<MprisService>(QStringLiteral("pulse"), kName);
    QVERIFY(m_service->active());
    m_listener = std::make_unique<Listener>();
    QDBusConnection bus = client();
    QVERIFY(bus.connect(kName, kPath, kProps, QStringLiteral("PropertiesChanged"), m_listener.get(),
                        SLOT(onChanged(QString, QVariantMap, QStringList))));
    QVERIFY(bus.connect(kName, kPath, kPlayer, QStringLiteral("Seeked"), m_listener.get(),
                        SLOT(onSeeked(qlonglong))));
}

void TestMprisService::cleanup() {
    m_listener.reset();
    m_service.reset();
}

void TestMprisService::takesItsNameAndAnotherPulseTakesTheInstanceName() {
    QCOMPARE(m_service->serviceName(), kName);
    QDBusConnection bus = client();
    QVERIFY(bus.interface()->isServiceRegistered(kName));

    // Another PULSE (another process, as far as the bus knows) owns the name already: this one
    // takes the "instance" name the standard gives to a second copy of a player.
    m_service.reset();
    QDBusConnection other = QDBusConnection::connectToBus(m_address, QStringLiteral("second"));
    QVERIFY(other.registerService(kName));
    MprisService second(QStringLiteral("pulse"), kName);
    QVERIFY(second.active());
    QVERIFY2(second.serviceName().startsWith(kName + QStringLiteral(".instance")),
             qPrintable(second.serviceName()));
    QVERIFY(bus.interface()->isServiceRegistered(second.serviceName()));
    QDBusConnection::disconnectFromBus(QStringLiteral("second"));
}

void TestMprisService::givesUpItsNameWhenGone() {
    QDBusConnection bus = client();
    m_service.reset();
    QTRY_VERIFY(!bus.interface()->isServiceRegistered(kName));
}

void TestMprisService::theRootInterfaceDescribesTheApplication() {
    QDBusConnection bus = client();
    const QVariantMap root = allProperties(bus, kName, kRoot);
    QCOMPARE(root.value(QStringLiteral("Identity")).toString(), QStringLiteral("PULSE"));
    QCOMPARE(root.value(QStringLiteral("DesktopEntry")).toString(), QStringLiteral("pulse"));
    QCOMPARE(root.value(QStringLiteral("CanQuit")).toBool(), true);
    QCOMPARE(root.value(QStringLiteral("CanRaise")).toBool(), true);
    QVERIFY(root.contains(QStringLiteral("HasTrackList")));
    QCOMPARE(root.value(QStringLiteral("HasTrackList")).toBool(), false);
    QCOMPARE(root.value(QStringLiteral("CanSetFullscreen")).toBool(), false);
    QCOMPARE(strings(root.value(QStringLiteral("SupportedUriSchemes"))),
             QStringList{QStringLiteral("file")});
    const QStringList mime = strings(root.value(QStringLiteral("SupportedMimeTypes")));
    QVERIFY(mime.contains(QStringLiteral("audio/mpeg")));
    QVERIFY(mime.contains(QStringLiteral("audio/flac")));
}

void TestMprisService::withoutATrackTheStateIsEmptyAndStopped() {
    QDBusConnection bus = client();
    const QVariantMap player = allProperties(bus, kName, kPlayer);
    QCOMPARE(player.value(QStringLiteral("PlaybackStatus")).toString(), QStringLiteral("Stopped"));
    QCOMPARE(player.value(QStringLiteral("LoopStatus")).toString(), QStringLiteral("None"));
    QCOMPARE(player.value(QStringLiteral("Shuffle")).toBool(), false);
    QCOMPARE(player.value(QStringLiteral("Rate")).toDouble(), 1.0);
    QCOMPARE(player.value(QStringLiteral("MinimumRate")).toDouble(), 1.0);
    QCOMPARE(player.value(QStringLiteral("MaximumRate")).toDouble(), 1.0);
    QCOMPARE(player.value(QStringLiteral("CanControl")).toBool(), true);
    QCOMPARE(player.value(QStringLiteral("CanPlay")).toBool(), false);
    QCOMPARE(player.value(QStringLiteral("CanSeek")).toBool(), false);
    QCOMPARE(player.value(QStringLiteral("Position")).toLongLong(), 0);
    const QVariantMap metadata = dictionary(player.value(QStringLiteral("Metadata")));
    QCOMPARE(metadata.size(), 1);
    QCOMPARE(metadata.value(QStringLiteral("mpris:trackid")).value<QDBusObjectPath>().path(),
             QStringLiteral("/org/mpris/MediaPlayer2/TrackList/NoTrack"));
}

void TestMprisService::aTrackIsDescribedWithTheStandardKeysAndTypes() {
    m_service->setState(sampleState());
    QDBusConnection bus = client();
    const QVariantMap player = allProperties(bus, kName, kPlayer);
    QCOMPARE(player.value(QStringLiteral("PlaybackStatus")).toString(), QStringLiteral("Playing"));
    QCOMPARE(player.value(QStringLiteral("Volume")).toDouble(), 0.5);
    QCOMPARE(player.value(QStringLiteral("CanPlay")).toBool(), true);
    QCOMPARE(player.value(QStringLiteral("CanSeek")).toBool(), true);
    QCOMPARE(player.value(QStringLiteral("CanGoNext")).toBool(), false);

    const QVariantMap m = dictionary(player.value(QStringLiteral("Metadata")));
    QCOMPARE(m.value(QStringLiteral("mpris:trackid")).value<QDBusObjectPath>().path(),
             QStringLiteral("/org/pulse/Track/7"));
    QCOMPARE(m.value(QStringLiteral("mpris:trackid")).value<QDBusObjectPath>().path(),
             MprisService::trackPath(QStringLiteral("7")));
    QCOMPARE(m.value(QStringLiteral("mpris:length")).toLongLong(), 354'000'000);
    QCOMPARE(m.value(QStringLiteral("mpris:length")).metaType(),
             QMetaType::fromType<qlonglong>()); // `x`, not `i`: it is over 2^31 in the long run
    // The picture is a URL, with the space escaped.
    QCOMPARE(m.value(QStringLiteral("mpris:artUrl")).toString(),
             QStringLiteral("file:///tmp/some%20cover.jpg"));
    QCOMPARE(m.value(QStringLiteral("xesam:title")).toString(),
             QStringLiteral("Bohemian Rhapsody"));
    QCOMPARE(strings(m.value(QStringLiteral("xesam:artist"))),
             QStringList{QStringLiteral("Queen")});
    QCOMPARE(m.value(QStringLiteral("xesam:album")).toString(),
             QStringLiteral("A Night at the Opera"));
    QCOMPARE(strings(m.value(QStringLiteral("xesam:albumArtist"))),
             QStringList{QStringLiteral("Queen")});
    QCOMPARE(strings(m.value(QStringLiteral("xesam:genre"))), QStringList{QStringLiteral("Rock")});
    QCOMPARE(m.value(QStringLiteral("xesam:trackNumber")).toInt(), 11);
    QCOMPARE(m.value(QStringLiteral("xesam:trackNumber")).metaType(),
             QMetaType::fromType<int>()); // `i`
    QCOMPARE(m.value(QStringLiteral("xesam:discNumber")).toInt(), 1);
    QCOMPARE(m.value(QStringLiteral("xesam:url")).toString(),
             QStringLiteral("file:///music/queen.flac"));
}

void TestMprisService::aTrackWithLittleTagsLeavesTheMissingKeysOut() {
    MediaSessionState s;
    s.hasTrack = true;
    s.track.id = QStringLiteral("1");
    s.track.title = QStringLiteral("untagged");
    m_service->setState(s);
    QDBusConnection bus = client();
    const QVariantMap m =
        dictionary(allProperties(bus, kName, kPlayer).value(QStringLiteral("Metadata")));
    QCOMPARE(m.size(), 2); // the id and the title: no empty artist, no zero length, no art
    QVERIFY(m.contains(QStringLiteral("mpris:trackid")));
    QVERIFY(m.contains(QStringLiteral("xesam:title")));
}

void TestMprisService::onlyWhatChangedIsAnnounced() {
    m_service->setState(sampleState());
    QTRY_COMPARE(m_listener->changes.size(), 1);
    QCOMPARE(m_listener->changes.last().interface, kPlayer);
    QVERIFY(m_listener->changes.last().changed.contains(QStringLiteral("Metadata")));
    QVERIFY(m_listener->changes.last().changed.contains(QStringLiteral("PlaybackStatus")));
    m_listener->changes.clear();

    MediaSessionState paused = sampleState();
    paused.playback = MediaPlayback::Paused;
    m_service->setState(paused);
    QTRY_COMPARE(m_listener->changes.size(), 1);
    const QVariantMap changed = m_listener->changes.last().changed;
    QCOMPARE(changed.size(), 1);
    QCOMPARE(changed.value(QStringLiteral("PlaybackStatus")).toString(), QStringLiteral("Paused"));
    m_listener->changes.clear();

    MediaSessionState more = paused;
    more.shuffle = true;
    more.repeat = MediaRepeat::All;
    more.volume = 0.25;
    more.canGoNext = true;
    more.track.artFile = QStringLiteral("/tmp/other.jpg"); // the cover turned up a moment later
    m_service->setState(more);
    QTRY_COMPARE(m_listener->changes.size(), 1);
    const QVariantMap again = m_listener->changes.last().changed;
    QCOMPARE(again.value(QStringLiteral("Shuffle")).toBool(), true);
    QCOMPARE(again.value(QStringLiteral("LoopStatus")).toString(), QStringLiteral("Playlist"));
    QCOMPARE(again.value(QStringLiteral("Volume")).toDouble(), 0.25);
    QCOMPARE(again.value(QStringLiteral("CanGoNext")).toBool(), true);
    QVERIFY(again.contains(QStringLiteral("Metadata")));
    QVERIFY(!again.contains(QStringLiteral("PlaybackStatus")));
    QVERIFY(!again.contains(QStringLiteral("CanPlay")));
}

void TestMprisService::theSameStateTwiceAnnouncesNothing() {
    m_service->setState(sampleState());
    QTRY_COMPARE(m_listener->changes.size(), 1);
    m_service->setState(sampleState());
    QTest::qWait(150);
    QCOMPARE(m_listener->changes.size(), 1);
}

void TestMprisService::positionIsReadOnRequestAndNeverAnnounced() {
    m_service->setState(sampleState());
    QTRY_COMPARE(m_listener->changes.size(), 1);
    m_listener->changes.clear();
    m_service->setPosition(12'345'678);
    m_service->setPosition(23'456'789);
    m_service->setPosition(-5); // never negative
    QTest::qWait(100);
    QVERIFY(m_listener->changes.isEmpty());
    QVERIFY(m_listener->seeks.isEmpty());
    QDBusConnection bus = client();
    QCOMPARE(allProperties(bus, kName, kPlayer).value(QStringLiteral("Position")).toLongLong(), 0);
    m_service->setPosition(23'456'789);
    QCOMPARE(allProperties(bus, kName, kPlayer).value(QStringLiteral("Position")).toLongLong(),
             23'456'789);
}

void TestMprisService::aSeekIsAnnouncedWithSeeked() {
    m_service->setState(sampleState());
    m_service->announceSeek(90'000'000);
    QTRY_COMPARE(m_listener->seeks.size(), 1);
    QCOMPARE(m_listener->seeks.first(), 90'000'000);
    QDBusConnection bus = client();
    QCOMPARE(allProperties(bus, kName, kPlayer).value(QStringLiteral("Position")).toLongLong(),
             90'000'000);
}

void TestMprisService::theMethodsBecomeRequests() {
    QDBusConnection bus = client();
    QSignalSpy raise(m_service.get(), &MprisService::raiseRequested);
    QSignalSpy quit(m_service.get(), &MprisService::quitRequested);
    QSignalSpy play(m_service.get(), &MprisService::playRequested);
    QSignalSpy pause(m_service.get(), &MprisService::pauseRequested);
    QSignalSpy playPause(m_service.get(), &MprisService::playPauseRequested);
    QSignalSpy stop(m_service.get(), &MprisService::stopRequested);
    QSignalSpy next(m_service.get(), &MprisService::nextRequested);
    QSignalSpy previous(m_service.get(), &MprisService::previousRequested);
    QSignalSpy seek(m_service.get(), &MprisService::seekRequested);

    const auto reply = [&](const QString& iface, const QString& method, const QVariantList& args) {
        return call(bus, kName, iface, method, args).type() == QDBusMessage::ReplyMessage;
    };
    QVERIFY(reply(kRoot, QStringLiteral("Raise"), {}));
    QVERIFY(reply(kRoot, QStringLiteral("Quit"), {}));
    QVERIFY(reply(kPlayer, QStringLiteral("Play"), {}));
    QVERIFY(reply(kPlayer, QStringLiteral("Pause"), {}));
    QVERIFY(reply(kPlayer, QStringLiteral("PlayPause"), {}));
    QVERIFY(reply(kPlayer, QStringLiteral("Stop"), {}));
    QVERIFY(reply(kPlayer, QStringLiteral("Next"), {}));
    QVERIFY(reply(kPlayer, QStringLiteral("Previous"), {}));
    QVERIFY(reply(kPlayer, QStringLiteral("Seek"), {QVariant::fromValue<qlonglong>(-5'000'000)}));
    for (QSignalSpy* spy : {&raise, &quit, &play, &pause, &playPause, &stop, &next, &previous}) {
        QCOMPARE(spy->size(), 1);
    }
    QCOMPARE(seek.size(), 1);
    QCOMPARE(seek.first().first().toLongLong(), -5'000'000);
}

void TestMprisService::setPositionNamesATrackByItsPath() {
    QDBusConnection bus = client();
    QSignalSpy position(m_service.get(), &MprisService::positionRequested);
    QVERIFY(
        call(bus, kName, kPlayer, QStringLiteral("SetPosition"),
             {QVariant::fromValue(QDBusObjectPath(MprisService::trackPath(QStringLiteral("7")))),
              QVariant::fromValue<qlonglong>(42'000'000)})
            .type() == QDBusMessage::ReplyMessage);
    QCOMPARE(position.size(), 1);
    QCOMPARE(position.first().at(0).toString(), QStringLiteral("7")); // the id, not the path
    QCOMPARE(position.first().at(1).toLongLong(), 42'000'000);
    // A path that is not one of ours names no track.
    call(bus, kName, kPlayer, QStringLiteral("SetPosition"),
         {QVariant::fromValue(QDBusObjectPath(QStringLiteral("/org/other/Track/7"))),
          QVariant::fromValue<qlonglong>(1)});
    QCOMPARE(position.size(), 1);
}

void TestMprisService::openUriOnlyTakesLocalFiles() {
    QDBusConnection bus = client();
    QSignalSpy open(m_service.get(), &MprisService::openRequested);
    call(bus, kName, kPlayer, QStringLiteral("OpenUri"),
         {QStringLiteral("file:///music/a%20b.mp3")});
    QCOMPARE(open.size(), 1);
    QCOMPARE(open.first().first().toUrl().toLocalFile(), QStringLiteral("/music/a b.mp3"));
    call(bus, kName, kPlayer, QStringLiteral("OpenUri"),
         {QStringLiteral("file://localhost/music/c.mp3")});
    QCOMPARE(open.size(), 2);
    QCOMPARE(open.last().first().toUrl().toLocalFile(), QStringLiteral("/music/c.mp3"));
    for (const char* uri : {"https://example.org/a.mp3", "smb://host/share/a.mp3",
                            "/plain/path.mp3", "", "file://remote-host/a.mp3", "file:"}) {
        call(bus, kName, kPlayer, QStringLiteral("OpenUri"), {QString::fromLatin1(uri)});
    }
    QCOMPARE(open.size(), 2);
}

void TestMprisService::writablePropertiesBecomeRequests() {
    QDBusConnection bus = client();
    QSignalSpy volume(m_service.get(), &MprisService::volumeRequested);
    QSignalSpy shuffle(m_service.get(), &MprisService::shuffleRequested);
    QSignalSpy repeat(m_service.get(), &MprisService::repeatRequested);
    const auto set = [&](const QString& name, const QVariant& value) {
        return call(bus, kName, kProps, QStringLiteral("Set"),
                    {kPlayer, name, QVariant::fromValue(QDBusVariant(value))})
                   .type() == QDBusMessage::ReplyMessage;
    };
    QVERIFY(set(QStringLiteral("Volume"), 0.3));
    QVERIFY(set(QStringLiteral("Shuffle"), true));
    QVERIFY(set(QStringLiteral("LoopStatus"), QStringLiteral("Track")));
    QVERIFY(set(QStringLiteral("LoopStatus"), QStringLiteral("Playlist")));
    QVERIFY(set(QStringLiteral("LoopStatus"), QStringLiteral("None")));
    QCOMPARE(volume.size(), 1);
    QCOMPARE(volume.first().first().toDouble(), 0.3);
    QCOMPARE(shuffle.size(), 1);
    QCOMPARE(shuffle.first().first().toBool(), true);
    QCOMPARE(repeat.size(), 3);
    QCOMPARE(repeat.at(0).first().value<MediaRepeat>(), MediaRepeat::Track);
    QCOMPARE(repeat.at(1).first().value<MediaRepeat>(), MediaRepeat::All);
    QCOMPARE(repeat.at(2).first().value<MediaRepeat>(), MediaRepeat::Off);
    // A request is only a request: what the service says stays what the player said.
    QCOMPARE(allProperties(bus, kName, kPlayer).value(QStringLiteral("Shuffle")).toBool(), false);
}

void TestMprisService::theRateCannotBeChanged() {
    QDBusConnection bus = client();
    call(bus, kName, kProps, QStringLiteral("Set"),
         {kPlayer, QStringLiteral("Rate"), QVariant::fromValue(QDBusVariant(2.0))});
    QCOMPARE(allProperties(bus, kName, kPlayer).value(QStringLiteral("Rate")).toDouble(), 1.0);
}

void TestMprisService::unknownPropertyValuesAreIgnored() {
    QDBusConnection bus = client();
    QSignalSpy repeat(m_service.get(), &MprisService::repeatRequested);
    call(bus, kName, kProps, QStringLiteral("Set"),
         {kPlayer, QStringLiteral("LoopStatus"),
          QVariant::fromValue(QDBusVariant(QStringLiteral("Forever")))});
    QCOMPARE(repeat.size(), 0);
}

QTEST_MAIN(TestMprisService)
#include "test_mprisservice.moc"

// Desktop notifications (phase 10.4): `org.freedesktop.Notifications` over Qt D-Bus. The test runs
// a private session bus (`dbus-daemon`; skipped if there is none) and, on a second connection,
// plays the notification server: it answers `GetCapabilities` and `Notify` and keeps what it was
// sent.
#include "platform/linux/DesktopNotifier.h"

#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QtTest>

#include <memory>

using pulse::platform::DesktopNotifier;

namespace {

const QString kTestService = QStringLiteral("org.pulse.test.Notifications");
const QString kPath = QStringLiteral("/org/freedesktop/Notifications");

struct Received {
    QString application;
    uint replaces = 0;
    QString icon;
    QString summary;
    QString body;
    QStringList actions;
    QVariantMap hints;
    int timeout = 0;
};

/// The notification server: what it was sent, and what it answers.
class FakeServer : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Notifications")
public:
    explicit FakeServer(QObject* parent) : QDBusAbstractAdaptor(parent) {}
    QStringList capabilities{QStringLiteral("body"), QStringLiteral("body-markup"),
                             QStringLiteral("actions")};
    QList<Received> received;
    int capabilityCalls = 0;
    uint nextId = 41;

public slots:
    QStringList GetCapabilities() {
        ++capabilityCalls;
        return capabilities;
    }
    uint Notify(const QString& application, uint replaces, const QString& icon,
                const QString& summary, const QString& body, const QStringList& actions,
                const QVariantMap& hints, int timeout) {
        received.append({application, replaces, icon, summary, body, actions, hints, timeout});
        // A replacement keeps its id, as a real server does.
        return replaces != 0 ? replaces : ++nextId;
    }
};

} // namespace

class TestDesktopNotifier : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void init();
    void cleanup();

    void aNotificationCarriesTheTrackAndTheApplication();
    void theNextOneReplacesThePreviousOne();
    void markupIsEscapedOnlyWhereTheServerUnderstandsIt();
    void noPictureMeansNoImageHint();
    void quickRequestsBeforeTheCapabilitiesAreOnlyTheLastSent();
    void theCapabilitiesAreAskedOnce();
    void withoutAServerNothingHappensAndItIsTriedAgain();
    void anErrorFromTheServerIsSwallowed();

private:
    QDBusConnection client() {
        QDBusConnection bus(m_clientName);
        return bus.isConnected() ? bus : QDBusConnection::connectToBus(m_address, m_clientName);
    }
    void startServer() {
        m_object = std::make_unique<QObject>();
        m_server = new FakeServer(m_object.get());
        QDBusConnection bus = client();
        QVERIFY(bus.registerObject(kPath, m_object.get(), QDBusConnection::ExportAdaptors));
        QVERIFY(bus.registerService(kTestService));
    }
    void stopServer() {
        QDBusConnection bus = client();
        bus.unregisterObject(kPath);
        bus.unregisterService(kTestService);
        m_object.reset(); // the adaptor goes with it
        m_server = nullptr;
    }

    std::unique_ptr<QProcess> m_daemon;
    QString m_address;
    QByteArray m_savedAddress;
    const QString m_clientName = QStringLiteral("fake-notification-server");
    std::unique_ptr<QObject> m_object;
    FakeServer* m_server = nullptr;
};

void TestDesktopNotifier::initTestCase() {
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
    m_savedAddress = qgetenv("DBUS_SESSION_BUS_ADDRESS");
    qputenv("DBUS_SESSION_BUS_ADDRESS", m_address.toUtf8());
}

void TestDesktopNotifier::cleanupTestCase() {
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

void TestDesktopNotifier::init() {
    startServer();
}

void TestDesktopNotifier::cleanup() {
    stopServer();
}

void TestDesktopNotifier::aNotificationCarriesTheTrackAndTheApplication() {
    DesktopNotifier notifier(QStringLiteral("PULSE"), QStringLiteral("org.pulseplayer.Pulse"),
                             kTestService);
    notifier.notify(QStringLiteral("Bohemian Rhapsody"),
                    QStringLiteral("Queen\nA Night at the Opera"),
                    QStringLiteral("/tmp/some cover.jpg"));
    QTRY_COMPARE(m_server->received.size(), 1);
    const Received& r = m_server->received.at(0);
    QCOMPARE(r.application, QStringLiteral("PULSE"));
    QCOMPARE(r.replaces, 0u);
    QCOMPARE(r.icon, QStringLiteral("org.pulseplayer.Pulse"));
    QCOMPARE(r.summary, QStringLiteral("Bohemian Rhapsody"));
    QCOMPARE(r.body, QStringLiteral("Queen\nA Night at the Opera"));
    QVERIFY(r.actions.isEmpty());
    QCOMPARE(r.hints.value(QStringLiteral("image-path")).toString(),
             QStringLiteral("/tmp/some cover.jpg"));
    QCOMPARE(r.hints.value(QStringLiteral("desktop-entry")).toString(),
             QStringLiteral("org.pulseplayer.Pulse"));
    QCOMPARE(r.hints.value(QStringLiteral("urgency")).toInt(), 0); // low
    QVERIFY(r.timeout > 0);                                        // it goes away by itself
    QVERIFY(!notifier.failed());
}

void TestDesktopNotifier::theNextOneReplacesThePreviousOne() {
    DesktopNotifier notifier(QStringLiteral("PULSE"), QStringLiteral("pulse"), kTestService);
    notifier.notify(QStringLiteral("one"), {}, {});
    QTRY_COMPARE(m_server->received.size(), 1);
    QTest::qWait(50); // the answer (the id) comes back
    notifier.notify(QStringLiteral("two"), {}, {});
    QTRY_COMPARE(m_server->received.size(), 2);
    QCOMPARE(m_server->received.at(1).replaces, 42u); // the id the server gave the first
    QTest::qWait(50);
    notifier.notify(QStringLiteral("three"), {}, {});
    QTRY_COMPARE(m_server->received.size(), 3);
    QCOMPARE(m_server->received.at(2).replaces, 42u);
}

void TestDesktopNotifier::markupIsEscapedOnlyWhereTheServerUnderstandsIt() {
    {
        DesktopNotifier notifier(QStringLiteral("PULSE"), QStringLiteral("pulse"), kTestService);
        notifier.notify(QStringLiteral("A & B <live>"), QStringLiteral("Tom & Jerry <3 >_<"), {});
        QTRY_COMPARE(m_server->received.size(), 1);
        QCOMPARE(m_server->received.at(0).body, QStringLiteral("Tom &amp; Jerry &lt;3 &gt;_&lt;"));
        QCOMPARE(m_server->received.at(0).summary,
                 QStringLiteral("A & B <live>")); // a summary is plain
    }
    m_server->capabilities = {QStringLiteral("body")}; // plain text only
    m_server->received.clear();
    DesktopNotifier plain(QStringLiteral("PULSE"), QStringLiteral("pulse"), kTestService);
    plain.notify(QStringLiteral("t"), QStringLiteral("Tom & Jerry"), {});
    QTRY_COMPARE(m_server->received.size(), 1);
    QCOMPARE(m_server->received.at(0).body, QStringLiteral("Tom & Jerry"));
}

void TestDesktopNotifier::noPictureMeansNoImageHint() {
    DesktopNotifier notifier(QStringLiteral("PULSE"), QStringLiteral("pulse"), kTestService);
    notifier.notify(QStringLiteral("t"), {}, {});
    QTRY_COMPARE(m_server->received.size(), 1);
    QVERIFY(!m_server->received.at(0).hints.contains(QStringLiteral("image-path")));
}

void TestDesktopNotifier::quickRequestsBeforeTheCapabilitiesAreOnlyTheLastSent() {
    DesktopNotifier notifier(QStringLiteral("PULSE"), QStringLiteral("pulse"), kTestService);
    notifier.notify(QStringLiteral("first"), {}, {});
    notifier.notify(QStringLiteral("second"), {}, {});
    notifier.notify(QStringLiteral("third"), {}, {});
    QTRY_COMPARE(m_server->received.size(), 1);
    QTest::qWait(100);
    QCOMPARE(m_server->received.size(), 1);
    QCOMPARE(m_server->received.at(0).summary, QStringLiteral("third"));
}

void TestDesktopNotifier::theCapabilitiesAreAskedOnce() {
    DesktopNotifier notifier(QStringLiteral("PULSE"), QStringLiteral("pulse"), kTestService);
    for (int i = 0; i < 3; ++i) {
        notifier.notify(QStringLiteral("t%1").arg(i), {}, {});
        QTRY_COMPARE(m_server->received.size(), i + 1);
        QTest::qWait(30);
    }
    QCOMPARE(m_server->capabilityCalls, 1);
}

void TestDesktopNotifier::withoutAServerNothingHappensAndItIsTriedAgain() {
    stopServer();
    DesktopNotifier notifier(QStringLiteral("PULSE"), QStringLiteral("pulse"), kTestService);
    notifier.notify(QStringLiteral("nobody listens"), {}, {});
    QTRY_VERIFY(notifier.failed());
    // The server comes up: the next notification works.
    startServer();
    notifier.notify(QStringLiteral("now"), {}, {});
    QTRY_COMPARE(m_server->received.size(), 1);
    QTRY_VERIFY(!notifier.failed());
    QCOMPARE(m_server->received.at(0).summary, QStringLiteral("now"));
}

void TestDesktopNotifier::anErrorFromTheServerIsSwallowed() {
    // Registered under the right name, but with nothing behind the interface: every call is an
    // error.
    stopServer();
    QDBusConnection bus = client();
    QVERIFY(bus.registerService(kTestService)); // no object: UnknownObject / UnknownMethod
    DesktopNotifier notifier(QStringLiteral("PULSE"), QStringLiteral("pulse"), kTestService);
    notifier.notify(QStringLiteral("x"), {}, {});
    QTRY_VERIFY(notifier.failed());
    bus.unregisterService(kTestService);
}

QTEST_GUILESS_MAIN(TestDesktopNotifier)
#include "test_desktopnotifier.moc"

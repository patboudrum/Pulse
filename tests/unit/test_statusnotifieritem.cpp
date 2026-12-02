// The notification-area icon of Linux desktops: a StatusNotifierItem and its dbusmenu, served over
// Qt D-Bus. The test runs a private session bus (`dbus-daemon`; the test is skipped if there is
// none) and, on a second connection, plays the part of the desktop: a StatusNotifierWatcher that
// says whether a panel is there, and the panel, which reads the item's properties and menu and
// clicks on them.
//
// Everything the item does is asynchronous, so the "panel" calls are too: a call made from this
// thread to a service this same thread answers would otherwise wait for itself.
#include "platform/linux/StatusNotifierItem.h"

#include <QDBusAbstractAdaptor>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusVariant>
#include <QProcess>
#include <QSignalSpy>
#include <QtTest>

#include <memory>

using pulse::platform::StatusNotifierItem;
using pulse::platform::TrayMenuEntry;

namespace {

const QString kWatcher = QStringLiteral("org.kde.StatusNotifierWatcher");
const QString kWatcherPath = QStringLiteral("/StatusNotifierWatcher");
const QString kItemIface = QStringLiteral("org.kde.StatusNotifierItem");
const QString kMenuIface = QStringLiteral("com.canonical.dbusmenu");

// ---- the desktop's part ------------------------------------------------------------------------

class FakeWatcher;

class FakeWatcherAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierWatcher")
    Q_PROPERTY(bool IsStatusNotifierHostRegistered READ hostRegistered)
    Q_PROPERTY(int ProtocolVersion READ protocolVersion)
    Q_PROPERTY(QStringList RegisteredStatusNotifierItems READ items)

public:
    explicit FakeWatcherAdaptor(FakeWatcher* owner);
    bool hostRegistered() const;
    int protocolVersion() const { return 0; }
    QStringList items() const;
    void announceHost(bool registered) {
        if (registered) {
            emit StatusNotifierHostRegistered();
        } else {
            emit StatusNotifierHostUnregistered();
        }
    }

public slots:
    void RegisterStatusNotifierItem(const QString& service);

signals:
    void StatusNotifierHostRegistered();
    void StatusNotifierHostUnregistered();

private:
    FakeWatcher* m_owner;
};

/// The StatusNotifierWatcher of a desktop, on a connection of its own. Records who registered.
class FakeWatcher : public QObject {
    Q_OBJECT
public:
    explicit FakeWatcher(const QString& address) : m_name(QStringLiteral("fake-desktop")) {
        m_bus = QDBusConnection::connectToBus(address, m_name);
        m_adaptor = new FakeWatcherAdaptor(this);
        m_bus.registerObject(kWatcherPath, this, QDBusConnection::ExportAdaptors);
    }
    ~FakeWatcher() override {
        m_bus.unregisterObject(kWatcherPath);
        QDBusConnection::disconnectFromBus(m_name);
    }
    QDBusConnection& bus() { return m_bus; }

    /// The desktop starts (or stops) having a watcher on the bus.
    bool open() { return m_bus.registerService(kWatcher); }
    bool close() { return m_bus.unregisterService(kWatcher); }
    void setHost(bool registered) {
        if (registered == m_host) {
            return;
        }
        m_host = registered;
        m_adaptor->announceHost(registered);
    }

    bool m_host = true;
    QStringList m_registered; ///< every `RegisterStatusNotifierItem`, in order

signals:
    void itemRegistered(const QString& service);

private:
    QString m_name;
    QDBusConnection m_bus{QStringLiteral("unset")};
    FakeWatcherAdaptor* m_adaptor = nullptr;
};

FakeWatcherAdaptor::FakeWatcherAdaptor(FakeWatcher* owner)
    : QDBusAbstractAdaptor(owner), m_owner(owner) {}
bool FakeWatcherAdaptor::hostRegistered() const {
    return m_owner->m_host;
}
QStringList FakeWatcherAdaptor::items() const {
    return m_owner->m_registered;
}
void FakeWatcherAdaptor::RegisterStatusNotifierItem(const QString& service) {
    m_owner->m_registered.append(service);
    emit m_owner->itemRegistered(service);
}

// ---- the panel's part ---------------------------------------------------------------------------

/// A call made as a panel would, answered while this thread's event loop runs.
QDBusMessage call(QDBusConnection& bus, const QString& service, const QString& path,
                  const QString& iface, const QString& method, const QVariantList& args = {}) {
    QDBusMessage message = QDBusMessage::createMethodCall(service, path, iface, method);
    message.setArguments(args);
    QDBusPendingCall pending = bus.asyncCall(message, 5000);
    QDBusPendingCallWatcher watcher(pending);
    QSignalSpy done(&watcher, &QDBusPendingCallWatcher::finished);
    if (!pending.isFinished()) {
        done.wait(6000);
    }
    return pending.reply();
}

QVariantMap allProperties(QDBusConnection& bus, const QString& service, const QString& path,
                          const QString& iface) {
    const QDBusMessage reply =
        call(bus, service, path, QStringLiteral("org.freedesktop.DBus.Properties"),
             QStringLiteral("GetAll"), {iface});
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

struct Picture {
    int width = 0;
    int height = 0;
    QByteArray bytes;
};

/// `a(iiay)` as the panel reads it.
QList<Picture> pictures(const QVariant& property) {
    QList<Picture> out;
    const QDBusArgument arg = property.value<QDBusArgument>();
    arg.beginArray();
    while (!arg.atEnd()) {
        Picture p;
        arg.beginStructure();
        arg >> p.width >> p.height >> p.bytes;
        arg.endStructure();
        out.append(p);
    }
    arg.endArray();
    return out;
}

struct Entry {
    int id = 0;
    QVariantMap properties;
};

/// `GetLayout(0, -1, [])` read back: the revision and the root's children.
struct Layout {
    uint revision = 0;
    QVariantMap rootProperties;
    QList<Entry> children;
    bool ok = false;
};

Layout layoutOf(QDBusConnection& bus, const QString& service) {
    Layout out;
    const QDBusMessage reply = call(bus, service, QStringLiteral("/MenuBar"), kMenuIface,
                                    QStringLiteral("GetLayout"), {0, -1, QStringList()});
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().size() != 2) {
        return out;
    }
    out.revision = reply.arguments().at(0).toUInt();
    const QDBusArgument root = reply.arguments().at(1).value<QDBusArgument>();
    root.beginStructure();
    int rootId = -1;
    root >> rootId >> out.rootProperties;
    root.beginArray();
    while (!root.atEnd()) {
        QDBusVariant boxed;
        root >> boxed;
        const QDBusArgument item = boxed.variant().value<QDBusArgument>();
        Entry entry;
        item.beginStructure();
        item >> entry.id >> entry.properties;
        item.beginArray(); // no grandchildren
        while (!item.atEnd()) {
            QDBusVariant ignored;
            item >> ignored;
        }
        item.endArray();
        item.endStructure();
        out.children.append(entry);
    }
    root.endArray();
    root.endStructure();
    out.ok = rootId == 0;
    return out;
}

QList<TrayMenuEntry> sampleMenu() {
    TrayMenuEntry track;
    track.id = 1;
    track.label = QStringLiteral("Queen — Bohemian Rhapsody");
    track.enabled = false;
    TrayMenuEntry bar;
    bar.id = 2;
    bar.separator = true;
    TrayMenuEntry pause;
    pause.id = 3;
    pause.label = QStringLiteral("Pause");
    TrayMenuEntry hidden;
    hidden.id = 4;
    hidden.label = QStringLiteral("Hidden entry");
    hidden.visible = false;
    return {track, bar, pause, hidden};
}

} // namespace

class TestStatusNotifierItem : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void init();
    void cleanup();

    void withoutADesktopWatcherTheIconIsNotAvailable();
    void aWatcherWithoutAPanelIsNotEnoughEither();
    void aWatcherWithAPanelMakesTheIconAvailable();
    void theIconIsRegisteredOnlyWhileShown();
    void inAFlatpakSandboxTheItemIsNamedAfterTheApplication();
    void aWatcherThatComesBackIsToldAgain();
    void theIconComesOffTheBusWhenHidden();
    void theWatcherGoingAwayMakesTheIconUnavailable();
    void thePanelReadsTheIdentityAndTheToolTip();
    void theIconIsSentAtSeveralSizesInARGBOrder();
    void theMenuIsServedAsDbusmenu();
    void menuLabelsAreShownAsWritten();
    void aClickOnAnEntryIsReportedAndAnythingElseIsNot();
    void theIconsClicksAreReported();
    void changingTheMenuBumpsTheRevisionOnlyWhenItChanges();
    void rapidChangesInAnyOrderAreHarmless();

private:
    std::unique_ptr<QProcess> m_daemon;
    QString m_address;
    std::unique_ptr<FakeWatcher> m_watcher;
    QByteArray m_savedAddress;
};

void TestStatusNotifierItem::initTestCase() {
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

void TestStatusNotifierItem::cleanupTestCase() {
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

void TestStatusNotifierItem::init() {
    m_watcher = std::make_unique<FakeWatcher>(m_address);
}

void TestStatusNotifierItem::cleanup() {
    m_watcher.reset();
}

void TestStatusNotifierItem::withoutADesktopWatcherTheIconIsNotAvailable() {
    StatusNotifierItem item(QStringLiteral("pulse"));
    QVERIFY(!item.available());
    item.setShown(true); // harmless: put up when a panel shows up
    QVERIFY(item.shown());
    QVERIFY(!item.available());
    QVERIFY(m_watcher->m_registered.isEmpty());
}

void TestStatusNotifierItem::aWatcherWithoutAPanelIsNotEnoughEither() {
    m_watcher->m_host = false;
    QVERIFY(m_watcher->open());
    StatusNotifierItem item(QStringLiteral("pulse"));
    item.setShown(true);
    QTest::qWait(300);
    QVERIFY(!item.available());
    QVERIFY(m_watcher->m_registered.isEmpty());

    // The panel starts: the watcher says so, and the icon goes up at once.
    QSignalSpy registered(m_watcher.get(), &FakeWatcher::itemRegistered);
    m_watcher->setHost(true);
    QTRY_VERIFY(item.available());
    QTRY_COMPARE(registered.count(), 1);
}

void TestStatusNotifierItem::aWatcherWithAPanelMakesTheIconAvailable() {
    StatusNotifierItem item(QStringLiteral("pulse"));
    QSignalSpy available(&item, &StatusNotifierItem::availableChanged);
    QVERIFY(m_watcher->open());
    QTRY_VERIFY(item.available());
    QCOMPARE(available.count(), 1);
    QVERIFY(m_watcher->m_registered.isEmpty()); // not shown: nothing to tell it
}

void TestStatusNotifierItem::theIconIsRegisteredOnlyWhileShown() {
    QVERIFY(m_watcher->open());
    StatusNotifierItem item(QStringLiteral("pulse"));
    QTRY_VERIFY(item.available());
    QTest::qWait(100);
    QVERIFY(m_watcher->m_registered.isEmpty());

    item.setShown(true);
    QTRY_COMPARE(m_watcher->m_registered.size(), 1);
    QCOMPARE(m_watcher->m_registered.first(), item.serviceName());
    QVERIFY(item.serviceName().startsWith(QLatin1String("org.kde.StatusNotifierItem-")));
}

void TestStatusNotifierItem::inAFlatpakSandboxTheItemIsNamedAfterTheApplication() {
    // The bus proxy of a sandbox only lets the application own names under its own id (ADR-0051).
    const QByteArray old = qgetenv("FLATPAK_ID");
    qputenv("FLATPAK_ID", "org.example.Test");
    QVERIFY(m_watcher->open());
    StatusNotifierItem item(QStringLiteral("pulse"));
    QTRY_VERIFY(item.available());
    item.setShown(true);
    QTRY_COMPARE(m_watcher->m_registered.size(), 1);
    QVERIFY(item.serviceName().startsWith(QLatin1String("org.example.Test.StatusNotifierItem-")));
    QCOMPARE(m_watcher->m_registered.first(), item.serviceName());
    if (old.isNull()) {
        qunsetenv("FLATPAK_ID");
    } else {
        qputenv("FLATPAK_ID", old);
    }
}

void TestStatusNotifierItem::aWatcherThatComesBackIsToldAgain() {
    QVERIFY(m_watcher->open());
    StatusNotifierItem item(QStringLiteral("pulse"));
    item.setShown(true);
    QTRY_COMPARE(m_watcher->m_registered.size(), 1);

    // The panel restarts: the watcher goes and comes back knowing nothing.
    QVERIFY(m_watcher->close());
    QTRY_VERIFY(!item.available());
    QVERIFY(m_watcher->open());
    QTRY_VERIFY(item.available());
    QTRY_COMPARE(m_watcher->m_registered.size(), 2);
    QCOMPARE(m_watcher->m_registered.last(), item.serviceName());
}

void TestStatusNotifierItem::theIconComesOffTheBusWhenHidden() {
    QVERIFY(m_watcher->open());
    StatusNotifierItem item(QStringLiteral("pulse"));
    item.setShown(true);
    QTRY_COMPARE(m_watcher->m_registered.size(), 1);
    const QString service = item.serviceName();
    QVERIFY(m_watcher->bus().interface()->isServiceRegistered(service));

    item.setShown(false);
    QTRY_VERIFY(!m_watcher->bus().interface()->isServiceRegistered(service));
    QVERIFY(item.serviceName().isEmpty());

    // And back up: registered again, under a name of its own.
    item.setShown(true);
    QTRY_COMPARE(m_watcher->m_registered.size(), 2);
    QVERIFY(m_watcher->bus().interface()->isServiceRegistered(item.serviceName()));
}

void TestStatusNotifierItem::theWatcherGoingAwayMakesTheIconUnavailable() {
    QVERIFY(m_watcher->open());
    StatusNotifierItem item(QStringLiteral("pulse"));
    QTRY_VERIFY(item.available());
    m_watcher->setHost(false); // the panel crashed; the watcher stays
    QTRY_VERIFY(!item.available());
    m_watcher->setHost(true);
    QTRY_VERIFY(item.available());
}

void TestStatusNotifierItem::thePanelReadsTheIdentityAndTheToolTip() {
    QVERIFY(m_watcher->open());
    StatusNotifierItem item(QStringLiteral("pulse"));
    item.setTitle(QStringLiteral("PULSE"));
    item.setToolTip(QStringLiteral("Queen — Bohemian Rhapsody"),
                    QStringLiteral("A Night at the Opera"));
    item.setShown(true);
    QTRY_COMPARE(m_watcher->m_registered.size(), 1);

    QVariantMap props = allProperties(m_watcher->bus(), item.serviceName(),
                                      QStringLiteral("/StatusNotifierItem"), kItemIface);
    QCOMPARE(props.value(QStringLiteral("Id")).toString(), QStringLiteral("pulse"));
    QCOMPARE(props.value(QStringLiteral("Title")).toString(), QStringLiteral("PULSE"));
    QCOMPARE(props.value(QStringLiteral("Category")).toString(),
             QStringLiteral("ApplicationStatus"));
    QCOMPARE(props.value(QStringLiteral("Status")).toString(), QStringLiteral("Active"));
    QCOMPARE(props.value(QStringLiteral("ItemIsMenu")).toBool(), false); // a click is ours
    QCOMPARE(props.value(QStringLiteral("Menu")).value<QDBusObjectPath>().path(),
             QStringLiteral("/MenuBar"));

    const QDBusArgument tip = props.value(QStringLiteral("ToolTip")).value<QDBusArgument>();
    tip.beginStructure();
    QString name;
    tip >> name;
    tip.beginArray();
    while (!tip.atEnd()) {
        Picture ignored;
        tip.beginStructure();
        tip >> ignored.width >> ignored.height >> ignored.bytes;
        tip.endStructure();
    }
    tip.endArray();
    QString title;
    QString description;
    tip >> title >> description;
    tip.endStructure();
    QCOMPARE(title, QStringLiteral("Queen — Bohemian Rhapsody"));
    QCOMPARE(description, QStringLiteral("A Night at the Opera"));
}

void TestStatusNotifierItem::theIconIsSentAtSeveralSizesInARGBOrder() {
    QVERIFY(m_watcher->open());
    StatusNotifierItem item(QStringLiteral("pulse"));
    QImage red(128, 128, QImage::Format_ARGB32);
    red.fill(QColor(255, 0, 0, 255)); // opaque red
    item.setIcon(red);
    item.setShown(true);
    QTRY_COMPARE(m_watcher->m_registered.size(), 1);

    const QVariantMap props = allProperties(m_watcher->bus(), item.serviceName(),
                                            QStringLiteral("/StatusNotifierItem"), kItemIface);
    const QList<Picture> list = pictures(props.value(QStringLiteral("IconPixmap")));
    QList<int> sizes;
    for (const Picture& p : list) {
        sizes.append(p.width);
        QCOMPARE(p.width, p.height);
        QCOMPARE(p.bytes.size(), p.width * p.height * 4);
    }
    QCOMPARE(sizes, (QList<int>{16, 22, 24, 32, 48, 64}));
    // Every pixel: alpha, red, green, blue.
    const QByteArray& first = list.first().bytes;
    QCOMPARE(static_cast<quint8>(first.at(0)), quint8(255)); // A
    QCOMPARE(static_cast<quint8>(first.at(1)), quint8(255)); // R
    QCOMPARE(static_cast<quint8>(first.at(2)), quint8(0));   // G
    QCOMPARE(static_cast<quint8>(first.at(3)), quint8(0));   // B

    // No icon at all is an empty list, not a failure.
    item.setIcon(QImage());
    const QVariantMap bare = allProperties(m_watcher->bus(), item.serviceName(),
                                           QStringLiteral("/StatusNotifierItem"), kItemIface);
    QVERIFY(pictures(bare.value(QStringLiteral("IconPixmap"))).isEmpty());
}

void TestStatusNotifierItem::theMenuIsServedAsDbusmenu() {
    QVERIFY(m_watcher->open());
    StatusNotifierItem item(QStringLiteral("pulse"));
    item.setMenu(sampleMenu());
    item.setShown(true);
    QTRY_COMPARE(m_watcher->m_registered.size(), 1);

    const QVariantMap props =
        allProperties(m_watcher->bus(), item.serviceName(), QStringLiteral("/MenuBar"), kMenuIface);
    QCOMPARE(props.value(QStringLiteral("Version")).toUInt(), 3u);
    QCOMPARE(props.value(QStringLiteral("Status")).toString(), QStringLiteral("normal"));

    const Layout layout = layoutOf(m_watcher->bus(), item.serviceName());
    QVERIFY(layout.ok);
    QCOMPARE(layout.rootProperties.value(QStringLiteral("children-display")).toString(),
             QStringLiteral("submenu"));
    QCOMPARE(layout.children.size(), 4);
    QCOMPARE(layout.children[0].id, 1);
    QCOMPARE(layout.children[0].properties.value(QStringLiteral("label")).toString(),
             QStringLiteral("Queen — Bohemian Rhapsody"));
    QCOMPARE(layout.children[0].properties.value(QStringLiteral("enabled")).toBool(), false);
    QCOMPARE(layout.children[1].properties.value(QStringLiteral("type")).toString(),
             QStringLiteral("separator"));
    QVERIFY(!layout.children[1].properties.contains(QStringLiteral("label")));
    QCOMPARE(layout.children[2].properties.value(QStringLiteral("label")).toString(),
             QStringLiteral("Pause"));
    QCOMPARE(layout.children[2].properties.value(QStringLiteral("enabled")).toBool(), true);
    QCOMPARE(layout.children[3].properties.value(QStringLiteral("visible")).toBool(), false);

    // GetGroupProperties and GetProperty agree.
    const QDBusMessage group = call(
        m_watcher->bus(), item.serviceName(), QStringLiteral("/MenuBar"), kMenuIface,
        QStringLiteral("GetGroupProperties"), {QVariant::fromValue(QList<int>{3}), QStringList()});
    QCOMPARE(group.type(), QDBusMessage::ReplyMessage);
    const QDBusMessage one =
        call(m_watcher->bus(), item.serviceName(), QStringLiteral("/MenuBar"), kMenuIface,
             QStringLiteral("GetProperty"), {3, QStringLiteral("label")});
    QCOMPARE(one.type(), QDBusMessage::ReplyMessage);
    QCOMPARE(one.arguments().at(0).value<QDBusVariant>().variant().toString(),
             QStringLiteral("Pause"));
    const QDBusMessage show = call(m_watcher->bus(), item.serviceName(), QStringLiteral("/MenuBar"),
                                   kMenuIface, QStringLiteral("AboutToShow"), {0});
    QCOMPARE(show.type(), QDBusMessage::ReplyMessage);
}

void TestStatusNotifierItem::menuLabelsAreShownAsWritten() {
    QVERIFY(m_watcher->open());
    StatusNotifierItem item(QStringLiteral("pulse"));
    TrayMenuEntry entry;
    entry.id = 1;
    entry.label =
        QStringLiteral("Rock_and_roll & more"); // "_" would be a mnemonic marker to the panel
    item.setMenu({entry});
    item.setShown(true);
    QTRY_COMPARE(m_watcher->m_registered.size(), 1);
    const Layout layout = layoutOf(m_watcher->bus(), item.serviceName());
    QCOMPARE(layout.children.size(), 1);
    QCOMPARE(layout.children[0].properties.value(QStringLiteral("label")).toString(),
             QStringLiteral("Rock__and__roll & more"));
}

void TestStatusNotifierItem::aClickOnAnEntryIsReportedAndAnythingElseIsNot() {
    QVERIFY(m_watcher->open());
    StatusNotifierItem item(QStringLiteral("pulse"));
    item.setMenu(sampleMenu());
    item.setShown(true);
    QTRY_COMPARE(m_watcher->m_registered.size(), 1);
    QSignalSpy triggered(&item, &StatusNotifierItem::menuItemTriggered);

    const auto event = [&](int id, const QString& kind) {
        return call(m_watcher->bus(), item.serviceName(), QStringLiteral("/MenuBar"), kMenuIface,
                    QStringLiteral("Event"),
                    {id, kind, QVariant::fromValue(QDBusVariant(QString())), uint(0)});
    };
    QCOMPARE(event(3, QStringLiteral("clicked")).type(), QDBusMessage::ReplyMessage);
    QCOMPARE(triggered.count(), 1);
    QCOMPARE(triggered.last().at(0).toInt(), 3);

    event(3, QStringLiteral("hovered"));  // not a click
    event(99, QStringLiteral("clicked")); // not an entry
    event(0, QStringLiteral("clicked"));  // the root is not one either
    QCOMPARE(triggered.count(), 1);

    // AboutToShow tells the owner (a last chance to refresh the entries).
    QSignalSpy about(&item, &StatusNotifierItem::menuAboutToShow);
    call(m_watcher->bus(), item.serviceName(), QStringLiteral("/MenuBar"), kMenuIface,
         QStringLiteral("AboutToShow"), {0});
    QCOMPARE(about.count(), 1);
}

void TestStatusNotifierItem::theIconsClicksAreReported() {
    QVERIFY(m_watcher->open());
    StatusNotifierItem item(QStringLiteral("pulse"));
    item.setShown(true);
    QTRY_COMPARE(m_watcher->m_registered.size(), 1);
    QSignalSpy primary(&item, &StatusNotifierItem::activated);
    QSignalSpy middle(&item, &StatusNotifierItem::secondaryActivated);

    call(m_watcher->bus(), item.serviceName(), QStringLiteral("/StatusNotifierItem"), kItemIface,
         QStringLiteral("Activate"), {10, 20});
    QCOMPARE(primary.count(), 1);
    QCOMPARE(middle.count(), 0);
    call(m_watcher->bus(), item.serviceName(), QStringLiteral("/StatusNotifierItem"), kItemIface,
         QStringLiteral("SecondaryActivate"), {10, 20});
    QCOMPARE(middle.count(), 1);
    // The ones PULSE has no use for are accepted, not errors.
    const QDBusMessage context =
        call(m_watcher->bus(), item.serviceName(), QStringLiteral("/StatusNotifierItem"),
             kItemIface, QStringLiteral("ContextMenu"), {1, 2});
    QCOMPARE(context.type(), QDBusMessage::ReplyMessage);
    QCOMPARE(primary.count(), 1);
}

void TestStatusNotifierItem::changingTheMenuBumpsTheRevisionOnlyWhenItChanges() {
    QVERIFY(m_watcher->open());
    StatusNotifierItem item(QStringLiteral("pulse"));
    item.setMenu(sampleMenu());
    item.setShown(true);
    QTRY_COMPARE(m_watcher->m_registered.size(), 1);

    const uint before = layoutOf(m_watcher->bus(), item.serviceName()).revision;
    item.setMenu(sampleMenu()); // the same: nothing changes
    QCOMPARE(layoutOf(m_watcher->bus(), item.serviceName()).revision, before);

    QList<TrayMenuEntry> changed = sampleMenu();
    changed[2].label = QStringLiteral("Play");
    item.setMenu(changed);
    const Layout after = layoutOf(m_watcher->bus(), item.serviceName());
    QVERIFY(after.revision > before);
    QCOMPARE(after.children[2].properties.value(QStringLiteral("label")).toString(),
             QStringLiteral("Play"));
}

void TestStatusNotifierItem::rapidChangesInAnyOrderAreHarmless() {
    // Shown, hidden, re-menu'd and re-iconed in any order, with and without a panel: nothing fails.
    StatusNotifierItem item(QStringLiteral("pulse"));
    for (int i = 0; i < 20; ++i) {
        item.setShown(i % 2 == 0);
        item.setMenu(i % 3 == 0 ? sampleMenu() : QList<TrayMenuEntry>());
        item.setToolTip(QString::number(i));
        item.setIcon(QImage());
    }
    item.setShown(false);
    QVERIFY(!item.shown());
}

QTEST_MAIN(TestStatusNotifierItem)
#include "test_statusnotifieritem.moc"

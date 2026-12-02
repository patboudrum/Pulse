#include "platform/linux/StatusNotifierItem.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QDBusAbstractAdaptor>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QMetaType>
#include <QVariant>
#include <QVariantMap>
#include <QtEndian>

#include <algorithm>

Q_LOGGING_CATEGORY(lcTray, "pulse.tray")

namespace pulse::platform {

namespace {

const QString kWatcherService = QStringLiteral("org.kde.StatusNotifierWatcher");
const QString kWatcherPath = QStringLiteral("/StatusNotifierWatcher");
const QString kItemPath = QStringLiteral("/StatusNotifierItem");
const QString kMenuPath = QStringLiteral("/MenuBar");
constexpr int kIconSizes[] = {16, 22, 24, 32, 48, 64};

// ---- the types that travel over D-Bus -----------------------------------------------------------

/// `(iiay)`: a picture, as ARGB bytes in network order.
struct IconPixmap {
    int width = 0;
    int height = 0;
    QByteArray bytes;
};
using IconPixmapList = QList<IconPixmap>;

/// `(sa(iiay)ss)`.
struct ToolTip {
    QString iconName;
    IconPixmapList icons;
    QString title;
    QString description;
};

/// `(ia{sv})`: an entry's properties.
struct MenuItemProperties {
    int id = 0;
    QVariantMap properties;
};
using MenuItemPropertiesList = QList<MenuItemProperties>;

/// `(ia{sv}av)`: an entry and, in variants, its children.
struct MenuLayoutItem {
    int id = 0;
    QVariantMap properties;
    QList<MenuLayoutItem> children;
};

/// `(isvu)`: what happened to an entry.
struct MenuEvent {
    int id = 0;
    QString eventId;
    QDBusVariant data;
    uint timestamp = 0;
};
using MenuEventList = QList<MenuEvent>;

} // namespace
} // namespace pulse::platform

Q_DECLARE_METATYPE(pulse::platform::IconPixmap)
Q_DECLARE_METATYPE(pulse::platform::IconPixmapList)
Q_DECLARE_METATYPE(pulse::platform::ToolTip)
Q_DECLARE_METATYPE(pulse::platform::MenuItemProperties)
Q_DECLARE_METATYPE(pulse::platform::MenuItemPropertiesList)
Q_DECLARE_METATYPE(pulse::platform::MenuLayoutItem)
Q_DECLARE_METATYPE(pulse::platform::MenuEvent)
Q_DECLARE_METATYPE(pulse::platform::MenuEventList)

namespace pulse::platform {
namespace {

QDBusArgument& operator<<(QDBusArgument& arg, const IconPixmap& pixmap) {
    arg.beginStructure();
    arg << pixmap.width << pixmap.height << pixmap.bytes;
    arg.endStructure();
    return arg;
}

const QDBusArgument& operator>>(const QDBusArgument& arg, IconPixmap& pixmap) {
    arg.beginStructure();
    arg >> pixmap.width >> pixmap.height >> pixmap.bytes;
    arg.endStructure();
    return arg;
}

QDBusArgument& operator<<(QDBusArgument& arg, const ToolTip& tip) {
    arg.beginStructure();
    arg << tip.iconName << tip.icons << tip.title << tip.description;
    arg.endStructure();
    return arg;
}

const QDBusArgument& operator>>(const QDBusArgument& arg, ToolTip& tip) {
    arg.beginStructure();
    arg >> tip.iconName >> tip.icons >> tip.title >> tip.description;
    arg.endStructure();
    return arg;
}

QDBusArgument& operator<<(QDBusArgument& arg, const MenuItemProperties& item) {
    arg.beginStructure();
    arg << item.id << item.properties;
    arg.endStructure();
    return arg;
}

const QDBusArgument& operator>>(const QDBusArgument& arg, MenuItemProperties& item) {
    arg.beginStructure();
    arg >> item.id >> item.properties;
    arg.endStructure();
    return arg;
}

QDBusArgument& operator<<(QDBusArgument& arg, const MenuLayoutItem& item) {
    arg.beginStructure();
    arg << item.id << item.properties;
    arg.beginArray(QMetaType::fromType<QDBusVariant>());
    for (const MenuLayoutItem& child : item.children) {
        arg << QDBusVariant(QVariant::fromValue(child));
    }
    arg.endArray();
    arg.endStructure();
    return arg;
}

const QDBusArgument& operator>>(const QDBusArgument& arg, MenuLayoutItem& item) {
    arg.beginStructure();
    arg >> item.id >> item.properties;
    arg.beginArray();
    while (!arg.atEnd()) {
        QDBusVariant variant;
        arg >> variant;
        const QDBusArgument inner = variant.variant().value<QDBusArgument>();
        MenuLayoutItem child;
        inner >> child;
        item.children.append(child);
    }
    arg.endArray();
    arg.endStructure();
    return arg;
}

QDBusArgument& operator<<(QDBusArgument& arg, const MenuEvent& event) {
    arg.beginStructure();
    arg << event.id << event.eventId << event.data << event.timestamp;
    arg.endStructure();
    return arg;
}

const QDBusArgument& operator>>(const QDBusArgument& arg, MenuEvent& event) {
    arg.beginStructure();
    arg >> event.id >> event.eventId >> event.data >> event.timestamp;
    arg.endStructure();
    return arg;
}

void registerDBusTypes() {
    static bool done = false;
    if (done) {
        return;
    }
    done = true;
    qDBusRegisterMetaType<IconPixmap>();
    qDBusRegisterMetaType<IconPixmapList>();
    qDBusRegisterMetaType<ToolTip>();
    qDBusRegisterMetaType<MenuItemProperties>();
    qDBusRegisterMetaType<MenuItemPropertiesList>();
    qDBusRegisterMetaType<MenuLayoutItem>();
    qDBusRegisterMetaType<MenuEvent>();
    qDBusRegisterMetaType<MenuEventList>();
}

/// The icon at the sizes a panel may ask for, as `(iiay)`: ARGB, most significant byte first.
IconPixmapList pixmapsOf(const QImage& icon) {
    IconPixmapList out;
    if (icon.isNull()) {
        return out;
    }
    for (const int size : kIconSizes) {
        const QImage scaled = icon.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                                  .convertToFormat(QImage::Format_ARGB32);
        IconPixmap pixmap;
        pixmap.width = scaled.width();
        pixmap.height = scaled.height();
        pixmap.bytes.resize(static_cast<qsizetype>(scaled.width()) * scaled.height() * 4);
        auto* dst = reinterpret_cast<quint32*>(pixmap.bytes.data());
        for (int y = 0; y < scaled.height(); ++y) {
            const auto* src = reinterpret_cast<const quint32*>(scaled.constScanLine(y));
            for (int x = 0; x < scaled.width(); ++x) {
                *dst++ = qToBigEndian<quint32>(src[x]);
            }
        }
        out.append(pixmap);
    }
    return out;
}

/// dbusmenu reads "_" as the mnemonic marker: a literal one is written twice.
QString menuLabel(const QString& label) {
    QString out = label;
    out.replace(QLatin1Char('_'), QStringLiteral("__"));
    return out;
}

} // namespace

// ---- org.kde.StatusNotifierItem ---------------------------------------------------------------

/// The item's own interface. Properties are read by the panel; the `New…` signals tell it to read
/// again.
class StatusNotifierItemAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierItem")
    Q_PROPERTY(QString Category READ category)
    Q_PROPERTY(QString Id READ id)
    Q_PROPERTY(QString Title READ title)
    Q_PROPERTY(QString Status READ status)
    Q_PROPERTY(uint WindowId READ windowId)
    Q_PROPERTY(QString IconThemePath READ iconThemePath)
    Q_PROPERTY(QDBusObjectPath Menu READ menu)
    Q_PROPERTY(bool ItemIsMenu READ itemIsMenu)
    Q_PROPERTY(QString IconName READ iconName)
    Q_PROPERTY(pulse::platform::IconPixmapList IconPixmap READ iconPixmap)
    Q_PROPERTY(QString OverlayIconName READ overlayIconName)
    Q_PROPERTY(pulse::platform::IconPixmapList OverlayIconPixmap READ overlayIconPixmap)
    Q_PROPERTY(QString AttentionIconName READ attentionIconName)
    Q_PROPERTY(pulse::platform::IconPixmapList AttentionIconPixmap READ attentionIconPixmap)
    Q_PROPERTY(QString AttentionMovieName READ attentionMovieName)
    Q_PROPERTY(pulse::platform::ToolTip ToolTip READ toolTip)

public:
    StatusNotifierItemAdaptor(StatusNotifierItem* owner, QObject* parent)
        : QDBusAbstractAdaptor(parent), m_owner(owner) {
        setAutoRelaySignals(false);
    }

    QString category() const { return QStringLiteral("ApplicationStatus"); }
    QString id() const { return m_owner->m_id; }
    QString title() const { return m_owner->m_title; }
    QString status() const { return QStringLiteral("Active"); }
    uint windowId() const { return 0; }
    QString iconThemePath() const { return {}; }
    QDBusObjectPath menu() const { return QDBusObjectPath(kMenuPath); }
    bool itemIsMenu() const { return false; }
    QString iconName() const { return {}; }
    pulse::platform::IconPixmapList iconPixmap() const { return pixmapsOf(m_owner->m_icon); }
    QString overlayIconName() const { return {}; }
    pulse::platform::IconPixmapList overlayIconPixmap() const { return {}; }
    QString attentionIconName() const { return {}; }
    pulse::platform::IconPixmapList attentionIconPixmap() const { return {}; }
    QString attentionMovieName() const { return {}; }
    pulse::platform::ToolTip toolTip() const {
        ToolTip tip;
        tip.title = m_owner->m_toolTipTitle;
        tip.description = m_owner->m_toolTipText;
        return tip;
    }

    void announceIcon() { emit NewIcon(); }
    void announceToolTip() { emit NewToolTip(); }
    void announceTitle() { emit NewTitle(); }

public slots:
    void Activate(int /*x*/, int /*y*/) { emit m_owner->activated(); }
    void SecondaryActivate(int /*x*/, int /*y*/) { emit m_owner->secondaryActivated(); }
    // The panel shows the menu itself (the `Menu` property): nothing to do.
    void ContextMenu(int /*x*/, int /*y*/) {}
    void Scroll(int /*delta*/, const QString& /*orientation*/) {}
    void ProvideXdgActivationToken(const QString& /*token*/) {}

signals:
    void NewIcon();
    void NewToolTip();
    void NewTitle();
    void NewStatus(const QString& status);

private:
    StatusNotifierItem* m_owner;
};

// ---- com.canonical.dbusmenu ---------------------------------------------------------------------

/// The menu, in the format panels read (dbusmenu version 3): a root (id 0) and its entries.
class StatusNotifierMenuAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "com.canonical.dbusmenu")
    Q_PROPERTY(uint Version READ version)
    Q_PROPERTY(QString TextDirection READ textDirection)
    Q_PROPERTY(QString Status READ status)
    Q_PROPERTY(QStringList IconThemePath READ iconThemePath)

public:
    StatusNotifierMenuAdaptor(StatusNotifierItem* owner, QObject* parent)
        : QDBusAbstractAdaptor(parent), m_owner(owner) {
        setAutoRelaySignals(false);
    }

    uint version() const { return 3; }
    QString textDirection() const {
        return QGuiApplication::layoutDirection() == Qt::RightToLeft ? QStringLiteral("rtl")
                                                                     : QStringLiteral("ltr");
    }
    QString status() const { return QStringLiteral("normal"); }
    QStringList iconThemePath() const { return {}; }

    void announceLayout() { emit LayoutUpdated(m_owner->m_menuRevision, 0); }

public slots:
    uint GetLayout(int parentId, int /*recursionDepth*/, const QStringList& /*propertyNames*/,
                   pulse::platform::MenuLayoutItem& layout) {
        layout = MenuLayoutItem{};
        layout.id = parentId;
        if (parentId == 0) {
            layout.properties.insert(QStringLiteral("children-display"), QStringLiteral("submenu"));
            for (const TrayMenuEntry& entry : std::as_const(m_owner->m_menu)) {
                MenuLayoutItem child;
                child.id = entry.id;
                child.properties = propertiesOf(entry);
                layout.children.append(child);
            }
        } else if (const TrayMenuEntry* entry = find(parentId)) {
            layout.properties = propertiesOf(*entry);
        }
        return m_owner->m_menuRevision;
    }

    pulse::platform::MenuItemPropertiesList
    GetGroupProperties(const QList<int>& ids, const QStringList& /*propertyNames*/) {
        MenuItemPropertiesList out;
        const auto describe = [&out, this](int id) {
            if (id == 0) {
                MenuItemProperties root;
                root.properties.insert(QStringLiteral("children-display"),
                                       QStringLiteral("submenu"));
                out.append(root);
            } else if (const TrayMenuEntry* entry = find(id)) {
                out.append({id, propertiesOf(*entry)});
            }
        };
        if (ids.isEmpty()) {
            describe(0);
            for (const TrayMenuEntry& entry : std::as_const(m_owner->m_menu)) {
                describe(entry.id);
            }
        } else {
            for (const int id : ids) {
                describe(id);
            }
        }
        return out;
    }

    QDBusVariant GetProperty(int id, const QString& name) {
        if (const TrayMenuEntry* entry = find(id)) {
            return QDBusVariant(propertiesOf(*entry).value(name));
        }
        return QDBusVariant(QVariant());
    }

    void Event(int id, const QString& eventId, const QDBusVariant& /*data*/, uint /*timestamp*/) {
        if (eventId == QLatin1String("clicked") && find(id) != nullptr) {
            emit m_owner->menuItemTriggered(id);
        }
    }

    QList<int> EventGroup(const pulse::platform::MenuEventList& events) {
        QList<int> notFound;
        for (const MenuEvent& event : events) {
            if (find(event.id) == nullptr) {
                notFound.append(event.id);
            } else {
                Event(event.id, event.eventId, event.data, event.timestamp);
            }
        }
        return notFound;
    }

    bool AboutToShow(int /*id*/) {
        emit m_owner->menuAboutToShow();
        return false; // the layout is kept up to date as it changes
    }

    QList<int> AboutToShowGroup(const QList<int>& /*ids*/, QList<int>& idsNotFound) {
        idsNotFound.clear();
        emit m_owner->menuAboutToShow();
        return {};
    }

signals:
    void ItemsPropertiesUpdated(const pulse::platform::MenuItemPropertiesList& updated,
                                const pulse::platform::MenuItemPropertiesList& removed);
    void LayoutUpdated(uint revision, int parent);
    void ItemActivationRequested(int id, uint timestamp);

private:
    const TrayMenuEntry* find(int id) const {
        const auto it = std::find_if(m_owner->m_menu.cbegin(), m_owner->m_menu.cend(),
                                     [id](const TrayMenuEntry& e) { return e.id == id; });
        return it == m_owner->m_menu.cend() ? nullptr : &*it;
    }

    static QVariantMap propertiesOf(const TrayMenuEntry& entry) {
        QVariantMap properties;
        if (entry.separator) {
            properties.insert(QStringLiteral("type"), QStringLiteral("separator"));
        } else {
            properties.insert(QStringLiteral("label"), menuLabel(entry.label));
        }
        properties.insert(QStringLiteral("enabled"), entry.enabled);
        properties.insert(QStringLiteral("visible"), entry.visible);
        return properties;
    }

    StatusNotifierItem* m_owner;
};

// ---- StatusNotifierItem
// ---------------------------------------------------------------------------

StatusNotifierItem::StatusNotifierItem(QString id, QObject* parent)
    : QObject(parent), m_id(std::move(id)) {
    registerDBusTypes();
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        qCInfo(lcTray) << "no session bus: no notification-area icon";
        return;
    }
    // Is there a panel that shows icons? Asked now, and again whenever the watcher (or its host)
    // comes or goes.
    m_watcher = new QDBusServiceWatcher(kWatcherService, bus,
                                        QDBusServiceWatcher::WatchForRegistration |
                                            QDBusServiceWatcher::WatchForUnregistration,
                                        this);
    connect(m_watcher, &QDBusServiceWatcher::serviceRegistered, this,
            &StatusNotifierItem::refreshWatcher);
    connect(m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this] {
        m_registered = false; // the new watcher knows nothing of us
        refreshWatcher();
    });
    for (const char* signal : {"StatusNotifierHostRegistered", "StatusNotifierHostUnregistered"}) {
        bus.connect(kWatcherService, kWatcherPath, kWatcherService, QString::fromLatin1(signal),
                    this, SLOT(refreshWatcher()));
    }
    refreshWatcher();
}

StatusNotifierItem::~StatusNotifierItem() {
    withdraw();
}

bool StatusNotifierItem::available() const {
    return m_available;
}

bool StatusNotifierItem::shown() const {
    return m_shown;
}

QString StatusNotifierItem::serviceName() const {
    return m_service;
}

void StatusNotifierItem::setShown(bool shown) {
    if (shown == m_shown) {
        return;
    }
    m_shown = shown;
    if (!QDBusConnection::sessionBus().isConnected()) {
        return;
    }
    if (m_shown) {
        exportObjects();
        registerWithWatcher();
    } else {
        withdraw();
    }
}

void StatusNotifierItem::setTitle(const QString& title) {
    if (title == m_title) {
        return;
    }
    m_title = title;
    if (m_itemAdaptor != nullptr) {
        m_itemAdaptor->announceTitle();
    }
}

void StatusNotifierItem::setToolTip(const QString& title, const QString& description) {
    if (title == m_toolTipTitle && description == m_toolTipText) {
        return;
    }
    m_toolTipTitle = title;
    m_toolTipText = description;
    if (m_itemAdaptor != nullptr) {
        m_itemAdaptor->announceToolTip();
    }
}

void StatusNotifierItem::setIcon(const QImage& icon) {
    m_icon = icon;
    if (m_itemAdaptor != nullptr) {
        m_itemAdaptor->announceIcon();
    }
}

void StatusNotifierItem::setMenu(const QList<TrayMenuEntry>& entries) {
    const auto same = [](const TrayMenuEntry& a, const TrayMenuEntry& b) {
        return a.id == b.id && a.label == b.label && a.enabled == b.enabled &&
               a.visible == b.visible && a.separator == b.separator;
    };
    if (std::equal(entries.cbegin(), entries.cend(), m_menu.cbegin(), m_menu.cend(), same)) {
        return;
    }
    m_menu = entries;
    ++m_menuRevision;
    if (m_menuAdaptor != nullptr) {
        m_menuAdaptor->announceLayout();
    }
}

void StatusNotifierItem::exportObjects() {
    if (m_exported) {
        return;
    }
    static unsigned counter = 0;
    QDBusConnection bus = QDBusConnection::sessionBus();
    // In a Flatpak sandbox the bus proxy only lets the application own names under its own id, so
    // the item takes its name there (the watcher takes any service name, the spec's prefix is a
    // habit): no extra permission has to be asked (ADR-0051).
    const QString flatpakId = qEnvironmentVariable("FLATPAK_ID");
    m_service = QStringLiteral("%1StatusNotifierItem-%2-%3")
                    .arg(flatpakId.isEmpty() ? QStringLiteral("org.kde.") : flatpakId + u'.')
                    .arg(QCoreApplication::applicationPid())
                    .arg(++counter);
    m_itemObject = new QObject(this);
    m_itemAdaptor = new StatusNotifierItemAdaptor(this, m_itemObject);
    m_menuObject = new QObject(this);
    m_menuAdaptor = new StatusNotifierMenuAdaptor(this, m_menuObject);
    const bool ok = bus.registerService(m_service) &&
                    bus.registerObject(kItemPath, m_itemObject, QDBusConnection::ExportAdaptors) &&
                    bus.registerObject(kMenuPath, m_menuObject, QDBusConnection::ExportAdaptors);
    if (!ok) {
        qCWarning(lcTray) << "could not export the notification-area icon:" << bus.lastError();
        withdraw();
        return;
    }
    m_exported = true;
}

void StatusNotifierItem::withdraw() {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected() && !m_service.isEmpty()) {
        bus.unregisterObject(kItemPath);
        bus.unregisterObject(kMenuPath);
        bus.unregisterService(m_service);
    }
    delete m_itemObject; // and its adaptor
    delete m_menuObject;
    m_itemObject = nullptr;
    m_menuObject = nullptr;
    m_itemAdaptor = nullptr;
    m_menuAdaptor = nullptr;
    m_exported = false;
    m_registered = false;
    m_service.clear();
}

void StatusNotifierItem::registerWithWatcher() {
    if (!m_shown || !m_exported || m_registered || !m_available) {
        return;
    }
    m_registered = true;
    QDBusMessage call =
        QDBusMessage::createMethodCall(kWatcherService, kWatcherPath, kWatcherService,
                                       QStringLiteral("RegisterStatusNotifierItem"));
    call << m_service;
    auto* pending =
        new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    connect(pending, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* w) {
        if (w->isError()) {
            qCWarning(lcTray) << "the notification area refused the icon:" << w->error();
            m_registered = false;
        }
        w->deleteLater();
    });
}

void StatusNotifierItem::refreshWatcher() {
    QDBusConnection bus = QDBusConnection::sessionBus();
    const unsigned generation = ++m_refreshGeneration;
    m_watcherPresent =
        bus.interface() != nullptr && bus.interface()->isServiceRegistered(kWatcherService).value();
    if (!m_watcherPresent) {
        m_hostPresent = false;
        m_registered = false;
        setAvailable(false);
        return;
    }
    QDBusMessage get = QDBusMessage::createMethodCall(
        kWatcherService, kWatcherPath, QStringLiteral("org.freedesktop.DBus.Properties"),
        QStringLiteral("Get"));
    get << kWatcherService << QStringLiteral("IsStatusNotifierHostRegistered");
    auto* pending = new QDBusPendingCallWatcher(bus.asyncCall(get), this);
    connect(pending, &QDBusPendingCallWatcher::finished, this,
            [this, generation](QDBusPendingCallWatcher* w) {
                w->deleteLater();
                if (generation != m_refreshGeneration) {
                    return; // a newer answer is on its way
                }
                QDBusPendingReply<QDBusVariant> reply = *w;
                m_hostPresent = reply.isValid() && reply.value().variant().toBool();
                setAvailable(m_watcherPresent && m_hostPresent);
            });
}

void StatusNotifierItem::setAvailable(bool available) {
    if (available == m_available) {
        return;
    }
    m_available = available;
    if (m_available) {
        registerWithWatcher();
    }
    emit availableChanged();
}

} // namespace pulse::platform

#include "StatusNotifierItem.moc"

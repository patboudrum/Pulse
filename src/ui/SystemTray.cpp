#include "ui/SystemTray.h"

#ifdef PULSE_PLATFORM_STATUSNOTIFIER
#include "platform/linux/StatusNotifierItem.h"
#endif

#include <QCoreApplication>
#include <QImage>
#include <QVariantMap>

namespace pulse::ui {

namespace {

/// A file path Qt can open for @p url: a local file or a resource.
[[maybe_unused]] QString pathOf(const QUrl& url) {
    if (url.scheme() == QLatin1String("qrc")) {
        return QStringLiteral(":") + url.path();
    }
    return url.toLocalFile();
}

} // namespace

SystemTray::SystemTray(QObject* parent) : QObject(parent) {
#ifdef PULSE_PLATFORM_STATUSNOTIFIER
    m_item = new platform::StatusNotifierItem(QCoreApplication::applicationName().toLower(), this);
    m_item->setTitle(QStringLiteral("PULSE"));
    connect(m_item, &platform::StatusNotifierItem::availableChanged, this,
            &SystemTray::availableChanged);
    connect(m_item, &platform::StatusNotifierItem::activated, this, &SystemTray::activated);
    connect(m_item, &platform::StatusNotifierItem::secondaryActivated, this,
            &SystemTray::middleClicked);
    connect(m_item, &platform::StatusNotifierItem::menuItemTriggered, this, [this](int id) {
        const qsizetype index = id - 1;
        if (index >= 0 && index < m_ids.size()) {
            emit itemTriggered(m_ids.at(index));
        }
    });
#endif
}

SystemTray::~SystemTray() = default;

bool SystemTray::visible() const {
    return m_visible;
}

void SystemTray::setVisible(bool visible) {
    if (visible == m_visible) {
        return;
    }
    m_visible = visible;
#ifdef PULSE_PLATFORM_STATUSNOTIFIER
    m_item->setShown(m_visible);
#endif
    emit visibleChanged();
}

QString SystemTray::tooltip() const {
    return m_tooltip;
}

void SystemTray::setTooltip(const QString& tooltip) {
    if (tooltip == m_tooltip) {
        return;
    }
    m_tooltip = tooltip;
#ifdef PULSE_PLATFORM_STATUSNOTIFIER
    m_item->setToolTip(m_tooltip);
#endif
    emit tooltipChanged();
}

QUrl SystemTray::iconSource() const {
    return m_iconSource;
}

void SystemTray::setIconSource(const QUrl& source) {
    if (source == m_iconSource) {
        return;
    }
    m_iconSource = source;
#ifdef PULSE_PLATFORM_STATUSNOTIFIER
    m_item->setIcon(QImage(pathOf(m_iconSource)));
#endif
    emit iconSourceChanged();
}

QVariantList SystemTray::items() const {
    return m_items;
}

void SystemTray::setItems(const QVariantList& items) {
    m_items = items;
    m_ids.clear();
#ifdef PULSE_PLATFORM_STATUSNOTIFIER
    QList<platform::TrayMenuEntry> entries;
#endif
    for (const QVariant& value : items) {
        const QVariantMap item = value.toMap();
        m_ids.append(item.value(QStringLiteral("id")).toString());
#ifdef PULSE_PLATFORM_STATUSNOTIFIER
        platform::TrayMenuEntry entry;
        entry.id = static_cast<int>(m_ids.size()); // position + 1
        entry.label = item.value(QStringLiteral("text")).toString();
        entry.enabled = item.value(QStringLiteral("enabled"), true).toBool();
        entry.visible = item.value(QStringLiteral("visible"), true).toBool();
        entry.separator = item.value(QStringLiteral("separator"), false).toBool();
        entries.append(entry);
#endif
    }
#ifdef PULSE_PLATFORM_STATUSNOTIFIER
    m_item->setMenu(entries);
#endif
    emit itemsChanged();
}

bool SystemTray::available() const {
#ifdef PULSE_PLATFORM_STATUSNOTIFIER
    return m_item->available();
#else
    return false;
#endif
}

} // namespace pulse::ui

#include "platform/linux/DesktopNotifier.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QLoggingCategory>
#include <QStringList>
#include <QVariantMap>

namespace pulse::platform {

namespace {

Q_LOGGING_CATEGORY(lcNotify, "pulse.notifications")

const QString kService = QStringLiteral("org.freedesktop.Notifications");
const QString kPath = QStringLiteral("/org/freedesktop/Notifications");
const QString kInterface = QStringLiteral("org.freedesktop.Notifications");
constexpr int kTimeoutMs = 5000; ///< how long the notification stays up
constexpr int kCallTimeoutMs = 5000;

QString escapeMarkup(const QString& text) {
    QString out = text;
    out.replace(QLatin1Char('&'), QStringLiteral("&amp;"));
    out.replace(QLatin1Char('<'), QStringLiteral("&lt;"));
    out.replace(QLatin1Char('>'), QStringLiteral("&gt;"));
    return out;
}

} // namespace

DesktopNotifier::DesktopNotifier(QString applicationName, QString desktopEntry, QString service,
                                 QObject* parent)
    : QObject(parent), m_applicationName(std::move(applicationName)),
      m_desktopEntry(std::move(desktopEntry)),
      m_service(service.isEmpty() ? kService : std::move(service)) {}

DesktopNotifier::~DesktopNotifier() = default;

void DesktopNotifier::notify(const QString& title, const QString& body, const QString& imageFile) {
    const Pending what{title, body, imageFile};
    if (m_known) {
        send(what);
        return;
    }
    m_pending = what; // only the latest matters
    m_hasPending = true;
    if (!m_asking) {
        askCapabilities();
    }
}

void DesktopNotifier::askCapabilities() {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        m_failed = true;
        m_hasPending = false;
        return;
    }
    m_asking = true;
    QDBusMessage call = QDBusMessage::createMethodCall(m_service, kPath, kInterface,
                                                       QStringLiteral("GetCapabilities"));
    auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(call, kCallTimeoutMs), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this](QDBusPendingCallWatcher* done) {
                done->deleteLater();
                m_asking = false;
                const QDBusPendingReply<QStringList> reply = *done;
                if (reply.isError()) {
                    qCInfo(lcNotify) << "no notification server:" << reply.error().message();
                    m_failed = true;
                    m_hasPending = false;
                    return; // asked again with the next notification
                }
                m_markup = reply.value().contains(QStringLiteral("body-markup"));
                m_known = true;
                if (m_hasPending) {
                    m_hasPending = false;
                    send(m_pending);
                }
            });
}

void DesktopNotifier::send(const Pending& what) {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        m_failed = true;
        return;
    }
    QVariantMap hints;
    hints.insert(QStringLiteral("desktop-entry"), m_desktopEntry);
    hints.insert(QStringLiteral("urgency"), QVariant::fromValue<uchar>(0)); // low
    hints.insert(QStringLiteral("category"), QStringLiteral("x-gnome.music"));
    hints.insert(QStringLiteral("suppress-sound"), true);
    if (!what.image.isEmpty()) {
        hints.insert(QStringLiteral("image-path"), what.image);
    }
    QDBusMessage call =
        QDBusMessage::createMethodCall(m_service, kPath, kInterface, QStringLiteral("Notify"));
    call.setArguments({m_applicationName, QVariant::fromValue<uint>(m_lastId),
                       m_desktopEntry, // the icon: by name, the application's own
                       what.title, m_markup ? escapeMarkup(what.body) : what.body, QStringList(),
                       hints, kTimeoutMs});
    auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(call, kCallTimeoutMs), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this](QDBusPendingCallWatcher* done) {
                done->deleteLater();
                const QDBusPendingReply<uint> reply = *done;
                if (reply.isError()) {
                    qCInfo(lcNotify) << "notification refused:" << reply.error().message();
                    m_failed = true;
                    m_known = false; // the server may have changed: read its capabilities again
                    m_lastId = 0;
                    return;
                }
                m_failed = false;
                m_lastId = reply.value();
            });
}

} // namespace pulse::platform

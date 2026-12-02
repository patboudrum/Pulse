#include "platform/SingleInstance.h"

#include <QByteArray>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QLoggingCategory>
#include <QStandardPaths>
#include <QTimer>

#include <memory>

namespace pulse::platform {

namespace {

Q_LOGGING_CATEGORY(lcSingle, "pulse.singleinstance")

constexpr int kProtocolVersion = 1;
constexpr int kLockWaitMs = 5000;
constexpr int kConnectWaitMs = 1000;
constexpr qsizetype kMaxArguments = 100000;

/// Same for one user, different for two (the socket of the runtime folder already is, a Windows
/// pipe is global to the machine).
QString userKey() {
    const QByteArray seed = QDir::homePath().toUtf8();
    return QString::fromLatin1(QCryptographicHash::hash(seed, QCryptographicHash::Sha1).toHex())
        .left(12);
}

#ifndef Q_OS_WIN
/// A Unix socket's path must fit in `sockaddr_un` (108 bytes, the terminator included).
constexpr qsizetype kMaxSocketPath = 100;

/// In a Flatpak sandbox only `$XDG_RUNTIME_DIR/app/$FLATPAK_ID` is shared between the instances of
/// the application (the rest of the runtime folder, and /tmp, are private to each one): the socket
/// must be there for a second launch to find the first (ADR-0051). Empty outside a sandbox.
QString sandboxSharedFolder() {
    const QString id = qEnvironmentVariable("FLATPAK_ID");
    const QString runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (id.isEmpty() || runtime.isEmpty()) {
        return {};
    }
    const QString dir = QDir(runtime).filePath(QStringLiteral("app/") + id);
    return QFileInfo(dir).isDir() ? dir : QString();
}

QString baseFolder(const QString& file) {
    if (const QString shared = sandboxSharedFolder(); !shared.isEmpty()) {
        return shared;
    }
    QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (dir.isEmpty() || !QFileInfo(dir).isDir() ||
        QDir(dir).filePath(file).toUtf8().size() > kMaxSocketPath) {
        dir = QDir::tempPath(); // the socket itself is for its user only (UserAccessOption)
    }
    return dir;
}
#endif

} // namespace

QString SingleInstance::defaultServerName() {
    const QString name = QStringLiteral("pulse-%1").arg(userKey());
#ifdef Q_OS_WIN
    return name; // a named pipe
#else
    const QString file = name + QStringLiteral(".sock");
    return QDir(baseFolder(file)).filePath(file);
#endif
}

QString SingleInstance::defaultLockPath() {
#ifndef Q_OS_WIN
    if (const QString shared = sandboxSharedFolder(); !shared.isEmpty()) {
        return QDir(shared).filePath(QStringLiteral("pulse-%1.lock").arg(userKey()));
    }
#endif
    return QDir(QDir::tempPath()).filePath(QStringLiteral("pulse-%1.lock").arg(userKey()));
}

SingleInstance::SingleInstance(QString serverName, QString lockPath, QObject* parent)
    : QObject(parent), m_serverName(std::move(serverName)), m_lockPath(std::move(lockPath)) {
    qRegisterMetaType<LaunchRequest>();
}

SingleInstance::~SingleInstance() = default;

QByteArray SingleInstance::encode(const LaunchRequest& request) {
    QJsonObject object;
    object.insert(QStringLiteral("v"), kProtocolVersion);
    object.insert(QStringLiteral("directory"), request.directory);
    object.insert(QStringLiteral("enqueue"), request.enqueue);
    object.insert(QStringLiteral("arguments"), QJsonArray::fromStringList(request.arguments));
    return QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n';
}

bool SingleInstance::decode(const QByteArray& line, LaunchRequest& request) {
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(line.trimmed(), &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) {
        return false;
    }
    const QJsonObject object = document.object();
    if (object.value(QStringLiteral("v")).toInt(-1) != kProtocolVersion) {
        return false;
    }
    const QJsonValue directory = object.value(QStringLiteral("directory"));
    const QJsonValue enqueue = object.value(QStringLiteral("enqueue"));
    const QJsonValue arguments = object.value(QStringLiteral("arguments"));
    if (!directory.isString() || !enqueue.isBool() || !arguments.isArray()) {
        return false;
    }
    const QJsonArray list = arguments.toArray();
    if (list.size() > kMaxArguments) {
        return false;
    }
    LaunchRequest out;
    out.directory = directory.toString();
    out.enqueue = enqueue.toBool();
    for (const QJsonValue& item : list) {
        if (!item.isString()) {
            return false;
        }
        out.arguments.append(item.toString());
    }
    request = std::move(out);
    return true;
}

SingleInstance::Outcome SingleInstance::acquire(const LaunchRequest& request) {
    if (m_server != nullptr) {
        return Outcome::Primary;
    }
    // Two launches at the same moment must not both find the socket missing and both make it.
    QLockFile lock(m_lockPath);
    lock.setStaleLockTime(30000);
    if (!lock.tryLock(kLockWaitMs)) {
        qCWarning(lcSingle) << "could not take" << m_lockPath
                            << "- running without an instance check";
        return Outcome::Unreachable;
    }

    bool connected = false;
    const Outcome forwarded = tryForward(request, connected);
    if (connected) {
        return forwarded; // Forwarded, or Unreachable if the running instance never answered
    }

    // Nobody answers: what is left of the socket (a crash) is stale.
    QLocalServer::removeServer(m_serverName);
    auto* server = new QLocalServer(this);
    server->setSocketOptions(QLocalServer::UserAccessOption);
    server->setMaxPendingConnections(16);
    if (!server->listen(m_serverName)) {
        qCWarning(lcSingle) << "cannot listen on" << m_serverName << server->errorString();
        delete server;
        return Outcome::Unreachable;
    }
    m_server = server;
    connect(m_server, &QLocalServer::newConnection, this, &SingleInstance::onNewConnection);
    return Outcome::Primary;
}

SingleInstance::Outcome SingleInstance::tryForward(const LaunchRequest& request, bool& connected) {
    QLocalSocket socket;
    socket.connectToServer(m_serverName);
    connected = socket.waitForConnected(kConnectWaitMs);
    if (!connected) {
        return Outcome::Unreachable;
    }
    socket.write(encode(request));
    if (!socket.waitForBytesWritten(m_answerTimeoutMs)) {
        qCWarning(lcSingle) << "the running instance did not take the request";
        return Outcome::Unreachable;
    }
    QByteArray answer;
    while (!answer.contains('\n')) {
        if (!socket.waitForReadyRead(m_answerTimeoutMs)) {
            break;
        }
        answer += socket.readAll();
    }
    if (answer.trimmed() == "ok") {
        return Outcome::Forwarded;
    }
    qCWarning(lcSingle) << "the running instance did not accept the request:" << answer.trimmed();
    return Outcome::Unreachable;
}

void SingleInstance::onNewConnection() {
    while (QLocalSocket* socket = m_server->nextPendingConnection()) {
        serve(socket);
    }
}

void SingleInstance::serve(QLocalSocket* socket) {
    struct State {
        QByteArray data;
        bool answered = false;
    };
    socket->setParent(m_server);
    auto state = std::make_shared<State>();
    auto* timer = new QTimer(socket);
    timer->setSingleShot(true);
    timer->setInterval(m_answerTimeoutMs);
    connect(timer, &QTimer::timeout, socket, &QLocalSocket::abort);
    connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
    timer->start();

    connect(socket, &QLocalSocket::readyRead, this, [this, socket, state, timer] {
        if (state->answered) {
            return;
        }
        state->data.append(socket->readAll());
        const qsizetype end = state->data.indexOf('\n');
        if (end < 0 && state->data.size() <= kMaxRequestBytes) {
            return; // not all of it yet
        }
        state->answered = true;
        timer->stop();
        LaunchRequest request;
        const bool ok =
            end >= 0 && end <= kMaxRequestBytes && decode(state->data.left(end), request);
        socket->write(ok ? "ok\n" : "error\n");
        socket->disconnectFromServer(); // after what is queued has been written
        if (ok) {
            emit launchRequested(request);
        } else {
            qCWarning(lcSingle) << "refused a malformed or oversized request";
        }
    });
}

} // namespace pulse::platform

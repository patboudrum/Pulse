#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

class QLocalServer;
class QLocalSocket;
class QTimer;

namespace pulse::platform {

/// What one launch of the program asks for: the arguments of its command line (files, folders,
/// playlists, `file:` URLs, as typed) and the folder it was started from, which relative paths are
/// taken from.
struct LaunchRequest {
    QStringList arguments;
    QString directory;
    /// Add to the playlist instead of replacing it (`--enqueue`).
    bool enqueue = false;

    friend bool operator==(const LaunchRequest&, const LaunchRequest&) = default;
};

/// One PULSE per user: a second launch hands its command line to the one that runs and exits.
///
/// The first launch listens on a local socket (a Unix socket in the runtime folder, a named pipe on
/// Windows; reachable by its user only). A later launch finds it, sends its `LaunchRequest` as one
/// line of JSON, and waits for the answer, which says the first instance took it.
///
/// `acquire` settles the question in one blocking call (a fraction of a second; at most a few
/// seconds if the running instance is stuck), holding a lock file while it does so, so that two
/// launches at the same moment cannot both decide they are first. If nothing can be settled (the
/// running instance does not answer, the socket cannot be made), the result is `Unreachable` and
/// the program runs on its own, as it did before there was an instance check, rather than refusing
/// to start.
///
/// Used from the GUI thread; the server side needs the event loop to be running.
class SingleInstance : public QObject {
    Q_OBJECT

public:
    enum class Outcome {
        Primary,     ///< nobody else runs: this one is the instance, and listens
        Forwarded,   ///< another runs and has the request: this one should exit
        Unreachable, ///< could not tell: run on without an instance check
    };
    Q_ENUM(Outcome)

    /// @p serverName is the socket (an absolute path on Unix) and @p lockPath the lock file.
    SingleInstance(QString serverName, QString lockPath, QObject* parent = nullptr);
    ~SingleInstance() override;

    /// Names that are the same for every launch by one user and differ between users.
    static QString defaultServerName();
    static QString defaultLockPath();

    /// Becomes the instance, or hands @p request to the one that is. Call once, early.
    Outcome acquire(const LaunchRequest& request);

    [[nodiscard]] bool isPrimary() const { return m_server != nullptr; }

    /// How long the sender waits for the running instance to take its request (and the longest a
    /// request may take to arrive at the receiving end). Settable for the tests.
    static constexpr int kAnswerTimeoutMs = 5000;
    void setAnswerTimeoutMs(int ms) { m_answerTimeoutMs = ms; }
    /// A request bigger than this is refused (a command line that long is not one).
    static constexpr qsizetype kMaxRequestBytes = 4 * 1024 * 1024;

    /// The request as one line of JSON, and back; `std::nullopt`-like: false when it is not one.
    static QByteArray encode(const LaunchRequest& request);
    static bool decode(const QByteArray& line, LaunchRequest& request);

signals:
    /// Another launch asked for something (never for this launch's own request).
    void launchRequested(const pulse::platform::LaunchRequest& request);

private:
    Outcome tryForward(const LaunchRequest& request, bool& connected);
    void onNewConnection();
    void serve(QLocalSocket* socket);

    QString m_serverName;
    QString m_lockPath;
    QLocalServer* m_server = nullptr;
    int m_answerTimeoutMs = kAnswerTimeoutMs;
};

} // namespace pulse::platform

Q_DECLARE_METATYPE(pulse::platform::LaunchRequest)

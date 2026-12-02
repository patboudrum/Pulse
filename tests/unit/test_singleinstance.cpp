// One PULSE per user (phase 10.4): the first launch listens, a later one hands over its command
// line and is told it was taken. The "later launch" runs on a worker thread (its call blocks, and
// the first instance answers from this thread's event loop).
#include "platform/SingleInstance.h"

#include <QLocalServer>
#include <QLocalSocket>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include <cstring>
#include <future>

#ifdef Q_OS_UNIX
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif

using pulse::platform::LaunchRequest;
using pulse::platform::SingleInstance;

namespace {

/// Server name and lock file of one test, in a folder of its own (a Unix socket path is short).
struct Names {
    Names() {
#ifdef Q_OS_WIN
        server = QStringLiteral("pulse-test-%1").arg(QCoreApplication::applicationPid());
#else
        server = dir.filePath(QStringLiteral("s.sock"));
#endif
        lock = dir.filePath(QStringLiteral("s.lock"));
    }
    QTemporaryDir dir;
    QString server;
    QString lock;
};

LaunchRequest sample() {
    LaunchRequest request;
    request.arguments = {QStringLiteral("/music/a b.flac"), QStringLiteral("é ü/日本.mp3"),
                         QStringLiteral("file:///tmp/x.m3u")};
    request.directory = QStringLiteral("/home/me/Music");
    request.enqueue = true;
    return request;
}

/// What a launch that finds an instance gets, run off this thread.
std::future<SingleInstance::Outcome> launchLater(const Names& names, const LaunchRequest& request,
                                                 int timeoutMs = SingleInstance::kAnswerTimeoutMs) {
    return std::async(std::launch::async, [&names, request, timeoutMs] {
        SingleInstance second(names.server, names.lock);
        second.setAnswerTimeoutMs(timeoutMs);
        return second.acquire(request);
    });
}

SingleInstance::Outcome waitFor(std::future<SingleInstance::Outcome>& result) {
    while (result.wait_for(std::chrono::milliseconds(10)) != std::future_status::ready) {
        QCoreApplication::processEvents();
    }
    return result.get();
}

} // namespace

class TestSingleInstance : public QObject {
    Q_OBJECT

private slots:
    void aRequestSurvivesTheWire();
    void whatIsNotARequestIsRefused();
    void theFirstLaunchBecomesTheInstance();
    void aLaterLaunchHandsItsCommandLineOver();
    void aLaterLaunchWithNothingToOpenIsAlsoDelivered();
    void severalLaunchesAreAllDelivered();
    void theNameIsFreedWhenTheInstanceGoes();
    void aLeftoverSocketIsNotAnInstance();
    void aStuckInstanceDoesNotStopALaterLaunch();
    void aMalformedRequestIsAnsweredWithAnErrorAndNotDelivered();
    void anOversizedRequestIsRefused();
    void aLockThatCannotBeHadLeavesTheLaunchOnItsOwn();
    void theDefaultNamesAreStable();
    void aFlatpakSandboxKeepsTheSocketInItsSharedFolder();
};

void TestSingleInstance::aRequestSurvivesTheWire() {
    const LaunchRequest in = sample();
    const QByteArray line = SingleInstance::encode(in);
    QVERIFY(line.endsWith('\n'));
    QCOMPARE(line.count('\n'), 1); // one line, whatever the arguments hold
    LaunchRequest out;
    QVERIFY(SingleInstance::decode(line, out));
    QCOMPARE(out, in);

    LaunchRequest nothing;
    QVERIFY(SingleInstance::decode(SingleInstance::encode(nothing), out));
    QCOMPARE(out, nothing);

    // An argument with a line break or a quote stays one argument.
    LaunchRequest odd;
    odd.arguments = {QStringLiteral("a\nb\"c\\d"), QString()};
    QVERIFY(SingleInstance::decode(SingleInstance::encode(odd), out));
    QCOMPARE(out, odd);
}

void TestSingleInstance::whatIsNotARequestIsRefused() {
    LaunchRequest out;
    out.arguments = {QStringLiteral("untouched")};
    const char* bad[] = {
        "",
        "hello",
        "[]",
        "{}",
        R"({"v":2,"directory":"","enqueue":false,"arguments":[]})",
        R"({"v":1,"directory":1,"enqueue":false,"arguments":[]})",
        R"({"v":1,"directory":"","enqueue":"yes","arguments":[]})",
        R"({"v":1,"directory":"","enqueue":false,"arguments":"a"})",
        R"({"v":1,"directory":"","enqueue":false,"arguments":["a",2]})",
        R"({"v":1,"directory":"","enqueue":false,"arguments":[)",
    };
    for (const char* text : bad) {
        QVERIFY2(!SingleInstance::decode(QByteArray(text), out), text);
    }
    QCOMPARE(out.arguments,
             (QStringList{QStringLiteral("untouched")})); // a refusal changes nothing
}

void TestSingleInstance::theFirstLaunchBecomesTheInstance() {
    Names names;
    SingleInstance first(names.server, names.lock);
    QCOMPARE(first.acquire(sample()), SingleInstance::Outcome::Primary);
    QVERIFY(first.isPrimary());
    QCOMPARE(first.acquire(sample()),
             SingleInstance::Outcome::Primary); // asking again changes nothing
}

void TestSingleInstance::aLaterLaunchHandsItsCommandLineOver() {
    Names names;
    SingleInstance first(names.server, names.lock);
    QCOMPARE(first.acquire({}), SingleInstance::Outcome::Primary);
    QSignalSpy spy(&first, &SingleInstance::launchRequested);

    auto later = launchLater(names, sample());
    QCOMPARE(waitFor(later), SingleInstance::Outcome::Forwarded);
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).value<LaunchRequest>(), sample());
    QVERIFY(first.isPrimary()); // the one that runs goes on
}

void TestSingleInstance::aLaterLaunchWithNothingToOpenIsAlsoDelivered() {
    // A bare second launch still means "show me".
    Names names;
    SingleInstance first(names.server, names.lock);
    QCOMPARE(first.acquire({}), SingleInstance::Outcome::Primary);
    QSignalSpy spy(&first, &SingleInstance::launchRequested);
    auto later = launchLater(names, LaunchRequest{});
    QCOMPARE(waitFor(later), SingleInstance::Outcome::Forwarded);
    QCOMPARE(spy.count(), 1);
    QVERIFY(spy.at(0).at(0).value<LaunchRequest>().arguments.isEmpty());
}

void TestSingleInstance::severalLaunchesAreAllDelivered() {
    Names names;
    SingleInstance first(names.server, names.lock);
    QCOMPARE(first.acquire({}), SingleInstance::Outcome::Primary);
    QSignalSpy spy(&first, &SingleInstance::launchRequested);
    std::vector<std::future<SingleInstance::Outcome>> launches;
    for (int i = 0; i < 6; ++i) {
        LaunchRequest request;
        request.arguments = {QStringLiteral("track%1.mp3").arg(i)};
        launches.push_back(launchLater(names, request));
    }
    for (auto& launch : launches) {
        QCOMPARE(waitFor(launch), SingleInstance::Outcome::Forwarded);
    }
    QCOMPARE(spy.count(), 6);
    QStringList got;
    for (const auto& call : spy) {
        got << call.at(0).value<LaunchRequest>().arguments.value(0);
    }
    got.sort();
    QCOMPARE(got, (QStringList{"track0.mp3", "track1.mp3", "track2.mp3", "track3.mp3", "track4.mp3",
                               "track5.mp3"}));
}

void TestSingleInstance::theNameIsFreedWhenTheInstanceGoes() {
    Names names;
    {
        SingleInstance first(names.server, names.lock);
        QCOMPARE(first.acquire({}), SingleInstance::Outcome::Primary);
    }
    SingleInstance next(names.server, names.lock);
    QCOMPARE(next.acquire({}), SingleInstance::Outcome::Primary); // not "forwarded to nobody"
}

void TestSingleInstance::aLeftoverSocketIsNotAnInstance() {
#ifdef Q_OS_UNIX
    // What a crash leaves: a socket file nobody listens on.
    Names names;
    const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    QVERIFY(fd >= 0);
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    const QByteArray path = QFile::encodeName(names.server);
    QVERIFY(path.size() < static_cast<qsizetype>(sizeof(address.sun_path)));
    std::memcpy(address.sun_path, path.constData(), static_cast<size_t>(path.size()));
    QCOMPARE(::bind(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)), 0);
    ::close(fd); // the file stays
    QVERIFY(QFile::exists(names.server));

    SingleInstance first(names.server, names.lock);
    QCOMPARE(first.acquire({}), SingleInstance::Outcome::Primary);
    QSignalSpy spy(&first, &SingleInstance::launchRequested);
    auto later = launchLater(names, sample());
    QCOMPARE(waitFor(later), SingleInstance::Outcome::Forwarded); // and it works
    QCOMPARE(spy.count(), 1);
#else
    QSKIP("a stale Unix socket file: not on this platform");
#endif
}

void TestSingleInstance::aStuckInstanceDoesNotStopALaterLaunch() {
    // Something listens but never answers (a frozen instance): the later launch gives up waiting
    // and runs on its own, instead of hanging or taking the name.
    Names names;
    QLocalServer stuck;
    QVERIFY(stuck.listen(names.server));
    auto later = launchLater(names, sample(), 300);
    QCOMPARE(waitFor(later), SingleInstance::Outcome::Unreachable);
}

void TestSingleInstance::aMalformedRequestIsAnsweredWithAnErrorAndNotDelivered() {
    Names names;
    SingleInstance first(names.server, names.lock);
    QCOMPARE(first.acquire({}), SingleInstance::Outcome::Primary);
    QSignalSpy spy(&first, &SingleInstance::launchRequested);

    QLocalSocket client;
    client.connectToServer(names.server);
    QVERIFY(client.waitForConnected(2000));
    client.write("this is not json\n");
    QTRY_VERIFY(client.bytesAvailable() > 0 || client.state() != QLocalSocket::ConnectedState);
    QCOMPARE(client.readAll().trimmed(), QByteArray("error"));
    QCOMPARE(spy.count(), 0);

    // The instance is fine afterwards.
    auto later = launchLater(names, sample());
    QCOMPARE(waitFor(later), SingleInstance::Outcome::Forwarded);
    QCOMPARE(spy.count(), 1);
}

void TestSingleInstance::anOversizedRequestIsRefused() {
    Names names;
    SingleInstance first(names.server, names.lock);
    QCOMPARE(first.acquire({}), SingleInstance::Outcome::Primary);
    QSignalSpy spy(&first, &SingleInstance::launchRequested);

    QLocalSocket client;
    client.connectToServer(names.server);
    QVERIFY(client.waitForConnected(2000));
    // No line break, more than a command line could ever hold: the instance lets go as soon as it
    // has seen too much, without waiting for a line that is not coming.
    const QByteArray chunk(64 * 1024, 'a');
    QElapsedTimer clock;
    clock.start();
    for (qsizetype sent = 0;
         sent < SingleInstance::kMaxRequestBytes + 4 * chunk.size() &&
         client.state() == QLocalSocket::ConnectedState && clock.elapsed() < 3000;
         sent += chunk.size()) {
        client.write(chunk);
        while (client.bytesToWrite() > 0 && client.state() == QLocalSocket::ConnectedState &&
               clock.elapsed() < 3000) {
            QCoreApplication::processEvents(); // the instance reads what is sent
            client.waitForBytesWritten(5);
        }
    }
    // The instance let go (the answer may be lost with it: it closed with data unread) and
    // delivered nothing.
    QTRY_VERIFY_WITH_TIMEOUT(client.state() == QLocalSocket::UnconnectedState, 1000);
    QVERIFY(clock.elapsed() < 3000); // not the 5 s timeout
    QCOMPARE(spy.count(), 0);
}

void TestSingleInstance::aLockThatCannotBeHadLeavesTheLaunchOnItsOwn() {
    // The lock file's folder cannot be written: not an instance check we can make.
    Names names;
    SingleInstance first(QStringLiteral("unused"),
                         names.dir.filePath(QStringLiteral("no/such/dir/x.lock")));
    QCOMPARE(first.acquire({}), SingleInstance::Outcome::Unreachable);
    QVERIFY(!first.isPrimary());
}

void TestSingleInstance::theDefaultNamesAreStable() {
    QCOMPARE(SingleInstance::defaultServerName(), SingleInstance::defaultServerName());
    QVERIFY(!SingleInstance::defaultServerName().isEmpty());
    QVERIFY(!SingleInstance::defaultLockPath().isEmpty());
#ifdef Q_OS_UNIX
    QVERIFY(QDir::isAbsolutePath(SingleInstance::defaultServerName()));
    QVERIFY(SingleInstance::defaultServerName().size() < 100); // a Unix socket path is short
#endif
}

void TestSingleInstance::aFlatpakSandboxKeepsTheSocketInItsSharedFolder() {
#ifdef Q_OS_UNIX
    // Only $XDG_RUNTIME_DIR/app/$FLATPAK_ID is shared between the instances of a Flatpak
    // (ADR-0051).
    QTemporaryDir runtime;
    QVERIFY(runtime.isValid());
    const QByteArray oldRuntime = qgetenv("XDG_RUNTIME_DIR");
    const QByteArray oldId = qgetenv("FLATPAK_ID");
    qputenv("XDG_RUNTIME_DIR", runtime.path().toUtf8());

    // In a sandbox whose shared folder is there: the socket and the lock live in it.
    qputenv("FLATPAK_ID", "org.example.Test");
    QVERIFY(QDir(runtime.path()).mkpath(QStringLiteral("app/org.example.Test")));
    const QString shared = QDir(runtime.path()).filePath(QStringLiteral("app/org.example.Test"));
    QCOMPARE(QFileInfo(SingleInstance::defaultServerName()).absolutePath(), shared);
    QCOMPARE(QFileInfo(SingleInstance::defaultLockPath()).absolutePath(), shared);

    // A sandbox without that folder (an older Flatpak) falls back to the usual places.
    qputenv("FLATPAK_ID", "org.example.Other");
    QCOMPARE(QFileInfo(SingleInstance::defaultServerName()).absolutePath(), runtime.path());
    QCOMPARE(QFileInfo(SingleInstance::defaultLockPath()).absolutePath(), QDir::tempPath());

    // Outside a sandbox: the runtime folder itself.
    qunsetenv("FLATPAK_ID");
    QCOMPARE(QFileInfo(SingleInstance::defaultServerName()).absolutePath(), runtime.path());

    if (oldRuntime.isNull()) {
        qunsetenv("XDG_RUNTIME_DIR");
    } else {
        qputenv("XDG_RUNTIME_DIR", oldRuntime);
    }
    if (!oldId.isNull()) {
        qputenv("FLATPAK_ID", oldId);
    }
#else
    QSKIP("Flatpak is a Linux sandbox");
#endif
}

QTEST_MAIN(TestSingleInstance)
#include "test_singleinstance.moc"

// What a launch of the program does to the running player (phase 10.4): the command line of this
// launch, and the one a later launch hands over. The player is the real one on the null audio
// backend.
#include "WavFile.h"
#include "audio/AudioEngine.h"
#include "ui/LaunchHandler.h"
#include "ui/PlayerController.h"

#include <QDir>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QUrl>
#include <QtTest>

#include <memory>

using pulse::platform::LaunchRequest;
using pulse::ui::LaunchHandler;
using pulse::ui::PlayerController;

namespace {

struct Fixture {
    Fixture() {
        pulse::audio::EngineOptions options;
        options.useNullBackend = true;
        player = std::make_unique<PlayerController>(
            std::make_unique<pulse::audio::AudioEngine>(options));
        handler = std::make_unique<LaunchHandler>(*player);
        QDir().mkpath(dir.filePath(QStringLiteral("album")));
        for (const char* name : {"a.wav", "b.wav", "c.wav"}) {
            const QString path = dir.filePath(QStringLiteral("album/") + QLatin1String(name));
            if (!pulse::test::writeWav(path, 3.0, [](double) { return 0.0; })) {
                ok = false;
            }
        }
    }
    QString file(const QString& name) const { return dir.filePath("album/" + name); }
    QStringList queue() const {
        QStringList out;
        for (int i = 0; i < player->queueLength(); ++i) {
            out << player->trackPath(i);
        }
        return out;
    }

    bool ok = true;
    QTemporaryDir dir;
    std::unique_ptr<PlayerController> player;
    std::unique_ptr<LaunchHandler> handler;
};

LaunchRequest request(const QStringList& arguments, const QString& directory = {},
                      bool enqueue = false) {
    LaunchRequest r;
    r.arguments = arguments;
    r.directory = directory;
    r.enqueue = enqueue;
    return r;
}

} // namespace

class TestLaunchHandler : public QObject {
    Q_OBJECT

private slots:
    void filesReplaceTheListAndPlay();
    void relativePathsAreTakenFromTheLaunchDirectory();
    void aFolderIsExpanded();
    void enqueueAddsToTheListAndStartsAnIdlePlayer();
    void enqueueLeavesWhatPlaysAlone();
    void aBareLaunchOnlyShowsTheWindow();
    void aLaunchWithNothingOpenableLeavesTheListAlone();
    void aReplacingLaunchShowsTheWindow();
    void anEnqueueOfFilesDoesNotStealTheFocus();
    void anEnqueueOfNothingShowsTheWindow();
};

void TestLaunchHandler::filesReplaceTheListAndPlay() {
    Fixture f;
    QVERIFY(f.ok);
    QVERIFY(f.player->setQueue({QUrl::fromLocalFile(f.file("c.wav"))}, 0));
    f.handler->handle(request({f.file("a.wav"), f.file("b.wav")}, f.dir.path()));
    QCOMPARE(f.queue(), (QStringList{f.file("a.wav"), f.file("b.wav")}));
    QCOMPARE(f.player->state(), PlayerController::Playing);
    QCOMPARE(f.player->source(), f.file("a.wav"));
}

void TestLaunchHandler::relativePathsAreTakenFromTheLaunchDirectory() {
    Fixture f;
    QVERIFY(f.ok);
    f.handler->handle(request({QStringLiteral("album/b.wav")}, f.dir.path()));
    QCOMPARE(f.queue(), (QStringList{f.file("b.wav")}));
}

void TestLaunchHandler::aFolderIsExpanded() {
    Fixture f;
    QVERIFY(f.ok);
    f.handler->handle(request({QStringLiteral("album")}, f.dir.path()));
    QCOMPARE(f.queue(), (QStringList{f.file("a.wav"), f.file("b.wav"), f.file("c.wav")}));
}

void TestLaunchHandler::enqueueAddsToTheListAndStartsAnIdlePlayer() {
    Fixture f;
    QVERIFY(f.ok);
    f.handler->handle(request({f.file("a.wav")}, f.dir.path(), true));
    QCOMPARE(f.queue(), (QStringList{f.file("a.wav")}));
    QCOMPARE(f.player->state(), PlayerController::Playing); // nothing was playing: it begins
    f.handler->handle(request({f.file("b.wav")}, f.dir.path(), true));
    QCOMPARE(f.queue(), (QStringList{f.file("a.wav"), f.file("b.wav")}));
}

void TestLaunchHandler::enqueueLeavesWhatPlaysAlone() {
    Fixture f;
    QVERIFY(f.ok);
    f.handler->handle(request({f.file("a.wav")}, f.dir.path()));
    f.player->pause();
    f.handler->handle(request({f.file("b.wav"), f.file("c.wav")}, f.dir.path(), true));
    QCOMPARE(f.queue(), (QStringList{f.file("a.wav"), f.file("b.wav"), f.file("c.wav")}));
    QCOMPARE(f.player->source(), f.file("a.wav"));
    QCOMPARE(f.player->state(), PlayerController::Paused); // not restarted, not changed
}

void TestLaunchHandler::aBareLaunchOnlyShowsTheWindow() {
    Fixture f;
    QVERIFY(f.ok);
    f.handler->handle(request({f.file("a.wav")}, f.dir.path()));
    QSignalSpy show(f.handler.get(), &LaunchHandler::showRequested);
    f.handler->handle(request({}, f.dir.path()));
    QCOMPARE(show.count(), 1);
    QCOMPARE(f.queue(), (QStringList{f.file("a.wav")})); // the list is not touched
    QCOMPARE(f.player->state(), PlayerController::Playing);
}

void TestLaunchHandler::aLaunchWithNothingOpenableLeavesTheListAlone() {
    Fixture f;
    QVERIFY(f.ok);
    f.handler->handle(request({f.file("a.wav")}, f.dir.path()));
    QSignalSpy show(f.handler.get(), &LaunchHandler::showRequested);
    // An address the player cannot open (no local file behind it).
    f.handler->handle(request({QStringLiteral("https://example.org/x.mp3")}, f.dir.path()));
    QCOMPARE(f.queue(), (QStringList{f.file("a.wav")}));
    QCOMPARE(f.player->source(), f.file("a.wav"));
    QCOMPARE(show.count(), 1);
}

void TestLaunchHandler::aReplacingLaunchShowsTheWindow() {
    Fixture f;
    QVERIFY(f.ok);
    QSignalSpy show(f.handler.get(), &LaunchHandler::showRequested);
    f.handler->handle(request({f.file("a.wav")}, f.dir.path()));
    QCOMPARE(show.count(), 1);
}

void TestLaunchHandler::anEnqueueOfFilesDoesNotStealTheFocus() {
    Fixture f;
    QVERIFY(f.ok);
    QSignalSpy show(f.handler.get(), &LaunchHandler::showRequested);
    f.handler->handle(request({f.file("a.wav")}, f.dir.path(), true));
    QCOMPARE(show.count(), 0);
}

void TestLaunchHandler::anEnqueueOfNothingShowsTheWindow() {
    Fixture f;
    QVERIFY(f.ok);
    QSignalSpy show(f.handler.get(), &LaunchHandler::showRequested);
    f.handler->handle(request({}, f.dir.path(), true));
    QCOMPARE(show.count(), 1);
}

QTEST_MAIN(TestLaunchHandler)
#include "test_launchhandler.moc"

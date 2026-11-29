// The lyrics as the Lyrics module sees them (phase 9.2): found for the loaded track once a view is
// looking, the line being sung following the player, a click on a line seeking, stale answers
// dropped. The player is the real one, on the null audio backend, with the fixtures of tests/data.

#include "audio/AudioEngine.h"
#include "ui/LyricsController.h"
#include "ui/PlayerController.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QUrl>
#include <QtTest>

using pulse::ui::LyricsController;
using pulse::ui::LyricsModel;
using pulse::ui::PlayerController;

namespace {

QString fixture(const char* name) {
    return QString::fromUtf8(PULSE_SOURCE_DIR) + "/tests/data/" + name;
}

bool writeFile(const QString& path, const QByteArray& bytes) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

const QByteArray kLrc = "[00:01.00]One\n[00:03.00]Two\n[00:05.00]Three\n";

struct Fixture {
    Fixture() {
        pulse::audio::EngineOptions options;
        options.useNullBackend = true;
        player = std::make_unique<PlayerController>(
            std::make_unique<pulse::audio::AudioEngine>(options));
    }
    /// A copy of a fixture in the temporary folder (so that files can sit next to it).
    QString track(const QString& name) {
        const QString target = dir.filePath(name);
        QFile::remove(target);
        return QFile::copy(fixture("sine.flac"), target) ? target : QString();
    }
    bool open(const QString& path) { return player->open(QUrl::fromLocalFile(path)); }

    QTemporaryDir dir;
    std::unique_ptr<PlayerController> player;
};

QStringList column(const LyricsModel* model, int role) {
    QStringList out;
    for (int row = 0; row < model->rowCount(); ++row) {
        out << model->data(model->index(row, 0), role).toString();
    }
    return out;
}

} // namespace

class TestLyricsController : public QObject {
    Q_OBJECT

private slots:
    void nothingLoadedNothingFound();
    void nothingIsReadWhileNoViewLooks();
    void lyricsComeWithTheLoadedTrack();
    void theModelListsTheLines();
    void plainLyricsHaveNoActiveLine();
    void theActiveLineFollowsThePlayer();
    void seekToLineSeeksSyncedLyricsOnly();
    void changingTrackReplacesTheLyrics();
    void aStaleAnswerIsDropped();
    void reloadReadsTheFilesAgain();
    void theSameFileAgainKeepsTheLyrics();
    void hidingTheViewKeepsWhatWasFound();
    void destroyedWhileLooking();
};

void TestLyricsController::nothingLoadedNothingFound() {
    Fixture f;
    LyricsController lyrics(*f.player);
    lyrics.setEnabled(true);
    QVERIFY(!lyrics.found());
    QVERIFY(!lyrics.loading());
    QVERIFY(!lyrics.synced());
    QCOMPARE(lyrics.activeLine(), -1);
    QCOMPARE(lyrics.count(), 0);
    QCOMPARE(lyrics.source(), QString());
    lyrics.seekToLine(0); // nothing to seek to: no crash
}

void TestLyricsController::nothingIsReadWhileNoViewLooks() {
    Fixture f;
    const QString track = f.track("a.flac");
    QVERIFY(writeFile(f.dir.filePath("a.lrc"), kLrc));
    LyricsController lyrics(*f.player);
    QVERIFY(f.open(track));
    QVERIFY(!lyrics.enabled());
    QVERIFY(!lyrics.loading());
    QVERIFY(!lyrics.found());
    QTest::qWait(100);
    QVERIFY(!lyrics.found());

    // A view appears: what is loaded is looked up.
    QSignalSpy changed(&lyrics, &LyricsController::lyricsChanged);
    lyrics.setEnabled(true);
    QVERIFY(lyrics.loading());
    QTRY_VERIFY(lyrics.found());
    QVERIFY(!lyrics.loading());
    QVERIFY(changed.count() >= 2);
}

void TestLyricsController::lyricsComeWithTheLoadedTrack() {
    Fixture f;
    const QString track = f.track("a.flac");
    QVERIFY(writeFile(f.dir.filePath("a.lrc"), kLrc));
    LyricsController lyrics(*f.player);
    lyrics.setEnabled(true);
    QVERIFY(f.open(track));
    QTRY_VERIFY(lyrics.found());
    QVERIFY(lyrics.synced());
    QCOMPARE(lyrics.source(), QStringLiteral("lrc"));
    QCOMPARE(lyrics.count(), 3);
}

void TestLyricsController::theModelListsTheLines() {
    Fixture f;
    const QString track = f.track("a.flac");
    QVERIFY(writeFile(f.dir.filePath("a.lrc"), kLrc));
    LyricsController lyrics(*f.player);
    lyrics.setEnabled(true);
    QVERIFY(f.open(track));
    QTRY_VERIFY(lyrics.found());
    auto* model = qobject_cast<LyricsModel*>(lyrics.model());
    QVERIFY(model);
    QCOMPARE(model->rowCount(), 3);
    QCOMPARE(column(model, LyricsModel::TextRole), (QStringList{"One", "Two", "Three"}));
    QCOMPARE(column(model, LyricsModel::TimeRole), (QStringList{"1000", "3000", "5000"}));
    QCOMPARE(model->roleNames().value(LyricsModel::TextRole), QByteArray("text"));
    QCOMPARE(model->roleNames().value(LyricsModel::TimeRole), QByteArray("timeMs"));
    QVERIFY(!model->data(model->index(9, 0), LyricsModel::TextRole).isValid());
}

void TestLyricsController::plainLyricsHaveNoActiveLine() {
    Fixture f;
    const QString track = f.track("a.flac");
    QVERIFY(writeFile(f.dir.filePath("a.txt"), "first\nsecond"));
    LyricsController lyrics(*f.player);
    lyrics.setEnabled(true);
    QVERIFY(f.open(track));
    QTRY_VERIFY(lyrics.found());
    QVERIFY(!lyrics.synced());
    QCOMPARE(lyrics.source(), QStringLiteral("txt"));
    QCOMPARE(lyrics.count(), 2);
    f.player->seek(0.5);
    QCOMPARE(lyrics.activeLine(), -1);
    const double before = f.player->position();
    lyrics.seekToLine(1); // plain lyrics have no time: nothing happens
    QCOMPARE(f.player->position(), before);
}

void TestLyricsController::theActiveLineFollowsThePlayer() {
    Fixture f;
    const QString track = f.track("a.flac"); // the fixture lasts one second
    QVERIFY(writeFile(f.dir.filePath("a.lrc"), "[00:00.20]One\n[00:00.50]Two\n[00:00.80]Three\n"));
    LyricsController lyrics(*f.player);
    lyrics.setEnabled(true);
    QVERIFY(f.open(track));
    QTRY_VERIFY(lyrics.found());
    QSignalSpy spy(&lyrics, &LyricsController::activeLineChanged);

    QCOMPARE(lyrics.activeLine(), -1); // before the first line
    f.player->seek(0.1);
    QCOMPARE(lyrics.activeLine(), -1);
    f.player->seek(0.3);
    QCOMPARE(lyrics.activeLine(), 0);
    f.player->seek(0.5);
    QCOMPARE(lyrics.activeLine(), 1);
    f.player->seek(0.9);
    QCOMPARE(lyrics.activeLine(), 2);
    f.player->seek(0.05);
    QCOMPARE(lyrics.activeLine(), -1);
    QVERIFY(spy.count() >= 4);
}

void TestLyricsController::seekToLineSeeksSyncedLyricsOnly() {
    Fixture f;
    const QString track = f.track("a.flac");
    QVERIFY(writeFile(f.dir.filePath("a.lrc"), "[00:00.30]One\n[00:00.60]Two\n"));
    LyricsController lyrics(*f.player);
    lyrics.setEnabled(true);
    QVERIFY(f.open(track));
    QTRY_VERIFY(lyrics.found());
    lyrics.seekToLine(1);
    QCOMPARE(f.player->position(), 0.6);
    QCOMPARE(lyrics.activeLine(), 1); // the click lands on the line, not just before it
    lyrics.seekToLine(0);
    QCOMPARE(lyrics.activeLine(), 0);
    lyrics.seekToLine(7); // out of range
    lyrics.seekToLine(-1);
    QCOMPARE(lyrics.activeLine(), 0);
}

void TestLyricsController::changingTrackReplacesTheLyrics() {
    Fixture f;
    const QString a = f.track("a.flac");
    const QString b = f.track("b.flac");
    const QString c = f.track("c.flac");
    QVERIFY(writeFile(f.dir.filePath("a.lrc"), kLrc));
    QVERIFY(writeFile(f.dir.filePath("b.txt"), "plain\nlyrics"));
    LyricsController lyrics(*f.player);
    lyrics.setEnabled(true);

    QVERIFY(f.open(a));
    QTRY_VERIFY(lyrics.found() && lyrics.synced());
    QVERIFY(f.open(b));
    QTRY_VERIFY(lyrics.found() && !lyrics.synced());
    QCOMPARE(lyrics.source(), QStringLiteral("txt"));
    QVERIFY(f.open(c)); // none: the previous track's lyrics must not stay
    QTRY_VERIFY(!lyrics.loading());
    QVERIFY(!lyrics.found());
    QCOMPARE(lyrics.count(), 0);
    QCOMPARE(lyrics.model()->rowCount(), 0);
}

void TestLyricsController::aStaleAnswerIsDropped() {
    Fixture f;
    const QString a = f.track("a.flac");
    const QString b = f.track("b.flac");
    QVERIFY(writeFile(f.dir.filePath("a.lrc"), kLrc));
    LyricsController lyrics(*f.player);
    lyrics.setEnabled(true);
    // A starts being looked up, B is loaded before the answer: only B's (none) is kept, whoever
    // answers first.
    for (int i = 0; i < 20; ++i) {
        QVERIFY(f.open(a));
        QVERIFY(f.open(b));
        QTest::qWait(30);
        QVERIFY(!lyrics.found());
        QTRY_VERIFY(!lyrics.loading());
    }
}

void TestLyricsController::reloadReadsTheFilesAgain() {
    Fixture f;
    const QString a = f.track("a.flac");
    LyricsController lyrics(*f.player);
    lyrics.setEnabled(true);
    QVERIFY(f.open(a));
    QTRY_VERIFY(!lyrics.loading());
    QVERIFY(!lyrics.found());
    QVERIFY(writeFile(f.dir.filePath("a.lrc"), kLrc));
    lyrics.reload();
    QTRY_VERIFY(lyrics.found());
}

void TestLyricsController::theSameFileAgainKeepsTheLyrics() {
    Fixture f;
    const QString a = f.track("a.flac");
    QVERIFY(writeFile(f.dir.filePath("a.lrc"), kLrc));
    LyricsController lyrics(*f.player);
    lyrics.setEnabled(true);
    QVERIFY(f.open(a));
    QTRY_VERIFY(lyrics.found());
    QSignalSpy changed(&lyrics, &LyricsController::lyricsChanged);
    QVERIFY(f.open(a)); // the same file loaded again: same lyrics, no flicker
    QTest::qWait(50);
    QVERIFY(lyrics.found());
    QCOMPARE(changed.count(), 0);
}

void TestLyricsController::hidingTheViewKeepsWhatWasFound() {
    Fixture f;
    const QString a = f.track("a.flac");
    const QString b = f.track("b.flac");
    QVERIFY(writeFile(f.dir.filePath("a.lrc"), kLrc));
    LyricsController lyrics(*f.player);
    lyrics.setEnabled(true);
    QVERIFY(f.open(a));
    QTRY_VERIFY(lyrics.found());
    lyrics.setEnabled(false);
    QVERIFY(lyrics.found()); // the same track, still there when the module comes back
    QVERIFY(
        f.open(b)); // another track while hidden: its lyrics are not read, the old ones are gone
    QVERIFY(!lyrics.found());
    QVERIFY(!lyrics.loading());
    lyrics.setEnabled(true);
    QTRY_VERIFY(!lyrics.loading());
    QVERIFY(!lyrics.found());
}

void TestLyricsController::destroyedWhileLooking() {
    Fixture f;
    const QString a = f.track("a.flac");
    QVERIFY(writeFile(f.dir.filePath("a.lrc"), kLrc));
    for (int i = 0; i < 20; ++i) {
        LyricsController lyrics(*f.player);
        lyrics.setEnabled(true);
        QVERIFY(f.open(a));
        // gone with the answer still on its way
    }
    QTest::qWait(50);
}

QTEST_MAIN(TestLyricsController)
#include "test_lyricscontroller.moc"

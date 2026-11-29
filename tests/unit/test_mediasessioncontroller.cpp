// The player in the desktop's media controls (phase 10.2): what `MediaSessionController` tells the
// session about the loaded track, its state and its cover, and what it does when the session asks
// for something. The session is a fake that records; the player is the real one on the null audio
// backend. No bus is involved (see test_mprisservice for the D-Bus side).

#include "WavFile.h"
#include "audio/AudioEngine.h"
#include "cover/CoverStore.h"
#include "online/OnlineCache.h"
#include "platform/MediaSession.h"
#include "ui/MediaSessionController.h"
#include "ui/OnlineTrack.h"
#include "ui/PlayerController.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QUrl>
#include <QtTest>

#include <fileref.h>
#include <tag.h>
#include <tstring.h>

using pulse::platform::MediaPlayback;
using pulse::platform::MediaRepeat;
using pulse::platform::MediaSession;
using pulse::platform::MediaSessionState;
using pulse::ui::MediaSessionController;
using pulse::ui::PlayerController;

namespace {

QString fixture(const char* name) {
    return QString::fromUtf8(PULSE_SOURCE_DIR) + "/tests/data/" + name;
}

class FakeSession : public MediaSession {
    Q_OBJECT
public:
    bool active() const override { return true; }
    void setState(const MediaSessionState& state) override {
        last = state;
        ++stateCalls;
    }
    void setPosition(qint64 us) override { position = us; }
    void announceSeek(qint64 us) override { seeks.append(us); }

    MediaSessionState last;
    int stateCalls = 0;
    qint64 position = 0;
    QList<qint64> seeks;
};

QByteArray pngBytes(QColor color = Qt::red) {
    QImage image(64, 64, QImage::Format_RGB32);
    image.fill(color);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return bytes;
}

struct Fixture {
    Fixture() : store(dir.filePath("covers")), cache(dir.filePath("online")) {
        pulse::audio::EngineOptions options;
        options.useNullBackend = true;
        player = std::make_unique<PlayerController>(
            std::make_unique<pulse::audio::AudioEngine>(options));
        controller = std::make_unique<MediaSessionController>(*player, session, store);
        controller->setOnlineCache(&cache);
    }
    ~Fixture() {
        controller.reset(); // before the player, the session and the stores it uses
    }

    /// A 5 s file with tags (empty: left out), in its own folder (so that a `cover.png` next to it
    /// is its own).
    QString track(const QString& name, const QString& title, const QString& artist = {},
                  const QString& album = {}, int number = 0) {
        QDir().mkpath(dir.filePath(name));
        const QString path = dir.filePath(name + "/track.flac");
        if (!QFile::exists(path) && !QFile::copy(fixture("sine.flac"), path)) {
            return {};
        }
        QFile(path).setPermissions(QFile::ReadOwner | QFile::WriteOwner);
        TagLib::FileRef file(path.toLocal8Bit().constData());
        if (file.isNull() || file.tag() == nullptr) {
            return {};
        }
        const auto text = [](const QString& s) {
            return TagLib::String(s.toStdString(), TagLib::String::UTF8);
        };
        file.tag()->setTitle(text(title));
        file.tag()->setArtist(text(artist));
        file.tag()->setAlbum(text(album));
        file.tag()->setTrack(static_cast<unsigned>(number));
        return file.save() ? path : QString();
    }
    QString wav(const QString& name, double seconds = 5.0) {
        const QString path = dir.filePath(name);
        return pulse::test::writeWav(path, seconds, [](double) { return 0.0; }) ? path : QString();
    }
    bool open(const QString& path) { return player->open(QUrl::fromLocalFile(path)); }
    /// Lets the controller publish (it does so once per turn of the event loop).
    void settle(int ms = 60) { QTest::qWait(ms); }

    QTemporaryDir dir;
    FakeSession session;
    pulse::cover::CoverStore store;
    pulse::online::OnlineCache cache;
    std::unique_ptr<PlayerController> player;
    std::unique_ptr<MediaSessionController> controller;
};

} // namespace

class TestMediaSessionController : public QObject {
    Q_OBJECT

private slots:
    void startsWithNothingToPlay();
    void aLoadedTrackIsDescribedWithItsTags();
    void anUntaggedTrackIsShownByItsFileName();
    void theStateFollowsThePlayer();
    void whatCanBeDoneFollowsTheQueue();
    void aTrackChangeIsPublishedOnceAndGetsANewId();
    void theSameTrackKeepsItsId();
    void thePositionIsPushedAndASeekIsAnnounced();
    void theOwnCoverComesAMomentAfterTheTrack();
    void aFolderCoverIsUsed();
    void anOnlineCoverAlreadyKeptIsOfferedOnlyWhenAllowed();
    void aCoverOfAnotherTrackIsNeverShown();
    void playPauseStopNextPreviousAreTheDesktopsToo();
    void aSeekMovesFromWhereTheTrackIs();
    void aSeekPastTheEndGoesToTheNextTrack();
    void aSeekBeforeTheStartGoesToTheStart();
    void aPositionIsOnlyAcceptedForTheLoadedTrack();
    void volumeShuffleAndRepeatAreTheDesktopsToo();
    void openingAFileReplacesTheQueueAndPlays();
    void openingWhatIsNotAnAudioFileDoesNothing();
    void requestsWithNothingLoadedAreHarmless();
};

void TestMediaSessionController::startsWithNothingToPlay() {
    Fixture f;
    f.settle();
    QVERIFY(!f.session.last.hasTrack);
    QCOMPARE(f.session.last.playback, MediaPlayback::Stopped);
    QVERIFY(!f.session.last.canPlay);
    QVERIFY(!f.session.last.canPause);
    QVERIFY(!f.session.last.canGoNext);
    QVERIFY(!f.session.last.canGoPrevious);
    QVERIFY(!f.session.last.canSeek);
}

void TestMediaSessionController::aLoadedTrackIsDescribedWithItsTags() {
    Fixture f;
    const QString path = f.track("a", "Bohemian Rhapsody", "Queen", "A Night at the Opera", 11);
    QVERIFY(!path.isEmpty());
    QVERIFY(f.open(path));
    f.settle();
    const MediaSessionState& s = f.session.last;
    QVERIFY(s.hasTrack);
    QCOMPARE(s.track.title, QStringLiteral("Bohemian Rhapsody"));
    QCOMPARE(s.track.artists, QStringList{QStringLiteral("Queen")});
    QCOMPARE(s.track.album, QStringLiteral("A Night at the Opera"));
    QCOMPARE(s.track.trackNumber, 11);
    QCOMPARE(s.track.url, QUrl::fromLocalFile(path));
    QVERIFY(s.track.lengthUs > 900'000 && s.track.lengthUs < 1'100'000); // the 1 s fixture
    QVERIFY(s.canPlay && s.canPause && s.canSeek);
    QVERIFY(!s.track.id.isEmpty());
    QCOMPARE(f.controller->state(), s);
}

void TestMediaSessionController::anUntaggedTrackIsShownByItsFileName() {
    Fixture f;
    QVERIFY(f.open(f.wav("lonely song.wav")));
    f.settle();
    QCOMPARE(f.session.last.track.title, QStringLiteral("lonely song"));
    QVERIFY(f.session.last.track.artists.isEmpty()); // no empty artist
    QVERIFY(f.session.last.track.album.isEmpty());
}

void TestMediaSessionController::theStateFollowsThePlayer() {
    Fixture f;
    QVERIFY(f.open(f.wav("a.wav")));
    f.settle();
    QCOMPARE(f.session.last.playback, MediaPlayback::Stopped);
    f.player->play();
    f.settle();
    QCOMPARE(f.session.last.playback, MediaPlayback::Playing);
    f.player->pause();
    f.settle();
    QCOMPARE(f.session.last.playback, MediaPlayback::Paused);
    f.player->stop();
    f.settle();
    QCOMPARE(f.session.last.playback, MediaPlayback::Stopped);
}

void TestMediaSessionController::whatCanBeDoneFollowsTheQueue() {
    Fixture f;
    const QString a = f.wav("a.wav");
    const QString b = f.wav("b.wav");
    // A list restored from the last run: nothing loaded, but it can be played.
    f.player->restoreTracks({a, b});
    f.settle();
    QVERIFY(!f.session.last.hasTrack);
    QVERIFY(f.session.last.canPlay);
    QVERIFY(!f.session.last.canGoPrevious);
    QVERIFY(f.player->setQueue({QUrl::fromLocalFile(a), QUrl::fromLocalFile(b)}, 0));
    f.settle();
    QVERIFY(f.session.last.canGoNext);
    QVERIFY(f.session.last.canGoPrevious);
    QVERIFY(f.player->setQueue({QUrl::fromLocalFile(a), QUrl::fromLocalFile(b)}, 1));
    f.settle();
    QVERIFY(!f.session.last.canGoNext); // the last one, repeat off
    f.player->setRepeat(PlayerController::RepeatAll);
    f.settle();
    QVERIFY(f.session.last.canGoNext);
    QCOMPARE(f.session.last.repeat, MediaRepeat::All);
}

void TestMediaSessionController::aTrackChangeIsPublishedOnceAndGetsANewId() {
    Fixture f;
    const QString a = f.wav("a.wav");
    const QString b = f.wav("b.wav");
    QVERIFY(f.player->setQueue({QUrl::fromLocalFile(a), QUrl::fromLocalFile(b)}, 0));
    f.settle();
    const QString first = f.session.last.track.id;
    const int calls = f.session.stateCalls;
    f.player->next(); // touches the media, the queue and the state
    f.settle();
    QCOMPARE(f.session.stateCalls, calls + 1);
    QVERIFY(f.session.last.track.id != first);
    QCOMPARE(f.session.last.track.url, QUrl::fromLocalFile(b));
}

void TestMediaSessionController::theSameTrackKeepsItsId() {
    Fixture f;
    QVERIFY(f.open(f.wav("a.wav")));
    f.settle();
    const QString id = f.session.last.track.id;
    f.player->play();
    f.player->seek(1.0);
    f.player->pause();
    f.settle();
    QCOMPARE(f.session.last.track.id, id);
}

void TestMediaSessionController::thePositionIsPushedAndASeekIsAnnounced() {
    Fixture f;
    QVERIFY(f.open(f.wav("a.wav")));
    f.settle();
    QCOMPARE(f.session.position, 0);
    f.player->seek(2.0);
    f.settle();
    QCOMPARE(f.session.seeks.size(), 1);
    QCOMPARE(f.session.seeks.first(), 2'000'000);
    QVERIFY(qAbs(f.session.position - 2'000'000) < 50'000);
    // The track playing on is not a seek.
    f.player->play();
    QTest::qWait(300);
    QCOMPARE(f.session.seeks.size(), 1);
    QVERIFY(f.session.position > 2'100'000);
}

void TestMediaSessionController::theOwnCoverComesAMomentAfterTheTrack() {
    Fixture f;
    const QString path = f.track("a", "Song", "Artist", "Album");
    QFile cover(f.dir.filePath("a/cover.png"));
    QVERIFY(cover.open(QIODevice::WriteOnly));
    cover.write(pngBytes());
    cover.close();
    QVERIFY(f.open(path));
    f.settle();
    QVERIFY(f.session.last.hasTrack);                     // the track is shown…
    QTRY_VERIFY(!f.session.last.track.artFile.isEmpty()); // … its cover comes when found
    const QString art = f.session.last.track.artFile;
    QVERIFY(QFileInfo::exists(art));
    QCOMPARE(art, f.store.thumbnailFile(path));
}

void TestMediaSessionController::aFolderCoverIsUsed() {
    Fixture f;
    const QString path = f.track("b", "Song");
    QFile cover(f.dir.filePath("b/folder.png"));
    QVERIFY(cover.open(QIODevice::WriteOnly));
    cover.write(pngBytes(Qt::blue));
    cover.close();
    QVERIFY(f.open(path));
    QTRY_VERIFY(!f.session.last.track.artFile.isEmpty());
    // A track without any picture has none.
    QVERIFY(f.open(f.wav("c.wav")));
    QTRY_VERIFY(f.session.last.track.artFile.isEmpty());
}

void TestMediaSessionController::anOnlineCoverAlreadyKeptIsOfferedOnlyWhenAllowed() {
    Fixture f;
    const QString path = f.track("c", "Bohemian Rhapsody", "Queen", "A Night at the Opera");
    QVERIFY(f.open(path));
    // What the Album Art module fetched earlier: a thumbnail in the store, noted in the cache.
    const QString thumb = f.store.addPicture(pngBytes(Qt::green));
    QVERIFY(!thumb.isEmpty());
    f.cache.storeCover(pulse::ui::onlineQueryOf(*f.player), thumb);

    f.settle(300);
    QVERIFY(f.session.last.track.artFile.isEmpty()); // online covers are off: the cache is not read
    f.controller->setOnlineEnabled(true);
    QTRY_COMPARE(f.session.last.track.artFile, f.store.pathOfThumbnail(thumb));
    f.controller->setOnlineEnabled(false);
    QTRY_VERIFY(f.session.last.track.artFile.isEmpty());
}

void TestMediaSessionController::aCoverOfAnotherTrackIsNeverShown() {
    Fixture f;
    const QString withCover = f.track("d", "One");
    QFile cover(f.dir.filePath("d/cover.png"));
    QVERIFY(cover.open(QIODevice::WriteOnly));
    cover.write(pngBytes());
    cover.close();
    const QString without = f.wav("plain.wav");
    QVERIFY(f.player->setQueue({QUrl::fromLocalFile(withCover), QUrl::fromLocalFile(without)}, 0));
    f.player->next(); // straight away: the first answer may still be on its way
    f.settle(400);    // (both lookups have been answered by now)
    QCOMPARE(f.session.last.track.url, QUrl::fromLocalFile(without));
    QVERIFY(f.session.last.track.artFile.isEmpty());
}

void TestMediaSessionController::playPauseStopNextPreviousAreTheDesktopsToo() {
    Fixture f;
    const QString a = f.wav("a.wav");
    const QString b = f.wav("b.wav");
    QVERIFY(f.player->setQueue({QUrl::fromLocalFile(a), QUrl::fromLocalFile(b)}, 0));
    emit f.session.playRequested();
    QCOMPARE(f.player->state(), PlayerController::Playing);
    emit f.session.pauseRequested();
    QCOMPARE(f.player->state(), PlayerController::Paused);
    emit f.session.playPauseRequested();
    QCOMPARE(f.player->state(), PlayerController::Playing);
    emit f.session.nextRequested();
    QCOMPARE(f.player->source(), b);
    QCOMPARE(f.player->state(), PlayerController::Playing);
    emit f.session.previousRequested(); // (near the start of the track: goes back a track)
    QCOMPARE(f.player->source(), a);
    emit f.session.stopRequested();
    QCOMPARE(f.player->state(), PlayerController::Stopped);
}

void TestMediaSessionController::aSeekMovesFromWhereTheTrackIs() {
    Fixture f;
    QVERIFY(f.open(f.wav("a.wav")));
    f.player->seek(2.0);
    emit f.session.seekRequested(1'500'000);
    QVERIFY(qAbs(f.player->position() - 3.5) < 0.05);
    emit f.session.seekRequested(-1'000'000);
    QVERIFY(qAbs(f.player->position() - 2.5) < 0.05);
}

void TestMediaSessionController::aSeekPastTheEndGoesToTheNextTrack() {
    Fixture f;
    const QString a = f.wav("a.wav");
    const QString b = f.wav("b.wav");
    QVERIFY(f.player->setQueue({QUrl::fromLocalFile(a), QUrl::fromLocalFile(b)}, 0));
    f.player->seek(4.0);
    emit f.session.seekRequested(2'000'000);
    QCOMPARE(f.player->source(), b);
}

void TestMediaSessionController::aSeekBeforeTheStartGoesToTheStart() {
    Fixture f;
    QVERIFY(f.open(f.wav("a.wav")));
    f.player->seek(1.0);
    emit f.session.seekRequested(-9'000'000);
    QVERIFY(f.player->position() < 0.05);
}

void TestMediaSessionController::aPositionIsOnlyAcceptedForTheLoadedTrack() {
    Fixture f;
    const QString a = f.wav("a.wav");
    const QString b = f.wav("b.wav");
    QVERIFY(f.player->setQueue({QUrl::fromLocalFile(a), QUrl::fromLocalFile(b)}, 0));
    f.settle();
    const QString id = f.session.last.track.id;
    emit f.session.positionRequested(id, 3'000'000);
    QVERIFY(qAbs(f.player->position() - 3.0) < 0.05);
    emit f.session.positionRequested(QStringLiteral("9999"), 1'000'000); // not the loaded track
    QVERIFY(qAbs(f.player->position() - 3.0) < 0.05);
    emit f.session.positionRequested(id, 99'000'000); // past the end: ignored
    QVERIFY(qAbs(f.player->position() - 3.0) < 0.05);
    emit f.session.positionRequested(id, -1); // before the start: ignored
    QVERIFY(qAbs(f.player->position() - 3.0) < 0.05);
    // A track that was left is no longer the loaded one.
    f.player->next();
    f.settle();
    emit f.session.positionRequested(id, 1'000'000);
    QVERIFY(f.player->position() < 0.5);
}

void TestMediaSessionController::volumeShuffleAndRepeatAreTheDesktopsToo() {
    Fixture f;
    emit f.session.volumeRequested(0.4);
    QCOMPARE(f.player->volume(), 0.4);
    emit f.session.volumeRequested(7.0);
    QCOMPARE(f.player->volume(), 1.0);
    emit f.session.volumeRequested(-1.0);
    QCOMPARE(f.player->volume(), 0.0);
    emit f.session.shuffleRequested(true);
    QVERIFY(f.player->shuffle());
    emit f.session.repeatRequested(MediaRepeat::Track);
    QCOMPARE(f.player->repeat(), PlayerController::RepeatOne);
    emit f.session.repeatRequested(MediaRepeat::All);
    QCOMPARE(f.player->repeat(), PlayerController::RepeatAll);
    emit f.session.repeatRequested(MediaRepeat::Off);
    QCOMPARE(f.player->repeat(), PlayerController::RepeatOff);
    f.settle();
    QCOMPARE(f.session.last.volume, 0.0);
    QVERIFY(f.session.last.shuffle);
    QCOMPARE(f.session.last.repeat, MediaRepeat::Off);
}

void TestMediaSessionController::openingAFileReplacesTheQueueAndPlays() {
    Fixture f;
    const QString a = f.wav("a.wav");
    const QString b = f.wav("b.wav");
    QVERIFY(f.player->setQueue({QUrl::fromLocalFile(a)}, 0));
    emit f.session.openRequested(QUrl::fromLocalFile(b));
    QCOMPARE(f.player->source(), b);
    QCOMPARE(f.player->state(), PlayerController::Playing);
    QCOMPARE(f.player->queueLength(), 1);
}

void TestMediaSessionController::openingWhatIsNotAnAudioFileDoesNothing() {
    Fixture f;
    const QString a = f.wav("a.wav");
    QVERIFY(f.player->setQueue({QUrl::fromLocalFile(a)}, 0));
    QFile text(f.dir.filePath("notes.txt"));
    QVERIFY(text.open(QIODevice::WriteOnly));
    text.write("not music");
    text.close();
    QVERIFY(QDir().mkpath(f.dir.filePath("folder")));
    for (const QUrl& url : {QUrl::fromLocalFile(f.dir.filePath("notes.txt")),
                            QUrl::fromLocalFile(f.dir.filePath("folder")),
                            QUrl::fromLocalFile(f.dir.filePath("missing.mp3")),
                            QUrl(QStringLiteral("https://example.org/a.mp3"))}) {
        emit f.session.openRequested(url);
    }
    QCOMPARE(f.player->source(), a);
    QCOMPARE(f.player->queueLength(), 1);
    QCOMPARE(f.player->state(), PlayerController::Stopped);
}

void TestMediaSessionController::requestsWithNothingLoadedAreHarmless() {
    Fixture f;
    emit f.session.seekRequested(5'000'000);
    emit f.session.positionRequested(QStringLiteral("1"), 1'000'000);
    emit f.session.pauseRequested();
    emit f.session.stopRequested();
    emit f.session.nextRequested();
    emit f.session.previousRequested();
    emit f.session.playRequested(); // nothing to play either
    f.settle();
    QVERIFY(!f.player->hasMedia());
    QCOMPARE(f.player->state(), PlayerController::Stopped);
    QVERIFY(!f.session.last.hasTrack);
}

QTEST_MAIN(TestMediaSessionController)
#include "test_mediasessioncontroller.moc"

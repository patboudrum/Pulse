// When the desktop is told about a new track (phase 10.4). The notifier reads the states the media
// session gets; here they are made by hand.
#include "ui/TrackNotifier.h"

#include <QSignalSpy>
#include <QtTest>

using pulse::platform::MediaPlayback;
using pulse::platform::MediaSessionState;
using pulse::ui::TrackNotifier;

namespace {

MediaSessionState playing(const QString& id,
                          const QString& title = QStringLiteral("Bohemian Rhapsody"),
                          MediaPlayback playback = MediaPlayback::Playing) {
    MediaSessionState s;
    s.hasTrack = true;
    s.track.id = id;
    s.track.title = title;
    s.track.artists = {QStringLiteral("Queen")};
    s.track.album = QStringLiteral("A Night at the Opera");
    s.playback = playback;
    return s;
}

struct Fixture {
    Fixture() : spy(&notifier, &TrackNotifier::notificationRequested) {
        notifier.setDelayMs(20);
        notifier.setEnabled(true);
    }
    void settle() { QTest::qWait(80); }
    TrackNotifier notifier{nullptr};
    QSignalSpy spy;
};

} // namespace

class TestTrackNotifier : public QObject {
    Q_OBJECT

private slots:
    void aNewPlayingTrackIsAnnounced();
    void theTextIsTheTitleAndTheArtistAndAlbum();
    void nothingIsSaidUnlessTurnedOn();
    void nothingIsSaidWhileTheWindowIsInFront();
    void aPauseAResumeAndASeekAreNotNews();
    void theCoverThatComesLaterGoesWithIt();
    void aTrackThatIsNotPlayingIsNotAnnounced();
    void startingToPlayALoadedTrackIsAnnouncedOnce();
    void onlyTheLastOfQuickChangesIsAnnounced();
    void aTrackThatPausesBeforeItsTurnIsDropped();
    void turningTheSettingOnMidTrackSaysNothingAboutIt();
    void theSameFileAgainAfterStoppingIsAnnounced();
    void aTrackWithoutArtistOrAlbumHasNoBody();
};

void TestTrackNotifier::aNewPlayingTrackIsAnnounced() {
    Fixture f;
    f.notifier.onState(playing(QStringLiteral("1")));
    QCOMPARE(f.spy.count(), 0); // a moment is left for the cover
    QTRY_COMPARE(f.spy.count(), 1);
    f.notifier.onState(playing(QStringLiteral("2"), QStringLiteral("Another One Bites the Dust")));
    QTRY_COMPARE(f.spy.count(), 2);
    QCOMPARE(f.spy.at(1).at(0).toString(), QStringLiteral("Another One Bites the Dust"));
}

void TestTrackNotifier::theTextIsTheTitleAndTheArtistAndAlbum() {
    Fixture f;
    f.notifier.onState(playing(QStringLiteral("1")));
    QTRY_COMPARE(f.spy.count(), 1);
    QCOMPARE(f.spy.at(0).at(0).toString(), QStringLiteral("Bohemian Rhapsody"));
    QCOMPARE(f.spy.at(0).at(1).toString(), QStringLiteral("Queen\nA Night at the Opera"));
    QCOMPARE(f.spy.at(0).at(2).toString(), QString()); // no cover
}

void TestTrackNotifier::nothingIsSaidUnlessTurnedOn() {
    Fixture f;
    f.notifier.setEnabled(false);
    f.notifier.onState(playing(QStringLiteral("1")));
    f.settle();
    QCOMPARE(f.spy.count(), 0);
}

void TestTrackNotifier::nothingIsSaidWhileTheWindowIsInFront() {
    Fixture f;
    f.notifier.setAppActive(true);
    f.notifier.onState(playing(QStringLiteral("1")));
    f.settle();
    QCOMPARE(f.spy.count(), 0);
    // Once the user looks away the next track is announced; the one passed over is not.
    f.notifier.setAppActive(false);
    f.notifier.onState(playing(QStringLiteral("1")));
    f.settle();
    QCOMPARE(f.spy.count(), 0);
    f.notifier.onState(playing(QStringLiteral("2")));
    QTRY_COMPARE(f.spy.count(), 1);
}

void TestTrackNotifier::aPauseAResumeAndASeekAreNotNews() {
    Fixture f;
    f.notifier.onState(playing(QStringLiteral("1")));
    QTRY_COMPARE(f.spy.count(), 1);
    f.notifier.onState(
        playing(QStringLiteral("1"), QStringLiteral("Bohemian Rhapsody"), MediaPlayback::Paused));
    f.notifier.onState(playing(QStringLiteral("1")));
    f.notifier.onState(playing(QStringLiteral("1")));
    f.settle();
    QCOMPARE(f.spy.count(), 1);
}

void TestTrackNotifier::theCoverThatComesLaterGoesWithIt() {
    Fixture f;
    f.notifier.setDelayMs(150);
    f.notifier.onState(playing(QStringLiteral("1")));
    MediaSessionState withCover = playing(QStringLiteral("1"));
    withCover.track.artFile = QStringLiteral("/tmp/cover.jpg");
    QTest::qWait(30);
    f.notifier.onState(withCover); // the second state of the same track
    QTRY_COMPARE(f.spy.count(), 1);
    QCOMPARE(f.spy.at(0).at(2).toString(), QStringLiteral("/tmp/cover.jpg"));
}

void TestTrackNotifier::aTrackThatIsNotPlayingIsNotAnnounced() {
    Fixture f;
    f.notifier.onState(playing(QStringLiteral("1"), QStringLiteral("x"), MediaPlayback::Paused));
    f.notifier.onState(playing(QStringLiteral("2"), QStringLiteral("x"), MediaPlayback::Stopped));
    f.settle();
    QCOMPARE(f.spy.count(), 0);
}

void TestTrackNotifier::startingToPlayALoadedTrackIsAnnouncedOnce() {
    Fixture f;
    f.notifier.onState(playing(QStringLiteral("1"), QStringLiteral("x"), MediaPlayback::Paused));
    f.notifier.onState(playing(QStringLiteral("1")));
    QTRY_COMPARE(f.spy.count(), 1);
    f.notifier.onState(playing(QStringLiteral("1"), QStringLiteral("x"), MediaPlayback::Paused));
    f.notifier.onState(playing(QStringLiteral("1")));
    f.settle();
    QCOMPARE(f.spy.count(), 1);
}

void TestTrackNotifier::onlyTheLastOfQuickChangesIsAnnounced() {
    // Skipping through a list: the tracks flick by, the one the user lands on is announced.
    Fixture f;
    f.notifier.setDelayMs(100);
    f.notifier.onState(playing(QStringLiteral("1"), QStringLiteral("one")));
    QTest::qWait(30);
    f.notifier.onState(playing(QStringLiteral("2"), QStringLiteral("two")));
    QTest::qWait(30);
    f.notifier.onState(playing(QStringLiteral("3"), QStringLiteral("three")));
    QTRY_COMPARE(f.spy.count(), 1);
    f.settle();
    QCOMPARE(f.spy.count(), 1);
    QCOMPARE(f.spy.at(0).at(0).toString(), QStringLiteral("three"));
}

void TestTrackNotifier::aTrackThatPausesBeforeItsTurnIsDropped() {
    Fixture f;
    f.notifier.setDelayMs(100);
    f.notifier.onState(playing(QStringLiteral("1")));
    QTest::qWait(20);
    f.notifier.onState(playing(QStringLiteral("1"), QStringLiteral("x"), MediaPlayback::Paused));
    QTest::qWait(200);
    QCOMPARE(f.spy.count(), 0);
}

void TestTrackNotifier::turningTheSettingOnMidTrackSaysNothingAboutIt() {
    Fixture f;
    f.notifier.setEnabled(false);
    f.notifier.onState(playing(QStringLiteral("1")));
    f.notifier.setEnabled(true);
    f.notifier.onState(playing(QStringLiteral("1")));
    f.settle();
    QCOMPARE(f.spy.count(), 0);
    // Turning it off while one waits cancels it.
    f.notifier.setDelayMs(100);
    f.notifier.onState(playing(QStringLiteral("2")));
    f.notifier.setEnabled(false);
    QTest::qWait(200);
    QCOMPARE(f.spy.count(), 0);
}

void TestTrackNotifier::theSameFileAgainAfterStoppingIsAnnounced() {
    Fixture f;
    f.notifier.onState(playing(QStringLiteral("1")));
    QTRY_COMPARE(f.spy.count(), 1);
    f.notifier.onState(MediaSessionState{}); // nothing loaded
    f.notifier.onState(playing(QStringLiteral("1")));
    QTRY_COMPARE(f.spy.count(), 2);
}

void TestTrackNotifier::aTrackWithoutArtistOrAlbumHasNoBody() {
    Fixture f;
    MediaSessionState s = playing(QStringLiteral("1"), QStringLiteral("file name"));
    s.track.artists.clear();
    s.track.album.clear();
    f.notifier.onState(s);
    QTRY_COMPARE(f.spy.count(), 1);
    QCOMPARE(f.spy.at(0).at(1).toString(), QString());
    // An album alone has no stray line break.
    s.track.id = QStringLiteral("2");
    s.track.album = QStringLiteral("Only Album");
    f.notifier.onState(s);
    QTRY_COMPARE(f.spy.count(), 2);
    QCOMPARE(f.spy.at(1).at(1).toString(), QStringLiteral("Only Album"));
}

QTEST_MAIN(TestTrackNotifier)
#include "test_tracknotifier.moc"

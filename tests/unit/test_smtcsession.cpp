// The rules of PULSE in the Windows media controls (phase 10.3): what `SmtcSession` tells the
// backend for a state, when it re-sends the slider, and how the buttons become requests. The
// backend is a fake that records, so this runs on every platform (the real one, C++/WinRT, is
// Windows only and cannot be exercised here).

#include "platform/SmtcSession.h"

#include <QSignalSpy>
#include <QtTest>

using pulse::platform::MediaPlayback;
using pulse::platform::MediaRepeat;
using pulse::platform::MediaSessionState;
using pulse::platform::SmtcBackend;
using pulse::platform::SmtcButton;
using pulse::platform::SmtcDisplay;
using pulse::platform::SmtcSession;
using pulse::platform::SmtcStatus;
using pulse::platform::SmtcTimeline;

namespace {

class FakeBackend : public SmtcBackend {
    Q_OBJECT
public:
    bool available() const override { return isAvailable; }
    void setDisplay(const SmtcDisplay& d) override { displays.append(d); }
    void setTimeline(const SmtcTimeline& t) override { timelines.append(t); }

    bool isAvailable = true;
    QList<SmtcDisplay> displays;
    QList<SmtcTimeline> timelines;
};

constexpr qint64 kSecond = 1'000'000;

MediaSessionState playingState() {
    MediaSessionState s;
    s.hasTrack = true;
    s.track.id = QStringLiteral("t1");
    s.track.title = QStringLiteral("Title");
    s.track.artists = {QStringLiteral("A"), QStringLiteral("B")};
    s.track.album = QStringLiteral("Album");
    s.track.albumArtists = {QStringLiteral("AA")};
    s.track.genres = {QStringLiteral("Rock"), QStringLiteral("Pop")};
    s.track.trackNumber = 3;
    s.track.lengthUs = 200 * kSecond;
    s.playback = MediaPlayback::Playing;
    s.canPlay = true;
    s.canPause = true;
    s.canGoNext = true;
    s.canGoPrevious = false;
    s.canSeek = true;
    return s;
}

struct Fixture {
    FakeBackend backend;
    qint64 nowMs = 0;
    SmtcSession session{backend, [this] { return nowMs; }};
};

} // namespace

class TestSmtcSession : public QObject {
    Q_OBJECT

private slots:
    void activeFollowsTheBackend() {
        Fixture f;
        QVERIFY(f.session.active());
        f.backend.isAvailable = false;
        QVERIFY(!f.session.active());
    }

    void noTrackIsClosedWithNothingEnabled() {
        Fixture f;
        f.session.setState({});
        QCOMPARE(f.backend.displays.size(), 1);
        const SmtcDisplay d = f.backend.displays.last();
        QCOMPARE(d.status, SmtcStatus::Closed);
        QVERIFY(!d.canPlay && !d.canPause && !d.canStop && !d.canNext && !d.canPrevious);
        QVERIFY(d.title.isEmpty());
        QVERIFY(d.artUrl.isEmpty());
    }

    void aTrackBecomesADisplay() {
        Fixture f;
        MediaSessionState s = playingState();
        s.shuffle = true;
        s.repeat = MediaRepeat::All;
        f.session.setState(s);
        const SmtcDisplay d = f.backend.displays.last();
        QCOMPARE(d.status, SmtcStatus::Playing);
        QCOMPARE(d.title, QStringLiteral("Title"));
        QCOMPARE(d.artist, QStringLiteral("A, B"));
        QCOMPARE(d.albumTitle, QStringLiteral("Album"));
        QCOMPARE(d.albumArtist, QStringLiteral("AA"));
        QCOMPARE(d.genres, (QStringList{"Rock", "Pop"}));
        QCOMPARE(d.trackNumber, 3);
        QVERIFY(d.canPlay && d.canPause && d.canStop && d.canNext);
        QVERIFY(!d.canPrevious);
        QVERIFY(d.shuffle);
        QCOMPARE(d.repeat, MediaRepeat::All);
    }

    void playbackStatesAndStop() {
        Fixture f;
        MediaSessionState s = playingState();
        s.playback = MediaPlayback::Paused;
        f.session.setState(s);
        QCOMPARE(f.backend.displays.last().status, SmtcStatus::Paused);
        QVERIFY(f.backend.displays.last().canStop);
        s.playback = MediaPlayback::Stopped;
        f.session.setState(s);
        QCOMPARE(f.backend.displays.last().status, SmtcStatus::Stopped);
        QVERIFY(!f.backend.displays.last().canStop); // nothing to stop
    }

    void aNegativeTrackNumberIsZero() {
        MediaSessionState s = playingState();
        s.track.trackNumber = -1;
        QCOMPARE(SmtcSession::displayOf(s).trackNumber, 0);
    }

    void theCoverIsAnEncodedFileUrl() {
        MediaSessionState s = playingState();
        s.track.artFile = QStringLiteral("/tmp/my covers/a b.jpg");
        const QString url = SmtcSession::displayOf(s).artUrl;
        QCOMPARE(url, QStringLiteral("file:///tmp/my%20covers/a%20b.jpg"));
    }

    void theSameStateIsSentOnce() {
        Fixture f;
        const MediaSessionState s = playingState();
        f.session.setState(s);
        f.session.setState(s);
        QCOMPARE(f.backend.displays.size(), 1);
        QCOMPARE(f.backend.timelines.size(), 1);
    }

    void aCoverArrivingLaterIsSentAgain() {
        Fixture f;
        MediaSessionState s = playingState();
        f.session.setState(s);
        s.track.artFile = QStringLiteral("/tmp/c.jpg");
        f.session.setState(s);
        QCOMPARE(f.backend.displays.size(), 2);
        QVERIFY(!f.backend.displays.last().artUrl.isEmpty());
        // The slider has not moved for that.
        QCOMPARE(f.backend.timelines.size(), 1);
    }

    void theFirstStateSendsTheSliderToo() {
        Fixture f;
        f.session.setState({});
        QCOMPARE(f.backend.timelines.size(), 1);
        QCOMPARE(f.backend.timelines.last().lengthUs, 0);
        QVERIFY(!f.backend.timelines.last().canSeek);
    }

    void theSliderCarriesLengthPositionAndSeekability() {
        Fixture f;
        f.session.setState(playingState());
        f.session.setPosition(10 * kSecond); // the player's first word: 10 s from 0 is drift
        const SmtcTimeline t = f.backend.timelines.last();
        QCOMPARE(t.lengthUs, 200 * kSecond);
        QCOMPARE(t.positionUs, 10 * kSecond);
        QVERIFY(t.canSeek);
    }

    void noSeekWithoutALengthOrWhenTheStateSaysNo() {
        Fixture f;
        MediaSessionState s = playingState();
        s.track.lengthUs = 0;
        f.session.setState(s);
        QVERIFY(!f.backend.timelines.last().canSeek);
        s.track.id = QStringLiteral("t2");
        s.track.lengthUs = 100 * kSecond;
        s.canSeek = false;
        f.session.setState(s);
        QVERIFY(!f.backend.timelines.last().canSeek);
    }

    void thePositionIsKeptInsideTheTrack() {
        Fixture f;
        f.session.setState(playingState());
        f.session.setPosition(500 * kSecond);
        QCOMPARE(f.backend.timelines.last().positionUs, 200 * kSecond);
        f.session.setPosition(-5 * kSecond);
        QCOMPARE(f.backend.timelines.last().positionUs, 0);
    }

    void playingOnWithTheClockSendsNothing() {
        // Windows moves the slider itself: a position where the extrapolation puts it is not news.
        Fixture f;
        f.session.setState(playingState());
        const int sent = f.backend.timelines.size();
        for (int i = 1; i <= 30; ++i) {
            f.nowMs += 1000;
            f.session.setPosition(i * kSecond);
        }
        QCOMPARE(f.backend.timelines.size(), sent);
    }

    void aPositionFurtherThanTheDriftIsSent() {
        Fixture f;
        f.session.setState(playingState());
        f.nowMs += 10'000;
        f.session.setPosition(10 * kSecond + SmtcSession::kDriftUs / 2); // a little late: fine
        const int sent = f.backend.timelines.size();
        f.nowMs += 1000;
        f.session.setPosition(11 * kSecond + SmtcSession::kDriftUs + kSecond); // a stall
        QCOMPARE(f.backend.timelines.size(), sent + 1);
        QCOMPARE(f.backend.timelines.last().positionUs,
                 11 * kSecond + SmtcSession::kDriftUs + kSecond);
    }

    void aPausedPlayerDoesNotExtrapolate() {
        Fixture f;
        MediaSessionState s = playingState();
        s.playback = MediaPlayback::Paused;
        f.session.setState(s);
        f.session.setPosition(30 * kSecond);
        const int sent = f.backend.timelines.size();
        f.nowMs += 60'000; // a minute paused: the slider must still be where it was
        f.session.setPosition(30 * kSecond);
        QCOMPARE(f.backend.timelines.size(), sent);
        f.session.setPosition(30 * kSecond + 3 * kSecond);
        QCOMPARE(f.backend.timelines.size(), sent + 1);
    }

    void aSeekIsAlwaysSent() {
        Fixture f;
        f.session.setState(playingState());
        f.session.setPosition(10 * kSecond);
        const int sent = f.backend.timelines.size();
        f.session.announceSeek(10 * kSecond + 1); // far inside the drift, and still a jump
        QCOMPARE(f.backend.timelines.size(), sent + 1);
        QCOMPARE(f.backend.timelines.last().positionUs, 10 * kSecond + 1);
    }

    void pausingOrResumingSendsTheSliderWithThePositionKnown() {
        Fixture f;
        MediaSessionState s = playingState();
        f.session.setState(s);
        f.session.setPosition(40 * kSecond);
        s.playback = MediaPlayback::Paused;
        const int sent = f.backend.timelines.size();
        f.session.setState(s);
        QCOMPARE(f.backend.timelines.size(), sent + 1);
        QCOMPARE(f.backend.timelines.last().positionUs, 40 * kSecond);
    }

    void aNewTrackRestartsTheSliderAtZero() {
        Fixture f;
        MediaSessionState s = playingState();
        f.session.setState(s);
        f.session.setPosition(90 * kSecond);
        s.track.id = QStringLiteral("t2");
        s.track.lengthUs = 50 * kSecond;
        f.session.setState(s);
        QCOMPARE(f.backend.timelines.last().positionUs, 0);
        QCOMPARE(f.backend.timelines.last().lengthUs, 50 * kSecond);
    }

    void closingTheTrackClearsTheSlider() {
        Fixture f;
        f.session.setState(playingState());
        f.session.setPosition(90 * kSecond);
        f.session.setState({});
        QCOMPARE(f.backend.displays.last().status, SmtcStatus::Closed);
        QCOMPARE(f.backend.timelines.last().lengthUs, 0);
        QCOMPARE(f.backend.timelines.last().positionUs, 0);
        QVERIFY(!f.backend.timelines.last().canSeek);
    }

    void buttonsBecomeRequests() {
        Fixture f;
        QSignalSpy play(&f.session, &SmtcSession::playRequested);
        QSignalSpy pause(&f.session, &SmtcSession::pauseRequested);
        QSignalSpy stop(&f.session, &SmtcSession::stopRequested);
        QSignalSpy next(&f.session, &SmtcSession::nextRequested);
        QSignalSpy previous(&f.session, &SmtcSession::previousRequested);
        emit f.backend.buttonPressed(SmtcButton::Play);
        emit f.backend.buttonPressed(SmtcButton::Pause);
        emit f.backend.buttonPressed(SmtcButton::Stop);
        emit f.backend.buttonPressed(SmtcButton::Next);
        emit f.backend.buttonPressed(SmtcButton::Next);
        emit f.backend.buttonPressed(SmtcButton::Previous);
        QCOMPARE(play.size(), 1);
        QCOMPARE(pause.size(), 1);
        QCOMPARE(stop.size(), 1);
        QCOMPARE(next.size(), 2);
        QCOMPARE(previous.size(), 1);
    }

    void aSliderMoveNamesTheLoadedTrack() {
        Fixture f;
        f.session.setState(playingState());
        QSignalSpy spy(&f.session, &SmtcSession::positionRequested);
        emit f.backend.positionRequested(75 * kSecond);
        QCOMPARE(spy.size(), 1);
        QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("t1"));
        QCOMPARE(spy.at(0).at(1).toLongLong(), 75 * kSecond);
    }

    void aSliderMoveWithNothingLoadedIsDropped() {
        Fixture f;
        f.session.setState({});
        QSignalSpy spy(&f.session, &SmtcSession::positionRequested);
        emit f.backend.positionRequested(5 * kSecond);
        QCOMPARE(spy.size(), 0);
    }

    void repeatAndShuffleRequestsPassThrough() {
        Fixture f;
        QSignalSpy repeat(&f.session, &SmtcSession::repeatRequested);
        QSignalSpy shuffle(&f.session, &SmtcSession::shuffleRequested);
        emit f.backend.repeatRequested(MediaRepeat::Track);
        emit f.backend.shuffleRequested(true);
        QCOMPARE(repeat.size(), 1);
        QCOMPARE(repeat.at(0).at(0).value<MediaRepeat>(), MediaRepeat::Track);
        QCOMPARE(shuffle.size(), 1);
        QVERIFY(shuffle.at(0).at(0).toBool());
    }

    void aRequestDoesNotChangeWhatIsShown() {
        // The state that follows is what the player did: a request alone sends nothing.
        Fixture f;
        f.session.setState(playingState());
        const int displays = f.backend.displays.size();
        const int timelines = f.backend.timelines.size();
        emit f.backend.buttonPressed(SmtcButton::Pause);
        emit f.backend.shuffleRequested(true);
        emit f.backend.positionRequested(5 * kSecond);
        QCOMPARE(f.backend.displays.size(), displays);
        QCOMPARE(f.backend.timelines.size(), timelines);
    }
};

QTEST_GUILESS_MAIN(TestSmtcSession)
#include "test_smtcsession.moc"

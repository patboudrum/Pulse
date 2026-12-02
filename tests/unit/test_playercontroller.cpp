#include "audio/AudioEngine.h"
#include "ui/PlayerController.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QUrl>
#include <QtTest>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>

using pulse::ui::PlayerController;

namespace {

/// Minimal 16-bit stereo PCM WAV of silence.
QString writeSilentWav(const QTemporaryDir& dir, const QString& name, double seconds) {
    const auto frames = static_cast<std::uint32_t>(seconds * 44100);
    const std::uint32_t dataBytes = frames * 4;
    QByteArray wav;
    auto put32 = [&wav](std::uint32_t v) {
        for (int i = 0; i < 4; ++i) {
            wav.append(static_cast<char>((v >> (8 * i)) & 0xFF));
        }
    };
    auto put16 = [&wav](std::uint16_t v) {
        wav.append(static_cast<char>(v & 0xFF));
        wav.append(static_cast<char>(v >> 8));
    };
    wav.append("RIFF");
    put32(36 + dataBytes);
    wav.append("WAVEfmt ");
    put32(16);
    put16(1);
    put16(2);
    put32(44100);
    put32(44100 * 4);
    put16(4);
    put16(16);
    wav.append("data");
    put32(dataBytes);
    wav.append(QByteArray(static_cast<qsizetype>(dataBytes), '\0'));
    const QString path = dir.filePath(name);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        qFatal("cannot create test file");
    }
    file.write(wav);
    return path;
}

QList<QUrl> urls(const QStringList& paths) {
    QList<QUrl> list;
    for (const QString& path : paths) {
        list.append(QUrl::fromLocalFile(path));
    }
    return list;
}

/// Records the queue index each time a track becomes the loaded one.
struct TrackLog {
    explicit TrackLog(PlayerController* player) {
        QObject::connect(player, &PlayerController::mediaChanged, player,
                         [this, player] { indices.append(player->currentIndex()); });
    }
    QList<int> indices;
};

std::unique_ptr<PlayerController> makeController() {
    pulse::audio::EngineOptions options;
    options.useNullBackend = true;
    return std::make_unique<PlayerController>(std::make_unique<pulse::audio::AudioEngine>(options));
}

} // namespace

class TestPlayerController : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void startsEmptyAndStopped();
    void openFailureSetsTranslatableError();
    void openSuccessClearsErrorAndExposesMedia();
    void exposesTagsAndFileProperties();
    void untaggedFileFallsBackToItsName();
    void errorMessageNamesTheCause();
    void playPauseStopDriveState();
    void togglePlayPause();
    void outputRestsAfterAPauseAndWakesOnPlay();
    void positionAdvancesWhilePlaying();
    void seekUpdatesPosition();
    void finishedIsEmittedAtTheEndAndRewinds();
    void volumeAndBalanceNotifyOnlyOnChange();
    void volumeKnobIsSquaredIntoGain();
    void muteSilencesWithoutMovingTheKnob();
    // Queue
    void setQueueLoadsTheStartTrack();
    void failedSetQueueKeepsThePreviousQueue();
    void nextAndPreviousWalkTheQueue();
    void nextKeepsThePlayingStateOnly();
    void previousRestartsATrackThatHasPlayedForAWhile();
    void tracksChainAutomaticallyThenFinish();
    void seekingNearTheEndStillChains();
    void repeatAllLoops();
    void repeatOnePlaysTheSameTrackAgain();
    void turningShuffleOnKeepsTheLoadedTrack();
    void shufflePlaysEveryTrackOnce();
    void changingModeAfterTheEngineCommittedKeepsTheHistory();
    void unplayableTrackIsSkippedAtTheEndOfThePrevious();
    void nextSkipsUnplayableTracks();
    void playStartsTheQueueWhenNothingIsLoaded();
    void enqueueAppendsWithoutDisturbingPlayback();
    void playIndexJumpsAndPlays();
    void shuffleAndRepeatNotifyOnlyOnChange();
    // Editing the queue (phase 5.1)
    void removeTracksRenumbersTheQueue();
    void removeTracksIgnoresWhatIsNotARow();
    void removingTheLoadedTrackLetsItPlayOn();
    void removingEverythingLetsTheLoadedTrackFinish();
    void removingThePreparedTrackChangesWhatFollows();
    void reorderTracksKeepsTheLoadedTrack();
    void reorderTracksChangesWhatFollows();
    void reorderTracksRefusesWhatIsNotAPermutation();
    void queueEditsAreAnnounced();
    // Adding files and folders (phase 5.2)
    void openMediaReplacesTheQueueWithAFoldersFilesAndPlays();
    void openMediaOfNothingPlayableChangesNothing();
    void addMediaAppendsAndStartsOnlyAnIdlePlayer();
    void addMediaLeavesWhatPlaysAlone();
    void addMediaFiltersDropsToAudio();
    void addMediaOfNothingReports();
    void addMediaStaysQuietWhenNothingWasCut();
    void openMediaReadsAPlaylistFile();
    void aPlaylistWithMissingEntriesPlaysTheRestAndSaysSo();
    void restoreTracksFillsTheQueueWithoutLoading();
    void restoreTracksDoesNothingWhileATrackIsLoaded();
    void savePlaylistWritesTheGivenEntries();
    void savePlaylistReportsAFailure();
    // Output device (phase 2.4)
    void outputDevicesStartWithTheSystemDefault();
    void switchingOutputWhilePlayingKeepsTheQueueGoing();
    void failedOutputSwitchKeepsPlayingAndReports();
    void missingSavedOutputFallsBackWithoutBeingForgotten();
    void outputSwitchWithAVanishedFileUnloadsAndReports();

private:
    QTemporaryDir m_dir;
    QString m_short;
    QString m_longer;
    QStringList m_tracks; // four 0.4 s files
    QStringList m_longs;  // three 5 s files
    QString m_bad;        // not audio
};

void TestPlayerController::initTestCase() {
    QVERIFY(m_dir.isValid());
    m_short = writeSilentWav(m_dir, "short.wav", 0.5);
    m_longer = writeSilentWav(m_dir, "longer.wav", 5.0);
    for (int i = 0; i < 4; ++i) {
        m_tracks.append(writeSilentWav(m_dir, QString("t%1.wav").arg(i), 0.4));
    }
    for (int i = 0; i < 3; ++i) {
        m_longs.append(writeSilentWav(m_dir, QString("long%1.wav").arg(i), 5.0));
    }
    m_bad = m_dir.filePath("bad.mp3");
    QFile bad(m_bad);
    QVERIFY(bad.open(QIODevice::WriteOnly));
    bad.write(QByteArray("definitely not audio\n").repeated(50));
}

void TestPlayerController::startsEmptyAndStopped() {
    const auto player = makeController();
    QVERIFY(player->audioAvailable());
    QVERIFY(!player->hasMedia());
    QCOMPARE(player->state(), PlayerController::Stopped);
    QCOMPARE(player->position(), 0.0);
    QCOMPARE(player->duration(), 0.0);
    QVERIFY(player->errorString().isEmpty());
}

void TestPlayerController::openFailureSetsTranslatableError() {
    const auto player = makeController();
    QSignalSpy errors(player.get(), &PlayerController::errorChanged);
    QVERIFY(!player->open(QUrl::fromLocalFile(m_dir.filePath("missing.wav"))));
    QVERIFY(!player->errorString().isEmpty());
    QVERIFY(player->errorString().contains("missing.wav"));
    QCOMPARE(errors.count(), 1);
    QVERIFY(!player->hasMedia());
}

void TestPlayerController::openSuccessClearsErrorAndExposesMedia() {
    const auto player = makeController();
    QVERIFY(!player->open(QUrl::fromLocalFile(m_dir.filePath("missing.wav"))));
    QSignalSpy media(player.get(), &PlayerController::mediaChanged);
    QVERIFY(player->open(QUrl::fromLocalFile(m_longer)));
    QVERIFY(player->errorString().isEmpty());
    QVERIFY(player->hasMedia());
    QCOMPARE(player->source(), m_longer);
    QVERIFY(qAbs(player->duration() - 5.0) < 0.01);
    QCOMPARE(media.count(), 1);
}

void TestPlayerController::exposesTagsAndFileProperties() {
    const auto player = makeController();
    QVERIFY(player->title().isEmpty());
    const QString ogg = QString::fromUtf8(PULSE_SOURCE_DIR) + "/tests/data/sine.ogg";
    QSignalSpy media(player.get(), &PlayerController::mediaChanged);
    QVERIFY(player->open(QUrl::fromLocalFile(ogg)));
    QCOMPARE(media.count(), 1); // one notification covers every media property
    QCOMPARE(player->title(), QString::fromUtf8("Test Title Éloïse"));
    QCOMPARE(player->artist(), QString("Test Artist"));
    QCOMPARE(player->album(), QString("Test Album"));
    QCOMPARE(player->sampleRate(), 44100);
    QCOMPARE(player->channels(), 2);
    QVERIFY(player->bitrate() > 0);
    QVERIFY(qAbs(player->duration() - 1.0) < 0.05);
}

void TestPlayerController::untaggedFileFallsBackToItsName() {
    const auto player = makeController();
    QVERIFY(player->open(QUrl::fromLocalFile(m_short))); // a WAV without any tag
    QCOMPARE(player->title(), QString("short"));
    QVERIFY(player->artist().isEmpty());
    QVERIFY(player->album().isEmpty());
}

void TestPlayerController::errorMessageNamesTheCause() {
    const auto player = makeController();
    QVERIFY(!player->open(QUrl::fromLocalFile(m_dir.filePath("missing.ogg"))));
    const QString notFound = player->errorString();

    QFile bad(m_dir.filePath("bad.mp3"));
    QVERIFY(bad.open(QIODevice::WriteOnly));
    bad.write(QByteArray("definitely not audio\n").repeated(50));
    bad.close();
    QVERIFY(!player->open(QUrl::fromLocalFile(bad.fileName())));
    const QString damaged = player->errorString();

    QVERIFY(notFound.contains("missing.ogg"));
    QVERIFY(damaged.contains("bad.mp3"));
    QVERIFY(notFound != damaged); // the message tells "not found" apart from "unsupported"

    // A failed open keeps the previous tags and file.
    QVERIFY(player->open(QUrl::fromLocalFile(m_short)));
    QVERIFY(!player->open(QUrl::fromLocalFile(bad.fileName())));
    QCOMPARE(player->title(), QString("short"));
    QCOMPARE(player->source(), m_short);
}

void TestPlayerController::playPauseStopDriveState() {
    const auto player = makeController();
    QVERIFY(player->open(QUrl::fromLocalFile(m_longer)));
    QSignalSpy states(player.get(), &PlayerController::stateChanged);
    player->play();
    QCOMPARE(player->state(), PlayerController::Playing);
    player->pause();
    QCOMPARE(player->state(), PlayerController::Paused);
    player->stop();
    QCOMPARE(player->state(), PlayerController::Stopped);
    QCOMPARE(states.count(), 3);
}

void TestPlayerController::togglePlayPause() {
    const auto player = makeController();
    QVERIFY(player->open(QUrl::fromLocalFile(m_longer)));
    player->togglePlayPause();
    QCOMPARE(player->state(), PlayerController::Playing);
    player->togglePlayPause();
    QCOMPARE(player->state(), PlayerController::Paused);
    player->togglePlayPause();
    QCOMPARE(player->state(), PlayerController::Playing);
}

void TestPlayerController::outputRestsAfterAPauseAndWakesOnPlay() {
    const auto player = makeController();
    player->setParkDelayMs(150);
    QVERIFY(player->open(QUrl::fromLocalFile(m_longer)));
    player->play();
    QTest::qWait(400);
    QVERIFY(!player->engine().outputParked()); // never while playing
    player->pause();
    QVERIFY(!player->engine().outputParked()); // not at once: pause / resume must stay instant
    QTRY_VERIFY_WITH_TIMEOUT(player->engine().outputParked(), 2000);
    QCOMPARE(player->state(), PlayerController::Paused);

    player->play();
    QVERIFY(!player->engine().outputParked());
    const double before = player->position();
    QTRY_VERIFY_WITH_TIMEOUT(player->position() > before + 0.1, 3000);

    player->stop(); // a stop rests too, and a seek wakes the output again
    QTRY_VERIFY_WITH_TIMEOUT(player->engine().outputParked(), 2000);
    player->seek(2.0);
    QVERIFY(!player->engine().outputParked());
    QTRY_VERIFY_WITH_TIMEOUT(std::abs(player->position() - 2.0) < 0.05, 3000);
}

void TestPlayerController::positionAdvancesWhilePlaying() {
    const auto player = makeController();
    QVERIFY(player->open(QUrl::fromLocalFile(m_longer)));
    QSignalSpy positions(player.get(), &PlayerController::positionChanged);
    player->play();
    QTRY_VERIFY_WITH_TIMEOUT(player->position() > 0.3, 3000); // driven by the internal timer
    QVERIFY(positions.count() >= 3);
}

void TestPlayerController::seekUpdatesPosition() {
    const auto player = makeController();
    QVERIFY(player->open(QUrl::fromLocalFile(m_longer)));
    player->seek(2.5);
    QVERIFY(qAbs(player->position() - 2.5) < 0.01);
}

void TestPlayerController::finishedIsEmittedAtTheEndAndRewinds() {
    const auto player = makeController();
    QVERIFY(player->open(QUrl::fromLocalFile(m_short)));
    QSignalSpy finished(player.get(), &PlayerController::finished);
    player->play();
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 5000);
    QCOMPARE(player->state(), PlayerController::Stopped);
    QTRY_COMPARE_WITH_TIMEOUT(player->position(), 0.0, 3000);
}

void TestPlayerController::volumeAndBalanceNotifyOnlyOnChange() {
    const auto player = makeController();
    QSignalSpy volume(player.get(), &PlayerController::volumeChanged);
    QSignalSpy balance(player.get(), &PlayerController::balanceChanged);
    player->setVolume(0.5);
    player->setVolume(0.5);
    QCOMPARE(volume.count(), 1);
    player->setVolume(7.0);
    QCOMPARE(player->volume(), 1.0);
    player->setBalance(-0.5);
    player->setBalance(-0.5);
    QCOMPARE(balance.count(), 1);
    player->setBalance(-9.0);
    QCOMPARE(player->balance(), -1.0);
}

void TestPlayerController::volumeKnobIsSquaredIntoGain() {
    QCOMPARE(PlayerController::gainForVolume(0.0), 0.0);
    QCOMPARE(PlayerController::gainForVolume(0.5), 0.25);
    QCOMPARE(PlayerController::gainForVolume(1.0), 1.0);
    // Out of range and NaN never produce a gain above 1 or below 0.
    QCOMPARE(PlayerController::gainForVolume(3.0), 1.0);
    QCOMPARE(PlayerController::gainForVolume(-3.0), 0.0);
    QCOMPARE(PlayerController::gainForVolume(std::nan("")), 0.0);

    const auto player = makeController();
    QCOMPARE(player->volume(), 1.0); // the engine starts at full gain
    player->setVolume(0.8);
    QCOMPARE(player->volume(), 0.8); // the knob reads back exactly what was set…
    QVERIFY(std::abs(static_cast<double>(player->engine().volume()) - 0.64) <
            1e-6);                   // …the engine got its square
    player->setVolume(std::nan("")); // refused: nothing changes
    QCOMPARE(player->volume(), 0.8);
    player->setBalance(std::nan(""));
    QCOMPARE(player->balance(), 0.0);
}

void TestPlayerController::muteSilencesWithoutMovingTheKnob() {
    const auto player = makeController();
    QSignalSpy muted(player.get(), &PlayerController::mutedChanged);
    QSignalSpy volume(player.get(), &PlayerController::volumeChanged);
    player->setVolume(0.8);
    QVERIFY(!player->muted());

    player->setMuted(true);
    player->setMuted(true); // no change, no signal
    QCOMPARE(muted.count(), 1);
    QVERIFY(player->muted());
    QCOMPARE(player->engine().volume(), 0.0F);
    QCOMPARE(player->volume(), 0.8); // the knob stays where it was

    // Moving the knob while muted is remembered but stays silent…
    player->setVolume(0.5);
    QCOMPARE(player->engine().volume(), 0.0F);
    QCOMPARE(player->volume(), 0.5);

    // …and unmuting restores the (new) level.
    player->setMuted(false);
    QCOMPARE(muted.count(), 2);
    QVERIFY(std::abs(static_cast<double>(player->engine().volume()) - 0.25) < 1e-6);
    QCOMPARE(volume.count(), 2);
}

// --- Queue ------------------------------------------------------------------------------------

void TestPlayerController::setQueueLoadsTheStartTrack() {
    const auto player = makeController();
    QVERIFY(player->setQueue(urls(m_tracks), 1));
    QCOMPARE(player->queueLength(), 4);
    QCOMPARE(player->currentIndex(), 1);
    QCOMPARE(player->source(), m_tracks[1]);
    QVERIFY(player->hasNext());
    QCOMPARE(player->state(), PlayerController::Stopped);
    QVERIFY(!player->setQueue({}, 0));
    QVERIFY(!player->setQueue(urls(m_tracks), 4));
    QCOMPARE(player->currentIndex(), 1); // untouched by the refused calls
}

void TestPlayerController::failedSetQueueKeepsThePreviousQueue() {
    const auto player = makeController();
    QVERIFY(player->open(QUrl::fromLocalFile(m_short)));
    QVERIFY(!player->setQueue(urls({m_bad, m_tracks[0]}), 0));
    QVERIFY(!player->errorString().isEmpty());
    QCOMPARE(player->queueLength(), 1);
    QCOMPARE(player->currentIndex(), 0);
    QCOMPARE(player->source(), m_short);
}

void TestPlayerController::nextAndPreviousWalkTheQueue() {
    const auto player = makeController();
    QVERIFY(player->setQueue(urls(m_tracks), 0));
    player->next();
    QCOMPARE(player->currentIndex(), 1);
    player->next();
    player->next();
    QCOMPARE(player->currentIndex(), 3);
    QVERIFY(!player->hasNext());
    player->next(); // last track, repeat off: nothing happens
    QCOMPARE(player->currentIndex(), 3);
    QCOMPARE(player->source(), m_tracks[3]);

    player->previous();
    QCOMPARE(player->currentIndex(), 2);
    player->previous();
    player->previous();
    QCOMPARE(player->currentIndex(), 0);
    player->previous(); // no predecessor: restarts
    QCOMPARE(player->currentIndex(), 0);
    QVERIFY(player->position() < 0.01);
}

void TestPlayerController::nextKeepsThePlayingStateOnly() {
    const auto player = makeController();
    QVERIFY(player->setQueue(urls({m_longer, m_longer, m_longer}), 0));
    player->next();
    QCOMPARE(player->state(), PlayerController::Stopped); // was stopped: stays stopped
    player->play();
    player->next();
    QCOMPARE(player->currentIndex(), 2);
    QCOMPARE(player->state(), PlayerController::Playing);
    player->pause();
    player->previous();
    QCOMPARE(player->currentIndex(), 1);
    QCOMPARE(player->state(), PlayerController::Stopped); // a new track starts from the top
}

void TestPlayerController::previousRestartsATrackThatHasPlayedForAWhile() {
    const auto player = makeController();
    QVERIFY(player->setQueue(urls({m_longer, m_longer}), 1));
    player->seek(4.0);
    player->previous();
    QCOMPARE(player->currentIndex(), 1); // stayed on the track...
    QVERIFY(player->position() < 0.1);   // ...and restarted it
    player->previous();
    QCOMPARE(player->currentIndex(), 0); // now it is at the start: really go back
}

void TestPlayerController::tracksChainAutomaticallyThenFinish() {
    const auto player = makeController();
    QVERIFY(player->setQueue(urls(m_tracks), 0));
    TrackLog log(player.get());
    QSignalSpy finished(player.get(), &PlayerController::finished);
    player->play();

    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 8000);
    QCOMPARE(log.indices, (QList<int>{1, 2, 3})); // every track announced once, in order
    QCOMPARE(player->state(), PlayerController::Stopped);
    QCOMPARE(player->currentIndex(), 3);
    QTRY_COMPARE_WITH_TIMEOUT(player->position(), 0.0, 3000);
    QTest::qWait(100);
    QCOMPARE(finished.count(), 1);
}

void TestPlayerController::seekingNearTheEndStillChains() {
    const auto player = makeController();
    QVERIFY(player->setQueue(urls({m_tracks[0], m_tracks[1]}), 0));
    TrackLog log(player.get());
    QSignalSpy finished(player.get(), &PlayerController::finished);
    player->play();
    QTest::qWait(100);
    player->seek(0.37); // the last moments of the first track, successor already decoded
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 5000);
    QCOMPARE(log.indices, (QList<int>{1}));
}

void TestPlayerController::repeatAllLoops() {
    const auto player = makeController();
    player->setRepeat(PlayerController::RepeatAll);
    QVERIFY(player->setQueue(urls({m_tracks[0], m_tracks[1]}), 0));
    TrackLog log(player.get());
    QSignalSpy finished(player.get(), &PlayerController::finished);
    player->play();
    QTRY_VERIFY_WITH_TIMEOUT(log.indices.size() >= 4, 6000);
    QCOMPARE(log.indices.mid(0, 4), (QList<int>{1, 0, 1, 0}));
    QCOMPARE(finished.count(), 0);
    QCOMPARE(player->state(), PlayerController::Playing);
}

void TestPlayerController::repeatOnePlaysTheSameTrackAgain() {
    const auto player = makeController();
    player->setRepeat(PlayerController::RepeatOne); // modes first: tracks this short are decoded
    QVERIFY(player->setQueue(urls({m_tracks[0], m_tracks[1]}), 0)); // (and committed) in one go
    TrackLog log(player.get());
    player->play();
    QTRY_VERIFY_WITH_TIMEOUT(log.indices.size() >= 3, 6000);
    QCOMPARE(log.indices.mid(0, 3), (QList<int>{0, 0, 0}));
    player->next(); // the user can still move on
    QCOMPARE(player->currentIndex(), 1);
}

void TestPlayerController::turningShuffleOnKeepsTheLoadedTrack() {
    const auto player = makeController();
    QVERIFY(player->setQueue(urls({m_longer, m_longer, m_longer, m_longer}), 2));
    player->setShuffle(true);
    QCOMPARE(player->currentIndex(), 2);
    player->setShuffle(false);
    QCOMPARE(player->currentIndex(), 2);
    player->next();
    QCOMPARE(player->currentIndex(), 3); // list order again
}

void TestPlayerController::shufflePlaysEveryTrackOnce() {
    const auto player = makeController();
    player->setShuffle(true);
    QVERIFY(player->setQueue(urls(m_tracks), 2)); // the start track is played first
    QCOMPARE(player->currentIndex(), 2);
    TrackLog log(player.get());
    QSignalSpy finished(player.get(), &PlayerController::finished);
    player->play();
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 8000);
    QCOMPARE(log.indices.size(), 3);
    QList<int> all = log.indices;
    all.append(2);
    std::sort(all.begin(), all.end());
    QCOMPARE(all, (QList<int>{0, 1, 2, 3})); // each other track exactly once
}

void TestPlayerController::changingModeAfterTheEngineCommittedKeepsTheHistory() {
    // Tracks this short are decoded at once, so the engine commits to the next one immediately:
    // switching shuffle on afterwards must neither lose nor repeat a track.
    const auto player = makeController();
    QVERIFY(player->setQueue(urls(m_tracks), 0));
    player->setShuffle(true);
    TrackLog log(player.get());
    QSignalSpy finished(player.get(), &PlayerController::finished);
    player->play();
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 8000);
    QCOMPARE(log.indices.size(), 3);
    QList<int> all = log.indices;
    all.append(0);
    std::sort(all.begin(), all.end());
    QCOMPARE(all, (QList<int>{0, 1, 2, 3}));
}

void TestPlayerController::unplayableTrackIsSkippedAtTheEndOfThePrevious() {
    const auto player = makeController();
    QVERIFY(player->setQueue(urls({m_tracks[0], m_bad, m_tracks[1]}), 0));
    TrackLog log(player.get());
    QSignalSpy finished(player.get(), &PlayerController::finished);
    player->play();
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 8000);
    QCOMPARE(log.indices, (QList<int>{2})); // 1 (the bad file) never became the loaded track
    QCOMPARE(player->currentIndex(), 2);
}

void TestPlayerController::nextSkipsUnplayableTracks() {
    const auto player = makeController();
    QVERIFY(player->setQueue(urls({m_tracks[0], m_bad, m_bad, m_tracks[1]}), 0));
    player->next();
    QCOMPARE(player->currentIndex(), 3);
    QVERIFY(player->errorString().isEmpty()); // the last attempt succeeded

    // Nothing playable ahead: stay where we are, report why.
    QVERIFY(player->setQueue(urls({m_tracks[0], m_bad}), 0));
    player->next();
    QCOMPARE(player->currentIndex(), 0);
    QVERIFY(player->errorString().contains("bad.mp3"));
}

void TestPlayerController::playStartsTheQueueWhenNothingIsLoaded() {
    const auto player = makeController();
    player->play(); // nothing at all: harmless
    QCOMPARE(player->state(), PlayerController::Stopped);

    player->enqueue(urls({m_tracks[0], m_tracks[1]}));
    QCOMPARE(player->queueLength(), 2);
    QVERIFY(!player->hasMedia());
    QCOMPARE(player->currentIndex(), -1);
    player->play();
    QCOMPARE(player->state(), PlayerController::Playing);
    QCOMPARE(player->currentIndex(), 0);
}

void TestPlayerController::enqueueAppendsWithoutDisturbingPlayback() {
    const auto player = makeController();
    QVERIFY(player->open(QUrl::fromLocalFile(m_tracks[0])));
    QVERIFY(!player->hasNext());
    QSignalSpy media(player.get(), &PlayerController::mediaChanged);
    QSignalSpy queue(player.get(), &PlayerController::queueChanged);
    player->enqueue(urls({m_tracks[1], m_tracks[2]}));
    QCOMPARE(player->queueLength(), 3);
    QCOMPARE(player->currentIndex(), 0);
    QCOMPARE(media.count(), 0);
    QCOMPARE(queue.count(), 1);
    QVERIFY(player->hasNext());

    // The appended tracks play after the current one, without a gap.
    QSignalSpy finished(player.get(), &PlayerController::finished);
    player->play();
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 8000);
    QCOMPARE(player->currentIndex(), 2);
}

void TestPlayerController::playIndexJumpsAndPlays() {
    const auto player = makeController();
    QVERIFY(player->setQueue(urls({m_longer, m_longer, m_longer}), 0));
    QVERIFY(player->playIndex(2));
    QCOMPARE(player->currentIndex(), 2);
    QCOMPARE(player->state(), PlayerController::Playing);
    QVERIFY(!player->playIndex(3));
    QVERIFY(!player->playIndex(-1));
    QCOMPARE(player->currentIndex(), 2);
}

void TestPlayerController::removeTracksRenumbersTheQueue() {
    const auto player = makeController();
    QVERIFY(player->setQueue(urls(m_tracks), 2));
    player->removeTracks({0});
    QCOMPARE(player->queueLength(), 3);
    QCOMPARE(player->currentIndex(), 1); // the loaded track moved up
    QCOMPARE(player->source(), m_tracks[2]);
    QCOMPARE(player->trackPath(0), m_tracks[1]);
    QCOMPARE(player->trackPath(2), m_tracks[3]);
    QCOMPARE(player->trackPath(3), QString()); // out of range
    QVERIFY(player->hasNext());
    player->removeTracks({2, 0}); // any order
    QCOMPARE(player->queueLength(), 1);
    QCOMPARE(player->currentIndex(), 0);
    QVERIFY(!player->hasNext());
}

void TestPlayerController::removeTracksIgnoresWhatIsNotARow() {
    const auto player = makeController();
    QVERIFY(player->setQueue(urls(m_tracks), 1));
    QSignalSpy removed(player.get(), &PlayerController::tracksRemoved);
    player->removeTracks({});
    player->removeTracks({-1, 4, 99});
    QCOMPARE(removed.count(), 0);
    QCOMPARE(player->queueLength(), 4);
    player->removeTracks({3, 3, 17}); // a duplicate counts once
    QCOMPARE(removed.count(), 1);
    QCOMPARE(player->queueLength(), 3);
}

void TestPlayerController::removingTheLoadedTrackLetsItPlayOn() {
    const auto player = makeController();
    QVERIFY(player->setQueue(urls(m_longs), 1));
    player->play();
    QCOMPARE(player->state(), PlayerController::Playing);
    player->removeTracks({1});
    // Nothing is interrupted, and the track no longer has a row.
    QCOMPARE(player->state(), PlayerController::Playing);
    QVERIFY(player->hasMedia());
    QCOMPARE(player->source(), m_longs[1]);
    QCOMPARE(player->currentIndex(), -1);
    QCOMPARE(player->queueLength(), 2);
    // "Next" goes to what followed it, now row 1; "previous" would go to row 0.
    QVERIFY(player->hasNext());
    player->next();
    QCOMPARE(player->source(), m_longs[2]);
    QCOMPARE(player->currentIndex(), 1);
    QVERIFY(!player->hasNext());
    QCOMPARE(player->state(), PlayerController::Playing);
}

void TestPlayerController::removingEverythingLetsTheLoadedTrackFinish() {
    const auto player = makeController();
    QVERIFY(player->setQueue(urls({m_tracks[0]}), 0));
    player->play();
    player->removeTracks({0});
    QCOMPARE(player->queueLength(), 0);
    QCOMPARE(player->currentIndex(), -1);
    QVERIFY(player->hasMedia());
    QSignalSpy finished(player.get(), &PlayerController::finished);
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 8000);
    QCOMPARE(player->state(), PlayerController::Stopped);
}

void TestPlayerController::removingThePreparedTrackChangesWhatFollows() {
    const auto player = makeController();
    QVERIFY(player->setQueue(urls({m_tracks[0], m_tracks[1], m_tracks[2]}), 0));
    player->play();
    player->removeTracks({1}); // the track that was prepared to follow
    QSignalSpy finished(player.get(), &PlayerController::finished);
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 8000);
    // It chained from the first track to the one that had been third, skipping the removed one.
    QCOMPARE(player->source(), m_tracks[2]);
    QCOMPARE(player->currentIndex(), 1);
}

void TestPlayerController::reorderTracksKeepsTheLoadedTrack() {
    const auto player = makeController();
    QVERIFY(player->setQueue(urls(m_tracks), 1));
    QVERIFY(player->reorderTracks({3, 2, 1, 0}));
    QCOMPARE(player->currentIndex(), 2);
    QCOMPARE(player->source(), m_tracks[1]);
    QCOMPARE(player->trackPath(0), m_tracks[3]);
    QCOMPARE(player->trackPath(3), m_tracks[0]);
    QVERIFY(player->hasNext());
    player->next();
    QCOMPARE(player->source(), m_tracks[0]);
    QCOMPARE(player->currentIndex(), 3);
}

void TestPlayerController::reorderTracksChangesWhatFollows() {
    const auto player = makeController();
    QVERIFY(player->setQueue(urls({m_tracks[0], m_tracks[1], m_tracks[2]}), 0));
    player->play();
    QVERIFY(player->reorderTracks({0, 2, 1})); // the prepared track is replaced by another
    QSignalSpy finished(player.get(), &PlayerController::finished);
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 8000);
    QCOMPARE(player->source(), m_tracks[1]); // the queue ended on what is now the last row
    QCOMPARE(player->currentIndex(), 2);
}

void TestPlayerController::reorderTracksRefusesWhatIsNotAPermutation() {
    const auto player = makeController();
    QVERIFY(player->setQueue(urls(m_tracks), 1));
    QSignalSpy reordered(player.get(), &PlayerController::tracksReordered);
    QVERIFY(!player->reorderTracks({0, 1, 2}));     // too short
    QVERIFY(!player->reorderTracks({0, 1, 2, 2}));  // repeated
    QVERIFY(!player->reorderTracks({0, 1, 2, 4}));  // out of range
    QVERIFY(!player->reorderTracks({-1, 1, 2, 3})); // negative
    QVERIFY(player->reorderTracks({0, 1, 2, 3}));   // the identity is accepted…
    QCOMPARE(reordered.count(), 0);                 // …and changes nothing
    QCOMPARE(player->trackPath(0), m_tracks[0]);
    QCOMPARE(player->currentIndex(), 1);
}

void TestPlayerController::queueEditsAreAnnounced() {
    const auto player = makeController();
    QSignalSpy reset(player.get(), &PlayerController::tracksReset);
    QSignalSpy inserted(player.get(), &PlayerController::tracksInserted);
    QSignalSpy removed(player.get(), &PlayerController::tracksRemoved);
    QSignalSpy reordered(player.get(), &PlayerController::tracksReordered);
    QVERIFY(player->setQueue(urls({m_tracks[0], m_tracks[1]}), 0));
    QCOMPARE(reset.count(), 1);
    player->enqueue(urls({m_tracks[2], m_tracks[3]}));
    QCOMPARE(inserted.count(), 1);
    QCOMPARE(inserted.first().at(0).toInt(), 2);
    QCOMPARE(inserted.first().at(1).toInt(), 2);
    player->removeTracks({3, 1});
    QCOMPARE(removed.count(), 1);
    QCOMPARE(removed.first().at(0).value<QList<int>>(), (QList<int>{1, 3}));
    QVERIFY(player->reorderTracks({1, 0}));
    QCOMPARE(reordered.count(), 1);
    QCOMPARE(reordered.first().at(0).value<QList<int>>(), (QList<int>{1, 0}));
    // A refused setQueue announces nothing.
    QVERIFY(!player->setQueue(urls({m_dir.filePath("missing.wav")}), 0));
    QCOMPARE(reset.count(), 1);
}

void TestPlayerController::shuffleAndRepeatNotifyOnlyOnChange() {
    const auto player = makeController();
    QSignalSpy shuffle(player.get(), &PlayerController::shuffleChanged);
    QSignalSpy repeat(player.get(), &PlayerController::repeatChanged);
    player->setShuffle(true);
    player->setShuffle(true);
    QCOMPARE(shuffle.count(), 1);
    QVERIFY(player->shuffle());
    player->setRepeat(PlayerController::RepeatAll);
    player->setRepeat(PlayerController::RepeatAll);
    QCOMPARE(repeat.count(), 1);
    QCOMPARE(player->repeat(), PlayerController::RepeatAll);
    player->setRepeat(PlayerController::RepeatOff);
    QCOMPARE(repeat.count(), 2);
}

// --- Output device (phase 2.4) ----------------------------------------------------------------

void TestPlayerController::outputDevicesStartWithTheSystemDefault() {
    const auto player = makeController();
    const QVariantList devices = player->outputDevices();
    QVERIFY(devices.size() >= 2); // "System default" + the (null) device
    const QVariantMap first = devices.first().toMap();
    QCOMPARE(first.value("id").toString(), QString());
    QVERIFY(!first.value("name").toString().isEmpty());
    for (qsizetype i = 1; i < devices.size(); ++i) {
        const QVariantMap entry = devices.at(i).toMap();
        QVERIFY(!entry.value("id").toString().isEmpty());
        QVERIFY(!entry.value("name").toString().isEmpty());
    }
    QCOMPARE(player->outputDevice(), QString());
    QVERIFY(!player->outputFallback());

    QSignalSpy changed(player.get(), &PlayerController::outputDevicesChanged);
    player->refreshOutputDevices(); // nothing plugged or unplugged: no notification
    QCOMPARE(changed.count(), 0);
}

void TestPlayerController::switchingOutputWhilePlayingKeepsTheQueueGoing() {
    const auto player = makeController();
    const QString id = player->outputDevices().at(1).toMap().value("id").toString();
    QVERIFY(player->setQueue(urls(m_tracks), 0));
    TrackLog log(player.get());
    QSignalSpy finished(player.get(), &PlayerController::finished);
    QSignalSpy chosen(player.get(), &PlayerController::outputDeviceChosen);
    QSignalSpy changed(player.get(), &PlayerController::outputDeviceChanged);
    player->play();
    QTRY_VERIFY_WITH_TIMEOUT(player->position() > 0.1, 3000);

    QVERIFY(player->setOutputDevice(id));
    QCOMPARE(chosen.count(), 1);
    QCOMPARE(chosen.first().first().toString(), id);
    QCOMPARE(changed.count(), 1);
    QCOMPARE(player->outputDevice(), id);
    QVERIFY(player->errorString().isEmpty());
    QVERIFY(player->audioAvailable());
    QCOMPARE(player->state(), PlayerController::Playing);
    QCOMPARE(player->currentIndex(), 0);
    QVERIFY(player->hasMedia());
    QVERIFY(player->position() > 0.05); // not rewound

    // The rest of the queue still chains, track after track, on the new output.
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 8000);
    QCOMPARE(log.indices, (QList<int>{1, 2, 3}));
    QCOMPARE(player->currentIndex(), 3);
}

void TestPlayerController::failedOutputSwitchKeepsPlayingAndReports() {
    const auto player = makeController();
    QVERIFY(player->setQueue(urls(m_tracks), 0));
    QSignalSpy chosen(player.get(), &PlayerController::outputDeviceChosen);
    QSignalSpy changed(player.get(), &PlayerController::outputDeviceChanged);
    player->play();
    QTRY_VERIFY_WITH_TIMEOUT(player->position() > 0.1, 3000);

    QVERIFY(!player->setOutputDevice("null:00ff00ff"));
    QVERIFY(!player->errorString().isEmpty());
    QCOMPARE(chosen.count(), 0);
    QCOMPARE(changed.count(), 0);
    QVERIFY(player->audioAvailable());
    QCOMPARE(player->state(), PlayerController::Playing);
    QCOMPARE(player->currentIndex(), 0);
    QVERIFY(player->hasMedia());

    // Still plays on, and a later good choice clears the message.
    const QString id = player->outputDevices().at(1).toMap().value("id").toString();
    QVERIFY(player->setOutputDevice(id));
    QVERIFY(player->errorString().isEmpty());
}

namespace {

/// A music folder: `album/01.wav`, `album/02.wav`, `album/disc 2/01.wav`, a cover and a text file.
struct MusicTree {
    explicit MusicTree(const QTemporaryDir& parent) : dir(parent.filePath("music")) {
        QDir().mkpath(dir + "/album/disc 2");
        for (const char* rel :
             {"music/album/02.wav", "music/album/01.wav", "music/album/disc 2/01.wav"}) {
            writeSilentWav(parent, rel, 0.4);
        }
        for (const char* rel : {"album/cover.jpg", "album/notes.txt"}) {
            QFile out(dir + "/" + QString::fromUtf8(rel));
            if (out.open(QIODevice::WriteOnly)) {
                out.write("not audio");
            }
        }
    }
    [[nodiscard]] QStringList tracks() const {
        return {dir + "/album/01.wav", dir + "/album/02.wav", dir + "/album/disc 2/01.wav"};
    }
    QString dir;
};

QStringList queuePaths(const PlayerController& player) {
    QStringList paths;
    for (int i = 0; i < player.queueLength(); ++i) {
        paths.append(player.trackPath(i));
    }
    return paths;
}

} // namespace

void TestPlayerController::openMediaReplacesTheQueueWithAFoldersFilesAndPlays() {
    const MusicTree tree(m_dir);
    const auto player = makeController();
    QVERIFY(player->setQueue({QUrl::fromLocalFile(m_short)}, 0));

    QVERIFY(player->openMedia({QUrl::fromLocalFile(tree.dir)}));
    QCOMPARE(queuePaths(*player), tree.tracks()); // the cover and the notes are left out
    QCOMPARE(player->currentIndex(), 0);
    QCOMPARE(player->state(), PlayerController::Playing);
    QCOMPARE(player->source(), tree.tracks().first());
}

void TestPlayerController::openMediaOfNothingPlayableChangesNothing() {
    const auto player = makeController();
    QVERIFY(player->setQueue({QUrl::fromLocalFile(m_short)}, 0));
    QTemporaryDir empty;
    QVERIFY(empty.isValid());

    QVERIFY(!player->openMedia({QUrl::fromLocalFile(empty.path())}));
    QVERIFY(!player->errorString().isEmpty());
    QVERIFY(!player->openMedia({}));
    QVERIFY(!player->openMedia({QUrl("https://example.org/a.mp3")})); // not a local file
    QCOMPARE(queuePaths(*player), (QStringList{m_short}));
    QCOMPARE(player->state(), PlayerController::Stopped);

    // The first track of a queue that cannot be loaded: the queue stays as it was.
    QVERIFY(!player->openMedia({QUrl::fromLocalFile(m_bad)}));
    QCOMPARE(queuePaths(*player), (QStringList{m_short}));
}

void TestPlayerController::addMediaAppendsAndStartsOnlyAnIdlePlayer() {
    const MusicTree tree(m_dir);
    const auto player = makeController();
    QSignalSpy inserted(player.get(), &PlayerController::tracksInserted);

    QCOMPARE(player->addMedia({QUrl::fromLocalFile(tree.dir)}), 3);
    QCOMPARE(queuePaths(*player), tree.tracks());
    QCOMPARE(inserted.count(), 1);
    QCOMPARE(inserted.first().at(0).toInt(), 0);
    QCOMPARE(inserted.first().at(1).toInt(), 3);
    QCOMPARE(player->state(), PlayerController::Playing); // nothing was loaded: it starts
    QCOMPARE(player->currentIndex(), 0);
}

void TestPlayerController::addMediaLeavesWhatPlaysAlone() {
    const MusicTree tree(m_dir);
    const auto player = makeController();
    QVERIFY(player->setQueue({QUrl::fromLocalFile(m_longer)}, 0));
    player->play();

    QCOMPARE(player->addMedia({QUrl::fromLocalFile(tree.dir)}), 3);
    QCOMPARE(player->queueLength(), 4);
    QCOMPARE(player->trackPath(0), m_longer);
    QCOMPARE(player->trackPath(1), tree.tracks().first());
    QCOMPARE(player->currentIndex(), 0);
    QCOMPARE(player->source(), m_longer);
    QCOMPARE(player->state(), PlayerController::Playing);

    // Paused or stopped with a track loaded: it is not restarted either.
    player->pause();
    QCOMPARE(player->addMedia({QUrl::fromLocalFile(tree.tracks().last())}), 1);
    QCOMPARE(player->state(), PlayerController::Paused);
    QCOMPARE(player->source(), m_longer);
}

void TestPlayerController::addMediaFiltersDropsToAudio() {
    const MusicTree tree(m_dir);
    const auto player = makeController();
    const QUrl cover = QUrl::fromLocalFile(tree.dir + "/album/cover.jpg");
    const QUrl song = QUrl::fromLocalFile(tree.tracks().at(1));

    QCOMPARE(player->addMedia({cover, song}, true), 1);
    QCOMPARE(queuePaths(*player), (QStringList{tree.tracks().at(1)}));
    // Not filtered, the explicit choice is queued as it is (the decoder will say what it thinks).
    QCOMPARE(player->addMedia({cover}, false), 1);
    QCOMPARE(player->queueLength(), 2);
}

void TestPlayerController::addMediaOfNothingReports() {
    const auto player = makeController();
    QSignalSpy errors(player.get(), &PlayerController::errorChanged);
    QCOMPARE(player->addMedia({}), 0);
    QVERIFY(!player->errorString().isEmpty());
    QCOMPARE(player->addMedia({QUrl::fromLocalFile(m_dir.filePath("missing"))}), 0);
    const MusicTree tree(m_dir);
    QCOMPARE(player->addMedia({QUrl::fromLocalFile(tree.dir + "/album/notes.txt")}, true), 0);
    QCOMPARE(player->queueLength(), 0);
    QVERIFY(errors.count() >= 1);
    QCOMPARE(player->state(), PlayerController::Stopped);
}

void TestPlayerController::addMediaStaysQuietWhenNothingWasCut() {
    // The cut itself (20 000 files) is tested on the scanner, `test_mediafiles`.
    const MusicTree tree(m_dir);
    const auto player = makeController();
    QCOMPARE(player->addMedia({QUrl::fromLocalFile(tree.dir)}), 3);
    QVERIFY(player->errorString().isEmpty()); // nothing was cut: no warning
}

void TestPlayerController::missingSavedOutputFallsBackWithoutBeingForgotten() {
    pulse::audio::EngineOptions options;
    options.useNullBackend = true;
    options.outputDeviceId = "null:deadbeef"; // what the preferences held, no longer plugged in
    PlayerController player(std::make_unique<pulse::audio::AudioEngine>(options));
    QSignalSpy chosen(&player, &PlayerController::outputDeviceChosen);
    QVERIFY(player.audioAvailable());
    QVERIFY(player.outputFallback());
    QCOMPARE(player.outputDevice(), QString());
    QCOMPARE(chosen.count(), 0); // the preference is not touched by a fallback
    QVERIFY(player.open(QUrl::fromLocalFile(m_short)));

    // Choosing explicitly (here: the default) ends the fallback state.
    QSignalSpy changed(&player, &PlayerController::outputDeviceChanged);
    QVERIFY(player.setOutputDevice(QString()));
    QVERIFY(!player.outputFallback());
    QCOMPARE(chosen.count(), 1);
    QCOMPARE(changed.count(), 1);
}

void TestPlayerController::outputSwitchWithAVanishedFileUnloadsAndReports() {
#ifdef Q_OS_WIN
    QSKIP("Windows does not let a file that is open be deleted");
#endif
    const QString path = writeSilentWav(m_dir, "vanishing.wav", 0.5);
    const auto player = makeController();
    const QString id = player->outputDevices().at(1).toMap().value("id").toString();
    QVERIFY(player->open(QUrl::fromLocalFile(path)));
    QVERIFY(QFile::remove(path));

    QVERIFY(player->setOutputDevice(id)); // the output itself is fine
    QCOMPARE(player->outputDevice(), id);
    QVERIFY(!player->hasMedia()); // but the track could not be reopened
    QVERIFY(player->errorString().contains("vanishing.wav"));
    QCOMPARE(player->state(), PlayerController::Stopped);
    QVERIFY(player->open(QUrl::fromLocalFile(m_short))); // and the player recovers
}

void TestPlayerController::openMediaReadsAPlaylistFile() {
    const MusicTree tree(m_dir);
    const auto player = makeController();
    const QString list = tree.dir + "/mix.m3u8";
    QVERIFY(
        player->savePlaylist(QUrl::fromLocalFile(list), {{tree.dir + "/album/02.wav", {}, -1.0},
                                                         {tree.dir + "/album/01.wav", {}, -1.0}}));

    QVERIFY(player->openMedia({QUrl::fromLocalFile(list)}));
    QCOMPARE(queuePaths(*player),
             (QStringList{tree.dir + "/album/02.wav", tree.dir + "/album/01.wav"}));
    QCOMPARE(player->state(), PlayerController::Playing);
    QCOMPARE(player->source(), tree.dir + "/album/02.wav");

    // Added, it goes to the end and the player carries on.
    QCOMPARE(player->addMedia({QUrl::fromLocalFile(list)}), 2);
    QCOMPARE(player->queueLength(), 4);
    QCOMPARE(player->currentIndex(), 0);
}

void TestPlayerController::aPlaylistWithMissingEntriesPlaysTheRestAndSaysSo() {
    const MusicTree tree(m_dir);
    const auto player = makeController();
    const QString list = tree.dir + "/partial.m3u";
    QFile file(list);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("album/01.wav\ndeleted.mp3\nhttp://radio.example/s\n");
    file.close();

    QVERIFY(player->openMedia({QUrl::fromLocalFile(list)}));
    QCOMPARE(queuePaths(*player), (QStringList{tree.dir + "/album/01.wav"}));
    QVERIFY(player->errorString().contains("2"));

    // Nothing at all to play: the queue is left alone and the player says there is nothing.
    QFile empty(tree.dir + "/gone.m3u");
    QVERIFY(empty.open(QIODevice::WriteOnly));
    empty.write("deleted.mp3\n");
    empty.close();
    QVERIFY(!player->openMedia({QUrl::fromLocalFile(tree.dir + "/gone.m3u")}));
    QCOMPARE(queuePaths(*player), (QStringList{tree.dir + "/album/01.wav"}));
}

void TestPlayerController::restoreTracksFillsTheQueueWithoutLoading() {
    const auto player = makeController();
    QSignalSpy reset(player.get(), &PlayerController::tracksReset);
    player->restoreTracks({m_short, "/not/there/any/more.mp3", m_longer});
    QCOMPARE(reset.count(), 1);
    QCOMPARE(player->queueLength(), 3);
    QVERIFY(!player->hasMedia());
    QCOMPARE(player->state(), PlayerController::Stopped);
    QCOMPARE(player->currentIndex(), -1);
    QCOMPARE(player->trackPaths(), (QStringList{m_short, "/not/there/any/more.mp3", m_longer}));
    QVERIFY(player->errorString().isEmpty());

    // Play starts at the top; the vanished file is skipped when its turn comes.
    player->play();
    QCOMPARE(player->source(), m_short);
    player->next();
    QCOMPARE(player->source(), m_longer);
}

void TestPlayerController::restoreTracksDoesNothingWhileATrackIsLoaded() {
    const auto player = makeController();
    QVERIFY(player->open(QUrl::fromLocalFile(m_short)));
    player->restoreTracks({m_longer});
    QCOMPARE(player->trackPaths(), (QStringList{m_short}));
    const auto idle = makeController();
    idle->restoreTracks({});
    QCOMPARE(idle->queueLength(), 0);
}

void TestPlayerController::savePlaylistWritesTheGivenEntries() {
    const auto player = makeController();
    const QString file = m_dir.filePath("out.m3u8");
    QVERIFY(player->savePlaylist(QUrl::fromLocalFile(file), {{m_short, "Short", 1.0}}));
    QVERIFY(player->errorString().isEmpty());
    QFile written(file);
    QVERIFY(written.open(QIODevice::ReadOnly));
    const QByteArray text = written.readAll();
    QVERIFY(text.startsWith("#EXTM3U\n#EXTINF:1,Short\n"));
    QVERIFY(text.contains(QFileInfo(m_short).fileName().toUtf8()));
}

void TestPlayerController::savePlaylistReportsAFailure() {
    const auto player = makeController();
    QVERIFY(!player->savePlaylist(QUrl::fromLocalFile(m_dir.filePath("no/such/dir/x.m3u8")),
                                  {{m_short, {}, -1.0}}));
    QVERIFY(!player->errorString().isEmpty());
    player->savePlaylist(QUrl("https://example.org/x.m3u8"), {});
    QVERIFY(!player->errorString().isEmpty());
}

QTEST_GUILESS_MAIN(TestPlayerController)
#include "test_playercontroller.moc"

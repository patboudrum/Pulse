#include "audio/AudioEngine.h"
#include "playlist/PlaylistFile.h"
#include "ui/PlayerController.h"
#include "ui/PlaylistPersistence.h"

#include <QFile>
#include <QTemporaryDir>
#include <QUrl>
#include <QtTest>

#include <memory>

using pulse::ui::PlayerController;
using pulse::ui::PlaylistPersistence;

namespace {

std::unique_ptr<PlayerController> makePlayer() {
    pulse::audio::EngineOptions options;
    options.useNullBackend = true;
    return std::make_unique<PlayerController>(std::make_unique<pulse::audio::AudioEngine>(options));
}

QList<QUrl> urls(const QStringList& paths) {
    QList<QUrl> list;
    for (const QString& path : paths) {
        list.append(QUrl::fromLocalFile(path));
    }
    return list;
}

} // namespace

class TestPlaylistPersistence : public QObject {
    Q_OBJECT

private slots:
    void noFileIsAnEmptyList();
    void theListSurvivesARestartMissingFilesIncluded();
    void changesAreWrittenOnceTheyHaveSettled();
    void nothingIsWrittenWhenNothingChanged();
    void restoringIsNotAChangeAndNothingIsPlayed();
    void everyKindOfEditIsKept();
    void anUnreadableFileIsAnEmptyList();
    void theFolderIsCreatedOnDemand();
};

void TestPlaylistPersistence::noFileIsAnEmptyList() {
    QTemporaryDir dir;
    const auto player = makePlayer();
    PlaylistPersistence kept(*player, dir.filePath("playlist.m3u8"));
    kept.restore();
    QCOMPARE(player->queueLength(), 0);
}

void TestPlaylistPersistence::theListSurvivesARestartMissingFilesIncluded() {
    QTemporaryDir dir;
    const QString file = dir.filePath("playlist.m3u8");
    const QStringList tracks{"/music/é/01 a.flac", "/unmounted/disk/b.mp3", dir.filePath("c.wav")};
    {
        const auto player = makePlayer();
        PlaylistPersistence kept(*player, file);
        kept.restore();
        player->enqueue(urls(tracks));
    } // the destructor writes
    QVERIFY(QFile::exists(file));

    const auto player = makePlayer();
    PlaylistPersistence kept(*player, file);
    kept.restore();
    QCOMPARE(player->trackPaths(), tracks); // nothing is dropped because it is not there right now
    kept.flush();
    QCOMPARE(pulse::playlist::readPlaylist(file).files, tracks);
}

void TestPlaylistPersistence::changesAreWrittenOnceTheyHaveSettled() {
    QTemporaryDir dir;
    const QString file = dir.filePath("playlist.m3u8");
    const auto player = makePlayer();
    PlaylistPersistence kept(*player, file);
    kept.restore();
    player->enqueue(urls({"/a/1.mp3"}));
    player->enqueue(urls({"/a/2.mp3"}));
    QVERIFY(!QFile::exists(file)); // not yet: it waits for the edits to stop
    QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(file), 4000);
    QCOMPARE(pulse::playlist::readPlaylist(file).files, (QStringList{"/a/1.mp3", "/a/2.mp3"}));
}

void TestPlaylistPersistence::nothingIsWrittenWhenNothingChanged() {
    QTemporaryDir dir;
    const QString file = dir.filePath("playlist.m3u8");
    {
        const auto player = makePlayer();
        PlaylistPersistence kept(*player, file);
        kept.restore();
        kept.flush();
    }
    QVERIFY(!QFile::exists(file));
}

void TestPlaylistPersistence::restoringIsNotAChangeAndNothingIsPlayed() {
    QTemporaryDir dir;
    const QString file = dir.filePath("playlist.m3u8");
    QVERIFY(pulse::playlist::writePlaylist(file, {{"/a/1.mp3", {}, -1.0}}).ok());
    const QDateTime before = QFileInfo(file).lastModified();
    QTest::qWait(30);
    {
        const auto player = makePlayer();
        PlaylistPersistence kept(*player, file);
        kept.restore();
        QCOMPARE(player->queueLength(), 1);
        QVERIFY(!player->hasMedia());
        QCOMPARE(player->state(), PlayerController::Stopped);
    }
    QCOMPARE(QFileInfo(file).lastModified(), before); // not rewritten
}

void TestPlaylistPersistence::everyKindOfEditIsKept() {
    QTemporaryDir dir;
    const QString file = dir.filePath("playlist.m3u8");
    const auto player = makePlayer();
    PlaylistPersistence kept(*player, file);
    kept.restore();
    player->enqueue(urls({"/a/1.mp3", "/a/2.mp3", "/a/3.mp3"}));
    kept.flush();
    player->removeTracks({0});
    kept.flush();
    QCOMPARE(pulse::playlist::readPlaylist(file).files, (QStringList{"/a/2.mp3", "/a/3.mp3"}));
    QVERIFY(player->reorderTracks({1, 0}));
    kept.flush();
    QCOMPARE(pulse::playlist::readPlaylist(file).files, (QStringList{"/a/3.mp3", "/a/2.mp3"}));
    player->removeTracks({0, 1});
    kept.flush();
    QVERIFY(pulse::playlist::readPlaylist(file).files.isEmpty()); // an emptied list stays empty
}

void TestPlaylistPersistence::anUnreadableFileIsAnEmptyList() {
    QTemporaryDir dir;
    const QString file = dir.filePath("playlist.m3u8"); // a folder where the file should be
    QVERIFY(QDir().mkpath(file));
    const auto player = makePlayer();
    PlaylistPersistence kept(*player, file);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("cannot read"));
    kept.restore();
    QCOMPARE(player->queueLength(), 0);
}

void TestPlaylistPersistence::theFolderIsCreatedOnDemand() {
    QTemporaryDir dir;
    const QString file = dir.filePath("config/PULSE/playlist.m3u8");
    {
        const auto player = makePlayer();
        PlaylistPersistence kept(*player, file);
        kept.restore();
        player->enqueue(urls({"/a/1.mp3"}));
    }
    QVERIFY(QFile::exists(file));
}

QTEST_GUILESS_MAIN(TestPlaylistPersistence)
#include "test_playlistpersistence.moc"

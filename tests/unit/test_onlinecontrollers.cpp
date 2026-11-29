// The online lookup as the Lyrics and Album Art modules use it (phase 9.3): nothing is sent unless
// the user turned it on, a track's own lyrics / cover are looked for first, the answers are kept so
// that a track is asked about once, a track that does not stay loaded asks nothing, and a hidden
// module gives up. The player is the real one on the null audio backend; the "Internet" is a web
// server on this machine (FakeHttpServer).

#include "FakeHttpServer.h"
#include "audio/AudioEngine.h"
#include "cover/CoverStore.h"
#include "online/OnlineCache.h"
#include "online/OnlineClient.h"
#include "ui/LyricsController.h"
#include "ui/OnlineCoverController.h"
#include "ui/PlayerController.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QUrl>
#include <QtTest>

#include <fileref.h>
#include <tag.h>
#include <tstring.h>

using pulse::online::OnlineCache;
using pulse::online::OnlineClient;
using pulse::ui::LyricsController;
using pulse::ui::OnlineCoverController;
using pulse::ui::PlayerController;

namespace {

QString fixture(const char* name) {
    return QString::fromUtf8(PULSE_SOURCE_DIR) + "/tests/data/" + name;
}

const QString kRelease = QStringLiteral("11111111-1111-4111-8111-111111111111");
const QByteArray kLrc = "[00:01.00]One\n[00:03.00]Two\n";

QByteArray pngBytes(QColor color = Qt::red, int size = 64) {
    QImage image(size, size, QImage::Format_RGB32);
    image.fill(color);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return bytes;
}

/// A music server: lyrics for "Queen - Bohemian Rhapsody" (of a track `duration` seconds long), a
/// release and its cover for "Queen - A Night at the Opera". Counts what it was asked.
struct Services {
    explicit Services(double durationSec = 0) : duration(durationSec) {
        QVERIFY(server.start());
        install();
    }

    void install() {
        server.setHandler([this](const FakeRequest& request) {
            FakeResponse r;
            if (request.target.startsWith("/api/search")) {
                ++lyricRequests;
                if (lyricsStatus != 200) {
                    r.status = lyricsStatus;
                    return r;
                }
                if (lyricsHang) {
                    r.hang = true;
                    return r;
                }
                QJsonArray array;
                if (haveLyrics) {
                    QJsonObject o;
                    o["trackName"] = "Bohemian Rhapsody";
                    o["artistName"] = "Queen";
                    o["albumName"] = "A Night at the Opera";
                    o["duration"] = duration;
                    o["syncedLyrics"] =
                        "[00:01.00]Is this the real life\n[00:04.00]Is this just fantasy\n";
                    o["plainLyrics"] = "Is this the real life\nIs this just fantasy\n";
                    array.append(o);
                }
                r.body = QJsonDocument(array).toJson(QJsonDocument::Compact);
            } else if (request.target.startsWith("/ws/2/release/")) {
                ++releaseRequests;
                if (coverHang) {
                    r.hang = true;
                    return r;
                }
                QJsonArray array;
                if (haveRelease) {
                    array.append(QJsonObject{
                        {"id", kRelease}, {"score", 100}, {"title", "A Night at the Opera"}});
                }
                r.body =
                    QJsonDocument(QJsonObject{{"releases", array}}).toJson(QJsonDocument::Compact);
            } else if (request.target.startsWith("/release/")) {
                ++pictureRequests;
                r.contentType = "image/png";
                r.body = picture;
            } else {
                r.status = 404;
            }
            return r;
        });
    }

    pulse::online::Endpoints endpoints() const {
        pulse::online::Endpoints ep;
        ep.lyrics = ep.releases = ep.covers = server.url();
        return ep;
    }

    FakeHttpServer server;
    double duration = 0;
    bool haveLyrics = true;
    int lyricsStatus = 200;
    bool lyricsHang = false;
    bool haveRelease = true;
    bool coverHang = false;
    QByteArray picture = pngBytes(Qt::red, 200);
    int lyricRequests = 0;
    int releaseRequests = 0;
    int pictureRequests = 0;
    [[nodiscard]] int requests() const { return server.count(); }
};

struct Fixture {
    Fixture()
        : services(), client(services.endpoints()), cache(dir.filePath("online")),
          store(dir.filePath("covers")) {
        pulse::audio::EngineOptions options;
        options.useNullBackend = true;
        player = std::make_unique<PlayerController>(
            std::make_unique<pulse::audio::AudioEngine>(options));
        client.setReleaseIntervalMs(0);
        client.setTimeoutMs(3000);
    }
    /// A copy of the fixture in the temporary folder, with the tags given (empty: left out).
    QString track(const QString& name, const QString& title = QStringLiteral("Bohemian Rhapsody"),
                  const QString& artist = QStringLiteral("Queen"),
                  const QString& album = QStringLiteral("A Night at the Opera")) {
        const QString target = dir.filePath(name);
        QFile::remove(target);
        if (!QFile::copy(fixture("sine.flac"), target)) {
            return {};
        }
        QFile(target).setPermissions(QFile::ReadOwner | QFile::WriteOwner);
        TagLib::FileRef file(target.toLocal8Bit().constData());
        if (file.isNull() || file.tag() == nullptr) {
            return {};
        }
        file.tag()->setTitle(TagLib::String(title.toStdString(), TagLib::String::UTF8));
        file.tag()->setArtist(TagLib::String(artist.toStdString(), TagLib::String::UTF8));
        file.tag()->setAlbum(TagLib::String(album.toStdString(), TagLib::String::UTF8));
        return file.save() ? target : QString();
    }
    bool open(const QString& path) { return player->open(QUrl::fromLocalFile(path)); }
    void wire(LyricsController& lyrics) {
        lyrics.setOnlineService(&client, &cache);
        lyrics.setOnlineDelayMs(150);
    }
    void wire(OnlineCoverController& cover) {
        cover.setOnlineService(&client, &cache);
        cover.setOnlineDelayMs(150);
    }

    QTemporaryDir dir;
    Services services;
    OnlineClient client;
    OnlineCache cache;
    pulse::cover::CoverStore store;
    std::unique_ptr<PlayerController> player;
};

} // namespace

class TestOnlineControllers : public QObject {
    Q_OBJECT

private slots:
    // lyrics
    void lyricsAreNotAskedUnlessTurnedOn();
    void lyricsNeedTheServiceToo();
    void lyricsAreFetchedForATrackWithoutAny();
    void ownLyricsComeFirstAndNothingIsAsked();
    void aTrackIsAskedAboutOnce();
    void aTrackThatDoesNotStayAsksNothing();
    void noLyricsOnlineIsNotAskedAgain();
    void aFailureIsAskedAgainWhenTheModuleIsShownAgain();
    void aTrackWithoutTagsIsNotLookedUp();
    void aHiddenModuleGivesUp();
    void turningTheLookupOffDropsWhatCameFromTheNetwork();
    void changingTrackGivesUpTheRequest();
    void lyricsControllerDestroyedWhileAsking();
    // covers
    void coversAreNotAskedUnlessTurnedOn();
    void aTrackWithACoverOfItsOwnAsksNothing();
    void aCoverIsFetchedAndOffered();
    void anAlbumIsAskedAboutOnce();
    void noCoverOnlineIsNotAskedAgain();
    void anUnusablePictureIsAFailureNotKept();
    void aTrimmedThumbnailIsFetchedAgain();
    void aTrackWithoutAnAlbumIsNotLookedUp();
    void aHiddenCoverModuleGivesUp();
    void turningCoversOffDropsTheOnlineCover();
    void coverControllerDestroyedWhileAsking();
};

// ---- lyrics
// -----------------------------------------------------------------------------------------

void TestOnlineControllers::lyricsAreNotAskedUnlessTurnedOn() {
    Fixture f;
    const QString track = f.track("a.flac");
    LyricsController lyrics(*f.player);
    f.wire(lyrics);
    QVERIFY(!lyrics.onlineEnabled()); // off by default
    lyrics.setEnabled(true);
    QVERIFY(f.open(track));
    QTRY_VERIFY(!lyrics.loading());
    QTest::qWait(500);
    QVERIFY(!lyrics.found());
    QCOMPARE(lyrics.onlineState(), QString());
    QCOMPARE(f.services.requests(), 0);
    QCOMPARE(f.client.requestsSent(), 0);
}

void TestOnlineControllers::lyricsNeedTheServiceToo() {
    Fixture f;
    const QString track = f.track("a.flac");
    LyricsController lyrics(*f.player); // no service given
    lyrics.setOnlineEnabled(true);
    lyrics.setEnabled(true);
    QVERIFY(f.open(track));
    QTRY_VERIFY(!lyrics.loading());
    QTest::qWait(300);
    QCOMPARE(lyrics.onlineState(), QString());
    QCOMPARE(f.services.requests(), 0);
}

void TestOnlineControllers::lyricsAreFetchedForATrackWithoutAny() {
    Fixture f;
    const QString track = f.track("a.flac");
    QVERIFY(f.open(track));
    f.services.duration = f.player->duration();
    LyricsController lyrics(*f.player);
    f.wire(lyrics);
    lyrics.setOnlineEnabled(true);
    lyrics.setEnabled(true);
    QTRY_COMPARE(lyrics.onlineState(), QStringLiteral("searching"));
    QVERIFY(!lyrics.found());
    QTRY_VERIFY(lyrics.found());
    QCOMPARE(lyrics.source(), QStringLiteral("online"));
    QVERIFY(lyrics.synced());
    QCOMPARE(lyrics.count(), 2);
    QCOMPARE(lyrics.onlineState(), QString());
    // what was sent: the title and the artist, nothing of the file or the folder
    QCOMPARE(f.services.requests(), 1);
    const QByteArray target = f.services.server.requests().at(0).target;
    QVERIFY(target.contains("track_name=Bohemian%20Rhapsody"));
    QVERIFY(target.contains("artist_name=Queen"));
    QVERIFY(!target.contains("flac"));
    QVERIFY(!target.contains(QFileInfo(track).absolutePath().toUtf8()));
    // and the line being sung follows the player as for local lyrics
    QCOMPARE(lyrics.activeLine(), -1);
    f.player->seek(2.0);
    QTRY_COMPARE(lyrics.activeLine(), 0);
}

void TestOnlineControllers::ownLyricsComeFirstAndNothingIsAsked() {
    Fixture f;
    const QString track = f.track("a.flac");
    QFile lrc(f.dir.filePath("a.lrc"));
    QVERIFY(lrc.open(QIODevice::WriteOnly));
    lrc.write(kLrc);
    lrc.close();
    QVERIFY(f.open(track));
    LyricsController lyrics(*f.player);
    f.wire(lyrics);
    lyrics.setOnlineEnabled(true);
    lyrics.setEnabled(true);
    QTRY_VERIFY(lyrics.found());
    QCOMPARE(lyrics.source(), QStringLiteral("lrc"));
    QCOMPARE(lyrics.onlineState(), QString());
    QTest::qWait(500);
    QCOMPARE(f.services.requests(), 0);
    QCOMPARE(lyrics.source(), QStringLiteral("lrc"));
}

void TestOnlineControllers::aTrackIsAskedAboutOnce() {
    Fixture f;
    const QString track = f.track("a.flac");
    QVERIFY(f.open(track));
    f.services.duration = f.player->duration();
    {
        LyricsController lyrics(*f.player);
        f.wire(lyrics);
        lyrics.setOnlineEnabled(true);
        lyrics.setEnabled(true);
        QTRY_VERIFY(lyrics.found());
    }
    QCOMPARE(f.services.lyricRequests, 1);
    // another session: the answer is on the disk
    LyricsController again(*f.player);
    f.wire(again);
    again.setOnlineEnabled(true);
    again.setEnabled(true);
    QTRY_VERIFY(again.found());
    QCOMPARE(again.source(), QStringLiteral("online"));
    QCOMPARE(again.onlineState(), QString());
    QTest::qWait(400);
    QCOMPARE(f.services.lyricRequests, 1);
    // and the same through reload()
    again.reload();
    QTRY_VERIFY(again.found());
    QCOMPARE(f.services.lyricRequests, 1);
}

void TestOnlineControllers::aTrackThatDoesNotStayAsksNothing() {
    Fixture f;
    const QString a = f.track("a.flac", "Song A", "Band A");
    const QString b = f.track("b.flac", "Song B", "Band B");
    const QString c = f.track("c.flac", "Bohemian Rhapsody", "Queen");
    QVERIFY(f.open(a));
    f.services.duration = f.player->duration();
    LyricsController lyrics(*f.player);
    f.wire(lyrics);
    lyrics.setOnlineDelayMs(400);
    lyrics.setOnlineEnabled(true);
    lyrics.setEnabled(true);
    QTRY_COMPARE(lyrics.onlineState(), QStringLiteral("searching"));
    QTest::qWait(100);
    QVERIFY(f.open(b)); // skipped through
    QTRY_COMPARE(lyrics.onlineState(), QStringLiteral("searching"));
    QTest::qWait(100);
    QVERIFY(f.open(c)); // this one stays
    QTRY_VERIFY(lyrics.found());
    QCOMPARE(f.services.requests(), 1); // only the last was asked about
    QVERIFY(f.services.server.requests().at(0).target.contains("artist_name=Queen"));
}

void TestOnlineControllers::noLyricsOnlineIsNotAskedAgain() {
    Fixture f;
    f.services.haveLyrics = false;
    const QString track = f.track("a.flac");
    QVERIFY(f.open(track));
    LyricsController lyrics(*f.player);
    f.wire(lyrics);
    lyrics.setOnlineEnabled(true);
    lyrics.setEnabled(true);
    QTRY_COMPARE(lyrics.onlineState(), QStringLiteral("notfound"));
    QVERIFY(!lyrics.found());
    QCOMPARE(f.services.lyricRequests, 1);
    // shown again, reloaded, in another session: the answer "none" is remembered
    lyrics.setEnabled(false);
    lyrics.setEnabled(true);
    QTRY_COMPARE(lyrics.onlineState(), QStringLiteral("notfound"));
    lyrics.reload();
    QTRY_COMPARE(lyrics.onlineState(), QStringLiteral("notfound"));
    LyricsController other(*f.player);
    f.wire(other);
    other.setOnlineEnabled(true);
    other.setEnabled(true);
    QTRY_COMPARE(other.onlineState(), QStringLiteral("notfound"));
    QTest::qWait(400);
    QCOMPARE(f.services.lyricRequests, 1);
}

void TestOnlineControllers::aFailureIsAskedAgainWhenTheModuleIsShownAgain() {
    Fixture f;
    f.services.lyricsStatus = 503;
    const QString track = f.track("a.flac");
    QVERIFY(f.open(track));
    f.services.duration = f.player->duration();
    LyricsController lyrics(*f.player);
    f.wire(lyrics);
    lyrics.setOnlineEnabled(true);
    lyrics.setEnabled(true);
    QTRY_COMPARE(lyrics.onlineState(), QStringLiteral("failed"));
    QVERIFY(!lyrics.found());
    QCOMPARE(f.services.lyricRequests, 1);
    // the failure was not kept: the next time it is tried again
    f.services.lyricsStatus = 200;
    lyrics.setEnabled(false);
    lyrics.setEnabled(true);
    QTRY_VERIFY(lyrics.found());
    QCOMPARE(f.services.lyricRequests, 2);
}

void TestOnlineControllers::aTrackWithoutTagsIsNotLookedUp() {
    Fixture f;
    const QString track = f.track("a.flac", "", "", "");
    QVERIFY(f.open(track));
    LyricsController lyrics(*f.player);
    f.wire(lyrics);
    lyrics.setOnlineEnabled(true);
    lyrics.setEnabled(true);
    QTRY_COMPARE(lyrics.onlineState(), QStringLiteral("untagged"));
    QTest::qWait(400);
    QCOMPARE(f.services.requests(), 0); // the file's name is never made into a search
    // a title alone is not enough either
    const QString titled = f.track("b.flac", "Bohemian Rhapsody", "", "");
    QVERIFY(f.open(titled));
    QTRY_COMPARE(lyrics.onlineState(), QStringLiteral("untagged"));
    QTest::qWait(300);
    QCOMPARE(f.services.requests(), 0);
}

void TestOnlineControllers::aHiddenModuleGivesUp() {
    Fixture f;
    const QString track = f.track("a.flac");
    QVERIFY(f.open(track));
    f.services.duration = f.player->duration();
    LyricsController lyrics(*f.player);
    f.wire(lyrics);
    lyrics.setOnlineDelayMs(400);
    lyrics.setOnlineEnabled(true);
    lyrics.setEnabled(true);
    QTRY_COMPARE(lyrics.onlineState(), QStringLiteral("searching"));
    lyrics.setEnabled(false); // before the delay is over
    QCOMPARE(lyrics.onlineState(), QString());
    QTest::qWait(700);
    QCOMPARE(f.services.requests(), 0);
    QVERIFY(!lyrics.found());
    // shown again: it starts again
    lyrics.setEnabled(true);
    QTRY_VERIFY(lyrics.found());
    QCOMPARE(f.services.requests(), 1);

    // hidden while the request is on its way: it is given up, nothing arrives
    LyricsController other(*f.player);
    OnlineCache emptyCache(f.dir.filePath("other"));
    other.setOnlineService(&f.client, &emptyCache);
    other.setOnlineDelayMs(0);
    f.services.lyricsHang = true;
    other.setOnlineEnabled(true);
    other.setEnabled(true);
    QTRY_COMPARE(f.services.lyricRequests, 2);
    other.setEnabled(false);
    QTRY_COMPARE(f.client.pending(), 0);
    QVERIFY(!other.found());
}

void TestOnlineControllers::turningTheLookupOffDropsWhatCameFromTheNetwork() {
    Fixture f;
    const QString track = f.track("a.flac");
    QVERIFY(f.open(track));
    f.services.duration = f.player->duration();
    LyricsController lyrics(*f.player);
    f.wire(lyrics);
    lyrics.setOnlineEnabled(true);
    lyrics.setEnabled(true);
    QTRY_VERIFY(lyrics.found());
    QSignalSpy enabled(&lyrics, &LyricsController::onlineEnabledChanged);
    lyrics.setOnlineEnabled(false);
    QCOMPARE(enabled.count(), 1);
    QTRY_VERIFY(!lyrics.loading());
    QVERIFY(!lyrics.found()); // the cached answer is not used either: off is off
    QCOMPARE(lyrics.onlineState(), QString());
    QTest::qWait(300);
    QCOMPARE(f.services.lyricRequests, 1);
    lyrics.setOnlineEnabled(false); // no change, no signal
    QCOMPARE(enabled.count(), 1);
    // on again: the kept answer comes back, no new request
    lyrics.setOnlineEnabled(true);
    QTRY_VERIFY(lyrics.found());
    QCOMPARE(f.services.lyricRequests, 1);
}

void TestOnlineControllers::changingTrackGivesUpTheRequest() {
    Fixture f;
    f.services.lyricsHang = true;
    const QString a = f.track("a.flac");
    const QString b = f.track("b.flac", "Other", "Someone");
    QVERIFY(f.open(a));
    LyricsController lyrics(*f.player);
    f.wire(lyrics);
    lyrics.setOnlineDelayMs(0);
    lyrics.setOnlineEnabled(true);
    lyrics.setEnabled(true);
    QTRY_COMPARE(f.services.lyricRequests, 1);
    QCOMPARE(f.client.pending(), 1);
    f.services.lyricsHang = false;
    QVERIFY(f.open(b));
    QTRY_COMPARE(f.services.lyricRequests, 2); // the new track's own question
    QCOMPARE(f.client.pending() <= 1, true);   // the first was given up
    // (the server answers with Queen's lyrics, which are not "Other" by "Someone": not taken)
    QTRY_COMPARE(lyrics.onlineState(), QStringLiteral("notfound"));
    QVERIFY(!lyrics.found());
    QCOMPARE(f.client.pending(), 0);
}

void TestOnlineControllers::lyricsControllerDestroyedWhileAsking() {
    for (int i = 0; i < 20; ++i) {
        Fixture f;
        f.services.lyricsHang = true;
        const QString track = f.track("a.flac");
        QVERIFY(f.open(track));
        auto lyrics = std::make_unique<LyricsController>(*f.player);
        f.wire(*lyrics);
        lyrics->setOnlineDelayMs(0);
        lyrics->setOnlineEnabled(true);
        lyrics->setEnabled(true);
        QTRY_COMPARE(f.services.lyricRequests, 1);
        lyrics.reset();
        QCOMPARE(f.client.pending(), 0);
    }
}

// ---- covers
// -----------------------------------------------------------------------------------------

void TestOnlineControllers::coversAreNotAskedUnlessTurnedOn() {
    Fixture f;
    const QString track = f.track("a.flac");
    QVERIFY(f.open(track));
    OnlineCoverController cover(*f.player, f.store);
    f.wire(cover);
    QVERIFY(!cover.onlineEnabled());
    cover.setEnabled(true);
    QTest::qWait(500);
    QCOMPARE(cover.state(), QString());
    QVERIFY(cover.url().isEmpty());
    QCOMPARE(f.services.requests(), 0);
    // turned on but no view looking: nothing either
    cover.setEnabled(false);
    cover.setOnlineEnabled(true);
    QTest::qWait(400);
    QCOMPARE(f.services.requests(), 0);
    QCOMPARE(f.client.requestsSent(), 0);
}

void TestOnlineControllers::aTrackWithACoverOfItsOwnAsksNothing() {
    Fixture f;
    const QString track = f.track("a.flac");
    QVERIFY(QFile::copy(
        QStringLiteral("%1/tests/qml/cover-red.png").arg(QString::fromUtf8(PULSE_SOURCE_DIR)),
        f.dir.filePath("cover.png")));
    QVERIFY(f.open(track));
    OnlineCoverController cover(*f.player, f.store);
    f.wire(cover);
    cover.setOnlineEnabled(true);
    cover.setEnabled(true);
    QTest::qWait(600);
    QCOMPARE(cover.state(), QString());
    QVERIFY(cover.url().isEmpty());
    QCOMPARE(f.services.requests(), 0);
}

void TestOnlineControllers::aCoverIsFetchedAndOffered() {
    Fixture f;
    const QString track = f.track("a.flac");
    QVERIFY(f.open(track));
    OnlineCoverController cover(*f.player, f.store);
    f.wire(cover);
    QSignalSpy changed(&cover, &OnlineCoverController::changed);
    cover.setOnlineEnabled(true);
    cover.setEnabled(true);
    QTRY_COMPARE(cover.state(), QStringLiteral("searching"));
    QVERIFY(cover.url().isEmpty());
    QTRY_VERIFY(!cover.url().isEmpty());
    QCOMPARE(cover.state(), QString());
    const QUrl url(cover.url());
    QVERIFY(url.isLocalFile());
    QVERIFY(QFileInfo::exists(url.toLocalFile()));
    QVERIFY(url.toLocalFile().startsWith(f.store.directory()));
    QVERIFY(!QImage(url.toLocalFile()).isNull());
    // what was sent: the album and the artist; then a release id
    QCOMPARE(f.services.releaseRequests, 1);
    QCOMPARE(f.services.pictureRequests, 1);
    const QByteArray search = f.services.server.requests().at(0).target;
    QVERIFY(search.contains("Night%20at%20the%20Opera"));
    // (the fixture has an album artist: the cover is the album's, so it is the one asked with)
    QVERIFY2(search.contains("Test%20Album%20Artist"), search.constData());
    QVERIFY(!search.contains("Bohemian")); // not the title
    QVERIFY(!search.contains("flac"));
    QVERIFY(f.services.server.requests().at(1).target.contains(kRelease.toLatin1()));
    QVERIFY(changed.count() >= 2);
}

void TestOnlineControllers::anAlbumIsAskedAboutOnce() {
    Fixture f;
    const QString first = f.track("a.flac", "Bohemian Rhapsody");
    const QString second = f.track("b.flac", "Love of My Life"); // same album
    QVERIFY(f.open(first));
    QString thumb;
    {
        OnlineCoverController cover(*f.player, f.store);
        f.wire(cover);
        cover.setOnlineEnabled(true);
        cover.setEnabled(true);
        QTRY_VERIFY(!cover.url().isEmpty());
        thumb = cover.url();
    }
    QCOMPARE(f.services.releaseRequests, 1);
    // the next track of the album, in another session: the kept answer is used
    QVERIFY(f.open(second));
    OnlineCoverController again(*f.player, f.store);
    f.wire(again);
    again.setOnlineEnabled(true);
    again.setEnabled(true);
    QTRY_COMPARE(again.url(), thumb);
    QTest::qWait(400);
    QCOMPARE(f.services.releaseRequests, 1);
    QCOMPARE(f.services.pictureRequests, 1);
}

void TestOnlineControllers::noCoverOnlineIsNotAskedAgain() {
    Fixture f;
    f.services.haveRelease = false;
    const QString track = f.track("a.flac");
    QVERIFY(f.open(track));
    OnlineCoverController cover(*f.player, f.store);
    f.wire(cover);
    cover.setOnlineEnabled(true);
    cover.setEnabled(true);
    QTRY_COMPARE(cover.state(), QStringLiteral("notfound"));
    QVERIFY(cover.url().isEmpty());
    QCOMPARE(f.services.releaseRequests, 1);
    cover.setEnabled(false);
    cover.setEnabled(true);
    QTRY_COMPARE(cover.state(), QStringLiteral("notfound"));
    QTest::qWait(300);
    QCOMPARE(f.services.releaseRequests, 1);
}

void TestOnlineControllers::anUnusablePictureIsAFailureNotKept() {
    Fixture f;
    f.services.picture = "this is not a picture";
    const QString track = f.track("a.flac");
    QVERIFY(f.open(track));
    OnlineCoverController cover(*f.player, f.store);
    f.wire(cover);
    cover.setOnlineEnabled(true);
    cover.setEnabled(true);
    QTRY_COMPARE(cover.state(), QStringLiteral("failed"));
    QVERIFY(cover.url().isEmpty());
    // not kept: shown again, it is asked again, and works now
    f.services.picture = pngBytes(Qt::blue, 120);
    cover.setEnabled(false);
    cover.setEnabled(true);
    QTRY_VERIFY(!cover.url().isEmpty());
    QCOMPARE(f.services.pictureRequests, 2);
}

void TestOnlineControllers::aTrimmedThumbnailIsFetchedAgain() {
    Fixture f;
    const QString track = f.track("a.flac");
    QVERIFY(f.open(track));
    QString file;
    {
        OnlineCoverController cover(*f.player, f.store);
        f.wire(cover);
        cover.setOnlineEnabled(true);
        cover.setEnabled(true);
        QTRY_VERIFY(!cover.url().isEmpty());
        file = QUrl(cover.url()).toLocalFile();
    }
    QVERIFY(QFile::remove(file)); // the cover cache was trimmed
    OnlineCoverController again(*f.player, f.store);
    f.wire(again);
    again.setOnlineEnabled(true);
    again.setEnabled(true);
    QTRY_VERIFY(!again.url().isEmpty());
    QCOMPARE(f.services.releaseRequests, 2);
    QVERIFY(QFileInfo::exists(QUrl(again.url()).toLocalFile()));
}

void TestOnlineControllers::aTrackWithoutAnAlbumIsNotLookedUp() {
    Fixture f;
    const QString track = f.track("a.flac", "Bohemian Rhapsody", "Queen", "");
    QVERIFY(f.open(track));
    OnlineCoverController cover(*f.player, f.store);
    f.wire(cover);
    cover.setOnlineEnabled(true);
    cover.setEnabled(true);
    QTRY_COMPARE(cover.state(), QStringLiteral("untagged"));
    QTest::qWait(400);
    QCOMPARE(f.services.requests(), 0);
}

void TestOnlineControllers::aHiddenCoverModuleGivesUp() {
    Fixture f;
    const QString track = f.track("a.flac");
    QVERIFY(f.open(track));
    OnlineCoverController cover(*f.player, f.store);
    f.wire(cover);
    cover.setOnlineDelayMs(400);
    cover.setOnlineEnabled(true);
    cover.setEnabled(true);
    QTRY_COMPARE(cover.state(), QStringLiteral("searching"));
    cover.setEnabled(false);
    QCOMPARE(cover.state(), QString());
    QTest::qWait(700);
    QCOMPARE(f.services.requests(), 0);
    // while the request is on its way
    f.services.coverHang = true;
    cover.setOnlineDelayMs(0);
    cover.setEnabled(true);
    QTRY_COMPARE(f.services.releaseRequests, 1);
    cover.setEnabled(false);
    QTRY_COMPARE(f.client.pending(), 0);
    QVERIFY(cover.url().isEmpty());
}

void TestOnlineControllers::turningCoversOffDropsTheOnlineCover() {
    Fixture f;
    const QString track = f.track("a.flac");
    QVERIFY(f.open(track));
    OnlineCoverController cover(*f.player, f.store);
    f.wire(cover);
    cover.setOnlineEnabled(true);
    cover.setEnabled(true);
    QTRY_VERIFY(!cover.url().isEmpty());
    cover.setOnlineEnabled(false);
    QVERIFY(cover.url().isEmpty());
    QCOMPARE(cover.state(), QString());
    QTest::qWait(300);
    QCOMPARE(f.services.releaseRequests, 1);
    // the track changes while it is off: still nothing
    const QString other = f.track("b.flac", "Other", "Someone", "Another Album");
    QVERIFY(f.open(other));
    QTest::qWait(400);
    QCOMPARE(f.services.releaseRequests, 1);
}

void TestOnlineControllers::coverControllerDestroyedWhileAsking() {
    for (int i = 0; i < 20; ++i) {
        Fixture f;
        f.services.coverHang = true;
        const QString track = f.track("a.flac");
        QVERIFY(f.open(track));
        auto cover = std::make_unique<OnlineCoverController>(*f.player, f.store);
        f.wire(*cover);
        cover->setOnlineDelayMs(0);
        cover->setOnlineEnabled(true);
        cover->setEnabled(true);
        QTRY_COMPARE(f.services.releaseRequests, 1);
        cover.reset();
        QCOMPARE(f.client.pending(), 0);
    }
}

QTEST_MAIN(TestOnlineControllers)
#include "test_onlinecontrollers.moc"

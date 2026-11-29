// The online lookup (phase 9.3), without ever touching the Internet: what is asked (the URLs, the
// headers), how the answers are read (a search is fuzzy, a server may send anything), the cache of
// the answers, and the client against a web server on this machine (limits, redirects, timeouts,
// cancellation, the spacing of MusicBrainz requests).

#include "FakeHttpServer.h"
#include "online/OnlineCache.h"
#include "online/OnlineClient.h"
#include "online/OnlineLookup.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QUrlQuery>
#include <QtTest>

using namespace pulse::online;

namespace {

TrackQuery queenQuery() {
    TrackQuery q;
    q.title = QStringLiteral("Bohemian Rhapsody");
    q.artist = QStringLiteral("Queen");
    q.album = QStringLiteral("A Night at the Opera");
    q.durationSec = 354.0;
    return q;
}

QJsonObject entry(const QString& track, const QString& artist, const QString& album,
                  double duration, const QString& synced, const QString& plain,
                  bool instrumental = false) {
    QJsonObject o;
    o["trackName"] = track;
    o["artistName"] = artist;
    o["albumName"] = album;
    o["duration"] = duration;
    o["instrumental"] = instrumental;
    o["syncedLyrics"] = synced.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(synced);
    o["plainLyrics"] = plain.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(plain);
    return o;
}

QByteArray json(const QJsonArray& a) {
    return QJsonDocument(a).toJson(QJsonDocument::Compact);
}

const QString kSynced =
    QStringLiteral("[00:01.00]Is this the real life\n[00:04.00]Is this just fantasy\n");
const QString kPlain = QStringLiteral("Is this the real life\nIs this just fantasy\n");
const QString kRelease1 = QStringLiteral("11111111-1111-4111-8111-111111111111");
const QString kRelease2 = QStringLiteral("22222222-2222-4222-8222-222222222222");

QByteArray releases(const QList<QPair<QString, int>>& list,
                    const QString& title = QStringLiteral("A Night at the Opera")) {
    QJsonArray array;
    for (const auto& [id, score] : list) {
        QJsonObject o;
        o["id"] = id;
        o["score"] = score;
        o["title"] = title;
        array.append(o);
    }
    return QJsonDocument(QJsonObject{{"releases", array}}).toJson(QJsonDocument::Compact);
}

} // namespace

class TestOnline : public QObject {
    Q_OBJECT

private slots:
    // what is asked
    void aQueryIsTidied();
    void whatCanBeSearched();
    void keysIgnoreCaseAccentsAndSpacing();
    void theLyricsUrlCarriesTheTitleAndTheArtistOnly();
    void specialCharactersAreEncoded();
    void theReleaseSearchIsAQuotedQuery();
    void theCoverUrlNeedsARealReleaseId();
    void theUserAgentSaysWhoAsksAndNothingMore();
    // how the answers are read
    void theSyncedLyricsOfTheSameTrackAreTaken();
    void plainLyricsWhenThereAreNoSyncedOnes();
    void anotherRecordingIsNotTaken();
    void anotherSongIsNotTaken();
    void instrumentalsAndEmptyEntriesAreSkipped();
    void noMatchIsNotFoundAndRubbishIsFailed();
    void aHugeAnswerIsRefused();
    void theBestReleasesComeFirst();
    void aReleaseSearchThatIsNotOneIsFailed();
    // the cache
    void lyricsAreKeptForGood();
    void notFoundIsKeptForAWhile();
    void aFailureIsNotKept();
    void aDamagedEntryIsNoEntry();
    void coverEntries();
    void aThumbnailNameIsNeverAPath();
    void trimDeletesTheOldest();
    // the client
    void lyricsFromAServer();
    void whatIsSentIsTheSearchAndAUserAgent();
    void aServerWithNoMatchIsNotFound();
    void serverErrorsAndRubbishFail();
    void aHugeBodyFails();
    void aStuckServerTimesOut();
    void noServerFails();
    void aRequestThatCannotBeSearchedSendsNothing();
    void cancelledRequestsStaySilent();
    void aRedirectIsFollowedForTheCover();
    void aCoverFromTheFirstReleaseThatHasOne();
    void noReleaseMeansNoCover();
    void aCoverIsNotFoundWhenNoReleaseHasOne();
    void musicBrainzIsAskedOneRequestAtATime();
    void destroyedWithARequestInFlight();
};

// ---- what is asked
// -----------------------------------------------------------------------------------------

void TestOnline::aQueryIsTidied() {
    TrackQuery q;
    q.title = QStringLiteral("  Hello \t  World  ");
    q.artist = QString(500, QLatin1Char('x'));
    q.durationSec = -3;
    const TrackQuery n = normalized(q);
    QCOMPARE(n.title, QStringLiteral("Hello World"));
    QCOMPARE(n.artist.size(), kMaxFieldLength);
    QCOMPARE(n.durationSec, 0.0);
    q.durationSec = std::nan("");
    QCOMPARE(normalized(q).durationSec, 0.0);
}

void TestOnline::whatCanBeSearched() {
    TrackQuery q;
    QVERIFY(!canSearchLyrics(q));
    QVERIFY(!canSearchCover(q));
    q.title = QStringLiteral("Song");
    QVERIFY(!canSearchLyrics(q)); // no artist
    q.artist = QStringLiteral("Band");
    QVERIFY(canSearchLyrics(q));
    QVERIFY(!canSearchCover(q)); // no album
    q.album = QStringLiteral("Record");
    QVERIFY(canSearchCover(q));
    q.title.clear();
    QVERIFY(!canSearchLyrics(q));
    QVERIFY(canSearchCover(q)); // a cover does not need the title
    q.artist.clear();
    QVERIFY(!canSearchCover(q));
    q.albumArtist = QStringLiteral("Various Artists");
    QVERIFY(canSearchCover(q)); // the album's artist will do
    TrackQuery blank;
    blank.title = QStringLiteral("   ");
    blank.artist = QStringLiteral("  ");
    QVERIFY(!canSearchLyrics(blank));
}

void TestOnline::keysIgnoreCaseAccentsAndSpacing() {
    TrackQuery a = queenQuery();
    TrackQuery b = a;
    b.title = QStringLiteral("  bohemian   RHAPSODY ");
    b.artist = QStringLiteral("QUEEN");
    QCOMPARE(lyricsKey(a), lyricsKey(b));
    QCOMPARE(coverKey(a), coverKey(b));
    TrackQuery c;
    c.artist = QStringLiteral("Beyoncé");
    c.title = QStringLiteral("x");
    TrackQuery d = c;
    d.artist = QStringLiteral("beyonce");
    QCOMPARE(lyricsKey(c), lyricsKey(d));
    // another track, another key
    b.title = QStringLiteral("Other");
    QVERIFY(lyricsKey(a) != lyricsKey(b));
    QCOMPARE(coverKey(a), coverKey(b)); // same album
    // the cover is the album artist's when there is one
    TrackQuery e = a;
    e.albumArtist = QStringLiteral("Someone Else");
    QVERIFY(coverKey(a) != coverKey(e));
    // the digest is a safe file-name part
    const QString digested = digest(lyricsKey(a));
    QCOMPARE(digested.size(), 40);
    QVERIFY(QRegularExpression(QStringLiteral("^[0-9a-f]+$")).match(digested).hasMatch());
}

void TestOnline::theLyricsUrlCarriesTheTitleAndTheArtistOnly() {
    Endpoints ep;
    TrackQuery q = queenQuery();
    q.albumArtist = QStringLiteral("Secret Album Artist");
    const QUrl url = lyricsSearchUrl(ep, q);
    QCOMPARE(url.scheme(), QStringLiteral("https"));
    QCOMPARE(url.host(), QStringLiteral("lrclib.net"));
    QCOMPARE(url.path(), QStringLiteral("/api/search"));
    const QUrlQuery query(url);
    QCOMPARE(query.queryItems().size(), 2);
    QCOMPARE(query.queryItemValue(QStringLiteral("track_name"), QUrl::FullyDecoded),
             QStringLiteral("Bohemian Rhapsody"));
    QCOMPARE(query.queryItemValue(QStringLiteral("artist_name"), QUrl::FullyDecoded),
             QStringLiteral("Queen"));
    QVERIFY(!url.toString().contains(QStringLiteral("Secret")));
    QVERIFY(!url.toString().contains(QStringLiteral("Opera")));
}

void TestOnline::specialCharactersAreEncoded() {
    TrackQuery q;
    q.title = QStringLiteral("Me & You + Them = #1 100% / \"ok\" café");
    q.artist = QStringLiteral("A?B");
    const QByteArray url = lyricsSearchUrl(Endpoints{}, q).toEncoded();
    // a '+' left as is would be read as a space; '&', '#', '=' and '?' would split the query
    QVERIFY(url.contains("%2B"));
    QVERIFY(url.contains("%26"));
    QVERIFY(url.contains("%23"));
    QVERIFY(url.contains("%3D"));
    QVERIFY(url.contains("%3F"));
    QVERIFY(url.contains("%25"));
    QVERIFY(url.contains("%C3%A9"));
    QCOMPARE(url.count('?'), 1);
    QCOMPARE(url.count('#'), 0);
    QCOMPARE(url.count('&'), 1);
    const QUrlQuery query{QUrl::fromEncoded(url)};
    QCOMPARE(query.queryItemValue(QStringLiteral("track_name"), QUrl::FullyDecoded), q.title);
    QCOMPARE(query.queryItemValue(QStringLiteral("artist_name"), QUrl::FullyDecoded), q.artist);
}

void TestOnline::theReleaseSearchIsAQuotedQuery() {
    TrackQuery q;
    q.album = QStringLiteral("Say \"Hello\" \\ AND artist:evil");
    q.artist = QStringLiteral("Band");
    const QUrl url = releaseSearchUrl(Endpoints{}, q);
    QCOMPARE(url.host(), QStringLiteral("musicbrainz.org"));
    QCOMPARE(url.path(), QStringLiteral("/ws/2/release/"));
    const QUrlQuery query(url);
    QCOMPARE(query.queryItemValue(QStringLiteral("fmt")), QStringLiteral("json"));
    // the album stays inside its quotes: it cannot add a clause to the query
    QCOMPARE(
        query.queryItemValue(QStringLiteral("query"), QUrl::FullyDecoded),
        QStringLiteral("release:\"Say \\\"Hello\\\" \\\\ AND artist:evil\" AND artist:\"Band\""));
    // a compilation is searched by its album artist
    q.albumArtist = QStringLiteral("Various Artists");
    QVERIFY(QUrlQuery(releaseSearchUrl(Endpoints{}, q))
                .queryItemValue(QStringLiteral("query"), QUrl::FullyDecoded)
                .endsWith(QStringLiteral("artist:\"Various Artists\"")));
}

void TestOnline::theCoverUrlNeedsARealReleaseId() {
    const QUrl url = coverUrl(Endpoints{}, kRelease1);
    QCOMPARE(url.host(), QStringLiteral("coverartarchive.org"));
    QCOMPARE(url.path(), QStringLiteral("/release/%1/front-500").arg(kRelease1));
    for (const QString& bad :
         {QString(), QStringLiteral("../../etc/passwd"), QStringLiteral("1111"),
          kRelease1 + QStringLiteral("/../x"), kRelease1.toUpper() + QStringLiteral("zz")}) {
        QVERIFY2(coverUrl(Endpoints{}, bad).isEmpty(), qPrintable(bad));
    }
    // a base URL with a path in it keeps it
    Endpoints ep;
    ep.covers = QUrl(QStringLiteral("http://localhost:1234/base/"));
    QCOMPARE(coverUrl(ep, kRelease1).path(),
             QStringLiteral("/base/release/%1/front-500").arg(kRelease1));
}

void TestOnline::theUserAgentSaysWhoAsksAndNothingMore() {
    const QByteArray agent = userAgent();
    QVERIFY(agent.startsWith("PULSE/"));
    QVERIFY(agent.contains("https://"));
    QVERIFY(!agent.contains('@'));
    QVERIFY(!agent.contains(qgetenv("USER")) || qgetenv("USER").isEmpty());
    QVERIFY(!agent.contains(QSysInfo::machineHostName().toUtf8()) ||
            QSysInfo::machineHostName().size() < 4);
    QVERIFY(!agent.contains('\n'));
}

// ---- how the answers are read
// ---------------------------------------------------------------------------------

void TestOnline::theSyncedLyricsOfTheSameTrackAreTaken() {
    const QByteArray answer = json({
        entry("Bohemian Rhapsody", "Queen", "Greatest Hits", 354, QString(), kPlain),
        entry("Bohemian Rhapsody", "Queen", "A Night at the Opera", 354.4, kSynced, kPlain),
    });
    const LyricsResult r = parseLyricsSearch(answer, queenQuery());
    QCOMPARE(r.status, Status::Ok);
    QVERIFY(r.lyrics.synced);
    QCOMPARE(r.lyrics.source, pulse::lyrics::Source::Online);
    QCOMPARE(r.lyrics.lines.size(), 2);
    QCOMPARE(r.lyrics.lines.at(0).text, QStringLiteral("Is this the real life"));
    QCOMPARE(r.lyrics.lines.at(0).timeMs, qint64(1000));
    QCOMPARE(r.text, kSynced);
    // what the cache keeps reads back the same
    const auto again = lyricsFromText(r.text, true);
    QCOMPARE(again.lines.size(), 2);
    QVERIFY(again.synced);
}

void TestOnline::plainLyricsWhenThereAreNoSyncedOnes() {
    const LyricsResult r = parseLyricsSearch(
        json({entry("bohemian rhapsody", "QUEEN", "x", 354, QString(), kPlain)}), queenQuery());
    QCOMPARE(r.status, Status::Ok);
    QVERIFY(!r.lyrics.synced);
    QCOMPARE(r.lyrics.lines.size(), 2);
    // a "synchronised" text without time stamps is still lyrics
    const LyricsResult odd = parseLyricsSearch(
        json({entry("Bohemian Rhapsody", "Queen", "x", 354, kPlain, QString())}), queenQuery());
    QCOMPARE(odd.status, Status::Ok);
    QVERIFY(!odd.lyrics.synced);
    QCOMPARE(odd.lyrics.lines.size(), 2);
}

void TestOnline::anotherRecordingIsNotTaken() {
    // a live version 40 s longer
    const QByteArray answer =
        json({entry("Bohemian Rhapsody", "Queen", "Live", 394, kSynced, kPlain)});
    QCOMPARE(parseLyricsSearch(answer, queenQuery()).status, Status::NotFound);
    // within the tolerance it is the same recording
    const QByteArray close =
        json({entry("Bohemian Rhapsody", "Queen", "Live", 356.5, kSynced, kPlain)});
    QCOMPARE(parseLyricsSearch(close, queenQuery()).status, Status::Ok);
    // just beyond it
    const QByteArray far = json({entry("Bohemian Rhapsody", "Queen", "Live",
                                       354 + kDurationToleranceSec + 0.5, kSynced, kPlain)});
    QCOMPARE(parseLyricsSearch(far, queenQuery()).status, Status::NotFound);
    // a track of unknown length accepts any
    TrackQuery noLength = queenQuery();
    noLength.durationSec = 0;
    QCOMPARE(parseLyricsSearch(answer, noLength).status, Status::Ok);
}

void TestOnline::anotherSongIsNotTaken() {
    // a fuzzy search returns other songs by the artist, or the same title by another artist
    const QByteArray answer = json({
        entry("Bohemian Rhapsody (Cover)", "Queen", "x", 354, kSynced, kPlain),
        entry("Bohemian Rhapsody", "Not Queen", "x", 354, kSynced, kPlain),
        entry("Killer Queen", "Queen", "x", 354, kSynced, kPlain),
    });
    QCOMPARE(parseLyricsSearch(answer, queenQuery()).status, Status::NotFound);
}

void TestOnline::instrumentalsAndEmptyEntriesAreSkipped() {
    const QByteArray answer = json({
        entry("Bohemian Rhapsody", "Queen", "x", 354, kSynced, kPlain, true), // instrumental
        entry("Bohemian Rhapsody", "Queen", "x", 354, QString(), QString()),  // no text
        entry("Bohemian Rhapsody", "Queen", "x", 354, QStringLiteral("  \n"), QStringLiteral(" ")),
    });
    QCOMPARE(parseLyricsSearch(answer, queenQuery()).status, Status::NotFound);
}

void TestOnline::noMatchIsNotFoundAndRubbishIsFailed() {
    QCOMPARE(parseLyricsSearch("[]", queenQuery()).status, Status::NotFound);
    for (const QByteArray& rubbish :
         {QByteArray(), QByteArray("not json"), QByteArray("{}"), QByteArray("null"),
          QByteArray("42"), QByteArray("{\"statusCode\":404}"),
          QByteArray("[1,2,\"x\",null,[]]")}) {
        const LyricsResult r = parseLyricsSearch(rubbish, queenQuery());
        QVERIFY2(r.status != Status::Ok, rubbish.constData());
    }
    QCOMPARE(parseLyricsSearch("not json", queenQuery()).status, Status::Failed);
    QCOMPARE(parseLyricsSearch("{}", queenQuery()).status, Status::Failed);
    QVERIFY(!parseLyricsSearch("{}", queenQuery()).error.isEmpty());
}

void TestOnline::aHugeAnswerIsRefused() {
    QByteArray huge = "[";
    huge += QByteArray(static_cast<qsizetype>(kMaxJsonBytes) + 10, ' ');
    huge += "]";
    QCOMPARE(parseLyricsSearch(huge, queenQuery()).status, Status::Failed);
    // many results: the first ones are looked at, the rest ignored (not a hang)
    QJsonArray many;
    for (int i = 0; i < 5000; ++i) {
        many.append(entry("Other", "Someone", "x", 100, kSynced, kPlain));
    }
    many.append(entry("Bohemian Rhapsody", "Queen", "x", 354, kSynced, kPlain)); // beyond the limit
    QCOMPARE(parseLyricsSearch(json(many), queenQuery()).status, Status::NotFound);
}

void TestOnline::theBestReleasesComeFirst() {
    bool ok = false;
    QStringList ids =
        parseReleaseSearch(releases({{kRelease1, 85}, {kRelease2, 100}}), queenQuery(), 3, &ok);
    QVERIFY(ok);
    QCOMPARE(ids, (QStringList{kRelease2, kRelease1}));
    // under the score: not taken for the album
    ids = parseReleaseSearch(releases({{kRelease1, kMinReleaseScore - 1}}), queenQuery(), 3, &ok);
    QVERIFY(ok);
    QVERIFY(ids.isEmpty());
    // another title: not the album (the search is fuzzy)
    ids = parseReleaseSearch(
        releases({{kRelease1, 100}}, QStringLiteral("A Night at the Opera (Deluxe)")), queenQuery(),
        3, &ok);
    QVERIFY(ids.isEmpty());
    // case and accents set aside
    ids = parseReleaseSearch(releases({{kRelease1, 100}}, QStringLiteral("a night AT the opéra")),
                             queenQuery(), 3, &ok);
    QCOMPARE(ids.size(), 1);
    // at most the limit; ids that are not ids are dropped; repeats once
    ids = parseReleaseSearch(
        releases(
            {{kRelease1, 100}, {kRelease1, 99}, {QStringLiteral("../x"), 100}, {kRelease2, 90}}),
        queenQuery(), 1, &ok);
    QCOMPARE(ids, (QStringList{kRelease1}));
    ids = parseReleaseSearch(
        releases(
            {{kRelease1, 100}, {kRelease1, 99}, {QStringLiteral("../x"), 100}, {kRelease2, 90}}),
        queenQuery(), 5, &ok);
    QCOMPARE(ids, (QStringList{kRelease1, kRelease2}));
}

void TestOnline::aReleaseSearchThatIsNotOneIsFailed() {
    for (const QByteArray& rubbish :
         {QByteArray(), QByteArray("x"), QByteArray("[]"), QByteArray("{}"),
          QByteArray("{\"releases\":3}"), QByteArray("{\"releases\":{}}")}) {
        bool ok = true;
        QVERIFY(parseReleaseSearch(rubbish, queenQuery(), 3, &ok).isEmpty());
        QVERIFY2(!ok, rubbish.constData());
    }
    bool ok = false;
    QVERIFY(parseReleaseSearch("{\"releases\":[]}", queenQuery(), 3, &ok).isEmpty());
    QVERIFY(ok); // a valid answer with no release: "not found", not an error
}

// ---- the cache
// ---------------------------------------------------------------------------------------------

void TestOnline::lyricsAreKeptForGood() {
    QTemporaryDir dir;
    const OnlineCache cache(dir.filePath("online"));
    QCOMPARE(cache.lyrics(queenQuery()).state, OnlineCache::State::Miss);
    const LyricsResult found = parseLyricsSearch(
        json({entry("Bohemian Rhapsody", "Queen", "x", 354, kSynced, kPlain)}), queenQuery());
    cache.storeLyrics(queenQuery(), found, 1000);
    // a long time after: still there
    const auto entry = cache.lyrics(queenQuery(), 1000 + 10 * 365 * 24 * 3600LL);
    QCOMPARE(entry.state, OnlineCache::State::Found);
    QVERIFY(entry.lyrics.synced);
    QCOMPARE(entry.lyrics.source, pulse::lyrics::Source::Online);
    QCOMPARE(entry.lyrics.lines.size(), 2);
    // another track is not it
    TrackQuery other = queenQuery();
    other.title = QStringLiteral("Other");
    QCOMPARE(cache.lyrics(other).state, OnlineCache::State::Miss);
    // plain lyrics come back plain
    LyricsResult plain = found;
    plain.lyrics = lyricsFromText(kPlain, false);
    plain.text = kPlain;
    cache.storeLyrics(other, plain);
    QVERIFY(!cache.lyrics(other).lyrics.synced);
    QCOMPARE(cache.lyrics(other).lyrics.lines.size(), 2);
}

void TestOnline::notFoundIsKeptForAWhile() {
    QTemporaryDir dir;
    const OnlineCache cache(dir.path());
    LyricsResult none;
    none.status = Status::NotFound;
    cache.storeLyrics(queenQuery(), none, 1000);
    QCOMPARE(cache.lyrics(queenQuery(), 1000 + 60).state, OnlineCache::State::NotFound);
    QCOMPARE(cache.lyrics(queenQuery(), 1000 + OnlineCache::kLyricsNotFoundTtlSec - 1).state,
             OnlineCache::State::NotFound);
    QCOMPARE(cache.lyrics(queenQuery(), 1000 + OnlineCache::kLyricsNotFoundTtlSec + 1).state,
             OnlineCache::State::Miss);
    // a clock that went back is not believed either
    QCOMPARE(cache.lyrics(queenQuery(), 10).state, OnlineCache::State::Miss);
    // a found answer replaces a "not found"
    const LyricsResult found = parseLyricsSearch(
        json({entry("Bohemian Rhapsody", "Queen", "x", 354, kSynced, kPlain)}), queenQuery());
    cache.storeLyrics(queenQuery(), found, 2000);
    QCOMPARE(cache.lyrics(queenQuery(), 2001).state, OnlineCache::State::Found);
}

void TestOnline::aFailureIsNotKept() {
    QTemporaryDir dir;
    const OnlineCache cache(dir.path());
    LyricsResult failed;
    failed.status = Status::Failed;
    cache.storeLyrics(queenQuery(), failed);
    QCOMPARE(QDir(dir.path()).entryList(QDir::Files).size(), 0);
    QCOMPARE(cache.lyrics(queenQuery()).state, OnlineCache::State::Miss);
    // no directory: nothing is kept, nothing breaks
    const OnlineCache nowhere{QString()};
    nowhere.storeLyrics(queenQuery(), failed);
    QCOMPARE(nowhere.lyrics(queenQuery()).state, OnlineCache::State::Miss);
    nowhere.storeCover(queenQuery(), QStringLiteral("a.jpg"));
    QCOMPARE(nowhere.cover(queenQuery()).state, OnlineCache::State::Miss);
}

void TestOnline::aDamagedEntryIsNoEntry() {
    QTemporaryDir dir;
    const OnlineCache cache(dir.path());
    const LyricsResult found = parseLyricsSearch(
        json({entry("Bohemian Rhapsody", "Queen", "x", 354, kSynced, kPlain)}), queenQuery());
    cache.storeLyrics(queenQuery(), found);
    const QString file =
        QDir(dir.path()).entryInfoList({"lyrics-*.json"}, QDir::Files).value(0).absoluteFilePath();
    QVERIFY(!file.isEmpty());
    const auto overwrite = [&file](const QByteArray& bytes) {
        QFile f(file);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(bytes);
    };
    for (const QByteArray& bad : {QByteArray(), QByteArray("garbage"), QByteArray("[]"),
                                  QByteArray("{\"v\":99,\"found\":true,\"text\":\"[00:01.00]x\"}"),
                                  QByteArray("{\"v\":1,\"found\":true,\"text\":\"\"}"),
                                  QByteArray("{\"v\":1,\"found\":true}"),
                                  QByteArray("{\"v\":1,\"found\":false}"), // no time: not believed
                                  QByteArray("{\"v\":1,\"found\":true,\"text\":12}")}) {
        overwrite(bad);
        QCOMPARE(cache.lyrics(queenQuery()).state, OnlineCache::State::Miss);
    }
    overwrite(QByteArray("{\"v\":1,\"found\":true,\"text\":\"") +
              QByteArray(static_cast<qsizetype>(OnlineCache::kMaxEntryBytes) + 10, 'x') + "\"}");
    QCOMPARE(cache.lyrics(queenQuery()).state, OnlineCache::State::Miss);
}

void TestOnline::coverEntries() {
    QTemporaryDir dir;
    const OnlineCache cache(dir.path());
    QCOMPARE(cache.cover(queenQuery()).state, OnlineCache::State::Miss);
    cache.storeCover(queenQuery(), QStringLiteral("0123abcd.jpg"), 1000);
    auto entry = cache.cover(queenQuery(), 1000 + 20LL * 365 * 24 * 3600);
    QCOMPARE(entry.state, OnlineCache::State::Found);
    QCOMPARE(entry.thumb, QStringLiteral("0123abcd.jpg"));
    // the cover is the album's: another track of it finds it
    TrackQuery sibling = queenQuery();
    sibling.title = QStringLiteral("Love of My Life");
    QCOMPARE(cache.cover(sibling).state, OnlineCache::State::Found);
    // "none" is kept for a while
    TrackQuery lost = queenQuery();
    lost.album = QStringLiteral("Unknown Record");
    cache.storeCover(lost, QString(), 1000);
    QCOMPARE(cache.cover(lost, 2000).state, OnlineCache::State::NotFound);
    QCOMPARE(cache.cover(lost, 1000 + OnlineCache::kCoverNotFoundTtlSec + 1).state,
             OnlineCache::State::Miss);
}

void TestOnline::aThumbnailNameIsNeverAPath() {
    QTemporaryDir dir;
    const OnlineCache cache(dir.path());
    for (const QString& bad :
         {QStringLiteral("../../etc/passwd"), QStringLiteral("/etc/passwd"),
          QStringLiteral("a/b.jpg"), QStringLiteral(".hidden.jpg"), QStringLiteral("..")}) {
        cache.storeCover(queenQuery(), bad);
        QVERIFY2(cache.cover(queenQuery()).state != OnlineCache::State::Found, qPrintable(bad));
    }
}

void TestOnline::trimDeletesTheOldest() {
    QTemporaryDir dir;
    const OnlineCache cache(dir.path());
    QVERIFY(cache.trim(0) == 0); // nothing there, nothing to do
    const LyricsResult found = parseLyricsSearch(
        json({entry("Bohemian Rhapsody", "Queen", "x", 354, kSynced, kPlain)}), queenQuery());
    for (int i = 0; i < 5; ++i) {
        TrackQuery q = queenQuery();
        q.title = QStringLiteral("Bohemian Rhapsody %1").arg(i);
        cache.storeLyrics(q, found);
        const QString file = QDir(dir.path())
                                 .entryInfoList({"lyrics-*.json"}, QDir::Files, QDir::Time)
                                 .value(0)
                                 .absoluteFilePath();
        QFile::setPermissions(file, QFile::permissions(file));
        // spread the dates: the first stored is the oldest
        QFile f(file);
        QVERIFY(f.open(QIODevice::ReadWrite));
        QVERIFY(f.setFileTime(QDateTime::currentDateTime().addSecs(-1000 + i * 100),
                              QFileDevice::FileModificationTime));
    }
    const qint64 each = QDir(dir.path()).entryInfoList({"*.json"}, QDir::Files).value(0).size();
    QCOMPARE(QDir(dir.path()).entryList({"*.json"}, QDir::Files).size(), 5);
    QCOMPARE(cache.trim(each * 2 + 1), 3);
    QCOMPARE(QDir(dir.path()).entryList({"*.json"}, QDir::Files).size(), 2);
    // the newest are the ones that stayed
    TrackQuery newest = queenQuery();
    newest.title = QStringLiteral("Bohemian Rhapsody 4");
    QCOMPARE(cache.lyrics(newest).state, OnlineCache::State::Found);
    TrackQuery oldest = queenQuery();
    oldest.title = QStringLiteral("Bohemian Rhapsody 0");
    QCOMPARE(cache.lyrics(oldest).state, OnlineCache::State::Miss);
}

// ---- the client
// --------------------------------------------------------------------------------------------

namespace {

struct Setup {
    Setup() {
        started = server.start(); // (every test goes on to talk to it: a failure shows there)
        endpoints.lyrics = server.url();
        endpoints.releases = server.url();
        endpoints.covers = server.url();
        client = std::make_unique<OnlineClient>(endpoints);
        client->setTimeoutMs(2000);
    }
    FakeHttpServer server;
    bool started = false;
    Endpoints endpoints;
    std::unique_ptr<OnlineClient> client;
};

FakeResponse ok(const QByteArray& body, const QByteArray& type = "application/json") {
    FakeResponse r;
    r.body = body;
    r.contentType = type;
    return r;
}

FakeResponse status(int code) {
    FakeResponse r;
    r.status = code;
    return r;
}

} // namespace

void TestOnline::lyricsFromAServer() {
    Setup s;
    s.server.setHandler([](const FakeRequest&) {
        return ok(json(
            {entry("Bohemian Rhapsody", "Queen", "A Night at the Opera", 354, kSynced, kPlain)}));
    });
    QSignalSpy spy(s.client.get(), &OnlineClient::lyricsReady);
    const quint64 id = s.client->fetchLyrics(queenQuery());
    QVERIFY(id != 0);
    QCOMPARE(s.client->pending(), 1);
    QTRY_COMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toULongLong(), id);
    const auto result = spy.at(0).at(1).value<LyricsResult>();
    QCOMPARE(result.status, Status::Ok);
    QVERIFY(result.lyrics.synced);
    QCOMPARE(result.lyrics.lines.size(), 2);
    QCOMPARE(s.client->pending(), 0);
}

void TestOnline::whatIsSentIsTheSearchAndAUserAgent() {
    Setup s;
    s.server.setHandler([](const FakeRequest&) { return ok("[]"); });
    QSignalSpy spy(s.client.get(), &OnlineClient::lyricsReady);
    TrackQuery q = queenQuery();
    q.albumArtist = QStringLiteral("Secret Album Artist");
    s.client->fetchLyrics(q);
    QTRY_COMPARE(spy.count(), 1);
    QCOMPARE(s.server.count(), 1);
    const FakeRequest& request = s.server.requests().at(0);
    QCOMPARE(request.method, QByteArray("GET"));
    QCOMPARE(request.target.left(11), QByteArray("/api/search"));
    QVERIFY(request.target.contains("track_name=Bohemian%20Rhapsody"));
    QVERIFY(request.target.contains("artist_name=Queen"));
    QVERIFY(!request.target.contains("Secret"));
    QVERIFY(!request.target.contains("Opera"));
    QCOMPARE(request.header("user-agent"), userAgent());
    // nothing that identifies the user: no cookie, no credentials, no referrer, no language
    for (const char* name : {"cookie", "authorization", "referer", "x-forwarded-for", "from"}) {
        QVERIFY2(request.header(name).isEmpty(), name);
    }
    QCOMPARE(request.header("accept-language"), QByteArray("*")); // not the user's language
}

void TestOnline::aServerWithNoMatchIsNotFound() {
    Setup s;
    s.server.setHandler([](const FakeRequest&) { return ok("[]"); });
    QSignalSpy spy(s.client.get(), &OnlineClient::lyricsReady);
    s.client->fetchLyrics(queenQuery());
    QTRY_COMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(1).value<LyricsResult>().status, Status::NotFound);
    s.server.setHandler([](const FakeRequest&) { return status(404); });
    s.client->fetchLyrics(queenQuery());
    QTRY_COMPARE(spy.count(), 2);
    QCOMPARE(spy.at(1).at(1).value<LyricsResult>().status, Status::NotFound);
}

void TestOnline::serverErrorsAndRubbishFail() {
    Setup s;
    QSignalSpy spy(s.client.get(), &OnlineClient::lyricsReady);
    int expected = 0;
    for (const FakeResponse& bad : {status(500), status(503), status(429), status(403), status(204),
                                    ok("<html>captive portal</html>", "text/html"),
                                    ok("{\"statusCode\":400,\"message\":\"x\"}"), ok("")}) {
        s.server.setHandler([bad](const FakeRequest&) { return bad; });
        s.client->fetchLyrics(queenQuery());
        ++expected;
        QTRY_COMPARE(spy.count(), expected);
        const auto result = spy.at(expected - 1).at(1).value<LyricsResult>();
        QCOMPARE(result.status, Status::Failed);
        QVERIFY(!result.error.isEmpty());
    }
}

void TestOnline::aHugeBodyFails() {
    Setup s;
    s.server.setHandler([](const FakeRequest&) {
        return ok(QByteArray("[") + QByteArray(static_cast<qsizetype>(kMaxJsonBytes) * 2, ' ') +
                  "]");
    });
    QSignalSpy spy(s.client.get(), &OnlineClient::lyricsReady);
    s.client->fetchLyrics(queenQuery());
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 10000);
    QCOMPARE(spy.at(0).at(1).value<LyricsResult>().status, Status::Failed);
}

void TestOnline::aStuckServerTimesOut() {
    Setup s;
    s.client->setTimeoutMs(300);
    s.server.setHandler([](const FakeRequest&) {
        FakeResponse r;
        r.hang = true;
        return r;
    });
    QSignalSpy spy(s.client.get(), &OnlineClient::lyricsReady);
    s.client->fetchLyrics(queenQuery());
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 5000);
    QCOMPARE(spy.at(0).at(1).value<LyricsResult>().status, Status::Failed);
}

void TestOnline::noServerFails() {
    // a port nothing listens on
    quint16 port = 0;
    {
        QTcpServer probe;
        QVERIFY(probe.listen(QHostAddress::LocalHost, 0));
        port = probe.serverPort();
    }
    Endpoints ep;
    ep.lyrics = QUrl(QStringLiteral("http://127.0.0.1:%1").arg(port));
    OnlineClient client(ep);
    QSignalSpy spy(&client, &OnlineClient::lyricsReady);
    client.fetchLyrics(queenQuery());
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 5000);
    QCOMPARE(spy.at(0).at(1).value<LyricsResult>().status, Status::Failed);
}

void TestOnline::aRequestThatCannotBeSearchedSendsNothing() {
    Setup s;
    s.server.setHandler([](const FakeRequest&) { return ok("[]"); });
    QSignalSpy lyrics(s.client.get(), &OnlineClient::lyricsReady);
    QSignalSpy covers(s.client.get(), &OnlineClient::coverReady);
    TrackQuery noArtist;
    noArtist.title = QStringLiteral("Song");
    s.client->fetchLyrics(noArtist);
    s.client->fetchCover(noArtist);
    QTRY_COMPARE(lyrics.count(), 1);
    QTRY_COMPARE(covers.count(), 1);
    QCOMPARE(lyrics.at(0).at(1).value<LyricsResult>().status, Status::Failed);
    QCOMPARE(covers.at(0).at(1).value<CoverResult>().status, Status::Failed);
    QTest::qWait(100);
    QCOMPARE(s.server.count(), 0);
    QCOMPARE(s.client->requestsSent(), 0);
}

void TestOnline::cancelledRequestsStaySilent() {
    Setup s;
    s.server.setHandler([](const FakeRequest&) {
        FakeResponse r;
        r.hang = true;
        return r;
    });
    QSignalSpy lyrics(s.client.get(), &OnlineClient::lyricsReady);
    QSignalSpy covers(s.client.get(), &OnlineClient::coverReady);
    const quint64 a = s.client->fetchLyrics(queenQuery());
    const quint64 b = s.client->fetchCover(queenQuery());
    QCOMPARE(s.client->pending(), 2);
    QTRY_VERIFY(s.server.count() >= 1);
    s.client->cancel(a);
    s.client->cancel(b);
    s.client->cancel(b);     // twice: nothing
    s.client->cancel(99999); // unknown: nothing
    QCOMPARE(s.client->pending(), 0);
    QTest::qWait(300);
    QCOMPARE(lyrics.count(), 0);
    QCOMPARE(covers.count(), 0);
    // a cancelled cover that was still waiting for its turn sends nothing
    Setup t;
    t.client->setReleaseIntervalMs(400);
    t.server.setHandler([](const FakeRequest&) { return status(404); });
    QSignalSpy done(t.client.get(), &OnlineClient::coverReady);
    t.client->fetchCover(queenQuery()); // goes at once
    QTRY_COMPARE(done.count(), 1);
    const int before = t.server.count();
    const quint64 waiting = t.client->fetchCover(queenQuery()); // must wait for its turn
    t.client->cancel(waiting);
    QTest::qWait(700);
    QCOMPARE(t.server.count(), before);
    QCOMPARE(done.count(), 1);
}

void TestOnline::aRedirectIsFollowedForTheCover() {
    Setup s;
    s.server.setHandler([](const FakeRequest& request) {
        if (request.target.startsWith("/ws/2/release/")) {
            return ok(releases({{kRelease1, 100}}));
        }
        if (request.target.contains("/front-500")) {
            FakeResponse r = status(307);
            r.headers.insert("Location", "/archive/the-picture.jpg");
            return r;
        }
        if (request.target == "/archive/the-picture.jpg") {
            return ok("PICTURE-BYTES", "image/jpeg");
        }
        return status(404);
    });
    QSignalSpy spy(s.client.get(), &OnlineClient::coverReady);
    s.client->fetchCover(queenQuery());
    QTRY_COMPARE(spy.count(), 1);
    const auto result = spy.at(0).at(1).value<CoverResult>();
    QCOMPARE(result.status, Status::Ok);
    QCOMPARE(result.image, QByteArray("PICTURE-BYTES"));
    QCOMPARE(s.server.count(), 3); // the search, the cover, the picture
    for (const FakeRequest& request : s.server.requests()) {
        QCOMPARE(request.header("user-agent"), userAgent());
        QVERIFY(request.header("cookie").isEmpty());
    }
}

void TestOnline::aCoverFromTheFirstReleaseThatHasOne() {
    Setup s;
    s.client->setReleaseIntervalMs(0);
    s.server.setHandler([](const FakeRequest& request) {
        if (request.target.startsWith("/ws/2/release/")) {
            return ok(releases({{kRelease1, 100}, {kRelease2, 95}}));
        }
        if (request.target.contains(kRelease1.toLatin1())) {
            return status(404); // the best release has no front cover
        }
        if (request.target.contains(kRelease2.toLatin1())) {
            return ok("SECOND-RELEASE-PICTURE", "image/jpeg");
        }
        return status(404);
    });
    QSignalSpy spy(s.client.get(), &OnlineClient::coverReady);
    s.client->fetchCover(queenQuery());
    QTRY_COMPARE(spy.count(), 1);
    const auto result = spy.at(0).at(1).value<CoverResult>();
    QCOMPARE(result.status, Status::Ok);
    QCOMPARE(result.image, QByteArray("SECOND-RELEASE-PICTURE"));
    QCOMPARE(s.server.count(), 3);
}

void TestOnline::noReleaseMeansNoCover() {
    Setup s;
    s.server.setHandler([](const FakeRequest&) { return ok("{\"releases\":[]}"); });
    QSignalSpy spy(s.client.get(), &OnlineClient::coverReady);
    s.client->fetchCover(queenQuery());
    QTRY_COMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(1).value<CoverResult>().status, Status::NotFound);
    QCOMPARE(s.server.count(), 1); // no release: no request to the cover archive

    // a server that answers with rubbish, or with an error, is a failure to retry, not "no cover"
    s.server.setHandler([](const FakeRequest&) { return ok("<html></html>", "text/html"); });
    s.client->setReleaseIntervalMs(0);
    s.client->fetchCover(queenQuery());
    QTRY_COMPARE(spy.count(), 2);
    QCOMPARE(spy.at(1).at(1).value<CoverResult>().status, Status::Failed);
    s.server.setHandler(
        [](const FakeRequest&) { return status(503); }); // MusicBrainz says "too fast"
    s.client->fetchCover(queenQuery());
    QTRY_COMPARE(spy.count(), 3);
    QCOMPARE(spy.at(2).at(1).value<CoverResult>().status, Status::Failed);
}

void TestOnline::aCoverIsNotFoundWhenNoReleaseHasOne() {
    Setup s;
    s.client->setReleaseIntervalMs(0);
    s.server.setHandler([](const FakeRequest& request) {
        if (request.target.startsWith("/ws/2/release/")) {
            return ok(releases({{kRelease1, 100}, {kRelease2, 95}}));
        }
        return status(404);
    });
    QSignalSpy spy(s.client.get(), &OnlineClient::coverReady);
    s.client->fetchCover(queenQuery());
    QTRY_COMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(1).value<CoverResult>().status, Status::NotFound);
    // a picture that is too big is refused (a failure: not the same as no cover)
    s.server.setHandler([](const FakeRequest& request) {
        if (request.target.startsWith("/ws/2/release/")) {
            return ok(releases({{kRelease1, 100}}));
        }
        return ok(QByteArray(static_cast<qsizetype>(kMaxImageBytes) + 1024, 'x'), "image/jpeg");
    });
    s.client->fetchCover(queenQuery());
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 2, 10000);
    QCOMPARE(spy.at(1).at(1).value<CoverResult>().status, Status::Failed);
}

void TestOnline::musicBrainzIsAskedOneRequestAtATime() {
    Setup s;
    s.client->setReleaseIntervalMs(500);
    s.server.setHandler([](const FakeRequest&) { return ok("{\"releases\":[]}"); });
    QSignalSpy spy(s.client.get(), &OnlineClient::coverReady);
    TrackQuery a = queenQuery();
    TrackQuery b = queenQuery();
    b.album = QStringLiteral("Another Album");
    TrackQuery c = queenQuery();
    c.album = QStringLiteral("A Third Album");
    s.client->fetchCover(a);
    s.client->fetchCover(b);
    s.client->fetchCover(c);
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 3, 8000);
    QCOMPARE(s.server.count(), 3);
    // asked for at once, they reach the server one interval apart
    for (int i = 1; i < 3; ++i) {
        const qint64 gap = s.server.requests().at(i).atMs - s.server.requests().at(i - 1).atMs;
        QVERIFY2(gap >= 450, qPrintable(QString::number(gap)));
    }
}

void TestOnline::destroyedWithARequestInFlight() {
    for (int i = 0; i < 20; ++i) {
        Setup s;
        s.server.setHandler([](const FakeRequest&) {
            FakeResponse r;
            r.hang = true;
            return r;
        });
        QSignalSpy spy(s.client.get(), &OnlineClient::lyricsReady);
        s.client->fetchLyrics(queenQuery());
        s.client->fetchCover(queenQuery());
        QTest::qWait(10);
        s.client.reset();
        QTest::qWait(10);
        QCOMPARE(spy.count(), 0);
    }
}

QTEST_MAIN(TestOnline)
#include "test_online.moc"

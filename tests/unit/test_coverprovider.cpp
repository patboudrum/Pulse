// The cover image provider (phase 9.1): ids, answers on the provider's own threads, scaling,
// cancellation.

#include "cover/CoverStore.h"
#include "ui/CoverImageProvider.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QQuickImageResponse>
#include <QQuickTextureFactory>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using pulse::cover::CoverStore;
using pulse::ui::CoverImageProvider;
using pulse::ui::Covers;

namespace {

bool writePicture(const QString& path, int w, int h) {
    QImage image(w, h, QImage::Format_RGB32);
    image.fill(QColor(200, 40, 40));
    return image.save(path);
}

/// Asks the provider for @p path and waits for the answer; null image (and `error`) when there is
/// none.
QImage fetch(CoverImageProvider& provider, const QString& path, const QSize& size,
             QString* error = nullptr) {
    const QString url = CoverImageProvider::urlFor(path);
    const QString id = url.mid(QStringLiteral("image://pulse-cover/").size());
    std::unique_ptr<QQuickImageResponse> response(provider.requestImageResponse(id, size));
    QSignalSpy spy(response.get(), &QQuickImageResponse::finished);
    if (!spy.wait(10000)) {
        return {};
    }
    if (error != nullptr) {
        *error = response->errorString();
    }
    std::unique_ptr<QQuickTextureFactory> factory(response->textureFactory());
    return factory ? factory->image() : QImage();
}

} // namespace

class TestCoverProvider : public QObject {
    Q_OBJECT

private slots:
    void urlsRoundTrip_data();
    void urlsRoundTrip();
    void foreignIdsGiveNothing();
    void answersWithTheThumbnail();
    void scalesDownToTheRequestedSize();
    void aFileWithoutCoverGetsTheEmptyImage();
    void severalRequestsAtOnce();
    void aCancelledRequestDoesNotCrash();
    void qmlSingletonGivesTheUrl();
};

void TestCoverProvider::urlsRoundTrip_data() {
    QTest::addColumn<QString>("path");
    QTest::newRow("plain") << "/home/me/Music/a.flac";
    QTest::newRow("question mark, hash, percent") << "/m/what?#100%/a b&c=d.mp3";
    QTest::newRow("accents and cjk") << QString::fromUtf8("/m/Émile — très fort/日本語.flac");
    QTest::newRow("windows path") << "C:\\Music\\Queen\\a.mp3";
    QTest::newRow("long") << ("/" + QString(3000, QChar('x')) + ".mp3");
}

void TestCoverProvider::urlsRoundTrip() {
    QFETCH(QString, path);
    const QString url = CoverImageProvider::urlFor(path);
    QVERIFY(url.startsWith("image://pulse-cover/"));
    const QString id = url.mid(QStringLiteral("image://pulse-cover/").size());
    QVERIFY2(!id.contains(QRegularExpression("[^A-Za-z0-9_-]")),
             qPrintable(id)); // nothing a URL could mangle
    QCOMPARE(CoverImageProvider::pathFromId(id), path);
}

void TestCoverProvider::foreignIdsGiveNothing() {
    QCOMPARE(CoverImageProvider::urlFor(QString()), QString());
    QCOMPARE(CoverImageProvider::pathFromId(QString()), QString());
    QCOMPARE(CoverImageProvider::pathFromId(QStringLiteral("***not base64***")), QString());
}

void TestCoverProvider::answersWithTheThumbnail() {
    QTemporaryDir dir;
    CoverStore store(dir.filePath("cache"));
    CoverImageProvider provider(store);
    QVERIFY(QDir().mkpath(dir.filePath("m")));
    QVERIFY(QFile::copy(QString::fromUtf8(PULSE_SOURCE_DIR) + "/tests/data/sine.flac",
                        dir.filePath("m/t.flac")));
    QVERIFY(writePicture(dir.filePath("m/cover.png"), 640, 480));

    QString error;
    const QImage image = fetch(provider, dir.filePath("m/t.flac"), QSize(), &error);
    QVERIFY2(!image.isNull(), qPrintable(error));
    QCOMPARE(image.size(), QSize(320, 240));
}

void TestCoverProvider::scalesDownToTheRequestedSize() {
    QTemporaryDir dir;
    CoverStore store(dir.filePath("cache"));
    CoverImageProvider provider(store);
    QVERIFY(QDir().mkpath(dir.filePath("m")));
    QVERIFY(QFile::copy(QString::fromUtf8(PULSE_SOURCE_DIR) + "/tests/data/sine.flac",
                        dir.filePath("m/t.flac")));
    QVERIFY(writePicture(dir.filePath("m/cover.png"), 600, 600));

    QCOMPARE(fetch(provider, dir.filePath("m/t.flac"), QSize(36, 36)).size(), QSize(36, 36));
    QCOMPARE(fetch(provider, dir.filePath("m/t.flac"), QSize(1000, 1000)).size(),
             QSize(320, 320)); // never enlarged
}

void TestCoverProvider::aFileWithoutCoverGetsTheEmptyImage() {
    QTemporaryDir dir;
    CoverStore store(dir.filePath("cache"));
    CoverImageProvider provider(store);
    QVERIFY(QFile::copy(QString::fromUtf8(PULSE_SOURCE_DIR) + "/tests/data/sine.flac",
                        dir.filePath("t.flac")));

    // Not an error (QML would log a warning for each row): a transparent 1 x 1 picture, which
    // CoverImage takes for "none".
    QString error;
    const QImage image = fetch(provider, dir.filePath("t.flac"), QSize(36, 36), &error);
    QVERIFY(error.isEmpty());
    QCOMPARE(image.size(), QSize(1, 1));
    QCOMPARE(image.pixelColor(0, 0).alpha(), 0);
    // The same for a path that is not there, or an id that is not ours.
    QCOMPARE(fetch(provider, dir.filePath("gone.flac"), QSize(36, 36)).size(), QSize(1, 1));
    std::unique_ptr<QQuickImageResponse> response(
        provider.requestImageResponse(QStringLiteral("@@@"), QSize()));
    QSignalSpy spy(response.get(), &QQuickImageResponse::finished);
    QVERIFY(spy.wait(10000));
    QVERIFY(response->errorString().isEmpty());
    std::unique_ptr<QQuickTextureFactory> factory(response->textureFactory());
    QCOMPARE(factory->image().size(), QSize(1, 1));
}

void TestCoverProvider::severalRequestsAtOnce() {
    QTemporaryDir dir;
    CoverStore store(dir.filePath("cache"));
    CoverImageProvider provider(store);
    QStringList tracks;
    for (int album = 0; album < 4; ++album) {
        const QString folder = dir.filePath(QString("a%1").arg(album));
        QVERIFY(QDir().mkpath(folder));
        QVERIFY(writePicture(folder + "/cover.png", 100 + album * 40, 100 + album * 40));
        for (int t = 0; t < 5; ++t) {
            const QString track = folder + QString("/%1.flac").arg(t);
            QVERIFY(
                QFile::copy(QString::fromUtf8(PULSE_SOURCE_DIR) + "/tests/data/sine.flac", track));
            tracks << track;
        }
    }
    std::vector<std::unique_ptr<QQuickImageResponse>> responses;
    int finished = 0;
    for (const QString& track : tracks) {
        const QString id =
            CoverImageProvider::urlFor(track).mid(QStringLiteral("image://pulse-cover/").size());
        responses.emplace_back(provider.requestImageResponse(id, QSize(48, 48)));
        connect(responses.back().get(), &QQuickImageResponse::finished, this,
                [&finished] { ++finished; });
    }
    QTRY_COMPARE_WITH_TIMEOUT(finished, static_cast<int>(tracks.size()), 15000);
    for (const auto& response : responses) {
        QVERIFY2(response->errorString().isEmpty(), qPrintable(response->errorString()));
    }
}

void TestCoverProvider::aCancelledRequestDoesNotCrash() {
    QTemporaryDir dir;
    CoverStore store(dir.filePath("cache"));
    {
        CoverImageProvider provider(store);
        QVERIFY(writePicture(dir.filePath("cover.png"), 300, 300));
        QVERIFY(QFile::copy(QString::fromUtf8(PULSE_SOURCE_DIR) + "/tests/data/sine.flac",
                            dir.filePath("t.flac")));
        for (int i = 0; i < 30; ++i) {
            const QString id = CoverImageProvider::urlFor(dir.filePath("t.flac"))
                                   .mid(QStringLiteral("image://pulse-cover/").size());
            QQuickImageResponse* response = provider.requestImageResponse(id, QSize(36, 36));
            response->cancel();
            delete response; // the view scrolled away: the job is still queued or running
        }
        // The provider waits for the jobs when it goes away; the store is still there for them.
    }
    QCoreApplication::processEvents();
}

void TestCoverProvider::qmlSingletonGivesTheUrl() {
    const Covers covers;
    QCOMPARE(covers.url(QString()), QString());
    QCOMPARE(covers.url("/a/b.mp3"), CoverImageProvider::urlFor("/a/b.mp3"));
}

QTEST_MAIN(TestCoverProvider)
#include "test_coverprovider.moc"

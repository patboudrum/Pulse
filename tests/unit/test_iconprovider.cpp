#include "ui/IconProvider.h"

#include <QDir>
#include <QtTest>

using pulse::ui::IconProvider;
using pulse::ui::renderIcon;

class TestIconProvider : public QObject {
    Q_OBJECT

private slots:
    void everyShippedIconIsEmbeddedAndRenders();
    void usesTheRequestedColourAndSize();
    void alphaOfTheColourAppliesToTheGlyph();
    void rejectsInvalidNamesAndSizes();
    void providerParsesTheColourQuery();
    void providerFallsBackToWhiteAndDefaultSize();
};

namespace {

QString sourceIconDir() {
    return QStringLiteral(PULSE_SOURCE_DIR "/resources/icons/lucide");
}

/// Number of pixels whose alpha is above half, and the colour of the most opaque one.
struct Coverage {
    int pixels = 0;
    QColor strongest;
};

Coverage coverage(const QImage& image) {
    Coverage result;
    int bestAlpha = -1;
    const QImage straight = image.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < straight.height(); ++y) {
        for (int x = 0; x < straight.width(); ++x) {
            const QColor pixel = straight.pixelColor(x, y);
            if (pixel.alpha() > 127) {
                ++result.pixels;
            }
            if (pixel.alpha() > bestAlpha) {
                bestAlpha = pixel.alpha();
                result.strongest = pixel;
            }
        }
    }
    return result;
}

} // namespace

void TestIconProvider::everyShippedIconIsEmbeddedAndRenders() {
    // The files on disk are the source of truth: an icon added to the folder must be embedded and
    // drawable (a broken SVG or a missing SVG image plugin shows up here, not as a blank button).
    const QStringList files = QDir(sourceIconDir()).entryList({QStringLiteral("*.svg")});
    QVERIFY(files.size() >= 12);
    for (const QString& file : files) {
        const QString name = QFileInfo(file).completeBaseName();
        const QImage image = renderIcon(name, Qt::white, QSize(24, 24));
        QVERIFY2(!image.isNull(), qPrintable(name));
        QVERIFY2(coverage(image).pixels > 10, qPrintable(name));
    }
}

void TestIconProvider::usesTheRequestedColourAndSize() {
    const QImage image =
        renderIcon(QStringLiteral("play"), QColor(0x12, 0x9a, 0xef), QSize(48, 40));
    QCOMPARE(image.size(), QSize(48, 40));
    const Coverage found = coverage(image);
    QVERIFY(found.pixels > 50);
    QCOMPARE(found.strongest.red(), 0x12);
    QCOMPARE(found.strongest.green(), 0x9a);
    QCOMPARE(found.strongest.blue(), 0xef);

    // A larger raster is the same drawing, sharper: more covered pixels, not a stretched bitmap.
    const QImage big = renderIcon(QStringLiteral("play"), Qt::white, QSize(96, 96));
    const QImage small = renderIcon(QStringLiteral("play"), Qt::white, QSize(24, 24));
    QVERIFY(coverage(big).pixels > coverage(small).pixels * 8);
}

void TestIconProvider::alphaOfTheColourAppliesToTheGlyph() {
    const QImage opaque =
        renderIcon(QStringLiteral("square"), QColor(255, 255, 255, 255), QSize(32, 32));
    const QImage faint =
        renderIcon(QStringLiteral("square"), QColor(255, 255, 255, 64), QSize(32, 32));
    QVERIFY(coverage(opaque).pixels > 20);
    QCOMPARE(coverage(faint).pixels, 0); // nothing above half opacity
    const QImage straight = faint.convertToFormat(QImage::Format_ARGB32);
    int maxAlpha = 0;
    for (int y = 0; y < straight.height(); ++y) {
        for (int x = 0; x < straight.width(); ++x) {
            maxAlpha = qMax(maxAlpha, qAlpha(straight.pixel(x, y)));
        }
    }
    QVERIFY(maxAlpha > 0 && maxAlpha <= 64);
}

void TestIconProvider::rejectsInvalidNamesAndSizes() {
    const QSize size(24, 24);
    // Nothing that could leave the icon folder, nor an icon that does not exist.
    QTest::ignoreMessage(QtWarningMsg, "unknown icon \"no-such-icon\"");
    for (const QString& bad :
         {QString(), QStringLiteral("../skins/pulse-glass-dark/skin"), QStringLiteral("a/b"),
          QStringLiteral("..\\play"), QStringLiteral("Play"), QStringLiteral("play.svg"),
          QStringLiteral("play-"), QStringLiteral("-play"), QStringLiteral("no-such-icon")}) {
        QVERIFY2(renderIcon(bad, Qt::white, size).isNull(), qPrintable(bad));
    }
    QVERIFY(renderIcon(QStringLiteral("play"), QColor(), size).isNull());
    QVERIFY(renderIcon(QStringLiteral("play"), Qt::white, QSize(0, 24)).isNull());
    QVERIFY(renderIcon(QStringLiteral("play"), Qt::white, QSize(-1, -1)).isNull());
    QVERIFY(renderIcon(QStringLiteral("play"), Qt::white, QSize(100000, 100000)).isNull());
}

void TestIconProvider::providerParsesTheColourQuery() {
    IconProvider provider;
    QSize reported;
    const QImage red =
        provider.requestImage(QStringLiteral("pause?color=ff0000"), &reported, QSize(36, 36));
    QCOMPARE(reported, QSize(36, 36));
    const Coverage found = coverage(red);
    QVERIFY(found.pixels > 20);
    QCOMPARE(found.strongest, QColor(255, 0, 0));

    // aarrggbb: the leading byte is the opacity.
    const QImage faint =
        provider.requestImage(QStringLiteral("pause?color=40ff0000"), &reported, QSize(36, 36));
    QCOMPARE(coverage(faint).pixels, 0);
}

void TestIconProvider::providerFallsBackToWhiteAndDefaultSize() {
    IconProvider provider;
    QSize reported;
    QTest::ignoreMessage(QtWarningMsg, "unknown icon \"stop\"");
    const QImage image = provider.requestImage(QStringLiteral("stop"), &reported, QSize());
    // "stop" is not shipped (the stop button uses "square"): the provider answers with a null
    // image.
    QVERIFY(image.isNull());
    QCOMPARE(reported, QSize(0, 0));

    const QImage garbage =
        provider.requestImage(QStringLiteral("play?color=zzz"), &reported, QSize());
    QVERIFY(!garbage.isNull());
    QCOMPARE(reported, QSize(24, 24));
    QCOMPARE(coverage(garbage).strongest, QColor(255, 255, 255));
}

QTEST_MAIN(TestIconProvider)
#include "test_iconprovider.moc"

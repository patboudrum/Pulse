#include "skins/ThemeTokens.h"
#include "ui/Fonts.h"

#include <QFile>
#include <QFontDatabase>
#include <QFontInfo>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QtTest>

using pulse::ui::bundledFontFiles;
using pulse::ui::registerBundledFonts;

class TestFonts : public QObject {
    Q_OBJECT

private slots:
    void everyBundledFileIsEmbedded();
    void registeringProvidesTheFamiliesNamedByTheTheme();
    void licenceTextsShipWithTheFonts();
};

void TestFonts::everyBundledFileIsEmbedded() {
    const QStringList files = bundledFontFiles();
    QVERIFY(!files.isEmpty());
    for (const QString& file : files) {
        QVERIFY2(QFile::exists(file), qPrintable(file));
    }
}

void TestFonts::registeringProvidesTheFamiliesNamedByTheTheme() {
    QCOMPARE(registerBundledFonts(), 0);

    const pulse::skins::ThemeTokens tokens;
    const QStringList families = QFontDatabase::families();
    QVERIFY2(families.contains(tokens.fontFamily), qPrintable(tokens.fontFamily));
    QVERIFY2(families.contains(tokens.fontFamilyDigital), qPrintable(tokens.fontFamilyDigital));

    // The clock relies on figures of equal width (no jitter while the digits change).
    const QFont digital(tokens.fontFamilyDigital);
    QVERIFY(QFontDatabase::isFixedPitch(tokens.fontFamilyDigital));
    QVERIFY(QFontInfo(digital).family().contains(QStringLiteral("JetBrains Mono")));
    const QFontMetricsF metrics(digital);
    QCOMPARE(metrics.horizontalAdvance(QLatin1Char('1')),
             metrics.horizontalAdvance(QLatin1Char('8')));
}

void TestFonts::licenceTextsShipWithTheFonts() {
    // The OFL asks for the licence to travel with the fonts: it sits next to them in the
    // repository.
    for (const QString& family : {QStringLiteral("inter"), QStringLiteral("jetbrains-mono")}) {
        QFile licence(QStringLiteral(PULSE_SOURCE_DIR "/resources/fonts/%1/OFL.txt").arg(family));
        QVERIFY2(licence.open(QIODevice::ReadOnly), qPrintable(family));
        QVERIFY(licence.readAll().contains("SIL OPEN FONT LICENSE Version 1.1"));
    }
}

QTEST_MAIN(TestFonts)
#include "test_fonts.moc"

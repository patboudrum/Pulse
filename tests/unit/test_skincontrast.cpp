// The skins that ship with PULSE are readable and their focus ring can be seen (WCAG 2: 4.5:1 for
// text, 3:1 for what is not text). Measured on the opaque tint (what is drawn when the blur is off
// or "Reduce transparency" is on) over the worst backdrop, white or black, and on the recessed
// areas.
#include "skins/ThemeTokens.h"

#include <QDir>
#include <QFile>
#include <QtTest>

using pulse::skins::contrastRatio;
using pulse::skins::ThemeTokens;

class TestSkinContrast : public QObject {
    Q_OBJECT

private slots:
    void ratioMatchesTheWcagDefinition();
    void translucentColoursAreLaidOverTheirBackdrop();
    void shippedSkinsAreReadable_data();
    void shippedSkinsAreReadable();
};

void TestSkinContrast::ratioMatchesTheWcagDefinition() {
    QCOMPARE(contrastRatio(Qt::white, Qt::black), 21.0);
    QCOMPARE(contrastRatio(Qt::black, Qt::white), 21.0);
    QCOMPARE(contrastRatio(Qt::red, Qt::red), 1.0);
    // #767676 on white is the classic 4.54:1.
    QVERIFY(qAbs(contrastRatio(QColor(0x76, 0x76, 0x76), Qt::white) - 4.54) < 0.01);
}

void TestSkinContrast::translucentColoursAreLaidOverTheirBackdrop() {
    // Half-transparent white over black is mid-grey (#808080), over white it vanishes.
    const QColor half(255, 255, 255, 128);
    QVERIFY(contrastRatio(half, Qt::black, Qt::black) < 21.0);
    QCOMPARE(contrastRatio(half, QColor(255, 255, 255, 255), Qt::black), 1.0);
    // An opaque background ignores the backdrop.
    QCOMPARE(contrastRatio(Qt::white, Qt::black, Qt::white), 21.0);
    // A clear background shows the backdrop.
    QCOMPARE(contrastRatio(Qt::white, QColor(0, 0, 0, 0), Qt::black), 21.0);
}

namespace {

QString skinsDir() {
    return QString::fromUtf8(PULSE_SOURCE_DIR) + QStringLiteral("/skins");
}

} // namespace

void TestSkinContrast::shippedSkinsAreReadable_data() {
    QTest::addColumn<QString>("id");
    const auto ids = QDir(skinsDir()).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    QVERIFY(ids.size() >= 4);
    for (const QString& id : ids) {
        QTest::newRow(qPrintable(id)) << id;
    }
}

void TestSkinContrast::shippedSkinsAreReadable() {
    QFETCH(QString, id);
    QFile file(skinsDir() + '/' + id + QStringLiteral("/skin.json"));
    QVERIFY(file.open(QIODevice::ReadOnly));
    const auto parsed = pulse::skins::parseTheme(file.readAll());
    QVERIFY2(parsed.ok(), qPrintable(parsed.error));
    const ThemeTokens& t = parsed.tokens;

    // The worst backdrop is white for a dark tint and black for a light one: test both.
    for (const QColor backdrop : {QColor(Qt::white), QColor(Qt::black)}) {
        const auto check = [&](const char* what, const QColor& fg, const QColor& bg, double least) {
            const double ratio = contrastRatio(fg, bg, backdrop);
            QVERIFY2(ratio >= least,
                     qPrintable(QStringLiteral("%1: %2 on %3 over %4 is %5:1 (< %6)")
                                    .arg(QString::fromUtf8(what), fg.name(QColor::HexArgb),
                                         bg.name(QColor::HexArgb), backdrop.name())
                                    .arg(ratio, 0, 'f', 2)
                                    .arg(least)));
        };
        // On the panel, and on the recessed areas laid over it (the playlist, the clock display…).
        for (const bool inset : {false, true}) {
            // The inset is drawn over the panel: here the panel is `solidTint` laid on the
            // backdrop.
            QColor ground = t.solidTint;
            if (inset) {
                const double a = t.insetTint.alphaF();
                const QColor panel =
                    QColor::fromRgbF(t.solidTint.redF() * t.solidTint.alphaF() +
                                         backdrop.redF() * (1 - t.solidTint.alphaF()),
                                     t.solidTint.greenF() * t.solidTint.alphaF() +
                                         backdrop.greenF() * (1 - t.solidTint.alphaF()),
                                     t.solidTint.blueF() * t.solidTint.alphaF() +
                                         backdrop.blueF() * (1 - t.solidTint.alphaF()));
                ground = QColor::fromRgbF(t.insetTint.redF() * a + panel.redF() * (1 - a),
                                          t.insetTint.greenF() * a + panel.greenF() * (1 - a),
                                          t.insetTint.blueF() * a + panel.blueF() * (1 - a));
            }
            check("text", t.text, ground, 4.5);
            check("textMuted", t.textMuted, ground, 4.5);
            check("danger", t.danger, ground, 4.5);
            // What is not text (a ring, the part of a slider that is on): 3:1.
            check("focusRing", t.focusRing, ground, 3.0);
            check("accent", t.accent, ground, 3.0);
        }
    }
}

QTEST_APPLESS_MAIN(TestSkinContrast)
#include "test_skincontrast.moc"

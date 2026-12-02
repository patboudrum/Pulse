#include "skins/SkinLoader.h"
#include "ui/Theme.h"

#include <QSignalSpy>
#include <QtTest>

using pulse::ui::Theme;

using namespace Qt::StringLiterals;

class TestTheme : public QObject {
    Q_OBJECT

private slots:
    void startsWithBuiltinGlassDark();
    void validDocumentIsAppliedAndNotified();
    void identicalDocumentDoesNotNotify();
    void invalidDocumentKeepsCurrentTheme();
    void applyTokensAlwaysNotifiesAndBumpsTheRevision();
    void playerLayoutFollowsTheSkin();
    void singletonFactoryReturnsTheApplicationInstance();
    void reducedMotionZeroesTheAnimationLength();
    void builtinSkinResourceIsEmbedded();
    void catalogFindsTheEmbeddedBuiltinSkin();
};

namespace {

const QByteArray kOtherTheme = R"({
    "schemaVersion": 1,
    "name": "Other",
    "tokens": {"colors": {"text": "#010203"}, "metrics": {"cornerRadius": 2}}
})";

} // namespace

void TestTheme::startsWithBuiltinGlassDark() {
    Theme theme(nullptr);
    QCOMPARE(theme.skinName(), QStringLiteral("Pulse Glass Dark"));
    QVERIFY(theme.tokens() == pulse::skins::ThemeTokens{});
}

void TestTheme::validDocumentIsAppliedAndNotified() {
    Theme theme(nullptr);
    QSignalSpy spy(&theme, &Theme::tokensChanged);

    QString error;
    QVERIFY2(theme.applyJson(kOtherTheme, &error), qPrintable(error));

    QCOMPARE(spy.count(), 1);
    QCOMPARE(theme.skinName(), QStringLiteral("Other"));
    QCOMPARE(theme.text(), QColor(1, 2, 3));
    QCOMPARE(theme.cornerRadius(), 2);
    // Tokens absent from the document keep their default.
    QCOMPARE(theme.titleBarHeight(), pulse::skins::ThemeTokens{}.titleBarHeight);
}

void TestTheme::identicalDocumentDoesNotNotify() {
    Theme theme(nullptr);
    QVERIFY(theme.applyJson(kOtherTheme));
    QSignalSpy spy(&theme, &Theme::tokensChanged);
    QVERIFY(theme.applyJson(kOtherTheme));
    QCOMPARE(spy.count(), 0);
}

void TestTheme::invalidDocumentKeepsCurrentTheme() {
    Theme theme(nullptr);
    QVERIFY(theme.applyJson(kOtherTheme));
    QSignalSpy spy(&theme, &Theme::tokensChanged);

    QString error;
    QVERIFY(
        !theme.applyJson(R"({"schemaVersion": 1, "tokens": {"colors": {"text": "x"}}})", &error));

    QVERIFY(!error.isEmpty());
    QCOMPARE(spy.count(), 0);
    QCOMPARE(theme.skinName(), QStringLiteral("Other"));
    QCOMPARE(theme.text(), QColor(1, 2, 3));
}

void TestTheme::applyTokensAlwaysNotifiesAndBumpsTheRevision() {
    Theme theme(nullptr);
    const int start = theme.skinRevision();
    QSignalSpy spy(&theme, &Theme::tokensChanged);

    pulse::skins::ThemeTokens tokens;
    tokens.accent = QColor(1, 2, 3);
    theme.applyTokens(tokens, QStringLiteral("Mine"));
    QCOMPARE(spy.count(), 1);
    QCOMPARE(theme.skinName(), QStringLiteral("Mine"));
    QCOMPARE(theme.accent(), QColor(1, 2, 3));
    QCOMPARE(theme.skinRevision(), start + 1);

    // The same again still counts: a skin may differ from the last one by its icons only.
    theme.applyTokens(tokens, QStringLiteral("Mine"));
    QCOMPARE(spy.count(), 2);
    QCOMPARE(theme.skinRevision(), start + 2);

    // An unnamed skin shows the default name.
    theme.applyTokens(tokens, {});
    QCOMPARE(theme.skinName(), QStringLiteral("Pulse Glass Dark"));
}

void TestTheme::playerLayoutFollowsTheSkin() {
    Theme theme(nullptr);
    // Starts on the default arrangement, whatever skin document set the tokens.
    QCOMPARE(theme.playerZones(),
             (QStringList{u"display"_s, u"seek"_s, u"levels"_s, u"controls"_s}));
    QCOMPARE(theme.playerClock(), u"left"_s);
    QCOMPARE(theme.playerDisplayHeight(), 100);
    QCOMPARE(theme.playerVolumeBalance(), u"side"_s);
    QCOMPARE(theme.playerButtons(), u"split"_s);
    QCOMPARE(theme.playerMargin(), 12);

    pulse::skins::PlayerLayout layout;
    layout.zones = {u"controls"_s, u"display"_s};
    layout.clock = u"right"_s;
    layout.displayHeight = 120;
    layout.volumeBalance = u"stacked"_s;
    layout.buttons = u"stacked"_s;
    layout.margin = 8;
    QSignalSpy spy(&theme, &Theme::tokensChanged);
    theme.applyTokens({}, QStringLiteral("Mine"), layout);
    QCOMPARE(spy.count(), 1); // the properties change with the one signal QML bindings listen to
    QCOMPARE(theme.playerZones(), (QStringList{u"controls"_s, u"display"_s}));
    QCOMPARE(theme.playerClock(), u"right"_s);
    QCOMPARE(theme.playerDisplayHeight(), 120);
    QCOMPARE(theme.playerVolumeBalance(), u"stacked"_s);
    QCOMPARE(theme.playerButtons(), u"stacked"_s);
    QCOMPARE(theme.playerMargin(), 8);

    // A skin without a layout puts the default arrangement back (nothing of the last skin is kept).
    theme.applyTokens({}, QStringLiteral("Plain"));
    QVERIFY(theme.playerLayout() == pulse::skins::PlayerLayout{});
    // So does a bare theme document.
    theme.applyTokens({}, QStringLiteral("Mine"), layout);
    QVERIFY(theme.applyJson(kOtherTheme));
    QVERIFY(theme.playerLayout() == pulse::skins::PlayerLayout{});
}

void TestTheme::singletonFactoryReturnsTheApplicationInstance() {
    // With a default constructor Qt would build the QML singleton itself and never call create():
    // QML would then show a theme that the skin selector does not drive.
    static_assert(!std::is_default_constructible_v<Theme>);
    Theme theme(nullptr);
    QCOMPARE(Theme::create(nullptr, nullptr), &theme);
}

void TestTheme::reducedMotionZeroesTheAnimationLength() {
    Theme theme(nullptr);
    const int normal = theme.animationMs();
    QVERIFY(normal > 0);
    QCOMPARE(theme.reduceMotion(), false);

    QSignalSpy length(&theme, &Theme::animationMsChanged);
    QSignalSpy flag(&theme, &Theme::reduceMotionChanged);
    theme.setReduceMotion(true);
    theme.setReduceMotion(true); // no change, no signal
    QCOMPARE(length.count(), 1);
    QCOMPARE(flag.count(), 1);
    QCOMPARE(theme.animationMs(), 0);
    QVERIFY(theme.reduceMotion());

    // A skin applied meanwhile does not bring the animations back.
    QVERIFY(theme.applyJson(kOtherTheme));
    QCOMPARE(theme.animationMs(), 0);

    theme.setReduceMotion(false);
    QCOMPARE(theme.animationMs(), theme.tokens().animationMs);
}

void TestTheme::builtinSkinResourceIsEmbedded() {
    QVERIFY(QFile::exists(QString::fromLatin1(Theme::kBuiltinSkinPath)));
}

void TestTheme::catalogFindsTheEmbeddedBuiltinSkin() {
    // The skins folder compiled into the application (what main() will give the catalog).
    pulse::skins::SkinCatalog catalog(QStringLiteral(":/qt/qml/Pulse/Ui/skins"), {});
    catalog.rescan();
    const auto info = catalog.find(QStringLiteral("pulse-glass-dark"));
    QVERIFY(info);
    QVERIFY2(info->valid(), qPrintable(info->error));
    const auto resolved = catalog.resolve(QStringLiteral("pulse-glass-dark"));
    QVERIFY(!resolved.fallback);
    QVERIFY(resolved.skin.builtin);
    QVERIFY(resolved.skin.tokens == pulse::skins::ThemeTokens{});
}

QTEST_MAIN(TestTheme)
#include "test_theme.moc"

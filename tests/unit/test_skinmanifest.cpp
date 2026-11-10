#include "skins/SkinManifest.h"

#include <QFile>
#include <QtTest>

using pulse::skins::parseSkinManifest;
using pulse::skins::PlayerLayout;
using pulse::skins::ThemeTokens;

using namespace Qt::StringLiterals;

class TestSkinManifest : public QObject {
    Q_OBJECT

private slots:
    void builtinSkinIsAValidManifest();
    void minimalManifestOnlyNeedsSchemaAndName();
    void fullManifestIsRead();
    void textFieldsAreTrimmed();
    void invalidManifests_data();
    void invalidManifests();
    void unknownKeysAreIgnored();
    void tooLargeManifestIsRejected();
    void iconNames_data();
    void iconNames();
    void noLayoutMeansTheDefaultLayout();
    void layoutIsRead();
    void partialLayoutKeepsDefaults();
    void invalidLayouts_data();
    void invalidLayouts();
    void unknownLayoutKeysAreIgnored();
};

namespace {

/// A manifest with the given extra members; `"tokens": {}` is added unless @p extra has its own.
QByteArray manifest(const QByteArray& extra) {
    const QByteArray tokens = extra.contains("\"tokens\"") ? "" : R"("tokens": {})";
    return R"({"schemaVersion": 1, "name": "Test", )" + tokens +
           (extra.isEmpty() || tokens.isEmpty() ? "" : ",") + extra + "}";
}

} // namespace

void TestSkinManifest::builtinSkinIsAValidManifest() {
    QFile file(QStringLiteral(PULSE_SOURCE_DIR "/skins/pulse-glass-dark/skin.json"));
    QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(file.errorString()));
    const auto parsed = parseSkinManifest(file.readAll());
    QVERIFY2(parsed.ok(), qPrintable(parsed.error));
    QCOMPARE(parsed.metadata.name, QStringLiteral("Pulse Glass Dark"));
    QCOMPARE(parsed.metadata.author, QStringLiteral("PULSE contributors"));
    QCOMPARE(parsed.metadata.version, QStringLiteral("1.0.0"));
    QCOMPARE(parsed.metadata.license, QStringLiteral("GPL-3.0-or-later"));
    QVERIFY(parsed.tokens == ThemeTokens{});
    QVERIFY(parsed.layout == PlayerLayout{}); // the default skin states no layout of its own
}

void TestSkinManifest::minimalManifestOnlyNeedsSchemaAndName() {
    const auto parsed = parseSkinManifest(manifest({}));
    QVERIFY2(parsed.ok(), qPrintable(parsed.error));
    QCOMPARE(parsed.metadata.name, QStringLiteral("Test"));
    QVERIFY(parsed.metadata.author.isEmpty());
    QVERIFY(parsed.assets.preview.isEmpty());
    QVERIFY(parsed.assets.fonts.isEmpty());
    QVERIFY(parsed.assets.icons.empty());
    QVERIFY(parsed.tokens == ThemeTokens{});
}

void TestSkinManifest::fullManifestIsRead() {
    const auto parsed = parseSkinManifest(manifest(R"(
        "author": "Ada", "version": "2.1-beta", "license": "CC-BY-4.0", "description": "A skin",
        "preview": "preview.png",
        "assets": {"fonts": ["fonts/A.ttf", "fonts/B.OTF", "fonts/A.ttf"],
                   "icons": {"play": "icons/play.svg", "skip-back": "icons/back.svg"}},
        "tokens": {"colors": {"accent": "#112233"}})"));
    QVERIFY2(parsed.ok(), qPrintable(parsed.error));
    QCOMPARE(parsed.metadata.author, QStringLiteral("Ada"));
    QCOMPARE(parsed.metadata.version, QStringLiteral("2.1-beta"));
    QCOMPARE(parsed.metadata.license, QStringLiteral("CC-BY-4.0"));
    QCOMPARE(parsed.metadata.description, QStringLiteral("A skin"));
    QCOMPARE(parsed.assets.preview, QStringLiteral("preview.png"));
    QCOMPARE(parsed.assets.fonts,
             (QStringList{u"fonts/A.ttf"_s, u"fonts/B.OTF"_s})); // deduplicated
    QCOMPARE(parsed.assets.icons.size(), size_t(2));
    QCOMPARE(parsed.tokens.accent, QColor(0x11, 0x22, 0x33));
}

void TestSkinManifest::textFieldsAreTrimmed() {
    const auto parsed =
        parseSkinManifest(R"({"schemaVersion": 1, "name": "  Spaced  ", "tokens": {}})");
    QVERIFY2(parsed.ok(), qPrintable(parsed.error));
    QCOMPARE(parsed.metadata.name, QStringLiteral("Spaced"));
}

void TestSkinManifest::invalidManifests_data() {
    QTest::addColumn<QByteArray>("json");
    QTest::addColumn<QString>("fragment");

    QTest::newRow("not-json") << QByteArray("{") << "invalid JSON";
    QTest::newRow("no-schema") << QByteArray(R"({"name": "x", "tokens": {}})") << "schemaVersion";
    QTest::newRow("no-tokens") << QByteArray(R"({"schemaVersion": 1, "name": "x"})") << "tokens";
    QTest::newRow("no-name") << QByteArray(R"({"schemaVersion": 1, "tokens": {}})") << "name";
    QTest::newRow("blank-name") << QByteArray(
                                       R"({"schemaVersion": 1, "name": "   ", "tokens": {}})")
                                << "name";
    QTest::newRow("name-not-string") << manifest({}).replace("\"Test\"", "5") << "name";
    QTest::newRow("name-too-long") << QByteArray(R"({"schemaVersion": 1, "tokens": {}, "name": ")" +
                                                 QByteArray(61, 'a') + R"("})")
                                   << "name";
    QTest::newRow("name-newline")
        << QByteArray("{\"schemaVersion\": 1, \"tokens\": {}, \"name\": \"a\\nb\"}") << "name";
    QTest::newRow("bad-version") << manifest(R"("version": "one")") << "version";
    QTest::newRow("version-number") << manifest(R"("version": 1)") << "version";
    QTest::newRow("bad-token") << manifest(R"("tokens": {"colors": {"text": "red"}})") << "text";
    QTest::newRow("preview-not-png") << manifest(R"("preview": "p.jpg")") << "preview";
    QTest::newRow("preview-parent") << manifest(R"("preview": "../p.png")") << "preview";
    QTest::newRow("preview-absolute") << manifest(R"("preview": "/p.png")") << "preview";
    QTest::newRow("preview-backslash") << manifest(R"("preview": "a\\p.png")") << "preview";
    QTest::newRow("preview-number") << manifest(R"("preview": 3)") << "preview";
    QTest::newRow("assets-not-object") << manifest(R"("assets": [])") << "assets";
    QTest::newRow("fonts-not-array") << manifest(R"("assets": {"fonts": "a.ttf"})") << "fonts";
    QTest::newRow("font-wrong-ext") << manifest(R"("assets": {"fonts": ["a.woff2"]})") << "fonts";
    QTest::newRow("font-escape") << manifest(R"("assets": {"fonts": ["../../a.ttf"]})") << "fonts";
    QTest::newRow("too-many-fonts")
        << manifest(
               R"("assets": {"fonts": ["1.ttf","2.ttf","3.ttf","4.ttf","5.ttf","6.ttf","7.ttf"]})")
        << "fonts";
    QTest::newRow("icon-bad-name")
        << manifest(R"("assets": {"icons": {"../x": "a.svg"}})") << "icon name";
    QTest::newRow("icon-upper-name")
        << manifest(R"("assets": {"icons": {"Play": "a.svg"}})") << "icon name";
    QTest::newRow("icon-wrong-ext")
        << manifest(R"("assets": {"icons": {"play": "a.png"}})") << "icons.play";
    QTest::newRow("icon-escape") << manifest(R"("assets": {"icons": {"play": "a/../../b.svg"}})")
                                 << "icons.play";
    QTest::newRow("icons-not-object") << manifest(R"("assets": {"icons": []})") << "icons";
}

void TestSkinManifest::invalidManifests() {
    QFETCH(QByteArray, json);
    QFETCH(QString, fragment);
    const auto parsed = parseSkinManifest(json);
    QVERIFY(!parsed.ok());
    QVERIFY2(parsed.error.contains(fragment), qPrintable(parsed.error));
    // A failed parse never exposes half a skin.
    QVERIFY(parsed.tokens == ThemeTokens{});
    QVERIFY(parsed.assets.fonts.isEmpty());
}

void TestSkinManifest::unknownKeysAreIgnored() {
    const auto parsed =
        parseSkinManifest(manifest(R"("futureField": [1, 2], "assets": {"sounds": ["a.wav"]})"));
    QVERIFY2(parsed.ok(), qPrintable(parsed.error));
}

void TestSkinManifest::tooLargeManifestIsRejected() {
    const QByteArray big =
        manifest(R"("description": ")" + QByteArray(pulse::skins::kMaxManifestBytes, 'a') + R"(")");
    const auto parsed = parseSkinManifest(big);
    QVERIFY(!parsed.ok());
    QVERIFY(parsed.error.contains(u"too large"_s));
}

void TestSkinManifest::iconNames_data() {
    QTest::addColumn<QString>("name");
    QTest::addColumn<bool>("valid");
    QTest::newRow("simple") << "play" << true;
    QTest::newRow("dash-digit") << "repeat-1" << true;
    QTest::newRow("empty") << "" << false;
    QTest::newRow("upper") << "Play" << false;
    QTest::newRow("slash") << "a/b" << false;
    QTest::newRow("dot") << "a.b" << false;
    QTest::newRow("too-long") << QString(41, u'a') << false;
}

void TestSkinManifest::iconNames() {
    QFETCH(QString, name);
    QFETCH(bool, valid);
    QCOMPARE(pulse::skins::isValidIconName(name), valid);
}

void TestSkinManifest::noLayoutMeansTheDefaultLayout() {
    const auto parsed = parseSkinManifest(manifest({}));
    QVERIFY2(parsed.ok(), qPrintable(parsed.error));
    QVERIFY(parsed.layout == PlayerLayout{});
    const PlayerLayout defaults;
    QCOMPARE(defaults.zones, (QStringList{u"display"_s, u"seek"_s, u"levels"_s, u"controls"_s}));
    QCOMPARE(defaults.clock, u"left"_s);
    QCOMPARE(defaults.displayHeight, 100);
    QCOMPARE(defaults.margin, 12);
    // "layout": {} and "layout": {"player": {}} are the default too.
    QVERIFY(parseSkinManifest(manifest(R"("layout": {})")).layout == PlayerLayout{});
    QVERIFY(parseSkinManifest(manifest(R"("layout": {"player": {}})")).layout == PlayerLayout{});
}

void TestSkinManifest::layoutIsRead() {
    const auto parsed = parseSkinManifest(manifest(R"("layout": {"player": {
        "zones": ["display", "levels", "seek", "controls"], "clock": "right",
        "displayHeight": 120, "volumeBalance": "stacked", "buttons": "stacked", "margin": 8}})"));
    QVERIFY2(parsed.ok(), qPrintable(parsed.error));
    QCOMPARE(parsed.layout.zones,
             (QStringList{u"display"_s, u"levels"_s, u"seek"_s, u"controls"_s}));
    QCOMPARE(parsed.layout.clock, u"right"_s);
    QCOMPARE(parsed.layout.displayHeight, 120);
    QCOMPARE(parsed.layout.volumeBalance, u"stacked"_s);
    QCOMPARE(parsed.layout.buttons, u"stacked"_s);
    QCOMPARE(parsed.layout.margin, 8);
}

void TestSkinManifest::partialLayoutKeepsDefaults() {
    // Rows may be left out (hidden) except the display and the buttons; the bounds are accepted.
    const auto parsed = parseSkinManifest(manifest(R"("layout": {"player": {
        "zones": ["controls", "display"], "displayHeight": 84, "margin": 24}})"));
    QVERIFY2(parsed.ok(), qPrintable(parsed.error));
    QCOMPARE(parsed.layout.zones, (QStringList{u"controls"_s, u"display"_s}));
    QCOMPARE(parsed.layout.displayHeight, 84);
    QCOMPARE(parsed.layout.margin, 24);
    QCOMPARE(parsed.layout.clock, PlayerLayout{}.clock);
    QCOMPARE(parsed.layout.buttons, PlayerLayout{}.buttons);
    const auto top = parseSkinManifest(manifest(R"("layout": {"player": {
        "displayHeight": 160, "margin": 6}})"));
    QVERIFY2(top.ok(), qPrintable(top.error));
    QCOMPARE(top.layout.displayHeight, 160);
    QCOMPARE(top.layout.margin, 6);
}

void TestSkinManifest::invalidLayouts_data() {
    QTest::addColumn<QByteArray>("json");
    QTest::addColumn<QString>("fragment");

    QTest::newRow("layout-not-object") << manifest(R"("layout": [])") << "layout:";
    QTest::newRow("player-not-object")
        << manifest(R"("layout": {"player": 3})") << "layout.player:";
    QTest::newRow("zones-not-array")
        << manifest(R"("layout": {"player": {"zones": "display"}})") << "zones";
    QTest::newRow("zone-unknown")
        << manifest(R"("layout": {"player": {"zones": ["display", "controls", "lyrics"]}})")
        << "zones";
    QTest::newRow("zone-not-string")
        << manifest(R"("layout": {"player": {"zones": ["display", "controls", 1]}})") << "zones";
    QTest::newRow("zone-twice")
        << manifest(R"("layout": {"player": {"zones": ["display", "controls", "display"]}})")
        << "twice";
    QTest::newRow("no-display") << manifest(
                                       R"("layout": {"player": {"zones": ["controls", "seek"]}})")
                                << "\"display\" is required";
    QTest::newRow("no-controls") << manifest(
                                        R"("layout": {"player": {"zones": ["display", "seek"]}})")
                                 << "\"controls\" is required";
    QTest::newRow("empty-zones") << manifest(R"("layout": {"player": {"zones": []}})") << "zones";
    QTest::newRow("clock-middle") << manifest(R"("layout": {"player": {"clock": "middle"}})")
                                  << "clock";
    QTest::newRow("clock-number") << manifest(R"("layout": {"player": {"clock": 1}})") << "clock";
    QTest::newRow("volume-balance-bad")
        << manifest(R"("layout": {"player": {"volumeBalance": "row"}})") << "volumeBalance";
    QTest::newRow("buttons-bad") << manifest(R"("layout": {"player": {"buttons": "centered"}})")
                                 << "buttons";
    QTest::newRow("display-too-small")
        << manifest(R"("layout": {"player": {"displayHeight": 83}})") << "displayHeight";
    QTest::newRow("display-too-big")
        << manifest(R"("layout": {"player": {"displayHeight": 161}})") << "displayHeight";
    QTest::newRow("display-fraction")
        << manifest(R"("layout": {"player": {"displayHeight": 100.5}})") << "displayHeight";
    QTest::newRow("display-text") << manifest(R"("layout": {"player": {"displayHeight": "100"}})")
                                  << "displayHeight";
    QTest::newRow("margin-too-small")
        << manifest(R"("layout": {"player": {"margin": 5}})") << "margin";
    QTest::newRow("margin-too-big")
        << manifest(R"("layout": {"player": {"margin": 25}})") << "margin";
}

void TestSkinManifest::invalidLayouts() {
    QFETCH(QByteArray, json);
    QFETCH(QString, fragment);
    const auto parsed = parseSkinManifest(json);
    QVERIFY(!parsed.ok());
    QVERIFY2(parsed.error.contains(fragment), qPrintable(parsed.error));
    QVERIFY(parsed.layout == PlayerLayout{}); // never half a layout
}

void TestSkinManifest::unknownLayoutKeysAreIgnored() {
    const auto parsed = parseSkinManifest(manifest(R"("layout": {
        "futureWindow": {"x": 1}, "player": {"spacing": 4, "clock": "right"}})"));
    QVERIFY2(parsed.ok(), qPrintable(parsed.error));
    QCOMPARE(parsed.layout.clock, u"right"_s);
}

QTEST_APPLESS_MAIN(TestSkinManifest)
#include "test_skinmanifest.moc"

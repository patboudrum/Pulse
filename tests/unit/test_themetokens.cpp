#include "skins/ThemeTokens.h"

#include <QFile>
#include <QtTest>

using pulse::skins::parseColor;
using pulse::skins::parseTheme;
using pulse::skins::ThemeTokens;

class TestThemeTokens : public QObject {
    Q_OBJECT

private slots:
    void builtinSkinMatchesCompiledDefaults();
    void parseColorAcceptsCssHexForms_data();
    void parseColorAcceptsCssHexForms();
    void parseColorRejectsMalformedInput_data();
    void parseColorRejectsMalformedInput();
    void partialDocumentOverridesOnlyGivenTokens();
    void emptyTokensGiveDefaults();
    void unknownKeysAreIgnored();
    void invalidDocumentsAreRejected_data();
    void invalidDocumentsAreRejected();
};

namespace {

QByteArray document(const QByteArray& tokens, const QByteArray& schemaVersion = "1") {
    return R"({"schemaVersion": )" + schemaVersion + R"(, "name": "Test", "tokens": )" + tokens +
           "}";
}

} // namespace

void TestThemeTokens::builtinSkinMatchesCompiledDefaults() {
    // Guards against drift between the compiled-in defaults and the shipped default skin.
    QFile file(QStringLiteral(PULSE_SOURCE_DIR "/skins/pulse-glass-dark/skin.json"));
    QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(file.errorString()));
    const auto parsed = parseTheme(file.readAll());
    QVERIFY2(parsed.ok(), qPrintable(parsed.error));
    QCOMPARE(parsed.name, QStringLiteral("Pulse Glass Dark"));
    QVERIFY(parsed.tokens == ThemeTokens{});
}

void TestThemeTokens::parseColorAcceptsCssHexForms_data() {
    QTest::addColumn<QString>("text");
    QTest::addColumn<QColor>("expected");

    QTest::newRow("short") << "#f80" << QColor(255, 136, 0);
    QTest::newRow("rgb") << "#8B5CF6" << QColor(0x8b, 0x5c, 0xf6);
    QTest::newRow("lowercase") << "#8b5cf6" << QColor(0x8b, 0x5c, 0xf6);
    // CSS order: alpha is the LAST byte (Qt's own "#AARRGGBB" would read it first).
    QTest::newRow("alpha-last") << "#11223380" << QColor(0x11, 0x22, 0x33, 0x80);
    QTest::newRow("transparent") << "#00000000" << QColor(0, 0, 0, 0);
}

void TestThemeTokens::parseColorAcceptsCssHexForms() {
    QFETCH(QString, text);
    QFETCH(QColor, expected);
    const auto color = parseColor(text);
    QVERIFY(color.has_value());
    QCOMPARE(*color, expected);
}

void TestThemeTokens::parseColorRejectsMalformedInput_data() {
    QTest::addColumn<QString>("text");

    QTest::newRow("empty") << "";
    QTest::newRow("hash-only") << "#";
    QTest::newRow("no-hash") << "8b5cf6";
    QTest::newRow("named") << "red";
    QTest::newRow("bad-length-4") << "#1234";
    QTest::newRow("bad-length-5") << "#12345";
    QTest::newRow("bad-length-7") << "#1234567";
    QTest::newRow("non-hex") << "#12345g";
    QTest::newRow("sign") << "#+12345";
    QTest::newRow("space") << "#12 456";
}

void TestThemeTokens::parseColorRejectsMalformedInput() {
    QFETCH(QString, text);
    QVERIFY(!parseColor(text).has_value());
}

void TestThemeTokens::partialDocumentOverridesOnlyGivenTokens() {
    const auto parsed = parseTheme(document(
        R"({"colors": {"accent": "#112233", "insetTint": "#0000000d"}, "metrics": {"cornerRadius": 4}, "fonts": {"fontFamily": " Roboto "}})"));
    QVERIFY2(parsed.ok(), qPrintable(parsed.error));
    QCOMPARE(parsed.name, QStringLiteral("Test"));

    ThemeTokens expected;
    expected.accent = QColor(0x11, 0x22, 0x33);
    expected.insetTint = QColor(0, 0, 0, 13);
    expected.cornerRadius = 4;
    expected.fontFamily = QStringLiteral("Roboto"); // trimmed
    QVERIFY(parsed.tokens == expected);
}

void TestThemeTokens::emptyTokensGiveDefaults() {
    const auto parsed = parseTheme(document("{}"));
    QVERIFY2(parsed.ok(), qPrintable(parsed.error));
    QVERIFY(parsed.tokens == ThemeTokens{});
}

void TestThemeTokens::unknownKeysAreIgnored() {
    const auto parsed = parseTheme(
        document(R"({"colors": {"futureColor": "not even a colour"}, "futureGroup": {"x": 1}})"));
    QVERIFY2(parsed.ok(), qPrintable(parsed.error));
    QVERIFY(parsed.tokens == ThemeTokens{});
}

void TestThemeTokens::invalidDocumentsAreRejected_data() {
    QTest::addColumn<QByteArray>("json");
    QTest::addColumn<QString>("errorFragment");

    QTest::newRow("not-json") << QByteArray("{ nope") << "invalid JSON";
    QTest::newRow("root-array") << QByteArray("[]") << "root";
    QTest::newRow("missing-schema") << QByteArray(R"({"tokens": {}})") << "schemaVersion";
    QTest::newRow("future-schema") << document("{}", "2") << "schemaVersion";
    QTest::newRow("string-schema") << document("{}", R"("1")") << "schemaVersion";
    QTest::newRow("missing-tokens") << QByteArray(R"({"schemaVersion": 1})") << "tokens";
    QTest::newRow("tokens-not-object") << document("[]") << "tokens";
    QTest::newRow("group-not-object") << document(R"({"colors": []})") << "colors";
    QTest::newRow("bad-colour") << document(R"({"colors": {"text": "blue"}})") << "colors.text";
    QTest::newRow("colour-not-string") << document(R"({"colors": {"text": 5}})") << "colors.text";
    QTest::newRow("metric-too-big")
        << document(R"({"metrics": {"cornerRadius": 99}})") << "out of range";
    QTest::newRow("metric-negative")
        << document(R"({"metrics": {"animationMs": -1}})") << "metrics.animationMs";
    QTest::newRow("metric-fraction")
        << document(R"({"metrics": {"cornerRadius": 1.5}})") << "integer";
    QTest::newRow("metric-string")
        << document(R"({"metrics": {"cornerRadius": "12"}})") << "integer";
    QTest::newRow("font-empty") << document(R"({"fonts": {"fontFamily": "  "}})")
                                << "fonts.fontFamily";
    QTest::newRow("font-not-string")
        << document(R"({"fonts": {"fontFamily": 1}})") << "fonts.fontFamily";
}

void TestThemeTokens::invalidDocumentsAreRejected() {
    QFETCH(QByteArray, json);
    QFETCH(QString, errorFragment);

    const auto parsed = parseTheme(json);
    QVERIFY(!parsed.ok());
    QVERIFY2(parsed.error.contains(errorFragment), qPrintable(parsed.error));
    // A rejected document never exposes a half-applied theme.
    QVERIFY(parsed.tokens == ThemeTokens{});
}

QTEST_APPLESS_MAIN(TestThemeTokens)
#include "test_themetokens.moc"

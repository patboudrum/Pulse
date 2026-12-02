// The letter that opens a menu (Alt + the underlined letter) must not be one of the Alt+letter
// shortcuts of the player (Alt+G equalizer, Alt+L lyrics…): Qt then calls the shortcut ambiguous
// and neither works. The letters change with the language (the French menus are translated), so
// both languages are read from the sources: the English titles in PlayerMenuBar.qml, the French
// ones in the .ts file.
#include <QFile>
#include <QRegularExpression>
#include <QSet>
#include <QtTest>

class TestMnemonics : public QObject {
    Q_OBJECT

private slots:
    void menuLettersDoNotCollideWithAltShortcuts_data();
    void menuLettersDoNotCollideWithAltShortcuts();
    void everyMenuHasAnUniqueLetter();

private:
    static QString read(const QString& relative);
    static QSet<QChar> altShortcutLetters();
    static QStringList englishTitles();
    static QStringList frenchTitles();
};

QString TestMnemonics::read(const QString& relative) {
    QFile file(QString::fromUtf8(PULSE_SOURCE_DIR) + QLatin1Char('/') + relative);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

QSet<QChar> TestMnemonics::altShortcutLetters() {
    QSet<QChar> letters;
    static const QRegularExpression pattern(QStringLiteral(R"re(shortcut:\s*"Alt\+([A-Za-z])")re"));
    auto it = pattern.globalMatch(read(QStringLiteral("qml/PlayerActions.qml")));
    while (it.hasNext()) {
        letters.insert(it.next().captured(1).at(0).toUpper());
    }
    return letters;
}

QStringList TestMnemonics::englishTitles() {
    QStringList titles;
    static const QRegularExpression pattern(QStringLiteral(R"re(title:\s*qsTr\("(&[^"]+)"\))re"));
    auto it = pattern.globalMatch(read(QStringLiteral("qml/PlayerMenuBar.qml")));
    while (it.hasNext()) {
        titles.append(it.next().captured(1));
    }
    return titles;
}

QStringList TestMnemonics::frenchTitles() {
    QStringList titles;
    const QString ts = read(QStringLiteral("resources/translations/pulse_fr.ts"));
    for (const QString& english : englishTitles()) {
        QString source = english;
        source.replace(QLatin1Char('&'), QStringLiteral("&amp;"));
        const QRegularExpression pattern(
            QRegularExpression::escape(QStringLiteral("<source>") + source +
                                       QStringLiteral("</source>")) +
            QStringLiteral(R"(\s*<translation>([^<]+)</translation>)"));
        const auto match = pattern.match(ts);
        titles.append(match.hasMatch()
                          ? match.captured(1).replace(QStringLiteral("&amp;"), QStringLiteral("&"))
                          : QString());
    }
    return titles;
}

namespace {

QChar letterOf(const QString& title) {
    const qsizetype at = title.indexOf(QLatin1Char('&'));
    return at >= 0 && at + 1 < title.size() ? title.at(at + 1).toUpper() : QChar();
}

} // namespace

void TestMnemonics::menuLettersDoNotCollideWithAltShortcuts_data() {
    QTest::addColumn<QStringList>("titles");
    QTest::newRow("English") << englishTitles();
    QTest::newRow("French") << frenchTitles();
}

void TestMnemonics::menuLettersDoNotCollideWithAltShortcuts() {
    QFETCH(QStringList, titles);
    const QSet<QChar> taken = altShortcutLetters();
    QVERIFY2(taken.size() >= 5, "the Alt+letter shortcuts were not found in PlayerActions.qml");
    QCOMPARE(titles.size(), 5); // File, Play, Options, View, Help
    for (const QString& title : titles) {
        const QChar letter = letterOf(title);
        QVERIFY2(!letter.isNull(), qPrintable(QStringLiteral("no mnemonic in \"%1\"").arg(title)));
        QVERIFY2(
            !taken.contains(letter),
            qPrintable(QStringLiteral("\"%1\": Alt+%2 is also a shortcut").arg(title, letter)));
    }
}

void TestMnemonics::everyMenuHasAnUniqueLetter() {
    for (const QStringList& titles : {englishTitles(), frenchTitles()}) {
        QSet<QChar> seen;
        for (const QString& title : titles) {
            QVERIFY2(!seen.contains(letterOf(title)), qPrintable(title));
            seen.insert(letterOf(title));
        }
    }
}

QTEST_APPLESS_MAIN(TestMnemonics)
#include "test_mnemonics.moc"

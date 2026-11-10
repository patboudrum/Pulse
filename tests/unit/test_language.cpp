#include "ui/LanguageManager.h"

#include <QSignalSpy>
#include <QtTest>

#include <type_traits>

using pulse::ui::LanguageManager;

// Regression: a default-constructible QML singleton is instantiated by the QML engine itself (the
// static `create` is ignored), giving the UI a second instance the application never sees.
static_assert(!std::is_default_constructible_v<LanguageManager>,
              "LanguageManager must not be default-constructible (see LanguageManager.h)");

class TestLanguage : public QObject {
    Q_OBJECT

private slots:
    void resolveFollowsSystemPreferenceOrder_data();
    void resolveFollowsSystemPreferenceOrder();
    void resolveExplicitChoice_data();
    void resolveExplicitChoice();
    void availableLanguagesAreEnglishAndFrench();
    void unsupportedLanguageIsRejected();
    void missingTranslationFileFallsBackToEnglish();
    void changingLanguageNotifiesOnce();
};

void TestLanguage::resolveFollowsSystemPreferenceOrder_data() {
    QTest::addColumn<QStringList>("uiLanguages");
    QTest::addColumn<QString>("expected");

    QTest::newRow("french") << QStringList{"fr-CA", "en-US"} << "fr";
    QTest::newRow("english-first") << QStringList{"en-US", "fr-FR"} << "en";
    QTest::newRow("underscore") << QStringList{"fr_FR"} << "fr";
    QTest::newRow("skips-unsupported") << QStringList{"de-DE", "fr-FR"} << "fr";
    QTest::newRow("all-unsupported") << QStringList{"de-DE", "ja-JP"} << "en";
    QTest::newRow("empty") << QStringList{} << "en";
}

void TestLanguage::resolveFollowsSystemPreferenceOrder() {
    QFETCH(QStringList, uiLanguages);
    QFETCH(QString, expected);
    QCOMPARE(LanguageManager::resolveLanguage(QStringLiteral("system"), uiLanguages), expected);
}

void TestLanguage::resolveExplicitChoice_data() {
    QTest::addColumn<QString>("requested");
    QTest::addColumn<QString>("expected");

    QTest::newRow("fr") << "fr" << "fr";
    QTest::newRow("en") << "en" << "en";
    QTest::newRow("regional") << "fr-CA" << "fr";
    QTest::newRow("uppercase") << "FR" << "fr";
    QTest::newRow("unsupported") << "de" << "en";
}

void TestLanguage::resolveExplicitChoice() {
    QFETCH(QString, requested);
    QFETCH(QString, expected);
    // The OS preference is ignored when the user picked a language.
    QCOMPARE(LanguageManager::resolveLanguage(requested, {"fr-FR"}), expected);
}

void TestLanguage::availableLanguagesAreEnglishAndFrench() {
    QCOMPARE(LanguageManager::availableLanguages(), (QStringList{"en", "fr"}));
}

void TestLanguage::unsupportedLanguageIsRejected() {
    LanguageManager manager(QStringLiteral(":/nonexistent"));
    QSignalSpy spy(&manager, &LanguageManager::languageChanged);

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("unsupported language"));
    manager.setLanguage(QStringLiteral("de"));

    QCOMPARE(spy.count(), 0);
    QCOMPARE(manager.language(), QStringLiteral("system"));
}

void TestLanguage::missingTranslationFileFallsBackToEnglish() {
    LanguageManager manager(QStringLiteral(":/nonexistent"));

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("no translation file"));
    manager.setLanguage(QStringLiteral("fr"));

    // The user's choice is remembered, but the strings stay in the source language.
    QCOMPARE(manager.language(), QStringLiteral("fr"));
    QCOMPARE(manager.effectiveLanguage(), QStringLiteral("en"));
}

void TestLanguage::changingLanguageNotifiesOnce() {
    LanguageManager manager(QStringLiteral(":/nonexistent"));
    QSignalSpy spy(&manager, &LanguageManager::languageChanged);

    manager.setLanguage(QStringLiteral("en"));
    QCOMPARE(spy.count(), 1);
    QCOMPARE(manager.effectiveLanguage(), QStringLiteral("en"));

    manager.setLanguage(QStringLiteral("en")); // no change
    QCOMPARE(spy.count(), 1);
}

QTEST_MAIN(TestLanguage)
#include "test_language.moc"

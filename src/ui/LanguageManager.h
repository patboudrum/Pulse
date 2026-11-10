#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QTranslator>

#include <QtQml/qqmlregistration.h>

class QJSEngine;
class QQmlEngine;

namespace pulse::ui {

/// Runtime UI language (English is the source language of the code; other languages are Qt
/// translations `pulse_<code>.qm` embedded under `:/i18n`).
///
/// The application owns one instance (created in `main`) and QML reaches it as the singleton
/// `LanguageManager`. Changing the language installs the translator and asks the QML engine to
/// re-evaluate every `qsTr()` binding, so no restart is needed.
class LanguageManager : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    /// Requested language: "system" (follow the OS UI language) or a code of `availableLanguages`.
    /// Persisted by the application (`main` forwards `languageChanged` to `Settings`).
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY languageChanged)
    /// Language actually in use (never "system").
    Q_PROPERTY(QString effectiveLanguage READ effectiveLanguage NOTIFY languageChanged)
    Q_PROPERTY(QStringList availableLanguages READ availableLanguages CONSTANT)

public:
    /// @param resourceDir directory holding the `pulse_<code>.qm` files (see `defaultResourceDir`).
    ///
    /// Deliberately NOT default-constructible: the QML engine would otherwise instantiate its own
    /// copy of the singleton instead of calling `create`, and the UI would drive an instance
    /// unknown to the application (language never applied nor persisted).
    explicit LanguageManager(QString resourceDir, QObject* parent = nullptr);
    ~LanguageManager() override;

    /// Singleton factory used by the QML engine: returns the application instance.
    static LanguageManager* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    /// Embedded directory holding the compiled translations.
    [[nodiscard]] static QString defaultResourceDir();

    /// Engine to retranslate when the language changes (may be null, e.g. in tests).
    void setEngine(QQmlEngine* engine);

    [[nodiscard]] QString language() const;
    void setLanguage(const QString& language);
    [[nodiscard]] QString effectiveLanguage() const;
    [[nodiscard]] static QStringList availableLanguages();

    /// Pure resolution rule. @p requested is "system" or a language code; @p uiLanguages is the OS
    /// preference list (e.g. `QLocale::uiLanguages()`: "fr-CA", "en_US"). Returns a supported
    /// code, falling back to "en".
    [[nodiscard]] static QString resolveLanguage(const QString& requested,
                                                 const QStringList& uiLanguages);

signals:
    void languageChanged();

private:
    void apply(const QString& effective);

    QString m_resourceDir;
    QString m_language;
    QString m_effective;
    QTranslator m_translator;
    QQmlEngine* m_engine = nullptr;
};

} // namespace pulse::ui

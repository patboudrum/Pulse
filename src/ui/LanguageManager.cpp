#include "ui/LanguageManager.h"

#include <QCoreApplication>
#include <QDebug>
#include <QJSEngine>
#include <QLocale>
#include <QQmlEngine>
#include <QRegularExpression>

#include <utility>

namespace pulse::ui {

namespace {

const QString kSystem = QStringLiteral("system");
const QString kSource = QStringLiteral("en"); // language of the strings in the source code

LanguageManager* g_instance = nullptr;

/// "fr-CA" / "fr_CA" / "FR" → "fr".
QString baseLanguage(const QString& tag) {
    const qsizetype end = tag.indexOf(QRegularExpression(QStringLiteral("[-_]")));
    return tag.left(end < 0 ? tag.size() : end).toLower();
}

} // namespace

LanguageManager::LanguageManager(QString resourceDir, QObject* parent)
    : QObject(parent), m_resourceDir(std::move(resourceDir)), m_language(kSystem),
      m_effective(kSource) {
    if (g_instance == nullptr) {
        g_instance = this;
    }
    apply(resolveLanguage(m_language, QLocale::system().uiLanguages()));
}

LanguageManager::~LanguageManager() {
    QCoreApplication::removeTranslator(&m_translator);
    if (g_instance == this) {
        g_instance = nullptr;
    }
}

LanguageManager* LanguageManager::create(QQmlEngine* qmlEngine, QJSEngine* /*jsEngine*/) {
    if (g_instance != nullptr) {
        // The application owns the instance: the engine must not delete it.
        QJSEngine::setObjectOwnership(g_instance, QJSEngine::CppOwnership);
        g_instance->setEngine(qmlEngine);
    }
    return g_instance;
}

QString LanguageManager::defaultResourceDir() {
    return QStringLiteral(":/i18n");
}

void LanguageManager::setEngine(QQmlEngine* engine) {
    m_engine = engine;
}

QString LanguageManager::language() const {
    return m_language;
}

QString LanguageManager::effectiveLanguage() const {
    return m_effective;
}

QStringList LanguageManager::availableLanguages() {
    return {QStringLiteral("en"), QStringLiteral("fr")};
}

QString LanguageManager::resolveLanguage(const QString& requested, const QStringList& uiLanguages) {
    const QStringList supported = availableLanguages();
    if (requested != kSystem) {
        const QString base = baseLanguage(requested);
        return supported.contains(base) ? base : kSource;
    }
    for (const QString& tag : uiLanguages) {
        const QString base = baseLanguage(tag);
        if (supported.contains(base)) {
            return base;
        }
    }
    return kSource;
}

void LanguageManager::setLanguage(const QString& language) {
    const QString requested = language.trimmed().toLower();
    if (requested != kSystem && !availableLanguages().contains(requested)) {
        qWarning() << "LanguageManager: unsupported language" << language;
        return;
    }
    if (requested == m_language) {
        return;
    }
    m_language = requested;
    apply(resolveLanguage(m_language, QLocale::system().uiLanguages()));
    emit languageChanged();
}

void LanguageManager::apply(const QString& effective) {
    QCoreApplication::removeTranslator(&m_translator);
    QString applied = kSource;
    if (effective != kSource) {
        if (m_translator.load(QStringLiteral("pulse_%1").arg(effective), m_resourceDir)) {
            QCoreApplication::installTranslator(&m_translator);
            applied = effective;
        } else {
            qWarning() << "LanguageManager: no translation file for" << effective << "in"
                       << m_resourceDir << "- falling back to" << kSource;
        }
    }
    m_effective = applied;
    if (m_engine != nullptr) {
        m_engine->retranslate();
    }
}

} // namespace pulse::ui

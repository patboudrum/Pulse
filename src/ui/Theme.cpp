#include "ui/Theme.h"

#include <QDebug>
#include <QFile>
#include <QJSEngine>
#include <QQmlEngine>

namespace pulse::ui {

namespace {

const QString kDefaultName = QStringLiteral("Pulse Glass Dark");

Theme* g_instance = nullptr;

} // namespace

Theme::Theme(QObject* parent) : QObject(parent), m_name(kDefaultName) {
    if (g_instance == nullptr) {
        g_instance = this;
    }
    QFile file(QString::fromLatin1(kBuiltinSkinPath));
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "Theme: built-in skin not found, using compiled-in defaults";
        return;
    }
    QString error;
    if (!applyJson(file.readAll(), &error)) {
        qWarning() << "Theme: built-in skin is invalid, using compiled-in defaults:" << error;
    }
}

Theme::~Theme() {
    if (g_instance == this) {
        g_instance = nullptr;
    }
}

Theme* Theme::create(QQmlEngine* qmlEngine, QJSEngine* /*jsEngine*/) {
    if (g_instance != nullptr) {
        // The application owns the instance: the engine must not delete it.
        QJSEngine::setObjectOwnership(g_instance, QJSEngine::CppOwnership);
        return g_instance;
    }
    return new Theme(qmlEngine);
}

void Theme::applyTokens(const skins::ThemeTokens& tokens, const QString& name,
                        const skins::PlayerLayout& layout) {
    m_tokens = tokens;
    m_layout = layout;
    m_name = name.isEmpty() ? kDefaultName : name;
    ++m_revision;
    emit tokensChanged();
    emit animationMsChanged();
}

void Theme::setReduceMotion(bool reduce) {
    if (reduce == m_reduceMotion) {
        return;
    }
    m_reduceMotion = reduce;
    emit reduceMotionChanged();
    emit animationMsChanged();
}

bool Theme::applyJson(const QByteArray& json, QString* error) {
    const skins::ParsedTheme parsed = skins::parseTheme(json);
    if (!parsed.ok()) {
        if (error != nullptr) {
            *error = parsed.error;
        }
        return false;
    }
    const QString name = parsed.name.isEmpty() ? kDefaultName : parsed.name;
    if (parsed.tokens != m_tokens || name != m_name || m_layout != skins::PlayerLayout{}) {
        applyTokens(parsed.tokens, name);
    }
    return true;
}

} // namespace pulse::ui

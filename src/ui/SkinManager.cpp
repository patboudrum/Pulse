#include "ui/SkinManager.h"

#include "ui/IconProvider.h"
#include "ui/Theme.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFontDatabase>
#include <QImage>
#include <QJSEngine>
#include <QLoggingCategory>
#include <QMutexLocker>
#include <QQmlEngine>
#include <QUrl>
#include <QVariantMap>

#include <utility>

namespace pulse::ui {

namespace {

Q_LOGGING_CATEGORY(lcSkinManager, "pulse.ui.skins")

SkinManager* g_instance = nullptr;

QVariantMap describe(const skins::SkinInfo& info, bool active) {
    QVariantMap row;
    row[QStringLiteral("id")] = info.id;
    row[QStringLiteral("name")] = info.valid() ? info.metadata.name : info.id;
    row[QStringLiteral("author")] = info.metadata.author;
    row[QStringLiteral("version")] = info.metadata.version;
    row[QStringLiteral("license")] = info.metadata.license;
    row[QStringLiteral("description")] = info.metadata.description;
    row[QStringLiteral("builtin")] = info.builtin;
    row[QStringLiteral("valid")] = info.valid();
    row[QStringLiteral("error")] = info.error;
    row[QStringLiteral("hasPreview")] = info.valid() && info.hasPreview;
    row[QStringLiteral("active")] = active;

    const skins::ThemeTokens& tokens = info.tokens;
    QVariantMap colors;
    colors[QStringLiteral("glassTint")] = tokens.glassTint;
    colors[QStringLiteral("solidTint")] = tokens.solidTint;
    colors[QStringLiteral("border")] = tokens.border;
    colors[QStringLiteral("text")] = tokens.text;
    colors[QStringLiteral("textMuted")] = tokens.textMuted;
    colors[QStringLiteral("accent")] = tokens.accent;
    colors[QStringLiteral("spectrumStart")] = tokens.spectrumStart;
    colors[QStringLiteral("spectrumEnd")] = tokens.spectrumEnd;
    row[QStringLiteral("colors")] = colors;
    row[QStringLiteral("cornerRadius")] = tokens.cornerRadius;
    return row;
}

} // namespace

SkinPreviewProvider::SkinPreviewProvider(std::shared_ptr<SkinPreviewSource> source)
    : QQuickImageProvider(QQuickImageProvider::Image), m_source(std::move(source)) {}

QImage SkinPreviewProvider::requestImage(const QString& id, QSize* size,
                                         const QSize& /*requestedSize*/) {
    const qsizetype queryAt = id.indexOf(QLatin1Char('?'));
    const QString skinId = queryAt < 0 ? id : id.left(queryAt);

    std::optional<skins::SkinInfo> info;
    if (skins::isValidSkinId(skinId)) {
        const QMutexLocker lock(&m_source->mutex);
        info = m_source->catalog.find(skinId);
    }
    QImage image;
    if (info && info->valid() && info->hasPreview) {
        // The file is read outside the lock: the catalog is only a list of places.
        if (const auto png = skins::loadSkinPreviewFromLocation(info->location, nullptr)) {
            image = QImage::fromData(*png, "PNG");
        }
    }
    if (size != nullptr) {
        *size = image.size();
    }
    return image;
}

SkinManager::SkinManager(skins::SkinCatalog catalog, Theme& theme, QObject* parent)
    : QObject(parent), m_catalog(std::move(catalog)), m_theme(theme),
      m_previewSource(std::make_shared<SkinPreviewSource>(m_catalog)),
      m_activeId(QLatin1StringView(skins::kDefaultSkinId)) {
    if (g_instance == nullptr) {
        g_instance = this;
    }
}

SkinManager::~SkinManager() {
    if (g_instance == this) {
        g_instance = nullptr;
    }
    for (const int id : std::as_const(m_fontIds)) {
        QFontDatabase::removeApplicationFont(id);
    }
}

SkinManager* SkinManager::create(QQmlEngine* /*qmlEngine*/, QJSEngine* /*jsEngine*/) {
    if (g_instance != nullptr) {
        // The application owns the instance: the engine must not delete it.
        QJSEngine::setObjectOwnership(g_instance, QJSEngine::CppOwnership);
    }
    return g_instance;
}

QString SkinManager::builtinSkinsDir() {
    return QStringLiteral(":/qt/qml/Pulse/Ui/skins");
}

QQuickImageProvider* SkinManager::createPreviewProvider() const {
    return new SkinPreviewProvider(m_previewSource);
}

void SkinManager::start(const QString& requestedId) {
    rescan();
    const skins::ResolvedSkin resolved = m_catalog.resolve(requestedId);
    QString error;
    if (!install(resolved.skin, &error)) {
        // A font of the chosen skin was refused: the plain default, which has no font of its own.
        qCWarning(lcSkinManager) << "skin" << resolved.skin.id << "cannot be installed:" << error;
        if (const auto fallback = m_catalog.load(QLatin1StringView(skins::kDefaultSkinId))) {
            if (install(*fallback, &error)) {
                setFailed(requestedId, error);
                refreshList();
                return;
            }
        }
        setFailed(requestedId, error);
        return;
    }
    if (resolved.fallback) {
        setFailed(requestedId, resolved.reason);
    } else {
        setFailed({}, {});
    }
    refreshList();
}

bool SkinManager::install(const skins::Skin& skin, QString* error) {
    // 1. Everything that can be refused, before anything changes.
    QList<int> newFonts;
    for (const skins::SkinFont& font : skin.fonts) {
        const int id = QFontDatabase::addApplicationFontFromData(font.data);
        if (id < 0) {
            for (const int added : std::as_const(newFonts)) {
                QFontDatabase::removeApplicationFont(added);
            }
            if (error != nullptr) {
                *error = QStringLiteral("%1: the font cannot be loaded").arg(font.path);
            }
            return false;
        }
        newFonts.push_back(id);
    }

    // 2. The swap itself: nothing here can fail.
    QHash<QString, QByteArray> icons;
    for (const skins::SkinIcon& icon : skin.icons) {
        icons.insert(icon.name, icon.svg);
    }
    setSkinIcons(icons);
    m_theme.applyTokens(skin.tokens, skin.metadata.name, skin.layout);

    // 3. The previous skin's fonts go once nothing asks for them any more.
    for (const int id : std::as_const(m_fontIds)) {
        QFontDatabase::removeApplicationFont(id);
    }
    m_fontIds = newFonts;

    if (m_activeId != skin.id) {
        m_activeId = skin.id;
        emit activeSkinChanged();
    }
    return true;
}

void SkinManager::setFailed(const QString& skin, const QString& reason) {
    if (skin == m_failedSkin && reason == m_failedReason) {
        return;
    }
    m_failedSkin = skin;
    m_failedReason = reason;
    emit failedChanged();
}

bool SkinManager::apply(const QString& id) {
    if (id == m_activeId && m_failedSkin.isEmpty()) {
        return true; // already the one in use
    }
    QString error;
    const auto skin = m_catalog.load(id, &error);
    if (!skin || !install(*skin, &error)) {
        qCWarning(lcSkinManager) << "cannot switch to skin" << id << ":" << error;
        setFailed(id, error);
        return false;
    }
    setFailed({}, {});
    refreshList();
    emit skinChosen(id);
    return true;
}

void SkinManager::rescan() {
    m_catalog.rescan();
    {
        const QMutexLocker lock(&m_previewSource->mutex);
        m_previewSource->catalog = m_catalog;
    }
    ++m_revision;
    refreshList();
}

void SkinManager::refreshList() {
    m_list.clear();
    for (const skins::SkinInfo& info : m_catalog.skins()) {
        m_list.push_back(describe(info, info.id == m_activeId));
    }
    emit skinsChanged();
}

bool SkinManager::openUserFolder() {
    const QString dir = m_catalog.userDir();
    if (dir.isEmpty() || !QDir().mkpath(dir)) {
        qCWarning(lcSkinManager) << "cannot create the skins folder" << dir;
        return false;
    }
    return QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

} // namespace pulse::ui

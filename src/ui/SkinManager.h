#pragma once

#include "skins/SkinLoader.h"

#include <QList>
#include <QMutex>
#include <QObject>
#include <QQuickImageProvider>
#include <QString>
#include <QVariantList>

#include <QtQml/qqmlregistration.h>

#include <memory>

class QJSEngine;
class QQmlEngine;

namespace pulse::ui {

class Theme;

/// The skins found on disk, shared between the manager and the preview image provider (which
/// reads them on Qt's image threads).
struct SkinPreviewSource {
    QMutex mutex;
    skins::SkinCatalog catalog;

    explicit SkinPreviewSource(skins::SkinCatalog initial) : catalog(std::move(initial)) {}
};

/// Image provider behind `image://pulse-skin-preview/<skin id>?v=<n>`: the preview PNG that a
/// skin declares. Gives a null image if the skin has none or is unusable.
class SkinPreviewProvider : public QQuickImageProvider {
public:
    explicit SkinPreviewProvider(std::shared_ptr<SkinPreviewSource> source);

    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;

private:
    std::shared_ptr<SkinPreviewSource> m_source;
};

/// Chooses and applies the skin (QML singleton `SkinManager`, used by the skin selector).
///
/// A skin is read completely and checked before anything changes, so a switch either happens as a
/// whole (tokens, fonts and icons together, without restarting) or not at all: a skin that cannot
/// be used leaves the current look alone and says why (`failedSkin`, `failedReason`).
class SkinManager : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    /// One map per skin found: `id`, `name`, `author`, `version`, `license`, `description`,
    /// `builtin`, `valid`, `error` (empty if valid), `hasPreview`, `active`, and the `colors`
    /// (`glassTint`, `solidTint`, `border`, `text`, `textMuted`, `accent`, `spectrumStart`,
    /// `spectrumEnd`) and `cornerRadius` the selector draws a sample from.
    Q_PROPERTY(QVariantList skins READ skins NOTIFY skinsChanged)
    /// Id of the skin in use.
    Q_PROPERTY(QString activeSkin READ activeSkin NOTIFY activeSkinChanged)
    /// The skin that was asked for but could not be used (at start-up, or the last switch that
    /// failed), and why. Empty after a successful switch.
    Q_PROPERTY(QString failedSkin READ failedSkin NOTIFY failedChanged)
    Q_PROPERTY(QString failedReason READ failedReason NOTIFY failedChanged)
    /// Where the user drops skins.
    Q_PROPERTY(QString userDir READ userDir CONSTANT)
    /// Grows with every scan: part of the preview URLs, so edited previews are read again.
    Q_PROPERTY(int revision READ revision NOTIFY skinsChanged)

public:
    /// Deliberately NOT default-constructible (see `LanguageManager`): the application owns the
    /// instance, and the theme it drives must be the one QML sees.
    SkinManager(skins::SkinCatalog catalog, Theme& theme, QObject* parent = nullptr);
    ~SkinManager() override;

    /// Singleton factory used by the QML engine: returns the application instance.
    static SkinManager* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    /// Built-in skins (embedded in the application).
    [[nodiscard]] static QString builtinSkinsDir();

    /// Scans the skins and applies @p requestedId, or the default skin if that one is unknown or
    /// unusable (then `failedSkin` / `failedReason` say so). Not a user choice: `skinChosen` is not
    /// emitted, so a missing skin does not erase the preference.
    void start(const QString& requestedId);

    /// The provider of `image://pulse-skin-preview/`; give it to the QML engine.
    [[nodiscard]] QQuickImageProvider* createPreviewProvider() const;

    [[nodiscard]] QVariantList skins() const { return m_list; }
    [[nodiscard]] QString activeSkin() const { return m_activeId; }
    [[nodiscard]] QString failedSkin() const { return m_failedSkin; }
    [[nodiscard]] QString failedReason() const { return m_failedReason; }
    [[nodiscard]] QString userDir() const { return m_catalog.userDir(); }
    [[nodiscard]] int revision() const { return m_revision; }

    /// Switches to the skin @p id. On failure nothing changes, `failedSkin` / `failedReason` are
    /// set and false is returned.
    Q_INVOKABLE bool apply(const QString& id);

    /// Looks at the skins folders again (a skin was dropped in, removed or edited).
    Q_INVOKABLE void rescan();

    /// Opens the user's skins folder in the file manager, creating it first. False if it cannot be
    /// created or opened.
    Q_INVOKABLE bool openUserFolder();

signals:
    void skinsChanged();
    void activeSkinChanged();
    void failedChanged();
    /// The user switched to this skin: the application remembers it.
    void skinChosen(const QString& id);

private:
    /// Puts @p skin on screen: fonts, icons, tokens. False (nothing changed) if a font is refused.
    bool install(const skins::Skin& skin, QString* error);
    void setFailed(const QString& skin, const QString& reason);
    void refreshList();

    skins::SkinCatalog m_catalog;
    Theme& m_theme;
    std::shared_ptr<SkinPreviewSource> m_previewSource;
    QVariantList m_list;
    QString m_activeId;
    QList<int> m_fontIds; ///< application fonts registered for the active skin
    QString m_failedSkin;
    QString m_failedReason;
    int m_revision = 0;
};

} // namespace pulse::ui

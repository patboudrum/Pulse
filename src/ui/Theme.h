#pragma once

#include "skins/SkinLayout.h"
#include "skins/ThemeTokens.h"

#include <QByteArray>
#include <QColor>
#include <QObject>
#include <QString>
#include <QStringList>

#include <QtQml/qqmlregistration.h>

class QJSEngine;
class QQmlEngine;

namespace pulse::ui {

/// QML view of the active theme: one read-only property per design token, and the player layout
/// the skin asks for (`player…`, ADR-0034).
///
/// All properties share the `tokensChanged` signal, so QML bindings are re-evaluated when a new
/// theme is applied (hot swap, driven by `SkinManager`). QML usage: `color: Theme.text`.
///
/// The application owns one instance (created in `main`, the first one constructed) and QML
/// reaches it as the singleton `Theme`.
class Theme : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QString skinName READ skinName NOTIFY tokensChanged)
    /// Grows each time a skin is applied. Resources a skin can replace (icons) are requested with
    /// it in their URL, so the images are loaded again after a swap.
    Q_PROPERTY(int skinRevision READ skinRevision NOTIFY tokensChanged)

    // colours
    Q_PROPERTY(QColor glassTint READ glassTint NOTIFY tokensChanged)
    Q_PROPERTY(QColor solidTint READ solidTint NOTIFY tokensChanged)
    Q_PROPERTY(QColor border READ border NOTIFY tokensChanged)
    Q_PROPERTY(QColor text READ text NOTIFY tokensChanged)
    Q_PROPERTY(QColor textMuted READ textMuted NOTIFY tokensChanged)
    Q_PROPERTY(QColor hover READ hover NOTIFY tokensChanged)
    Q_PROPERTY(QColor pressed READ pressed NOTIFY tokensChanged)
    Q_PROPERTY(QColor danger READ danger NOTIFY tokensChanged)
    Q_PROPERTY(QColor focusRing READ focusRing NOTIFY tokensChanged)
    Q_PROPERTY(QColor accent READ accent NOTIFY tokensChanged)
    Q_PROPERTY(QColor spectrumStart READ spectrumStart NOTIFY tokensChanged)
    Q_PROPERTY(QColor spectrumEnd READ spectrumEnd NOTIFY tokensChanged)
    Q_PROPERTY(QColor shadowColor READ shadowColor NOTIFY tokensChanged)
    Q_PROPERTY(QColor insetTint READ insetTint NOTIFY tokensChanged)

    // metrics
    Q_PROPERTY(int cornerRadius READ cornerRadius NOTIFY tokensChanged)
    Q_PROPERTY(int titleBarHeight READ titleBarHeight NOTIFY tokensChanged)
    Q_PROPERTY(int resizeGrip READ resizeGrip NOTIFY tokensChanged)
    /// The length of the skin's transitions, 0 while motion is reduced.
    Q_PROPERTY(int animationMs READ animationMs NOTIFY animationMsChanged)
    /// The user asked for no transitions, slides or scrolling text (`Settings.reduceMotion`).
    /// Components with an animation of their own read it too.
    Q_PROPERTY(bool reduceMotion READ reduceMotion NOTIFY reduceMotionChanged)
    Q_PROPERTY(int shadowBlur READ shadowBlur NOTIFY tokensChanged)
    Q_PROPERTY(int shadowOffsetY READ shadowOffsetY NOTIFY tokensChanged)

    // fonts
    Q_PROPERTY(QString fontFamily READ fontFamily NOTIFY tokensChanged)
    Q_PROPERTY(QString fontFamilyDigital READ fontFamilyDigital NOTIFY tokensChanged)

    // player layout (see `skins::PlayerLayout`)
    Q_PROPERTY(QStringList playerZones READ playerZones NOTIFY tokensChanged)
    Q_PROPERTY(QString playerClock READ playerClock NOTIFY tokensChanged)
    Q_PROPERTY(int playerDisplayHeight READ playerDisplayHeight NOTIFY tokensChanged)
    Q_PROPERTY(QString playerVolumeBalance READ playerVolumeBalance NOTIFY tokensChanged)
    Q_PROPERTY(QString playerButtons READ playerButtons NOTIFY tokensChanged)
    Q_PROPERTY(int playerMargin READ playerMargin NOTIFY tokensChanged)

public:
    /// Resource path of the built-in default skin document.
    static constexpr auto kBuiltinSkinPath = ":/qt/qml/Pulse/Ui/skins/pulse-glass-dark/skin.json";

    /// Starts with the built-in "Pulse Glass Dark" tokens (from the embedded document; the
    /// compiled-in defaults if that document is unreadable).
    ///
    /// Deliberately NOT default-constructible (see `LanguageManager`): Qt would then make the QML
    /// singleton with `new Theme` and ignore `create`, and QML would see a theme the skin selector
    /// does not drive.
    explicit Theme(QObject* parent);
    ~Theme() override;

    /// Singleton factory used by the QML engine: returns the application instance (a private one
    /// if there is none, e.g. in a tool that loads the module without the application).
    static Theme* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    /// Validates @p json and, if valid, makes it the active theme. An invalid document is reported
    /// through @p error (when not null) and leaves the current theme untouched.
    bool applyJson(const QByteArray& json, QString* error = nullptr);

    /// Makes @p tokens, named @p name, with the player arrangement @p layout, the active theme and
    /// always notifies (a skin may differ from the previous one by its icons only). This is how a
    /// loaded `skins::Skin` is applied.
    void applyTokens(const skins::ThemeTokens& tokens, const QString& name,
                     const skins::PlayerLayout& layout = {});

    [[nodiscard]] const skins::ThemeTokens& tokens() const { return m_tokens; }
    [[nodiscard]] const skins::PlayerLayout& playerLayout() const { return m_layout; }
    [[nodiscard]] int skinRevision() const { return m_revision; }
    [[nodiscard]] QString skinName() const { return m_name; }

    [[nodiscard]] QColor glassTint() const { return m_tokens.glassTint; }
    [[nodiscard]] QColor solidTint() const { return m_tokens.solidTint; }
    [[nodiscard]] QColor border() const { return m_tokens.border; }
    [[nodiscard]] QColor text() const { return m_tokens.text; }
    [[nodiscard]] QColor textMuted() const { return m_tokens.textMuted; }
    [[nodiscard]] QColor hover() const { return m_tokens.hover; }
    [[nodiscard]] QColor pressed() const { return m_tokens.pressed; }
    [[nodiscard]] QColor danger() const { return m_tokens.danger; }
    [[nodiscard]] QColor focusRing() const { return m_tokens.focusRing; }
    [[nodiscard]] QColor accent() const { return m_tokens.accent; }
    [[nodiscard]] QColor spectrumStart() const { return m_tokens.spectrumStart; }
    [[nodiscard]] QColor spectrumEnd() const { return m_tokens.spectrumEnd; }
    [[nodiscard]] QColor shadowColor() const { return m_tokens.shadowColor; }
    [[nodiscard]] QColor insetTint() const { return m_tokens.insetTint; }

    [[nodiscard]] int cornerRadius() const { return m_tokens.cornerRadius; }
    [[nodiscard]] int titleBarHeight() const { return m_tokens.titleBarHeight; }
    [[nodiscard]] int resizeGrip() const { return m_tokens.resizeGrip; }
    [[nodiscard]] int animationMs() const { return m_reduceMotion ? 0 : m_tokens.animationMs; }
    [[nodiscard]] bool reduceMotion() const { return m_reduceMotion; }
    /// Called by `main` with the preference: the theme does not know about preferences.
    void setReduceMotion(bool reduce);
    [[nodiscard]] int shadowBlur() const { return m_tokens.shadowBlur; }
    [[nodiscard]] int shadowOffsetY() const { return m_tokens.shadowOffsetY; }

    [[nodiscard]] QString fontFamily() const { return m_tokens.fontFamily; }
    [[nodiscard]] QString fontFamilyDigital() const { return m_tokens.fontFamilyDigital; }

    [[nodiscard]] QStringList playerZones() const { return m_layout.zones; }
    [[nodiscard]] QString playerClock() const { return m_layout.clock; }
    [[nodiscard]] int playerDisplayHeight() const { return m_layout.displayHeight; }
    [[nodiscard]] QString playerVolumeBalance() const { return m_layout.volumeBalance; }
    [[nodiscard]] QString playerButtons() const { return m_layout.buttons; }
    [[nodiscard]] int playerMargin() const { return m_layout.margin; }

signals:
    void tokensChanged();
    void animationMsChanged();
    void reduceMotionChanged();

private:
    skins::ThemeTokens m_tokens;
    skins::PlayerLayout m_layout;
    QString m_name;
    int m_revision = 0;
    bool m_reduceMotion = false;
};

} // namespace pulse::ui

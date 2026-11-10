#pragma once

#include "platform/IWindowEffects.h"

#include <QObject>
#include <QPointer>
#include <QRegion>
#include <QSize>
#include <QString>
#include <QWindow>

#include <QtQml/qqmlregistration.h>

#include <memory>

namespace pulse::ui {

/// View-model of a frameless top-level window: glass (blur) state and native move/resize requests.
///
/// QML usage: `WindowChrome { id: chrome; window: root }` then bind visuals to `chrome.blurActive`.
class WindowChrome : public QObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QWindow* window READ window WRITE setWindow NOTIFY windowChanged)
    /// The compositor can blur behind the window (evaluated once the window is visible).
    Q_PROPERTY(bool blurSupported READ blurSupported NOTIFY stateChanged)
    /// Blur is currently enabled: the UI should use its translucent "glass" look.
    Q_PROPERTY(bool blurActive READ blurActive NOTIFY stateChanged)
    /// User option "reduce transparency": forces the opaque look. Bound in QML to the persisted
    /// preference (`Settings.reduceTransparency`); this class does not know about preferences.
    Q_PROPERTY(bool reduceTransparency READ reduceTransparency WRITE setReduceTransparency NOTIFY
                   reduceTransparencyChanged)
    Q_PROPERTY(int cornerRadius READ cornerRadius WRITE setCornerRadius NOTIFY cornerRadiusChanged)
    Q_PROPERTY(QString backendName READ backendName CONSTANT)

public:
    /// Uses the platform backend chosen by pulse::platform::createWindowEffects().
    explicit WindowChrome(QObject* parent = nullptr);
    /// Injects a backend (unit tests).
    explicit WindowChrome(std::unique_ptr<platform::IWindowEffects> effects,
                          QObject* parent = nullptr);
    ~WindowChrome() override;

    [[nodiscard]] QWindow* window() const;
    void setWindow(QWindow* window);

    [[nodiscard]] bool blurSupported() const;
    [[nodiscard]] bool blurActive() const;

    [[nodiscard]] bool reduceTransparency() const;
    void setReduceTransparency(bool reduce);

    [[nodiscard]] int cornerRadius() const;
    void setCornerRadius(int radius);

    [[nodiscard]] QString backendName() const;

    /// Asks the window system to start an interactive move (works on Wayland and X11).
    Q_INVOKABLE bool startMove();
    /// Asks the window system to start an interactive resize; @p edges is a Qt::Edges bit mask.
    Q_INVOKABLE bool startResize(int edges);
    /// Re-evaluates and re-applies the blur state.
    Q_INVOKABLE void refresh();

    /// Region of a rounded rectangle of @p size, used to restrict the compositor blur to the
    /// visible (rounded) shape. A radius <= 0 gives the full rectangle.
    [[nodiscard]] static QRegion roundedRegion(QSize size, int radius);

signals:
    void windowChanged();
    void stateChanged();
    void reduceTransparencyChanged();
    void cornerRadiusChanged();

private:
    void apply();

    std::unique_ptr<platform::IWindowEffects> m_effects;
    QPointer<QWindow> m_window;
    bool m_reduceTransparency = false;
    bool m_blurSupported = false;
    bool m_blurActive = false;
    int m_cornerRadius = 12;
};

} // namespace pulse::ui

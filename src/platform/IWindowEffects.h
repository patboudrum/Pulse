#pragma once

#include <QRegion>
#include <QString>

class QWindow;

namespace pulse::platform {

/// Abstraction over the compositor / OS "blur behind window" capability.
///
/// Implementations: KWin (Linux, through KDE Frameworks KWindowSystem), DWM acrylic (Windows 11),
/// and a null fallback. The UI never talks to platform APIs directly; it only uses this interface.
class IWindowEffects {
public:
    IWindowEffects() = default;
    IWindowEffects(const IWindowEffects&) = delete;
    IWindowEffects& operator=(const IWindowEffects&) = delete;
    virtual ~IWindowEffects() = default;

    /// Short human readable backend name, used for diagnostics (e.g. "kwin", "dwm", "none").
    [[nodiscard]] virtual QString backendName() const = 0;

    /// True when the compositor can blur the content behind windows right now.
    [[nodiscard]] virtual bool isBlurAvailable() const = 0;

    /// Enables or disables blur behind @p window. @p region (window coordinates) restricts the
    /// blur; an empty region means the whole window. The window must be visible (native handle
    /// created).
    /// @return true if blur is enabled for the window after the call.
    virtual bool setBlurBehind(QWindow* window, bool enabled, const QRegion& region) = 0;
};

} // namespace pulse::platform

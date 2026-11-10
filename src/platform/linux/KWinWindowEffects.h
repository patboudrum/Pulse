#pragma once

#include "platform/IWindowEffects.h"

namespace pulse::platform {

/// Blur-behind through KDE Frameworks KWindowSystem (KWin, Wayland and X11).
/// Availability is queried at runtime: other compositors simply report "not available".
class KWinWindowEffects final : public IWindowEffects {
public:
    [[nodiscard]] QString backendName() const override;
    [[nodiscard]] bool isBlurAvailable() const override;
    bool setBlurBehind(QWindow* window, bool enabled, const QRegion& region) override;
};

} // namespace pulse::platform

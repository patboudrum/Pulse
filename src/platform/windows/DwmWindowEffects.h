#pragma once

#include "platform/IWindowEffects.h"

namespace pulse::platform {

/// Acrylic backdrop on Windows 11 22H2+ (DWMWA_SYSTEMBACKDROP_TYPE).
/// TODO(phase 11.2): validate on a real Windows 11 machine (not tested during phase 1.2).
class DwmWindowEffects final : public IWindowEffects {
public:
    [[nodiscard]] QString backendName() const override;
    [[nodiscard]] bool isBlurAvailable() const override;
    bool setBlurBehind(QWindow* window, bool enabled, const QRegion& region) override;
};

} // namespace pulse::platform

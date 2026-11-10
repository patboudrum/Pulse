#pragma once

#include "platform/IWindowEffects.h"

namespace pulse::platform {

/// Fallback backend: no blur available. The UI then uses an (almost) opaque background.
class NullWindowEffects final : public IWindowEffects {
public:
    explicit NullWindowEffects(QString reason = QStringLiteral("none"));

    [[nodiscard]] QString backendName() const override;
    [[nodiscard]] bool isBlurAvailable() const override;
    bool setBlurBehind(QWindow* window, bool enabled, const QRegion& region) override;

private:
    QString m_name;
};

} // namespace pulse::platform

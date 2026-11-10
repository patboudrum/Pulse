#include "platform/linux/KWinWindowEffects.h"

#include <QWindow>

#include <KWindowEffects>

namespace pulse::platform {

QString KWinWindowEffects::backendName() const {
    return QStringLiteral("kwin (KWindowSystem)");
}

bool KWinWindowEffects::isBlurAvailable() const {
    return KWindowEffects::isEffectAvailable(KWindowEffects::BlurBehind);
}

bool KWinWindowEffects::setBlurBehind(QWindow* window, bool enabled, const QRegion& region) {
    if (window == nullptr || !isBlurAvailable()) {
        return false;
    }
    KWindowEffects::enableBlurBehind(window, enabled, region);
    return enabled;
}

} // namespace pulse::platform

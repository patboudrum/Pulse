#include "platform/NullWindowEffects.h"

#include <utility>

namespace pulse::platform {

NullWindowEffects::NullWindowEffects(QString reason) : m_name(std::move(reason)) {}

QString NullWindowEffects::backendName() const {
    return m_name;
}

bool NullWindowEffects::isBlurAvailable() const {
    return false;
}

bool NullWindowEffects::setBlurBehind(QWindow* /*window*/, bool /*enabled*/,
                                      const QRegion& /*region*/) {
    return false;
}

} // namespace pulse::platform

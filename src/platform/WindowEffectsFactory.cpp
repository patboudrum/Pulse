#include "platform/WindowEffectsFactory.h"

#include "platform/NullWindowEffects.h"

#if defined(PULSE_PLATFORM_KWINDOWSYSTEM)
#include "platform/linux/KWinWindowEffects.h"
#elif defined(PULSE_PLATFORM_DWM)
#include "platform/windows/DwmWindowEffects.h"
#endif

namespace pulse::platform {

std::unique_ptr<IWindowEffects> createWindowEffects() {
#if defined(PULSE_PLATFORM_KWINDOWSYSTEM)
    return std::make_unique<KWinWindowEffects>();
#elif defined(PULSE_PLATFORM_DWM)
    return std::make_unique<DwmWindowEffects>();
#else
    return std::make_unique<NullWindowEffects>(QStringLiteral("none (no blur backend built)"));
#endif
}

} // namespace pulse::platform

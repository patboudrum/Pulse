#include "core/AppInfo.h"

namespace pulse::core {

std::string_view appName() {
    return "PULSE";
}

std::string_view appVersion() {
    return PULSE_VERSION_STRING;
}

std::string_view appId() {
    return PULSE_APP_ID;
}

} // namespace pulse::core

#pragma once

#include <string_view>

namespace pulse::core {

/// Human-readable application name.
std::string_view appName();

/// Semantic version of the application (e.g. "1.0.0").
std::string_view appVersion();

/// Reverse-DNS application identifier (Flatpak, AppStream, desktop file).
std::string_view appId();

} // namespace pulse::core

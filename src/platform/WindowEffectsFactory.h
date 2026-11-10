#pragma once

#include "platform/IWindowEffects.h"

#include <memory>

namespace pulse::platform {

/// Creates the best available window-effects backend for the current OS / build configuration.
/// Never returns null: falls back to NullWindowEffects.
[[nodiscard]] std::unique_ptr<IWindowEffects> createWindowEffects();

} // namespace pulse::platform

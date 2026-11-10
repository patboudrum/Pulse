#pragma once

#include <algorithm>

namespace pulse::audio {

struct ChannelGains {
    float left = 1.0F;
    float right = 1.0F;
};

/// Per-channel gains for a master @p volume (0..1, linear) and a @p balance (-1 = full left,
/// 0 = centre, +1 = full right). Classic player behaviour: moving the balance attenuates only the
/// opposite channel and leaves the nearer one untouched. Inputs are clamped.
[[nodiscard]] constexpr ChannelGains channelGains(float volume, float balance) {
    const float v = std::clamp(volume, 0.0F, 1.0F);
    const float b = std::clamp(balance, -1.0F, 1.0F);
    return {v * std::min(1.0F, 1.0F - b), v * std::min(1.0F, 1.0F + b)};
}

} // namespace pulse::audio

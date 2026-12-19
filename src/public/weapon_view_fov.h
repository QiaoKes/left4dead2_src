// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cmath>

namespace weapon_view {
inline constexpr int DefaultWorldFov = 106;

// UI values are horizontal degrees at 16:9. Source stores a 4:3 angle
// until Render applies the actual viewport ratio. Preserve native zoom,
// camera overrides and the exact 90-degree default (106.2602 at 16:9).
inline float WorldFov(float native, float defaultFov, int requested) {
    if (native != defaultFov || requested == DefaultWorldFov)
        return native;
    const int degrees = requested < 60 ? 60 : requested > 120 ? 120 : requested;
    constexpr double halfRadians = 3.14159265358979323846 / 360.0;
    return static_cast<float>(std::atan(std::tan(degrees * halfRadians) * 0.75) / halfRadians);
}
}

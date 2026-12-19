// SPDX-License-Identifier: GPL-3.0-only
#pragma once

namespace weapon_hand {
// L4D2 already normalizes left-built weapons to the right. AllowFlipping
// controls the additional player override, never the original correction.
constexpr bool Flip(bool builtRight, bool allow, bool rightHand, bool localFirstPerson, bool singleGun) {
    const bool left = !rightHand && allow && localFirstPerson && singleGun;
    return builtRight == left;
}

// Source's view-space left axis is row 1. Reflect position and the basis.
template<class Matrix>
inline void Reflect(Matrix &viewSpace) {
    for (int column = 0; column < 4; ++column)
        viewSpace[1][column] = -viewSpace[1][column];
}
} // namespace weapon_hand

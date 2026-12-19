// SPDX-License-Identifier: GPL-3.0-only
#include "../../src/public/weapon_hand_rules.h"
#include <gtest/gtest.h>

TEST(WeaponHand, PreserveNativeHandAndOptOut) {
    for (bool builtRight : {false, true}) {
        EXPECT_EQ(weapon_hand::Flip(builtRight, true, true, true, true), !builtRight);
        EXPECT_EQ(weapon_hand::Flip(builtRight, false, false, true, true), !builtRight);
        EXPECT_EQ(weapon_hand::Flip(builtRight, true, false, false, true), !builtRight);
        EXPECT_EQ(weapon_hand::Flip(builtRight, true, false, true, false), !builtRight);
        EXPECT_EQ(weapon_hand::Flip(builtRight, true, false, true, true), builtRight);
    }
}

TEST(WeaponHand, CameraCompensationRestoresPositionAndBasis) {
    float matrix[3][4] = {{0, -1, 0, 12}, {1, 0, 0, -5}, {0, 0, 1, 3}};
    weapon_hand::Reflect(matrix);
    EXPECT_EQ(matrix[0][1], -1);
    EXPECT_EQ(matrix[1][0], -1);
    EXPECT_EQ(matrix[1][3], 5);
    EXPECT_EQ(matrix[2][3], 3);
    weapon_hand::Reflect(matrix);
    EXPECT_EQ(matrix[1][0], 1);
    EXPECT_EQ(matrix[1][3], -5);
}

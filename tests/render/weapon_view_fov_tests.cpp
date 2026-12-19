// SPDX-License-Identifier: GPL-3.0-only
#include "../../src/public/weapon_view_fov.h"
#include <gtest/gtest.h>

namespace {
using weapon_view::WorldFov;

TEST(WeaponViewFov, StockProjectionAndNativeZoomAreExact) {
    EXPECT_EQ(WorldFov(90.f,90.f,106),90.f);
    EXPECT_EQ(WorldFov(85.f,85.f,106),85.f);
    for (float view : {15.f,40.f,89.99f,95.f})
        EXPECT_EQ(WorldFov(view,90.f,120),view);
}

TEST(WeaponViewFov, HorizontalDegreesRoundTripAtWidescreenAspect) {
    constexpr double radians = 3.14159265358979323846 / 360;
    double last = 0;
    for (int setting=60; setting<=120; ++setting) {
        const double source = WorldFov(90.f,90.f,setting);
        const double actual = std::atan(std::tan(source*radians) * (16./9.) / (4./3.)) / radians;
        EXPECT_NEAR(actual,setting==106 ? 106.2602047 : setting,0.0001);
        EXPECT_GT(actual,last);
        last = actual;
    }
}

TEST(WeaponViewFov, ChangingSettingsWithoutATickDoesNotAccumulate) {
    EXPECT_EQ(WorldFov(90,90,0),WorldFov(90,90,60));
    EXPECT_EQ(WorldFov(90,90,360),WorldFov(90,90,120));
    EXPECT_LT(WorldFov(90,90,60),90);
    EXPECT_GT(WorldFov(90,90,120),90);
    EXPECT_EQ(WorldFov(90,90,106),90);
}
}

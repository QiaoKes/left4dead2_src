// SPDX-License-Identifier: GPL-3.0-only
#include "../../src/public/weapon_pose_events_rules.h"
#include <gtest/gtest.h>

namespace {
using namespace weapon_pose::event_detail;

TEST(WeaponPoseEvents, MechanicalCuesOnly) {
    EXPECT_TRUE(MechanicalCue("Weapon_MP5Navy.ClipOut"));
    EXPECT_TRUE(MechanicalCue("SMG.ItemPickupREtract"));
    EXPECT_TRUE(MechanicalCue("Rifle_Desert.slideback"));
    EXPECT_TRUE(MechanicalCue("Mythic_Alternator_Apex.T1_inspect_IP_servo"));
    EXPECT_FALSE(MechanicalCue("Pathfinder.Inspect_Humming"));
    EXPECT_FALSE(MechanicalCue("Pistol.Single"));
    EXPECT_FALSE(MechanicalCue("!command;other.ClipIn"));
    EXPECT_TRUE(MechanicalWave(")weapons/mp5navy/gunother/mp5_clipout.wav"));
    EXPECT_TRUE(MechanicalWave(R"(<MuisId-Mei\Apex\Wpn\Inspect\servo.wav)"));
    EXPECT_FALSE(MechanicalWave("weapons/mp5navy/gunfire/fire.wav"));
    EXPECT_FALSE(MechanicalWave("weapons/mp5navy/gunother/../../escape.wav"));
    EXPECT_FALSE(MechanicalWave("!weapons/mp5navy/gunother/fire.wav"));
}

TEST(WeaponPoseEvents, FirstSampleAndRepeatedDraw) {
    EXPECT_TRUE((Window{-1,0,0,0}.Crossed(0)));
    EXPECT_FALSE((Window{0,0,0,0}.Crossed(0)));
    EXPECT_FALSE((Window{.2f,.5f,0,0}.Crossed(.2f)));
    EXPECT_TRUE((Window{.2f,.5f,0,0}.Crossed(.5f)));
    EXPECT_FALSE((Window{.5f,.4f,0,0}.Crossed(.45f)));
}

TEST(WeaponPoseEvents, WrapOnlyRepeatsLoop) {
    const Window loop{.7f,.4f,.25f,.8f};
    EXPECT_TRUE(loop.Crossed(.75f));
    EXPECT_TRUE(loop.Crossed(.25f));
    EXPECT_FALSE(loop.Crossed(.1f));
    EXPECT_FALSE(loop.Crossed(.8f));
    EXPECT_FALSE(loop.Crossed(.5f));
    EXPECT_TRUE((Window{.7f,.9f,.25f,.8f}.Crossed(.8f)));
}
}

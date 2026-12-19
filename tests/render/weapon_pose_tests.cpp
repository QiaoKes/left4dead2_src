// SPDX-License-Identifier: GPL-3.0-only
#include "../../src/public/weapon_pose_motion.h"
#include "../../src/game/client/terror/weapon_pose_runtime.h"
#include <gtest/gtest.h>

namespace {
using namespace weapon_pose;
TEST(WeaponPose, HandTargetsFollowIndependentPoseWeights) {
    for (float t : {0.f, .25f, .5f, .99f, 1.f})
        for (float old : {0.f, .3f, 1.f})
            for (float next : {0.f, .6f, 1.f}) {
                const auto ik = BlendIk(old, next, t);
                EXPECT_GE(ik.previous, 0.f);
                EXPECT_LE(ik.previous, 1.f);
                EXPECT_NEAR(ik.previous * (1-ik.current), old * (1-t), 1e-6f);
                EXPECT_FLOAT_EQ(ik.current, next*t);
            }
}
template<size_t N>
Catalog Scan(const Sequence (&rows)[N]) {
    Catalog c;
    BuildCatalogRules(int(N), [&](int i) { return rows[i]; }, c);
    return c;
}
float Tick(Motion &m, const Catalog &c, float time, bool blocked=false, bool attack=false, bool reload=false) {
    return m.Advance(c,time,blocked,attack,reload,[](Clip part) {
        EXPECT_GE(part.seq,0);
        return 1.f;
    });
}
const Sequence mp5[] = {
    {"ads_on","ACT_PRIMARY_VM_IDLE_TO_LOWERED"},
    {"ads_idle","ACT_PRIMARY_VM_IDLE",true},
    {"ads_fire","ACT_PRIMARY_VM_PRIMARYATTACK"},
    {"ads_off","ACT_PRIMARY_VM_LOWERED_TO_IDLE"},
    {"inspect","ACT_VM_FIDGET"}
};
TEST(WeaponPose, OrdinaryReachIsNotInspectAndUnsupportedAdsIsInert) {
    const Sequence rows[]={{"item_loop","ACT_VM_ITEMPICKUP_LOOP",true},
        {"helping_hand_loop","ACT_VM_HELPINGHAND_LOOP",true},{"idle","ACT_VM_FIDGET"}};
    auto c=Scan(rows);
    EXPECT_EQ(c.count,0);
    Motion m;
    Tick(m,c,1);
    EXPECT_EQ(m.stage,Stage::Rest);
    m.InspectDown(c,1);
    m.AimDown(c,1);
    EXPECT_EQ(m.stage,Stage::Turn);
    Tick(m,c,2.4f);
    EXPECT_EQ(m.stage,Stage::Rest);
}
TEST(WeaponPose, LookAtMarkedReachUsesMatchingPhases) {
    const Sequence rows[]={{"item_extend","ACT_VM_ITEMPICKUP_EXTEND",false,true,.25203f,.65853f},
        {"item_loop","ACT_VM_ITEMPICKUP_LOOP",true},{"item_retract","ACT_VM_ITEMPICKUP_RETRACT"},
        {"helping_hand_loop","ACT_VM_HELPINGHAND_LOOP",true}};
    auto c=Scan(rows);
    ASSERT_EQ(c.count,1);
    EXPECT_FLOAT_EQ(c.variants[0].main.loopStart,.25203f);
    EXPECT_FLOAT_EQ(c.variants[0].main.loopEnd,.65853f);
    Motion m;
    m.InspectDown(c,0);
    m.inspectHeld=false;
    EXPECT_EQ(m.Current(c).seq,0);
    Tick(m,c,1.1f);
    EXPECT_EQ(m.Current(c).seq,1);
    Tick(m,c,2.1f);
    EXPECT_EQ(m.Current(c).seq,2);
    Tick(m,c,3.1f);
    EXPECT_EQ(m.stage,Stage::Rest);
}
TEST(WeaponPose, HoldLoopsOnlyBetweenMarkersAndReleasesIntoTail) {
    const Sequence rows[]={{"helping_hand_loop","ACT_VM_HELPINGHAND_LOOP",false,true,.25f,.75f}};
    auto c=Scan(rows);
    Motion m;
    m.InspectDown(c,0);
    EXPECT_FLOAT_EQ(Tick(m,c,2.875f),.375f);
    m.inspectHeld=false;
    EXPECT_FLOAT_EQ(Tick(m,c,3.375f),.875f);
    Tick(m,c,3.5f);
    EXPECT_EQ(m.stage,Stage::Rest);
}
TEST(WeaponPose, InvalidRangeCannotHangOrRestart) {
    const Sequence rows[]={{"inspect","",false,true,.75f,.25f}};
    auto c=Scan(rows);
    Motion m;
    m.InspectDown(c,0);
    Tick(m,c,2);
    m.InspectDown(c,2);
    EXPECT_EQ(m.stage,Stage::Rest);
}
TEST(WeaponPose, PairedLayersRotateOncePerPressPerSlot) {
    const Sequence rows[]={{"inspect_t2","ACT_VM_ITEMPICKUP_LOOP",true},
        {"inspect_t2_layer","ACT_VM_ITEMPICKUP_LOOP_LAYER",true},
        {"inspect_t1","ACT_VM_ITEMPICKUP_LOOP"},{"JS","ACT_VM_FIDGET"}};
    auto c=Scan(rows);
    ASSERT_EQ(c.count,3);
    Motion a,b;
    a.InspectDown(c,0);
    a.InspectDown(c,.5f);
    EXPECT_EQ(a.Current(c).layer,1);
    Tick(a,c,1.1f,true);
    EXPECT_EQ(a.stage,Stage::Rest);
    a.InspectDown(c,2);
    b.InspectDown(c,2);
    EXPECT_EQ(a.Current(c).seq,2);
    EXPECT_EQ(b.Current(c).seq,0);
    Tick(a,c,2.1f,false,true);
    Tick(a,c,3);
    EXPECT_EQ(a.stage,Stage::Rest);
}
TEST(WeaponPose, DedicatedAimAndFireDoNotRestartOnHeldTrigger) {
    auto c=Scan(mp5);
    ASSERT_TRUE(c.HasAds());
    Motion m;
    m.InspectDown(c,0);
    m.AimDown(c,.25f);
    EXPECT_EQ(m.stage,Stage::Raise);
    Tick(m,c,1.5f);
    EXPECT_EQ(m.stage,Stage::Aim);
    m.OnShot(c,1,false,2);
    Tick(m,c,2,false,true);
    EXPECT_EQ(m.stage,Stage::Fire);
    EXPECT_FLOAT_EQ(Tick(m,c,2.5f,false,true),.5f);
    m.aimHeld=false;
    Tick(m,c,2.6f);
    EXPECT_EQ(m.stage,Stage::Lower);
    Tick(m,c,3.7f);
    EXPECT_EQ(m.stage,Stage::Rest);
}
TEST(WeaponPose, AimRequiresCompleteMatchingFamily) {
    Sequence rows[]={{"kj","ACT_PRIMARY_VM_IDLE_TO_LOWERED"},{"kj_idle","ACT_PRIMARY_VM_IDLE"},
        {"kj_fire1","ACT_PRIMARY_VM_PRIMARYATTACK"},{"gj","ACT_PRIMARY_VM_LOWERED_TO_IDLE"}};
    EXPECT_TRUE(Scan(rows).HasAds());
    rows[3].label="ads_out";
    EXPECT_FALSE(Scan(rows).HasAds());
    rows[3]={"gj","ACT_VM_IDLE"};
    EXPECT_FALSE(Scan(rows).HasAds());
}
TEST(WeaponPose, InterruptDuringRaiseAndTimeReset) {
    auto c=Scan(mp5);
    Motion m;
    m.AimDown(c,1);
    m.aimHeld=false;
    EXPECT_FLOAT_EQ(Tick(m,c,1.25f),.75f);
    Tick(m,c,1.5f);
    EXPECT_EQ(m.stage,Stage::Rest);
    m.AimDown(c,2);
    Tick(m,c,2.1f,true);
    EXPECT_FALSE(m.aimHeld);
    m.InspectDown(c,3);
    Tick(m,c,0);
    EXPECT_EQ(m.stage,Stage::Rest);
}
TEST(WeaponPose, TogglePersistsUntilSecondPressOrInterruption) {
    const auto c=Scan(mp5);
    Motion m;
    EXPECT_FALSE(m.ToggleOff());
    m.AimDown(c,0,1,1,true);
    m.AimUp();
    Tick(m,c,2);
    EXPECT_EQ(m.stage,Stage::Aim);
    EXPECT_TRUE(m.ToggleOff());
    Tick(m,c,2.1f);
    EXPECT_EQ(m.stage,Stage::Lower);
    m.AimDown(c,2.3f,1,1,true);
    Tick(m,c,3,true);
    EXPECT_FALSE(m.ToggleOff());
    EXPECT_FALSE(m.toggled);
    m.AimDown(c,4);
    m.AimUp();
    EXPECT_FALSE(m.aimHeld);
}
TEST(WeaponPose, ToggleOffDuringReloadDoesNotResume) {
    const Sequence rows[]={mp5[0],mp5[1],mp5[2],mp5[3],
        {"ads_reload","ACT_PRIMARY_VM_RELOAD"}};
    const auto c=Scan(rows);
    Motion m;
    m.AimDown(c,0,1,1,true);
    m.OnReload(c,false,1,4);
    ASSERT_EQ(m.stage,Stage::Reload);
    EXPECT_TRUE(m.ToggleOff());
    Tick(m,c,2,false,false,true);
    Tick(m,c,5);
    EXPECT_EQ(m.stage,Stage::Rest);
}
TEST(WeaponPose, ReversingLowerKeepsSightProgress) {
    const auto c=Scan(mp5);
    Motion m;
    m.AimDown(c,0);
    Tick(m,c,1.5f);
    m.aimHeld=false;
    Tick(m,c,2.f);
    m.AimDown(c,2.25f,1.f,1.f);
    EXPECT_FLOAT_EQ(Tick(m,c,2.25f),.75f);
}
TEST(WeaponPose, FireUsesActualRoundCountAndDedicatedFinalShot) {
    const Sequence rows[]={mp5[0],mp5[1],mp5[2],mp5[3],
        {"ads_fire2","ACT_PRIMARY_VM_PRIMARYATTACK"},{"ads_fire_last1","ACT_PRIMARY_VM_DRYFIRE"}};
    const auto c=Scan(rows);
    Motion m;
    m.AimDown(c,0);
    m.OnShot(c,0,false,.1f);
    EXPECT_EQ(m.stage,Stage::Raise);
    m.OnShot(c,2,false,1);
    EXPECT_EQ(m.Current(c).seq,4);
    m.OnShot(c,1,false,1.1f);
    EXPECT_EQ(m.Current(c).seq,2);
    m.OnShot(c,1,true,1.2f);
    EXPECT_EQ(m.Current(c).seq,5);
}
TEST(WeaponPose, ReloadUsesOriginalDeadlineAndMatchingMagazineState) {
    const Sequence rows[]={mp5[0],mp5[1],mp5[2],mp5[3],
        {"ads_reload","ACT_PRIMARY_VM_RELOAD"},{"ads_reload_empty","ACT_PRIMARY_VM_RELOAD_EMPTY"}};
    const auto c=Scan(rows);
    Motion m;
    m.AimDown(c,0);
    m.OnReload(c,false,1,4);
    EXPECT_EQ(m.Current(c).seq,4);
    EXPECT_FLOAT_EQ(Tick(m,c,2.5f,false,false,true),.5f);
    Tick(m,c,4);
    EXPECT_EQ(m.stage,Stage::Aim);
    m.OnReload(c,true,5,7);
    EXPECT_EQ(m.Current(c).seq,5);
    m.aimHeld=false;
    Tick(m,c,5.2f,false,false,true);
    EXPECT_EQ(m.stage,Stage::Rest);
}
TEST(WeaponPose, UnavailableReloadOrInterruptedInspectNeverQueuesAResume) {
    const auto c=Scan(mp5);
    Motion m;
    m.AimDown(c,0);
    m.OnReload(c,true,1,4);
    Tick(m,c,4);
    EXPECT_EQ(m.stage,Stage::Rest);
    m.InspectDown(c,5);
    m.OnShot(c,1,false,5.1f);
    EXPECT_EQ(m.stage,Stage::Rest);
    EXPECT_FALSE(m.inspectHeld);
}
}

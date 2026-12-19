// SPDX-License-Identifier: GPL-3.0-only
#include "../../src/public/combat_totals.h"
#include <gtest/gtest.h>

namespace {
using namespace combat_hud;

TEST(CombatTotals, WitchMovesOneCommonWithoutCreatingKills){
    KillStats raw{85,2,1,0};
    KillTotals counts=raw.Classify(1);
    EXPECT_EQ(counts.common,84);
    EXPECT_EQ(counts.special,2);
    EXPECT_EQ(counts.boss,2);
    EXPECT_EQ(counts.common+counts.special+counts.boss,88);
}

TEST(CombatTotals, AlreadyClassifiedWitchesAndTankAreNotAddedAgain){
    KillStats raw{5,3,2,1};
    auto unchanged=raw.Classify(1);
    EXPECT_EQ(unchanged.common,5);
    EXPECT_EQ(unchanged.boss,3);
    auto mixed=raw.Classify(2);
    EXPECT_EQ(mixed.common,4);
    EXPECT_EQ(mixed.boss,4);
}

TEST(CombatTotals, MissingCountsOrNotificationsDoNotInventKills){
    EXPECT_EQ(KillStats{}.Classify(7).boss,0);
    KillStats limited{1,0,0,0};
    EXPECT_EQ(limited.Classify(3).common,0);
    EXPECT_EQ(limited.Classify(3).boss,1);
    EXPECT_EQ(limited.Classify(0).common,1);
    EXPECT_EQ(limited.Classify(0).boss,0);
}

TEST(CombatTotals, MissionCommitCannotDoubleTheCheckpoint){
    CampaignKills campaign;
    KillStats previous{22,3,1,0},chapter{9,2,0,0},inclusive{31,5,1,0};
    auto active=campaign.Read(previous,chapter,2,1,false);
    EXPECT_EQ(active.common,28);
    EXPECT_EQ(active.special,5);
    EXPECT_EQ(active.boss,4);
    auto end=campaign.Read(inclusive,chapter,2,1,true);
    EXPECT_EQ(end.common,active.common);
    EXPECT_EQ(end.special,active.special);
    EXPECT_EQ(end.boss,active.boss);
    campaign.Restart();
    auto next=campaign.Read(inclusive,{1,0,0,0},3,0,false);
    EXPECT_EQ(next.common,29);
    EXPECT_EQ(next.boss,4);
}

TEST(CombatTotals, FirstShownAtFinaleAndRetry){
    CampaignKills campaign;
    auto end=campaign.Read({31,5,1,0},{9,2,0,0},2,1,true);
    EXPECT_EQ(end.common,28);
    EXPECT_EQ(end.boss,4);
    campaign.Restart();
    auto retry=campaign.Read({22,3,1,0},{},2,0,false);
    EXPECT_EQ(retry.common,20);
    EXPECT_EQ(retry.special,3);
    EXPECT_EQ(retry.boss,3);
}

TEST(CombatTotals, LateMissionSnapshotBeforeFirstKill){
    CampaignKills campaign;
    EXPECT_EQ(campaign.Read({},{},0,0,false).common,0);
    EXPECT_EQ(campaign.Read({22,3,1,0},{},2,0,false).common,20);
    EXPECT_EQ(campaign.Read({22,3,1,0},{5,0,0,0},2,0,false).common,25);
}
}

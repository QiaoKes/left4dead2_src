// SPDX-License-Identifier: GPL-3.0-only
#include "../../src/public/combat_hud.h"
#include "../../src/public/combat_sounds.h"
#include <gtest/gtest.h>
namespace {
using namespace combat_hud;
TEST(CombatHud, CompactSpreadUsesTimeAndViewportHeight){
    SpreadMotion a,b;
    EXPECT_FLOAT_EQ(a.Update(0,1,0,100,1080),0);
    EXPECT_FLOAT_EQ(b.Update(0,1,0,100,1080),0);
    for(int i=1;i<=6;++i) a.Update(i/60.f,1,4,100,1080);
    for(int i=1;i<=30;++i) b.Update(i/300.f,1,4,100,1080);
    EXPECT_NEAR(a.value,b.value,.001f);
    EXPECT_GT(a.value,11);
    float opened=a.value;
    EXPECT_FLOAT_EQ(a.Update(.1f,1,0,100,1080),opened);
    EXPECT_LT(a.Update(.15f,1,0,100,1080),opened);
    EXPECT_GT(a.value,0);
    EXPECT_FLOAT_EQ(a.Update(.2f,1,8,0,1080),0);
    EXPECT_FLOAT_EQ(a.Update(.25f,2,4,100,1440),16);
    EXPECT_LT(a.Update(.3f,3,90,100,1440),24);
    EXPECT_FLOAT_EQ(a.Update(0,3,0,100,1440),0);
}
TEST(CombatHud, OnlyOwnConfirmedEnemyKills){
    EXPECT_TRUE(Confirm(1,1,true,false,false));
    EXPECT_TRUE(Confirm(1,1,false,true,false));
    EXPECT_FALSE(Confirm(0,0,true,false,false));
    EXPECT_FALSE(Confirm(1,2,true,false,false));
    EXPECT_FALSE(Confirm(1,1,false,false,false));
    EXPECT_FALSE(Confirm(1,1,false,true,true));
}
TEST(CombatHud, RibbonUsesEntireViewportWithoutClipping){
    for(int h : {720,1080,1440,2160}){
        const int half=int(15.3f*h/1080.f+.5f);
        EXPECT_EQ(RibbonCenter(h,65,half),h*65/100);
        EXPECT_EQ(RibbonCenter(h,0,half),half);
        EXPECT_EQ(RibbonCenter(h,100,half,8),h-half);
        for(int pos=0;pos<=100;++pos){
            const int y=RibbonCenter(h,pos,half);
            EXPECT_GE(y,half);
            EXPECT_LE(y,h-half);
            if(pos>=2 && pos<=98) EXPECT_EQ(y,(h*pos+50)/100);
        }
    }
    EXPECT_EQ(RibbonGlyphHeight(1080),19);
    EXPECT_EQ(RibbonGlyphHeight(1440),25);
    EXPECT_EQ(RibbonGlyphHeight(2160),38);
}
TEST(CombatHud, RibbonHighlightsThenSettlesAndFades){
    EXPECT_EQ(RibbonAlpha(200,0,3),200);
    EXPECT_EQ(RibbonAlpha(200,.2f,3),175);
    EXPECT_EQ(RibbonAlpha(200,.3f,3),150);
    EXPECT_EQ(RibbonAlpha(200,2.91f,3),75);
    EXPECT_EQ(RibbonAlpha(200,3,3),0);
    EXPECT_EQ(RibbonAlpha(0,0,3),0);
}
TEST(CombatHud, CountsEachKillButMergesTheBurst){
    KillSequence run;
    EXPECT_TRUE(run.Record(1,0,2,.19f));
    EXPECT_FALSE(run.Record(1.03f,2,2,.19f));
    EXPECT_FALSE(run.Record(1.04f,1,2,.19f));
    EXPECT_EQ(run.count,3);
    EXPECT_EQ(run.tier,2);
    EXPECT_TRUE(run.Record(1.07f,0,2,.19f));
    EXPECT_EQ(run.tier,0);
    EXPECT_FLOAT_EQ(run.start,1);
    EXPECT_TRUE(run.Record(3.2f,1,2,.19f));
    EXPECT_EQ(run.count,1);
    EXPECT_TRUE(run.Record(.1f,2,2,.19f));
    EXPECT_EQ(run.count,1);
}
TEST(CombatHud, ConsecutiveBatchesKeepHitsAndPrioritizeKills){
    for(int frame=0;frame<4;++frame){
        const auto hit=SelectCue(0,-1,true,true);
        EXPECT_EQ(hit.level,0);
        EXPECT_FALSE(hit.lethal);
    }
    const auto kill=SelectCue(1,0,true,true);
    EXPECT_EQ(kill.level,0);
    EXPECT_TRUE(kill.lethal);
    EXPECT_EQ(SelectCue(1,3,true,false).level,1);
    EXPECT_EQ(SelectCue(0,3,false,true).level,3);
    EXPECT_EQ(SelectCue(0,3,false,false).level,-1);
    EXPECT_EQ(SelectCue(-1,-1,true,true).level,-1);
}
TEST(CombatHud, MutingCommonKillsKeepsSpecialsAndIndependentHits){
    for(int tier : {0,1}){
        EXPECT_TRUE(SelectCue(-1,tier,true,true).lethal);
        EXPECT_EQ(SelectCue(-1,tier,true,true,false).level,-1);
        const auto hit=SelectCue(1,tier,true,true,false);
        EXPECT_FALSE(hit.lethal);
        EXPECT_EQ(hit.level,1);
        EXPECT_EQ(SelectCue(1,tier,false,true,false).level,-1);
    }
    for(int tier : {2,3}){
        const auto special=SelectCue(0,tier,true,true,false);
        EXPECT_TRUE(special.lethal);
        EXPECT_EQ(special.level,tier);
        EXPECT_EQ(CueSlotFor(special.level,special.lethal,true),Boss);
        EXPECT_EQ(SelectCue(-1,tier,true,false,false).level,-1);
    }
}
TEST(CombatHud, OverlapReducesGainWithoutDroppingRapidHits){
    HitGain gain;
    EXPECT_FLOAT_EQ(gain.Next(0),1.f);
    EXPECT_FLOAT_EQ(gain.Next(.015f),.4f);
    EXPECT_NEAR(gain.Next(.048f),.44f,.001f);
    EXPECT_FLOAT_EQ(gain.Next(.13f),1.f);
    EXPECT_FLOAT_EQ(gain.Next(0),1.f);
}
TEST(CombatHud, RapidHitsRestartWithoutWaitingForKillFade){
    ImpactFeedback fx;
    EXPECT_FALSE(fx.Visible(0));
    fx.Show(0,2,true,.25f);
    fx.Show(.049f,0,false,.25f);
    EXPECT_EQ(fx.tier,2);
    fx.Show(.050f,0,false,.25f);
    EXPECT_EQ(fx.tier,0);
    EXPECT_FALSE(fx.lethal);
    EXPECT_FLOAT_EQ(fx.duration,.225f);
    fx.Show(.08f,0,false,.25f);
    EXPECT_FLOAT_EQ(fx.start,.08f);
    fx.Show(.09f,1,false,.25f);
    EXPECT_FLOAT_EQ(fx.duration,29.f/120.f);
    fx.Show(.1f,3,true,.19f);
    EXPECT_FLOAT_EQ(fx.duration,.19f);
    EXPECT_TRUE(fx.Visible(.28f));
    EXPECT_FALSE(fx.Visible(.30f));
}
TEST(CombatHud, LegacySizeFitsSingleSlider){
    EXPECT_EQ(LegacyMarkerSize(6,60),4);
    EXPECT_EQ(LegacyMarkerSize(12,125),15);
    EXPECT_EQ(LegacyMarkerSize(30,160),48);
}
TEST(CombatHud, ScalesByHeightAndKeepsTheCenterClear){
    for(int h:{720,1080,1440,2160}) for(int tier:{0,1,2,3,4}) for(int size:{4,12,48}){
        auto f=FeedbackAt(h,size,0,.19f,tier,255,true);
        EXPECT_EQ(f.opacity,255);
        EXPECT_EQ(FeedbackAt(h,size,.19f,.19f,tier,255,true).opacity,0);
        EXPECT_GE(f.gap,3.f);
        EXPECT_FLOAT_EQ(SampleArm(f,-f.gap,-f.gap).alpha,0);
        EXPECT_FLOAT_EQ(SampleArm(f,.5f,.5f).ink,1);
        EXPECT_FLOAT_EQ(SampleArm(f,0,0).ink,.5f);
        for(int i=0;i<16;++i){
            float a=i*.25f;
            const auto left=SampleArm(f,a,a+1),right=SampleArm(f,a+1,a);
            EXPECT_FLOAT_EQ(left.alpha,right.alpha);
            EXPECT_GE(left.alpha,left.ink);
            EXPECT_LE(left.alpha,1.f);
        }
        if(f.tip){
            float mid=f.length+f.split*.5f;
            EXPECT_FLOAT_EQ(SampleArm(f,mid,mid).ink,0);
            EXPECT_TRUE(SampleArm(f,f.length+f.split+.5f,f.length+f.split+.5f).accent);
        }
    }
    EXPECT_EQ(FeedbackAt(2160,12,0,.2f,0,255,false).length,23);
    EXPECT_EQ(FeedbackAt(1080,12,0,.2f,0,255,false).length,11);
}
TEST(CombatHud, FlatTipsAndSpecialBarsAt1440p){
    auto hit=FeedbackAt(1440,14,0,.225f,4,255,false);
    auto kill=FeedbackAt(1440,14,0,.25f,0,255,false);
    EXPECT_LT(hit.weight,kill.weight);
    EXPECT_LT(hit.length,kill.length);
    for(int level:{1,2,3}){
        auto f=FeedbackAt(1440,14,0,.25f,level,255,false);
        EXPECT_EQ(f.tip,6);
        EXPECT_EQ(f.length,14);
        EXPECT_EQ(f.weight,5);
        EXPECT_EQ(f.special,level>=2);
        EXPECT_EQ(f.barOffset,29);
        EXPECT_EQ(f.barWidth,12);
        EXPECT_EQ(f.barHeight,4);
    }
}
TEST(CombatHud, CueSelection){
    EXPECT_STREQ(LegacyPack(1),"gvhbox");
    EXPECT_STREQ(LegacyPack(2),"custom1");
    EXPECT_STREQ(LegacyPack(5),"custom4");
    EXPECT_STREQ(CueFiles[HeadKill],"headkill.wav");
    EXPECT_STREQ(CueFiles[SpecialHead],"specialhead.wav");
    EXPECT_STREQ(CueFiles[Boss],"boss.wav");
    EXPECT_EQ(CueSlotFor(0,false,false),Hit);
    EXPECT_EQ(CueSlotFor(1,false,false),HeadHit);
    EXPECT_EQ(CueSlotFor(0,true,false),Kill);
    EXPECT_EQ(CueSlotFor(1,true,false),HeadKill);
    EXPECT_EQ(CueSlotFor(2,true,false),Special);
    EXPECT_EQ(CueSlotFor(3,true,false),SpecialHead);
    EXPECT_EQ(CueSlotFor(3,true,true),Boss);
    for(int i=1;i<SlotCount;++i) EXPECT_LT(FallbackSlot(i),i);
}
TEST(CombatHud, PackFoldersAndPages){
    for(auto id:{"","..","x/y","x\\y","a;b","z:","a.","a ","#name","\"quoted\""}) EXPECT_FALSE(ValidPackId(id));
    for(auto id:{"My Pack","custom19","mix-2.0","local_a"}) EXPECT_TRUE(ValidPackId(id));
    for(int count:{1,8,9,16,17,250}){
        int shown=0;
        for(int i=0;i<PageCount(count);++i){
            ASSERT_EQ(shown,i*PageSize);
            ASSERT_LE(PageRows(count,i),PageSize);
            shown+=PageRows(count,i);
        }
        EXPECT_EQ(shown,count);
    }
}
TEST(CombatHud, PackWaveHeaders){
    unsigned char wav[]={'R','I','F','F',38,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,
        1,0,1,0,68,172,0,0,136,88,1,0,2,0,16,0,'d','a','t','a',2,0,0,0,1,0};
    auto read=[&](unsigned pos,unsigned char *out,unsigned n){
        if(pos+n>44) return false;
        for(unsigned i=0;i<n;++i) out[i]=wav[pos+i];
        return true;
    };
    EXPECT_TRUE(ValidWave(sizeof(wav),read));
    EXPECT_FALSE(ValidWave(sizeof(wav)-1,read));
    for(int i:{0,4,8,12,20,22,24,28,32,34,36,40}){
        wav[i]^=1;
        EXPECT_FALSE(ValidWave(sizeof(wav),read))<<i;
        wav[i]^=1;
    }
}
TEST(CombatHud, CenterAndShapes){
    EXPECT_EQ(CenterX(1921,0,90),960);
    EXPECT_EQ(CenterX(1920,4.5f,90),1056);
    for(int shape=Stock;shape<=Dot;++shape){
        int spans=0;
        DrawReticle({shape,8,5,2,false,false},0,0,3,[&](int a,int b,int c,int d,bool edge){
            EXPECT_LT(a,c);
            EXPECT_LT(b,d);
            EXPECT_FALSE(edge);
            if(shape==Tee) EXPECT_GE(b,-1);
            if(shape==Cross && a>0) EXPECT_EQ(a,8);
            ++spans;
        });
        const int expected[]={0,4,3,1};
        EXPECT_EQ(spans,expected[shape]);
    }
}
TEST(CombatHud, RingAntialiasesBothEdgesAndOutline){
    EXPECT_EQ(SampleRing(0.f,5,2,1).alpha,0);
    EXPECT_EQ(SampleRing(6.f,5,2,1).light,255);
    EXPECT_EQ(SampleRing(5.f,5,2,0).alpha,128);
    EXPECT_EQ(SampleRing(7.f,5,2,0).alpha,128);
    EXPECT_EQ(SampleRing(5.f,5,2,1).light,128);
    EXPECT_EQ(SampleRing(5.f,5,2,1).alpha,255);
    EXPECT_EQ(SampleRing(8.f,5,2,1).alpha,128);
    EXPECT_EQ(SampleRing(9.f,5,2,1).alpha,0);
    EXPECT_EQ(SampleRing(.5f,0,1,0).alpha,255);
}
TEST(CombatHud, FractionalSpreadChangesCoverageGradually){
    for(int height:{720,1080,1440,2160}){
        auto r=ScaleReticle({Ring,1,5,2,false,true},height);
        float radius=float(r.gap+r.thickness);
        int prev=0;
        for(int step=-8;step<=8;++step){
            int current=SampleRing(radius,r.gap+step/16.f,r.thickness,0).alpha;
            EXPECT_GE(current,prev);
            EXPECT_LE(current-prev,16);
            prev=current;
        }
        EXPECT_EQ(prev,255);
    }
}
}

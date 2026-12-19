// SPDX-License-Identifier: GPL-3.0-only
// L4D2 Reborn contributors. GPLv3 section 7(b) applies only to authorized
// Reborn contributions. See NOTICE in the repository root.
#include "../../src/game/client/terror/hud/minimap/map.h"
#include <gtest/gtest.h>

namespace {
using namespace minimap;
TEST(Minimap, RejectsTruncatedAndUnsupportedFiles){
    Map map;
    map.bytes.resize(16);
    EXPECT_FALSE(map.Advance());
    EXPECT_EQ(map.state,Map::Result::Failed);
    map.Clear();
    map.bytes={0xce,0xfa,0xed,0xfe,17,0,0,0,14};
    map.bytes.resize(64);
    EXPECT_FALSE(map.Advance());
    EXPECT_EQ(map.state,Map::Result::Failed);
    EXPECT_EQ(map.mesh.count,0u);
}
TEST(Minimap, MotionUsesCachedTileUntilBoundaryOrFloorChange){
    Map map;
    auto& t=map.tile;
    EXPECT_TRUE(t.Update(map.mesh,{},1600));
    for(int i=1;i<=500;i++) EXPECT_FALSE(t.Update(map.mesh,{float(i),0,0},1600));
    EXPECT_TRUE(t.Update(map.mesh,{800,0,0},1600));
    EXPECT_TRUE(t.Update(map.mesh,{800,0,120},1600));
    EXPECT_TRUE(t.Update(map.mesh,{800,0,120},800));
    EXPECT_FLOAT_EQ(t.U(800),.5f);
    EXPECT_FLOAT_EQ(t.V(800),.25f);
    map.Clear();
    EXPECT_TRUE(t.Update(map.mesh,{800,0,120},800));
}
TEST(Minimap, FindsStackedFloorsWithoutAnyGoals){
    Map map;
    auto& mesh=map.mesh;
    mesh.areas=static_cast<nav::Area*>(std::calloc(2,sizeof(nav::Area)));
    ASSERT_NE(mesh.areas,nullptr);
    mesh.count=2;
    mesh.areas[0]={1,0,0,-100,-100,0,100,100,0,0,0};
    mesh.areas[1]={2,0,0,-100,-100,180,100,100,180,180,180};
    ASSERT_TRUE(mesh.grid.Step(mesh.areas,2,512));
    EXPECT_FLOAT_EQ(map.floor.Update(mesh,{0,0,2}),0);
    EXPECT_FLOAT_EQ(map.floor.Update(mesh,{0,0,181}),180);
    for(int i=0;i<10;i++) map.Navigate({0,0,181});
    EXPECT_EQ(map.route.state,guidance::State::NoGoals);
    EXPECT_TRUE(map.tile.Update(mesh,{0,0,180},800));
    EXPECT_NE(map.tile.pixels[256*512+256],map.tile.pixels[0]);
}
}
TEST(MinimapOverview, FitsWholeMapAndKeepsOtherFloors){
    minimap::Map map;
    auto& mesh=map.mesh;
    mesh.areas=static_cast<minimap::nav::Area*>(std::calloc(2,sizeof(minimap::nav::Area)));
    ASSERT_NE(mesh.areas,nullptr);
    mesh.count=2;
    mesh.areas[0]={1,0,0,-1000,-50,0,-900,50,0,0,0};
    mesh.areas[1]={2,0,0,900,-50,350,1000,50,350,350,350};
    map.Overview(0);
    EXPECT_FLOAT_EQ(map.midpoint.x,0);
    EXPECT_FLOAT_EQ(map.extent,1100);
    auto& atlas=map.overview;
    EXPECT_TRUE(atlas.Update(mesh,map.midpoint,map.extent*.5f,true));
    EXPECT_GT(atlas.U(-1000),0);
    EXPECT_LT(atlas.U(1000),1);
    int x=int(atlas.U(950)*atlas.side);
    EXPECT_NE(atlas.pixels[256*atlas.side+x],atlas.pixels[0]);
    EXPECT_FALSE(atlas.Update(mesh,map.midpoint,map.extent*.5f,true));
    map.Clear();
    EXPECT_EQ(map.extent,0);
}
TEST(MinimapOverview, CampaignAxisIsStableAndAllCornersFit){
    minimap::Map map;
    auto& mesh=map.mesh;
    mesh.areas=static_cast<minimap::nav::Area*>(std::calloc(2,sizeof(minimap::nav::Area)));
    ASSERT_NE(mesh.areas,nullptr);
    mesh.count=2;
    mesh.areas[0]={1,0,0,800,500,0,1200,700,0,0,0};
    mesh.areas[1]={2,0,0,-1200,-700,350,-800,-500,350,350,350};
    map.Overview(0);
    EXPECT_FLOAT_EQ(map.heading,map.north);
    auto& route=map.route;
    route.prepared=true;
    route.goalCount=2;
    route.selected=1;
    route.routeCount=2;
    route.goals[0].start=true;
    route.goals[0].position={1000,600,0};
    route.goals[1].position={-1000,-600,350};
    map.Overview(0);
    ASSERT_TRUE(map.headingLocked);
    float angle=map.heading,sn=std::sin(angle),cs=std::cos(angle);
    EXPECT_FLOAT_EQ(angle,2*map.north);
    EXPECT_GT(-2000*cs-1200*sn,0);
    for(unsigned i=0;i<mesh.count;++i){
        auto& a=mesh.areas[i];
        for(float x:{a.x1,a.x2}) for(float y:{a.y1,a.y2}){
            float dx=x-map.midpoint.x,dy=y-map.midpoint.y;
            EXPECT_LT(std::abs(sn*dx-cs*dy),map.extent);
            EXPECT_LT(std::abs(cs*dx+sn*dy),map.extent);
        }
    }
    EXPECT_FLOAT_EQ(map.AtlasRadius()*2,map.extent);
    route.goals[1].position={3000,0,0};
    map.Overview(200);
    EXPECT_FLOAT_EQ(map.heading,angle);
    map.Clear();
    EXPECT_FALSE(map.headingLocked);
    EXPECT_FLOAT_EQ(map.heading,map.north);
}
TEST(MinimapOverview, StackedGoalsStayNorthUp){
    minimap::Map map;
    auto& route=map.route;
    route.prepared=true;
    route.goalCount=2;
    route.selected=1;
    route.routeCount=2;
    route.goals[0].start=true;
    route.goals[1].position={25,0,600};
    map.ResolveHeading();
    EXPECT_FLOAT_EQ(map.heading,map.north);
}

TEST(MinimapOverview, CardinalExitAndClearHud){
    for(auto d:{minimap::Vec{500,490}, {-500,490}, {490,500}, {490,-500}, {-500,-500}}){
        minimap::Map map;
        auto& route=map.route;
        route.prepared=true;
        route.goalCount=route.routeCount=2;
        route.selected=1;
        route.goals[0].start=true;
        route.goals[0].position={};
        route.goals[1].position=d;
        map.ResolveHeading();
        float sn=std::sin(map.heading),cs=std::cos(map.heading);
        EXPECT_NEAR(sn*cs,0,.00001);
        EXPECT_NEAR(cs*d.x+sn*d.y,500.f,.001);
    }
    EXPECT_EQ(minimap::OverviewSide(2560,1440),1203);
    EXPECT_LT(minimap::OverviewSide(720,1280),720);
}

TEST(Minimap, GradientAndContoursFollowFloorUnion){
    using namespace minimap;
    nav::Area areas[]={
        {1,0,0,-100,-100,0,0,100,0,0,0},
        {2,0,0,0,-100,0,100,100,0,0,0},
        {3,0,0,-50,-50,90,160,50,90,90,90},
        {4,0,0,170,-50,200,200,50,200,200,200}
    };
    nav::Mesh mesh;
    mesh.areas=areas;
    mesh.count=4;
    Tile tile;
    ASSERT_TRUE(tile.Update(mesh,{},128));
    auto at=[&](int x,int y=0){return tile.pixels[(256+y)*tile.side+256+x];};
    EXPECT_NE(at(-200,-150),at(-200,150));
    EXPECT_GT(at(-100),at(-99));
    EXPECT_GT(at(-99),at(-98));
    EXPECT_EQ(at(-1),at(-98));
    EXPECT_EQ(at(0),at(-1));
    EXPECT_GT(at(0),at(125));
    EXPECT_EQ(at(185),at(-200));
    ASSERT_TRUE(tile.Update(mesh,{},128,true));
    // NAV layers now carry their own alpha. Compare the visible RGB value
    // instead of the packed RGBA integer when checking floor contrast.
    EXPECT_GT(at(185)&0x00ffffffu,at(-200)&0x00ffffffu);
    EXPECT_GT(at(125),at(185));
    EXPECT_FALSE(tile.Update(mesh,{},128,true));
    auto original=tile.pixels;
    std::reverse(areas,areas+4);
    tile.range=0;
    ASSERT_TRUE(tile.Update(mesh,{},128,true));
    EXPECT_EQ(original,tile.pixels);
}

TEST(Minimap, RouteFollowsSharedPortalsAndCachesUntilRevision){
    using namespace minimap;
    nav::Area areas[]={
        {1,0,0,0,0,0,100,100,0,0,0},
        {2,0,0,100,60,0,200,200,0,0,0},
        {3,0,0,170,200,0,210,280,0,0,0}
    };
    nav::Mesh mesh;
    mesh.areas=areas;
    mesh.count=3;
    guidance::Node nodes[3]{};
    guidance::BackLink links[2]{};
    guidance::Navigator path;
    path.state=guidance::State::Route;
    path.nodes=nodes;
    path.links=links;
    path.routeCount=3;
    for(unsigned i=0;i<3;++i) path.route[i]=nodes[i].edge=i;
    links[0].direction=1;
    links[1].direction=2;
    RouteLine line;
    line.Update(mesh,path);
    ASSERT_EQ(line.count,3u);
    EXPECT_EQ(line.points[0].x,100);
    EXPECT_GE(line.points[0].y,68);
    EXPECT_LE(line.points[0].y,92);
    EXPECT_EQ(line.points[1].y,200);
    EXPECT_GE(line.points[1].x,178);
    EXPECT_LE(line.points[1].x,192);
    EXPECT_EQ(line.points[2].x,190);
    EXPECT_EQ(line.points[2].y,240);
    areas[2].y2=300;
    line.Update(mesh,path);
    EXPECT_EQ(line.points[2].y,240);
    ++path.serial;
    line.Update(mesh,path);
    EXPECT_EQ(line.points[2].y,250);
    path.state=guidance::State::DirectionOnly;
    line.Update(mesh,path);
    EXPECT_EQ(line.count,0u);
}

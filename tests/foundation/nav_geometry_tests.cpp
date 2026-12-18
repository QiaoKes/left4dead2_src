#include <gtest/gtest.h>
#include <bit>
#include <cstdint>
#include "../../src/game/server/nav_geometry.h"
#include "../../src/game/server/terror/zombiebot/infected/chase_proof.h"

namespace
{
struct ChaseNode
{
    unsigned id;
    float cost;
    ChaseNode *parent;
    bool closed = true;
    unsigned GetID() const { return id; }
    float GetCostSoFar() const { return cost; }
    ChaseNode *GetParent() const { return parent; }
    bool IsClosed() const { return closed; }
};

TEST( ChaseSearch, RejectsRemovedAndReusedNavSlots )
{
    ChaseNode original{42, 0, nullptr}, replacement{43, 0, nullptr};
    struct Mesh {
        ChaseNode *node;
        int Count() const { return 1; }
        ChaseNode *operator[](int) const { return node; }
    } mesh{&original};
    ChaseSearch::Endpoint end{0, 42};
    EXPECT_EQ(end.Resolve(mesh), &original);
    mesh.node = &replacement;
    EXPECT_EQ(end.Resolve(mesh), nullptr);
    mesh.node = nullptr;
    EXPECT_EQ(end.Resolve(mesh), nullptr);
    end.index = -1;
    EXPECT_EQ(end.Resolve(mesh), nullptr);
    end.index = 1;
    EXPECT_EQ(end.Resolve(mesh), nullptr);
}

TEST( ChaseSearch, RequiresCompleteClosedChainWithNondecreasingCosts )
{
    ChaseNode start{1, 0, nullptr}, via{2, 12, &start}, end{3, 12, &via};
    auto valid = [&] { return ChaseSearch::WalkPath(&end, &start, 3, [](auto*) {}); };
    EXPECT_TRUE(valid());
    via.closed = false;
    EXPECT_FALSE(valid());
    via.closed = true;
    via.cost = 13;
    EXPECT_FALSE(valid());
    via.cost = 12;
    via.parent = &end;
    EXPECT_FALSE(valid());
    via.parent = nullptr;
    EXPECT_FALSE(valid());
    via.parent = &start;
    start.parent = &via;
    EXPECT_FALSE(valid());
}

struct Area
{
    float outgoing;
    bool blocked = false;
};

struct PathCost
{
    virtual float operator()( Area *to, Area *from, const int *ladder, const int *lift, float length ) const = 0;
    virtual float FloorCost( Area *to, Area *from, float length, float dz ) const = 0;
};

struct Probe final : PathCost
{
    mutable int direct = 0, cached = 0;
    float operator()( Area *to, Area *from, const int *ladder, const int *lift, float length ) const override
    {
        ++direct;
        if ( ladder || lift ) return length;
        return to->blocked ? -1.f : from->outgoing;
    }
    float FloorCost( Area *to, Area *, float, float dz ) const override
    {
        ++cached;
        return to->blocked ? -1.f : dz;
    }
};

class NavGeometryTest : public testing::Test
{
protected:
    void TearDown() override { NavGeometry::ready = false; }
    Probe probe;
    const PathCost &cost = probe;
    Area a{24.000002f}, b{-23.999998f};
    const int *none = nullptr;
};

TEST_F( NavGeometryTest, DirectedEdgesUseExactBitsThroughBaseAndPreserveDynamicBlocks )
{
    NavGeometry::ready = true;
    for ( float dz : { 0.f, -0.f, 2.9999998f, 3.0000002f, 23.999998f, 24.000002f, -81.5f } )
    {
        a.outgoing = dz;
        for ( Area *from : { &a, &b } )
        {
            Area *to = from == &a ? &b : &a;
            for ( bool blocked : { false, true } )
            {
                to->blocked = blocked;
                const float result = NavGeometry::Evaluate( cost, to, from, none, none, 122.f, from->outgoing );
                EXPECT_EQ( std::bit_cast<uint32_t>( result ), std::bit_cast<uint32_t>( cost( to, from, none, none, 122.f ) ) );
            }
        }
    }
    EXPECT_EQ( probe.cached, 28 );
    EXPECT_EQ( probe.direct, 28 );
}

TEST_F( NavGeometryTest, IgnoreUnknownStaleAndNonFloorEdges )
{
    NavGeometry::ready = true;
    const int link = 1;
    EXPECT_EQ( NavGeometry::Evaluate( cost, &b, &a, none, none, 42.f, NavGeometry::unknown ), a.outgoing );
    EXPECT_EQ( NavGeometry::Evaluate( cost, &b, &a, &link, none, 42.f, a.outgoing ), 42.f );
    EXPECT_EQ( NavGeometry::Evaluate( cost, &b, &a, none, &link, 42.f, a.outgoing ), 42.f );
    const float previous = a.outgoing;
    NavGeometry::ready = false;
    a.outgoing += 10.f;
    EXPECT_EQ( NavGeometry::Evaluate( cost, &b, &a, none, none, 42.f, previous ), a.outgoing );
    EXPECT_EQ( probe.cached, 0 );
    EXPECT_EQ( probe.direct, 4 );
}

TEST_F( NavGeometryTest, LegacyFunctorsReceiveOriginalArgumentsExactlyOnce )
{
    NavGeometry::ready = true;
    int calls = 0;
    auto legacy = [&]( Area *to, Area *from, const int *ladder, const int *lift, float length )
    {
        ++calls;
        EXPECT_EQ( to, &b );
        EXPECT_EQ( from, &a );
        EXPECT_EQ( ladder, nullptr );
        EXPECT_EQ( lift, nullptr );
        return length;
    };
    EXPECT_EQ( NavGeometry::Evaluate( legacy, &b, &a, none, none, 38.75f, a.outgoing ), 38.75f );
    EXPECT_EQ( calls, 1 );
}
}

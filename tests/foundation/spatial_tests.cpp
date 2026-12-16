#include <gtest/gtest.h>
#include <array>
#include <cmath>
#include <vector>
#include "tier0/platform.h"
#include "../../src/engine/spatialquery.h"

namespace {
// Original zero-tolerance SIMD path from public/collisionutils.cpp.
bool ReferenceRay(fltx4 mins, fltx4 maxs, fltx4 origin, fltx4 delta, fltx4 inverse)
{
    auto lo = SubSIMD(mins, origin);
    auto hi = SubSIMD(maxs, origin);
    auto below = AndSIMD(CmpLtSIMD(Four_Zeros, lo), CmpLtSIMD(delta, lo));
    auto above = AndSIMD(CmpGtSIMD(Four_Zeros, hi), CmpGtSIMD(delta, hi));
    if (IsAnyNegative(SetWToZeroSIMD(OrSIMD(above, below))))
        return false;
    lo = MulSIMD(SubSIMD(lo, Four_Zeros), inverse);
    hi = MulSIMD(AddSIMD(hi, Four_Zeros), inverse);
    auto firstOut = MinSIMD(FindLowestSIMD3(MaxSIMD(lo, hi)), Four_Ones);
    auto lastIn = MaxSIMD(FindHighestSIMD3(MinSIMD(lo, hi)), Four_Zeros);
    return IsAllZeros(CmpGtSIMD(lastIn, firstOut));
}

TEST(SpatialQuery, RayAndSweptBoxMatchOriginalAtBoundaries)
{
    MathLib_Init();
    unsigned seed = 939;
    auto value = [&] {
        seed = 1664525u * seed + 1013904223u;
        return (static_cast<int>(seed >> 8) - 8388608) / 512.0f;
    };
    for (int sample = 0; sample < 32768; ++sample) {
        float start[4]{}, delta[4]{}, inv[4]{}, mins[4]{}, maxs[4]{}, ext[4]{};
        for (int axis = 0; axis < 3; ++axis) {
            start[axis] = value();
            delta[axis] = sample & (1 << axis) ? value() : (axis ? -0.0f : 0.0f);
            inv[axis] = delta[axis] ? 1.f / delta[axis] : 1.e30f;
            float center = start[axis] + delta[axis] * 0.5f;
            float half = std::abs(value()) / 128.f;
            mins[axis] = center - half;
            maxs[axis] = center + half;
            ext[axis] = std::abs(value()) / 256.f;
        }
        const int axis = sample % 3;
        float end = start[axis] + delta[axis];
        switch ((sample >> 3) % 5) {
            case 0: mins[axis] = maxs[axis] = start[axis]; break;
            case 1: mins[axis] = maxs[axis] = end; break;
            case 2: mins[axis] = maxs[axis] = std::nextafter(end, 32768.f); break;
            case 3: mins[axis] = maxs[axis] = std::nextafter(end, -32768.f); break;
        }
        auto o = LoadUnalignedSIMD(start);
        auto d = LoadUnalignedSIMD(delta);
        auto i = LoadUnalignedSIMD(inv);
        auto lo = LoadUnalignedSIMD(mins);
        auto hi = LoadUnalignedSIMD(maxs);
        auto e = LoadUnalignedSIMD(ext);
        SpatialQuery::RayBounds query(o, d, i);
        ASSERT_EQ(ReferenceRay(lo,hi,o,d,i), query.Intersects(lo,hi)) << sample;
        lo = SubSIMD(lo,e);
        hi = AddSIMD(hi,e);
        ASSERT_EQ(ReferenceRay(lo,hi,o,d,i), query.Intersects(lo,hi)) << sample;
    }
}

template<class List>
std::vector<int> TraceVoxelLists(int growth)
{
    List nodes;
    std::vector<int> trace;
    for (int round = 0; round != 2; ++round) {
        nodes.Purge();
        nodes.SetGrowSize(growth);
        std::array<int, 7> heads;
        heads.fill(nodes.InvalidIndex());
        auto insert = [&](int id) {
            int &head = heads[id % heads.size()];
            const int pos = nodes.Alloc(true);
            nodes[pos] = static_cast<unsigned short>(id);
            if (head != nodes.InvalidIndex()) nodes.LinkBefore(head, pos);
            head = pos;
        };
        for (int id = 0; id < 2048; ++id) insert(id);
        for (int &head : heads) {
            for (int n = head; n != nodes.InvalidIndex();) {
                const int next = nodes.Next(n);
                if (nodes[n] % 3 == 0) {
                    if (n == head) head = next;
                    nodes.Remove(n);
                }
                n = next;
            }
        }
        for (int id = 2048; id < 3072; ++id) insert(id);
        for (int head : heads) {
            for (int n = head; n != nodes.InvalidIndex(); n = nodes.Next(n)) {
                trace.push_back(nodes[n]);
                if (nodes[n] % 29 == 0) {
                    // A nested enumeration can terminate without affecting its caller.
                    int remaining = 5;
                    for (int k = heads[3]; k != nodes.InvalidIndex(); k = nodes.Next(k)) {
                        trace.push_back(-1 - nodes[k]);
                        if (!--remaining) break;
                    }
                }
            }
        }
    }
    return trace;
}

TEST(SpatialQuery, VoxelOrderMatchesAcrossGrowthRemovalReuseAndNestedQueries)
{
    for (int growth : {16, 32, 64, 128, 256}) {
        auto old = TraceVoxelLists<CUtlFixedLinkedList<unsigned short>>(growth);
        ASSERT_FALSE(old.empty());
        ASSERT_EQ(old, TraceVoxelLists<SpatialQuery::EntityList<unsigned short>>(growth));
    }
}
}

#include "../../src/engine/trace_candidate.h"

TEST(SpatialQuery, TraceClassificationPreservesFallbackAndDebugOutput)
{
    struct Candidate { bool marked; int *object; };
    struct Props {
        unsigned checks = 0, lookups = 0;
        bool IsStaticProp(Candidate *c) { ++checks; return !c || c->marked; }
        int *GetStaticProp(Candidate *c) {
            ++lookups;
            return IsStaticProp(c) && c ? c->object : nullptr;
        }
    };
    int prop = 42, dynamicObject = 7;
    Candidate entity{false, &dynamicObject}, solid{true, &prop}, stale{true, nullptr};
    std::array<Candidate *, 5> candidates{&entity, &solid, &stale, nullptr, &entity};
    for (bool debug : {false, true}) {
        for (auto *c : candidates) {
            Props reference, actual;
            int *expected = reference.GetStaticProp(c);
            const char *expectedName = "static prop";
            if (!expected) {
                expected = c ? &dynamicObject : nullptr;
                expectedName = c ? "dynamic" : "<null>";
            }
            bool marked = reference.IsStaticProp(c);
            int *result = nullptr;
            const char *name = nullptr;
            const bool classified = TraceCandidate::Resolve(actual, c, &result, debug ? &name : nullptr,
                [&](Candidate *item, int **out, const char **label) {
                    *out = item ? &dynamicObject : nullptr;
                    if (label) *label = item ? "dynamic" : "<null>";
                });
            EXPECT_EQ(marked, classified);
            EXPECT_EQ(expected, result);
            if (debug) EXPECT_STREQ(expectedName, name);
            else EXPECT_EQ(nullptr, name);
            EXPECT_EQ(marked ? 1u : 0u, actual.lookups);
            EXPECT_EQ(marked ? 2u : 1u, actual.checks);
        }
    }
}

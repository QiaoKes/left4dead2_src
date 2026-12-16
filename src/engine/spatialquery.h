#pragma once

#include "mathlib/ssemath.h"
#include "tier1/utllinkedlist.h"

namespace SpatialQuery
{
// Voxel list nodes grow in uniform power-of-two blocks. Keep stable addresses
// and multilist ordering, but locate a block by shift/mask instead of a search.
// CUtlLinkedList::IndexInRange also requires the allocator's null constant.
template<class Node>
struct BlockMemory : CUtlBlockMemory<Node, int>
{
    using CUtlBlockMemory<Node, int>::CUtlBlockMemory;
    static constexpr int INVALID_INDEX = -1;
};

template<class Handle>
using EntityList = CUtlLinkedList<Handle, int, true, int, BlockMemory<UtlLinkedListElem_t<Handle, int>>>;

// Zero-tolerance variant of IsBoxIntersectingRay in public/collisionutils.cpp.
// Work in origin-relative space, just like the original. Computing the world
// endpoint (origin + delta) instead would round differently at touching faces.
class RayBounds
{
public:
    RayBounds(const fltx4 &origin, const fltx4 &delta, const fltx4 &inverse)
        : m_origin(origin), m_inverse(inverse),
          m_low(MinSIMD(Four_Zeros, delta)), m_high(MaxSIMD(Four_Zeros, delta)) {}

    FORCEINLINE bool Intersects(const fltx4 &mins, const fltx4 &maxs) const
    {
        const fltx4 lo = SubSIMD(mins, m_origin);
        const fltx4 hi = SubSIMD(maxs, m_origin);
        const fltx4 outside = OrSIMD(CmpLtSIMD(m_high, lo), CmpGtSIMD(m_low, hi));
        if (IsAnyNegative(SetWToZeroSIMD(outside)))
            return false;

        const fltx4 a = MulSIMD(SubSIMD(lo, Four_Zeros), m_inverse);
        const fltx4 b = MulSIMD(AddSIMD(hi, Four_Zeros), m_inverse);
        const fltx4 exit = MinSIMD(FindLowestSIMD3(MaxSIMD(a, b)), Four_Ones);
        const fltx4 enter = MaxSIMD(FindHighestSIMD3(MinSIMD(a, b)), Four_Zeros);
        return IsAllZeros(CmpGtSIMD(enter, exit));
    }

private:
    fltx4 m_origin, m_inverse, m_low, m_high;
};
}

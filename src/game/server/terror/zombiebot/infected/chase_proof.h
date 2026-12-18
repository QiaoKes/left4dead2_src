#pragma once

namespace ChaseSearch
{
// Resolve both endpoints from the current mesh. Never dereference a pointer
// saved by a previous search, including after index reuse in the nav editor.
struct Endpoint
{
    int index;
    unsigned id;

    template<class Areas>
    auto *Resolve( const Areas &areas ) const
    {
        auto *area = index >= 0 && index < areas.Count() ? areas[index] : nullptr;
        return area && area->GetID() == id ? area : nullptr;
    }
};

// Verify the full candidate parent chain before either emitting a snapshot
// or taking a shortcut. Reject partial chains, cycles and cost inversions.
template<class Area, class Visit>
bool WalkPath( Area *node, Area *start, int limit, Visit visit )
{
    while ( node && limit-- > 0 )
    {
        if ( !node->IsClosed() || !(node->GetCostSoFar() >= 0.0f) ) return false;
        visit( node );
        if ( node == start ) return node->GetParent() == nullptr;
        Area *parent = node->GetParent();
        if ( !parent || !(parent->GetCostSoFar() <= node->GetCostSoFar()) ) return false;
        node = parent;
    }
    return false;
}
}

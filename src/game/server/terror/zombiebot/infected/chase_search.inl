// Included by infectedattack.cpp. Like CNavArea's open list, this is server
// thread scratch. No saved path, parent, cost or decision is used by a bot.
#include "chase_proof.h"

namespace ChaseSearch
{
const void *activeCost = nullptr;
static ZombieBotLocomotion *mover;
static CUtlVector<unsigned char> members;
static Endpoint root{-1, 0};
struct Exit { Endpoint from, to; };
static CUtlVector<Exit> exits;
struct Snapshot { CNavArea *node; float cost; NavTraverseType how; };
static CUtlVector<Snapshot> check;
static int attempt;

static bool VerifyChasePaths()
{
    static const bool enabled = PerfTrace::Enabled() && CommandLine()->FindParm("-perfchasecheck")
        && CommandLine()->FindParm("-localbaseline") && CommandLine()->FindParm("-insecure")
        && CommandLine()->FindParm("-testscript");
    return enabled;
}

void Reset()
{
    root = {-1, 0};
    check.RemoveAll();
}

struct Scope
{
    const void *previous = activeCost;
    ZombieBotLocomotion *previousMover = mover;
    Scope( Infected *me, const IPathCost &cost )
    {
        static const bool enabled = CommandLine()->FindParm("-perfchasecut") &&
            CommandLine()->FindParm("-localbaseline") && CommandLine()->FindParm("-insecure") &&
            CommandLine()->FindParm("-testscript");
        if ( !enabled && !VerifyChasePaths() ) return;
        activeCost = nullptr;
        if ( previous || nav_edit.GetBool() )
        {
            Reset();
            return;
        }
        mover = me->GetLocomotionInterface();
        attempt = 0;
        check.RemoveAll();
        activeCost = me->GetTeamNumber() == TEAM_ZOMBIE && !ToTerrorPlayer( me ) ? &cost : nullptr;
    }
    ~Scope() { activeCost = previous; mover = previousMover; }
};

// After an exhausted search, its closed set gives us a candidate cut. Even
// another bot at the same start must prove the cut again against live edges.
void Record( CNavArea *start, CNavArea *closest, int expanded )
{
    if ( check.Count() )
    {
        bool same = true;
        CNavArea *cursor = closest;
        FOR_EACH_VEC( check, j )
        {
            const Snapshot &before = check[j];
            if ( cursor != before.node || cursor->GetParentHow() != before.how ||
                 cursor->GetCostSoFar() != before.cost ) { same = false; break; }
            cursor = cursor->GetParent();
        }
        PerfTrace::Emit( "PERF_CUT_CHECK equal=%d expanded=%d nodes=%d", int(same), expanded, check.Count() );
        check.RemoveAll();
    }
    if ( PerfTrace::Enabled() ) PerfTrace::Emit( "PERF_SEARCH_END start=%u end=%u expanded=%d", start->GetID(), closest->GetID(), expanded );
    root = {start->GetIndex(), start->GetID()};
    exits.RemoveAll();
    members.SetCount( TheNavAreas.Count() );
    FOR_EACH_VEC( TheNavAreas, i )
        members[i] = TheNavAreas[i]->IsClosed();
    FOR_EACH_VEC( TheNavAreas, i )
    {
        if ( !members[i] ) continue;
        CNavArea *area = TheNavAreas[i];
        for ( int dir = 0; dir < NUM_DIRECTIONS; ++dir )
        {
            const auto &links = *area->GetAdjacentAreas( (NavDirType)dir );
            FOR_EACH_VEC( links, j )
            {
                auto *to = links[j].area;
                if ( !to->IsClosed() )
                    exits.AddToTail( Exit{{i, area->GetID()}, {to->GetIndex(), to->GetID()}} );
            }
        }
    }
}

static bool Inside( const CNavArea *area )
{
    const int i = area->GetIndex();
    return members.IsValidIndex( i ) && TheNavAreas[i] == area && members[i];
}

bool CanFinish( CNavArea *start, CNavArea *target, const Vector &goal, CNavArea *closest, float distance )
{
    ++attempt;
    if ( check.Count() || root.Resolve( TheNavAreas ) != start || !mover || members.Count() != TheNavAreas.Count() ||
         (target && Inside( target )) || !Inside( start ) || !Inside( closest ) || !closest->IsClosed() ||
         CNavArea::FrontierCanImprove( closest->GetCostSoFar() ) )
        return false;

    const float jump = mover->GetMaxJumpHeight();
    FOR_EACH_VEC( exits, j )
    {
        const Exit &edge = exits[j];
        CNavArea *from = edge.from.Resolve( TheNavAreas );
        CNavArea *to = edge.to.Resolve( TheNavAreas );
        if ( !from || !to || (mover->IsAreaTraversable( to ) && !(from->GetZDeltaAtEdgeToArea( *to ) > jump)) )
            return false;
    }
    FOR_EACH_VEC( TheNavAreas, i )
    {
        if ( !members[i] ) continue;
        CNavArea *area = TheNavAreas[i];
        const float sq = (area->GetCenter() - goal).LengthSqr();
        if ( (!target && area->Contains( goal )) ||
             (area != start && (sq > 0.0f ? FastSqrtEst( sq ) : 0.0f) < distance) )
            return false;

        const auto &up = *area->GetLadders( CNavLadder::LADDER_UP );
        const auto &down = *area->GetLadders( CNavLadder::LADDER_DOWN );
        auto escapes = []( CNavArea *to ) { return to && !Inside( to ) && mover->IsAreaTraversable( to ); };
        FOR_EACH_VEC( up, j )
        {
            auto *ladder = up[j].ladder;
            if ( escapes( ladder->m_topForwardArea ) || escapes( ladder->m_topLeftArea ) ||
                 escapes( ladder->m_topRightArea ) ) return false;
        }
        FOR_EACH_VEC( down, j )
            if ( escapes( down[j].ladder->m_bottomArea ) ) return false;
        if ( area->HasElevator() )
        {
            const auto &links = area->GetElevatorAreas();
            FOR_EACH_VEC( links, j )
                if ( escapes( links[j].area ) ) return false;
        }
    }
    const bool audit = VerifyChasePaths();
    if ( !WalkPath( closest, start, members.Count(), [audit]( CNavArea *node )
    {
        if ( audit ) check.AddToTail( Snapshot{node, node->GetCostSoFar(), node->GetParentHow()} );
    } ) )
    {
        check.RemoveAll();
        return false;
    }
    if ( PerfTrace::Enabled() ) PerfTrace::Emit( "PERF_CUT start=%u end=%u attempt=%d", start->GetID(), closest->GetID(), attempt );
    return !audit;
}
}

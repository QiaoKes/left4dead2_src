#pragma once

namespace ScriptSpawn
{
// Match the debris allowance in props.cpp. ED_Alloc reserves client slots,
// can recycle holes, and raises a fatal error when all slots are occupied.
constexpr int ReservedEdicts = 64;

template<class FreeSlot>
bool HasRoom( int count, int first, int highWater, int limit, FreeSlot isFree )
{
    if ( count <= 0 || first < 0 || highWater < first || highWater > limit ||
         count > limit - first - ReservedEdicts )
        return false;
    int needed = count + ReservedEdicts - ( limit - highWater );
    for ( int i = first; needed > 0 && i < highWater; ++i )
        if ( isFree( i ) ) --needed;
    return needed <= 0;
}
}

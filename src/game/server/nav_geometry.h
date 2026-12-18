#pragma once
#include <float.h>

namespace NavGeometry
{
    // Server thread only. Any geometry edit disables the snapshot until a full reload.
    inline bool ready = false;
    constexpr float unknown = FLT_MAX;

    template<class Cost, class Area, class Ladder, class Elevator>
    inline float Evaluate( Cost &cost, Area *to, Area *from, Ladder *ladder, Elevator *elevator,
                           float length, float deltaZ )
    {
        if constexpr ( requires { cost.FloorCost( to, from, length, deltaZ ); } )
        {
            if ( ready && deltaZ != unknown && !ladder && !elevator )
                return cost.FloorCost( to, from, length, deltaZ );
        }
        return cost( to, from, ladder, elevator, length );
    }
}

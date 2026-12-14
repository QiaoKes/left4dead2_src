#pragma once

#include <cstddef>
#include <cstdint>

namespace ModelDynamicLight
{
// Masks, leaf caches and light pointers use the original cl_dlights slot.
inline int ActiveSlot( int slot, unsigned activeMask )
{
    return unsigned( slot ) < 32 && ( activeMask & ( 1u << slot ) ) ? slot : -1;
}

// A cache slot can be reused by a different dlight. Capture eligibility when
// converting the actual source, not by looking up the active index later.
inline int SourceFrame( int frame, int flags, bool exclusive, float outerAngle, float radius )
{
    return !flags && !exclusive && outerAngle == 0 && radius > 0 ? frame : -1;
}

// Only the initial dlight region participates. The same array has a trailing
// elight region reserved for entity-only effects. Do not compare or subtract
// unrelated C++ pointers (e.g. world lump vs. runtime pool).
template <typename Light, size_t Pool, size_t Slots>
bool IsCurrentPoint( const Light *light, const Light (&pool)[Pool], const int (&frames)[Slots], int frame )
{
    static_assert( Slots <= Pool );
    const uintptr_t offset = reinterpret_cast<uintptr_t>( light ) - reinterpret_cast<uintptr_t>( pool );
    return frame > 0 && offset < Slots * sizeof( Light ) && offset % sizeof( Light ) == 0 &&
           frames[offset / sizeof( Light )] == frame;
}
}

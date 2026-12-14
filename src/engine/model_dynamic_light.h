#pragma once

namespace ModelDynamicLight
{
// Masks, leaf caches and light pointers use the original cl_dlights slot.
inline int ActiveSlot( int slot, unsigned activeMask )
{
    return unsigned( slot ) < 32 && ( activeMask & ( 1u << slot ) ) ? slot : -1;
}
}

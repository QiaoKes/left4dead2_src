#include <cmath>
#include "tier0/platform.h"
#include "mathlib/math_pfns.h"

// The x86 implementation in sse.cpp relies on MSVC inline assembly.
void FastSinCos( float radians, float *sine, float *cosine )
{
    *sine = std::sin( radians );
    *cosine = std::cos( radians );
}

float FastCos( float radians )
{
    return std::cos( radians );
}

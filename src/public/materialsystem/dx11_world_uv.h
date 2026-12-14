#pragma once

namespace DX11
{
// DepthWrite clips the sampled base texture alone. BSP vertex alpha may
// contain displacement layer weights, even on an otherwise opaque surface.
inline unsigned WorldCasterColor( unsigned color, bool depthOverride )
{
    return depthOverride ? color | 0xff000000u : color;
}

// Mode 0 multiplies the base RGB by a neutral-gray data texture. Reject
// unsupported channel semantics rather than interpreting them as gray noise.
inline bool IsWorldDetail( int mode, bool alphaMask, bool ssBump, float scale, float factor )
{
    return mode == 0 && !alphaMask && !ssBump && scale > 0.f && scale <= 16384.f &&
           factor >= 0.f && factor <= 1.f;
}

// World PBR samples the transformed base UV for every channel. The BSP
// lightmap has independent coordinates. Reject translation, rotation and flips.
inline bool IsWorldUvScale( const float *m )
{
    for ( int i = 0; i < 16; ++i )
    {
        if ( i == 0 || i == 5 )
        {
            if ( !( m[i] > 0.f && m[i] <= 16384.f ) ) return false;
        }
        else if ( m[i] != ( i == 10 || i == 15 ? 1.f : 0.f ) )
            return false;
    }
    return true;
}
}

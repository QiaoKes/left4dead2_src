#pragma once

#include <cmath>
#include <cstring>
#include "mathlib/vmatrix.h"

namespace DX11
{
// Snapshot the opaque main-view matrices before UI/post replaces the matrix stack.
// Use one history per view. Advance epoch on map, effect or viewport changes and
// only promote current to previous when its matching history was written.
struct TemporalView
{
    VMatrix view, projection;
    unsigned width = 0, height = 0, frame = 0, epoch = 0;
    float minZ = 0, maxZ = 1;
};

// Matches reprojection.hlsli. Even when history is invalid, the current
// viewport depth range is needed by AO, GI, SSR and the depth debug view.
struct alignas(16) TemporalReprojection
{
    float clipToPrevious[16]{};
    float depth[4]{}; // viewport min/max, NDC depth = A - B / eyeDistance
    float guard[4]{}; // half texel xy, absolute (Source units) and relative depth tolerances
};
static_assert( sizeof( TemporalReprojection ) == 96 );

inline bool BuildTemporalReprojection( const TemporalView &current, const TemporalView &previous,
                                       TemporalReprojection &out )
{
    out = {};
    if ( !( current.minZ >= 0 && current.minZ < current.maxZ && current.maxZ <= 1 ) ) return false;
    out.depth[0] = current.minZ;
    out.depth[1] = current.maxZ;
    if ( !current.width || !current.height || current.width != previous.width || current.height != previous.height ||
         current.epoch != previous.epoch || current.frame != previous.frame + 1u ||
         current.minZ != previous.minZ || current.maxZ != previous.maxZ ) return false;

    // ShaderAPI already holds transposed Source matrices. Only accept conventional
    // D3D perspective, including off-centre projections. FOV changes reset history.
    const VMatrix &p = current.projection;
    if ( p[2][3] != -1 || p[3][3] != 0 || !( p[3][2] < 0 && p[2][2] <= -1 ) ||
         p[0][2] != 0 || p[1][2] != 0 || p[0][3] != 0 || p[1][3] != 0 ) return false;
    for ( int i = 0; i < 16; ++i )
        if ( !std::isfinite( p.Base()[i] ) || !std::isfinite( previous.projection.Base()[i] ) ||
             std::fabs( p.Base()[i] - previous.projection.Base()[i] ) > 1e-5f ||
             !std::isfinite( current.view.Base()[i] ) || !std::isfinite( previous.view.Base()[i] ) ) return false;

    // Compose camera-relative motion before projection to avoid cancellation at
    // large map coordinates. Source view rotations are orthonormal, so R^-1 = R^T.
    VMatrix relative;
    relative.Identity();
    for ( int i = 0; i < 3; ++i )
    {
        for ( int j = 0; j < 3; ++j )
        {
            relative[i][j] = 0;
            for ( int k = 0; k < 3; ++k ) relative[i][j] += current.view[k][i] * previous.view[k][j];
        }
    }
    float distanceSquared = 0;
    for ( int j = 0; j < 3; ++j )
    {
        relative[3][j] = previous.view[3][j];
        for ( int i = 0; i < 3; ++i ) relative[3][j] -= current.view[3][i] * relative[i][j];
        distanceSquared += relative[3][j] * relative[3][j];
    }
    // A 60-degree turn (rotation trace = 2) or 128-unit step is a camera cut.
    if ( !( relative[0][0] + relative[1][1] + relative[2][2] > 2.f && distanceSquared < 128.f * 128.f ) )
        return false;
    VMatrix inverseProjection;
    if ( !MatrixInverseGeneral( p, inverseProjection ) ) return false;
    const VMatrix clip = inverseProjection * relative * previous.projection;
    for ( int i = 0; i < 16; ++i ) if ( !std::isfinite( clip.Base()[i] ) ) return false;
    std::memcpy( out.clipToPrevious, clip.Base(), sizeof( out.clipToPrevious ) );
    out.depth[2] = -p[2][2];
    out.depth[3] = -p[3][2];
    out.guard[0] = 0.5f / current.width;
    out.guard[1] = 0.5f / current.height;
    out.guard[2] = 0.5f;
    out.guard[3] = 0.01f;
    return true;
}
}

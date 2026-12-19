#pragma once

#include "tier0/perf_gpu.h"
#include <cstdint>

namespace DX11
{
using Stage = PerfTrace::GpuStage;

struct GpuScopes
{
    Stage stack[16]{};
    unsigned depth = 0;
    bool flashlight = false;

    // An outer shadow or water pass owns all its subdraws. Every timestamp
    // interval is charged to exactly one stage.
    bool Marker( Stage stage )
    {
        if ( stage == Stage::Other )
        {
            if ( !depth ) return false;
            --depth;
            return true;
        }
        if ( depth >= 16 || stage >= Stage::Count ) return false;
        if ( Current() == Stage::Shadow || Current() == Stage::Water || Current() == Stage::Reflection ) stage = Current();
        stack[depth++] = stage;
        return true;
    }

    Stage Current() const { return depth ? stack[depth - 1] : Stage::Other; }

    // Flashlight mode is render state, not a balanced pair of view markers.
    // Measure additive lighting separately, never count shadow depth twice.
    Stage Effective() const
    {
        const auto owner = Current();
        if ( owner == Stage::Shadow || owner == Stage::Reflection || owner == Stage::Water ) return owner;
        return flashlight ? Stage::Flashlight : owner;
    }
};

struct GpuIntervals
{
    std::uint64_t ticks[unsigned( Stage::Count )]{};
    std::uint64_t total = 0;

    static const char *ClockError( bool valid, bool disjoint, std::uint64_t frequency, unsigned stamps )
    {
        if ( !valid ) return "invalid";
        if ( disjoint ) return "disjoint";
        return frequency && stamps >= 2 ? nullptr : "invalid";
    }

    bool Add( Stage stage, std::uint64_t start, std::uint64_t end )
    {
        if ( stage >= Stage::Count || end < start ) return false;
        ticks[unsigned( stage )] += end - start;
        total += end - start;
        return true;
    }
};

void StartGpuTiming();
void BeginGpuTiming();
void GpuStage( Stage stage );
void GpuMarker( unsigned stage );
void GpuFlashlight( bool enabled );
void EndGpuTiming( unsigned frame );
void ReleaseGpuTiming();
}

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
};

struct GpuIntervals
{
    std::uint64_t ticks[unsigned( Stage::Count )]{};
    std::uint64_t total = 0;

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
void EndGpuTiming( unsigned frame );
void ReleaseGpuTiming();
}

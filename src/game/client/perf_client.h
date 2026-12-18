#pragma once
#include "tier0/perf_work.h"

namespace ClientWork
{
inline int sampleFrame = -1, opaque = 0;
inline PerfTrace::Work bones, blend, matrix, animation, models, net;

inline void Report( int frame, int tick )
{
    if ( !PerfTrace::Enabled() ) return;
    if ( sampleFrame == frame )
    {
        PerfTrace::Emit( "PERF_INFECTED frame=%d opaque_unique=%d opaque_n=%d", frame, opaque, opaque );
        sampleFrame = -1;
    }
    auto b = bones.Drain(), a = blend.Drain(), m = matrix.Drain(), n = net.Drain(), snd = PerfTrace::sound.Drain();
    PerfTrace::Emit( "PERF_CLIENT frame=%d tick=%d bone_n=%u bone_ms=%.4f blend_n=%u blend_ms=%.4f "
                     "matrix_n=%u matrix_ms=%.4f anim_ms=%.4f model_ms=%.4f net_n=%u net_ms=%.4f emit_n=%u emit_ms=%.4f",
                     frame, tick, b.calls, b.ms, a.calls, a.ms, m.calls, m.ms, animation.Drain().ms, models.Drain().ms, n.calls, n.ms, snd.calls, snd.ms );
}
}

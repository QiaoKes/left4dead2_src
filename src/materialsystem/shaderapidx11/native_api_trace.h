#pragma once
#include "native_perf_detail.h"
#include "tier0/perf_gpu.h"
#include "tier0/perf_events.h"

namespace DX11::ApiTrace
{
// Compare consecutive API argument sets, never query or modify driver state.
// An identical call is not necessarily redundant (e.g. automatic SRV unbind).
enum Kind { VS, PS, Layout, VB, IB, Blend, Depth, Raster, VSampler, PSampler, VSrv, PSrv, VCb, PCb, Count };
struct Signature
{
    unsigned calls{}, same{};
    uintptr_t previous{};
    void Record( uintptr_t key )
    {
        same += calls && previous == key;
        previous = key;
        ++calls;
    }
};
using Stage = PerfTrace::GpuStage;
struct StageStats { unsigned draws{}; uint64_t triangles{}; };
struct Frame
{
    Signature state[Count]{};
    unsigned discard{}, append{}, cacheHits{}, cacheMisses{}, evicted{}, pipelineHits{}, pipelineMisses{};
    unsigned infected{}, survivors{}, flashlight{}, shadowModels{}, shadowWorld{};
    uint64_t discardBytes{}, appendBytes{};
    Stage stage = Stage::Other;
    StageStats stages[unsigned( Stage::Count )]{};
    // Empty projected-light passes are common for studio decals. Delay their
    // timestamp until an actual draw and discard it on the next transition.
    void (*firstDraw)() = nullptr;
    void SelectStage( Stage next, void (*begin)() = nullptr )
    {
        stage = next;
        firstDraw = begin;
    }
    void Draw( unsigned triangles )
    {
        if ( firstDraw )
        {
            firstDraw();
            firstDraw = nullptr;
        }
        auto &s = stages[unsigned( stage )];
        ++s.draws;
        s.triangles += triangles;
    }
};
// Render submission is serialized on the immediate context.
inline Frame current;
// Lightweight play needs draw volume, not per-binding hashes or fault history.
inline std::atomic<bool> workload{ false };
inline bool CountDraws() { return workload.load( std::memory_order_relaxed ); }
inline bool Enabled() { return PerfDetail::enabled.load( std::memory_order_relaxed ); }
inline uintptr_t Mix( uintptr_t seed, uintptr_t word )
{
    return seed * 1099511628211ull ^ word;
}
inline void Bind( Kind kind, const void *object, uintptr_t detail = 0 )
{
    if ( Enabled() ) current.state[kind].Record( Mix( uintptr_t( object ), detail ) );
}
template<typename T>
inline void Range( Kind kind, unsigned start, unsigned count, T *const *objects )
{
    if ( !Enabled() ) return;
    uintptr_t key = Mix( start, count );
    for ( unsigned i = 0; i < count; ++i ) key = Mix( key, uintptr_t( objects[i] ) );
    current.state[kind].Record( key );
}
inline void Report( unsigned frame, long long qpc )
{
    auto &f = current;
    const auto *a = f.state;
    PerfTrace::Emit( "PERF_API frame=%u qpc=%lld "
                     "vs_n=%u vs_repeat_n=%u "
                     "ps_n=%u ps_repeat_n=%u "
                     "layout_n=%u layout_repeat_n=%u "
                     "vb_n=%u vb_repeat_n=%u "
                     "ib_n=%u ib_repeat_n=%u "
                     "blend_n=%u blend_repeat_n=%u "
                     "depth_n=%u depth_repeat_n=%u "
                     "raster_n=%u raster_repeat_n=%u "
                     "vsampler_n=%u vsampler_repeat_n=%u "
                     "psampler_n=%u psampler_repeat_n=%u "
                     "vsrv_n=%u vsrv_repeat_n=%u "
                     "psrv_n=%u psrv_repeat_n=%u "
                     "vcb_n=%u vcb_repeat_n=%u "
                     "pcb_n=%u pcb_repeat_n=%u "
                     "discard_n=%u no_overwrite_n=%u discard_bytes=%llu no_overwrite_bytes=%llu "
                     "geometry_hit_n=%u geometry_miss_n=%u geometry_evict_n=%u pipeline_hit_n=%u pipeline_miss_n=%u "
                     "infected_n=%u survivor_n=%u flashlight_n=%u shadow_models_n=%u shadow_world_n=%u\n",
                     frame, qpc,
                     a[VS].calls, a[VS].same,
                     a[PS].calls, a[PS].same,
                     a[Layout].calls, a[Layout].same,
                     a[VB].calls, a[VB].same,
                     a[IB].calls, a[IB].same,
                     a[Blend].calls, a[Blend].same,
                     a[Depth].calls, a[Depth].same,
                     a[Raster].calls, a[Raster].same,
                     a[VSampler].calls, a[VSampler].same,
                     a[PSampler].calls, a[PSampler].same,
                     a[VSrv].calls, a[VSrv].same,
                     a[PSrv].calls, a[PSrv].same,
                     a[VCb].calls, a[VCb].same,
                     a[PCb].calls, a[PCb].same,
                     f.discard, f.append, f.discardBytes, f.appendBytes,
                     f.cacheHits, f.cacheMisses, f.evicted, f.pipelineHits, f.pipelineMisses,
                     f.infected, f.survivors, f.flashlight, f.shadowModels, f.shadowWorld );
}
inline void ReportStages( unsigned frame, long long qpc )
{
    const auto *s = current.stages;
    PerfTrace::Emit( "PERF_STAGE frame=%u qpc=%lld"
                     " other_draws=%u other_triangles=%llu"
                     " world_draws=%u world_triangles=%llu"
                     " models_draws=%u models_triangles=%llu"
                     " decals_draws=%u decals_triangles=%llu"
                     " shadow_draws=%u shadow_triangles=%llu"
                     " water_draws=%u water_triangles=%llu"
                     " translucent_draws=%u translucent_triangles=%llu"
                     " particles_draws=%u particles_triangles=%llu"
                     " viewmodel_draws=%u viewmodel_triangles=%llu"
                     " post_draws=%u post_triangles=%llu"
                     " ui_draws=%u ui_triangles=%llu"
                     " resolve_draws=%u resolve_triangles=%llu"
                     " staticprops_draws=%u staticprops_triangles=%llu"
                     " reflection_draws=%u reflection_triangles=%llu"
                     " bloom_draws=%u bloom_triangles=%llu"
                     " postcomposite_draws=%u postcomposite_triangles=%llu"
                     " flashlight_draws=%u flashlight_triangles=%llu"
                     "\n", frame, qpc,
                     s[unsigned( Stage::Other )].draws, s[unsigned( Stage::Other )].triangles,
                     s[unsigned( Stage::World )].draws, s[unsigned( Stage::World )].triangles,
                     s[unsigned( Stage::Models )].draws, s[unsigned( Stage::Models )].triangles,
                     s[unsigned( Stage::Decals )].draws, s[unsigned( Stage::Decals )].triangles,
                     s[unsigned( Stage::Shadow )].draws, s[unsigned( Stage::Shadow )].triangles,
                     s[unsigned( Stage::Water )].draws, s[unsigned( Stage::Water )].triangles,
                     s[unsigned( Stage::Translucent )].draws, s[unsigned( Stage::Translucent )].triangles,
                     s[unsigned( Stage::Particles )].draws, s[unsigned( Stage::Particles )].triangles,
                     s[unsigned( Stage::Viewmodel )].draws, s[unsigned( Stage::Viewmodel )].triangles,
                     s[unsigned( Stage::Post )].draws, s[unsigned( Stage::Post )].triangles,
                     s[unsigned( Stage::UI )].draws, s[unsigned( Stage::UI )].triangles,
                     s[unsigned( Stage::Resolve )].draws, s[unsigned( Stage::Resolve )].triangles,
                     s[unsigned( Stage::StaticProps )].draws, s[unsigned( Stage::StaticProps )].triangles,
                     s[unsigned( Stage::Reflection )].draws, s[unsigned( Stage::Reflection )].triangles,
                     s[unsigned( Stage::Bloom )].draws, s[unsigned( Stage::Bloom )].triangles,
                     s[unsigned( Stage::PostComposite )].draws, s[unsigned( Stage::PostComposite )].triangles,
                     s[unsigned( Stage::Flashlight )].draws, s[unsigned( Stage::Flashlight )].triangles );
    current = {};
}
}

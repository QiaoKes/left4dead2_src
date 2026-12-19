#include "dx11_timing.h"
#include "native_device.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include "tier0/perf_trace.h"
#include "tier0/perf_events.h"
#include "native_api_trace.h"
#include "tier0/dbg.h"

namespace DX11
{
namespace
{
using Query = Microsoft::WRL::ComPtr<ID3D11Query>;
// Allocate lazily. Crowds may alternate between base and additive draws
// hundreds of times; keep the number of driver queries bounded.
constexpr unsigned Capacity = 1024;
struct Sample
{
    Query clock, stamp[Capacity];
    Stage stages[Capacity];
    unsigned count = 0, frame = 0;
    LONGLONG qpc = 0;
    const char *error = nullptr;
    bool pending = false;
};
struct Timing
{
    Sample ring[8];
    Sample *current = nullptr;
    GpuScopes scopes;
    unsigned cursor = 0;
    bool enabled = false, unavailable = false;
};
Timing timer;

void Issue( Sample &s, Stage stage )
{
    if ( s.error ) return;
    if ( s.count == Capacity ) { s.error = "overflow"; return; }
    auto &query = s.stamp[s.count];
    const D3D11_QUERY_DESC desc{ D3D11_QUERY_TIMESTAMP, 0 };
    if ( !query && FAILED( Device()->CreateQuery( &desc, &query ) ) ) { s.error = "unavailable"; return; }
    Context()->End( query.Get() );
    s.stages[s.count++] = stage;
}

void Missing( unsigned frame, LONGLONG qpc, const char *status )
{
    PerfTrace::Emit( "PERF_GPU frame=%u qpc=%lld status=%s\n", frame, qpc, status );
}

// The original frame number and submission QPC travel with the queries. S_FALSE
// leaves the slot owned by the GPU. Never flush or spin waiting for a result.
void Collect( Sample &s )
{
    constexpr UINT flags = D3D11_ASYNC_GETDATA_DONOTFLUSH;
    D3D11_QUERY_DATA_TIMESTAMP_DISJOINT clock{};
    HRESULT hr = Context()->GetData( s.clock.Get(), &clock, sizeof( clock ), flags );
    if ( hr == S_FALSE ) return;
    if ( !s.error ) s.error = GpuIntervals::ClockError( hr == S_OK, clock.Disjoint != FALSE, clock.Frequency, s.count );
    UINT64 previous = 0;
    GpuIntervals intervals;
    for ( unsigned i = 0; !s.error && i < s.count; ++i )
    {
        UINT64 stamp = 0;
        hr = Context()->GetData( s.stamp[i].Get(), &stamp, sizeof( stamp ), flags );
        if ( hr == S_FALSE ) return;
        if ( FAILED( hr ) || ( i && !intervals.Add( s.stages[i-1], previous, stamp ) ) )
            s.error = "invalid";
        previous = stamp;
    }
    s.pending = false;
    if ( s.error ) { Missing( s.frame, s.qpc, s.error ); return; }
    const double scale = 1000.0 / clock.Frequency;
    auto ms = [&]( Stage stage ) { return intervals.ticks[unsigned( stage )] * scale; };
    PerfTrace::Emit( "PERF_GPU frame=%u qpc=%lld status=ok frame_ms=%.5f intervals=%u "
         "world_ms=%.5f models_ms=%.5f decals_ms=%.5f shadow_ms=%.5f water_ms=%.5f translucent_ms=%.5f "
         "particles_ms=%.5f viewmodel_ms=%.5f post_ms=%.5f ui_ms=%.5f resolve_ms=%.5f other_ms=%.5f "
         "staticprops_ms=%.5f reflection_ms=%.5f bloom_ms=%.5f composite_ms=%.5f flashlight_ms=%.5f\n",
         s.frame, s.qpc, intervals.total * scale, s.count - 1,
         ms( Stage::World ), ms( Stage::Models ), ms( Stage::Decals ), ms( Stage::Shadow ),
         ms( Stage::Water ), ms( Stage::Translucent ), ms( Stage::Particles ), ms( Stage::Viewmodel ),
         ms( Stage::Post ), ms( Stage::UI ), ms( Stage::Resolve ), ms( Stage::Other ),
         ms( Stage::StaticProps ), ms( Stage::Reflection ), ms( Stage::Bloom ), ms( Stage::PostComposite ),
         ms( Stage::Flashlight ) );
}
}

void StartGpuTiming()
{
    timer.enabled = PerfTrace::TimingEnabled();
    BeginGpuTiming();
}

void BeginGpuTiming()
{
    if ( !timer.enabled || timer.current ) return;
    // Draw counts are independent of query availability. Preserve mode across
    // Present, but start each frame with a fresh view stack.
    timer.scopes.depth = 0;
    ApiTrace::current.SelectStage( timer.scopes.Effective() );
    if ( timer.unavailable ) return;
    Sample &s = timer.ring[timer.cursor++ % ARRAYSIZE( timer.ring )];
    if ( s.pending ) Collect( s );
    if ( s.pending ) return;
    const D3D11_QUERY_DESC desc{ D3D11_QUERY_TIMESTAMP_DISJOINT, 0 };
    if ( !s.clock && FAILED( Device()->CreateQuery( &desc, &s.clock ) ) )
    {
        timer.unavailable = true;
        return;
    }
    s.count = 0;
    s.error = nullptr;
    Context()->Begin( s.clock.Get() );
    timer.current = &s;
    Issue( s, Stage::Other );
    GpuStage( timer.scopes.Effective() );
}

void GpuStage( Stage stage )
{
    if ( !timer.enabled ) return;
    ApiTrace::current.SelectStage( stage );
    auto *s = timer.current;
    if ( !s || s->error || s->stages[s->count-1] == stage ) return;
    if ( stage == Stage::Flashlight )
    {
        ApiTrace::current.SelectStage( stage, [] { Issue( *timer.current, Stage::Flashlight ); } );
        return;
    }
    Issue( *s, stage );
}

void GpuMarker( unsigned stage )
{
    if ( !timer.enabled ) return;
    if ( !timer.scopes.Marker( static_cast<Stage>( stage ) ) )
    {
        if ( auto *s = timer.current; s && !s->error ) s->error = "scope_error";
        return;
    }
    GpuStage( timer.scopes.Effective() );
}

void GpuFlashlight( bool enabled )
{
    if ( !timer.enabled ) return;
    timer.scopes.flashlight = enabled;
    GpuStage( timer.scopes.Effective() );
}

void EndGpuTiming( unsigned frame )
{
    if ( !timer.enabled ) return;
    LARGE_INTEGER qpc;
    QueryPerformanceCounter( &qpc );
    auto *s = timer.current;
    if ( !s ) { Missing( frame, qpc.QuadPart, timer.unavailable ? "unavailable" : "busy" ); return; }
    if ( timer.scopes.depth && !s->error ) s->error = "scope_error";
    Issue( *s, Stage::Other );
    Context()->End( s->clock.Get() );
    s->qpc = qpc.QuadPart;
    s->frame = frame;
    s->pending = true;
    timer.current = nullptr;
}

void ReleaseGpuTiming()
{
    // BeginGpuTiming starts a speculative sample after Present. It has no
    // submission ID if we shut down before the next Present.
    if ( timer.current ) Context()->End( timer.current->clock.Get() );
    for ( auto &s : timer.ring )
    {
        if ( s.pending ) Collect( s );
        if ( s.pending ) Missing( s.frame, s.qpc, "pending" );
    }
    timer = {};
}
}

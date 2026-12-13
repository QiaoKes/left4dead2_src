#include "dx11_timing.h"
#include "dx11_backend.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include "tier0/icommandline.h"
#include "tier0/dbg.h"

namespace DX11
{
namespace
{
using Query = Microsoft::WRL::ComPtr<ID3D11Query>;
constexpr unsigned Capacity = 64;
struct Sample
{
    Query clock, stamp[Capacity];
    Stage stages[Capacity];
    unsigned count = 0;
    bool pending = false, overflow = false;
    LONGLONG qpc = 0;
};
struct Timing
{
    Sample ring[8];
    Sample *current = nullptr;
    unsigned cursor = 0, valid = 0, busy = 0, invalid = 0, skipped = 0;
    double sum[unsigned( Stage::Count )]{};
    bool enabled = false;
};
Timing timer;

bool Issue( Sample &s, Stage stage )
{
    if ( s.count == Capacity ) return false;
    auto &query = s.stamp[s.count];
    const D3D11_QUERY_DESC desc{ D3D11_QUERY_TIMESTAMP, 0 };
    if ( !query && FAILED( Device()->CreateQuery( &desc, &query ) ) ) return false;
    Context()->End( query.Get() );
    s.stages[s.count++] = stage;
    return true;
}

// A busy slot stays owned by the GPU. Never flush or overwrite it.
void Collect( Sample &s )
{
    constexpr UINT flags = D3D11_ASYNC_GETDATA_DONOTFLUSH;
    D3D11_QUERY_DATA_TIMESTAMP_DISJOINT clock{};
    HRESULT hr = Context()->GetData( s.clock.Get(), &clock, sizeof( clock ), flags );
    if ( hr == S_FALSE ) { ++timer.busy; return; }
    bool ok = SUCCEEDED( hr ) && !clock.Disjoint && clock.Frequency && !s.overflow && s.count >= 2;
    UINT64 previous = 0;
    double ms[unsigned( Stage::Count )]{};
    for ( unsigned i = 0; ok && i < s.count; ++i )
    {
        UINT64 stamp = 0;
        hr = Context()->GetData( s.stamp[i].Get(), &stamp, sizeof( stamp ), flags );
        if ( hr == S_FALSE ) { ++timer.busy; return; }
        if ( FAILED( hr ) || stamp < previous ) { ok = false; break; }
        if ( i ) ms[unsigned( s.stages[i-1] )] += 1000.0 * ( stamp - previous ) / clock.Frequency;
        previous = stamp;
    }
    s.pending = false;
    if ( !ok ) { ++timer.invalid; return; }
    for ( unsigned i = 0; i < unsigned( Stage::Count ); ++i ) timer.sum[i] += ms[i];
    if ( ++timer.valid % 120 == 0 )
    {
        auto &v = timer.sum;
        Msg( "PERF_GPU qpc=%lld samples=120 frame_ms=%.4f scene_ms=%.4f shadow_ms=%.4f post_ms=%.4f other_ms=%.4f valid=%u busy=%u invalid=%u skipped=%u gtao_ms=%.4f ssgi_ms=%.4f ssr_ms=%.4f composite_ms=%.4f\n",
             s.qpc, ( v[0]+v[1]+v[2]+v[3]+v[4]+v[5]+v[6]+v[7] )/120, v[0]/120, v[1]/120, v[2]/120, v[3]/120,
             timer.valid, timer.busy, timer.invalid, timer.skipped, v[4]/120, v[5]/120, v[6]/120, v[7]/120 );
        for ( double &value : v ) value = 0;
    }
}
}

void StartGpuTiming()
{
    timer.enabled = CommandLine()->FindParm( "-dx11gputime" ) != 0;
    BeginGpuTiming();
}

void BeginGpuTiming()
{
    if ( !timer.enabled || timer.current ) return;
    Sample &s = timer.ring[timer.cursor++ % ARRAYSIZE( timer.ring )];
    if ( s.pending ) Collect( s );
    if ( s.pending ) { ++timer.skipped; return; }
    const D3D11_QUERY_DESC desc{ D3D11_QUERY_TIMESTAMP_DISJOINT, 0 };
    if ( !s.clock && FAILED( Device()->CreateQuery( &desc, &s.clock ) ) )
    {
        Warning( "DX11: GPU timing unavailable\n" );
        timer.enabled = false;
        return;
    }
    s.count = 0;
    Context()->Begin( s.clock.Get() );
    timer.current = &s;
    s.overflow = !Issue( s, Stage::Scene );
}

void GpuStage( Stage stage )
{
    auto *s = timer.current;
    if ( !s || s->overflow || s->stages[s->count-1] == stage ) return;
    s->overflow = !Issue( *s, stage );
}

void EndGpuTiming()
{
    auto *s = timer.current;
    if ( !s ) return;
    if ( !Issue( *s, Stage::Other ) ) s->overflow = true;
    Context()->End( s->clock.Get() );
    LARGE_INTEGER qpc;
    QueryPerformanceCounter( &qpc );
    s->qpc = qpc.QuadPart;
    s->pending = true;
    timer.current = nullptr;
}

void ReleaseGpuTiming()
{
    EndGpuTiming();
    if ( timer.enabled )
        Msg( "PERF_GPU_END valid=%u busy=%u invalid=%u skipped=%u\n",
             timer.valid, timer.busy, timer.invalid, timer.skipped );
    timer = {};
}
}

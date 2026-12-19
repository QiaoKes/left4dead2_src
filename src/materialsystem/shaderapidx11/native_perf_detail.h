#pragma once

#include <windows.h>
#include <atomic>
#include <cstdint>

namespace DX11::PerfDetail
{
// CPU wall time at selected API boundaries. A worker call belongs to the
// interval in which it returns, even if it began before the last Present.
// Pack count and elapsed ticks so the Present thread drains them together.
enum Kind { Texture, Upload, Cache, Buffer, VertexMap, IndexMap, ConstantMap, VS, PS, Layout, Flip,
            Batch, Prepare, Bind, Submit, Sync, Flush, Count };
inline std::atomic<bool> enabled{false};
inline std::atomic<uint64_t> pending[Count]{};
constexpr unsigned TickBits = 40;
constexpr uint64_t TickMask = (1ull << TickBits) - 1;
inline long long Now()
{
    LARGE_INTEGER qpc;
    QueryPerformanceCounter( &qpc );
    return qpc.QuadPart;
}
// Render-thread only, reset after Present. Count decisions, not driver calls.
struct Decisions
{
    int hostFrame = -1;
    unsigned passes{}, programs{}, fixed{}, samplers{}, views{};
    unsigned uploads{}, reused{}, queryFlush{}, queryPending{}, timeouts{};
    uint64_t bytes{};
    // If two different producers contribute to one Present (e.g. while
    // loading), its cost cannot safely be assigned to the last marker.
    void HostMarker( int frame )
    {
        if ( hostFrame == -1 ) hostFrame = frame;
        else if ( hostFrame != frame ) hostFrame = -2;
    }
    void Pass( bool program, bool pipeline, bool sampler, bool view )
    {
        ++passes;
        programs += program;
        fixed += pipeline;
        samplers += sampler;
        views += view;
    }
};
inline Decisions decisions;
inline void Constant( size_t bytes )
{
    if ( !enabled.load( std::memory_order_relaxed ) ) return;
    if ( bytes ) { ++decisions.uploads; decisions.bytes += bytes; }
    else ++decisions.reused;
}
struct Scope
{
    Kind kind;
    long long start;
    explicit Scope( Kind k ) : kind( k ), start( enabled.load( std::memory_order_relaxed ) ? Now() : 0 ) {}
    void Next( Kind next )
    {
        if ( start )
        {
            const auto now = Now();
            pending[kind].fetch_add( (1ull << TickBits) + ( now - start ), std::memory_order_relaxed );
            start = now;
            kind = next;
        }
    }
    ~Scope() { Next( Count ); }
};
template<Kind K, class F> inline HRESULT Measure( F fn )
{
    Scope sample( K );
    return fn();
}
}

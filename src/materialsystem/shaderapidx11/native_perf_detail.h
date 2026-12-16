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
            Batch, Prepare, Bind, Submit, Count };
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

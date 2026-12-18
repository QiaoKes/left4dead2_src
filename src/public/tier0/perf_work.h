#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include "tier0/perf_trace.h"
#include "tier0/perf_events.h"
#include "tier0/client_trace.h"

namespace PerfTrace
{
// Record calls on completion. Worker calls can span a frame boundary.
// Drain the call count and duration together. Durations are inclusive.
struct Work
{
    static constexpr uint64_t Call = 1ull << 44;
    struct Sample
    {
        unsigned calls;
        double ms;
    };
    std::atomic<uint64_t> pending{};

    void Add( uint64_t ns )
    {
        pending.fetch_add( Call + ns, std::memory_order_relaxed );
    }

    Sample Drain()
    {
        auto value = pending.exchange( 0, std::memory_order_relaxed );
        return { static_cast<unsigned>( value / Call ), double( value % Call ) / 1000000.0 };
    }
};

// The shared sound emitter is built once into each of client and server.
inline Work sound;

class WorkScope
{
    using Clock = std::chrono::steady_clock;
    Work &work;
    Clock::time_point start;
public:
    explicit WorkScope( Work &target ) : work( target ), start( Enabled() ? Clock::now() : Clock::time_point{} ) {}
    ~WorkScope()
    {
        if ( start != Clock::time_point{} )
            work.Add( std::chrono::duration_cast<std::chrono::nanoseconds>( Clock::now() - start ).count() );
    }
    WorkScope( const WorkScope & ) = delete;
    WorkScope &operator=( const WorkScope & ) = delete;
};
}

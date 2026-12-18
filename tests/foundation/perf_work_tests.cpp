#include <gtest/gtest.h>
#include <thread>
#include "tier0/perf_work.h"

TEST( PerfWork, DrainsExactlyOnceAndPreservesZeroDurationCalls )
{
    PerfTrace::Work work;
    work.Add( 1000000 );
    work.Add( 0 );
    auto sample = work.Drain();
    EXPECT_EQ( sample.calls, 2u );
    EXPECT_DOUBLE_EQ( sample.ms, 1.0 );
    EXPECT_EQ( work.Drain().calls, 0u );
}

TEST( PerfWork, ConcurrentCompletionsStayWithTheirDurations )
{
    PerfTrace::Work work;
    constexpr int count = 5000;
    auto submit = [&] { for ( int i = 0; i < count; ++i ) work.Add( 1000 ); };
    std::thread a( submit ), b( submit );
    auto part = work.Drain();
    a.join();
    b.join();
    auto rest = work.Drain();
    EXPECT_EQ( part.calls + rest.calls, 2 * count );
    EXPECT_DOUBLE_EQ( part.ms, part.calls * 0.001 );
    EXPECT_DOUBLE_EQ( rest.ms, rest.calls * 0.001 );
}

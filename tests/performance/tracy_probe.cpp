// Opt-in smoke test for the shared client, driven by tracy-capture on localhost.
#include <gtest/gtest.h>
#include <chrono>
#include <thread>
#include "tier0/client_trace.h"

TEST(TracyProbe, ConnectedFrameTimeline)
{
    using namespace std::chrono_literals;
    CommandLine()->CreateCmdLine("tracy_probe -perftrace -perfmonitor -localbaseline -testscript probe");
    ASSERT_TRUE(PerfTrace::Start());
    EXPECT_TRUE(PerfTrace::Enabled());
    ___tracy_startup_profiler();
    for (int i = 0; !TracyCIsConnected && i < 250; ++i)
        std::this_thread::sleep_for(20ms);
    EXPECT_TRUE(TracyCIsConnected);
    for (int i = 0; i < 32; ++i)
    {
        CLIENT_TRACE_FRAME();
        CLIENT_TRACE_ZONE("Trace.OfflineProbe");
        CLIENT_TRACE_PLOT("Host.FrameID", i);
        std::this_thread::sleep_for(10ms);
    }
    ___tracy_shutdown_profiler();
    PerfTrace::Stop();
}

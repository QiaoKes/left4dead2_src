#include <gtest/gtest.h>
#include "tier0/platform.h"
#include "tier0/basetypes.h"
#include "tier0/memalloc.h"
#include "tier0/threadtools.h"
#include "tier0/perf_trace.h"
#include "mathlib/mathlib.h"

static_assert(sizeof(void*) == 8);
static_assert(_MSVC_LANG >= 202302L);

TEST(Tier0, DetailedTraceRequiresIsolatedLaunch)
{
    struct Options
    {
        bool monitor = true, local = true, play = true, deep = false, script = false;
        int FindParm(const char *name) const {
            if (!strcmp(name, "-perfmonitor")) return monitor;
            if (!strcmp(name, "-localbaseline")) return local;
            if (!strcmp(name, "-perfplay")) return play;
            if (!strcmp(name, "-perftrace")) return deep;
            if (!strcmp(name, "-testscript")) return script;
            return 0;
        }
    };
    for (int i = 0; i < 32; ++i)
    {
        Options o{bool(i & 1),bool(i & 2),bool(i & 4),bool(i & 8),bool(i & 16)};
        EXPECT_EQ(PerfTrace::PlayRequested(o), o.monitor && o.local && o.play) << i;
        EXPECT_EQ(PerfTrace::Requested(o), o.monitor && o.local && o.deep && (o.play || o.script)) << i;
    }
}

TEST(Tier0, Amd64ReportsRequiredSimdFeatures)
{
    const CPUInformation* cpu = GetCPUInformation();
    ASSERT_NE(cpu, nullptr);
    EXPECT_TRUE(cpu->m_bSSE);
    EXPECT_TRUE(cpu->m_bSSE2);
    EXPECT_STRNE(cpu->m_szProcessorID, "Generic_x86");
}

TEST(Tier0, AlignmentPreservesHighBits)
{
    constexpr uintptr_t address = 0x100000001ULL;
    EXPECT_EQ(ALIGN_VALUE(address, 16), 0x100000010ULL);
    EXPECT_EQ(AlignValue(address, 16), 0x100000010ULL);
}

TEST(Tier0, AtomicOperationsCross32BitBoundary)
{
    constexpr int64 boundary = 1LL << 32;
    volatile int64 counter = boundary - 1;
    EXPECT_EQ(ThreadInterlockedIncrement64(&counter), boundary);
    EXPECT_EQ(ThreadInterlockedDecrement64(&counter), boundary - 1);
    EXPECT_TRUE(ThreadInterlockedAssignIf64(&counter, boundary + 7, boundary - 1));
    EXPECT_FALSE(ThreadInterlockedAssignIf64(&counter, 0, 7));
    EXPECT_EQ(counter, boundary + 7);
}

TEST(Tier0, AllocationReportsUsableSize)
{
    ASSERT_NE(g_pMemAlloc, nullptr);
    void* block = MemAlloc_Alloc(257);
    ASSERT_NE(block, nullptr);
    EXPECT_GE(g_pMemAlloc->GetSize(block), 257u);
    MemAlloc_Free(block);
}

TEST(Tier0, ThreadLocalPreservesNegativeIntegers)
{
    CTHREADLOCALINT local;
    local = -123;
    EXPECT_EQ(local.Get(), -123);
}

TEST(Tier0, FloatingPointSetupPreservesRoundingMode)
{
    const unsigned saved = _mm_getcsr();
    _MM_SET_ROUNDING_MODE(_MM_ROUND_DOWN);
    SetupFPUControlWordForceExceptions();
    const unsigned exceptions = _mm_getcsr();
    SetupFPUControlWord();
    const unsigned normal = _mm_getcsr();
    _mm_setcsr(saved);

    EXPECT_EQ(exceptions & _MM_MASK_MASK, _MM_MASK_INEXACT | _MM_MASK_UNDERFLOW);
    EXPECT_EQ(normal & _MM_MASK_MASK, _MM_MASK_MASK);
    EXPECT_EQ(normal & _MM_ROUND_MASK, _MM_ROUND_DOWN);
}

TEST(Tier0, MathHelpersPreserveX86Rounding)
{
    EXPECT_EQ(RoundFloatToInt(2.5f), 2);
    EXPECT_EQ(RoundFloatToInt(3.5f), 4);
    EXPECT_EQ(Floor2Int(-1.25f), -2);
    EXPECT_EQ(Ceil2Int(-1.25f), -1);
    EXPECT_EQ(Float2Int(-1.75f), -1);
    EXPECT_EQ(RoundFloatToUnsignedLong(3.0e9f), 3000000000UL);
}

#include <thread>
#include <chrono>
#include <fstream>
#include <process.h>
#include "tier0/perf_events.h"
#include "tier0/logging.h"

TEST(Tier0, ThreadLocalLoggingRestoresNestedAndGlobalListeners)
{
    struct Listener : ILoggingListener {
        int calls = 0;
        void Log(const LoggingContext_t *, const tchar *) override { ++calls; }
    } global, outer, nested, other;
    auto channel = LoggingSystem_RegisterLoggingChannel("ScopeTest", nullptr);
    auto log = [&] { LoggingSystem_Log(channel, LS_MESSAGE, "probe"); };
    LoggingSystem_PushLoggingState(false);
    LoggingSystem_RegisterLoggingListener(&global);
    LoggingSystem_PushLoggingState(true);
    LoggingSystem_RegisterLoggingListener(&outer);
    log();
    std::thread worker([&] {
        LoggingSystem_PushLoggingState(true);
        LoggingSystem_RegisterLoggingListener(&other);
        for (int i=0; i<100; ++i) log();
        LoggingSystem_PopLoggingState(true);
        log();
    });
    LoggingSystem_PushLoggingState(true);
    LoggingSystem_RegisterLoggingListener(&nested);
    log();
    LoggingSystem_PopLoggingState(true);
    log();
    worker.join();
    LoggingSystem_PopLoggingState(true);
    log();
    LoggingSystem_PushLoggingState(true);
    log();
    LoggingSystem_PopLoggingState(true);
    LoggingSystem_PopLoggingState(false);
    EXPECT_EQ(global.calls, 2);
    EXPECT_EQ(outer.calls, 2);
    EXPECT_EQ(nested.calls, 1);
    EXPECT_EQ(other.calls, 100);
}

TEST(Tier0, PlayCaptureStopsWithoutClosingGame)
{
    using namespace std::chrono_literals;
    const auto pid = std::to_string(_getpid());
    const auto flag = "perf_stop_" + pid + ".flag";
    const auto path = "perf_events_" + pid + ".log";
    ASSERT_FALSE(std::ifstream(flag).good());
    for (bool deep : {false, true})
    {
        ASSERT_TRUE(PerfTrace::StartPlay(deep));
        EXPECT_TRUE(PerfTrace::Active());
        EXPECT_EQ(PerfTrace::Detailed(), deep);
        PerfTrace::Emit("PERF_TEST before=1");
        EXPECT_TRUE(std::ifstream(path).good()) << "The live collector needs shared read access";
        std::ofstream(flag).close();
        for (int n = 0; n < 300 && PerfTrace::Active(); ++n)
            std::this_thread::sleep_for(10ms);
        EXPECT_FALSE(PerfTrace::Active());
        EXPECT_FALSE(PerfTrace::Detailed());
        PerfTrace::Emit("PERF_TEST after=1");
        PerfTrace::Stop();
        std::ifstream input(path);
        std::string line;
        bool before = false, stopped = false, drained = false;
        while (std::getline(input, line))
        {
            if (line.starts_with("PERF_TEST before=1")) before = true;
            if (line.starts_with("PERF_PLAY_STOP reason=flag")) stopped = true;
            if (line == "PERF_END_SESSION written=2 dropped=0") drained = true;
            EXPECT_FALSE(line.starts_with("PERF_TEST after=1"));
        }
        EXPECT_TRUE(before && stopped && drained);
        input.close();
        ASSERT_EQ(std::remove(path.c_str()), 0);
        ASSERT_EQ(std::remove(flag.c_str()), 0);
    }
}

TEST(Tier0, SharedEventStreamDrainsCompleteRecords)
{
    const auto path = "perf_events_" + std::to_string(_getpid()) + ".log";
    ASSERT_FALSE(PerfTrace::Active());
    ASSERT_TRUE(PerfTrace::Start());
    EXPECT_FALSE(PerfTrace::Start());
    std::thread writers[4];
    for (int n = 0; n < 4; ++n)
        writers[n] = std::thread([n] {
            for (int i = 0; i < 300; ++i)
                PerfTrace::Emit("PERF_TEST source=%d index=%d\n", n, i);
        });
    for (auto &writer : writers) writer.join();
    PerfTrace::Emit("PERF_BOUNDARY text=one\r\ntwo\n");
    PerfTrace::Emit("PERF_OVERFLOW %s", std::string(4096, 'x').c_str());
    PerfTrace::Stop();
    PerfTrace::Stop();
    PerfTrace::Emit("PERF_AFTER_STOP");
    EXPECT_FALSE(PerfTrace::Active());
    std::ifstream input(path);
    std::string line;
    std::getline(input, line);
    EXPECT_TRUE(line.starts_with("PERF_SESSION pid="));
    int next[4]{};
    bool end = false, singleLine = false;
    while (std::getline(input, line))
    {
        EXPECT_FALSE(end);
        if (line.starts_with("PERF_END_SESSION"))
        {
            EXPECT_EQ(line, "PERF_END_SESSION written=1201 dropped=1");
            end = true;
            continue;
        }
        EXPECT_NE(line.find(" tid="), std::string::npos);
        EXPECT_NE(line.find(" event_qpc="), std::string::npos);
        if (line.starts_with("PERF_BOUNDARY text=one__two "))
        {
            singleLine = true;
            continue;
        }
        int source = -1, index = -1;
        EXPECT_EQ(sscanf_s(line.c_str(), "PERF_TEST source=%d index=%d", &source, &index), 2);
        if (source >= 0 && source < 4) EXPECT_EQ(next[source]++, index);
    }
    EXPECT_TRUE(end && singleLine);
    for (auto count : next) EXPECT_EQ(count, 300);
    input.close();
    EXPECT_EQ(std::remove(path.c_str()), 0);
}

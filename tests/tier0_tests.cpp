#include <gtest/gtest.h>
#include "tier0/platform.h"
#include "tier0/basetypes.h"
#include "tier0/memalloc.h"
#include "tier0/threadtools.h"
#include "mathlib/mathlib.h"

static_assert(sizeof(void*) == 8);
static_assert(_MSVC_LANG >= 202302L);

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

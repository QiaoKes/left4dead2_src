#include <gtest/gtest.h>
#include "../../src/engine/static_prop_cache.h"

namespace
{
struct Cache
{
    int locks = 0;
    int unlocks = 0;
    int value = 17;
    int *CacheLock(int handle) { ++locks; return handle ? &value : nullptr; }
    void CacheUnlock(int) { ++unlocks; }
};

TEST(StaticPropCache, PinBalancesAValidHandle)
{
    Cache cache;
    {
        StaticPropCache::Pin pin(cache, 1);
        ASSERT_EQ(pin.Get(), &cache.value);
        EXPECT_EQ(cache.locks, 1);
        EXPECT_EQ(cache.unlocks, 0);
    }
    EXPECT_EQ(cache.unlocks, 1);
}

TEST(StaticPropCache, RefreshReleasesOldHandleBeforeReplacement)
{
    Cache cache;
    int *mesh = nullptr;
    int handle = 0;
    StaticPropCache::RefreshBatchEntry(cache, handle, mesh, 1);
    EXPECT_EQ(handle, 1);
    EXPECT_EQ(mesh, &cache.value);
    EXPECT_EQ(cache.locks, 1);
    StaticPropCache::RefreshBatchEntry(cache, handle, mesh, 0);
    EXPECT_EQ(handle, 0);
    EXPECT_EQ(mesh, nullptr);
    EXPECT_EQ(cache.unlocks, 1);
}
}

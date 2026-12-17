#include <gtest/gtest.h>
#include "../../src/engine/ugc_download_checks.h"

TEST(WorkshopDownload, SameSecondCheckAlsoRequiresPublishedSize)
{
    using WorkshopDownload::CurrentFile;
    constexpr uint32_t updated = 1700000000;
    constexpr uint64_t time = (11644473600ULL + updated) * 10000000;
    EXPECT_TRUE(CurrentFile(42, time, 42, updated));
    EXPECT_TRUE(CurrentFile(42, time + 1, 42, updated));
    EXPECT_FALSE(CurrentFile(42, time - 1, 42, updated));
    EXPECT_FALSE(CurrentFile(41, time + 1, 42, updated));
    EXPECT_FALSE(CurrentFile(0, time, 0, 0));
    EXPECT_FALSE(CurrentFile(0x10000002aULL, time, 42, updated));
}

TEST(WorkshopDownload, RejectsShortOrMismatchedSteamResults)
{
    using WorkshopDownload::MatchingSizes;
    EXPECT_TRUE(MatchingSizes(0, 42, 42));
    EXPECT_TRUE(MatchingSizes(42, 42, 42));
    EXPECT_FALSE(MatchingSizes(42, 41, 41));
    EXPECT_FALSE(MatchingSizes(42, 41, 42));
    EXPECT_FALSE(MatchingSizes(0, 0, 0));
}

TEST(WorkshopDownload, ReadsBoundedChunksAndEndsAtExactSize)
{
    using WorkshopDownload::NextRead;
    using WorkshopDownload::ChunkSize;
    EXPECT_EQ(ChunkSize, NextRead(INT32_MAX, 0));
    EXPECT_EQ(ChunkSize, NextRead(ChunkSize, 0));
    EXPECT_EQ(13, NextRead(ChunkSize + 13, ChunkSize));
    EXPECT_EQ(1, NextRead(INT32_MAX, INT32_MAX - 1));
    EXPECT_EQ(0, NextRead(42, 42));
    EXPECT_EQ(0, NextRead(42, -1));
}

TEST(WorkshopDownload, NetworkBackoffIsBoundedAndAllowsOtherTransfers)
{
    using WorkshopDownload::RetryDelay;
    EXPECT_EQ(2u, RetryDelay(0));
    EXPECT_EQ(8u, RetryDelay(1));
    EXPECT_EQ(32u, RetryDelay(2));
    EXPECT_EQ(0u, RetryDelay(3));
    EXPECT_EQ(0u, RetryDelay(UINT32_MAX));
}

TEST(WorkshopDownload, PromotionRequiresMatchingLiveSubscription)
{
    using WorkshopDownload::Action;
    using WorkshopDownload::Decide;
    EXPECT_EQ(Action::Wait, Decide(false, false, false, 0, 42));
    EXPECT_EQ(Action::Wait, Decide(false, true, true, 42, 42));
    EXPECT_EQ(Action::Wait, Decide(true, true, false, 0, 42));
    EXPECT_EQ(Action::Discard, Decide(true, false, true, 42, 42));
    EXPECT_EQ(Action::Discard, Decide(true, true, true, 43, 42));
    EXPECT_EQ(Action::Discard, Decide(true, true, true, 0, 0));
    EXPECT_EQ(Action::Install, Decide(true, true, true, 42, 42));
}

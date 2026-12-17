#include <gtest/gtest.h>
#include "../../src/gameui/l4d360ui/quickjoin_scroll.h"

TEST(QuickJoinScroll, InvalidSettingsKeepTickerMoving)
{
    using namespace QuickJoinScroll;
    EXPECT_EQ(2, Capacity(-100));
    EXPECT_EQ(64, Capacity(INT32_MAX));
    EXPECT_EQ(5, Calculate(180, 0, 0, 4).wrap);
    EXPECT_EQ(1, Calculate(270, -1, -1, 4).offset);
    EXPECT_EQ(7, Calculate(900, 90, 3, 4).wrap);
}

TEST(QuickJoinScroll, ClockWrapAndChangingListCannotProduceNegativeIndices)
{
    using namespace QuickJoinScroll;
    EXPECT_EQ(-1, FriendIndex(2, 0, 0));
    EXPECT_EQ(4, FriendIndex(0, 1, 5));
    for (uint32_t clock : {0u, 0x7fffffffu, 0x80000000u, 0xffffffffu})
    {
        const auto pos = Calculate(clock, 1, 2, INT32_MAX);
        EXPECT_GE(pos.wrap, 64);
        EXPECT_GE(pos.offset, 0);
        EXPECT_LT(pos.offset, 2);
        for (int i = 0; i < 64; ++i)
        {
            EXPECT_GE(FriendIndex(pos.wrap, i, 7), 0);
            EXPECT_LT(FriendIndex(pos.wrap, i, 7), 7);
        }
    }
}

#include <gtest/gtest.h>
#include <array>
#include <bit>
#include "mathlib/mathlib.h"
#include "mathlib/compressed_vector.h"
#include "../../src/bonesetup/bone_blend.h"
#include "../../src/bonesetup/bone_frame_batch.h"

TEST(AnimDecode, SequenceChannelsAreLocalToEachPose)
{
    const int local[] = {3, 2, 0, -1, 1, 4};
    const float weights[] = {0, 1, 0.5f, 1, 0.25f};
    BoneFrame::SequenceChannels<6> map;
    int lookups = 0;
    for (int layer = 0; layer < 4; ++layer)
        map.Prepare(6, local, weights, [&](int i) { ++lookups; return i != 4; });
    ASSERT_EQ(lookups, 6);
    ASSERT_EQ(map.count, 3);
    EXPECT_EQ(map.channels[0].master, 0);
    EXPECT_EQ(map.channels[0].local, 3);
    EXPECT_EQ(map.channels[1].master, 1);
    EXPECT_EQ(map.channels[1].local, 2);
    EXPECT_EQ(map.channels[2].master, 5);
    EXPECT_EQ(map.channels[2].local, 4);

    BoneFrame::SequenceChannels<6> other;
    other.Prepare(6, local, weights, [](int i) { return i == 4; });
    ASSERT_EQ(other.count, 1);
    EXPECT_EQ(other.channels[0].master, 4);
    EXPECT_EQ(other.channels[0].local, 1);
}

TEST(AnimDecode, BatchRequiresFourUnmaskedContiguousRotationOnlyChannels)
{
    unsigned char flags[]{8, 8, 8, 8};
    int master[]{3, 4, 5, 6};
    const auto all = [](int) { return true; };
    ASSERT_TRUE(BoneFrame::FourRotationChannels(flags, master, 4, 7, all));
    EXPECT_FALSE(BoneFrame::FourRotationChannels(flags, master, 3, 7, all));
    EXPECT_FALSE(BoneFrame::FourRotationChannels(flags, master, 4, 6, all));
    for (int i = 0; i < 4; ++i)
    {
        EXPECT_FALSE(BoneFrame::FourRotationChannels(flags, master, 4, 7, [i](int j) { return j != i + 3; }));
        master[i] = -1;
        EXPECT_FALSE(BoneFrame::FourRotationChannels(flags, master, 4, 7, all));
        master[i] = 3 + i;
        for (int f = 0; f < 256; ++f)
        {
            flags[i] = static_cast<unsigned char>(f);
            EXPECT_EQ(BoneFrame::FourRotationChannels(flags, master, 4, 7, all), f == 8);
        }
        flags[i] = 8;
    }
    for (auto &f : flags) f = 2;
    EXPECT_TRUE(BoneFrame::FourRotationChannels(flags, master, 4, 7, all));
    flags[3] = 8;
    EXPECT_FALSE(BoneFrame::FourRotationChannels(flags, master, 4, 7, all));
}

static Quaternion OriginalRotation(const unsigned char *src)
{
    std::array<unsigned char, 6> packed;
    std::memcpy(packed.data(), src, 6);
    return std::bit_cast<Quaternion48>(packed);
}

TEST(AnimDecode, SingleFrameAndConstantRotationRunsAdvanceOnlyTheirOwnStream)
{
    unsigned char data[48];
    for (int i = 0; i < 48; ++i) data[i] = static_cast<unsigned char>((i % 6 == 5 ? 32 : 96) + i);
    for (int mode = 0; mode < 3; ++mode)
    {
        auto *frame = data;
        auto *constant = data + 24;
        const auto *src = mode ? constant : frame;
        Quaternion actual[4];
        BoneFrame::ExtractFour48(mode ? 2 : 8, frame, constant, 24, mode == 2 ? 0.5f : 0.f, actual);
        EXPECT_EQ(frame, data + (mode ? 0 : 24));
        EXPECT_EQ(constant, data + (mode ? 48 : 24));
        for (int lane = 0; lane < 4; ++lane)
        {
            const auto expected = OriginalRotation(src + 6 * lane);
            EXPECT_EQ(0, std::memcmp(&expected, &actual[lane], sizeof(Quaternion)));
        }
    }
}

TEST(AnimDecode, FourRotationsMatchIndividualFrameDecodingBitForBit)
{
    unsigned seed = 0x124f;
    for (int sample = 0; sample < 16384; ++sample)
    {
        unsigned char data[63];
        for (auto &b : data)
        {
            seed = seed * 1664525u + 1013904223u;
            b = static_cast<unsigned char>(seed >> 24);
        }
        auto *first = data + (sample & 15);
        // Keep the sum of squares below 1 so the input is a valid rotation.
        for (int j = 0; j < 48; j += 6)
        {
            first[j + 1] = 96 + (first[j + 1] & 63);
            first[j + 3] = 96 + (first[j + 3] & 63);
            first[j + 5] = 32 + (first[j + 5] & 191);
        }
        const auto *second = first + 24;
        float t = static_cast<float>(seed >> 8) / 16777216.0f;
        if (sample % 5 == 0) t = 0.0f;
        if (sample % 5 == 1) t = 1.0f;
        if (sample % 5 == 2) t = 0.5f;
        if (sample % 5 == 3) second = first;
        Quaternion actual[4];
        BoneFrame::BlendFour48(first, second, t, actual);
        for (int lane = 0; lane < 4; ++lane)
        {
            Quaternion expected;
            BoneFrame::BlendRotation(OriginalRotation(first + 6 * lane),
                                     OriginalRotation(second + 6 * lane), t, expected);
            ASSERT_EQ(0, std::memcmp(&expected, &actual[lane], sizeof(Quaternion))) << sample << "/" << lane;
        }
    }
}

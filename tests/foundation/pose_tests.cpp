#include <gtest/gtest.h>
#include <cmath>
#include <cstring>
#include "../../src/bonesetup/bone_frame_decode.h"

namespace
{
Quaternion Reference48S(const unsigned char *data)
{
    std::uint16_t a, b, c;
    std::memcpy(&a, data, 2);
    std::memcpy(&b, data + 2, 2);
    std::memcpy(&c, data + 4, 2);
    int idx = ((a >> 15) << 1) | (b >> 15);
    float x = ((a & 0x7fff) - 16384) * 0.000043162983f;
    float y = ((b & 0x7fff) - 16384) * 0.000043162983f;
    float z = ((c & 0x7fff) - 16384) * 0.000043162983f;
    float rem = 1.0f - (x * x + y * y + z * z);
    float w = rem > 0.0f ? sqrtf(rem) : 0.0f;
    float out[4];
    out[idx] = x;
    out[(idx+1)&3] = y;
    out[(idx+2)&3] = z;
    out[(idx+3)&3] = c & 0x8000 ? -w : w;
    return Quaternion(out[0], out[1], out[2], out[3]);
}
}

TEST(PoseDecode, SixByteQuaternionMatchesOriginalBits)
{
    unsigned seed = 0x487ad35u;
    for (int sample = 0; sample < 65536; ++sample)
    {
        // Vary all four component rotations, both signs and the address alignment.
        unsigned char buffer[21]{};
        unsigned char *data = buffer + (sample & 15);
        for (int i = 0; i < 3; ++i)
        {
            seed = seed * 1664525u + 1013904223u;
            unsigned value = (seed >> 17);
            if (sample < 8) value = 16384; // identity and axis permutations
            else if (sample < 16) value = 0; // negative remainder, signed zero
            else if (sample < 24) value = 32767;
            std::uint16_t word = static_cast<std::uint16_t>(value | (((sample >> i) & 1) << 15));
            std::memcpy(data + 2*i, &word, sizeof(word));
        }
        Quaternion expected = Reference48S(data);
        Quaternion actual = BoneFrame::UnpackQuaternion48S(data);
        ASSERT_EQ(0, std::memcmp(&actual, &expected, sizeof(expected))) << sample;
    }
}

TEST(PoseDecode, MaskedBonesAdvanceOnlyTheirEncodedChannels)
{
    for (unsigned f = 0; f < 256; ++f)
    {
        int frame = 0, constant = 0;
        if (f & 8) frame += 6;
        else if (f & 128) frame += 6;
        else if (f & 2) constant += 6;
        else if (f & 64) constant += 6;
        if (f & 4) frame += 6;
        else if (f & 1) constant += 6;
        else if (f & 16) frame += 12;
        else if (f & 32) constant += 12;
        EXPECT_EQ(frame, BoneFrame::strides[f].frame) << f;
        EXPECT_EQ(constant, BoneFrame::strides[f].constant) << f;
    }
}

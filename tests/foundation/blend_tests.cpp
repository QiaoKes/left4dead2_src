#include <gtest/gtest.h>
#include <cstring>
#include "mathlib/mathlib.h"
#include "../../src/bonesetup/bone_blend.h"
#include "../../src/bonesetup/bone_frame_decode.h"

namespace
{
TEST(BoneBlend, MatchesMathlibIncludingInPlaceAndHemisphereBoundaries)
{
    MathLib_Init();
    unsigned seed = 0xb047e;
    auto next = [&] {
        seed = seed * 1664525u + 1013904223u;
        return seed;
    };
    auto rotation = [&] {
        unsigned char bytes[6];
        for (auto &b : bytes) b = static_cast<unsigned char>(next() >> 24);
        return BoneFrame::UnpackQuaternion48S(bytes);
    };
    for (int i = 0; i < 65536; ++i)
    {
        Quaternion a = rotation(), b = rotation();
        float t = float(next() >> 8) / 16777216.0f;
        switch (i % 16)
        {
            case 0: t = 0; break;
            case 1: t = 1; break;
            case 2: b.Init(-a.x, -a.y, -a.z, -a.w); break;
            case 3: b.Init(-a.y, a.x, -a.w, a.z); break;
            case 4: a.Init(-0.f, 0, 0, 0); b = a; break;
            case 5: b = a; break;
            case 6: t = 0.5f; break;
        }
        Quaternion expected;
        QuaternionBlend(a, b, t, expected);
        Quaternion actual = a;
        BoneFrame::BlendRotation(actual, b, t, actual);
        ASSERT_EQ(0, std::memcmp(&actual.x, &expected.x, 4*sizeof(float))) << i;
        BoneFrame::BlendRotation(a, b, t, b);
        ASSERT_EQ(0, std::memcmp(&b.x, &expected.x, 4*sizeof(float))) << i;
    }
}
}

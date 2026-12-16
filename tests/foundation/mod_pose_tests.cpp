#include <gtest/gtest.h>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>
#include "mathlib/mathlib.h"
#include "../../src/bonesetup/bone_frame_decode.h"

namespace {
struct LocalBone {
    int parent;
    unsigned flags;
    Vector pos;
    std::array<unsigned short,3> packed;
};
struct Attachment {
    int bone;
    unsigned flags;
    matrix3x4_t local;
};

// Reconstruct independently with the scalar decoder from the pre-SSE2 path.
Quaternion Scalar(const LocalBone &b)
{
    auto [a,c,d] = b.packed;
    int i = ((a >> 15) << 1) | (c >> 15);
    auto decode = [](int x) { return ((x & 32767)-16384)*0.000043162983f; };
    float x = decode(a), y = decode(c), z = decode(d);
    float rem = 1.f - (x*x + y*y + z*z);
    float w = rem > 0.f ? sqrtf(rem) : 0.f;
    float q[4];
    q[i] = x;
    q[(i+1)&3] = y;
    q[(i+2)&3] = z;
    q[(i+3)&3] = (d & 32768) ? -w : w;
    return Quaternion(q[0], q[1], q[2], q[3]);
}

void Point(const Attachment &p, const matrix3x4_t &bone, matrix3x4_t &output)
{
    if (p.flags & 0x10000) {
        Vector v, dest;
        MatrixGetColumn(p.local, 3, v);
        VectorTransform(v, bone, dest);
        SetIdentityMatrix(output);
        PositionMatrix(dest, output);
    } else {
        ConcatTransforms(bone, p.local, output);
    }
}

void Check(const std::vector<LocalBone> &bones, const std::vector<Attachment> &points)
{
    matrix3x4_t root;
    AngleMatrix(QAngle(15,-125,45), Vector(51,-109,7), root);
    std::vector<matrix3x4_t> all(bones.size()), masked(bones.size());
    for (size_t i = 0; i < bones.size(); ++i) {
        const auto &b = bones[i];
        matrix3x4_t local;
        QuaternionMatrix(Scalar(b), b.pos, local);
        ConcatTransforms(b.parent < 0 ? root : all[b.parent], local, all[i]);
    }
    // Test hitboxes, attachments, LOD 0 and 7, merge and all local bones.
    for (unsigned mask : {0x100u, 0x200u, 0x400u, 0x20000u, 0x40000u, ~0u}) {
        std::vector<bool> active(bones.size());
        if (mask & 0x200)
            for (const auto &p : points) active[p.bone] = true;
        for (int i = int(bones.size()) - 1; i >= 0; --i) {
            if (mask == ~0u || (bones[i].flags & mask)) active[i] = true;
            if (active[i] && bones[i].parent >= 0) active[bones[i].parent] = true;
        }
        for (size_t i = 0; i < bones.size(); ++i) {
            if (!active[i]) continue;
            const auto &b = bones[i];
            matrix3x4_t local;
            auto q = BoneFrame::UnpackQuaternion48S(reinterpret_cast<const unsigned char *>(b.packed.data()));
            QuaternionMatrix(q, b.pos, local);
            ConcatTransforms(b.parent < 0 ? root : masked[b.parent], local, masked[i]);
            ASSERT_EQ(0, std::memcmp(all[i].Base(), masked[i].Base(), sizeof(float)*12)) << i << " mask " << mask;
        }
        for (const auto &p : points) {
            if (!active[p.bone]) continue;
            matrix3x4_t expected, actual;
            Point(p, all[p.bone], expected);
            Point(p, masked[p.bone], actual);
            ASSERT_EQ(0, std::memcmp(expected.Base(), actual.Base(), sizeof(float)*12)) << p.bone;
        }
    }
}

TEST(ModPose, CustomChainsAndWorldAlignedAttachments)
{
    MathLib_Init();
    std::vector<LocalBone> bones;
    for (int i=0;i<128;++i) {
        LocalBone b{i%32 ? i-1 : -1, i%4 ? 0u : 0x100u << ((i/4)%11), Vector(1,2,-1), {}};
        b.packed = {static_cast<unsigned short>(16000 | ((i&1)<<15)),
                    static_cast<unsigned short>(17000 | ((i&2)<<14)),
                    static_cast<unsigned short>(18000 | ((i&4)<<13))};
        bones.push_back(b);
    }
    std::vector<Attachment> points(2);
    for (int i=0;i<2;++i) {
        points[i].flags = i ? 0x10000 : 0;
        points[i].bone = 127 - i*32;
        AngleMatrix(QAngle(25,35,-45), Vector(5,2,3), points[i].local);
    }
    Check(bones, points);
}

TEST(ModPose, ExtractedModels)
{
    const char *path = std::getenv("L4D2_POSE_CASES");
    if (!path) GTEST_SKIP() << "Set L4D2_POSE_CASES to scripts/mod-pose.py output";
    MathLib_Init();
    std::ifstream in(path);
    std::string name;
    ASSERT_TRUE(std::getline(in, name));
    ASSERT_EQ(name, "L4D2POSE1");
    int count=0, n=0, a=0;
    for (;;) {
        ASSERT_TRUE(in >> n >> a);
        if (!n && !a) break;
        ASSERT_TRUE(std::getline(in, name));
        SCOPED_TRACE(name);
        ASSERT_TRUE(n > 0 && n <= 128 && a >= 0 && a <= 65535);
        std::vector<LocalBone> bones(n);
        std::vector<Attachment> points(a);
        for (int i=0; i<n; ++i) {
            auto &b = bones[i];
            ASSERT_TRUE(in >> b.parent >> b.flags >> b.pos.x >> b.pos.y >> b.pos.z);
            ASSERT_TRUE(b.parent >= -1 && b.parent < i);
            for (auto &value : b.packed) ASSERT_TRUE(in >> value);
        }
        for (auto &p : points) {
            ASSERT_TRUE(in >> p.bone >> p.flags);
            ASSERT_TRUE(p.bone >= 0 && p.bone < n);
            for (int i=0; i<12; ++i) ASSERT_TRUE(in >> p.local[i/4][i%4]);
        }
        ASSERT_NO_FATAL_FAILURE(Check(bones, points));
        ++count;
    }
    ASSERT_GT(count, 0);
    RecordProperty("models", count);
}
}

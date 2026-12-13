#include <gtest/gtest.h>
#include <memory>
#include <windows.h>
#include "particles/particles.h"

namespace
{
struct ParticleFrameProbe : C4VInterpolatedAttributeIterator
{
    void SetFrames(const FourVectors *current, const FourVectors *previous)
    {
        m_pData = current;
        m_nOldDataOffset = reinterpret_cast<const uint8 *>(previous) - reinterpret_cast<const uint8 *>(current);
    }
    const FourVectors *Previous() const { return PreviousData(); }
};

TEST(ParticleInterpolation, PreservesBothDirectionsAcrossFourGiB)
{
    // Reserve address space only. Commit the two endpoint pages, never the gap.
    constexpr SIZE_T distance = SIZE_T{1} << 32;
    auto release = [](void *p) { VirtualFree(p, 0, MEM_RELEASE); };
    std::unique_ptr<void, decltype(release)> region(
        VirtualAlloc(nullptr, distance + 4096, MEM_RESERVE, PAGE_NOACCESS), release);
    ASSERT_NE(region.get(), nullptr);
    auto *bytes = static_cast<uint8 *>(region.get());
    auto *a = static_cast<FourVectors *>(VirtualAlloc(bytes, 4096, MEM_COMMIT, PAGE_READWRITE));
    auto *b = static_cast<FourVectors *>(VirtualAlloc(bytes + distance, 4096, MEM_COMMIT, PAGE_READWRITE));
    ASSERT_NE(a, nullptr);
    ASSERT_NE(b, nullptr);
    new (a) FourVectors;
    new (b) FourVectors;
    a->DuplicateVector(Vector(2, 4, 6));
    b->DuplicateVector(Vector(10, 12, 14));
    ParticleFrameProbe probe;
    probe.SetFrames(a, b);
    ASSERT_EQ(probe.Previous(), b);
    auto value = probe.Y(ReplicateX4(0.25f));
    EXPECT_FLOAT_EQ(SubFloat(value, 0), 10.f);
    probe.SetFrames(b, a);
    ASSERT_EQ(probe.Previous(), a);
    value = probe.Y(ReplicateX4(0.25f));
    EXPECT_FLOAT_EQ(SubFloat(value, 0), 6.f);
}
}

#include <gtest/gtest.h>
#include <array>
#include <cmath>
#include <cstring>
#include "tier0/platform.h"
#include "mathlib/ssemath.h"
#include "tier1/bitbuf.h"
#include "tier1/datamanager.h"
#include "tier1/keyvalues.h"
#include "tier1/utlbuffer.h"
#include "tier1/utlfixedmemory.h"
#include "tier1/utlhash.h"
#include "tier1/utlstringmap.h"
#include "tier2/resourceprecacher.h"
#include "tier2/riff.h"
#include "vstdlib/coroutine.h"
#include "vstdlib/jobthread.h"

namespace {

TEST(Tier1, FixedMemoryKeepsAddressesAndIndexOrderAcrossGrowth)
{
    CUtlFixedMemory<uint64> pool(3, 3);
    const int first = pool.GetIndex(pool.First());
    ASSERT_NE(first, pool.InvalidIndex());
    pool[first] = 0x12345678abcdef01ULL;
    auto* original = &pool[first];
    for (int i = 0; i < 64; ++i)
        pool.Grow();
    EXPECT_EQ(original, &pool[first]);
    EXPECT_EQ(*original, 0x12345678abcdef01ULL);
    int count = 0;
    for (auto it = pool.First(); pool.IsValidIterator(it); it = pool.Next(it))
    {
        const int index = pool.GetIndex(it);
        EXPECT_EQ(pool.IsIdxAfter(index, pool.First()), count != 0);
        pool[index] = ++count;
    }
    EXPECT_EQ(count, pool.Count());
    EXPECT_EQ(pool[first], 1u);
    pool.Purge();
    EXPECT_FALSE(pool.IsIdxValid(first));
}

TEST(Tier1, HashHandlesAndVectorElementsArePointerSized)
{
    static_assert(sizeof(UtlHashFixedHandle_t) == sizeof(void*));
    CUtlHashFixed<uint64, 8> table;
    CUtlVectorUltraConservative<UtlHashFixedHandle_t> handles;
    for (unsigned i = 0; i < 80; ++i)
        handles.AddToTail(table.Insert(i, (uint64(1) << 40) + i));
    for (int i = 0; i < handles.Count(); ++i)
    {
        ASSERT_EQ(table.Find(i), handles[i]);
        EXPECT_EQ(table[handles[i]], (uint64(1) << 40) + i);
        table.Remove(handles[i]);
    }
    EXPECT_EQ(table.Count(), 0);
}

struct TestResource
{
    int value;
    static unsigned EstimatedSize(int) { return sizeof(TestResource); }
    static TestResource* CreateResource(int n) { return new TestResource{n}; }
    unsigned Size() const { return sizeof(TestResource); }
    TestResource* GetData() { return this; }
    void DestroyResource() { delete this; }
};

TEST(Tier1, ResourceHandlesRejectStaleAndNoncanonicalTokens)
{
    CDataManager<TestResource, int> manager;
    const auto handle = manager.CreateResource(42);
    ASSERT_NE(manager.GetResource_NoLock(handle), nullptr);
    EXPECT_EQ(manager.GetResource_NoLock(handle)->value, 42);
    const auto forged = reinterpret_cast<memhandle_t>(reinterpret_cast<uintp>(handle) | (uintp(1) << 32));
    EXPECT_EQ(manager.GetResource_NoLock(forged), nullptr);
    manager.DestroyResource(handle);
    const auto next = manager.CreateResource(17);
    EXPECT_NE(next, handle);
    EXPECT_EQ(manager.GetResource_NoLock(handle), nullptr);
}

TEST(Tier1, FilenameHandlesPackTwoSymbolsWithoutReadingPastThem)
{
    CUtlFilenameSymbolTable files;
    const auto first = files.FindOrAddFileName("Materials/Props/Brick.vmt");
    const auto other = files.FindOrAddFileName("materials/props/wood.vmt");
    ASSERT_NE(first, nullptr);
    EXPECT_EQ(reinterpret_cast<uintp>(first) >> 32, 0u);
    EXPECT_EQ(first, files.FindFileName("materials/props/brick.vmt"));
    EXPECT_NE(first, other);
    EXPECT_EQ(files.PathIndex(first), files.PathIndex(other));
    char path[128];
    ASSERT_TRUE(files.String(first, path, sizeof(path)));
    EXPECT_EQ(first, files.FindFileName(path));
    EXPECT_FALSE(files.String(nullptr, path, sizeof(path)));
    CUtlStringMap<int> strings;
    EXPECT_FALSE(strings.Defined("brick"));
    strings["Brick"] = 5;
    EXPECT_TRUE(strings.Defined("brick"));
}

TEST(Tier1, BothWritersPreserveSourceCoordinateBitLayout)
{
    // -12.5 has both presence flags, a sign bit, 14 bits for 11 and 5 for 16.
    // The following byte and 2-bit suffix bring the payload to exactly 32 bits.
    uint32 legacy = 0, packed = 0;
    bf_write a(&legacy, sizeof(legacy));
    CBitWrite b(&packed, sizeof(packed));
    auto write = [](auto& writer) {
        writer.WriteBitCoord(-12.5f);
        writer.WriteByte(0xa5);
        writer.WriteUBitLong(3, 2);
        EXPECT_EQ(writer.GetNumBitsWritten(), 32);
        EXPECT_FALSE(writer.IsOverflowed());
    };
    write(a);
    write(b);
    b.TempFlush();
    EXPECT_EQ(legacy, 0xe960005fu);
    EXPECT_EQ(packed, legacy);
    bf_read reader(&packed, sizeof(packed));
    EXPECT_FLOAT_EQ(reader.ReadBitCoord(), -12.5f);
    EXPECT_EQ(reader.ReadByte(), 0xa5);
    EXPECT_EQ(reader.ReadUBitLong(2), 3u);
}

TEST(Tier1, KeyValuesPreserveLegacyBinaryWidths)
{
    KeyValues::AutoDelete source("addon");
    source->SetUint64("id", 0x12345678abcdef01ULL);
    source->SetPtr("token", reinterpret_cast<void*>(uintp(0x80000001u)));
    CUtlBuffer bytes;
    ASSERT_TRUE(source->WriteAsBinary(bytes));
    KeyValues::AutoDelete copy("copy");
    ASSERT_TRUE(copy->ReadAsBinary(bytes));
    EXPECT_EQ(copy->GetUint64("id"), 0x12345678abcdef01ULL);
    EXPECT_EQ(copy->GetPtr("token"), source->GetPtr("token"));
    source->SetPtr("token", reinterpret_cast<void*>(uintp(1) << 32));
    CUtlBuffer invalid;
    EXPECT_FALSE(source->WriteAsBinary(invalid));
}

TEST(Mathlib, TrigonometryAndSseTruncationMatchScalarValues)
{
    MathLib_Init();
    ASSERT_TRUE(MathLib_SSE2Enabled());
    float sine, cosine;
    FastSinCos(1.25f, &sine, &cosine);
    EXPECT_NEAR(sine, std::sin(1.25f), 1e-6f);
    EXPECT_NEAR(cosine, std::cos(1.25f), 1e-6f);
    EXPECT_NEAR(FastCos(1.25f), cosine, 1e-6f);
    intx4 result;
    ConvertStoreAsIntsSIMD(&result, _mm_setr_ps(1.9f, -2.9f, 0.5f, 65537.25f));
    EXPECT_EQ(result[0], 1);
    EXPECT_EQ(result[1], -2);
    EXPECT_EQ(result[2], 0);
    EXPECT_EQ(result[3], 65537);
}

TEST(Vstdlib, SuspendedFibersPreserveLocalsAndCanBeRecreated)
{
    for (int iteration = 0; iteration < 2; ++iteration)
    {
        int value = 0;
        const auto h = Coroutine_Create([](void* param) {
            auto& output = *static_cast<int*>(param);
            const int saved = ++output;
            Coroutine_YieldToMain();
            output += saved;
        }, &value);
        ASSERT_TRUE(Coroutine_Continue(h));
        EXPECT_EQ(value, 1);
        EXPECT_FALSE(Coroutine_IsActive());
        value = 41;
        EXPECT_FALSE(Coroutine_Continue(h));
        EXPECT_EQ(value, 42);
        Coroutine_ReleaseThreadMemory();
    }
}

TEST(Vstdlib, NestedFibersReturnToTheirCaller)
{
    int stage = 0;
    const auto outer = Coroutine_Create([](void* param) {
        const auto parent = Coroutine_GetCurrentlyActive();
        const auto child = Coroutine_Create([](void* param) {
            auto& value = *static_cast<int*>(param);
            value = 1;
            Coroutine_YieldToMain();
            value = 3;
        }, param);
        EXPECT_TRUE(Coroutine_Continue(child));
        EXPECT_EQ(Coroutine_GetCurrentlyActive(), parent);
        EXPECT_EQ(*static_cast<int*>(param), 1);
        *static_cast<int*>(param) = 2;
        Coroutine_YieldToMain();
        EXPECT_FALSE(Coroutine_Continue(child));
        EXPECT_EQ(Coroutine_GetCurrentlyActive(), parent);
    }, &stage);
    ASSERT_TRUE(Coroutine_Continue(outer));
    EXPECT_EQ(stage, 2);
    EXPECT_FALSE(Coroutine_Continue(outer));
    EXPECT_EQ(stage, 3);
    Coroutine_ReleaseThreadMemory();
}

TEST(Vstdlib, ParallelJobsVisitEachItemOnce)
{
    std::array<int, 1024> items{};
    auto* pool = CreateThreadPool();
    ASSERT_NE(pool, nullptr);
    ASSERT_TRUE(pool->Start(ThreadPoolStartParams_t(false, 2, nullptr, TRS_FALSE)));
    ParallelProcess("foundation", pool, items.data(), static_cast<unsigned>(items.size()),
                    +[](int& item) { ++item; });
    EXPECT_TRUE(pool->Stop());
    DestroyThreadPool(pool);
    for (const int value : items)
        ASSERT_EQ(value, 1);
}

TEST(Tier2, RiffReadsHighHandlesAnd32BitWaveChunks)
{
    static constexpr RiffFileHandle_t handle = 0x1234567800000001ULL;
    struct Wave : IFileReadBinary
    {
        uint32 words[6] = {RIFF_ID, 16, RIFF_WAVE, WAVE_DATA, 4, 0x12345678};
        int offset = 0;
        bool closed = false;
        RiffFileHandle_t open(const char*) override { return handle; }
        int read(void* output, int length, RiffFileHandle_t file) override
        {
            EXPECT_EQ(file, handle);
            if (offset < 0 || length < 0 || offset + length > sizeof(words))
                return 0;
            std::memcpy(output, reinterpret_cast<const char*>(words) + offset, length);
            offset += length;
            return length;
        }
        void seek(RiffFileHandle_t file, int pos) override { EXPECT_EQ(file, handle); offset = pos; }
        unsigned tell(RiffFileHandle_t file) override { EXPECT_EQ(file, handle); return offset; }
        unsigned size(RiffFileHandle_t file) override { EXPECT_EQ(file, handle); return sizeof(words); }
        void close(RiffFileHandle_t file) override { EXPECT_EQ(file, handle); closed = true; }
    } wave;
    {
        InFileRIFF input("test.wav", wave);
        ASSERT_TRUE(input.IsValid());
        EXPECT_EQ(input.RIFFName(), RIFF_WAVE);
        IterateRIFF chunk(input, input.RIFFSize());
        ASSERT_TRUE(chunk.ChunkAvailable());
        EXPECT_EQ(chunk.ChunkName(), WAVE_DATA);
        EXPECT_EQ(chunk.ChunkReadInt(), 0x12345678);
    }
    EXPECT_TRUE(wave.closed);
}

TEST(Tier2, LegacyParticleMaterialsKeepTheFullPointer)
{
    struct Handler : IPrecacheHandler
    {
        void CacheResource(PrecacheResourceType_t, const char*, bool, ResourceList_t, int* index) override
        {
            *index = 73;
        }
        CParticleSubTexture* CacheParticleMaterial(const char*, bool cache) override
        {
            return cache ? reinterpret_cast<CParticleSubTexture*>(0x1abcdef01ULL) : nullptr;
        }
    } handler;
    CParticleSubTexture* material = nullptr;
    CacheResourceIndex(&handler, PARTICLE_MATERIAL, "effects/smoke", true, nullptr, material);
    EXPECT_EQ(reinterpret_cast<uintp>(material), 0x1abcdef01ULL);
    CacheResourceIndex(&handler, PARTICLE_MATERIAL, "effects/smoke", false, nullptr, material);
    EXPECT_EQ(material, nullptr);
    int index = 0;
    CacheResourceIndex(&handler, MODEL, "model", true, nullptr, index);
    EXPECT_EQ(index, 73);
}

} // namespace

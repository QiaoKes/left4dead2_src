#include <gtest/gtest.h>
#include <array>
#include <atomic>
#include <thread>
#include <vector>
#include <cmath>
#include <cstring>
#include "tier0/platform.h"
#include "mathlib/ssemath.h"
#include "../../src/game/server/terror/zombiebot/crowdcontacts.h"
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
#include "tier0/tslist.h"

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

TEST(Vstdlib, QueueReusesDummyAcrossEmptyTransitions)
{
    CTSQueue<int> queue;
    int value = 0;
    for (int pass = 0; pass < 1024; ++pass) {
        for (int i = 0; i < 8; ++i) queue.PushItem(i);
        for (int i = 0; i < 8; ++i) {
            ASSERT_TRUE(queue.PopItem(&value));
            ASSERT_EQ(value, i);
        }
        ASSERT_FALSE(queue.PopItem(&value));
        ASSERT_TRUE(queue.Validate());
    }
}

TEST(Vstdlib, ConcurrentQueueRecyclesEveryPointerExactlyOnce)
{
    constexpr int producers = 4, count = 8192;
    CTSQueue<std::atomic<int>*> queue;
    std::vector<std::atomic<int>> visits(producers * count);
    std::atomic<int> pending{producers};
    std::atomic<bool> start{false};
    std::vector<std::thread> workers;
    for (int p = 0; p < producers; ++p) {
        workers.emplace_back([&, p] {
            while (!start.load()) std::this_thread::yield();
            for (int i = 0; i < count; ++i) queue.PushItem(&visits[p * count + i]);
            --pending;
        });
        workers.emplace_back([&] {
            while (!start.load()) std::this_thread::yield();
            for (;;) {
                const bool done = pending.load() == 0;
                std::atomic<int>* item = nullptr;
                if (queue.PopItem(&item)) ++*item;
                else if (done) break;
                else std::this_thread::yield();
            }
        });
    }
    start = true;
    for (auto& thread : workers) thread.join();
    ASSERT_EQ(queue.Count(), 0);
    ASSERT_TRUE(queue.Validate());
    for (auto& n : visits) ASSERT_EQ(n.load(), 1);
}

TEST(Vstdlib, ConcurrentQueueCallWakesWorkersAfterEachDrain)
{
    constexpr int producers = 4, perProducer = 64, rounds = 8;
    constexpr int batch = producers * perProducer;
    std::array<std::atomic<int>, batch * rounds> visits{};
    auto* pool = CreateThreadPool();
    ASSERT_NE(pool, nullptr);
    ThreadPoolStartParams_t params(false, 3, nullptr, TRS_FALSE);
    params.bExecOnThreadPoolThreadsOnly = true;
    if (!pool->Start(params)) {
        DestroyThreadPool(pool);
        FAIL() << "Unable to start the worker pool";
    }

    for (int round = 0; round < rounds; ++round) {
        std::array<CJob*, batch> jobs{};
        std::atomic<bool> start{false};
        std::vector<std::thread> submitters;
        for (int p = 0; p < producers; ++p) {
            submitters.emplace_back([&, p] {
                while (!start.load()) std::this_thread::yield();
                for (int j = p; j < batch; j += producers) {
                    jobs[j] = pool->QueueCall(+[](std::atomic<int>* slot) { ++*slot; },
                                              &visits[round * batch + j]);
                }
            });
        }
        start = true;
        for (auto& submitter : submitters) submitter.join();

        // Wait on the real job events. YieldWait can service work on the caller
        // and currently ignores its timeout, masking a lost worker wakeup.
        bool drained = true;
        for (auto* job : jobs) {
            if (drained)
                drained = job && job->AccessEvent()->Wait(5000) &&
                          job->Executed() && job->GetServiceThread() >= 0;
            if (job) job->Release();
        }
        EXPECT_TRUE(drained) << "round " << round;
        if (!drained) break;
    }
    EXPECT_TRUE(pool->Stop());
    DestroyThreadPool(pool);
    for (const auto& count : visits)
        ASSERT_EQ(count.load(), 1);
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

TEST(CrowdContacts, MatchesSequentialContactsAndPosition)
{
    MathLib_Init();
    struct Actor {
        Vector origin;
        const Vector &GetAbsOrigin() { return origin; }
    };
    struct List {
        std::array<Actor *, 64> actors{};
        int count;
        int Count() const { return count; }
        Actor *operator[](int i) const { return actors[i]; }
    };

    unsigned seed = 42;
    auto coord = [&]() {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<float>(seed >> 16) / 512.0f - 64.0f;
    };
    for (int sample = 0; sample < 4096; ++sample) {
        std::array<Actor, 64> bots;
        List list;
        list.count = sample % 65;
        const float width = 16.0f + (sample % 17);
        for (int i = 0; i < list.count; ++i) {
            bots[i].origin.Init(coord(), coord(), coord());
            list.actors[i] = &bots[i];
        }
        bots[0].origin.Init(width, 0, 0);
        bots[1].origin.Init(std::nextafter(width, 100.f), 0, 0);
        bots[2].origin.Init(std::nextafter(width, 0.f), 0, 0);
        bots[3].origin.Init(0, 0, 1000);
        list.actors[4] = nullptr;
        list.actors[5] = &bots[3];
        std::array<int, 64> expected{}, actual{};
        auto run = [&](bool optimized, auto &events) {
            List live = list;
            Actor me{Vector(0, 0, 0)};
            Vector pos(1, 2, 3), avoid(0, 0, 0);
            int n = 0;
            auto touch = [&](Actor *other) {
                events[n++] = int(other - bots.data()) + 1;
                if (sample % 2) {
                    me.origin.x += 12;
                    live.actors[5] = nullptr;
                }
            };
            if (optimized) {
                return ResolveCrowdContacts(pos, width, live, me, touch);
            }
            float total = 0;
            for (int i = 0; i < live.Count(); ++i) {
                if (!live[i]) continue;
                Vector delta = live[i]->GetAbsOrigin() - me.GetAbsOrigin();
                delta.z = 0;
                const float range = delta.NormalizeInPlace();
                if (range < width) {
                    touch(live[i]);
                    float penetration = width - range;
                    float weight = 1.0f + (2.0f * penetration / width);
                    avoid += -weight * delta;
                    total += weight;
                }
            }
            if (total > 0) pos += 3.0f * (avoid / total);
            return pos;
        };
        Vector before = run(false, expected);
        Vector after = run(true, actual);
        ASSERT_EQ(expected, actual) << sample;
        ASSERT_EQ(0, std::memcmp(&before.x, &after.x, 3 * sizeof(float))) << sample;
    }
}

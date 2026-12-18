#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "datacache/idatacache.h"
#include "filesystem.h"
#include "resource_failure.h"
#include "materialsystem/shader_vcs_version.h"
#include "studio.h"
#include "../../src/datacache/vvd_validation.h"
#include "tier0/icommandline.h"
#include "vpklib/packedstore.h"

namespace fs = std::filesystem;

static_assert(sizeof(studiohdr_t) == 408);
static_assert(offsetof(studiohdr_t, szanimblocknameindex) == 348);
static_assert(offsetof(studiohdr_t, numanimblocks) == 352);
static_assert(offsetof(studiohdr_t, animblockindex) == 356);
static_assert(offsetof(studiohdr_t, studiohdr2index) == 400);
static_assert(sizeof(studiohdr2_t) == 256);
static_assert(sizeof(mstudiotexture_t) == 64);
static_assert(sizeof(mstudiomodel_t) == 148);
static_assert(sizeof(mstudiomesh_t) == 116);

TEST(StudioLayout, RuntimePointersDoNotOverwriteDiskOffsets)
{
    struct Model {
        studiohdr_t header;
        studiohdr2_t extra;
        mstudioanimblock_t blocks[2];
    } model{};
    model.header.studiohdr2index = offsetof(Model, extra);
    model.header.animblockindex = offsetof(Model, blocks);
    model.header.numanimblocks = 2;
    model.blocks[1].datastart = 1024;
    model.blocks[1].dataend = 2048;
    const auto pointer = reinterpret_cast<void*>(0x123456789abcULL);
    model.header.SetVirtualModel(pointer);
    model.header.SetAnimBlockModel(pointer);
    model.header.SetVertexBase(pointer);
    model.header.SetIndexBase(pointer);
    EXPECT_EQ(model.header.VirtualModel(), pointer);
    EXPECT_EQ(model.header.AnimBlockModel(), pointer);
    EXPECT_EQ(model.header.VertexBase(), pointer);
    EXPECT_EQ(model.header.IndexBase(), pointer);
    ASSERT_EQ(model.header.numanimblocks, 2);
    EXPECT_EQ(model.header.pAnimBlock(1)->datastart, 1024);
    EXPECT_EQ(model.header.pAnimBlock(1)->dataend, 2048);
}

namespace {
void* NoOtherSystems(const char*, int* result)
{
    if (result) *result = IFACE_FAILED;
    return nullptr;
}

template<typename T>
class AppSystemTest : public testing::Test
{
protected:
    T* system = nullptr;
    HMODULE module = nullptr;
    bool connected = false;
    bool initialized = false;

    void Load(const wchar_t* name, const char* version, const char* command = "resource_tests")
    {
        CommandLine()->CreateCmdLine(command);
        module = LoadLibraryW(name);
        ASSERT_NE(module, nullptr) << GetLastError();
        auto factory = reinterpret_cast<CreateInterfaceFn>(GetProcAddress(module, "CreateInterface"));
        ASSERT_NE(factory, nullptr);
        system = static_cast<T*>(factory(version, nullptr));
        ASSERT_NE(system, nullptr);
        connected = system->Connect(NoOtherSystems);
        ASSERT_TRUE(connected);
        initialized = system->Init() == INIT_OK;
        ASSERT_TRUE(initialized);
    }

    void TearDown() override
    {
        if (initialized) system->Shutdown();
        if (connected) system->Disconnect();
        if (module) FreeLibrary(module);
    }
};

class GameFiles : public AppSystemTest<IFileSystem>
{
protected:
    virtual bool TraceOpens() const { return false; }
    fs::path temporary;
    std::vector<std::string> mounts;
    std::string searchPath;

    void SetUp() override
    {
        auto temp = fs::temp_directory_path() /
            ("source-vpk-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount64()));
        ASSERT_TRUE(fs::create_directory(temp));
        temporary = temp;
        std::string command = "resource_tests";
        if (TraceOpens()) command += " -traceresources \"" + (temporary / "opens.tsv").string() + "\"";
        ASSERT_NO_FATAL_FAILURE(Load(L"filesystem_stdio.dll", FILESYSTEM_INTERFACE_VERSION, command.c_str()));
        g_pFullFileSystem = system;
    }

    void TearDown() override
    {
        for (const auto& path : mounts) system->RemoveVPKFile(path.c_str());
        if (!searchPath.empty()) system->RemoveSearchPath(searchPath.c_str(), "GAME");
        g_pFullFileSystem = nullptr;
        AppSystemTest::TearDown();
        if (!temporary.empty()) {
            for (const auto* name : {"base_dir.vpk", "addon_dir.vpk", "opens.tsv"}) fs::remove(temporary / name);
            EXPECT_TRUE(fs::remove(temporary));
        }
    }

    void Mount(const fs::path& path, SearchPathAdd_t order = PATH_ADD_TO_TAIL)
    {
        mounts.push_back(path.string());
        system->AddVPKFile(mounts.back().c_str(), order);
    }

    void MakePack(const char* name, std::string payload, const char* file = "scripts/override.txt")
    {
        const auto path = (temporary / name).string();
        CPackedStore store(path.c_str(), system);
        ASSERT_EQ(store.AddFile(file, 1, 4, payload.data(),
                                static_cast<uint32>(payload.size()), false), EPADD_NEWFILE);
        if (std::string(file) == "scripts/vscripts/mapspawn_addon.nut") {
            for (auto other : {"scripts/vscripts/aaa.nut", "scripts/vscripts/mapspawn_addon_extra.nut"}) {
                ASSERT_EQ(store.AddFile(other, 1, 4, payload.data(),
                                        static_cast<uint32>(payload.size()), false), EPADD_NEWFILE);
            }
        }
        store.Write();
    }

    std::string Read(const char* name, int size, int offset = 0)
    {
        auto file = system->Open(name, "rb", "GAME");
        if (!file) return {};
        if (offset) system->Seek(file, offset, FILESYSTEM_SEEK_HEAD);
        std::string result(size, '\0');
        const int count = system->Read(result.data(), size, file);
        system->Close(file);
        if (count < 0) return {};
        result.resize(count);
        return result;
    }
};

class TracedGameFiles : public GameFiles
{
    bool TraceOpens() const override { return true; }
};

TEST_F(TracedGameFiles, ReportsWinningStoreAndMissWithoutChangingSearch)
{
    ASSERT_NO_FATAL_FAILURE(MakePack("base", "base content"));
    ASSERT_NO_FATAL_FAILURE(MakePack("addon", "addon content"));
    Mount(temporary / "base");
    Mount(temporary / "addon", PATH_ADD_TO_HEAD);
    EXPECT_EQ(Read("scripts/override.txt", 64), "addon content");
    EXPECT_EQ(system->Open("scripts/not_here.txt", "rb", "GAME"), FILESYSTEM_INVALID_HANDLE);
    for (const auto& path : mounts) system->RemoveVPKFile(path.c_str());
    mounts.clear();
    system->Shutdown();
    initialized = false;
    std::ifstream file(temporary / "opens.tsv");
    std::string text((std::istreambuf_iterator<char>(file)), {});
    std::replace(text.begin(), text.end(), '\\', '/');
    EXPECT_NE(text.find("\topened\tGAME\tscripts/override.txt\t"), std::string::npos) << text;
    EXPECT_NE(text.find("addon_dir.vpk/scripts/override.txt"), std::string::npos) << text;
    EXPECT_NE(text.find("\tmiss\tGAME\tscripts/not_here.txt\t\n"), std::string::npos);
    EXPECT_TRUE(text.ends_with("# end\n"));
}

TEST_F(GameFiles, FinishWritesDrainsPendingAppendsAcrossBatches)
{
    const auto path = temporary / "pending.bin";
    const std::string file = path.string();
    static constexpr char payload[] = "abcd";
    for (int batch = 1; batch <= 4; ++batch) {
        // Release each job on completion. Workers can retire previous writes
        // while the calling thread is still submitting new ones.
        for (int i = 0; i < 16; ++i) {
            EXPECT_EQ(system->AsyncWrite(file.c_str(), payload, 4, false, true), FSASYNC_OK);
        }
        system->AsyncFinishAllWrites();
        std::error_code ec;
        EXPECT_EQ(fs::file_size(path, ec), 64u * batch);
        EXPECT_FALSE(ec) << ec.message();
    }
    system->AsyncFinishAll();
    EXPECT_TRUE(fs::remove(path));
}

TEST_F(GameFiles, FailureReportsWinningModWithoutChangingPriority)
{
    constexpr auto name = "materials/example.vmt";
    ASSERT_NO_FATAL_FAILURE(MakePack("base", "base content", name));
    ASSERT_NO_FATAL_FAILURE(MakePack("addon", "addon content", name));
    Mount(temporary / "base");
    Mount(temporary / "addon", PATH_ADD_TO_HEAD);
    ResourceFailure::Recent recent;
    char message[2048];
    auto probe = [&]() {
        EXPECT_TRUE(ResourceFailure::Describe(system, name, "GAME", nullptr,
            "bad patch", "reject material", message, sizeof(message)));
        std::string line(message);
        std::replace(line.begin(), line.end(), '\\', '/');
        return line;
    };
    const auto first = probe();
    EXPECT_NE(first.find("addon_dir.vpk/materials/example.vmt"), std::string::npos) << first;
    EXPECT_NE(first.find("reason=\"bad patch\" fallback=\"reject material\""), std::string::npos);
    EXPECT_TRUE(recent.First(message));
    EXPECT_EQ(probe(), first);
    EXPECT_FALSE(recent.First(message));
    EXPECT_EQ(Read(name, 64), "addon content");
    system->MoveOrAddVPKFile(mounts[0].c_str(), PATH_ADD_TO_HEAD);
    EXPECT_NE(probe().find("base_dir.vpk/materials/example.vmt"), std::string::npos);
    EXPECT_TRUE(recent.First(message));
    EXPECT_EQ(Read(name, 64), "base content");
}

TEST(ResourceFailure, PreservesAlreadyResolvedSourceAndDistinguishesMissingFiles)
{
    char message[2048];
    EXPECT_TRUE(ResourceFailure::Describe(nullptr, "a.vtf", "GAME", "addon.vpk/a.vtf",
        "bad header", "checkerboard", message, sizeof(message)));
    EXPECT_NE(std::string(message).find("source=\"addon.vpk/a.vtf\""), std::string::npos);
    EXPECT_FALSE(ResourceFailure::Describe(nullptr, "a.vvd", "GAME", nullptr,
        "not found", "skip model vertices", message, sizeof(message)));
    EXPECT_NE(std::string(message).find("source=\"<missing>\""), std::string::npos);
}

TEST_F(GameFiles, VpkPrioritySeekAndUnmount)
{
    ASSERT_NO_FATAL_FAILURE(MakePack("base", "base content"));
    ASSERT_NO_FATAL_FAILURE(MakePack("addon", "addon content"));
    Mount(temporary / "base");
    Mount(temporary / "addon");
    EXPECT_EQ(Read("scripts/override.txt", 64), "base content");
    system->MoveOrAddVPKFile(mounts[1].c_str(), PATH_ADD_TO_HEAD);
    EXPECT_EQ(Read("scripts/override.txt", 64), "addon content");
    EXPECT_EQ(Read("scripts/override.txt", 6, 2), "don co");
    system->RemoveVPKFile(mounts[1].c_str());
    EXPECT_EQ(Read("scripts/override.txt", 64), "base content");
    system->RemoveVPKFile(mounts[0].c_str());
    EXPECT_FALSE(system->FileExists("scripts/override.txt", "GAME"));
}

TEST_F(GameFiles, RelativeVpkLookupFallsThroughAndTracksMountChanges)
{
    const auto first = (temporary / "empty").string();
    const auto last = (temporary / "loose").string();
    fs::create_directory(first);
    fs::create_directories(fs::path(last) / "scripts");
    std::ofstream(fs::path(last) / "scripts/override.txt") << "loose";
    system->AddSearchPath(first.c_str(), "GAME");
    system->AddSearchPath(last.c_str(), "GAME");
    ASSERT_NO_FATAL_FAILURE(MakePack("base", "unrelated", "scripts/other.txt"));
    ASSERT_NO_FATAL_FAILURE(MakePack("addon", "packed"));
    Mount(temporary / "base");
    const auto check = [&](const char* expected) {
        constexpr auto name = "SCRIPTS\\Override.TxT";
        EXPECT_TRUE(system->FileExists(name, "GAME"));
        EXPECT_EQ(system->Size(name, "GAME"), std::strlen(expected));
        EXPECT_EQ(Read(name, 64), expected);
        EXPECT_FALSE(system->FileExists("scripts/missing.txt", "GAME"));
        EXPECT_TRUE(Read("scripts/missing.txt", 64).empty());
    };
    check("loose");
    Mount(temporary / "addon");
    check("packed");
    EXPECT_EQ(Read((fs::path(last) / "scripts/override.txt").string().c_str(), 64), "loose");
    system->RemoveVPKFile(mounts.back().c_str());
    mounts.pop_back();
    check("loose");
    system->RemoveSearchPath(first.c_str(), "GAME");
    system->RemoveSearchPath(last.c_str(), "GAME");
    fs::remove(fs::path(last) / "scripts/override.txt");
    fs::remove(fs::path(last) / "scripts");
    fs::remove(last);
    fs::remove(first);
}

TEST_F(GameFiles, MapSpawnAddonsReadEachMountedCopyInOrder)
{
    constexpr auto script = "scripts/vscripts/mapspawn_addon.nut";
    ASSERT_NO_FATAL_FAILURE(MakePack("base", "printl(1)", script));
    ASSERT_NO_FATAL_FAILURE(MakePack("addon", "printl(2)", script));
    Mount(temporary / "base");
    Mount(temporary / "addon", PATH_ADD_TO_HEAD);
    CUtlVector<CUtlString> paths;
    system->FindFileAbsoluteList(paths, script, "GAME");
    ASSERT_EQ(paths.Count(), 2);
    EXPECT_EQ(Read(paths[0].Get(), 64), "printl(2)");
    EXPECT_EQ(Read(paths[1].Get(), 64), "printl(1)");
    EXPECT_EQ(Read(script, 64), "printl(2)");
}

TEST_F(GameFiles, InstalledHotelMapAndPackedModel)
{
    const char* content = std::getenv("L4D2_CONTENT");
    if (!content || !*content) GTEST_SKIP() << "Set L4D2_CONTENT to the original left4dead2 content folder";
    searchPath = content;
    system->AddSearchPath(content, "GAME");
    EXPECT_EQ(Read("maps/c1m1_hotel.bsp", 4), "VBSP");
    Mount(fs::path(content) / "pak01");
    EXPECT_EQ(Read("models/props_foliage/mall_big_plant01_dirt.mdl", 4), "IDST");
    EXPECT_EQ(Read("materials/cs_italy/ironmetal01.vtf", 4), std::string("VTF\0", 4));
}

TEST_F(GameFiles, InstalledDx9ShaderHeaders)
{
    const char* content = std::getenv("L4D2_CONTENT");
    if (!content || !*content) GTEST_SKIP() << "Set L4D2_CONTENT to check the installed DX9 shader cache";
    searchPath = (fs::path(content) / ".." / "hl2").lexically_normal().string();
    system->AddSearchPath(searchPath.c_str(), "GAME");
    for (const auto* file : {"shaders/fxc/infected_ps30.vcs", "shaders/fxc/lightmappedgeneric_vs30.vcs",
                             "shaders/fxc/engine_post_ps20b.vcs"}) {
        SCOPED_TRACE(file);
        ShaderHeader_t header{};
        const auto bytes = Read(file, sizeof(header));
        ASSERT_EQ(bytes.size(), sizeof(header));
        std::memcpy(&header, bytes.data(), sizeof(header));
        EXPECT_GE(header.m_nVersion, 4);
        EXPECT_LE(header.m_nVersion, SHADER_VCS_VERSION_NUMBER);
        EXPECT_GT(header.m_nDynamicCombos, 0);
        EXPECT_GE(header.m_nTotalCombos, header.m_nDynamicCombos);
    }
}

class DataCache : public AppSystemTest<IDataCache>, public CDefaultDataCacheClient
{
protected:
    IDataCacheSection* section = nullptr;
    std::vector<DataCacheClientID_t> discarded;
    std::array<int, 2> values{42, 57};

    bool HandleCacheNotification(const DataCacheNotification_t& notice) override
    {
        discarded.push_back(notice.clientId);
        return true;
    }

    void SetUp() override
    {
        ASSERT_NO_FATAL_FAILURE(Load(L"datacache.dll", DATACACHE_INTERFACE_VERSION));
        section = system->AddSection(this, "FullWidth", DataCacheLimits_t(), true);
        ASSERT_NE(section, nullptr);
    }

    void TearDown() override
    {
        if (section) {
            if (section->IsFrameLocking()) section->EndFrameLocking();
            system->RemoveSection(section);
        }
        AppSystemTest::TearDown();
    }
};

TEST_F(DataCache, DistinctHighWordsAndFrameLocks)
{
    const DataCacheClientID_t ids[] = {0x100000001ULL, 0x200000001ULL};
    DataCacheHandle_t handles[2]{};
    for (int i = 0; i < 2; ++i) {
        ASSERT_TRUE(section->Add(ids[i], &values[i], sizeof(int), &handles[i]));
        ASSERT_NE(handles[i], DC_INVALID_HANDLE);
    }
    ASSERT_NE(handles[0], handles[1]);
    EXPECT_EQ(section->Find(ids[0]), handles[0]);
    EXPECT_EQ(section->Find(ids[1]), handles[1]);
    ASSERT_EQ(section->BeginFrameLocking(), 1);
    EXPECT_EQ(section->FrameLock(handles[0]), &values[0]);
    EXPECT_EQ(section->FrameLock(handles[0]), &values[0]);
    EXPECT_EQ(section->GetLockCount(handles[0]), 1);
    DataCacheStatus_t status{};
    section->GetStatus(&status);
    EXPECT_EQ(status.nItemsLocked, 1u);
    EXPECT_EQ(status.nBytesLocked, sizeof(int));
    section->Flush();
    ASSERT_EQ(discarded.size(), 1u);
    EXPECT_EQ(discarded.front(), ids[1]);
    EXPECT_EQ(section->Find(ids[0]), handles[0]);
    EXPECT_EQ(section->Find(ids[1]), DC_INVALID_HANDLE);
    section->EndFrameLocking();
    section->Flush();
    ASSERT_EQ(discarded.size(), 2u);
    EXPECT_EQ(discarded.back(), ids[0]);
}
} // namespace

TEST(ModelData, ValidateVvdBeforeCacheAllocation)
{
    struct { vertexFileHeader_t h; vertexFileFixup_t fix[2]; } data{};
    auto &h = data.h;
    h.numLODs = 2;
    h.numLODVertexes[0] = 3;
    h.numLODVertexes[1] = 2;
    h.numFixups = 2;
    h.fixupTableStart = sizeof(h);
    h.vertexDataStart = sizeof(data);
    h.tangentDataStart = sizeof(data) + 3 * sizeof(mstudiovertex_t);
    const int size = h.tangentDataStart + 3 * sizeof(Vector4D);
    data.fix[0] = {0, 0, 1};
    data.fix[1] = {1, 1, 2};
    EXPECT_TRUE(ValidVvdLayout(h, size, 0));
    EXPECT_TRUE(ValidVvdLayout(h, size, 1));
    EXPECT_FALSE(ValidVvdLayout(h, size - 1, 0));
    data.fix[1].sourceVertexID = INT_MAX;
    EXPECT_FALSE(ValidVvdLayout(h, size, 1));
    data.fix[1].sourceVertexID = 0;
    for (int n : {-1, 1, 3, INT_MAX}) {
        data.fix[1].numVertexes = n;
        EXPECT_FALSE(ValidVvdLayout(h, size, 1));
    }
    h.numFixups = INT_MAX;
    EXPECT_FALSE(ValidVvdLayout(h, size, 0));
    h.numFixups = 0;
    EXPECT_TRUE(ValidVvdLayout(h, size, 0));
}

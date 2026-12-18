#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "runtime_paths.h"
#include "tier1/interface.h"
#include "vaudio/ivaudio.h"
#include "eiface.h"
#include "cdll_int.h"
#include "server_class.h"
#include "client_class.h"
#include "qlimits.h"
#include "../../src/game/client/terror/saved_replicated_convars.h"

namespace {
namespace fs = std::filesystem;
using Library = std::unique_ptr<std::remove_pointer_t<HMODULE>, decltype(&FreeLibrary)>;

// Resolve dependencies from the staged tree, even when another DLL is next to the test binary.
class Runtime : public testing::Test
{
protected:
    fs::path game;
    DLL_DIRECTORY_COOKIE cookie = nullptr;
    void SetUp() override
    {
        wchar_t self[MAX_PATH];
        const auto count = GetModuleFileNameW(nullptr, self, MAX_PATH);
        ASSERT_GT(count, 0u);
        ASSERT_LT(count, MAX_PATH);
        game = fs::path(self).parent_path() / "game";
        cookie = AddDllDirectory((game / RuntimePaths::Layout::StageEngineBin).c_str());
        ASSERT_NE(cookie, nullptr) << GetLastError();
    }
    void TearDown() override
    {
        if (cookie) RemoveDllDirectory(cookie);
    }
    void CheckOrigin(HMODULE handle, const fs::path& expected)
    {
        ASSERT_NE(handle, nullptr);
        wchar_t loaded[MAX_PATH];
        const auto count = GetModuleFileNameW(handle, loaded, MAX_PATH);
        ASSERT_GT(count, 0u);
        ASSERT_LT(count, MAX_PATH);
        EXPECT_EQ(_wcsicmp(loaded, fs::path(expected).make_preferred().c_str()), 0)
            << "Loaded " << loaded << " instead of " << expected.c_str();
    }
    Library Open(const fs::path& name)
    {
        const auto resolved = RuntimePaths::Module(game, name.native(), RuntimePaths::Tree::Stage);
        EXPECT_TRUE(resolved);
        if (!resolved) return Library(nullptr, FreeLibrary);
        const auto& path = *resolved;
        const auto handle = LoadLibraryExW(path.c_str(), nullptr,
            LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_USER_DIRS | LOAD_LIBRARY_SEARCH_SYSTEM32);
        const auto error = GetLastError();
        EXPECT_NE(handle, nullptr) << path.string() << " Win32 error " << error;
        if (handle) CheckOrigin(handle, path);
        return Library(handle, FreeLibrary);
    }
};

template<class Table>
auto FindField(Table* table, std::string_view name) -> decltype(table->GetProp(0))
{
    if (table) {
        for (int i = 0; i < table->GetNumProps(); ++i) {
            auto prop = table->GetProp(i);
            if (name == prop->GetName()) return prop;
        }
    }
    return nullptr;
}

// Compared against the 2.2.4.3 Windows server's registered tables, before flattening.
TEST_F(Runtime, RetailNetworkClassesAndFields)
{
    auto server = Open("server.dll");
    auto client = Open("client.dll");
    ASSERT_TRUE(server && client);
    auto serverFactory = reinterpret_cast<CreateInterfaceFn>(GetProcAddress(server.get(), CREATEINTERFACE_PROCNAME));
    auto clientFactory = reinterpret_cast<CreateInterfaceFn>(GetProcAddress(client.get(), CREATEINTERFACE_PROCNAME));
    ASSERT_TRUE(serverFactory && clientFactory);
    auto game = static_cast<IServerGameDLL*>(serverFactory(INTERFACEVERSION_SERVERGAMEDLL, nullptr));
    auto view = static_cast<IBaseClientDLL*>(clientFactory(CLIENT_DLL_INTERFACE_VERSION, nullptr));
    ASSERT_TRUE(game && view);
    auto classes = game->GetAllServerClasses();
    auto receivers = view->GetAllClasses();
    // LinkClasses compares both class and table names case-insensitively.
    auto receiverFor = [&](const char* name) -> ClientClass* {
        for (auto r = receivers; r; r = r->m_pNext)
            if (!_stricmp(r->m_pNetworkName, name)) return r;
        return nullptr;
    };
    int count = 0;
    for (auto entry = classes; entry; entry = entry->m_pNext) {
        SCOPED_TRACE(entry->m_pNetworkName);
        ++count;
        auto receiver = receiverFor(entry->m_pNetworkName);
        ASSERT_NE(receiver, nullptr);
        ASSERT_STRCASEEQ(entry->m_pTable->GetName(), receiver->m_pRecvTable->GetName());
    }
    EXPECT_EQ(count, 278);
    EXPECT_EQ(MAX_MODELS, 4096);
    struct Field {
        const char* networkClass;
        const char* nested;
        const char* name;
        SendPropType type;
        int bits;
        int flags;
    };
    const Field fields[] = {
        {"CBaseEntity", nullptr, "m_nModelIndex", DPT_Int, 12, 0},
        {"CBasePlayer", nullptr, "m_hLastWeapon", DPT_Int, 21, SPROP_UNSIGNED | SPROP_NOSCALE},
        {"CWeaponSpawn", nullptr, "m_flGlowRange", DPT_Float, 0, SPROP_NOSCALE},
        {"CTerrorGameRulesProxy", "terror_gamerules_data", "m_bWaterSlowdownEnabled", DPT_Int, 1, SPROP_UNSIGNED},
        {"CTEEffectDispatch", "m_EffectData", "m_nAttachmentIndex", DPT_Int, 5, 0},
        {"CBaseCombatCharacter", nullptr, "m_hMyWeapons", DPT_DataTable, 0, 0},
        {"CScriptBaseButton", nullptr, "baseclass", DPT_DataTable, 0, 0},
    };
    for (auto& field : fields) {
        SCOPED_TRACE(field.name);
        auto s = classes;
        auto r = receiverFor(field.networkClass);
        while (s && strcmp(s->m_pNetworkName, field.networkClass)) s = s->m_pNext;
        ASSERT_TRUE(s && r);
        auto send = s->m_pTable;
        auto recv = r->m_pRecvTable;
        if (field.nested) {
            auto sp = FindField(send, field.nested);
            auto rp = FindField(recv, field.nested);
            ASSERT_TRUE(sp && rp);
            send = sp->GetDataTable();
            recv = rp->GetDataTable();
        }
        auto sp = FindField(send, field.name);
        auto rp = FindField(recv, field.name);
        ASSERT_TRUE(sp && rp);
        EXPECT_EQ(sp->GetType(), field.type);
        EXPECT_EQ(rp->m_RecvType, field.type);
        if (field.type != DPT_DataTable) {
            EXPECT_EQ(sp->m_nBits, field.bits);
            EXPECT_EQ(sp->GetFlags() & (SPROP_UNSIGNED | SPROP_NOSCALE), field.flags);
        } else if (std::string_view(field.name) == "m_hMyWeapons") {
            ASSERT_TRUE(sp->GetDataTable() && rp->GetDataTable());
            EXPECT_EQ(sp->GetDataTable()->GetNumProps(), 56);
            EXPECT_EQ(rp->GetDataTable()->GetNumProps(), 56);
        }
    }
}

// Independent snapshot from Windows 2.2.4.3 GetUserMessageInfo. IDs are wire bytes.
TEST_F(Runtime, RetailUserMessageRegistry)
{
    auto server = Open("server.dll");
    ASSERT_TRUE(server);
    auto factory = reinterpret_cast<CreateInterfaceFn>(GetProcAddress(server.get(), CREATEINTERFACE_PROCNAME));
    ASSERT_NE(factory, nullptr);
    auto game = static_cast<IServerGameDLL*>(factory(INTERFACEVERSION_SERVERGAMEDLL, nullptr));
    ASSERT_NE(game, nullptr);
    struct Message { const char* name; int bytes; };
    constexpr Message expected[] = {
        {"Geiger", 1}, // 0
        {"Train", 1}, // 1
        {"HudText", -1}, // 2
        {"SayText", -1}, // 3
        {"SayText2", -1}, // 4
        {"TextMsg", -1}, // 5
        {"HudMsg", -1}, // 6
        {"ResetHUD", 1}, // 7
        {"GameTitle", 0}, // 8
        {"ItemPickup", -1}, // 9
        {"ShowMenu", -1}, // 10
        {"Shake", 13}, // 11
        {"Fade", 10}, // 12
        {"VGUIMenu", -1}, // 13
        {"Rumble", 3}, // 14
        {"CloseCaption", -1}, // 15
        {"CloseCaptionDirect", -1}, // 16
        {"SendAudio", -1}, // 17
        {"RawAudio", -1}, // 18
        {"VoiceMask", 9}, // 19
        {"RequestState", 0}, // 20
        {"BarTime", -1}, // 21
        {"Damage", -1}, // 22
        {"RadioText", -1}, // 23
        {"HintText", -1}, // 24
        {"KeyHintText", -1}, // 25
        {"ReloadEffect", 4}, // 26
        {"PlayerAnimEvent", -1}, // 27
        {"AmmoDenied", 2}, // 28
        {"UpdateRadar", -1}, // 29
        {"KillCam", -1}, // 30
        {"MarkAchievement", -1}, // 31
        {"Splatter", 1}, // 32
        {"MeleeSlashSplatter", 1}, // 33
        {"MeleeClubSplatter", 1}, // 34
        {"MudSplatter", 1}, // 35
        {"SplatterClear", 0}, // 36
        {"MessageText", -1}, // 37
        {"TransitionRestore", 0}, // 38
        {"Spawn", 1}, // 39
        {"CreditsLine", -1}, // 40
        {"CreditsMsg", 0}, // 41
        {"JoinLateMsg", 0}, // 42
        {"StatsCrawlMsg", 0}, // 43
        {"StatsSkipState", 2}, // 44
        {"ShowStats", -1}, // 45
        {"BlurFade", 0}, // 46
        {"MusicCmd", -1}, // 47
        {"WitchBloodSplatter", -1}, // 48
        {"AchievementEvent", -1}, // 49
        {"PZDmgMsg", -1}, // 50
        {"AllPlayersConnectedGameStarting", 0}, // 51
        {"VoteRegistered", 1}, // 52
        {"DisconnectToLobby", 0}, // 53
        {"CallVoteFailed", 1}, // 54
        {"SteamWeaponStatData", -1}, // 55
        {"CurrentTimescale", 4}, // 56
        {"DesiredTimescale", 16}, // 57
        {"PZEndGamePanelMsg", 1}, // 58
        {"PZEndGamePanelVoteRegisteredMsg", 1}, // 59
        {"PZEndGameVoteStatsMsg", 8}, // 60
        {"VoteStart", -1}, // 61
        {"VotePass", -1}, // 62
        {"VoteFail", 1}, // 63
        {"SavedConvar", -1}, // 64
    };
    for (int id = 0; id <= 255; ++id) {
        SCOPED_TRACE(id);
        char name[256]{};
        int bytes = 0;
        const bool found = game->GetUserMessageInfo(id, name, sizeof(name), bytes);
        EXPECT_EQ(found, id < std::size(expected));
        if (found && id < std::size(expected)) {
            EXPECT_STREQ(name, expected[id].name);
            EXPECT_EQ(bytes, expected[id].bytes);
        }
    }
}

TEST(SavedConvar, RestoresOnlyKnownReplicatedNamesOncePerLevel)
{
    struct Variable {
        const char* name;
        int flags;
        int restores = 0;
        const char* GetName() const { return name; }
        bool IsFlagSet(int mask) const { return (flags & mask) != 0; }
        void Revert() { ++restores; }
    };
    struct Registry {
        Variable vars[3] = {
            {"z_exploding_speed", FCVAR_REPLICATED | FCVAR_CHEAT},
            {"z_charge_interval", FCVAR_REPLICATED},
            {"local_setting", FCVAR_ARCHIVE}
        };
        Variable* FindVar(const char* name) {
            for (auto& var : vars)
                if (!_stricmp(name, var.name)) return &var;
            return nullptr;
        }
    } registry;
    SavedReplicatedConVars saved;
    EXPECT_TRUE(saved.Remember("z_exploding_speed", registry));
    EXPECT_FALSE(saved.Remember("Z_EXPLODING_SPEED", registry));
    EXPECT_TRUE(saved.Remember("z_charge_interval", registry));
    EXPECT_FALSE(saved.Remember("unknown", registry));
    EXPECT_FALSE(saved.Remember("local_setting", registry));
    EXPECT_EQ(registry.vars[0].restores, 0);
    registry.vars[1].flags = 0;
    registry.vars[2].flags = FCVAR_REPLICATED;
    EXPECT_EQ(saved.Restore(registry), 1);
    EXPECT_EQ(saved.Restore(registry), 0);
    EXPECT_EQ(registry.vars[0].restores, 1);
    EXPECT_EQ(registry.vars[1].restores, 0);
    EXPECT_EQ(registry.vars[2].restores, 0);
}

TEST_F(Runtime, LauncherImportsComeFromTheStagedEngineDirectory)
{
    const auto bin = game / RuntimePaths::Layout::StageEngineBin;
    const auto path = bin / L"launcher.dll";
    Library launcher(LoadLibraryExW(path.c_str(), nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32), FreeLibrary);
    ASSERT_NE(launcher, nullptr) << GetLastError();
    CheckOrigin(launcher.get(), path);
    for (const auto* name : {L"tier0.dll", L"vstdlib.dll", L"steam_api64.dll"})
        CheckOrigin(GetModuleHandleW(name), bin / name);
}

TEST_F(Runtime, LauncherAndRedistributablesArePresent)
{
    EXPECT_TRUE(fs::is_regular_file(game / "left4dead2.exe"));
    auto launcher = Open("launcher.dll");
    ASSERT_NE(launcher, nullptr);
    EXPECT_NE(GetProcAddress(launcher.get(), "LauncherMain"), nullptr);
    auto steam = Open("steam_api64.dll");
    ASSERT_NE(steam, nullptr);
    for (const auto* name : {"SteamAPI_InitSafe", "SteamAPI_RunCallbacks", "SteamGameServer_InitSafe"})
        EXPECT_NE(GetProcAddress(steam.get(), name), nullptr) << name;
    EXPECT_NE(Open("D3DX9_43.dll"), nullptr);
}

TEST_F(Runtime, AdditionalRuntimeLibrariesLoadFromStagedBin)
{
    for (const auto* name : {"tier0", "vstdlib", "filesystem_stdio", "datacache",
                             "vphysics", "vscript", "vaudio_speex", "materialsystem",
                             "shaderapidx9", "stdshader_dx9", "stdshader_dbg",
                             "studiorender", "vgui2", "vguimatsurface", "gameui"}) {
        SCOPED_TRACE(name);
        EXPECT_NE(Open(std::string(name) + ".dll"), nullptr);
    }
}

struct Module {
    const char* file;
    std::vector<const char*> versions;
};
class SourceModule : public Runtime, public testing::WithParamInterface<Module> {};

TEST_P(SourceModule, ExposesExpectedInterfaces)
{
    const auto& spec = GetParam();
    auto library = Open(spec.file);
    ASSERT_NE(library, nullptr);
    if (std::string_view(spec.file) == "shaderapidx11.dll") {
        wchar_t system[MAX_PATH];
        const auto count = GetSystemDirectoryW(system, MAX_PATH);
        ASSERT_GT(count, 0u);
        ASSERT_LT(count, MAX_PATH);
        for (const auto* dll : {L"dxgi.dll", L"d3d11.dll"})
            CheckOrigin(GetModuleHandleW(dll), fs::path(system) / dll);
    }
    const auto factory = reinterpret_cast<CreateInterfaceFn>(
        GetProcAddress(library.get(), CREATEINTERFACE_PROCNAME));
    ASSERT_NE(factory, nullptr);
    for (const char* version : spec.versions) {
        SCOPED_TRACE(version);
        int status = IFACE_FAILED;
        EXPECT_NE(factory(version, &status), nullptr);
        EXPECT_EQ(status, IFACE_OK);
    }
}

INSTANTIATE_TEST_SUITE_P(Staged, SourceModule, testing::Values(
    Module{"engine.dll", {"VENGINE_LAUNCHER_API_VERSION004", "VEngineClient013",
                               "VEngineServer022", "VWorkshop001"}},
    Module{"inputsystem.dll", {"InputSystemVersion001"}},
    Module{"shaderapidx11.dll", {"ShaderDeviceMgr001", "MaterialSystemHardwareConfig013",
                                    "ShaderApi029", "ShaderDevice001", "ShaderShadow010"}},
    Module{"serverbrowser.dll", {"VGuiModuleServerBrowser001"}},
    Module{"unicode.dll", {"VENGINEUNICODE001"}},
    Module{"soundsystem.dll", {"SoundSystem001"}},
    Module{"soundemittersystem.dll", {"VSoundEmitter003"}},
    Module{"scenefilecache.dll", {"SceneFileCache002"}},
    Module{"matchmaking.dll", {"MATCHFRAMEWORK_001"}},
    Module{"client.dll", {"VClient016"}},
    Module{"server.dll", {"ServerGameDLL005", "ServerGameClients003", "ServerGameEnts001"}}),
    [](const auto& info) { return fs::path(info.param.file).stem().string(); });

// Four silent MPEG-1 Layer III frames at 128 kbps, 44.1 kHz, stereo.
class SilentMp3 : public IAudioStreamEvent
{
public:
    std::array<unsigned char, 417 * 4> data{};
    SilentMp3()
    {
        for (size_t i = 0; i < data.size(); i += 417) {
            data[i] = 0xff;
            data[i + 1] = 0xfb;
            data[i + 2] = 0x90;
        }
    }
    int StreamRequestData(void* buffer, int requested, int offset) override
    {
        if (offset < 0 || requested <= 0 || size_t(offset) >= data.size()) return 0;
        const int count = (std::min)(requested, int(data.size()) - offset);
        memcpy(buffer, data.data() + offset, count);
        return count;
    }
};

TEST_F(Runtime, Mp3StreamDecodesAndSeeks)
{
    auto library = Open("vaudio_minimp3.dll");
    ASSERT_NE(library, nullptr);
    const auto factory = reinterpret_cast<CreateInterfaceFn>(
        GetProcAddress(library.get(), CREATEINTERFACE_PROCNAME));
    ASSERT_NE(factory, nullptr);
    std::unique_ptr<IVAudio> audio(static_cast<IVAudio*>(factory(VAUDIO_INTERFACE_VERSION, nullptr)));
    ASSERT_NE(audio, nullptr);
    SilentMp3 source;
    auto* stream = audio->CreateMP3StreamDecoder(&source);
    ASSERT_NE(stream, nullptr);
    EXPECT_EQ(stream->GetOutputRate(), 44100);
    EXPECT_EQ(stream->GetOutputBits(), 16);
    EXPECT_EQ(stream->GetOutputChannels(), 2);
    std::array<unsigned char, 4608> pcm;
    pcm.fill(0xff);
    EXPECT_EQ(stream->Decode(pcm.data(), unsigned(pcm.size())), int(pcm.size()));
    EXPECT_TRUE(std::all_of(pcm.begin(), pcm.end(), [](auto sample) { return sample == 0; }));
    stream->SetPosition(0);
    EXPECT_EQ(stream->GetPosition(), 0u);
    EXPECT_EQ(stream->Decode(pcm.data(), 17), 16);
    audio->DestroyMP3StreamDecoder(stream);
}
} // namespace

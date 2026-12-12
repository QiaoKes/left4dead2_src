#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "tier1/interface.h"
#include "vaudio/ivaudio.h"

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
        cookie = AddDllDirectory((game / "bin").c_str());
        ASSERT_NE(cookie, nullptr) << GetLastError();
    }
    void TearDown() override
    {
        if (cookie) RemoveDllDirectory(cookie);
    }
    Library Open(const fs::path& relative)
    {
        const auto path = game / relative;
        const auto handle = LoadLibraryExW(path.c_str(), nullptr,
            LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_USER_DIRS | LOAD_LIBRARY_SEARCH_SYSTEM32);
        const auto error = GetLastError();
        EXPECT_NE(handle, nullptr) << path.string() << " Win32 error " << error;
        return Library(handle, FreeLibrary);
    }
};

TEST_F(Runtime, LauncherAndRedistributablesArePresent)
{
    EXPECT_TRUE(fs::is_regular_file(game / "left4dead2.exe"));
    auto launcher = Open("bin/launcher.dll");
    ASSERT_NE(launcher, nullptr);
    EXPECT_NE(GetProcAddress(launcher.get(), "LauncherMain"), nullptr);
    auto steam = Open("bin/steam_api64.dll");
    ASSERT_NE(steam, nullptr);
    for (const auto* name : {"SteamAPI_InitSafe", "SteamAPI_RunCallbacks", "SteamGameServer_InitSafe"})
        EXPECT_NE(GetProcAddress(steam.get(), name), nullptr) << name;
    EXPECT_NE(Open("bin/D3DX9_43.dll"), nullptr);
}

TEST_F(Runtime, AdditionalRuntimeLibrariesLoadFromStagedBin)
{
    for (const auto* name : {"tier0", "vstdlib", "filesystem_stdio", "datacache",
                             "vphysics", "vscript", "vaudio_speex", "materialsystem",
                             "shaderapidx9", "stdshader_dx9", "stdshader_dbg",
                             "studiorender", "vgui2", "vguimatsurface", "gameui"}) {
        SCOPED_TRACE(name);
        EXPECT_NE(Open(fs::path("bin") / (std::string(name) + ".dll")), nullptr);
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
    Module{"bin/engine.dll", {"VENGINE_LAUNCHER_API_VERSION004", "VEngineClient013",
                               "VEngineServer022", "VWorkshop001"}},
    Module{"bin/inputsystem.dll", {"InputSystemVersion001"}},
    Module{"bin/shaderapidx11.dll", {"ShaderDeviceMgr001", "MaterialSystemHardwareConfig013",
                                    "ShaderApi029", "ShaderDevice001", "ShaderShadow010"}},
    Module{"bin/serverbrowser.dll", {"VGuiModuleServerBrowser001"}},
    Module{"bin/unicode.dll", {"VENGINEUNICODE001"}},
    Module{"bin/soundsystem.dll", {"SoundSystem001"}},
    Module{"bin/soundemittersystem.dll", {"VSoundEmitter003"}},
    Module{"bin/scenefilecache.dll", {"SceneFileCache002"}},
    Module{"left4dead2/bin/matchmaking.dll", {"MATCHFRAMEWORK_001"}},
    Module{"left4dead2/bin/client.dll", {"VClient016"}},
    Module{"left4dead2/bin/server.dll", {"ServerGameDLL005", "ServerGameClients003", "ServerGameEnts001"}}),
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
    auto library = Open("bin/vaudio_minimp3.dll");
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

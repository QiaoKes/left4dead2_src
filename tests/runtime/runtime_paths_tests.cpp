#include <gtest/gtest.h>
#include "runtime_paths_win.h"

namespace {
using namespace RuntimePaths;

TEST(RuntimePaths, UnicodeRootIsIndependentOfWorkingDirectory)
{
    const std::wstring exe = L"Z:/\u6e38\u620f/Steam Library/Left 4 Dead 2/left4dead2.exe";
    const auto root = RootFromExecutable(exe, exe.size() + 1);
    ASSERT_TRUE(root);
    EXPECT_EQ(*root, fs::path(L"Z:/\u6e38\u620f/Steam Library/Left 4 Dead 2"));
    EXPECT_EQ(*root / Layout::Game, *root / "left4dead2");
    EXPECT_EQ(*root / Layout::Packs, *root / "enhanced/packs");
    EXPECT_EQ(*root / Layout::Cache, *root / "enhanced/cache");
    EXPECT_EQ(*root / Layout::Logs, *root / "enhanced/logs");
}

TEST(RuntimePaths, RejectsAmbiguousAndTruncatedExecutableNames)
{
    for (const auto* bad : {L"", L"left4dead2.exe", L"C:game.exe", L"/game.exe",
                            L"C:/foo/../game.exe", L"Z:/bad*/game.exe", L"C:/folder/", L"C:/game.dll"})
        EXPECT_FALSE(RootFromExecutable(bad, 260));
    constexpr std::wstring_view exe = L"C:/game/left4dead2.exe";
    EXPECT_FALSE(RootFromExecutable(exe, exe.size()));
    EXPECT_FALSE(RootFromExecutable(exe, 0));
    EXPECT_TRUE(RootFromExecutable(L"C:/game/LEFT4DEAD2.EXE", 260));
    EXPECT_FALSE(RootFromExecutable(std::wstring(exe) + L'\0' + L".exe", 260));
}

TEST(RuntimePaths, AssignsOnlyGameModulesToGameBin)
{
    const fs::path root = L"Z:/Different Install";
    for (const auto* dll : {L"client.dll", L"Server.DLL", L"matchmaking.dll"})
        EXPECT_EQ(Module(root, dll), root / "left4dead2/bin64" / dll);
    for (const auto* dll : {L"engine.dll", L"launcher.dll", L"steam_api64.dll", L"shaderapidx11.dll"})
        EXPECT_EQ(Module(root, dll), root / "bin64" / dll);
    for (const auto* bad : {L"", L"../client.dll", L"bin\\client.dll", L"Z:/client.dll", L".dll",
                            L"game.exe", L"server.dll:other.dll", L"VPK?.dll"})
        EXPECT_FALSE(Module(root, bad));
    EXPECT_FALSE(Module("relative", L"engine.dll"));
}

TEST(RuntimePaths, DevelopmentTreeUsesOnlyTheConfiguredStageDirectories)
{
    const fs::path root = L"Z:/\u6e38\u620f/Dev Root";
    for (const auto* dll : {L"Client.dll", L"server.dll", L"MatchMaking.DLL"})
        EXPECT_EQ(Module(root, dll, Tree::Stage), root / Layout::StageGameBin / dll);
    EXPECT_EQ(Module(root, L"launcher.dll", Tree::Stage), root / Layout::StageEngineBin / "launcher.dll");
    EXPECT_FALSE(Module(root, L"../bin64/launcher.dll", Tree::Stage));
    EXPECT_FALSE(Module(root, L"game.dll:extra.dll", Tree::Stage));
}

TEST(RuntimePaths, LauncherUsesTheProcessImageAndRejectsTruncatedSourcePaths)
{
    wchar_t exe[MAX_PATH];
    const DWORD length = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    ASSERT_GT(length, 0u);
    ASSERT_LT(length, MAX_PATH);
    EXPECT_EQ(ExecutableRoot(), fs::path(exe).parent_path());
    char out[32]{};
    ASSERT_TRUE(CopySourcePath(L"Z:\\Steam Library", out, sizeof(out)));
    EXPECT_STREQ(out, "Z:\\Steam Library");
    EXPECT_FALSE(CopySourcePath(L"Z:\\Steam Library", out, 16));
    EXPECT_EQ(out[0], 0);
    EXPECT_FALSE(CopySourcePath(L"", out, sizeof(out)));
    EXPECT_FALSE(CopySourcePath(L"X:\\Game", nullptr, 0));
}
TEST(RuntimePaths, InstallationPinsBundledNamesAndLeavesOtherModulesAlone)
{
    constexpr const wchar_t* names[] = {L"client.dll", L"engine.dll", L"shaderapidx11.dll"};
    EXPECT_STREQ(BundledModule("CLIENT", names), L"client.dll");
    EXPECT_STREQ(BundledModule("bin/ENGINE.dll", names), L"engine.dll");
    EXPECT_STREQ(BundledModule("D:\\old\\bin\\SHADERAPIDX11.DLL", names), L"shaderapidx11.dll");
    for (const auto* other : {"", "serverbrowser.dll", "plugin", "engine2.dll", "client.dll.bak", "bin/"})
        EXPECT_EQ(BundledModule(other, names), nullptr);
}

TEST(RuntimePaths, MissingInstalledModuleNeverAcceptsLegacyCopies)
{
    const fs::path root = L"Z:/\u6e38\u620f/Shared Library";
    const auto engine = root / "bin64/engine.dll";
    const auto client = root / "left4dead2/bin64/client.dll";
    for (const auto& missing : {engine, client})
    {
        // Every other path, including both legacy bin directories, exists.
        EXPECT_EQ(MissingInstalledModule(root, [&](const auto& file) { return file != missing; }), missing);
    }
    EXPECT_FALSE(MissingInstalledModule(root, [&](const fs::path& file) {
        return file.parent_path() == root / "bin64" || file.parent_path() == root / "left4dead2/bin64";
    }));
}
} // namespace

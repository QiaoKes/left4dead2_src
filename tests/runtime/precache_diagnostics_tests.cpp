#include <gtest/gtest.h>
#include "../../src/engine/precache_diagnostics.h"

TEST(PrecacheDiagnostics, WarnsOnceAtRoundedUpNinetyPercent)
{
    PrecacheUsage usage;
    EXPECT_FALSE(usage.Observe(1843, 2048));
    EXPECT_TRUE(usage.Observe(1844, 2048));
    EXPECT_FALSE(usage.Observe(2048, 2048));
    EXPECT_FALSE(usage.Observe(10, 2048));
    EXPECT_EQ(usage.peak, 2048);
    EXPECT_EQ(usage.capacity, 2048);
}

TEST(PrecacheDiagnostics, IndependentErrorsAndLevelReset)
{
    PrecacheDiagnostics server, client;
    EXPECT_FALSE(server.models.Observe(0, 0));
    EXPECT_TRUE(server.models.FirstFailure());
    EXPECT_FALSE(server.models.FirstFailure());
    EXPECT_TRUE(server.sounds.FirstFailure());
    EXPECT_TRUE(client.models.FirstFailure());
    EXPECT_TRUE(server.sounds.Observe(20000, 20000));
    server = {};
    EXPECT_EQ(server.sounds.peak, 0);
    EXPECT_TRUE(server.sounds.Observe(18000, 20000));
    EXPECT_TRUE(server.models.FirstFailure());
    EXPECT_FALSE(client.models.FirstFailure());
}

TEST(PrecacheDiagnostics, LooksUpLogicalSoundAndModelPaths)
{
    char path[64] = {};
    ASSERT_TRUE(PrecacheTrace::LookupPath("*#ambient\\rain.wav", true, path, sizeof(path)));
    EXPECT_STREQ(path, "sound/ambient/rain.wav");
    ASSERT_TRUE(PrecacheTrace::LookupPath("models/trash can.mdl", false, path, sizeof(path)));
    EXPECT_STREQ(path, "models/trash can.mdl");
    EXPECT_FALSE(PrecacheTrace::LookupPath("a.wav", true, path, 11));
    ASSERT_TRUE(PrecacheTrace::LookupPath("a.wav", true, path, 12));
    EXPECT_STREQ(path, "sound/a.wav");
}

TEST(PrecacheDiagnostics, NeverProbesInlineOrNonFileRequests)
{
    char path[64] = {};
    EXPECT_FALSE(PrecacheTrace::LookupPath(nullptr, false, path, sizeof(path)));
    EXPECT_FALSE(PrecacheTrace::LookupPath("*1", false, path, sizeof(path)));
    for (const char *name : {"", "*#", "#!sentence", "?voice", "d:/a.wav", "/a.wav",
                             "a//b.wav", "a/../b.wav", "..\\b.wav", "a/./b.wav", "a/"})
        EXPECT_FALSE(PrecacheTrace::LookupPath(name, true, path, sizeof(path))) << name;
    EXPECT_STREQ(path, "");
}

TEST(PrecacheDiagnostics, RecognizesOnlyTheSourceImmediatelyBeforeTheLogicalPath)
{
    using PrecacheTrace::ResolvedSource;
    constexpr auto path = "sound/test.wav";
    EXPECT_STREQ(ResolvedSource("E:/addons/workshop/123.VPK/Sound/Test.wav", path), "vpk");
    EXPECT_STREQ(ResolvedSource("E:/game/map.bsp/sound/test.wav", path), "bsp");
    EXPECT_STREQ(ResolvedSource("E:/game/pak.zip/sound/test.wav", path), "pack");
    EXPECT_STREQ(ResolvedSource("E:/old.vpk/game/sound/test.wav", path), "loose");
    EXPECT_STREQ(ResolvedSource("E:/game/pak.vpk/nosound/test.wav", path), "unknown");
    EXPECT_STREQ(ResolvedSource("E:/game/pak.vpk/sound/other.wav", path), "unknown");
    EXPECT_STREQ(ResolvedSource("", path), "unknown");
    EXPECT_STREQ(ResolvedSource("E:/game/pak.vpk/", ""), "unknown");
}

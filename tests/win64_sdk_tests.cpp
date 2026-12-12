#include <gtest/gtest.h>
#include <steam/steam_api.h>
#include <steam/steam_gameserver.h>
#include <d3dx9.h>
#include "jpeglib/jpeglib.h"

// Link the real APIs without starting a Steam client, game server or session.
TEST(Win64SDK, SteamVersionSafeImports)
{
    auto* volatile client = &SteamAPI_InitSafe;
    auto* volatile server = &SteamGameServer_InitSafe;
    auto* volatile getClient = &SteamClient;
    auto volatile clientContext = &CSteamAPIContext::Init;
    auto volatile serverContext = &CSteamGameServerAPIContext::Init;
    EXPECT_NE(client, nullptr);
    EXPECT_NE(server, nullptr);
    EXPECT_NE(getClient, nullptr);
    EXPECT_TRUE(clientContext != nullptr);
    EXPECT_TRUE(serverContext != nullptr);
}

TEST(Win64SDK, D3DXMatchesHeaders)
{
    EXPECT_TRUE(D3DXCheckVersion(D3D_SDK_VERSION, D3DX_SDK_VERSION));
}

TEST(Win64SDK, JpegAcceptsEngineHeaders)
{
    static_assert(JPEG_LIB_VERSION == 62);
    jpeg_decompress_struct decoder{};
    jpeg_error_mgr errors{};
    decoder.err = jpeg_std_error(&errors);
    jpeg_create_decompress(&decoder);
    EXPECT_NE(decoder.mem, nullptr);
    jpeg_destroy_decompress(&decoder);
}

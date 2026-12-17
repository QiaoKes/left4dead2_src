#include <gtest/gtest.h>
#include "mod_memory_budget.h"
#include <array>
#include <memory>
#include <thread>
#include <windows.h>
#include "tier1/interface.h"
#include "tier1/utlbuffer.h"
#include "vgui/ilocalize.h"
#include "vtf/vtf.h"
#include "../../src/particles/killbufferpool.h"
#include "../../src/studiorender/decal_projection.h"
#include "../../src/game/server/script_spawn_capacity.h"
#include "../../src/datacache/vtx_bounds.h"
#include "../../src/gameui/l4d360ui/video_aa.h"

TEST(VideoAA, MenuFollowsCapabilitiesAndSavedMode)
{
    struct Caps
    {
        bool legacy = false;
        bool eight = true;
        bool SupportsMSAAMode( int n ) const
        {
            return n == 2 || n == 4 || ( n == 8 && eight ) || ( n == 6 && legacy );
        }
        bool SupportsCSAAMode( int, int ) const { return legacy; }
    } caps;
    L4D360UI::VideoAAModes modes;
    modes.Refresh( caps );
    ASSERT_EQ( modes.count, 4 );
    for ( int i = 0; i < modes.count; ++i )
    {
        EXPECT_EQ( modes.items[i].samples, 1 << i );
        EXPECT_EQ( modes.items[i].quality, 0 );
        EXPECT_EQ( modes.Find( 1 << i, 0 ), i );
    }
    EXPECT_STREQ( modes.items[3].label, "#GameUI_8X" );
    EXPECT_EQ( modes.Find( 0, 0 ), 0 );
    EXPECT_EQ( modes.Find( 6, 0 ), 0 );
    EXPECT_EQ( modes.Find( 4, 2 ), 0 );
    caps.eight = false;
    modes.Refresh( caps );
    ASSERT_EQ( modes.count, 3 );
    EXPECT_EQ( modes.Find( 8, 0 ), 0 );
    caps.eight = caps.legacy = true;
    modes.Refresh( caps );
    ASSERT_EQ( modes.count, 8 );
    EXPECT_EQ( modes.Find( 6, 0 ), 3 );
    EXPECT_EQ( modes.Find( 4, 2 ), 4 );
    EXPECT_EQ( modes.Find( 4, 4 ), 5 );
    EXPECT_EQ( modes.Find( 8, 0 ), 6 );
    EXPECT_EQ( modes.Find( 8, 2 ), 7 );
}

TEST(StudioMesh, VtxBoundsValidateEachGroupAndPackedArray)
{
    EXPECT_TRUE( VtxBounds::Group( 65536, 300000, 4 ) );
    EXPECT_FALSE( VtxBounds::Group( 65537, 3, 1 ) );
    EXPECT_FALSE( VtxBounds::Group( 0, 3, 1 ) );
    EXPECT_FALSE( VtxBounds::Group( 3, -1, 1 ) );
    EXPECT_FALSE( VtxBounds::Group( 3, 3, 0 ) );
    EXPECT_TRUE( VtxBounds::Array( 100, 80, -40, 30, 2 ) );
    EXPECT_FALSE( VtxBounds::Array( 99, 80, -40, 30, 2 ) );
    EXPECT_FALSE( VtxBounds::Array( 100, 80, -81, 1, 2 ) );
    EXPECT_FALSE( VtxBounds::Array( INT_MAX, 80, INT_MAX, 3, 2 ) );
    EXPECT_FALSE( VtxBounds::Array( INT_MAX, 80, 0, INT_MAX, 2 ) );
}

TEST(ScriptSpawn, ReserveEdictsAndReuseOnlyNonClientSlots)
{
    auto occupied = []( int ) { return false; };
    EXPECT_TRUE( ScriptSpawn::HasRoom( 1, 9, 1983, 2048, occupied ) );
    EXPECT_FALSE( ScriptSpawn::HasRoom( 1, 9, 1984, 2048, occupied ) );
    EXPECT_FALSE( ScriptSpawn::HasRoom( INT_MAX, 9, 9, 2048, occupied ) );
    EXPECT_FALSE( ScriptSpawn::HasRoom( 1, 9, 2049, 2048, occupied ) );
    auto recycled = []( int i ) { return i < 74; };
    EXPECT_TRUE( ScriptSpawn::HasRoom( 1, 9, 2048, 2048, recycled ) );
    EXPECT_FALSE( ScriptSpawn::HasRoom( 2, 9, 2048, 2048, recycled ) );
}

TEST(StudioDecal, RetireByEitherBudgetAndValidateTriangleDraws)
{
    using namespace StudioDecal;
    EXPECT_FALSE( NeedsRetirement( 2048, 2048 ) );
    EXPECT_TRUE( NeedsRetirement( 2049, 3 ) );
    EXPECT_TRUE( NeedsRetirement( 3, 2049 ) );
    EXPECT_TRUE( FitsDraw( 65535, 65535, 65535, 65535 ) );
    EXPECT_FALSE( FitsDraw( 65536, 3, 100000, 3 ) );
    EXPECT_FALSE( FitsDraw( 4, 6, 3, 6 ) );
    EXPECT_FALSE( FitsDraw( 4, 6, 4, 5 ) );
    EXPECT_FALSE( FitsDraw( 3, 4, 4, 6 ) );
    EXPECT_FALSE( FitsDraw( 3, 0, 4, 6 ) );
    EXPECT_FALSE( FitsDraw( 3, 3, 0, 0 ) );
}

TEST(StudioDecal, ProjectionBoundsAreMeshLocalAcrossLods)
{
    using namespace StudioDecal;
    EXPECT_EQ( MeshSlots( 127, 2 ), 254 );
    EXPECT_EQ( MeshSlots( 85, 3 ), 255 );
    EXPECT_EQ( MeshSlots( INT_MAX, 2 ), 255 );
    EXPECT_EQ( MeshSlots( 1, 0 ), 0 );
    EXPECT_FALSE( ValidMeshVertices( -1 ) );
    EXPECT_TRUE( ValidMeshVertices( 65536 ) );
    EXPECT_FALSE( ValidMeshVertices( 65537 ) );
    EXPECT_TRUE( ValidProjectionIndex( 65536, 65535, 65536, 131072 ) );
    EXPECT_FALSE( ValidProjectionIndex( 0, 100, 100, 400 ) );
    EXPECT_FALSE( ValidProjectionIndex( 65536, 65535, 65536, 131071 ) );
    EXPECT_FALSE( ValidProjectionIndex( INT_MAX, 1, 2, INT_MAX ) );
    EXPECT_TRUE( ValidStrip( 10, 6, 16 ) );
    EXPECT_FALSE( ValidStrip( -1, 1, 16 ) );
    EXPECT_FALSE( ValidStrip( 10, -1, 16 ) );
    EXPECT_FALSE( ValidStrip( 10, 7, 16 ) );
    EXPECT_FALSE( ValidStrip( 10, INT_MAX, INT_MAX ) );
    EXPECT_TRUE( ValidTriangleRange( 3, 6, 9 ) );
    EXPECT_FALSE( ValidTriangleRange( 3, 5, 9 ) );
    EXPECT_FALSE( ValidTriangleRange( 4, 6, 9 ) );
    EXPECT_FALSE( ValidTriangleRange( INT_MAX, 3, INT_MAX ) );
    EXPECT_TRUE( CanAppend( 65534 ) );
    EXPECT_FALSE( CanAppend( 65535 ) );
    EXPECT_FALSE( CanAppend( 65536 ) );
}

TEST(Bitmap, DxtRoundTripIncludesSmallMipLevels)
{
    for (const auto format : {IMAGE_FORMAT_DXT1, IMAGE_FORMAT_DXT5})
    {
        for (const int side : {1, 2, 4, 8})
        {
            SCOPED_TRACE(::testing::Message() << ImageLoader::GetName(format) << " " << side);
            std::array<unsigned char, 8 * 8 * 4> pixels{}, decoded{};
            for (int i = 0; i < side * side; ++i)
            {
                pixels[i * 4] = 255;
                pixels[i * 4 + 3] = format == IMAGE_FORMAT_DXT5 ? 117 : 255;
            }
            const int size = ImageLoader::GetMemRequired(side, side, 1, format, false);
            std::array<unsigned char, 4 * 16 + 1> blocks{};
            ASSERT_LT(size, blocks.size());
            blocks[size] = 0xA5;
            ASSERT_TRUE(ImageLoader::ConvertImageFormat(pixels.data(), IMAGE_FORMAT_RGBA8888,
                                                        blocks.data(), format, side, side));
            EXPECT_EQ(blocks[size], 0xA5);
            ASSERT_TRUE(ImageLoader::ConvertImageFormat(blocks.data(), format, decoded.data(),
                                                        IMAGE_FORMAT_RGBA8888, side, side));
            for (int i = 0; i < side * side; ++i)
            {
                EXPECT_GE(decoded[i * 4], 248);
                EXPECT_LE(decoded[i * 4 + 1], 4);
                EXPECT_LE(decoded[i * 4 + 2], 8);
                EXPECT_EQ(decoded[i * 4 + 3], pixels[i * 4 + 3]);
            }
        }
    }
}

TEST(Bitmap, SwapRespectsUnalignedRowsAndPadding)
{
    std::array<unsigned char, 11> pixels{0xAC, 1, 2, 3, 4, 0xDA, 5, 6, 7, 8, 0xDB};
    const auto original = pixels;
    const std::array<unsigned char, 11> expected{0xAC, 4, 3, 2, 1, 0xDA, 8, 7, 6, 5, 0xDB};
    ImageLoader::ByteSwapImageData(pixels.data() + 1, 10, IMAGE_FORMAT_BGRA8888, 1, 5);
    EXPECT_EQ(pixels, expected);
    ImageLoader::ByteSwapImageData(pixels.data() + 1, 10, IMAGE_FORMAT_BGRA8888, 1, 5);
    EXPECT_EQ(pixels, original);
}

TEST(Bitmap, Dxt3StoresExplicitFourBitAlpha)
{
    std::array<unsigned char, 64> rgba{};
    for (int i = 0; i < 16; ++i)
        rgba[4 * i + 3] = static_cast<unsigned char>(i * 17);
    std::array<unsigned char, 16> block{};
    ASSERT_TRUE(ImageLoader::ConvertImageFormat(rgba.data(), IMAGE_FORMAT_RGBA8888,
                                               block.data(), IMAGE_FORMAT_DXT3, 4, 4));
    for (int i = 0; i < 8; ++i)
        EXPECT_EQ(block[i], (2 * i) | ((2 * i + 1) << 4));
}

TEST(Bitmap, AtiNormalMapsPreserveLegacyChannelOrder)
{
    std::array<unsigned char, 64> argb{};
    for (int i = 0; i < 16; ++i)
    {
        argb[4 * i + 1] = 36;
        argb[4 * i + 2] = 207;
    }
    for (const auto format : {IMAGE_FORMAT_ATI1N, IMAGE_FORMAT_ATI2N})
    {
        SCOPED_TRACE(ImageLoader::GetName(format));
        std::array<unsigned char, 16> block{};
        ASSERT_TRUE(ImageLoader::ConvertImageFormat(argb.data(), IMAGE_FORMAT_ARGB8888,
                                                    block.data(), format, 4, 4));
        std::array<unsigned char, 64> bgra{};
        ASSERT_TRUE(ImageLoader::ConvertImageFormat(block.data(), format,
                                                    bgra.data(), IMAGE_FORMAT_BGRA8888, 4, 4));
        for (int i = 0; i < 16; ++i)
        {
            EXPECT_EQ(bgra[4 * i + 2], format == IMAGE_FORMAT_ATI1N ? 207 : 36);
            EXPECT_EQ(bgra[4 * i + 1], format == IMAGE_FORMAT_ATI1N ? 0 : 207);
        }
    }
}

TEST(Vtf, CompressedFramesAndMipLevelsSurviveSerialization)
{
    using Texture = std::unique_ptr<IVTFTexture, decltype(&DestroyVTFTexture)>;
    Texture source(CreateVTFTexture(), DestroyVTFTexture);
    Texture restored(CreateVTFTexture(), DestroyVTFTexture);
    ASSERT_TRUE(source->Init(8, 4, 1, IMAGE_FORMAT_DXT5, TEXTUREFLAGS_SRGB, 2));
    ASSERT_EQ(source->MipCount(), 4);
    for (int frame = 0; frame < source->FrameCount(); ++frame)
        for (int mip = 0; mip < source->MipCount(); ++mip)
            memset(source->ImageData(frame, 0, mip), 1 + frame * 16 + mip, source->ComputeMipSize(mip));

    CUtlBuffer buffer;
    ASSERT_TRUE(source->Serialize(buffer));
    ASSERT_GE(buffer.TellPut(), 4);
    EXPECT_EQ(memcmp(buffer.Base(), "VTF\0", 4), 0);
    ASSERT_TRUE(restored->Unserialize(buffer));
    EXPECT_EQ(restored->Width(), 8);
    EXPECT_EQ(restored->Height(), 4);
    ASSERT_EQ(restored->Format(), IMAGE_FORMAT_DXT5);
    ASSERT_EQ(restored->FrameCount(), source->FrameCount());
    ASSERT_EQ(restored->MipCount(), source->MipCount());
    for (int frame = 0; frame < restored->FrameCount(); ++frame)
        for (int mip = 0; mip < restored->MipCount(); ++mip)
            EXPECT_EQ(memcmp(restored->ImageData(frame, 0, mip), source->ImageData(frame, 0, mip),
                             source->ComputeMipSize(mip)), 0);
}

TEST(ParticleBuffers, ConcurrentNestedRequestsExceedIdleCapacity)
{
    CParticleKillBufferPool<32> pool;
    std::array<int32*, 32> buffers{};
    std::array<std::thread, 4> workers;
    for (size_t i = 0; i < workers.size(); ++i)
        workers[i] = std::thread([&, i] {
            for (size_t j = i; j < buffers.size(); j += workers.size())
                buffers[j] = pool.Acquire();
        });
    for (auto& worker : workers)
        worker.join();
    for (size_t i = 0; i < buffers.size(); ++i)
        for (size_t j = 0; j < i; ++j)
            ASSERT_NE(buffers[i], buffers[j]);
    for (auto* buffer : buffers)
        pool.Release(buffer);
    auto* reused = pool.Acquire();
    EXPECT_EQ(reused, buffers[15]);
    pool.Release(reused);
}

TEST(Vtf, ValidateImageSizeBeforeAllocationAndAllowHighResolutionHeaders)
{
    using Texture = std::unique_ptr<IVTFTexture, decltype(&DestroyVTFTexture)>;
    Texture source(CreateVTFTexture(), DestroyVTFTexture);
    Texture restored(CreateVTFTexture(), DestroyVTFTexture);
    ASSERT_TRUE(source->Init(8, 8, 1, IMAGE_FORMAT_DXT5, 0, 1));
    CUtlBuffer buffer;
    ASSERT_TRUE(source->Serialize(buffer));
    auto* header = reinterpret_cast<VTFFileHeader_t*>(buffer.Base());
    auto read = [&](bool headerOnly, int skip = 0) {
        buffer.SeekGet(CUtlBuffer::SEEK_HEAD, 0);
        return restored->Unserialize(buffer, headerOnly, skip);
    };
    EXPECT_TRUE(read(false, 1));
    EXPECT_FALSE(read(false, 4));
    header->width = header->height = 16384;
    header->numMipLevels = 15;
    EXPECT_TRUE(read(true));
    EXPECT_FALSE(read(false));
    header->numFrames = 64;
    EXPECT_FALSE(read(true));
    header->numFrames = 1;
    header->numResources = 0xffffffffu;
    EXPECT_FALSE(read(true));
    header->numResources = 1;
    header->imageFormat = IMAGE_FORMAT_UNKNOWN;
    EXPECT_FALSE(read(true));
}

struct RenderModule
{
    const char* name;
    const char* version;
};

using Module = std::unique_ptr<std::remove_pointer_t<HMODULE>, decltype(&FreeLibrary)>;

TEST(StudioDecal, RuntimeBudgetRetiresOldestAcrossLods)
{
    Module library(LoadLibraryA("studiorender.dll"), FreeLibrary);
    ASSERT_NE(library, nullptr) << GetLastError();
    using Probe = int (*)(bool);
    auto run = reinterpret_cast<Probe>(GetProcAddress(library.get(), "StudioTestDecalRetirement"));
    ASSERT_NE(run, nullptr);
    EXPECT_EQ(run(true), 64) << "vertex overflow recovery cycles";
    EXPECT_EQ(run(false), 64) << "index overflow recovery cycles";
}

TEST(ShaderFactory, ExposesMaterialSystemConnectInterfacesWithoutPreview)
{
    // Connect queries these versions before SetMode. Mesh acquisition requires
    // an initialized device and a material snapshot, unlike the old UI stream.
    for (const auto* dll : {"shaderapidx9.dll", "shaderapidx11.dll"})
    {
        SCOPED_TRACE(dll);
        Module library(LoadLibraryA(dll), FreeLibrary);
        ASSERT_NE(library, nullptr) << "LoadLibrary error " << GetLastError();
        auto factory = reinterpret_cast<CreateInterfaceFn>(GetProcAddress(library.get(), CREATEINTERFACE_PROCNAME));
        ASSERT_NE(factory, nullptr);
        for (const auto* version : {"ShaderDeviceMgr001", "MaterialSystemHardwareConfig013",
                                    "ShaderApi029", "ShaderDevice001", "ShaderShadow010", "DebugTextureInfo001"})
        {
            SCOPED_TRACE(version);
            int status = IFACE_FAILED;
            auto* object = factory(version, &status);
            EXPECT_NE(object, nullptr);
            EXPECT_EQ(status, IFACE_OK);
            EXPECT_EQ(factory(version, nullptr), object);
        }
        int status = IFACE_OK;
        EXPECT_EQ(factory("ShaderMaterialPreview001", &status), nullptr);
        EXPECT_EQ(status, IFACE_FAILED);
    }
}

class RenderModules : public ::testing::TestWithParam<RenderModule> {};

TEST_P(RenderModules, ExportsOriginalSourceInterface)
{
    const auto& module = GetParam();
    const auto file = std::string(module.name) + ".dll";
    Module library(LoadLibraryA(file.c_str()), FreeLibrary);
    ASSERT_NE(library, nullptr) << "LoadLibrary error " << GetLastError();
    auto factory = reinterpret_cast<CreateInterfaceFn>(GetProcAddress(library.get(), CREATEINTERFACE_PROCNAME));
    ASSERT_NE(factory, nullptr);
    int status = IFACE_FAILED;
    EXPECT_NE(factory(module.version, &status), nullptr);
    EXPECT_EQ(status, IFACE_OK);
}

// Pin the interface strings to the existing client ABI. No device or game session is needed.
INSTANTIATE_TEST_SUITE_P(Source, RenderModules, ::testing::Values(
    RenderModule{"materialsystem", "VMaterialSystem080"},
    RenderModule{"shaderapidx11", "ShaderDeviceMgr001"},
    RenderModule{"shaderapidx9", "ShaderDeviceMgr001"},
    RenderModule{"stdshader_dx9", "ShaderDLL004"},
    RenderModule{"stdshader_dbg", "ShaderDLL004"},
    RenderModule{"studiorender", "VStudioRender026"},
    RenderModule{"vgui2", "VGUI_ivgui008"},
    RenderModule{"vguimatsurface", "VGUI_Surface031"},
    RenderModule{"gameui", "GameUI011"}),
    [](const auto& info) { return info.param.name; });

TEST(VGui, LocalizedStringUsesPositionalArgumentsAndHonorsBufferSize)
{
    static_assert(sizeof(vgui::VPANEL) == sizeof(void*));
    static_assert(sizeof(vgui::HPanel) == 4);
    Module library(LoadLibraryA("vgui2.dll"), FreeLibrary);
    ASSERT_NE(library, nullptr);
    auto factory = reinterpret_cast<CreateInterfaceFn>(GetProcAddress(library.get(), CREATEINTERFACE_PROCNAME));
    ASSERT_NE(factory, nullptr);
    auto* localize = static_cast<vgui::ILocalize*>(factory(VGUI_LOCALIZE_INTERFACE_VERSION, nullptr));
    ASSERT_NE(localize, nullptr);
    wchar_t output[32]{};
    localize->ConstructString(output, sizeof(output), L"%s2-%s1-%s2", 2, L"A", L"BC");
    EXPECT_STREQ(output, L"BC-A-BC");
    wchar_t limited[] = L"xxxx!";
    localize->ConstructString(limited, 4 * sizeof(wchar_t), L"%s1", 1, L"abcdef");
    EXPECT_STREQ(limited, L"abc");
    EXPECT_EQ(limited[4], L'!');
}

TEST(ModMemory, RespectsCommitAndAvoidsRepeatedTrimming)
{
    using namespace ModMemory;
    const Bytes gb = 1024ULL * MiB;
    EXPECT_EQ(CacheTarget(256 * MiB, 20 * gb, 9 * gb), 512 * MiB);
    EXPECT_EQ(CacheTarget(256 * MiB, 20 * gb, gb / 2), 64 * MiB);
    EXPECT_EQ(CacheTarget(256 * MiB, gb, 20 * gb), 128 * MiB);
    EXPECT_EQ(CacheTarget(48 * MiB, 20 * gb, 20 * gb), 48 * MiB);
    Pressure state;
    EXPECT_FALSE(state.Enter(gb, 0));
    EXPECT_FALSE(state.Enter(89 * gb, 100 * gb));
    EXPECT_TRUE(state.Enter(90 * gb, 100 * gb));
    EXPECT_FALSE(state.Enter(105 * gb, 100 * gb));
    EXPECT_FALSE(state.Enter(81 * gb, 100 * gb));
    EXPECT_FALSE(state.Enter(91 * gb, 100 * gb));
    EXPECT_FALSE(state.Enter(80 * gb, 100 * gb));
    EXPECT_TRUE(state.Enter(91 * gb, 100 * gb));
}

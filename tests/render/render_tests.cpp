#include <gtest/gtest.h>
#include <array>
#include <memory>
#include <windows.h>
#include "tier1/interface.h"
#include "tier1/utlbuffer.h"
#include "vgui/ilocalize.h"
#include "vtf/vtf.h"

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

struct RenderModule
{
    const char* name;
    const char* version;
};

using Module = std::unique_ptr<std::remove_pointer_t<HMODULE>, decltype(&FreeLibrary)>;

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

#include "materialsystem/dx11_quality.h"

TEST(DX11Quality, LegacyByDefaultAndForUnknownPresets)
{
    for (int preset : {-1, 0, 4, 100})
    {
        const auto quality = DX11Quality::Resolve(preset, -1, -1);
        EXPECT_EQ(quality.preset, 0);
        EXPECT_FALSE(quality.pbr);
        EXPECT_FALSE(quality.ibl);
    }
}

TEST(DX11Quality, ExplicitMaterialOverridesRespectProbeDependency)
{
    for (int preset : {1, 2, 3})
    {
        EXPECT_TRUE(DX11Quality::Resolve(preset, -1, -1).ibl);
        EXPECT_FALSE(DX11Quality::Resolve(preset, 0, 1).ibl);
        EXPECT_FALSE(DX11Quality::Resolve(preset, 0, -1).pbr);
        EXPECT_TRUE(DX11Quality::Resolve(preset, -1, 0).pbr);
        EXPECT_FALSE(DX11Quality::Resolve(preset, -1, 0).ibl);
    }
    EXPECT_TRUE(DX11Quality::Resolve(0, 1, 1).ibl);
    EXPECT_FALSE(DX11Quality::Resolve(0, 1, -1).ibl);
}

TEST(DX11Quality, ScreenEffectsRespectPresetAndOverrides)
{
    for (int level = 0; level <= 3; ++level)
    {
        const auto q = DX11Quality::Resolve(level, -1, -1);
        EXPECT_EQ(q.gtao, level >= 2);
        EXPECT_EQ(q.ssgi, level >= 2);
        EXPECT_EQ(q.ssr, level == 3);
    }
    const auto legacyGi = DX11Quality::Resolve(0, 0, 0, 0, 1, 1);
    EXPECT_FALSE(legacyGi.gtao);
    EXPECT_TRUE(legacyGi.ssgi);
    EXPECT_FALSE(legacyGi.ssr);
    const auto reflection = DX11Quality::Resolve(1, -1, -1, 0, 0, 1);
    EXPECT_TRUE(reflection.ssr);
    EXPECT_FALSE(reflection.ssgi);
    EXPECT_FALSE(DX11Quality::Resolve(3, 1, 0, -1, -1, 1).ssr);
}

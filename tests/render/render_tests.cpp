#include <gtest/gtest.h>
#include <array>
#include <memory>
#include <windows.h>
#include "tier1/interface.h"
#include "tier1/utlbuffer.h"
#include "vgui/ilocalize.h"
#include "vtf/vtf.h"
#include "../../src/materialsystem/ishadersystem.h"
#include "../../src/materialsystem/dx11_decal.h"
#include "../../src/studiorender/decal_projection.h"
#include "materialsystem/imesh.h"
#include "shaderapi/ishaderapi.h"
#include "texture_group_names.h"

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

struct RenderModule
{
    const char* name;
    const char* version;
};

using Module = std::unique_ptr<std::remove_pointer_t<HMODULE>, decltype(&FreeLibrary)>;

TEST(DX11Mesh, ImmediateBudgetMatchesActualLocksAndLevelTransitions)
{
    Module library(LoadLibraryA("shaderapidx11.dll"), FreeLibrary);
    ASSERT_NE(library, nullptr);
    auto factory = reinterpret_cast<CreateInterfaceFn>(GetProcAddress(library.get(), CREATEINTERFACE_PROCNAME));
    ASSERT_NE(factory, nullptr);
    auto* api = static_cast<IShaderAPI*>(factory(SHADERAPI_INTERFACE_VERSION, nullptr));
    auto* device = static_cast<IShaderDevice*>(factory(SHADER_DEVICE_INTERFACE_VERSION, nullptr));
    ASSERT_NE(api, nullptr);
    ASSERT_NE(device, nullptr);
    IMesh* ui = api->GetDynamicMesh(nullptr, 0);
    ASSERT_NE(ui, nullptr);
    EXPECT_EQ(DX11::DecalVertexFormat("DecalModulate_dx9"), ui->GetVertexFormat());
    EXPECT_EQ(DX11::DecalVertexFormat("decalmodulate"), ui->GetVertexFormat());
    EXPECT_NE(DX11::DecalVertexFormat("DecalModulate"), VERTEX_FORMAT_UNKNOWN);
    EXPECT_EQ(DX11::DecalVertexFormat("LightmappedGeneric"), VERTEX_FORMAT_UNKNOWN);
    EXPECT_EQ(DX11::DecalVertexFormat("DecalModulate_custom"), VERTEX_FORMAT_UNKNOWN);
    EXPECT_EQ(api->GetCurrentDynamicVBSize(), DYNAMIC_VERTEX_BUFFER_MEMORY);
    for (bool transition : {false, true, false})
    {
        api->DestroyVertexBuffers(transition);
        int budget = transition ? DYNAMIC_VERTEX_BUFFER_MEMORY_SMALL : DYNAMIC_VERTEX_BUFFER_MEMORY;
        EXPECT_EQ(api->GetCurrentDynamicVBSize(), budget);
        EXPECT_EQ(api->GetMaxIndicesToRender(), INDEX_BUFFER_SIZE);
        int vertices = 0, indices = 0;
        api->GetMaxToRender(ui, transition, &vertices, &indices);
        ASSERT_EQ(vertices, budget / 64);
        ASSERT_EQ(indices, INDEX_BUFFER_SIZE);
        EXPECT_EQ(api->GetMaxVerticesToRender(nullptr), vertices);
        for (int delta : {-1, 0, 1})
        {
            MeshDesc_t desc{};
            ui->LockMesh(vertices + delta, indices + delta, desc);
            ASSERT_EQ(desc.m_ActualVertexSize, 64);
            EXPECT_EQ(desc.m_nIndexSize, 1);
            desc.m_pIndices[indices + delta - 1] = 0;
            ui->UnlockMesh(vertices + delta, indices + delta, desc);
            EXPECT_EQ(ui->VertexCount(), vertices + delta);
            EXPECT_EQ(ui->IndexCount(), indices + delta);
        }
    }
    for (auto group : {TEXTURE_GROUP_STATIC_VERTEX_BUFFER_WORLD, TEXTURE_GROUP_STATIC_VERTEX_BUFFER_MODELS})
    {
        auto* mesh = device->CreateStaticMesh(VERTEX_POSITION, group);
        ASSERT_NE(mesh, nullptr);
        MeshDesc_t desc{};
        mesh->LockMesh(3, 0, desc);
        int stride = desc.m_ActualVertexSize;
        mesh->UnlockMesh(3, 0, desc);
        int vertices = 0, indices = 0;
        api->GetMaxToRender(mesh, false, &vertices, &indices);
        EXPECT_EQ(stride, !strcmp(group, TEXTURE_GROUP_STATIC_VERTEX_BUFFER_WORLD) ? 40 : 64);
        if (stride > 0) EXPECT_EQ(vertices, DYNAMIC_VERTEX_BUFFER_MEMORY / stride);
        EXPECT_EQ(indices, INDEX_BUFFER_SIZE);
        device->DestroyStaticMesh(mesh);
    }
}

TEST(DX11Pbr, WorldAndRigidShadersExposeTheSameV1TextureMask)
{
    Module library(LoadLibraryA("stdshader_dx9.dll"), FreeLibrary);
    ASSERT_NE(library, nullptr);
    auto factory = reinterpret_cast<CreateInterfaceFn>(GetProcAddress(library.get(), CREATEINTERFACE_PROCNAME));
    ASSERT_NE(factory, nullptr);
    auto* shaders = static_cast<IShaderDLLInternal*>(factory(SHADER_DLL_INTERFACE_VERSION, nullptr));
    ASSERT_NE(shaders, nullptr);
    for (const char* name : {"LightmappedGeneric", "VertexLitGeneric"})
    {
        SCOPED_TRACE(name);
        IShader* shader = nullptr;
        for (int i = 0; i < shaders->ShaderCount(); ++i)
            if (!_stricmp(shaders->GetShader(i)->GetName(), name))
                shader = shaders->GetShader(i);
        ASSERT_NE(shader, nullptr);
        auto index = [shader](const char* field) {
            for (int i = 0; i < shader->GetParamCount(); ++i)
                if (!_stricmp(shader->GetParamInfo(i).m_pName, field))
                    return i;
            return -1;
        };
        if (!_stricmp(name, "LightmappedGeneric"))
        {
            ASSERT_GE(index("$pbrprobe"), 0);
            EXPECT_EQ(shader->GetParamInfo(index("$pbrprobe")).m_Type, SHADER_PARAM_TYPE_TEXTURE);
        }
        // InitPbr constructs bits 0..3 from the consecutive texture indices.
        const int base = index("$pbrbasecolor");
        ASSERT_GE(base, 0);
        ASSERT_EQ(index("$pbrnormal"), base + 1);
        ASSERT_EQ(index("$pbrorm"), base + 2);
        ASSERT_EQ(index("$pbrroughnessmap"), base + 3);
        for (int i = base; i <= base + 3; ++i)
            EXPECT_EQ(shader->GetParamInfo(i).m_Type, SHADER_PARAM_TYPE_TEXTURE);
        for (const char* scalar : {"$pbrroughness", "$pbrmetallic"})
        {
            ASSERT_GE(index(scalar), 0);
            EXPECT_EQ(shader->GetParamInfo(index(scalar)).m_Type, SHADER_PARAM_TYPE_FLOAT);
        }
        ASSERT_GE(index("$pbrversion"), 0);
        EXPECT_STREQ(shader->GetParamInfo(index("$pbrversion")).m_pDefaultValue, "0");
        ASSERT_GE(index("$dx11pbrstate"), 0);
        EXPECT_TRUE(shader->GetParamInfo(index("$dx11pbrstate")).m_nFlags & SHADER_PARAM_NOT_EDITABLE);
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

#include "materialsystem/dx11_test.h"

TEST(DX11Test, AllHotSwitchStatesSurviveMaterialQueue)
{
    for (unsigned bits = 0; bits < (15u << 5); ++bits)
    {
        auto state = DX11Test::State::Unpack(bits);
        ASSERT_EQ(state.Pack(), bits);
        EXPECT_EQ(state.Reflections(), (bits & 12) == 12);
        state.ibl = true;
        EXPECT_EQ(state.Reflections(), (bits & 4) != 0);
    }
}

TEST(DX11Test, RejectMalformedOrUnsupportedOverrides)
{
    for (auto value : {"", "-1", "01", "1x", "15", "100", " 1", "+1"})
        EXPECT_EQ(DX11Test::Parse(value, 14), -1);
    EXPECT_EQ(DX11Test::Parse("0", 1), 0);
    EXPECT_EQ(DX11Test::Parse("1", 1), 1);
    EXPECT_EQ(DX11Test::Parse("2", 1), -1);
    EXPECT_EQ(DX11Test::Parse("14", 14), 14);
    EXPECT_TRUE(DX11Test::Supported(DX11Quality::Resolve(3, -1, -1, -1, -1, -1, 0)));
    EXPECT_FALSE(DX11Test::Supported(DX11Quality::Resolve(3, -1, -1)));
    EXPECT_FALSE(DX11Test::Supported(DX11Quality::Resolve(3, -1, 0, -1, -1, -1, 0)));
    EXPECT_FALSE(DX11Test::Supported(DX11Quality::Resolve(2, -1, -1, 1, 1, 1, 0)));
}

TEST(DX11Quality, ParityIgnoresEnhancedFlagsAndSceneDebug)
{
    struct Args {
        bool parity;
        bool FindParm(const char *key) const { return parity && !strcmp(key, "-dx11parity"); }
        int ParmValue(const char *key, int) const {
            if (!strcmp(key, "-dx11scene")) return 12;
            if (!strcmp(key, "-dx11quality")) return 3;
            if (!strcmp(key, "-dx11smaa")) return 2;
            return 1;
        }
    };
    const auto base = DX11Quality::ReadLaunch(Args{true});
    EXPECT_TRUE(base.parity);
    EXPECT_EQ(base.quality.preset, 0);
    EXPECT_FALSE(base.quality.pbr || base.quality.ibl || base.quality.gtao || base.quality.ssgi || base.quality.ssr);
    EXPECT_EQ(base.quality.smaa, 0);
    EXPECT_EQ(base.sceneDebug, 0);
    const auto enhanced = DX11Quality::ReadLaunch(Args{false});
    EXPECT_FALSE(enhanced.parity);
    EXPECT_EQ(enhanced.quality.preset, 3);
    EXPECT_TRUE(enhanced.quality.pbr && enhanced.quality.ibl && enhanced.quality.gtao && enhanced.quality.ssgi && enhanced.quality.ssr);
    EXPECT_EQ(enhanced.quality.smaa, 2);
    EXPECT_EQ(enhanced.sceneDebug, 12);
}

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
        EXPECT_EQ(q.smaa, level < 2 ? 0 : (level == 2 ? 1 : 2));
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

TEST(DX11Quality, SmaaIsIndependentOfLightingAndUnknownValuesDisableIt)
{
    for (int mode : {0, 1, 2})
        for (int preset : {0, 1, 2, 3})
            EXPECT_EQ(DX11Quality::Resolve(preset, 0, 0, 0, 0, 0, mode).smaa, mode);
    for (int invalid : {-2, 3, 100})
        EXPECT_EQ(DX11Quality::Resolve(3, -1, -1, -1, -1, -1, invalid).smaa, 0);
}

#include "materialsystem/dx11_world_uv.h"

TEST(WorldDetail, OnlyOrdinaryModulationWithValidParameters)
{
    EXPECT_TRUE(DX11::IsWorldDetail(0, false, false, 4.f, 1.f));
    EXPECT_TRUE(DX11::IsWorldDetail(0, false, false, 2.f, .6f));
    EXPECT_TRUE(DX11::IsWorldDetail(0, false, false, 1.f, 0.f));
    EXPECT_FALSE(DX11::IsWorldDetail(1, false, false, 4.f, 1.f));
    EXPECT_FALSE(DX11::IsWorldDetail(0, true, false, 4.f, 1.f));
    EXPECT_FALSE(DX11::IsWorldDetail(0, false, true, 4.f, 1.f));
    EXPECT_FALSE(DX11::IsWorldDetail(0, false, false, 0.f, 1.f));
    EXPECT_FALSE(DX11::IsWorldDetail(0, false, false, 4.f, -1.f));
    EXPECT_FALSE(DX11::IsWorldDetail(0, false, false, 4.f, 1.5f));
}

TEST(WorldPbr, ResolutionScalePreservesBspTiling)
{
    float m[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
    for (float scale : {1.f, 2.f, 4.f, 8.f})
    {
        m[0] = m[5] = scale;
        ASSERT_TRUE(DX11::IsWorldUvScale(m));
        EXPECT_FLOAT_EQ(128.f / (512.f * scale) * m[0], .25f);
    }
    for (int index : {1, 3, 4, 7, 12})
    {
        m[index] = .5f;
        EXPECT_FALSE(DX11::IsWorldUvScale(m));
        m[index] = 0;
    }
    m[0] = 0;
    EXPECT_FALSE(DX11::IsWorldUvScale(m));
    m[0] = -1;
    EXPECT_FALSE(DX11::IsWorldUvScale(m));
}

#include "materialsystem/dx11_profile.h"
#include <map>
#include <string>

TEST(DX11Profile, RejectsTruncationExtraCommandsAndBrokenDependencies)
{
    DX11Quality::Settings q{};
    EXPECT_FALSE(DX11Quality::Decode(nullptr, 0, q));
    for (const char *bad : {"", "v", "v1 311111", "v1 311111\n+", "v2 311111\n", "v2 3111111\n+", "v1 411111\n",
                            "v1 3111112\n", "v2 3111113\n", "v2 311111X\n", "v2 3111121\n", "v2 3011112\n",
                            "v1 301111\n", "v1 310111\n", "v1 31a111\n"})
        EXPECT_FALSE(DX11Quality::Decode(bad, strlen(bad), q));
    EXPECT_TRUE(DX11Quality::Decode("v1 311111\n", 10, q));
    EXPECT_TRUE(q.ssr);
    EXPECT_EQ(q.smaa, 2);
    EXPECT_TRUE(DX11Quality::Decode("v2 3111112\n", 11, q));
    EXPECT_EQ(q.smaa, 2);
    EXPECT_TRUE(DX11Quality::Decode("v1 211110\n", 10, q));
    EXPECT_EQ(q.smaa, 1);
    EXPECT_TRUE(DX11Quality::Decode("v2 2111100\n", 11, q));
    EXPECT_EQ(q.smaa, 0);
}

TEST(DX11Profile, ExplicitPresetReplacesProfileAndSwitchOverridesOneField)
{
    struct Args {
        std::map<std::string,std::string> values;
        bool FindParm(const char *name) { return values.count(name) != 0; }
        void AppendParm(const char *name, const char *value) { values[name] = value; }
    } args;
    auto q = DX11Quality::Resolve(3,-1,-1);
    args.values["-dx11quality"] = "0";
    DX11Quality::ApplyProfile(args,q);
    EXPECT_EQ(args.values.size(),1u);
    args.values.clear();
    args.values["-dx11pbr"] = "0";
    DX11Quality::ApplyProfile(args,q);
    EXPECT_EQ(args.values.size(),7u);
    EXPECT_EQ(args.values["-dx11pbr"],"0");
    EXPECT_EQ(args.values["-dx11quality"],"3");
    EXPECT_EQ(args.values["-dx11smaa"],"2");
    args.values.clear();
    args.values["-dx11smaa"] = "0";
    DX11Quality::ApplyProfile(args,q);
    EXPECT_EQ(args.values["-dx11smaa"],"0");
    EXPECT_EQ(args.values["-dx11ssr"],"1");
}

TEST(DX11Profile, AtomicRoundTripAndInvalidUpdatePreservesPreviousFile)
{
    char tmp[MAX_PATH], root[MAX_PATH];
    ASSERT_TRUE(GetTempPathA(MAX_PATH,tmp));
    ASSERT_TRUE(GetTempFileNameA(tmp,"dxq",0,root));
    ASSERT_TRUE(DeleteFileA(root));
    ASSERT_TRUE(CreateDirectoryA(root,nullptr));
    const std::string cfg = std::string(root) + "/cfg";
    ASSERT_TRUE(CreateDirectoryA(cfg.c_str(),nullptr));
    auto q = DX11Quality::Resolve(2,1,0,1,0,0,2);
    EXPECT_TRUE(DX11Quality::SaveProfile(root,q));
    q.smaa = 3;
    EXPECT_FALSE(DX11Quality::SaveProfile(root,q));
    q.smaa = 1;
    q.ssr = true;
    EXPECT_FALSE(DX11Quality::SaveProfile(root,q));
    EXPECT_TRUE(DX11Quality::LoadProfile(root,q));
    EXPECT_TRUE(q.pbr && q.gtao && !q.ibl && !q.ssgi && !q.ssr && q.preset == 2 && q.smaa == 2);
    const auto file = cfg + "/dx11_quality.txt";
    HANDLE lock = CreateFileA(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    ASSERT_NE(lock, INVALID_HANDLE_VALUE);
    q.smaa = 0;
    EXPECT_FALSE(DX11Quality::SaveProfile(root,q));
    EXPECT_TRUE(CloseHandle(lock));
    ASSERT_TRUE(DX11Quality::LoadProfile(root,q));
    EXPECT_EQ(q.smaa,2);
    EXPECT_TRUE(DeleteFileA((cfg + "/dx11_quality.txt").c_str()));
    EXPECT_TRUE(RemoveDirectoryA(cfg.c_str()));
    EXPECT_TRUE(RemoveDirectoryA(root));
}

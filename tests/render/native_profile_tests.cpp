#include <gtest/gtest.h>
#include "tier0/icommandline.h"
#include "tier1/KeyValues.h"
#include "vstdlib/ikeyvaluessystem.h"
#include "../../src/materialsystem/shaderapidx11/native_profile.h"
#include "../../src/materialsystem/shaderapidx11/native_support.h"

namespace
{
// Expectations follow the Windows PC branches at 491f7e1, not the SM5 limits.
MaterialAdapterInfo_t Adapter(unsigned vendor, unsigned device = 0x1234)
{
    MaterialAdapterInfo_t gpu{};
    gpu.m_VendorID = vendor;
    gpu.m_DeviceID = device;
    return gpu;
}

constexpr DX11::FormatSupport FullFormats()
{
    return {.bc1Srgb = true, .bgraSrgb = true, .vertexR32 = true, .rgba16 = true,
            .rgba16f = true, .blend16f = true, .blend32f = true, .rgb565 = true,
            .depth16 = true, .depth24 = true};
}

TEST(NativeProfile, Dx10ClassificationUsesLegacyVendorChecks)
{
    for (const unsigned vendor : {VENDORID_NVIDIA, VENDORID_ATI})
    {
        SCOPED_TRACE(vendor);
        const auto caps = DX11::MaterialProfile(Adapter(vendor), FullFormats(), {});
        EXPECT_TRUE(caps.m_bDX10Card);
        EXPECT_TRUE(caps.m_bDX10Blending);
        EXPECT_TRUE(caps.m_bFogColorAlwaysLinearSpace);
        EXPECT_TRUE(caps.m_bFogColorSpecifiedInLinearSpace);
        EXPECT_EQ(caps.m_nMinDXSupportLevel, 92);
        EXPECT_EQ(caps.m_nDXSupportLevel, 100);
        EXPECT_EQ(caps.m_nMaxDXSupportLevel, 100);
        EXPECT_EQ(caps.m_NumPixelShaderConstants, 224);
        EXPECT_EQ(caps.m_nVertexTextureCount, 4);
        EXPECT_EQ(caps.m_nMaxVertexTextureDimension, 4096);
        EXPECT_FALSE(caps.m_bSupportsNormalMapCompression);
        EXPECT_FALSE(caps.m_bSupportsBorderColor);
    }
    auto formats = FullFormats();
    formats.blend32f = false;
    const auto nv = DX11::MaterialProfile(Adapter(VENDORID_NVIDIA), formats, {});
    EXPECT_FALSE(nv.m_bDX10Card);
    EXPECT_TRUE(nv.m_bFogColorSpecifiedInLinearSpace);
    EXPECT_FALSE(nv.m_bFogColorAlwaysLinearSpace);
    EXPECT_EQ(nv.m_nMaxDXSupportLevel, 95);
    EXPECT_TRUE(DX11::MaterialProfile(Adapter(VENDORID_ATI), formats, {}).m_bDX10Card);

    const auto other = DX11::MaterialProfile(Adapter(0x1234), FullFormats(), {});
    EXPECT_EQ(other.m_nMinDXSupportLevel, 90);
    EXPECT_EQ(other.m_nMaxDXSupportLevel, 95);
    EXPECT_FALSE(other.m_bSupportsShadowDepthTextures);
    EXPECT_EQ(other.m_ShadowDepthTextureFormat, IMAGE_FORMAT_UNKNOWN);
}

TEST(NativeProfile, IntelBlendingRangesDoNotEnableShaderModelThree)
{
    for (unsigned id : {0x0041, 0x0042, 0x2500, 0x2501, 0x29A1, 0x29A2, 0x2A43, 0x2A44})
    {
        SCOPED_TRACE(id);
        const auto caps = DX11::MaterialProfile(Adapter(VENDORID_INTEL, id), FullFormats(), {.hdrLevel = 3});
        const bool blending = id == 0x0042 || id == 0x2500 || id == 0x29A2 || id == 0x2A43;
        EXPECT_EQ(bool(caps.m_bDX10Blending), blending);
        EXPECT_EQ(bool(caps.m_bFogColorAlwaysLinearSpace), blending);
        EXPECT_FALSE(caps.m_bDX10Card);
        EXPECT_FALSE(caps.m_SupportsShaderModel_3_0);
        EXPECT_TRUE(caps.m_SupportsPixelShaders_2_b);
        EXPECT_EQ(caps.m_NumPixelShaderConstants, 32);
        EXPECT_EQ(caps.m_nMaxDXSupportLevel, 92);
        EXPECT_EQ(caps.m_MaxHDRType, HDR_TYPE_INTEGER);
        EXPECT_EQ(caps.m_HDRType, HDR_TYPE_INTEGER);
        EXPECT_FALSE(caps.m_bSupportsShadowDepthTextures);
    }
}

TEST(NativeProfile, HdrSelectionIsSeparateFromMaximumAndRuntimeEnable)
{
    const auto gpu = Adapter(VENDORID_NVIDIA);
    for (int level : {0, 1, 2, 3, 4})
    {
        SCOPED_TRACE(level);
        const auto caps = DX11::MaterialProfile(gpu, FullFormats(), {.hdrLevel = level});
        EXPECT_EQ(caps.m_MaxHDRType, HDR_TYPE_FLOAT);
        EXPECT_EQ(caps.m_HDRType, level == 3 ? HDR_TYPE_FLOAT : HDR_TYPE_INTEGER);
    }
    auto formats = FullFormats();
    formats.rgba16 = formats.blend16f = false;
    EXPECT_EQ(DX11::MaterialProfile(gpu, formats, {.hdrLevel = 3}).m_MaxHDRType, HDR_TYPE_INTEGER);
    formats.rgba16f = false;
    EXPECT_EQ(DX11::MaterialProfile(gpu, formats, {}).m_HDRType, HDR_TYPE_NONE);
    for (auto field : {&DX11::FormatSupport::bc1Srgb, &DX11::FormatSupport::bgraSrgb})
    {
        formats = FullFormats();
        formats.*field = false;
        EXPECT_EQ(DX11::MaterialProfile(gpu, formats, {.hdrLevel = 3}).m_MaxHDRType, HDR_TYPE_NONE);
    }
}

TEST(NativeProfile, ShadowDepthPrefers16ExceptInToolsAndFallsBackToAvailableFormat)
{
    for (const unsigned vendor : {VENDORID_NVIDIA, VENDORID_ATI})
    {
        SCOPED_TRACE(vendor);
        const auto gpu = Adapter(vendor);
        auto formats = FullFormats();
        const auto game = DX11::MaterialProfile(gpu, formats, {});
        EXPECT_TRUE(game.m_bSupportsShadowDepthTextures);
        EXPECT_FALSE(game.m_bSupportsFetch4);
        EXPECT_EQ(game.m_ShadowDepthTextureFormat, IMAGE_FORMAT_NV_DST16);
        EXPECT_EQ(DX11::MaterialProfile(gpu, formats, {.tools = true}).m_ShadowDepthTextureFormat,
                  IMAGE_FORMAT_NV_DST24);
        formats.depth24 = false;
        EXPECT_EQ(DX11::MaterialProfile(gpu, formats, {.tools = true}).m_ShadowDepthTextureFormat,
                  IMAGE_FORMAT_NV_DST16);
        formats.depth16 = false;
        EXPECT_FALSE(DX11::MaterialProfile(gpu, formats, {}).m_bSupportsShadowDepthTextures);
        formats.depth24 = true;
        EXPECT_EQ(DX11::MaterialProfile(gpu, formats, {}).m_ShadowDepthTextureFormat, IMAGE_FORMAT_NV_DST24);
    }
}

TEST(NativeProfile, CommandLineOptionsRestrictMaterialInputs)
{
    auto formats = FullFormats();
    formats.vertexR32 = false;
    const auto caps = DX11::MaterialProfile(Adapter(VENDORID_NVIDIA), formats,
        {.hdrLevel = 3, .noSrgb = true, .noUserClip = true, .softwareTL = true,
         .disableCompression = true, .disableStaticFlow = true});
    EXPECT_FALSE(caps.m_SupportsSRGB);
    EXPECT_EQ(caps.m_HDRType, HDR_TYPE_NONE);
    EXPECT_FALSE(caps.m_bDX10Card);
    EXPECT_FALSE(caps.m_bFogColorSpecifiedInLinearSpace);
    EXPECT_EQ(caps.m_nDXSupportLevel, 95);
    EXPECT_EQ(caps.m_MaxUserClipPlanes, 0);
    EXPECT_TRUE(caps.m_UseFastClipping);
    EXPECT_TRUE(caps.m_bSoftwareVertexProcessing);
    EXPECT_EQ(caps.m_MaxNumLights, 2);
    EXPECT_EQ(caps.m_NumVertexShaderConstants, 256);
    EXPECT_EQ(caps.m_MaxVertexShaderBlendMatrices, 53);
    EXPECT_EQ(caps.m_SupportsCompressedVertices, VERTEX_COMPRESSION_NONE);
    EXPECT_FALSE(caps.m_bSupportsStaticControlFlow);
    EXPECT_EQ(caps.m_nVertexTextureCount, 0);
    EXPECT_EQ(caps.m_nMaxVertexTextureDimension, 0);
}

TEST(NativeProfile, AtiWithoutDx10BlendingUsesFetch4OnlyWhenDepth24IsAvailable)
{
    auto formats = FullFormats();
    const auto gpu = Adapter(VENDORID_ATI);
    const DX11::ProfileOptions options{.noSrgb = true};
    const auto game = DX11::MaterialProfile(gpu, formats, options);
    EXPECT_EQ(game.m_ShadowDepthTextureFormat, IMAGE_FORMAT_ATI_DST16);
    EXPECT_TRUE(game.m_bSupportsFetch4);
    EXPECT_EQ(game.m_NullTextureFormat, IMAGE_FORMAT_RGB565);
    formats.depth24 = formats.rgb565 = false;
    const auto limited = DX11::MaterialProfile(gpu, formats, options);
    EXPECT_EQ(limited.m_ShadowDepthTextureFormat, IMAGE_FORMAT_ATI_DST16);
    EXPECT_FALSE(limited.m_bSupportsFetch4);
    EXPECT_EQ(limited.m_NullTextureFormat, IMAGE_FORMAT_ARGB8888);
}

TEST(NativeProfile, EmulatedGlLimitsShaderFeaturesIndependentlyOfFogAndBlending)
{
    const DX11::ProfileOptions options{.hdrLevel = 3, .disableStaticFlow = true, .emulateGL = true};
    const auto nv = DX11::MaterialProfile(Adapter(VENDORID_NVIDIA), FullFormats(), options);
    EXPECT_TRUE(nv.m_bDX10Card);
    EXPECT_TRUE(nv.m_bFogColorAlwaysLinearSpace);
    EXPECT_FALSE(nv.m_SupportsShaderModel_3_0);
    EXPECT_FALSE(nv.m_bSupportsVertexTextures);
    EXPECT_FALSE(nv.m_bSupportsShadowDepthTextures);
    EXPECT_EQ(nv.m_nVertexTextureCount, 0);
    EXPECT_EQ(nv.m_MaxNumLights, 2);
    EXPECT_EQ(nv.m_nMinDXSupportLevel, 90);
    EXPECT_EQ(nv.m_nMaxDXSupportLevel, 92);
    EXPECT_EQ(nv.m_HDRType, HDR_TYPE_INTEGER);
    for (unsigned id : {0x009d, 0x0391, 0x0395})
    {
        const auto old = DX11::MaterialProfile(Adapter(VENDORID_NVIDIA, id), FullFormats(), options);
        EXPECT_TRUE(old.m_bFogColorSpecifiedInLinearSpace);
        EXPECT_FALSE(old.m_bFogColorAlwaysLinearSpace);
    }
    for (unsigned id : {0x7108, 0x7109, 0x7291, 0x7292})
    {
        const auto ati = DX11::MaterialProfile(Adapter(VENDORID_ATI, id), FullFormats(), options);
        EXPECT_EQ(bool(ati.m_bDX10Blending), id == 0x7108 || id == 0x7292);
    }
    const auto unknown = DX11::MaterialProfile(Adapter(1), FullFormats(), options);
    EXPECT_FALSE(unknown.m_bFogColorSpecifiedInLinearSpace);
    EXPECT_TRUE(unknown.m_bFogColorAlwaysLinearSpace);
}

TEST(NativeProfile, ModeUsesPreferredLevelAndClampsOnlyTheUpperBoundBeforeRounding)
{
    auto gpu = Adapter(VENDORID_NVIDIA);
    gpu.m_nMinDXSupportLevel = 92;
    gpu.m_nDXSupportLevel = 95;
    gpu.m_nMaxDXSupportLevel = 100;
    struct Case { int requested, expected; };
    constexpr Case cases[] = {{0, 95}, {89, 90}, {91, 90}, {92, 92}, {94, 92},
                              {95, 95}, {99, 95}, {100, 100}, {110, 100}};
    for (const auto& item : cases)
        EXPECT_EQ(DX11::ModeLevel(gpu, item.requested), item.expected) << item.requested;
    gpu.m_nMaxDXSupportLevel = 94;
    EXPECT_EQ(DX11::ModeLevel(gpu, 0), 92);
    EXPECT_EQ(DX11::ModeLevel(gpu, 100), 92);
}

class NativeSupport : public ::testing::Test
{
protected:
    void SetUp() override
    {
        // tier0 and vstdlib supply singletons. Do not require a mounted game,
        // replace the process command line or construct KeyValues before SetUp.
        ASSERT_NE(KeyValuesSystem(), nullptr);
        ASSERT_NE(CommandLine(), nullptr);
    }

    static KeyValues* Card(KeyValues* root, const char* first, const char* last)
    {
        auto* card = root->CreateNewKey();
        card->SetString("VendorID", "0x10DE");
        card->SetString("MinDeviceID", first);
        card->SetString("MaxDeviceID", last);
        return card;
    }
};

TEST_F(NativeSupport, FirstMatchingHexRangeWinsAndInvalidMinimumIsIgnored)
{
    KeyValues::AutoDelete root("dxsupport");
    Card(root, "1235", "FFFF")->SetInt("setting.DXLevel", 90);
    auto* first = Card(root, "1234", "1234");
    first->SetInt("setting.MaxDXLevel", 95);
    first->SetInt("setting.MinDXLevel", 100);
    Card(root, "0", "ffff")->SetInt("setting.DXLevel", 92);
    auto gpu = Adapter(VENDORID_NVIDIA);
    gpu.m_nMinDXSupportLevel = 90;
    gpu.m_nMaxDXSupportLevel = gpu.m_nDXSupportLevel = 100;
    DX11::ApplyAdapterLevels(root, gpu);
    EXPECT_EQ(gpu.m_nMinDXSupportLevel, 90);
    EXPECT_EQ(gpu.m_nMaxDXSupportLevel, 95);
    EXPECT_EQ(gpu.m_nDXSupportLevel, 95);
    first->SetInt("setting.MinDXLevel", 92);
    first->SetInt("setting.DXLevel", 92);
    DX11::ApplyAdapterLevels(root, gpu);
    EXPECT_EQ(gpu.m_nMinDXSupportLevel, 92);
    EXPECT_EQ(gpu.m_nDXSupportLevel, 92);
}

TEST_F(NativeSupport, DisabledConfigDoesNotRewriteDefaults)
{
    auto caps = DX11::MaterialProfile(Adapter(VENDORID_NVIDIA), FullFormats(), {});
    caps.m_nDXSupportLevel = 95;
    caps.m_bPreferZPrepass = true;
    DX11::ApplyAdapterLevels(nullptr, caps);
    DX11::ApplyHardwareOverrides(nullptr, caps, 100);
    EXPECT_EQ(caps.m_nDXSupportLevel, 95);
    EXPECT_EQ(caps.m_nMaxDXSupportLevel, 100);
    EXPECT_TRUE(caps.m_bPreferZPrepass);
}

TEST_F(NativeSupport, VendorLevelOverridesOnlyCatchAllCards)
{
    for (int range : {0, 1, 2})
    {
        SCOPED_TRACE(range);
        KeyValues::AutoDelete root("dxsupport");
        auto* level = root->CreateNewKey();
        level->SetInt("name", 100);
        level->SetInt("setting.PreferZPrepass", 1);
        level->SetInt("setting.CentroidHack", 1);
        auto* vendor = root->CreateNewKey();
        vendor->SetInt("name", 100);
        vendor->SetString("VendorID", "10de");
        vendor->SetInt("setting.Unsupported", 1);
        vendor->SetInt("setting.PreferZPrepass", 1);
        if (range != 0)
        {
            auto* card = range == 1 ? Card(root, "1200", "12FF") : Card(root, "0000", "FFFF");
            card->SetInt("setting.PreferZPrepass", 0);
            card->SetInt("setting.CentroidHack", -1);
        }
        HardwareCaps_t caps{};
        static_cast<MaterialAdapterInfo_t&>(caps) = Adapter(VENDORID_NVIDIA);
        DX11::ApplyHardwareOverrides(root, caps, 100);
        EXPECT_TRUE(caps.m_bNeedsATICentroidHack);
        EXPECT_EQ(bool(caps.m_bPreferZPrepass), range != 1);
        EXPECT_EQ(bool(caps.m_bUnsupported), range == 2);
    }
}

TEST_F(NativeSupport, FirstLevelMatchCanItselfBeVendorSpecific)
{
    KeyValues::AutoDelete root("dxsupport");
    auto* first = root->CreateNewKey();
    first->SetInt("name", 95);
    first->SetString("VendorID", "1002");
    first->SetInt("setting.DisableShaderOptimizations", 1);
    auto* later = root->CreateNewKey();
    later->SetInt("name", 95);
    later->SetInt("setting.PreferHardwareSync", 1);
    HardwareCaps_t caps{};
    static_cast<MaterialAdapterInfo_t&>(caps) = Adapter(VENDORID_NVIDIA);
    DX11::ApplyHardwareOverrides(root, caps, 95);
    EXPECT_TRUE(caps.m_bDisableShaderOptimizations);
    EXPECT_FALSE(caps.m_bPreferHardwareSync);
}
}

// Windows x64 material decisions from 491f7e1, shaderdevicedx8.cpp.
// Native limits above the old shader ABI are deliberately not exposed to it.
#include "native_profile.h"
#include "materialsystem/ishader.h"

namespace DX11
{
int ModeLevel( const MaterialAdapterInfo_t &gpu, int requested )
{
    int level = requested ? requested : gpu.m_nDXSupportLevel;
    if ( level > gpu.m_nMaxDXSupportLevel ) level = gpu.m_nMaxDXSupportLevel;
    return level < 92 ? 90 : level < 95 ? 92 : level < 100 ? 95 : 100;
}

HardwareCaps_t MaterialProfile( const MaterialAdapterInfo_t &gpu, const FormatSupport &f, const ProfileOptions &options )
{
    HardwareCaps_t caps{};
    static_cast<MaterialAdapterInfo_t &>( caps ) = gpu;
    const bool intel = gpu.m_VendorID == VENDORID_INTEL;
    const bool nvidia = gpu.m_VendorID == VENDORID_NVIDIA;
    const bool ati = gpu.m_VendorID == VENDORID_ATI;
    const bool sm3 = !intel && !options.emulateGL;
    const bool srgb = !options.noSrgb && f.bc1Srgb && f.bgraSrgb;
    caps.m_bDeviceOk = true;
    caps.m_nMaxViewports = 1;
    caps.m_PreferDynamicTextures = true;
    caps.m_bScissorSupported = true;
    caps.m_SupportsPixelShaders_2_b = true;
    caps.m_SupportsShaderModel_3_0 = sm3;
    caps.m_SupportsMipmappedCubemaps = true;
    caps.m_bSoftwareVertexProcessing = options.softwareTL;
    caps.m_bSupportsStaticControlFlow = !options.disableStaticFlow;
    caps.m_NumSamplers = 16;
    caps.m_SupportsCompressedTextures = COMPRESSED_TEXTURES_ON;
    caps.m_SupportsCompressedVertices = options.disableCompression ? VERTEX_COMPRESSION_NONE : VERTEX_COMPRESSION_ON;
    caps.m_bSupportsAnisotropicFiltering = caps.m_bSupportsMagAnisotropicFiltering = true;
    caps.m_nMaxAnisotropy = 16;
    caps.m_NumVertexShaderConstants = 256;
    caps.m_NumPixelShaderConstants = sm3 ? 224 : 32;
    caps.m_NumBooleanVertexShaderConstants = caps.m_NumIntegerVertexShaderConstants = 16;
    caps.m_NumBooleanPixelShaderConstants = caps.m_NumIntegerPixelShaderConstants = 16;
    caps.m_MaxNumLights = options.softwareTL || ( options.emulateGL && options.disableStaticFlow ) ? 2 : MAX_NUM_LIGHTS;
    caps.m_MaxTextureWidth = caps.m_MaxTextureHeight = caps.m_MaxTextureAspectRatio = 16384;
    caps.m_MaxTextureDepth = 2048;
    caps.m_MaxPrimitiveCount = 0xfffff;
    // This legacy capability requests a draw per D3D9 managed texture.
    // D3D11 creates GPU resources directly, including output-only targets.
    caps.m_bPreferTexturesInHWMemory = false;
    caps.m_bPreferHardwareSync = true;
    caps.m_ZBiasAndSlopeScaledDepthBiasSupported = true;
    caps.m_MaxUserClipPlanes = options.noUserClip ? 0 : MAXUSERCLIPPLANES;
    caps.m_UseFastClipping = options.noUserClip;
    caps.m_CanDoSRGBReadFromRTs = true;
    caps.m_SupportsSRGB = srgb;
    caps.m_bSupportsVertexTextures = f.vertexR32 && !options.emulateGL;
    caps.m_nVertexTextureCount = caps.m_bSupportsVertexTextures ? 4 : 0;
    caps.m_nMaxVertexTextureDimension = caps.m_bSupportsVertexTextures ? 4096 : 0;
    caps.m_bSupportsFloat32RenderTargets = f.blend32f;
    // FL11 implements both SM3 instruction budgets above the legacy ATI thresholds.
    caps.m_MaxVertexShader30InstructionSlots = caps.m_MaxPixelShader30InstructionSlots = sm3 ? 32768 : 0;
    const unsigned id = gpu.m_DeviceID;
    const bool unknownGL = options.emulateGL && gpu.m_VendorID <= 1;
    const bool nvDx10 = options.emulateGL ? id != 0x009d && ( id < 0x0391 || id > 0x0395 ) : f.blend32f;
    const bool atiDx10 = options.emulateGL ? id < 0x7109 || id > 0x7291 : sm3;
    caps.m_bDX10Card = unknownGL || ( srgb && ( ( nvidia && nvDx10 ) || ( ati && atiDx10 ) ) );
    const bool intelBlend = intel && ( ( id >= 0x29a2 && id <= 0x2a43 ) || ( id >= 0x42 && id <= 0x2500 ) );
    caps.m_bDX10Blending = caps.m_bDX10Card || ( srgb && intelBlend );
    caps.m_bFogColorSpecifiedInLinearSpace = ( nvidia && srgb ) || ( !unknownGL && caps.m_bDX10Blending );
    caps.m_bFogColorAlwaysLinearSpace = caps.m_bDX10Blending;
    const bool integerHDR = srgb && ( f.rgba16 || f.rgba16f );
    const bool floatHDR = srgb && sm3 && f.rgba16f && f.blend16f;
    caps.m_MaxHDRType = floatHDR ? HDR_TYPE_FLOAT : integerHDR ? HDR_TYPE_INTEGER : HDR_TYPE_NONE;
    caps.m_HDRType = floatHDR && options.hdrLevel == 3 ? HDR_TYPE_FLOAT : integerHDR ? HDR_TYPE_INTEGER : HDR_TYPE_NONE;
    caps.m_bSupportsStreamOffset = true;
    caps.m_flMaxGammaControlPoint = 65535.0f;
    caps.m_nGammaControlPointCount = 256;
    caps.m_nMinDXSupportLevel = caps.m_bDX10Card && !options.emulateGL ? 92 : 90;
    caps.m_nMaxDXSupportLevel = caps.m_bDX10Card && !options.emulateGL ? 100 : sm3 ? 95 : 92;
    caps.m_nDXSupportLevel = caps.m_nMaxDXSupportLevel;
    const int matrices = ( caps.m_NumVertexShaderConstants - VERTEX_SHADER_MODEL ) / 3;
    caps.m_MaxVertexShaderBlendMatrices = matrices < NUM_MODEL_TRANSFORMS ? matrices : NUM_MODEL_TRANSFORMS;
    caps.m_bSupportsAlphaToCoverage = nvidia || ati;
    caps.m_MaxSimultaneousRenderTargets = 4;
    const bool pcf = ( nvidia && sm3 ) || ( ati && caps.m_bDX10Card );
    caps.m_NullTextureFormat = pcf ? IMAGE_FORMAT_NV_NULL : f.rgb565 ? IMAGE_FORMAT_RGB565 : IMAGE_FORMAT_ARGB8888;
    caps.m_ShadowDepthTextureFormat = IMAGE_FORMAT_UNKNOWN;
    if ( ( pcf || ati ) && ( f.depth16 || f.depth24 ) )
    {
        const bool use24 = f.depth24 && ( options.tools || !f.depth16 );
        caps.m_bSupportsShadowDepthTextures = true;
        caps.m_bSupportsFetch4 = !pcf && f.depth24;
        caps.m_ShadowDepthTextureFormat = pcf ? ( use24 ? IMAGE_FORMAT_NV_DST24 : IMAGE_FORMAT_NV_DST16 )
                                             : ( use24 ? IMAGE_FORMAT_ATI_DST24 : IMAGE_FORMAT_ATI_DST16 );
    }
    return caps;
}
}

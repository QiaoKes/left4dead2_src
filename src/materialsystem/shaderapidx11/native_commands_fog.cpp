// Frozen PC fog, tone mapping and flashlight state, 491f7e1 shaderapidx8.cpp:
// 1388-1466,5619,6196-6627,7075-7166,13170-13360,13425-13471.
#include "native_device_base.h"
#include "../shaderapidx9/hardwareconfig.h"
#include "materialsystem/ishader.h"
#include "materialsystem/materialsystem_config.h"
#include "shaderapi/ishaderutil.h"
#include "../stdshaders/common_hlsl_cpp_consts.h"
#include "tier1/convar.h"
#include <cfloat>
#include <cmath>

extern IShaderUtil *g_pShaderUtil;
namespace DX11
{
namespace
{
ConVar flashlightBrightness( "r_flashlightbrightness", "0.25", FCVAR_CHEAT );
ConVar fogMaxBrightness( "fog_max_brightness_after_tonemapping", "1.0" );

float DepthRange()
{
    return g_pHardwareConfig->GetHDRType() == HDR_TYPE_FLOAT ? 8192.f : 192.f;
}

void FogParams( const CommandFog &fog, ShaderFogMode_t mode, bool vertex, float *values )
{
    const bool inverted = vertex && g_pHardwareConfig->GetDXSupportLevel() <= 90;
    if ( fog.mode == MATERIAL_FOG_NONE || mode == SHADER_FOGMODE_DISABLED )
    {
        values[0] = values[2] = inverted ? 1.f : 0.f;
        values[1] = -FLT_MAX;
        values[3] = 0.f;
        return;
    }
    const float inverse = fog.end != fog.start ? 1.f / ( fog.end - fog.start ) : 1.f;
    const float density = clamp( fog.density, 0.f, 1.f );
    values[0] = inverted ? inverse * fog.end : 1.f - inverse * fog.end;
    values[1] = vertex ? 0.f : fog.z;
    values[2] = inverted ? 1.f - density : density;
    values[3] = inverse;
}
}

void NativeDeviceBase::SetFogZ( float value )
{
    m_fog.z = value;
    SetMatrixFogZ( value );
}

void NativeDeviceBase::SceneFogColor3ub( unsigned char r, unsigned char g, unsigned char b )
{
    m_fog.color[0] = r;
    m_fog.color[1] = g;
    m_fog.color[2] = b;
}

void NativeDeviceBase::GetSceneFogColor( unsigned char *rgb )
{
    std::memcpy( rgb, m_fog.color, sizeof m_fog.color );
}

void NativeDeviceBase::GetFogDistances( float *start, float *end, float *z )
{
    if ( start ) *start = m_fog.start;
    if ( end ) *end = m_fog.end;
    if ( z ) *z = m_fog.z;
}

void NativeDeviceBase::GetWaterFogDistances( float *start, float *end )
{
    if ( start ) *start = m_fog.waterStart;
    if ( end ) *end = m_fog.waterEnd;
}

void NativeDeviceBase::SetDepthFeatheringPixelShaderConstant( int reg, float scale )
{
    const float params[]{ DepthRange() / scale, 0.f, 0.f, 0.f };
    SetPixelShaderConstant( reg, params );
}

void NativeDeviceBase::SetPixelShaderFogParams( int reg )
{
    m_fog.delayed = reg;
    const auto *snapshot = RenderContext().FindSnapshot( RenderContext().CurrentSnapshot() );
    float params[4];
    FogParams( m_fog, snapshot ? snapshot->fog : SHADER_FOGMODE_DISABLED, false, params );
    SetPixelShaderConstant( reg, params );
}

void NativeDeviceBase::SetToneMappingScaleLinear( const Vector &scale )
{
    const auto hdr = g_pHardwareConfig->GetHDRType();
    const float x = hdr == HDR_TYPE_NONE ? 1.f : scale.x;
    m_fog.tone.Init( x, g_pHardwareConfig->GetLightMapScaleFactor(), hdr == HDR_TYPE_INTEGER ? 16.f : 1.f,
                     LinearToGammaFullRange( x ) );
    SetPixelShaderConstant( TONE_MAPPING_SCALE_PSH_CONSTANT, m_fog.tone.Base() );
    if ( hdr == HDR_TYPE_INTEGER ) ApplyCommandFog();
}

void NativeDeviceBase::ApplyCommandFog()
{
    const auto *snapshot = RenderContext().FindSnapshot( RenderContext().CurrentSnapshot() );
    if ( !snapshot ) return;
    const bool fixed = g_pHardwareConfig->GetDXSupportLevel() <= 90 && m_fog.mode != MATERIAL_FOG_LINEAR_BELOW_FOG_Z;
    if ( fixed || ( snapshot->vertexFog && m_fog.mode != MATERIAL_FOG_LINEAR_BELOW_FOG_Z ) )
    {
        float params[4];
        FogParams( m_fog, snapshot->fog, true, params );
        SetVertexShaderConstant( VERTEX_SHADER_FOG_PARAMS, params );
    }
    if ( m_fog.delayed != -1 ) SetPixelShaderFogParams( m_fog.delayed );
    // SM5 emulates the DX90 fixed-function fog blend in the pixel shader.
    // Both paths therefore need the current fog color in c29.
    if ( snapshot->fog == SHADER_FOGMODE_DISABLED || m_fog.mode == MATERIAL_FOG_NONE ) return;
    float color[]{ 0.f, 0.f, 0.f, 1.f / DepthRange() };
    if ( snapshot->fog == SHADER_FOGMODE_WHITE ) color[0] = color[1] = color[2] = 1.f;
    else if ( snapshot->fog != SHADER_FOGMODE_BLACK )
    {
        const bool tone = !snapshot->disableFogGamma && g_pHardwareConfig->GetHDRType() == HDR_TYPE_INTEGER;
        for ( int i = 0; i < 3; ++i )
        {
            const float value = ( snapshot->fog == SHADER_FOGMODE_FOGCOLOR ? m_fog.color[i] : 128 ) * ( 1.f / 255.f );
            color[i] = snapshot->srgbWrite ? SrgbGammaToLinear( value ) : value;
            if ( tone ) color[i] *= m_fog.tone.x;
        }
        if ( tone )
        {
            const float brightness = float( color[0] * .2125 + color[1] * .7154 + color[2] * .0721 );
            const float maxBrightness = fogMaxBrightness.GetFloat();
            if ( brightness >= maxBrightness )
                for ( int i = 0; i < 3; ++i ) color[i] *= maxBrightness / brightness;
        }
    }
    SetPixelShaderConstant( LINEAR_FOG_COLOR, color );
}

bool NativeDeviceBase::InFlashlightMode() const { return g_pShaderUtil->InFlashlightMode(); }

void NativeDeviceBase::SetFlashlightState( const FlashlightState_t &state, const VMatrix &matrix )
{
    SetFlashlightStateEx( state, matrix, nullptr );
}

void NativeDeviceBase::SetFlashlightStateEx( const FlashlightState_t &state, const VMatrix &matrix, ITexture *depth )
{
    m_commandFlashlight = state;
    m_flashlightMatrix = matrix;
    m_flashlightDepth = depth;
    if ( g_pHardwareConfig->GetDXSupportLevel() < 92 )
    {
        m_commandFlashlight.m_bEnableShadows = false;
        m_flashlightDepth = nullptr;
    }
    m_flashlightScale = g_pHardwareConfig->GetHDREnabled() ? flashlightBrightness.GetFloat() : 2.f;
    m_flashlightValid = true;
    if ( state.m_bUberlight && g_pHardwareConfig->HasFastVertexTextures() )
    {
        QAngle angles;
        QuaternionAngles( state.m_quatOrientation, angles );
        VMatrix inverse, worldToLight;
        inverse.SetupMatrixOrgAngles( state.m_vecLightOrigin, angles );
        m_flashlightValid = MatrixInverseGeneral( inverse, worldToLight );
        if ( m_flashlightValid ) m_uberlight.Update( state.m_uberlightState, worldToLight.Base() );
    }
}

const FlashlightState_t &NativeDeviceBase::GetFlashlightState( VMatrix &matrix ) const
{
    matrix = m_flashlightMatrix;
    return m_commandFlashlight;
}

const FlashlightState_t &NativeDeviceBase::GetFlashlightStateEx( VMatrix &matrix, ITexture **depth ) const
{
    *depth = m_flashlightDepth;
    return GetFlashlightState( matrix );
}

void NativeDeviceBase::GetFlashlightShaderInfo( bool *shadows, bool *uber ) const
{
    *shadows = m_commandFlashlight.m_bEnableShadows && m_flashlightDepth;
    *uber = m_commandFlashlight.m_bUberlight;
}

bool NativeDeviceBase::FlashlightCommand( int op, CommandReader &stream )
{
    if ( !m_flashlightValid ) return false;
    const auto &state = m_commandFlashlight;
    if ( op == CBCMD_SET_VERTEX_SHADER_FLASHLIGHT_STATE )
    {
        SetVertexShaderConstant( stream.Read<int>(), m_flashlightMatrix.Base(), 4 );
        return !RenderContext().PassState().bindingFailed;
    }
    if ( op == CBCMD_SET_PIXEL_SHADER_UBERLIGHT_STATE )
    {
        // Ordinary PC flashlight passes also emit this opcode at DXLevel > 92.
        m_uberlight.Upload( stream, [this]( int reg, const float *values, int count ) {
            SetPixelShaderConstant( reg, values, count );
        } );
        return !RenderContext().PassState().bindingFailed;
    }
    const auto slots = stream.Read<PixelFlashlightCommand>();
    if ( !state.m_pSpotlightTexture ) return false;
    const auto texture = g_pShaderUtil->GetShaderAPITextureBindHandle( state.m_pSpotlightTexture, state.m_nSpotlightTextureFrame, 0 );
    if ( !texture ) return false;
    BindTexture( Sampler_t( slots.lightSampler ), texture );
    const float atten[]{ state.m_fConstantAtten, state.m_fLinearAtten, state.m_fQuadraticAtten, state.m_FarZAtten };
    const auto &p = state.m_vecLightOrigin;
    const float pos[]{ p.x, p.y, p.z, state.m_FarZ };
    SetPixelShaderConstant( slots.attenuation, atten );
    SetPixelShaderConstant( slots.origin, pos );
    float color[]{ 0.f, 0.f, 0.f, slots.noLambert ? 2.f : 0.f };
    const bool srgb = g_pHardwareConfig->UsesSRGBCorrectBlending();
    for ( int i = 0; i < 3; ++i )
    {
        color[i] = m_flashlightScale * state.m_Color[i];
        if ( srgb || slots.singlePass ) color[i] *= 2.5f;
    }
    SetPixelShaderConstant( slots.color, color );
    if ( slots.worldToTexture >= 0 ) SetPixelShaderConstant( slots.worldToTexture, m_flashlightMatrix.Base(), 4 );
    BindStandardTexture( Sampler_t( slots.noiseSampler ), TEXTURE_SHADOW_NOISE_2D );
    if ( m_flashlightDepth && state.m_bEnableShadows && g_pShaderUtil->GetConfig().ShadowDepthTexture() )
    {
        const auto depth = g_pShaderUtil->GetShaderAPITextureBindHandle( m_flashlightDepth, 0, 0 );
        if ( !depth ) return false;
        BindTexture( Sampler_t( slots.depthSampler ), depth );
        const int seed = int( std::fmod( state.m_flShadowJitterSeed, 1.f ) * 128 * 128 );
        const float tweaks[]{ state.m_flShadowFilterSize / 1024.f, state.m_flShadowAtten * ( srgb ? .1f : 1.f ),
                              ( seed / 128 ) / 128.f, ( seed % 128 ) / 128.f };
        SetPixelShaderConstant( slots.depthTweak, tweaks );
        int w, h, tw, th;
        GetBackBufferDimensions( w, h );
        GetStandardTextureDimensions( &tw, &th, TEXTURE_SHADOW_NOISE_2D );
        if ( !tw || !th ) return false;
        const float scale[]{ float( w ) / tw, float( h ) / th, 0.f, 0.f };
        SetPixelShaderConstant( slots.screenScale, scale );
    }
    else BindStandardTexture( Sampler_t( slots.depthSampler ), TEXTURE_WHITE );
    return !RenderContext().PassState().bindingFailed;
}
}

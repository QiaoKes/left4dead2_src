// PC stream layouts from 491f7e1 shaderapidx8.cpp:6905-7834,12796-12816.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <d3d11.h>
#include <wrl/client.h>
#include "native_device_base.h"
#include "native_resource_trace.h"
#include "native_api_trace.h"
#include "native_device.h"
#include "native_perf_detail.h"
#include "../shaderapidx9/hardwareconfig.h"
#include "materialsystem/imesh.h"
#include "materialsystem/materialsystem_config.h"
#include "shaderapi/ishaderutil.h"

extern IShaderUtil *g_pShaderUtil;

namespace DX11
{
namespace
{
using Microsoft::WRL::ComPtr;
struct StageBuffer
{
    ComPtr<ID3D11Buffer> gpu;
    ExtraRegisters cached;

    HRESULT Update( const ExtraRegisters &data )
    {
        if ( !gpu )
        {
            D3D11_BUFFER_DESC desc{};
            desc.ByteWidth = sizeof data;
            desc.Usage = D3D11_USAGE_DEFAULT;
            desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
            D3D11_SUBRESOURCE_DATA initial{ &data };
            const HRESULT hr = Device()->CreateBuffer( &desc, &initial, &gpu );
            if ( FAILED( hr ) ) return hr;
            ResourceTrace::Buffer( gpu.Get(), desc );
        }
        else if ( std::memcmp( &cached, &data, sizeof data ) )
            Context()->UpdateSubresource( gpu.Get(), 0, nullptr, &data, 0, 0 );
        else { PerfDetail::Constant( 0 ); return S_OK; }
        ResourceTrace::BufferUpload( gpu.Get(), sizeof data );
        PerfDetail::Constant( sizeof data );
        cached = data;
        return S_OK;
    }
};
StageBuffer vs, ps;

bool ValidId( StandardTextureId_t id )
{
    return unsigned( id ) < TEXTURE_MAX_STD_TEXTURES;
}
}

void ReleaseExtraConstants( ID3D11DeviceContext *context )
{
    ID3D11Buffer *empty = nullptr;
    if ( context && vs.gpu ) context->VSSetConstantBuffers( 1, 1, &empty );
    if ( context && ps.gpu ) context->PSSetConstantBuffers( 1, 1, &empty );
    vs.gpu.Reset();
    ps.gpu.Reset();
}

bool NativeDeviceBase::BindExtraConstants()
{
    if ( !Ready() ) return false;
    HRESULT hr = vs.Update( m_extraVS );
    if ( SUCCEEDED( hr ) ) hr = ps.Update( m_extraPS );
    if ( FAILED( hr ) )
    {
        Warning( "DX11: cannot create integer/boolean constant buffer (0x%08lX).\n", hr );
        return false;
    }
    ApiTrace::Bind( ApiTrace::VCb, vs.gpu.Get(), 1 );
    Context()->VSSetConstantBuffers( 1, 1, vs.gpu.GetAddressOf() );
    ApiTrace::Bind( ApiTrace::PCb, ps.gpu.Get(), 1 );
    Context()->PSSetConstantBuffers( 1, 1, ps.gpu.GetAddressOf() );
    return true;
}

void NativeDeviceBase::ResetCommands()
{
    m_extraVS = {};
    m_extraPS = {};
    m_standardHandles.fill( INVALID_SHADERAPI_TEXTURE_HANDLE );
    m_localCubemapMask = 0;
    m_fog = {};
    m_flashlightDepth = nullptr;
    m_singlePassFlashlight = m_flashlightValid = false;
    m_commandFlashlight.m_pSpotlightTexture = nullptr;
    m_commandFlashlight.m_bEnableShadows = false;
    m_commandFlashlight.m_bUberlight = false;
    m_uberlight = {};
    m_commandFlashlight.m_flAmbientOcclusion = 0.f;
    m_flashlightMatrix.Identity();
}

void NativeDeviceBase::CommandError( const char *kind, int code )
{
    RenderContext().MarkBindingFailed();
    Warning( "DX11: invalid or unsupported %s (%d).\n", kind, code );
}

void NativeDeviceBase::SetBooleanVertexShaderConstant( int first, const BOOL *data, int count, bool )
{
    if ( !m_extraVS.Write( true, first, data, count, g_pHardwareConfig->NumBooleanVertexShaderConstants() ) )
        CommandError( "VS boolean register", first );
}
void NativeDeviceBase::SetBooleanPixelShaderConstant( int first, const BOOL *data, int count, bool )
{
    if ( !m_extraPS.Write( true, first, data, count, g_pHardwareConfig->NumBooleanPixelShaderConstants() ) )
        CommandError( "PS boolean register", first );
}
void NativeDeviceBase::SetIntegerVertexShaderConstant( int first, const int *data, int count, bool )
{
    if ( !m_extraVS.Write( false, first, data, count, g_pHardwareConfig->NumIntegerVertexShaderConstants() ) )
        CommandError( "VS integer register", first );
}
void NativeDeviceBase::SetIntegerPixelShaderConstant( int first, const int *data, int count, bool )
{
    if ( !m_extraPS.Write( false, first, data, count, g_pHardwareConfig->NumIntegerPixelShaderConstants() ) )
        CommandError( "PS integer register", first );
}

void NativeDeviceBase::SetStandardTextureHandle( StandardTextureId_t id, ShaderAPITextureHandle_t handle )
{
    if ( !ValidId( id ) ) return CommandError( "standard texture", id );
    m_standardHandles[id] = handle;
    if ( id == TEXTURE_LOCAL_ENV_CUBEMAP ) m_localCubemapMask = 0;
}

void NativeDeviceBase::BindStandardTexture( Sampler_t sampler, StandardTextureId_t id )
{
    if ( !ValidId( id ) ) return CommandError( "standard texture", id );
    if ( const auto handle = m_standardHandles[id] ) BindTexture( sampler, handle );
    else g_pShaderUtil->BindStandardTexture( sampler, id );
}

void NativeDeviceBase::BindStandardVertexTexture( VertexTextureSampler_t sampler, StandardTextureId_t id )
{
    if ( !ValidId( id ) ) return CommandError( "standard vertex texture", id );
    g_pShaderUtil->BindStandardVertexTexture( sampler, id );
}

void NativeDeviceBase::GetStandardTextureDimensions( int *width, int *height, StandardTextureId_t id )
{
    if ( !ValidId( id ) ) return CommandError( "standard texture dimensions", id );
    g_pShaderUtil->GetStandardTextureDimensions( width, height, id );
}

bool NativeDeviceBase::TrackLocalCubemap( Sampler_t sampler, int handle )
{
    if ( !m_instanced || unsigned( sampler ) >= SHADER_SAMPLER_COUNT ) return false;
    const unsigned bit = 1u << sampler;
    if ( handle && handle == m_standardHandles[TEXTURE_LOCAL_ENV_CUBEMAP] )
    {
        m_localCubemapMask |= bit;
        return true;
    }
    m_localCubemapMask &= ~bit;
    return false;
}

void NativeDeviceBase::ExecuteCommandBuffer( uint8 *data )
{
    int last = -1;
    if ( !CommandReader{ data }.Run( [&]( int op, CommandReader &s ) {
        last = op;
        return DynamicCommand( op, s );
    } ) ) CommandError( "dynamic command or control flow", last );
}

bool NativeDeviceBase::DynamicCommand( int op, CommandReader &s )
{
    switch ( op )
    {
    case CBCMD_SET_PIXEL_SHADER_FLOAT_CONST:
    case CBCMD_SET_VERTEX_SHADER_FLOAT_CONST:
    case CBCMD_SET_VERTEX_SHADER_FLOAT_CONST_REF:
    {
        const int first = s.Read<int>();
        const int count = s.Read<int>();
        const bool vertex = op != CBCMD_SET_PIXEL_SHADER_FLOAT_CONST;
        const int limit = vertex ? g_pHardwareConfig->NumVertexShaderConstants() : g_pHardwareConfig->NumPixelShaderConstants();
        if ( count < 0 || first < 0 || count > limit || first > limit - count ) return false;
        const float *data;
        if ( op == CBCMD_SET_VERTEX_SHADER_FLOAT_CONST_REF ) data = s.Read<const float *>();
        else
        {
            data = reinterpret_cast<const float *>( s.pc );
            s.pc += count * 4 * sizeof( float );
        }
        return vertex ? RenderContext().SetVertexConstants( first, data, count )
                      : RenderContext().SetPixelConstants( first, data, count );
    }
    case CBCMD_SETPIXELSHADERFOGPARAMS: SetPixelShaderFogParams( s.Read<int>() ); break;
    case CBCMD_STORE_EYE_POS_IN_PSCONST:
    {
        const int reg = s.Read<int>();
        float eye[4];
        GetWorldSpaceCameraPosition( eye );
        eye[3] = s.Read<float>();
        SetPixelShaderConstant( reg, eye );
        break;
    }
    case CBCMD_SET_DEPTH_FEATHERING_CONST:
    {
        const int reg = s.Read<int>();
        SetDepthFeatheringPixelShaderConstant( reg, s.Read<float>() );
        break;
    }
    case CBCMD_BIND_STANDARD_TEXTURE:
    case CBCMD_BIND_SHADERAPI_TEXTURE_HANDLE:
    {
        const int slot = s.Read<int>();
        const int handle = s.Read<int>();
        if ( unsigned( slot ) >= SHADER_SAMPLER_COUNT ) return false;
        if ( op == CBCMD_BIND_STANDARD_TEXTURE ) BindStandardTexture( Sampler_t( slot ), StandardTextureId_t( handle ) );
        else if ( handle ) BindTexture( Sampler_t( slot ), handle );
        else return false;
        break;
    }
    case CBCMD_SET_PSHINDEX: SetPixelShaderIndex( s.Read<int>() ); break;
    case CBCMD_SET_VSHINDEX: SetVertexShaderIndex( s.Read<int>() ); break;
    case CBCMD_SET_VERTEX_SHADER_NEARZFARZ_STATE: SetVSNearAndFarZ( s.Read<int>() ); break;
    case CBCMD_SET_PHONG_SHADER_CONTROLS:
    {
        const int reg = s.Read<int>();
        const float params[]{ s.Read<float>(), 1.f / ( m_fog.waterEnd - m_fog.waterStart ), s.Read<float>(), s.Read<float>() };
        SetPixelShaderConstant( reg, params );
        break;
    }
    case CBCMD_SET_VERTEX_SHADER_FLASHLIGHT_STATE:
    case CBCMD_SET_PIXEL_SHADER_FLASHLIGHT_STATE:
    case CBCMD_SET_PIXEL_SHADER_UBERLIGHT_STATE:
        return FlashlightCommand( op, s );
    default: return false;
    }
    return !RenderContext().PassState().bindingFailed;
}

bool NativeDeviceBase::ExecuteInstanceCommands( const unsigned char *commands, const MeshInstanceData_t &instance )
{
    if ( !commands ) return !RenderContext().PassState().bindingFailed;
    if ( instance.m_pEnvCubemap && m_localCubemapMask )
    {
        const auto handle = g_pShaderUtil->GetShaderAPITextureBindHandle( const_cast<ITexture *>( instance.m_pEnvCubemap ), 0, 0 );
        if ( !handle ) return false;
        for ( unsigned slot = 0; slot < SHADER_SAMPLER_COUNT; ++slot )
            if ( m_localCubemapMask & ( 1u << slot ) ) RenderContext().BindTexture( Sampler_t( slot ), handle );
    }
    int last = -1;
    if ( !CommandReader{ commands }.Run( [&]( int op, CommandReader &s ) {
        last = op;
        return InstanceCommand( op, s, instance );
    } ) ) CommandError( "instance command or control flow", last );
    return !RenderContext().PassState().bindingFailed;
}

bool NativeDeviceBase::InstanceCommand( int op, CommandReader &s, const MeshInstanceData_t &instance )
{
    if ( op == CBICMD_SETSKINNINGMATRICES ) return CommitSkinningMatrices( instance, m_instanced );
    if ( op == CBICMD_BIND_ENV_CUBEMAP_TEXTURE )
    {
        const int slot = s.Read<int>();
        if ( unsigned( slot ) >= SHADER_SAMPLER_COUNT ) return false;
        if ( !instance.m_pEnvCubemap ) BindStandardTexture( Sampler_t( slot ), TEXTURE_LOCAL_ENV_CUBEMAP );
        else
        {
            const auto handle = g_pShaderUtil->GetShaderAPITextureBindHandle( const_cast<ITexture *>( instance.m_pEnvCubemap ), 0, 0 );
            if ( !handle ) return false;
            RenderContext().BindTexture( Sampler_t( slot ), handle );
        }
        return !RenderContext().PassState().bindingFailed;
    }
    if ( op < CBICMD_SETMODULATIONPIXELSHADERDYNAMICSTATE || op > CBICMD_SETMODULATIONVERTEXSHADERDYNAMICSTATE_LINEARSCALE )
        return LightCommand( op, s, instance );

    const int reg = s.Read<int>();
    const auto modulation = ReadModulation( op, s, instance.m_DiffuseModulation,
                                            g_pShaderUtil->GetConfig().nFullbright == 2, GammaToLinear );
    if ( modulation.vertex ) SetVertexShaderConstant( reg, modulation.color.data() );
    else SetPixelShaderConstant( reg, modulation.color.data() );
    return !RenderContext().PassState().bindingFailed;
}
}

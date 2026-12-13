#include "dx11_model.h"
#include "dx11_backend.h"
#include "dx11_scene.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <utility>
#include <set>
#include <string>
#include "dx11_texture.h"
#include "mathlib/lightdesc.h"
#include "mathlib/vector4d.h"

namespace DX11
{
namespace
{
#include "ModelVS.inc"
#include "ModelPS.inc"
#include "ModelPbrPS.inc"
#include "BrdfLut.inc"
using Microsoft::WRL::ComPtr;

struct ModelLight
{
    float colorType[4], positionRange[4], directionFalloff[4], attenuation[4], cone[4];
};

struct alignas( 16 ) ModelConstants
{
    float model[16], viewProjection[16], tint[4], ambientCube[6][4];
    ModelLight lights[4];
    unsigned lightCount, skinned, halfLambert;
    float alphaRef;
    float sheetGradient[4], bloodColor[4], maskDetail[4];
    ProjectorData projector;
    ModelSurface surface;
};
static_assert( sizeof( ModelSurface ) == 256 && offsetof( ModelConstants, lightCount ) == 560 );
static_assert( offsetof( ModelConstants, surface ) == 624 + sizeof( ProjectorData ) );

struct ModelPipeline
{
    ID3D11Device *owner = nullptr;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11PixelShader> pbr;
    ComPtr<ID3D11Buffer> pbrConstants;
    ComPtr<ID3D11ShaderResourceView> brdf;
    ComPtr<ID3D11SamplerState> brdfSampler;
    bool pbrFailed = false, iblFailed = false;
    unsigned long long pbrDraws = 0, iblDraws = 0;
    std::set<std::string, std::less<>> drawn, probed, failed;
    ComPtr<ID3D11InputLayout> layout[2];
    ComPtr<ID3D11Buffer> constants, palette;
    bool reportedShadowWound = false, reportedBurn = false;
};

ModelPipeline pipeline;
ModelConstants inherited{};
float bones[ModelBoneLimit][12]{};
bool paletteDirty = true;

bool Failed( const char *operation, HRESULT hr )
{
    if ( SUCCEEDED( hr ) )
        return false;
    Warning( "DX11 VertexLitGeneric: %s failed (HRESULT 0x%08lX)\n", operation, static_cast<unsigned long>( hr ) );
    return true;
}

bool CreatePipeline( ID3D11Device *device )
{
    ModelPipeline next;
    if ( Failed( "CreateVertexShader", device->CreateVertexShader( g_ModelVS, sizeof( g_ModelVS ), nullptr, &next.vs ) ) ||
         Failed( "CreatePixelShader", device->CreatePixelShader( g_ModelPS, sizeof( g_ModelPS ), nullptr, &next.ps ) ) )
        return false;

    D3D11_INPUT_ELEMENT_DESC elements[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof( ModelVertex, position ), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof( ModelVertex, normal ), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof( ModelVertex, uv ), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "BLENDWEIGHT", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof( ModelVertex, weights ), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "BLENDINDICES", 0, DXGI_FORMAT_R8G8B8A8_UINT, 0, offsetof( ModelVertex, bones ), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, offsetof( ModelVertex, color ), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR", 1, DXGI_FORMAT_R8G8B8A8_UNORM, 1, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR", 2, DXGI_FORMAT_R8G8B8A8_UNORM, 1, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR", 3, DXGI_FORMAT_R8G8B8A8_UNORM, 1, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TANGENT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof( ModelVertex, tangent ), D3D11_INPUT_PER_VERTEX_DATA, 0 }
    };
    if ( Failed( "CreateInputLayout", device->CreateInputLayout(
             elements, ARRAYSIZE( elements ), g_ModelVS, sizeof( g_ModelVS ), &next.layout[0] ) ) )
        return false;
    elements[7].AlignedByteOffset = 4;
    elements[8].AlignedByteOffset = 8;
    if ( Failed( "CreateInputLayout(VHV)", device->CreateInputLayout(
             elements, ARRAYSIZE( elements ), g_ModelVS, sizeof( g_ModelVS ), &next.layout[1] ) ) )
        return false;

    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = sizeof( ModelConstants );
    desc.Usage = D3D11_USAGE_DYNAMIC;
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if ( Failed( "CreateBuffer(constants)", device->CreateBuffer( &desc, nullptr, &next.constants ) ) )
        return false;
    desc.ByteWidth = sizeof( bones );
    if ( Failed( "CreateBuffer(palette)", device->CreateBuffer( &desc, nullptr, &next.palette ) ) )
        return false;
    next.owner = device;
    pipeline = std::move( next );
    paletteDirty = true;
    return true;
}

bool Upload( ID3D11DeviceContext *context, ID3D11Buffer *buffer, const void *data, size_t size )
{
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if ( Failed( "Map(constants)", context->Map( buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped ) ) )
        return false;
    std::memcpy( mapped.pData, data, size );
    context->Unmap( buffer, 0 );
    return true;
}

struct PbrConstants
{
    float roughness, metallic;
    unsigned flags;
    float envScale;
};
static_assert( sizeof( PbrConstants ) == 16 );

bool PrepareIbl( ID3D11Device *device )
{
    if ( pipeline.iblFailed ) return false;
    if ( pipeline.brdfSampler ) return true;
    pipeline.iblFailed = true;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = desc.Height = 64;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_R16G16_FLOAT;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    const D3D11_SUBRESOURCE_DATA data{ BrdfLut, sizeof( BrdfLut[0] ), 0 };
    ComPtr<ID3D11Texture2D> table;
    if ( Failed( "Create BRDF LUT", device->CreateTexture2D( &desc, &data, &table ) ) ||
         Failed( "Create BRDF view", device->CreateShaderResourceView( table.Get(), nullptr, &pipeline.brdf ) ) )
        return false;
    D3D11_SAMPLER_DESC sampler{};
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampler.MaxAnisotropy = 1;
    if ( Failed( "Create BRDF sampler", device->CreateSamplerState( &sampler, &pipeline.brdfSampler ) ) ) return false;
    pipeline.iblFailed = false;
    return true;
}

bool BindPbr( ID3D11Device *device, ID3D11DeviceContext *context, const ModelDraw &draw )
{
    if ( pipeline.pbrFailed || ( draw.pbrNormal && !draw.pbrNormal->PrepareLinear() ) ||
         ( draw.pbrOrm && !draw.pbrOrm->PrepareLinear() ) ) return false;
    if ( !pipeline.pbr )
    {
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = sizeof( PbrConstants );
        desc.Usage = D3D11_USAGE_DYNAMIC;
        desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if ( Failed( "Create PBR shader", device->CreatePixelShader( g_ModelPbrPS, sizeof( g_ModelPbrPS ), nullptr, &pipeline.pbr ) ) ||
             Failed( "Create PBR buffer", device->CreateBuffer( &desc, nullptr, &pipeline.pbrConstants ) ) )
        {
            pipeline.pbrFailed = true;
            return false;
        }
    }
    const bool ibl = draw.pbrEnvironment && PrepareIbl( device );
    const unsigned flags = ( draw.pbrNormal ? 1u : 0u ) | ( draw.pbrOrm ? 2u : 0u ) | ( ibl ? 4u : 0u );
    const PbrConstants values{ draw.pbrRoughness, draw.pbrMetallic, flags, draw.pbrEnvScale };
    if ( !Upload( context, pipeline.pbrConstants.Get(), &values, sizeof( values ) ) ) return false;
    context->PSSetConstantBuffers( 2, 1, pipeline.pbrConstants.GetAddressOf() );
    draw.pbrBase->Bind( context, 0 );
    if ( draw.pbrNormal ) draw.pbrNormal->BindLinear( context, 7 );
    if ( draw.pbrOrm ) draw.pbrOrm->BindLinear( context, 11 );
    if ( ibl )
    {
        draw.pbrEnvironment->Bind( context, 12 );
        context->PSSetShaderResources( 13, 1, pipeline.brdf.GetAddressOf() );
        context->PSSetSamplers( 13, 1, pipeline.brdfSampler.GetAddressOf() );
    }
    context->PSSetShader( pipeline.pbr.Get(), nullptr, 0 );
    return true;
}
}

void SetModelBone( int slot, const float *poseToWorld )
{
    if ( !poseToWorld || static_cast<unsigned>( slot ) >= ModelBoneLimit )
        return;
    std::memcpy( bones[slot], poseToWorld, sizeof( bones[slot] ) );
    paletteDirty = true;
}

void SetModelAmbient( const Vector4D *cube )
{
    for ( int i = 0; i < 6; ++i )
    {
        for ( int c = 0; c < 3; ++c )
            inherited.ambientCube[i][c] = cube ? cube[i][c] : 0;
    }
}

static void PackLights( ModelConstants &params, int count, const LightDesc_t *lights )
{
    params.lightCount = 0;
    for ( int i = 0; lights && i < count && params.lightCount < ARRAYSIZE( params.lights ); ++i )
    {
        const LightDesc_t &light = lights[i];
        if ( light.m_Type == MATERIAL_LIGHT_DISABLE )
            continue;
        ModelLight &out = params.lights[params.lightCount++];
        out = {};
        std::memcpy( out.colorType, light.m_Color.Base(), 3 * sizeof( float ) );
        out.colorType[3] = float( light.m_Type );
        if ( light.m_Type != MATERIAL_LIGHT_POINT )
            std::memcpy( out.directionFalloff, light.m_Direction.Base(), 3 * sizeof( float ) );
        if ( light.m_Type == MATERIAL_LIGHT_DIRECTIONAL )
            continue;
        std::memcpy( out.positionRange, light.m_Position.Base(), 3 * sizeof( float ) );
        out.positionRange[3] = light.m_Range;
        out.attenuation[0] = light.m_Attenuation0;
        out.attenuation[1] = light.m_Attenuation1;
        out.attenuation[2] = light.m_Attenuation2;
        if ( light.m_Type == MATERIAL_LIGHT_SPOT )
        {
            out.directionFalloff[3] = light.m_Falloff;
            out.cone[0] = std::cos( light.m_Theta );
            out.cone[1] = std::cos( light.m_Phi );
        }
    }
}

void SetModelLights( int count, const LightDesc_t *lights )
{
    PackLights( inherited, count, lights );
}

bool DrawModel( const Texture &base, const ModelDraw &draw, const ModelVertex *vertices,
                unsigned vertexCount, const void *indices, unsigned indexCount, IndexFormat format )
{
    if ( !Ready() || !base.Levels() || !draw.viewProjection || ( !draw.skinned && !draw.model ) )
        return false;
    auto *device = Device();
    auto *context = Context();
    if ( pipeline.owner != device && !CreatePipeline( device ) )
        return false;
    if ( !draw.instances || draw.instances > ModelBoneLimit ||
         ( draw.instances > 1 && ( draw.skinned || !draw.instanceBones ) ) ) return false;
    if ( draw.instances > 1 || ( draw.skinned && ( draw.instanceBones || paletteDirty ) ) )
    {
        if ( !Upload( context, pipeline.palette.Get(), draw.instanceBones ? draw.instanceBones : bones,
                      draw.instances > 1 ? draw.instances * sizeof( bones[0] ) : sizeof( bones ) ) )
            return false;
        paletteDirty = draw.instanceBones != nullptr;
    }
    ModelConstants params = inherited;
    if ( draw.ambient )
    {
        for ( int i = 0; i < 6; ++i )
            std::memcpy( params.ambientCube[i], draw.ambient[i].Base(), 3 * sizeof( float ) );
        PackLights( params, draw.lightCount, draw.lights );
    }
    ID3D11Buffer *colors = nullptr;
    if ( auto *stream = draw.colors )
    {
        if ( stream->buffer && stream->owner != device )
        {
            stream->buffer->Release();
            stream->buffer = nullptr;
        }
        if ( !stream->buffer )
        {
            D3D11_BUFFER_DESC desc{};
            desc.ByteWidth = stream->size;
            desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            desc.Usage = D3D11_USAGE_IMMUTABLE;
            D3D11_SUBRESOURCE_DATA initial{ stream->base };
            if ( Failed( "CreateBuffer(VHV)", device->CreateBuffer( &desc, &initial, &stream->buffer ) ) )
                return false;
            stream->owner = device;
        }
        colors = stream->buffer;
    }
    if ( !draw.skinned )
        std::memcpy( params.model, draw.model, sizeof( params.model ) );
    std::memcpy( params.viewProjection, draw.viewProjection, sizeof( params.viewProjection ) );
    std::memcpy( params.tint, draw.tint, sizeof( params.tint ) );
    params.projector = draw.projector.data;
    params.surface = draw.surface;
    if ( draw.normal )
        draw.normal->Bind( context, 7 );
    if ( draw.wound )
        draw.wound->Bind( context, 8 );
    if ( draw.burn )
        draw.burn->Bind( context, 9 );
    if ( draw.projector.cookie )
        draw.projector.cookie->Bind( context, 6 );
    std::memcpy( params.sheetGradient, draw.sheetGradient, sizeof( params.sheetGradient ) );
    std::memcpy( params.bloodColor, draw.bloodColor, sizeof( params.bloodColor ) );
    std::memcpy( params.maskDetail, draw.maskDetail, sizeof( params.maskDetail ) );
    if ( draw.gradient )
        draw.gradient->Bind( context, 5 );
    if ( draw.detail )
        draw.detail->Bind( context, 4 );
    params.skinned = draw.instances > 1 ? 2u : unsigned( draw.skinned );
    params.halfLambert = draw.glow ? 2u : unsigned( draw.halfLambert );
    params.alphaRef = draw.alphaTest ? draw.alphaRef : -1.f;
    if ( !Upload( context, pipeline.constants.Get(), &params, sizeof( params ) ) ||
         !BindState( draw.translucent, draw.ignoreDepth ? DepthMode::Disabled :
                     draw.projector.Active() || draw.translucent ? DepthMode::ReadOnly : DepthMode::ReadWrite,
                     nullptr, draw.projector.Active() ) )
        return false;

    context->IASetInputLayout( pipeline.layout[draw.colorStride == 12].Get() );
    context->IASetVertexBuffers( 1, 1, &colors, &draw.colorStride, &draw.colorOffset );
    context->VSSetShader( pipeline.vs.Get(), nullptr, 0 );
    ID3D11Buffer *buffers[] = { pipeline.constants.Get(), pipeline.palette.Get() };
    context->VSSetConstantBuffers( 0, 2, buffers );
    context->PSSetConstantBuffers( 0, 1, buffers );
    const bool pbr = draw.pbrBase && BindPbr( device, context, draw );
    if ( !pbr )
    {
        if ( draw.pbrBase && pipeline.failed.find( draw.pbrName ) == pipeline.failed.end() )
        {
            pipeline.failed.emplace( draw.pbrName );
            Warning( "DX11_PBR fallback=%s reason=shader_or_texture_binding\n", draw.pbrName );
        }
        context->PSSetShader( pipeline.ps.Get(), nullptr, 0 );
        base.Bind( context, 0 );
    }
    if ( !draw.translucent && !draw.glow )
        if ( auto *scene = SceneShader( pbr ? SceneVariant::Pbr : SceneVariant::Model, draw.projector.Active() ) )
            context->PSSetShader( scene, nullptr, 0 );
    if ( !DrawTriangles( device, context, vertices, vertexCount, sizeof( ModelVertex ), indices, indexCount, format, draw.instances ) )
        return false;
    if ( pbr )
    {
        const bool ibl = draw.pbrEnvironment && !pipeline.iblFailed;
        const bool first = pipeline.drawn.find( draw.pbrName ) == pipeline.drawn.end();
        const bool firstProbe = ibl && pipeline.probed.find( draw.pbrName ) == pipeline.probed.end();
        if ( first ) pipeline.drawn.emplace( draw.pbrName );
        if ( firstProbe ) pipeline.probed.emplace( draw.pbrName );
        if ( first || firstProbe )
            Msg( "DX11_PBR draw=%s roughness=%.3f metallic=%.3f normal=%d orm=%d ibl=%d levels=%d scale=%.1f\n",
                 draw.pbrName, draw.pbrRoughness, draw.pbrMetallic, !!draw.pbrNormal, !!draw.pbrOrm, ibl,
                 ibl ? draw.pbrEnvironment->Levels() : 0, draw.pbrEnvScale );
        ++pipeline.pbrDraws;
        if ( ibl ) ++pipeline.iblDraws;
    }
    if ( !pipeline.reportedShadowWound && draw.wound && draw.surface.options[0] < 0 && draw.surface.options[3] > 0 )
    {
        Msg( "DX11: first wound shadow cutout, skinned=%d threshold=%.3f\n", draw.skinned, draw.surface.options[3] );
        pipeline.reportedShadowWound = true;
    }
    if ( !pipeline.reportedBurn && draw.burn && draw.gradient && draw.surface.options[2] > 0 && !draw.projector.Active() )
    {
        Msg( "DX11: first infected burn, skinned=%d strength=%.4f\n", draw.skinned, draw.surface.options[2] );
        pipeline.reportedBurn = true;
    }
    return true;
}

void ReleaseModels()
{
    if ( pipeline.pbrDraws )
        Msg( "DX11_PBR total_draws=%llu ibl_draws=%llu materials=%zu probed=%zu lut_bytes=%u\n", pipeline.pbrDraws, pipeline.iblDraws, pipeline.drawn.size(), pipeline.probed.size(), pipeline.brdf ? 64u * 64u * 4u : 0u );
    pipeline = {};
    inherited = {};
    std::memset( bones, 0, sizeof( bones ) );
    paletteDirty = true;
}
}

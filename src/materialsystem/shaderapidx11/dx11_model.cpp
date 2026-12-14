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
#include "materialsystem/dx11_model_light.h"
#include "materialsystem/dx11_quality.h"
#include "mathlib/vector4d.h"

namespace DX11
{
namespace
{
#include "ModelVS.inc"
#include "ModelPS.inc"
#include "ModelPbrPS.inc"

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
    ModelEye eye;
};
static_assert( sizeof( ModelSurface ) == 272 && offsetof( ModelConstants, lightCount ) == 560 );
static_assert( offsetof( ModelConstants, surface ) == 624 + sizeof( ProjectorData ) );
static_assert( offsetof( ModelConstants, eye ) == 1024 && sizeof( ModelConstants ) == 1152 );

bool Failed( const char *operation, HRESULT hr )
{
    if ( SUCCEEDED( hr ) )
        return false;
    Warning( "DX11 VertexLitGeneric: %s failed (HRESULT 0x%08lX)\n", operation, static_cast<unsigned long>( hr ) );
    return true;
}

#include "pbr_binding.inl"

struct ModelPipeline
{
    ID3D11Device *owner = nullptr;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    PbrPipeline material;
    ComPtr<ID3D11InputLayout> layout[2];
    ComPtr<ID3D11Buffer> constants, palette;
    bool reportedShadowWound = false, reportedBurn = false;
    bool reportedSkinnedPbr[2]{};
    bool reportedDynamicPoint[2][2]{};
    unsigned reportedDataSlots = 0;
    bool reportedProbe[2]{}, reportedInfectedMasks = false;
    bool reportedEye[2]{};
};

ModelPipeline pipeline;
ModelConstants inherited{};
float bones[ModelBoneLimit][12]{};
bool paletteDirty = true;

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
        // cone.z is unused by the original lighting calculation and adds no
        // constants. A point shape or quadratic attenuation alone is ambiguous.
        out.cone[2] = DX11ModelLight::IsScenePoint( light ) ? 1.f : 0.f;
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
    params.eye = draw.eye;
    if ( draw.eye.mode )
    {
        if ( draw.iris ) draw.iris->Bind( context, 1 );
        if ( draw.cornea && draw.cornea->PrepareLinear() )
        {
            draw.cornea->BindLinear( context, 2 );
            params.eye.maps |= 1;
        }
        if ( draw.socket ) { draw.socket->Bind( context, 3 ); params.eye.maps |= 2; }
        if ( draw.reflection ) { draw.reflection->Bind( context, 12 ); params.eye.maps |= 4; }
        if ( draw.glint ) { draw.glint->Bind( context, 4 ); params.eye.maps |= 8; }
    }
    // Preserve the original sampled alpha and slot ownership. Data textures
    // can use a second SRV, without changing a shared texture's color view.
    const bool dataViews = DX11Quality::Pbr();
    params.surface.enhanced = dataViews;
    auto bindData = [context, dataViews]( const Texture *map, unsigned slot, float &encoding ) {
        if ( !map ) return;
        const bool linearView = dataViews && map->PrepareLinear();
        if ( linearView )
        {
            map->BindLinear( context, slot );
            encoding = 2.f;
        }
        else
            map->Bind( context, slot );
        static const bool traceData = CommandLine()->FindParm( "-dx11stats" ) != 0;
        if ( traceData && !( pipeline.reportedDataSlots & ( 1u << slot ) ) )
        {
            pipeline.reportedDataSlots |= 1u << slot;
            Msg( "DX11_MODEL_DATA slot=%u linearView=%d encoding=%.0f\n", slot, linearView, encoding );
        }
    };
    bindData( draw.normal, 7, params.surface.options[0] );
    bindData( draw.exponentMap, 10, params.surface.exponents[1] );
    // Base, detail and wound charts are packed data. Gradient and burn
    // textures are color and must keep their original sRGB views.
    auto bindMask = [&]( const Texture &texture, unsigned slot, unsigned bit ) {
        if ( dataViews && texture.PrepareLinear() )
        {
            params.surface.linearMasks |= bit;
            texture.BindLinear( context, slot );
        }
        else
            texture.Bind( context, slot );
    };
    if ( draw.gradient )
        bindMask( base, 0, 1u );
    if ( draw.wound )
        bindMask( *draw.wound, 8, 4u );
    if ( draw.phongProbe )
        draw.phongProbe->Bind( context, 12 );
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
        bindMask( *draw.detail, 4, 2u );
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
    const bool pbr = draw.pbr.base && BindPbr( device, context, draw.pbr, pipeline.material, g_ModelPbrPS, sizeof( g_ModelPbrPS ) );
    if ( !pbr )
    {
        context->PSSetShader( pipeline.ps.Get(), nullptr, 0 );
        if ( !draw.gradient ) base.Bind( context, 0 );
    }
    auto *scene = !draw.translucent && !draw.glow ?
        SceneShader( pbr ? SceneVariant::Pbr : SceneVariant::Model, draw.projector.Active() ) : nullptr;
    if ( scene )
        context->PSSetShader( scene, nullptr, 0 );
    if ( !DrawTriangles( device, context, vertices, vertexCount, sizeof( ModelVertex ), indices, indexCount, format, draw.instances ) )
        return false;
    static const bool trace = CommandLine()->FindParm( "-dx11stats" ) != 0;
    if ( trace && draw.eye.mode && !pipeline.reportedEye[draw.eye.mode - 1] )
    {
        Msg( "DX11_MODEL_EYE mode=%u maps=%u skinned=%d sphere=%d scene=%d\n",
             draw.eye.mode, params.eye.maps, draw.skinned, draw.eye.radius > 0, !!scene );
        pipeline.reportedEye[draw.eye.mode - 1] = true;
    }
    if ( trace && draw.phongProbe && !pipeline.reportedProbe[draw.skinned] )
    {
        Msg( "DX11_MODEL_PROBE skinned=%d levels=%d scale=%.0f scene=%d\n", draw.skinned,
             draw.phongProbe->Levels(), params.surface.probeScale, !!scene );
        pipeline.reportedProbe[draw.skinned] = true;
    }
    if ( trace && draw.gradient && !pipeline.reportedInfectedMasks )
    {
        Msg( "DX11_MODEL_INFECTED linearMasks=%u burn=%d wound=%d\n", params.surface.linearMasks, !!draw.burn, !!draw.wound );
        pipeline.reportedInfectedMasks = true;
    }
    bool &reported = pipeline.reportedDynamicPoint[draw.skinned][pbr];
    if ( scene && !reported && !draw.projector.Active() && SceneDebugMode() == 5 )
    {
        unsigned sources = 0;
        for ( unsigned i = 0; i < params.lightCount; ++i )
            if ( params.lights[i].cone[2] ) ++sources;
        if ( sources )
        {
            Msg( "DX11_MODEL_DYNAMIC skinned=%d pbr=%d sources=%u lights=%u\n",
                 draw.skinned, pbr, sources, params.lightCount );
            reported = true;
        }
    }
    if ( draw.pbr.base ) ReportPbrDraw( pipeline.material, draw.pbr, pbr, "model" );
    if ( pbr && draw.skinned && !pipeline.reportedSkinnedPbr[draw.projector.Active()] )
    {
        Msg( "DX11_PBR skinned=%s projector=%d instance_palette=%d normal=%d ibl=%d\n",
             draw.pbr.name, draw.projector.Active(), !!draw.instanceBones, !!draw.pbr.normal,
             draw.pbr.environment && !pipeline.material.iblFailed );
        pipeline.reportedSkinnedPbr[draw.projector.Active()] = true;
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
    ReportPbrTotals( pipeline.material, "model" );
    pipeline = {};
    inherited = {};
    std::memset( bones, 0, sizeof( bones ) );
    paletteDirty = true;
}
}

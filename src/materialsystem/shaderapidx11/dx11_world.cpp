#include "dx11_world.h"
#include "dx11_backend.h"
#include "dx11_scene.h"
#include "materialsystem/dx11_quality.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <cstddef>
#include <cstring>
#include <utility>
#include <set>
#include <string>
#include "dx11_texture.h"
#include "tier0/dbg.h"

namespace DX11
{
namespace
{
#include "WorldVS.inc"
#include "WorldPS.inc"
#include "WorldPbrPS.inc"

using Microsoft::WRL::ComPtr;

struct alignas( 16 ) WorldConstants
{
    float mvp[16];
    float tint[4];
    float baseTransform[2][4];
    float lightmapScale;
    float alphaReference;
    unsigned flags;
    float ssBumpScale;
    float model[16];
    ProjectorData projector;
    float bumpTransform[2][4];
    float envTint[3], fresnel;
    float detailTintBlend[4];
    float detailScale, reflectionTint[3];
    float blendTransform[2][4], maskTransform[2][4];
};
static_assert( sizeof( WorldConstants ) == 336 + sizeof( ProjectorData ) );

bool Failed( const char *operation, HRESULT hr )
{
    if ( SUCCEEDED( hr ) )
        return false;
    Warning( "DX11 LightmappedGeneric: %s failed (HRESULT 0x%08lX)\n", operation, static_cast<unsigned long>( hr ) );
    return true;
}

#include "pbr_binding.inl"

struct WorldPipeline
{
    ID3D11Device *owner = nullptr;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11Buffer> constants;
    PbrPipeline material;
    std::set<std::string, std::less<>> missingProbe;
    unsigned reportedDataSlots = 0;
    unsigned reportedFeatures = 0;
};
WorldPipeline world;

bool CreateWorld( ID3D11Device *device )
{
    WorldPipeline pipeline;
    if ( Failed( "CreateVertexShader", device->CreateVertexShader(
            g_WorldVS, sizeof( g_WorldVS ), nullptr, &pipeline.vs ) ) ||
         Failed( "CreatePixelShader", device->CreatePixelShader(
            g_WorldPS, sizeof( g_WorldPS ), nullptr, &pipeline.ps ) ) )
        return false;

    const D3D11_INPUT_ELEMENT_DESC elements[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof( WorldVertex, position ), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof( WorldVertex, uv ), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof( WorldVertex, lightmapUV ), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 2, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof( WorldVertex, bumpUV ), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, offsetof( WorldVertex, color ), D3D11_INPUT_PER_VERTEX_DATA, 0 }
    };
    if ( Failed( "CreateInputLayout", device->CreateInputLayout(
            elements, ARRAYSIZE( elements ), g_WorldVS, sizeof( g_WorldVS ), &pipeline.layout ) ) )
        return false;

    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = sizeof( WorldConstants );
    desc.Usage = D3D11_USAGE_DYNAMIC;
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if ( Failed( "CreateBuffer(b0)", device->CreateBuffer( &desc, nullptr, &pipeline.constants ) ) )
        return false;
    pipeline.owner = device;
    world = std::move( pipeline );
    return true;
}
}

bool DrawLightmapped( const Texture &base, const Texture &lightmap, const WorldDraw &draw,
                      const WorldVertex *vertices, unsigned vertexCount,
                      const void *indices, unsigned indexCount, IndexFormat format )
{
    if ( !Ready() || !base.Levels() || !lightmap.Levels() || !draw.mvp || !vertices || !indices ||
         !vertexCount || !indexCount || indexCount % 3 )
        return false;
    auto *device = Device();
    auto *context = Context();
    if ( world.owner != device && !CreateWorld( device ) )
        return false;
    const bool projected = draw.projector.Active();
    if ( !BindState( draw.translucent, projected || draw.translucent ? DepthMode::ReadOnly : DepthMode::ReadWrite,
                     nullptr, projected ) )
        return false;

    WorldConstants data{};
    std::memcpy( data.mvp, draw.mvp, sizeof( data.mvp ) );
    std::memcpy( data.tint, draw.tint, sizeof( data.tint ) );
    std::memcpy( data.baseTransform, draw.baseTransform, sizeof( data.baseTransform ) );
    if ( draw.model )
        std::memcpy( data.model, draw.model, sizeof( data.model ) );
    std::memcpy( data.bumpTransform, draw.bumpTransform, sizeof( data.bumpTransform ) );
    std::memcpy( data.envTint, draw.envTint, sizeof( data.envTint ) );
    std::memcpy( data.reflectionTint, draw.reflectionTint, sizeof( data.reflectionTint ) );
    data.fresnel = draw.fresnel;
    if ( !draw.staticReceiver ) data.flags |= 1u << 16;
    data.ssBumpScale = draw.ssBumpScale;
    // Slots 8..13 and their presence flags mirror WorldPS. A missing optional
    // texture never reads a view left over from a preceding draw.
    const Texture *layers[] = { draw.environment, draw.second, draw.bump, draw.bump2, draw.blend, draw.mask };
    // t10..t13 are data, even on legacy materials. The enhanced texture
    // storage allows a second SRV without changing the albedo view. Each
    // layer can fall back independently (bits 12..15 in world_channels.hlsli).
    const bool dataViews = DX11Quality::Pbr();
    static const bool traceData = CommandLine()->FindParm( "-dx11stats" ) != 0;
    // World shading options are independent of the texture format bits.
    if ( dataViews )
    {
        data.flags |= ( 1u << 17 ) | ( draw.maskedBlend ? 1u << 18 : 0u ) |
                      ( draw.flatLightmap ? 1u << 19 : 0u ) | ( draw.noEnvFirst ? 1u << 20 : 0u ) |
                      ( draw.noEnvSecond ? 1u << 21 : 0u ) | ( draw.legacyProbe ? 1u << 22 : 0u ) |
                      ( draw.scaledProbe ? 1u << 23 : 0u );
        if ( draw.blend ) std::memcpy( data.blendTransform, draw.blendTransform, sizeof( data.blendTransform ) );
        if ( draw.mask ) std::memcpy( data.maskTransform, draw.maskTransform, sizeof( data.maskTransform ) );
    }
    for ( unsigned i = 0; i < ARRAYSIZE( layers ); ++i )
    {
        if ( layers[i] )
        {
            const unsigned slotBit = 1u << i;
            const bool linearView = dataViews && i >= 2 && layers[i]->PrepareLinear();
            if ( linearView )
            {
                layers[i]->BindLinear( context, 8 + i );
                data.flags |= slotBit << 10;
            }
            else
                layers[i]->Bind( context, 8 + i );
            data.flags |= slotBit;
            if ( traceData && i >= 2 && !( world.reportedDataSlots & slotBit ) )
            {
                world.reportedDataSlots |= slotBit;
                const bool bc5 = ( i == 2 && draw.linearBump ) || ( i == 3 && draw.linearBump2 );
                Msg( "DX11_WORLD_DATA slot=%u linearView=%d bc5=%d ssbump=%d\n",
                     8 + i, linearView, bc5, i <= 3 && draw.ssBump );
            }
        }
    }
    data.flags |= ( draw.ssBump ? 64u : 0u ) | ( draw.linearBump ? 128u : 0u ) |
                  ( draw.linearBump2 ? 256u : 0u ) | ( draw.baseAlphaMask ? 512u : 0u ) |
                  ( draw.normalAlphaMask ? 1024u : 0u ) | ( draw.vertexAlpha ? 2048u : 0u );
    if ( draw.detail )
    {
        // t14 is the projector shadow map. Mode 0 needs the unmodified
        // encoded values (0.5 is neutral), including during texture filtering.
        draw.detail->BindLinear( context, 15 );
        std::memcpy( data.detailTintBlend, draw.detailTintBlend, sizeof( data.detailTintBlend ) );
        data.detailScale = draw.detailScale;
    }
    if ( projected )
    {
        if ( !draw.model || !draw.projector.cookie )
            return false;
        draw.projector.cookie->Bind( context, 6 );
        data.projector = draw.projector.data;
    }
    if ( draw.dynamicLight && !projected && !draw.translucent )
    {
        data.flags |= 1u << 24;
        draw.dynamicLight->Bind( context, 2 );
    }
    data.lightmapScale = draw.lightmapScale;
    data.alphaReference = draw.alphaTest ? draw.alphaRef : -1.f;
    if ( !Upload( context, world.constants.Get(), &data, sizeof( data ) ) ) return false;
    context->IASetInputLayout( world.layout.Get() );
    context->VSSetShader( world.vs.Get(), nullptr, 0 );
    const bool pbr = draw.pbr.base && BindPbr( device, context, draw.pbr, world.material, g_WorldPbrPS, sizeof( g_WorldPbrPS ) );
    if ( !pbr )
    {
        context->PSSetShader( world.ps.Get(), nullptr, 0 );
        base.Bind( context, 0 );
    }
    if ( !draw.translucent )
        if ( auto *scene = SceneShader( pbr ? SceneVariant::WorldPbr : SceneVariant::World, projected ) )
            context->PSSetShader( scene, nullptr, 0 );
    context->VSSetConstantBuffers( 0, 1, world.constants.GetAddressOf() );
    context->PSSetConstantBuffers( 0, 1, world.constants.GetAddressOf() );
    lightmap.Bind( context, 1 );
    if ( !DrawTriangles( device, context, vertices, vertexCount, sizeof( WorldVertex ), indices, indexCount, format ) ) return false;
    if ( traceData && !projected && !pbr && dataViews && IsMainTarget() )
    {
        const unsigned features = ( draw.legacyProbe ? 1u : 0u ) | ( draw.second ? 2u : 0u ) |
                                  ( draw.alphaTest ? 4u : 0u ) | ( draw.ssBump ? 8u : 0u ) |
                                  ( draw.maskedBlend ? 16u : 0u ) | ( draw.flatLightmap ? 32u : 0u );
        if ( features & ~world.reportedFeatures )
        {
            world.reportedFeatures |= features;
            Msg( "DX11_WORLD_FEATURE probe=%d levels=%d scaled=%d second=%d masked=%d cutout=%d ssbump=%d flat=%d\n",
                 draw.legacyProbe, draw.environment ? draw.environment->Levels() : 0, draw.scaledProbe,
                 !!draw.second, draw.maskedBlend, draw.alphaTest, draw.ssBump, draw.flatLightmap );
        }
    }
    if ( draw.pbr.base ) ReportPbrDraw( world.material, draw.pbr, pbr, "world" );
    // ORM may contain metal pixels. Never sample or scan it on the CPU.
    if ( pbr && !projected && ( draw.pbr.metallic > 0 || draw.pbr.orm ) &&
         ( !draw.pbr.environment || world.material.iblFailed ) &&
         world.missingProbe.find( draw.pbr.name ) == world.missingProbe.end() )
    {
        world.missingProbe.emplace( draw.pbr.name );
        Warning( "DX11_PBR world=%s reason=no_active_probe metallic=%.3f orm=%d reflection=off\n",
                 draw.pbr.name, draw.pbr.metallic, !!draw.pbr.orm );
    }
    return true;
}

void ReleaseWorld()
{
    ReportPbrTotals( world.material, "world" );
    world = {};
}
}

#include "dx11_shader.h"
#include "dx11_unlit.h"
#include "dx11_mesh.h"
#include "dx11_texture.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <cstddef>
#include <cstring>
#include <utility>
#include "tier0/dbg.h"

namespace DX11
{
namespace
{
#include "UnlitVS.inc"
#include "UnlitPS.inc"
#include "UnlitAlphaTestPS.inc"
#include "EffectPS.inc"

using Microsoft::WRL::ComPtr;

struct alignas( 16 ) DrawConstants
{
    float mvp[16];
    float tint[4];
    float alphaRef;
    UnlitEffect effect;
    float refractAmount, featherDistance;
    UVTransform baseUV, secondaryUV;
    float reflection[4];
    float projectionZ[2];
    unsigned linearNormal, inverseFade;
    float waterFog[4];
    float waterFogStart, reflectBlend;
    unsigned noFresnel, secondaryKind;
    float waterLightScale, padding[3];
    float flow[4], flowScroll[4];
    float addBaseTexture2, addSelf, particleFog;
    unsigned blendFrames;
    unsigned particleFlags, filterEdges, linearFlow, linearNoise;
    float decalModel[16];
};
static_assert( sizeof( DrawConstants ) == 368 && offsetof( DrawConstants, decalModel ) == 304 && offsetof( DrawConstants, baseUV ) == 96 &&
               offsetof( DrawConstants, addBaseTexture2 ) == 272 );

struct UnlitPipeline
{
    ID3D11Device *owner = nullptr; // The child objects below keep the device alive.
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps, alphaTestPS, effectPS;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11Buffer> constants;
};
UnlitPipeline unlit;

bool Failed( const char *operation, HRESULT hr )
{
    if ( SUCCEEDED( hr ) )
        return false;
    Warning( "DX11 UnlitGeneric: %s failed (HRESULT 0x%08lX)\n", operation, static_cast<unsigned long>( hr ) );
    return true;
}

bool CreateUnlit( ID3D11Device *device )
{
    UnlitPipeline pipeline;
    if ( Failed( "CreateVertexShader", device->CreateVertexShader(
            g_UnlitVS, sizeof( g_UnlitVS ), nullptr, &pipeline.vs ) ) ||
         Failed( "CreatePixelShader", device->CreatePixelShader(
            g_UnlitPS, sizeof( g_UnlitPS ), nullptr, &pipeline.ps ) ) ||
         Failed( "CreatePixelShader(alpha test)", device->CreatePixelShader(
            g_UnlitAlphaTestPS, sizeof( g_UnlitAlphaTestPS ), nullptr, &pipeline.alphaTestPS ) ) ||
         Failed( "CreatePixelShader(effects)", device->CreatePixelShader(
            g_EffectPS, sizeof( g_EffectPS ), nullptr, &pipeline.effectPS ) ) )
        return false;

    const D3D11_INPUT_ELEMENT_DESC elements[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof( Vertex, position ), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof( Vertex, uv ), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof( Vertex, particle ), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 2, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof( Vertex, sequence ), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, offsetof( Vertex, color ), D3D11_INPUT_PER_VERTEX_DATA, 0 }
    };
    if ( Failed( "CreateInputLayout", device->CreateInputLayout(
            elements, ARRAYSIZE( elements ), g_UnlitVS, sizeof( g_UnlitVS ), &pipeline.layout ) ) )
        return false;

    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = sizeof( DrawConstants );
    desc.Usage = D3D11_USAGE_DYNAMIC;
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if ( Failed( "CreateBuffer(b0)", device->CreateBuffer( &desc, nullptr, &pipeline.constants ) ) )
        return false;

    pipeline.owner = device;
    unlit = std::move( pipeline );
    return true;
}
}

bool BindUnlit( ID3D11Device *device, ID3D11DeviceContext *context, const UnlitDraw &draw )
{
    if ( !device || !context || !draw.mvp )
        return false;
    if ( unlit.owner != device && !CreateUnlit( device ) )
        return false;

    DrawConstants data{};
    std::memcpy( data.mvp, draw.mvp, sizeof( data.mvp ) );
    std::memcpy( data.tint, draw.tint, sizeof( data.tint ) );
    data.alphaRef = draw.alphaTest ? draw.alphaRef : -1.f;
    data.baseUV = draw.baseUV;
    data.secondaryUV = draw.secondaryUV;
    data.effect = draw.effect;
    data.addBaseTexture2 = draw.addBaseTexture2;
    data.addSelf = draw.addSelf;
    data.particleFog = draw.particleFog;
    data.blendFrames = draw.blendFrames;
    data.particleFlags = draw.particleFlags;
    if ( draw.decalModel ) std::memcpy( data.decalModel, draw.decalModel, sizeof( data.decalModel ) );
    data.refractAmount = draw.refractAmount;
    data.featherDistance = draw.featherDistance;
    data.linearNormal = draw.linearNormal || draw.bindLinearNormal;
    data.filterEdges = draw.filterEdges;
    data.linearFlow = draw.linearFlow;
    data.linearNoise = draw.linearNoise;
    std::memcpy( data.projectionZ, draw.projectionZ, sizeof( data.projectionZ ) );
    std::memcpy( data.reflection, draw.reflectTint, sizeof( draw.reflectTint ) );
    data.reflection[3] = draw.reflectAmount;
    data.inverseFade = draw.inverseFade;
    std::memcpy( data.waterFog, draw.waterFog, sizeof( data.waterFog ) );
    data.waterFogStart = draw.waterFogStart;
    data.waterLightScale = draw.waterLightScale;
    std::memcpy( data.flow, draw.flow, sizeof( data.flow ) );
    std::memcpy( data.flowScroll, draw.flowScroll, sizeof( data.flowScroll ) );
    data.reflectBlend = draw.reflectBlend;
    data.noFresnel = draw.noFresnel;
    data.secondaryKind = !draw.secondary ? 0 : draw.secondary->IsCube() ? 2 : 1;
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if ( Failed( "Map(b0)", context->Map( unlit.constants.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped ) ) )
        return false;
    std::memcpy( mapped.pData, &data, sizeof( data ) );
    context->Unmap( unlit.constants.Get(), 0 );

    context->IASetInputLayout( unlit.layout.Get() );
    context->VSSetShader( unlit.vs.Get(), nullptr, 0 );
    auto *ps = draw.alphaTest ? unlit.alphaTestPS.Get() : unlit.ps.Get();
    context->PSSetShader( draw.effect == UnlitEffect::Plain ? ps : unlit.effectPS.Get(), nullptr, 0 );
    context->VSSetConstantBuffers( 0, 1, unlit.constants.GetAddressOf() );
    context->PSSetConstantBuffers( 0, 1, unlit.constants.GetAddressOf() );
    return true;
}

void ReleaseShaders()
{
    unlit = {};
}
}

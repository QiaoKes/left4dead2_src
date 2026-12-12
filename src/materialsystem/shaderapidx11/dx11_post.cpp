#include "dx11_post.h"
#include "dx11_backend.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <utility>
#include "tier0/dbg.h"

namespace DX11
{
namespace
{
#include "PostVS.inc"
#include "PostCopyPS.inc"
#include "PostReducePS.inc"
#include "PostExposurePS.inc"
#include "PostBloomPS.inc"
#include "PostBlurPS.inc"
#include "PostCompositePS.inc"

using Microsoft::WRL::ComPtr;
using Clock = std::chrono::steady_clock;

struct Surface
{
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11ShaderResourceView> view;
};

struct PostState
{
    Surface scene, meter, exposure[2], bloom[2];
    int width, height, quarterWidth, quarterHeight;
    int currentExposure = 0;
    Clock::time_point lastFrame{};
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> copy, reduce, adapt, bright, blur, composite;
    ComPtr<ID3D11SamplerState> linear;
    ComPtr<ID3D11Buffer> constants;
};
PostState post{};

struct alignas( 16 ) Settings
{
    float step[2], deltaTime, bloomScale;
    float exposureScale, padding[3];
};
static_assert( sizeof( Settings ) == 32 );

bool Failed( HRESULT hr, const char *name )
{
    if ( SUCCEEDED( hr ) )
        return false;
    Warning( "DX11: post-processing %s failed (0x%08lX)\n", name, static_cast<unsigned long>( hr ) );
    return true;
}

bool Allocate( Surface &out, int width, int height, DXGI_FORMAT format, bool mipmaps = false )
{
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.Format = format;
    desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.MipLevels = mipmaps ? 0 : 1;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    desc.MiscFlags = mipmaps ? D3D11_RESOURCE_MISC_GENERATE_MIPS : 0;
    ComPtr<ID3D11Texture2D> texture;
    return !Failed( Device()->CreateTexture2D( &desc, nullptr, &texture ), "texture" ) &&
           !Failed( Device()->CreateRenderTargetView( texture.Get(), nullptr, &out.target ), "RTV" ) &&
           !Failed( Device()->CreateShaderResourceView( texture.Get(), nullptr, &out.view ), "SRV" );
}

bool Update( const Settings &settings )
{
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if ( Failed( Context()->Map( post.constants.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped ), "constants map" ) )
        return false;
    std::memcpy( mapped.pData, &settings, sizeof( settings ) );
    Context()->Unmap( post.constants.Get(), 0 );
    return true;
}

void Pass( ID3D11PixelShader *shader, ID3D11RenderTargetView *output, int width, int height,
           const Surface &source, const Surface *exposure = nullptr, const Surface *bloom = nullptr )
{
    auto *context = Context();
    ID3D11ShaderResourceView *inputs[] = { source.view.Get(), exposure ? exposure->view.Get() : nullptr,
                                          bloom ? bloom->view.Get() : nullptr };
    context->OMSetRenderTargets( 1, &output, nullptr );
    SetViewport( 0, 0, width, height, 0, 1 );
    context->PSSetShader( shader, nullptr, 0 );
    context->PSSetShaderResources( 0, ARRAYSIZE( inputs ), inputs );
    context->Draw( 3, 0 );
    // Each ping-pong input can become an output on the next pass.
    ID3D11ShaderResourceView *empty[3]{};
    context->PSSetShaderResources( 0, ARRAYSIZE( empty ), empty );
}

bool Composite( ID3D11RenderTargetView *output, float bloomScale, float exposureScale )
{
    Settings settings{};
    const auto now = Clock::now();
    const float elapsed = std::chrono::duration<float>( now - post.lastFrame ).count();
    settings.deltaTime = post.lastFrame == Clock::time_point{} ? 0.0f : std::clamp( elapsed, 0.f, 0.1f );
    settings.bloomScale = std::clamp( bloomScale, 0.f, 8.f ) * 0.08f;
    settings.exposureScale = std::clamp( exposureScale, 0.01f, 32.f );
    if ( !Update( settings ) )
        return false;

    // The 1x1 mip and both history values stay GPU-resident. No frame readback.
    Pass( post.reduce.Get(), post.meter.target.Get(), 64, 64, post.scene );
    Context()->OMSetRenderTargets( 0, nullptr, nullptr );
    Context()->GenerateMips( post.meter.view.Get() );
    auto &previous = post.exposure[post.currentExposure];
    post.currentExposure ^= 1;
    auto &current = post.exposure[post.currentExposure];
    Pass( post.adapt.Get(), current.target.Get(), 1, 1, post.meter, &previous );
    post.lastFrame = now;

    if ( settings.bloomScale > 0 )
    {
        const int w = post.quarterWidth, h = post.quarterHeight;
        Pass( post.bright.Get(), post.bloom[0].target.Get(), w, h, post.scene, &current );
        settings.step[0] = 1.f / w;
        if ( !Update( settings ) )
            return false;
        Pass( post.blur.Get(), post.bloom[1].target.Get(), w, h, post.bloom[0] );
        settings.step[0] = 0;
        settings.step[1] = 1.f / h;
        if ( !Update( settings ) )
            return false;
        Pass( post.blur.Get(), post.bloom[0].target.Get(), w, h, post.bloom[1] );
    }
    Pass( post.composite.Get(), output, post.width, post.height, post.scene, &current,
          settings.bloomScale > 0 ? &post.bloom[0] : nullptr );
    return true;
}
}

bool CreatePost( int width, int height )
{
    if ( !Device() || !Context() || width < 1 || height < 1 )
        return false;
    PostState next{};
    next.width = width;
    next.height = height;
    next.quarterWidth = ( width + 3 ) / 4;
    next.quarterHeight = ( height + 3 ) / 4;
    constexpr auto fp16 = DXGI_FORMAT_R16G16B16A16_FLOAT;
    if ( !Allocate( next.scene, width, height, fp16 ) ||
         !Allocate( next.meter, 64, 64, DXGI_FORMAT_R16_FLOAT, true ) )
        return false;
    constexpr float initial[] = { 1.f, 1.f, 1.f, 1.f };
    for ( int i = 0; i < 2; ++i )
    {
        if ( !Allocate( next.exposure[i], 1, 1, DXGI_FORMAT_R16_FLOAT ) ||
             !Allocate( next.bloom[i], next.quarterWidth, next.quarterHeight, fp16 ) )
            return false;
        Context()->ClearRenderTargetView( next.exposure[i].target.Get(), initial );
    }

    auto *device = Device();
    auto pixel = [device]( auto &shader, const auto &code, const char *name ) {
        return !Failed( device->CreatePixelShader( code, sizeof( code ), nullptr, &shader ), name );
    };
    if ( Failed( device->CreateVertexShader( g_PostVS, sizeof( g_PostVS ), nullptr, &next.vs ), "PostVS" ) ||
         !pixel( next.copy, g_PostCopyPS, "PostCopyPS" ) ||
         !pixel( next.reduce, g_PostReducePS, "PostReducePS" ) ||
         !pixel( next.adapt, g_PostExposurePS, "PostExposurePS" ) ||
         !pixel( next.bright, g_PostBloomPS, "PostBloomPS" ) ||
         !pixel( next.blur, g_PostBlurPS, "PostBlurPS" ) ||
         !pixel( next.composite, g_PostCompositePS, "PostCompositePS" ) )
        return false;

    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    D3D11_BUFFER_DESC buffer{};
    buffer.ByteWidth = sizeof( Settings );
    buffer.Usage = D3D11_USAGE_DYNAMIC;
    buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    buffer.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if ( Failed( device->CreateSamplerState( &sampler, &next.linear ), "sampler" ) ||
         Failed( device->CreateBuffer( &buffer, nullptr, &next.constants ), "constants" ) )
        return false;
    post = std::move( next );
    return true;
}

void ReleasePost() { post = {}; }
ID3D11RenderTargetView *SceneTarget() { return post.scene.target.Get(); }

bool ResolvePost( ID3D11RenderTargetView *srgbOutput, bool effects, float bloomScale, float exposureScale )
{
    if ( !srgbOutput || !SceneTarget() || !BindState( false, DepthMode::Disabled ) )
        return false;
    auto *context = Context();
    UINT count = 1;
    D3D11_VIEWPORT viewport{};
    context->RSGetViewports( &count, &viewport );
    context->IASetInputLayout( nullptr );
    context->IASetPrimitiveTopology( D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST );
    context->VSSetShader( post.vs.Get(), nullptr, 0 );
    context->PSSetSamplers( 0, 1, post.linear.GetAddressOf() );
    context->PSSetConstantBuffers( 0, 1, post.constants.GetAddressOf() );
    bool ok = true;
    if ( effects )
        ok = Composite( srgbOutput, bloomScale, exposureScale );
    else
        Pass( post.copy.Get(), srgbOutput, post.width, post.height, post.scene );
    if ( count )
        context->RSSetViewports( 1, &viewport );
    return ok;
}
}

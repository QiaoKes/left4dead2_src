#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <d3d11.h>
#include <array>
#include <gtest/gtest.h>
#include "../../src/materialsystem/shaderapidx11/native_shadow_sampling.h"
#include "../../src/materialsystem/shaderapidx11/native_textures.h"
#include "ShadowVS.h"
#include "ShadowPS0.h"
#include "ShadowPS1.h"
#include "ShadowPS2.h"

namespace
{
using Microsoft::WRL::ComPtr;

struct Receiver
{
    float offset = 0, depth = .5f, attenuation = 1, w = 1;
    float fade = 0;
};

// Independent 1D reference for a vertical blocker. A comparison sampler
// interpolates visibility; GatherRed averages four unweighted comparisons.
std::array<float, 4> Visibility( int mode, int edge, Receiver r, float radius, bool rotate )
{
    constexpr float taps[2][8] = {
        { .3475f, .8806f, -.0041f, .0472f, -.3730f, -.9217f, -.6289f, .5744f },
        { .0042f, .3430f, -.6197f, .4964f, .0874f, -.3177f, .7388f, -.7741f }
    };
    constexpr float centers[]{ 1.5f, 3.75f, 4.25f, 6.5f };
    std::array<float, 4> result{};
    for ( int i = 0; i < 4; ++i )
    {
        float sum = 0;
        for ( float tap : taps[rotate] )
        {
            float distance = centers[i] + r.offset + radius * tap - edge;
            if ( mode == 0 ) sum += (std::clamp)( distance + .5f, 0.f, 1.f );
            else if ( mode == 1 ) sum += distance >= 0;
            else sum += distance < -.5f ? 0.f : distance < .5f ? .5f : 1.f;
        }
        float lit = sum / 8;
        result[i] = lit + ( 1 - lit ) * r.fade * ( 1 - r.attenuation );
    }
    return result;
}

void CheckShadowMap( ImageFormat format )
{
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> ctx;
    const D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    ASSERT_EQ( S_OK, D3D11CreateDevice( nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, &level, 1,
                                       D3D11_SDK_VERSION, &device, nullptr, &ctx ) );

    ComPtr<ID3D11VertexShader> vs;
    ASSERT_EQ( S_OK, device->CreateVertexShader( g_ShadowVS, sizeof( g_ShadowVS ), nullptr, &vs ) );
    ctx->VSSetShader( vs.Get(), nullptr, 0 );
    ctx->IASetPrimitiveTopology( D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST );

    DX11::TextureStore store;
    int dummy = 0, depth = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 8, 8, 1, IMAGE_FORMAT_NV_NULL, false, true }, dummy ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 8, 8, 1, format, false, false, true }, depth ) );
    D3D11_TEXTURE2D_DESC desc{};
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;

    // Rotation texture decodes to (1,0), so a nonzero kernel has known offsets.
    const float rotation[] = { 1, 0.5f };
    D3D11_SUBRESOURCE_DATA initial{ rotation, sizeof( rotation ), 0 };
    desc.Width = desc.Height = 1;
    desc.Format = DXGI_FORMAT_R32G32_FLOAT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> noise;
    ComPtr<ID3D11ShaderResourceView> noiseView;
    ASSERT_EQ( S_OK, device->CreateTexture2D( &desc, &initial, &noise ) );
    ASSERT_EQ( S_OK, device->CreateShaderResourceView( noise.Get(), nullptr, &noiseView ) );
    ctx->PSSetShaderResources( 5, 1, noiseView.GetAddressOf() );

    desc.Width = 4;
    desc.Format = DXGI_FORMAT_R32_FLOAT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> target, readback;
    ComPtr<ID3D11RenderTargetView> rtv;
    ASSERT_EQ( S_OK, device->CreateTexture2D( &desc, nullptr, &target ) );
    ASSERT_EQ( S_OK, device->CreateRenderTargetView( target.Get(), nullptr, &rtv ) );
    desc.BindFlags = 0;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ASSERT_EQ( S_OK, device->CreateTexture2D( &desc, nullptr, &readback ) );

    D3D11_BUFFER_DESC buffer{};
    buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    buffer.ByteWidth = 32 * 16;
    ComPtr<ID3D11Buffer> constants, viewport;
    ASSERT_EQ( S_OK, device->CreateBuffer( &buffer, nullptr, &constants ) );
    buffer.ByteWidth = 16;
    const float center[] = { 0.25f, -1, 0, 0 };
    initial = { center, 0, 0 };
    ASSERT_EQ( S_OK, device->CreateBuffer( &buffer, &initial, &viewport ) );
    ctx->PSSetConstantBuffers( 0, 1, constants.GetAddressOf() );
    ctx->PSSetConstantBuffers( 4, 1, viewport.GetAddressOf() );

    DX11::SourceSampler source;
    source.minification = SHADER_TEXFILTERMODE_LINEAR; // CTexture::SetFilterState on NOMIP targets
    const auto sampler = DX11::SamplerDesc( source, 4, true, false, true );
    ComPtr<ID3D11SamplerState> nearest;
    ASSERT_EQ( S_OK, device->CreateSamplerState( &sampler, &nearest ) );
    ctx->PSSetSamplers( 5, 1, nearest.GetAddressOf() );

    const DX11::SM5Bytecode shaders[]{
        { g_ShadowPS0, sizeof( g_ShadowPS0 ) },
        { g_ShadowPS1, sizeof( g_ShadowPS1 ) },
        { g_ShadowPS2, sizeof( g_ShadowPS2 ) }
    };
    const D3D11_VIEWPORT receiver{ 0, 0, 4, 1, 0, 1 };
    auto check = [&]( int mode, float radius, std::array<float, 4> expected, Receiver r = {}, float tolerance = 1e-5f ) {
        SCOPED_TRACE( mode );
        SCOPED_TRACE( radius );
        const auto code = shaders[mode];
        UINT mask = 0;
        UINT texturesRead = 0;
        ASSERT_TRUE( DX11::PixelBindings( code, mask, texturesRead ) );
        ASSERT_EQ( mode == 0 ? ( 1u << 7 ) : 0u, mask );
        const auto depthSampler = DX11::SamplerDesc( source, 4, mode != 0, ( mask & ( 1u << 7 ) ) != 0, true );
        ComPtr<ID3D11SamplerState> filter;
        ASSERT_EQ( S_OK, device->CreateSamplerState( &depthSampler, &filter ) );
        ctx->PSSetSamplers( 7, 1, filter.GetAddressOf() );
        ComPtr<ID3D11PixelShader> ps;
        ASSERT_EQ( S_OK, device->CreatePixelShader( code.data, code.size, nullptr, &ps ) );
        ctx->PSSetShader( ps.Get(), nullptr, 0 );
        float c[32][4]{};
        c[0][0] = r.offset;
        c[0][1] = r.depth;
        c[0][2] = r.attenuation;
        c[0][3] = r.w;
        c[2][1] = r.fade;
        c[2][0] = radius / 16.f; // shader doubles the radius, texture width is eight
        c[31][0] = c[31][1] = 1;
        ctx->UpdateSubresource( constants.Get(), 0, nullptr, c, 0, 0 );
        ASSERT_EQ( S_OK, store.SetTarget( ctx.Get(), 0, { SHADER_RENDERTARGET_BACKBUFFER },
                                           SHADER_RENDERTARGET_NONE, rtv.Get(), nullptr, nullptr ) );
        ASSERT_EQ( S_OK, store.Bind( ctx.Get(), DX11::TextureStage::Pixel, 7, depth, false ) );
        ctx->RSSetViewports( 1, &receiver );
        const float sentinel[] = { -1, -1, -1, -1 };
        ctx->ClearRenderTargetView( rtv.Get(), sentinel );
        ctx->Draw( 3, 0 );
        // Keep t7 bound until SetTarget must remove the SRV before writing depth.
        ASSERT_EQ( S_OK, store.UnbindTargets( ctx.Get() ) );
        ctx->CopyResource( readback.Get(), target.Get() );
        D3D11_MAPPED_SUBRESOURCE pixels{};
        ASSERT_EQ( S_OK, ctx->Map( readback.Get(), 0, D3D11_MAP_READ, 0, &pixels ) );
        for ( unsigned i = 0; i < 4; ++i )
            EXPECT_NEAR( expected[i], static_cast<const float *>( pixels.pData )[i], tolerance ) << i;
        ctx->Unmap( readback.Get(), 0 );
    };

    auto shadowPass = [&]( bool draw, float bias = 0.f, float width = 4.f ) {
        SCOPED_TRACE( bias );
        ASSERT_EQ( S_OK, store.SetTarget( ctx.Get(), 0, { dummy }, depth, nullptr, nullptr, nullptr ) );
        ComPtr<ID3D11ShaderResourceView> bound;
        ctx->PSGetShaderResources( 7, 1, &bound );
        ASSERT_EQ( nullptr, bound.Get() );
        EXPECT_EQ( DXGI_ERROR_INVALID_CALL, store.Bind( ctx.Get(), DX11::TextureStage::Pixel, 7, depth, false ) );
        DX11::BufferClear clear{ { 0, 0, 8, 8 } };
        clear.depth = true;
        ASSERT_EQ( S_OK, store.ClearBuffers( ctx.Get(), clear ) );
        if ( !draw ) return;
        // Fill only the left four columns with a nearer surface at z=0.25.
        D3D11_RASTERIZER_DESC raster{};
        raster.FillMode = D3D11_FILL_SOLID;
        raster.CullMode = D3D11_CULL_BACK;
        raster.DepthClipEnable = TRUE;
        raster.DepthBias = DX11::DepthBiasUnits( bias, store.Describe( depth )->format );
        ComPtr<ID3D11RasterizerState> state;
        ASSERT_EQ( S_OK, device->CreateRasterizerState( &raster, &state ) );
        const D3D11_VIEWPORT occluder{ 0, 0, width, 8, 0, 1 };
        ctx->RSSetViewports( 1, &occluder );
        ctx->RSSetState( state.Get() );
        ctx->PSSetShader( nullptr, nullptr, 0 );
        ctx->Draw( 3, 0 );
        ctx->RSSetState( nullptr );
    };
    shadowPass( false );
    check( 0, 0, { 1, 1, 1, 1 } );
    shadowPass( true );
    check( 0, 0, { 0, .25f, .75f, 1 } ); // linearly interpolated depth comparisons
    check( 1, 0, { 0, 0, 1, 1 } );       // one depth comparison per disk tap
    check( 2, 0, { 0, .5f, .5f, 1 } );   // four equally weighted comparisons per tap
    // At a one-texel radius, three offsets exceed +0.25 and five exceed -0.25.
    check( 1, 1, { 0, .375f, .625f, 1 } );
    shadowPass( false );
    check( 0, 0, { 1, 1, 1, 1 } );
    // Both UNORM precisions must move the caster across the z=0.5 receiver
    // at the same normalized bias, even though their integer offsets differ.
    shadowPass( true, .125f );
    check( 0, 0, { 0, .25f, .75f, 1 } );
    shadowPass( true, .375f );
    check( 0, 0, { 1, 1, 1, 1 } );
    // Sweep both ways without resetting the device. Exercise the shader's
    // perspective divide, clipping at the far plane and nonzero fading.
    for ( bool rotated : { false, true } )
    {
        float noiseXY[]{ rotated ? .5f : 1.f, rotated ? 1.f : .5f };
        ctx->UpdateSubresource( noise.Get(), 0, nullptr, noiseXY, sizeof( noiseXY ), 0 );
        for ( int edge : { 2, 3, 4, 5, 6, 5, 4, 3, 2 } )
        {
            SCOPED_TRACE( edge );
            shadowPass( true, 0, float( edge ) );
            for ( int mode = 0; mode < 3; ++mode )
            {
                constexpr Receiver r{ .125f, 1.25f, .25f, 2.f, .5f };
                // WARP samples at 8 fractional bits of texel precision.
                check( mode, .75f, Visibility( mode, edge, r, .75f, rotated ), r,
                       mode == 0 ? 1.f / 256 : 1e-5f );
                check( mode, 0, { 1, 1, 1, 1 }, Receiver{ 0, .125f } );
            }
        }
    }
    ctx->ClearState();
    store.Reset();
}

TEST( NativeShadowPixel, DepthClearOccluderAndFilterEdgesOnWarp )
{
    for ( auto format : { IMAGE_FORMAT_NV_DST16, IMAGE_FORMAT_NV_DST24 } )
    {
        SCOPED_TRACE( format );
        CheckShadowMap( format );
    }
}
}

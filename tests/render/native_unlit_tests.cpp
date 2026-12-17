#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <gtest/gtest.h>
#include <array>
#include <span>
#include "../../src/materialsystem/shaderapidx11/native_input.h"
#include "../../src/materialsystem/shaderapidx11/native_mesh.h"
#include "../../src/materialsystem/shaderapidx11/native_matrix.h"
#include "../../src/materialsystem/shaderapidx11/native_textures.h"

namespace
{
using Microsoft::WRL::ComPtr;

// This isolates the production Offline SM5 -> IA -> constants -> mesh -> RTV
// path from Steam and the UI. The actual material callback is checked in game.
TEST( NativeUnlit, SwitchesBaseTexturesAndTestsAlphaOnWarp )
{
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> ctx;
    const D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    ASSERT_EQ( S_OK, D3D11CreateDevice( nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, &level, 1,
                                      D3D11_SDK_VERSION, &device, nullptr, &ctx ) );
    const auto vs = DX11::FindSM5( true, "vertexlit_and_unlit_generic_vs30", 98304 + 16, 0 );
    const auto ps = DX11::FindSM5( false, "vertexlit_and_unlit_generic_ps30", 7864320 + 256, 0 );
    ASSERT_TRUE( vs.data && ps.data );
    ComPtr<ID3D11VertexShader> vertex;
    ComPtr<ID3D11PixelShader> pixel;
    ASSERT_EQ( S_OK, device->CreateVertexShader( vs.data, vs.size, nullptr, &vertex ) );
    ASSERT_EQ( S_OK, device->CreatePixelShader( ps.data, ps.size, nullptr, &pixel ) );
    ctx->VSSetShader( vertex.Get(), nullptr, 0 );
    ctx->PSSetShader( pixel.Get(), nullptr, 0 );

    struct Vertex { float xyz[3]; unsigned char bgra[4]; float uv[2]; };
    static_assert( sizeof( Vertex ) == 24 );
    const Vertex vertices[]{
        { { -1, -1, .5f }, { 0, 255, 255, 255 }, { 0, 1 } },
        { {  3, -1, .5f }, { 0, 255, 255, 255 }, { 2, 1 } },
        { { -1,  3, .5f }, { 0, 255, 255, 255 }, { 0,-1 } }
    };
    const uint16_t indices[]{ 99, 0, 1, 2 };
    const DX11::MeshUpload upload{ std::as_bytes( std::span{ vertices } ), indices, sizeof( Vertex ) };
    const DX11::SourceMeshDraw draw{ MATERIAL_TRIANGLES, 0, 1, 3, 3, 1 };
    const VertexFormat_t format = VERTEX_POSITION | VERTEX_COLOR | VERTEX_TEXCOORD_SIZE( 0, 2 ) | VERTEX_FORMAT_USE_EXACT_FORMAT;
    ComPtr<ID3D11InputLayout> layout;
    ASSERT_EQ( S_OK, DX11::InputLayout( device.Get(), vs, { format, 0, sizeof( Vertex ), 0, 0 }, layout ) );
    ctx->IASetInputLayout( layout.Get() );

    const D3D11_VIEWPORT viewport{ 0, 0, 8, 4, 0, 1 };
    ctx->RSSetViewports( 1, &viewport );
    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.DepthClipEnable = TRUE;
    ComPtr<ID3D11RasterizerState> rs;
    ASSERT_EQ( S_OK, device->CreateRasterizerState( &raster, &rs ) );
    ctx->RSSetState( rs.Get() );
    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampler.MaxAnisotropy = 1;
    ComPtr<ID3D11SamplerState> ss;
    ASSERT_EQ( S_OK, device->CreateSamplerState( &sampler, &ss ) );
    ctx->PSSetSamplers( 0, 1, ss.GetAddressOf() );

    DX11::SourceRenderContext state;
    const float unit[] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    const float white[] = { 1, 1, 1, 1 };
    ASSERT_TRUE( state.SetVertexConstants( 8, unit, 4 ) );
    ASSERT_TRUE( state.SetVertexConstants( 58, unit, 3 ) );
    ASSERT_TRUE( state.SetVertexConstants( 48, unit, 2 ) );
    ASSERT_TRUE( state.SetPixelConstants( 1, white, 1 ) );
    ASSERT_TRUE( state.SetPixelConstants( 30, white, 1 ) );
    ASSERT_TRUE( state.SetPixelConstants( 20, unit + 12, 1 ) );
    DX11::MatrixClipPlanes planes{};
    DX11::DynamicMeshBuffers buffers;
    const float center[] = { .125f, -.25f, 0, 0 };
    D3D11_BUFFER_DESC cb{};
    cb.ByteWidth = 16;
    cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    D3D11_SUBRESOURCE_DATA init{ center };
    ComPtr<ID3D11Buffer> correction, alpha;
    ASSERT_EQ( S_OK, device->CreateBuffer( &cb, &init, &correction ) );
    ASSERT_EQ( S_OK, device->CreateBuffer( &cb, nullptr, &alpha ) );
    ctx->VSSetConstantBuffers( 2, 1, correction.GetAddressOf() );
    ctx->PSSetConstantBuffers( 2, 1, alpha.GetAddressOf() );

    DX11::TextureStore store;
    int rt = 0, a = 0, b = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 8, 4, 1, IMAGE_FORMAT_RGBA8888, false, true }, rt ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 2, 1, 1, IMAGE_FORMAT_RGBA8888 }, a ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 2, 1, 1, IMAGE_FORMAT_RGBA8888 }, b ) );
    const unsigned char texels[][8] = { { 252, 8, 255, 255, 8, 252, 255, 255 }, { 51, 36, 94, 128, 128, 64, 255, 128 } };
    for ( int i = 0; i < 2; ++i )
    {
        DX11::TextureUpload data{ 0, 0, 0, 0, 2, 1, IMAGE_FORMAT_RGBA8888, std::as_bytes( std::span{ texels[i] } ) };
        ASSERT_EQ( S_OK, store.Upload( ctx.Get(), i ? b : a, data ) );
    }
    ASSERT_EQ( S_OK, store.SetTarget( ctx.Get(), 0, { rt, false }, SHADER_RENDERTARGET_NONE, nullptr, nullptr, nullptr ) );
    for ( int pass = 0; pass < 4; ++pass )
    {
        SCOPED_TRACE( pass );
        const float test[] = { .75f, float( SHADER_ALPHAFUNC_GEQUAL ), float( pass == 1 ), 0 };
        ctx->UpdateSubresource( alpha.Get(), 0, nullptr, test, 0, 0 );
        ASSERT_EQ( S_OK, store.Bind( ctx.Get(), DX11::TextureStage::Pixel, 0, pass == 1 || pass == 2 ? b : a, false ) );
        ASSERT_EQ( S_OK, buffers.BindConstants( ctx.Get(), state, &planes ) );
        ASSERT_EQ( S_OK, buffers.Submit( ctx.Get(), draw, upload ) );
        unsigned char image[4][8][4]{};
        ASSERT_EQ( S_OK, store.ReadPixels( ctx.Get(), { 0, 0, 8, 4 }, 8, 4, &image[0][0][0], IMAGE_FORMAT_RGBA8888, 0 ) );
        // Interior pixels avoid edge conventions. Vertex B=0 checks D3DCOLOR.
        for ( int x : { 1, 6 } )
        {
            const auto *texel = texels[pass == 2] + ( x < 4 ? 0 : 4 );
            for ( int i = 0; i < 4; ++i )
                EXPECT_NEAR( int( image[2][x][i] ), i == 2 ? 0 : int( texel[i] ), 1 ) << x << " channel " << i;
        }
    }
    // Reuse the same full-screen mesh and two-color framebuffer to verify
    // post-processing flags shared by one native program through PS b6.
    const float transform[] = { 0, 0, 1, 1 };
    const float desaturate[] = { 1, 0, 0, 0 };
    ASSERT_TRUE( state.SetPixelConstants( 2, transform, 1 ) );
    ASSERT_TRUE( state.SetPixelConstants( 16, desaturate, 1 ) );
    ASSERT_EQ( S_OK, store.Bind( ctx.Get(), DX11::TextureStage::Pixel, 1, b, false ) );
    ctx->PSSetSamplers( 1, 1, ss.GetAddressOf() );
    ComPtr<ID3D11Buffer> combo;
    ASSERT_EQ( S_OK, device->CreateBuffer( &cb, nullptr, &combo ) );
    ctx->PSSetConstantBuffers( 6, 1, combo.GetAddressOf() );
    for ( UINT index : { 0u, 1024u + 512u, 2048u + 4096u, 8192u + 1024u + 4u, 0u } )
    {
        SCOPED_TRACE( index );
        const auto code = DX11::FindSM5( false, "engine_post_ps20b", index & ~1023u, index & 1023u );
        ASSERT_TRUE( code.data );
        ComPtr<ID3D11PixelShader> post;
        ASSERT_EQ( S_OK, device->CreatePixelShader( code.data, code.size, nullptr, &post ) );
        ctx->PSSetShader( post.Get(), nullptr, 0 );
        const UINT flags[] = { index, 0, 0, 0 };
        ctx->UpdateSubresource( combo.Get(), 0, nullptr, flags, 0, 0 );
        ASSERT_EQ( S_OK, buffers.BindConstants( ctx.Get(), state, &planes ) );
        ASSERT_EQ( S_OK, buffers.Submit( ctx.Get(), draw, upload ) );
        unsigned char image[4][8][4]{};
        ASSERT_EQ( S_OK, store.ReadPixels( ctx.Get(), { 0, 0, 8, 4 }, 8, 4, &image[0][0][0], IMAGE_FORMAT_RGBA8888, 0 ) );
        for ( int x : { 1, 6 } )
        {
            const auto *color = texels[1] + ( x < 4 ? 0 : 4 );
            const float gray = 0.30f * color[0] + 0.59f * color[1] + 0.11f * color[2];
            for ( int i = 0; i < 3; ++i )
                EXPECT_NEAR( image[2][x][i], index & 512u ? gray : float( color[i] ), 1 );
        }
    }
    buffers.ReleaseBindings( ctx.Get() );
}
}

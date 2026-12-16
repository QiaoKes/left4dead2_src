#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <gtest/gtest.h>
#include <d3dcompiler.h>
#include <cmath>
#include <algorithm>
#include "../../src/materialsystem/shaderapidx11/native_msaa.h"

namespace
{
using Microsoft::WRL::ComPtr;

// A steep edge sweeps through different subpixel positions in each row.
// Measure coverage against the analytical area, independently of sample layout.
TEST( NativeMSAA, ResolveReducesCoverageErrorOnWarp )
{
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ASSERT_EQ( S_OK, D3D11CreateDevice( nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                                      D3D11_SDK_VERSION, &device, nullptr, &context ) );
    for ( int invalid : { -1, 3, 6, 16 } )
        EXPECT_FALSE( DX11::SupportsSamples( device.Get(), invalid ) );

    constexpr char shader[] = R"(
        float4 vs(uint index : SV_VertexID) : SV_Position {
            float2 p = index == 0 ? float2(-64,0) : index == 1 ? float2(5,0) : float2(53,128);
            return float4(p.x / 32 - 1, 1 - p.y / 32, .5, 1);
        }
        float4 ps() : SV_Target { return 1; }
    )";
    ComPtr<ID3DBlob> v, p;
    ASSERT_EQ( S_OK, D3DCompile( shader, sizeof(shader)-1, nullptr, nullptr, nullptr, "vs", "vs_5_0", 0, 0, &v, nullptr ) );
    ASSERT_EQ( S_OK, D3DCompile( shader, sizeof(shader)-1, nullptr, nullptr, nullptr, "ps", "ps_5_0", 0, 0, &p, nullptr ) );
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ASSERT_EQ( S_OK, device->CreateVertexShader( v->GetBufferPointer(), v->GetBufferSize(), nullptr, &vs ) );
    ASSERT_EQ( S_OK, device->CreatePixelShader( p->GetBufferPointer(), p->GetBufferSize(), nullptr, &ps ) );
    context->VSSetShader( vs.Get(), nullptr, 0 );
    context->PSSetShader( ps.Get(), nullptr, 0 );
    context->IASetPrimitiveTopology( D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST );
    D3D11_VIEWPORT viewport{ 0, 0, 64, 64, 0, 1 };
    context->RSSetViewports( 1, &viewport );
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = desc.Height = 64;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_TYPELESS;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> output, readback;
    ASSERT_EQ( S_OK, device->CreateTexture2D( &desc, nullptr, &output ) );
    desc.BindFlags = 0;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ASSERT_EQ( S_OK, device->CreateTexture2D( &desc, nullptr, &readback ) );

    double baseline = 0;
    unsigned tested = 0;
    for ( UINT samples : { 1u, 2u, 4u, 8u } )
    {
        SCOPED_TRACE( samples );
        if ( !DX11::SupportsSamples( device.Get(), samples ) ) continue;
        DX11::DisplaySurface surface;
        ASSERT_EQ( S_OK, surface.Create( device.Get(), output.Get(), samples ) );
        for ( ID3D11View *view : { static_cast<ID3D11View *>( surface.color.Get() ),
                                   static_cast<ID3D11View *>( surface.srgb.Get() ),
                                   static_cast<ID3D11View *>( surface.depth.Get() ) } )
        {
            ASSERT_NE( nullptr, view );
            ComPtr<ID3D11Resource> resource;
            view->GetResource( &resource );
            ComPtr<ID3D11Texture2D> texture;
            ASSERT_EQ( S_OK, resource.As( &texture ) );
            D3D11_TEXTURE2D_DESC actual{};
            texture->GetDesc( &actual );
            EXPECT_EQ( samples, actual.SampleDesc.Count );
            EXPECT_EQ( 0u, actual.SampleDesc.Quality );
        }
        constexpr float black[4]{};
        context->ClearRenderTargetView( surface.color.Get(), black );
        context->ClearDepthStencilView( surface.depth.Get(), D3D11_CLEAR_DEPTH, 1, 0 );
        context->OMSetRenderTargets( 1, surface.color.GetAddressOf(), surface.depth.Get() );
        context->Draw( 3, 0 );
        context->OMSetRenderTargets( 0, nullptr, nullptr );
        surface.Resolve( context.Get() );
        context->CopyResource( readback.Get(), output.Get() );
        D3D11_MAPPED_SUBRESOURCE data{};
        ASSERT_EQ( S_OK, context->Map( readback.Get(), 0, D3D11_MAP_READ, 0, &data ) );
        double error = 0;
        int partial = 0;
        for ( int y = 0; y < 64; ++y )
        {
            const auto *row = static_cast<const BYTE *>( data.pData ) + y * data.RowPitch;
            EXPECT_EQ( 255, row[0] );
            EXPECT_EQ( 0, row[63*4] );
            for ( int x = 0; x < 64; ++x )
            {
                double area = 0;
                for ( int i = 0; i < 32; ++i )
                    area += std::clamp( 5 + (y + (i + .5)/32) * .375 - x, 0., 1. ) / 32;
                const double value = row[x*4] / 255.;
                partial += value > 0 && value < 1;
                error += std::abs( area - value );
            }
        }
        context->Unmap( readback.Get(), 0 );
        RecordProperty( "edge_error_" + std::to_string( samples ), std::to_string( error ) );
        if ( samples == 1 )
        {
            EXPECT_EQ( 0, partial );
            baseline = error;
        }
        else
        {
            EXPECT_GT( partial, 0 );
            EXPECT_LT( error, baseline );
            ++tested;
        }
    }
    EXPECT_GT( tested, 0u );
}
}

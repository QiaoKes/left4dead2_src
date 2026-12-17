// Original VCS vs production SM5. Opt in via scripts/infected_replay.py.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <d3d9.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <vector>
#include "../../src/materialsystem/shaderapidx11/native_sm5.h"

namespace
{
using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;
constexpr UINT W = 32;
struct Vertex { float x, y, z, nx, ny, nz, u, v; };
constexpr Vertex triangle[] = {
    {-1, 1, 0.5f, 0, 0, 1, 0, 0}, {3, 1, 0.5f, 0, 0, 1, 2, 0}, {-1, -3, 0.5f, 0, 0, 1, 0, 2}
};
struct Scenario
{
    const char *name;
    int vs, ps, dynamic;
    bool blood;
};
using Color = std::array<float, 4>;
using Image = std::array<DWORD, W*W>;
using Registers = std::array<Color, 256>;

struct Fixture
{
    Registers vc{}, pc{};
    std::array<std::array<DWORD, 4>, 8> maps{};
    explicit Fixture( const Scenario &s )
    {
        for ( int i = 0; i < 4; ++i )
        {
            vc[8+i][i] = 1;
            pc[15+i][i] = 1;
            if ( i < 3 ) vc[58+i][i] = 1;
        }
        vc[0] = {0,1,2,0.5f}; // DX9 common_vs_fxc.h numeric constants
        vc[2] = pc[11] = pc[14] = {0,0,5,1};
        for ( int i = 21; i < 27; ++i ) vc[i] = {0.7f,0.8f,0.9f,1};
        vc[50][0] = vc[51][1] = 1;
        vc[48] = vc[49] = {0.5f,0.5f,0.5f,0.5f};
        vc[52] = vc[56] = {0,0,0.5f,1};
        vc[53] = vc[57] = {0,0,1,1};
        vc[54] = vc[14] = {0,1,0,0};
        vc[55] = vc[15] = {1,0,0,1};
        pc[1] = {1,1,1,1};
        pc[3] = {0.2f,0.8f,0.6f,0.5f};
        pc[4] = {0.85f,0.18f,0.11f,0.5f};
        pc[7] = pc[8] = {1,1,0,0};
        pc[10] = {0,0,0.1f,0.8f};
        pc[12][1] = 4;
        pc[13] = {1,0,0,20};
        pc[15] = {0.5f,0,0,0.505f};
        pc[16] = {0,-0.5f,0,0.505f};
        pc[27] = {4,4,4,4};
        pc[28] = {1,1,1,0};
        if ( s.ps == 7680 )
        {
            vc[16] = {0.6f,0,1,0};
            pc[29] = {0.5f,0.25f,0.75f,0};
        }
        pc[30] = {1,1,1,1};
        pc[32] = {1.f/W,1.f/W,0,0};
        for ( auto &m : maps ) m.fill( 0xffffffff );
        maps[0].fill( s.blood ? 0xc0e0ffd0 : 0xc08060d0 );
        maps[1] = {0xff202020,0xffeeeeee,0xff202020,0xffeeeeee};
        maps[4] = {0xffc0b898,0xffa07060,0xff507090,0xffa0c090};
        maps[5] = {0xffa07050,0xffcc9050,0xff4444bb,0xff406055};
        maps[6] = {0xff101010,0xff404040,0xfff0f0f0,0xff000000};
        maps[7].fill( 0xffcccccc );
    }
};

void Check( HRESULT hr )
{
    if ( FAILED( hr ) ) throw std::runtime_error( "infected replay HRESULT " + std::to_string( hr ) );
}

std::vector<DWORD> Program( const fs::path &folder, const char *name, int fixed, int dynamic )
{
    auto path = folder/( std::string( name ) + "-" + std::to_string( fixed ) + "-" + std::to_string( dynamic ) + ".bin" );
    auto size = fs::file_size( path );
    if ( size < 8 || size > 131072 || size%4 ) throw std::runtime_error( "invalid VCS record" );
    std::vector<DWORD> code( size/4 );
    if ( !std::ifstream( path, std::ios::binary ).read( reinterpret_cast<char *>( code.data() ), size ) || code.back() != 0xffff )
        throw std::runtime_error( "bad VCS record" );
    return code;
}

Image Pixels( const void *ptr, UINT pitch )
{
    Image result{};
    for ( UINT y=0; y<W; ++y )
        memcpy( result.data()+W*y, static_cast<const BYTE *>( ptr )+pitch*y, W*4 );
    return result;
}

struct Retail
{
    HWND hwnd = CreateWindowExW( 0, L"STATIC", L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, nullptr, nullptr );
    ComPtr<IDirect3D9> api;
    ComPtr<IDirect3DDevice9> dev;
    ComPtr<IDirect3DSurface9> color, cpu;
    Retail()
    {
        api.Attach( Direct3DCreate9( D3D_SDK_VERSION ) );
        if ( !api || !hwnd ) throw std::runtime_error( "D3D9 unavailable" );
        D3DPRESENT_PARAMETERS pp{};
        pp.Windowed = TRUE;
        pp.hDeviceWindow = hwnd;
        pp.BackBufferWidth = pp.BackBufferHeight = W;
        pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
        Check( api->CreateDevice( 0, D3DDEVTYPE_HAL, hwnd,
               D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_FPU_PRESERVE, &pp, &dev ) );
        Check( dev->CreateRenderTarget( W, W, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &color, nullptr ) );
        Check( dev->CreateOffscreenPlainSurface( W, W, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &cpu, nullptr ) );
        Check( dev->SetRenderTarget( 0, color.Get() ) );
        Check( dev->SetRenderState( D3DRS_CULLMODE, D3DCULL_NONE ) );
        Check( dev->SetFVF( D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_TEX1 ) );
    }
    ~Retail() { dev.Reset(); DestroyWindow( hwnd ); }

    Image Draw( const fs::path &folder, const Scenario &s, const Fixture &f )
    {
        ComPtr<IDirect3DVertexShader9> vs;
        ComPtr<IDirect3DPixelShader9> ps;
        Check( dev->CreateVertexShader( Program( folder, "infected_vs30", s.vs, 0 ).data(), &vs ) );
        Check( dev->CreatePixelShader( Program( folder, "infected_ps30", s.ps, s.dynamic ).data(), &ps ) );
        Check( dev->SetVertexShader( vs.Get() ) );
        Check( dev->SetPixelShader( ps.Get() ) );
        Check( dev->SetVertexShaderConstantF( 0, f.vc[0].data(), 256 ) );
        Check( dev->SetPixelShaderConstantF( 0, f.pc[0].data(), 224 ) );
        D3DLOCKED_RECT lock{};
        for ( UINT i=0; i<f.maps.size(); ++i )
        {
            ComPtr<IDirect3DTexture9> tex;
            Check( dev->CreateTexture( 2, 2, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &tex, nullptr ) );
            Check( tex->LockRect( 0, &lock, nullptr, 0 ) );
            for ( UINT y=0; y<2; ++y ) memcpy( static_cast<BYTE *>( lock.pBits )+y*lock.Pitch, f.maps[i].data()+2*y, 8 );
            Check( tex->UnlockRect( 0 ) );
            Check( dev->SetTexture( i, tex.Get() ) );
            for ( auto state : {D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV} )
                Check( dev->SetSamplerState( i, state, D3DTADDRESS_CLAMP ) );
        }
        Check( dev->Clear( 0, nullptr, D3DCLEAR_TARGET, 0, 1, 0 ) );
        Check( dev->BeginScene() );
        Check( dev->DrawPrimitiveUP( D3DPT_TRIANGLELIST, 1, triangle, sizeof( Vertex ) ) );
        Check( dev->EndScene() );
        Check( dev->GetRenderTargetData( color.Get(), cpu.Get() ) );
        Check( cpu->LockRect( &lock, nullptr, D3DLOCK_READONLY ) );
        auto pixels = Pixels( lock.pBits, lock.Pitch );
        Check( cpu->UnlockRect() );
        return pixels;
    }
};

struct Warp
{
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<ID3D11Texture2D> color, cpu;
    ComPtr<ID3D11RenderTargetView> rt;
    ComPtr<ID3D11Buffer> Buffer( const void *data, UINT size, UINT bind )
    {
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = size;
        desc.BindFlags = bind;
        D3D11_SUBRESOURCE_DATA init{data};
        ComPtr<ID3D11Buffer> b;
        Check( dev->CreateBuffer( &desc, &init, &b ) );
        return b;
    }
    Warp()
    {
        Check( D3D11CreateDevice( nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                                  D3D11_SDK_VERSION, &dev, nullptr, &ctx ) );
        D3D11_TEXTURE2D_DESC desc{W,W,1,1,DXGI_FORMAT_B8G8R8A8_UNORM,{1,0},D3D11_USAGE_DEFAULT,D3D11_BIND_RENDER_TARGET};
        Check( dev->CreateTexture2D( &desc, nullptr, &color ) );
        Check( dev->CreateRenderTargetView( color.Get(), nullptr, &rt ) );
        ctx->OMSetRenderTargets( 1, rt.GetAddressOf(), nullptr );
        desc.Usage = D3D11_USAGE_STAGING;
        desc.BindFlags = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        Check( dev->CreateTexture2D( &desc, nullptr, &cpu ) );
        UINT stride = sizeof( Vertex ), offset = 0;
        auto vb = Buffer( triangle, sizeof( triangle ), D3D11_BIND_VERTEX_BUFFER );
        ctx->IASetVertexBuffers( 0, 1, vb.GetAddressOf(), &stride, &offset );
        ctx->IASetPrimitiveTopology( D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST );
        D3D11_VIEWPORT vp{0,0,W,W,0,1};
        ctx->RSSetViewports( 1, &vp );
        D3D11_RASTERIZER_DESC rs{};
        rs.FillMode = D3D11_FILL_SOLID;
        rs.CullMode = D3D11_CULL_NONE;
        rs.DepthClipEnable = TRUE;
        ComPtr<ID3D11RasterizerState> raster;
        Check( dev->CreateRasterizerState( &rs, &raster ) );
        ctx->RSSetState( raster.Get() );
        D3D11_SAMPLER_DESC descSampler{};
        descSampler.AddressU = descSampler.AddressV = descSampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        descSampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
        descSampler.MaxAnisotropy = 1;
        ComPtr<ID3D11SamplerState> sampler;
        Check( dev->CreateSamplerState( &descSampler, &sampler ) );
        for ( UINT i=0; i<8; ++i ) ctx->PSSetSamplers( i, 1, sampler.GetAddressOf() );
        Color center{1.f/W,-1.f/W,0,0};
        Registers zeros{};
        auto correction = Buffer( center.data(), 16, D3D11_BIND_CONSTANT_BUFFER );
        auto zero = Buffer( zeros.data(), sizeof( zeros ), D3D11_BIND_CONSTANT_BUFFER );
        ctx->VSSetConstantBuffers( 1, 1, zero.GetAddressOf() );
        ctx->VSSetConstantBuffers( 2, 1, correction.GetAddressOf() );
        ctx->VSSetConstantBuffers( 3, 1, zero.GetAddressOf() );
        ctx->PSSetConstantBuffers( 2, 1, zero.GetAddressOf() );
        ctx->PSSetConstantBuffers( 4, 1, correction.GetAddressOf() );
    }

    Image Draw( const Scenario &s, const Fixture &f )
    {
        auto v = DX11::FindSM5( true, "infected_vs30", s.vs, 0 );
        auto p = DX11::FindSM5( false, "infected_ps30", s.ps, s.dynamic );
        if ( !v.data || !p.data ) throw std::runtime_error( "unregistered SM5 key" );
        ComPtr<ID3D11VertexShader> vs;
        ComPtr<ID3D11PixelShader> ps;
        Check( dev->CreateVertexShader( v.data, v.size, nullptr, &vs ) );
        Check( dev->CreatePixelShader( p.data, p.size, nullptr, &ps ) );
        ctx->VSSetShader( vs.Get(), nullptr, 0 );
        ctx->PSSetShader( ps.Get(), nullptr, 0 );
        auto vc = Buffer( f.vc.data(), sizeof( f.vc ), D3D11_BIND_CONSTANT_BUFFER );
        auto pc = Buffer( f.pc.data(), sizeof( f.pc ), D3D11_BIND_CONSTANT_BUFFER );
        ctx->VSSetConstantBuffers( 0, 1, vc.GetAddressOf() );
        ctx->PSSetConstantBuffers( 0, 1, pc.GetAddressOf() );
        const D3D11_INPUT_ELEMENT_DESC elements[] = {
            {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0},
            {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12},
            {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,24}
        };
        ComPtr<ID3D11InputLayout> layout;
        Check( dev->CreateInputLayout( elements, 3, v.data, v.size, &layout ) );
        ctx->IASetInputLayout( layout.Get() );
        for ( UINT i=0; i<f.maps.size(); ++i )
        {
            D3D11_TEXTURE2D_DESC desc{2,2,1,1,DXGI_FORMAT_B8G8R8A8_UNORM,{1,0},D3D11_USAGE_DEFAULT,D3D11_BIND_SHADER_RESOURCE};
            D3D11_SUBRESOURCE_DATA data{f.maps[i].data(),8};
            ComPtr<ID3D11Texture2D> tex;
            ComPtr<ID3D11ShaderResourceView> view;
            Check( dev->CreateTexture2D( &desc, &data, &tex ) );
            Check( dev->CreateShaderResourceView( tex.Get(), nullptr, &view ) );
            ctx->PSSetShaderResources( i, 1, view.GetAddressOf() );
        }
        Color clear{};
        ctx->ClearRenderTargetView( rt.Get(), clear.data() );
        ctx->Draw( 3, 0 );
        ctx->CopyResource( cpu.Get(), color.Get() );
        D3D11_MAPPED_SUBRESOURCE mapped{};
        Check( ctx->Map( cpu.Get(), 0, D3D11_MAP_READ, 0, &mapped ) );
        auto image = Pixels( mapped.pData, mapped.RowPitch );
        ctx->Unmap( cpu.Get(), 0 );
        return image;
    }
};

TEST( NativeInfected, DISABLED_CompareRetail )
{
    wchar_t path[32768];
    DWORD n = GetEnvironmentVariableW( L"L4D2_INFECTED_REPLAY", path, DWORD(std::size(path)) );
    ASSERT_GT( n, 0u );
    ASSERT_LT( n, std::size(path) );
    fs::path folder( path );
    Retail retail;
    Warp warp;
    std::ofstream results( folder/"results.tsv" );
    results.exceptions( std::ios::badbit | std::ios::failbit );
    results << "pass\tchanged\tpeak\tcovered\trgbLit\n";
    const Scenario tests[] = {
        {"base",0,0,0,false}, {"blood",0,0,0,true}, {"detail",0,60,0,true},
        {"wound",4,240,0,false}, {"depth-cutout",12,720,0,false}, {"shadow",0,30,5,false},
        {"fog-only",0,7680,0,false}, {"direct",0,15360,0,false},
        {"direct-wound",4,15600,0,false}, {"detail-alias",0,30780,0,true}
    };
    Image base{};
    // Translate the projected depth edge in half-pixel steps, then return.
    // The scene stays fixed. Both drivers receive identical source constants.
    constexpr Scenario projected{"moving-shadow",0,30,5,false};
    Image previous9{}, previous11{};
    int transitions = 0;
    for ( int frame = 0; frame < 60; ++frame )
    {
        SCOPED_TRACE( frame );
        Fixture f( projected );
        const int step = ( frame < 30 ? frame : 59-frame ) - 15;
        f.pc[15][3] += step * (0.5f/W);
        const Image a = retail.Draw( folder, projected, f );
        const Image b = warp.Draw( projected, f );
        int peak = 0, temporal = 0;
        for ( size_t i = 0; i < a.size(); ++i )
            for ( int shift : {0,8,16,24} )
            {
                auto channel = [shift]( DWORD px ) { return int( (px >> shift) & 255 ); };
                int delta = channel(a[i]) - channel(b[i]);
                peak = std::max( peak, std::abs(delta) );
                if ( frame )
                    temporal = std::max( temporal, std::abs(delta-channel(previous9[i])+channel(previous11[i])) );
            }
        EXPECT_LE( peak, 1 );
        EXPECT_LE( temporal, 2 );
        if ( frame && a != previous9 ) ++transitions;
        previous9 = a;
        previous11 = b;
    }
    EXPECT_GE( transitions, 24 );
    for ( const auto &s : tests )
    {
        SCOPED_TRACE( s.name );
        Fixture f( s );
        const auto dx9 = retail.Draw( folder, s, f );
        const auto dx11 = warp.Draw( s, f );
        if ( &s == tests ) base = dx9;
        else EXPECT_NE( dx9, base );
        UINT changed = 0, covered = 0, rgbLit = 0;
        int peak = 0;
        for ( size_t i=0; i<dx9.size(); ++i )
        {
            changed += dx9[i] != dx11[i];
            covered += dx9[i] != 0;
            rgbLit += ( dx9[i] & 0xffffff ) != 0;
            for ( int shift : {0,8,16,24} )
                peak = std::max( peak, std::abs( int((dx9[i]>>shift)&255)-int((dx11[i]>>shift)&255) ) );
        }
        results << s.name << '\t' << changed << '\t' << peak << '\t' << covered << '\t' << rgbLit << '\n';
        EXPECT_GT( rgbLit, 0u );
        if ( s.vs ) EXPECT_LT( covered, W*W );
        if ( s.dynamic ) EXPECT_LT( rgbLit, W*W );
        EXPECT_LE( peak, 1 );
        for ( const char *api : {"dx9","dx11"} )
        {
            const auto &pixels = std::string_view( api ) == "dx9" ? dx9 : dx11;
            std::ofstream file( folder/( std::string( s.name )+"-"+api+".bgra" ), std::ios::binary );
            file.exceptions( std::ios::badbit | std::ios::failbit );
            file.write( reinterpret_cast<const char *>( pixels.data() ), sizeof( pixels ) );
        }
    }
}
}

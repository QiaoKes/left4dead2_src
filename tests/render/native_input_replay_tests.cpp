// Offline fixture runner. Only scripts/input_replay.py writes this local packet.
// Replay the same vertex/index buffers, texture, PS/VS registers and draw sequence
// through original PC VCS on D3D9 and the current production SM5 + mesh path.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <gtest/gtest.h>
#include <d3d9.h>
#include <filesystem>
#include <algorithm>
#include "../../src/materialsystem/shaderapidx11/native_fixed_state.h"
#include "../../src/materialsystem/shaderapidx11/native_shadow_sampling.h"
#include <fstream>
#include <vector>
#include <array>
#include "../../src/materialsystem/shaderapidx11/native_input.h"
#include "../../src/materialsystem/shaderapidx11/native_mesh.h"
#include "../../src/materialsystem/shaderapidx11/native_matrix.h"
#include "../../src/materialsystem/shaderapidx11/native_textures.h"

namespace
{
using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;
struct Input
{
    std::ifstream stream;
    explicit Input( const fs::path &path ) : stream( path, std::ios::binary )
    {
        stream.exceptions( std::ios::failbit | std::ios::badbit );
    }
    void bytes( void *ptr, size_t count ) { stream.read( static_cast<char *>( ptr ), count ); }
    UINT number( UINT max )
    {
        UINT value;
        bytes( &value, sizeof( value ) );
        if ( value > max ) throw std::runtime_error( "fixture value out of range" );
        return value;
    }
    template<class T> std::vector<T> array( UINT limit )
    {
        std::vector<T> result( number( limit ) );
        if ( result.empty() ) throw std::runtime_error( "empty fixture array" );
        bytes( result.data(), sizeof( T ) * result.size() );
        return result;
    }
};
struct Program
{
    std::string name;
    int fixed, dynamic;
    std::vector<DWORD> code;
    explicit Program( Input &input )
    {
        auto chars = input.array<char>( 128 );
        name.assign( chars.begin(), chars.end() );
        fixed = input.number( INT_MAX );
        dynamic = input.number( INT_MAX );
        code = input.array<DWORD>( 32768 );
        if ( code.back() != 0xffff ) throw std::runtime_error( "invalid shader terminator" );
    }
};
struct Vertex { float xyz[3]; unsigned char bgra[4]; float uv[2]; };
static_assert( sizeof( Vertex ) == 24 );

struct Pass
{
    bool clear = false, readback = true;
    UINT cull = D3DCULL_NONE;
    Program vs, ps;
    UINT width, height, reference, alpha, blend, linear;
    UINT first, depthFunc, depthWrite, writeMask, srgbRead, srgbWrite, bgra, addressU, addressV;
    ShaderStencilState_t stencil;
    std::array<float, 256*4> vc;
    std::array<float, 224*4> pc;
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
    std::vector<unsigned char> rgba;
    explicit Pass( Input &input ) : vs( input ), ps( input )
    {
        width = input.number( 4096 );
        height = input.number( 4096 );
        reference = input.number( 255 );
        alpha = input.number( 1 );
        blend = input.number( 2 );
        linear = input.number( 1 );
        first = input.number( 65535 );
        depthFunc = input.number( 8 );
        depthWrite = input.number( 1 );
        writeMask = input.number( 15 );
        srgbRead = input.number( 1 );
        srgbWrite = input.number( 1 );
        bgra = input.number( 1 );
        addressU = input.number( 4 );
        addressV = input.number( 4 );
        stencil.m_bEnable = input.number( 1 ) != 0;
        stencil.m_CompareFunc = ShaderStencilFunc_t( input.number( 8 ) );
        stencil.m_FailOp = ShaderStencilOp_t( input.number( 8 ) );
        stencil.m_ZFailOp = ShaderStencilOp_t( input.number( 8 ) );
        stencil.m_PassOp = ShaderStencilOp_t( input.number( 8 ) );
        stencil.m_nReferenceValue = input.number( 255 );
        stencil.m_nTestMask = input.number( 255 );
        stencil.m_nWriteMask = input.number( 255 );
        input.bytes( vc.data(), sizeof( vc ) );
        input.bytes( pc.data(), sizeof( pc ) );
        vertices = input.array<Vertex>( 65535 );
        indices = input.array<uint16_t>( 65535 );
        rgba = input.array<unsigned char>( 4096*4096*4 );
        if ( rgba.size() != width*height*4 || indices.size() % 3 ||
             *std::max_element( indices.begin(), indices.end() ) >= vertices.size() )
            throw std::runtime_error( "invalid mesh or texture" );
    }
};

void Write( const fs::path &path, const void *base, UINT pitch, UINT w, UINT h )
{
    std::ofstream out( path, std::ios::binary );
    out.exceptions( std::ios::badbit | std::ios::failbit );
    for ( UINT y = 0; y < h; ++y )
        out.write( static_cast<const char *>( base ) + pitch*y, w*4 );
}

void Native( UINT w, UINT h, const std::vector<Pass> &passes, const fs::path &out )
{
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    const D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    const auto driver = GetEnvironmentVariableW( L"L4D2_INPUT_HARDWARE", nullptr, 0 ) ?
                        D3D_DRIVER_TYPE_HARDWARE : D3D_DRIVER_TYPE_WARP;
    ASSERT_EQ( S_OK, D3D11CreateDevice( nullptr, driver, nullptr, 0, &level, 1,
                                      D3D11_SDK_VERSION, &dev, nullptr, &ctx ) );
    DX11::TextureStore store;
    int rt, depth;
    ASSERT_EQ( S_OK, store.Create( dev.Get(), { w, h, 1, IMAGE_FORMAT_RGBA8888, false, true }, rt ) );
    ASSERT_EQ( S_OK, store.Create( dev.Get(), { w, h, 1, IMAGE_FORMAT_NV_DST24, false, false, true }, depth ) );
    ASSERT_EQ( S_OK, store.SetTarget( ctx.Get(), 0, { rt }, depth, nullptr, nullptr, nullptr ) );
    ComPtr<ID3D11RenderTargetView> rtv;
    ComPtr<ID3D11DepthStencilView> dsv;
    ctx->OMGetRenderTargets( 1, &rtv, &dsv );
    ASSERT_TRUE( rtv && dsv );
    const float black[4]{};
    ctx->ClearRenderTargetView( rtv.Get(), black );
    ctx->ClearDepthStencilView( dsv.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1, 0 );
    ComPtr<ID3D11Resource> resource;
    ComPtr<ID3D11Texture2D> surface, readback;
    dsv->GetResource( &resource );
    ASSERT_EQ( S_OK, resource.As( &surface ) );
    D3D11_TEXTURE2D_DESC desc{};
    surface->GetDesc( &desc );
    ASSERT_EQ( desc.Format, DXGI_FORMAT_R24G8_TYPELESS );
    desc.BindFlags = desc.MiscFlags = 0;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ASSERT_EQ( S_OK, dev->CreateTexture2D( &desc, nullptr, &readback ) );
    const D3D11_VIEWPORT viewport{ 0, 0, float(w), float(h), 0, 1 };
    ctx->RSSetViewports( 1, &viewport );
    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.DepthClipEnable = TRUE;
    ComPtr<ID3D11RasterizerState> rs;
    ASSERT_EQ( S_OK, dev->CreateRasterizerState( &raster, &rs ) );
    ctx->RSSetState( rs.Get() );
    const float center[]{ 1.f/w, -1.f/h, 0, 0 };
    D3D11_BUFFER_DESC cb{};
    cb.ByteWidth = 16;
    cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    D3D11_SUBRESOURCE_DATA init{ center };
    ComPtr<ID3D11Buffer> correction, alpha;
    ASSERT_EQ( S_OK, dev->CreateBuffer( &cb, &init, &correction ) );
    ASSERT_EQ( S_OK, dev->CreateBuffer( &cb, nullptr, &alpha ) );
    ctx->VSSetConstantBuffers( 2, 1, correction.GetAddressOf() );
    ctx->PSSetConstantBuffers( 2, 1, alpha.GetAddressOf() );
    DX11::DynamicMeshBuffers buffers;
    DX11::SourceRenderContext state;
    DX11::MatrixClipPlanes planes{};
    for ( size_t i = 0; i < passes.size(); ++i )
    {
        SCOPED_TRACE( i );
        const auto &p = passes[i];
        if ( p.clear )
        {
            ctx->ClearRenderTargetView( rtv.Get(), black );
            ctx->ClearDepthStencilView( dsv.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1, 0 );
        }
        const auto mode = p.cull == D3DCULL_NONE ? D3D11_CULL_NONE :
                          p.cull == D3DCULL_CW ? D3D11_CULL_FRONT : D3D11_CULL_BACK;
        if ( raster.CullMode != mode )
        {
            raster.CullMode = mode;
            ASSERT_EQ( S_OK, dev->CreateRasterizerState( &raster, rs.ReleaseAndGetAddressOf() ) );
            ctx->RSSetState( rs.Get() );
        }
        const auto v = DX11::FindSM5( true, p.vs.name.c_str(), p.vs.fixed, p.vs.dynamic );
        const auto f = DX11::FindSM5( false, p.ps.name.c_str(), p.ps.fixed, p.ps.dynamic );
        ASSERT_TRUE( v.data && f.data );
        ComPtr<ID3D11VertexShader> vs;
        ComPtr<ID3D11PixelShader> ps;
        ASSERT_EQ( S_OK, dev->CreateVertexShader( v.data, v.size, nullptr, &vs ) );
        ASSERT_EQ( S_OK, dev->CreatePixelShader( f.data, f.size, nullptr, &ps ) );
        ctx->VSSetShader( vs.Get(), nullptr, 0 );
        ctx->PSSetShader( ps.Get(), nullptr, 0 );
        const VertexFormat_t format = VERTEX_POSITION | VERTEX_COLOR | VERTEX_TEXCOORD_SIZE( 0, 2 ) | VERTEX_FORMAT_USE_EXACT_FORMAT;
        ComPtr<ID3D11InputLayout> layout;
        ASSERT_EQ( S_OK, DX11::InputLayout( dev.Get(), v, { format, 0, sizeof( Vertex ), 0, 0 }, layout ) );
        ctx->IASetInputLayout( layout.Get() );
        ASSERT_EQ( S_OK, store.SetTarget( ctx.Get(), 0, { rt, bool(p.srgbWrite) }, depth, nullptr, nullptr, nullptr ) );
        DX11::SourceSampler samplerState;
        auto address = []( UINT code ) {
            if ( code == D3DTADDRESS_WRAP ) return SHADER_TEXWRAPMODE_REPEAT;
            if ( code == D3DTADDRESS_BORDER ) return SHADER_TEXWRAPMODE_BORDER;
            return SHADER_TEXWRAPMODE_CLAMP;
        };
        samplerState.wrap[0] = address( p.addressU );
        samplerState.wrap[1] = address( p.addressV );
        samplerState.minification = samplerState.magnification = p.linear ? SHADER_TEXFILTERMODE_LINEAR : SHADER_TEXFILTERMODE_NEAREST;
        const auto sample = DX11::SamplerDesc( samplerState, 1, !p.linear, false, false );
        ComPtr<ID3D11SamplerState> sampler;
        ASSERT_EQ( S_OK, dev->CreateSamplerState( &sample, &sampler ) );
        ctx->PSSetSamplers( 0, 1, sampler.GetAddressOf() );
        DX11::SourceSnapshot snapshot;
        snapshot.depthTest = p.depthFunc != 0;
        snapshot.depthWrite = p.depthWrite != 0;
        snapshot.depthFunc = p.depthFunc ? ShaderDepthFunc_t(p.depthFunc-1) : SHADER_DEPTHFUNC_ALWAYS;
        snapshot.colorWrite = (p.writeMask & 7) != 0;
        snapshot.alphaWrite = (p.writeMask & 8) != 0;
        snapshot.translucent = p.blend != 0;
        snapshot.colorBlend.src = p.blend == 2 ? SHADER_BLEND_ONE : SHADER_BLEND_SRC_ALPHA;
        snapshot.colorBlend.dst = p.blend == 2 ? SHADER_BLEND_ONE : SHADER_BLEND_ONE_MINUS_SRC_ALPHA;
        const auto depthDesc = DX11::DepthStencilDesc( snapshot, state.Pipeline(), p.stencil, false );
        ComPtr<ID3D11DepthStencilState> ds;
        ASSERT_EQ( S_OK, dev->CreateDepthStencilState( &depthDesc, &ds ) );
        ctx->OMSetDepthStencilState( ds.Get(), p.stencil.m_nReferenceValue );
        const auto blend = DX11::BlendDesc( snapshot, state.Pipeline() );
        ComPtr<ID3D11BlendState> blendState;
        ASSERT_EQ( S_OK, dev->CreateBlendState( &blend, &blendState ) );
        ctx->OMSetBlendState( blendState.Get(), nullptr, ~0u );
        const float test[]{ p.reference/255.f, float(SHADER_ALPHAFUNC_GEQUAL), float(p.alpha), float(p.srgbWrite) };
        ctx->UpdateSubresource( alpha.Get(), 0, nullptr, test, 0, 0 );
        ASSERT_TRUE( state.SetVertexConstants( 0, p.vc.data(), 256 ) );
        ASSERT_TRUE( state.SetPixelConstants( 0, p.pc.data(), 224 ) );
        int texture;
        ASSERT_EQ( S_OK, store.Create( dev.Get(), { p.width, p.height, 1, p.bgra ? IMAGE_FORMAT_BGRA8888 : IMAGE_FORMAT_RGBA8888 }, texture ) );
        DX11::TextureUpload data{ 0, 0, 0, 0, p.width, p.height, IMAGE_FORMAT_RGBA8888, std::as_bytes( std::span{p.rgba} ) };
        ASSERT_EQ( S_OK, store.Upload( ctx.Get(), texture, data ) );
        ASSERT_EQ( S_OK, store.Bind( ctx.Get(), DX11::TextureStage::Pixel, 0, texture, p.srgbRead != 0 ) );
        const DX11::MeshUpload upload{ std::as_bytes( std::span{p.vertices} ), p.indices, sizeof( Vertex ) };
        const DX11::SourceMeshDraw draw{ MATERIAL_TRIANGLES, 0, 0, int(p.vertices.size()), int(p.indices.size()), 1 };
        ASSERT_EQ( S_OK, buffers.BindConstants( ctx.Get(), state, &planes ) );
        ASSERT_EQ( S_OK, buffers.Submit( ctx.Get(), draw, upload ) );
        if ( !p.readback ) continue;
        std::vector<unsigned char> color( w*h*4 );
        ASSERT_EQ( S_OK, store.ReadPixels( ctx.Get(), { 0, 0, int(w), int(h) }, w, h, color.data(), IMAGE_FORMAT_RGBA8888, 0 ) );
        Write( out/(std::to_string(i)+"-color.raw"), color.data(), w*4, w, h );
        ctx->CopyResource( readback.Get(), resource.Get() );
        D3D11_MAPPED_SUBRESOURCE map{};
        ASSERT_EQ( S_OK, ctx->Map( readback.Get(), 0, D3D11_MAP_READ, 0, &map ) );
        Write( out/(std::to_string(i)+"-depth.raw"), map.pData, map.RowPitch, w, h );
        ctx->Unmap( readback.Get(), 0 );
    }
    buffers.ReleaseBindings( ctx.Get() );
}

void Original( UINT w, UINT h, const std::vector<Pass> &passes, const fs::path &out )
{
    struct Window
    {
        HWND hwnd = CreateWindowExW( 0, L"STATIC", L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, nullptr, nullptr );
        ~Window() { if ( hwnd ) DestroyWindow( hwnd ); }
    } window;
    ASSERT_NE( window.hwnd, nullptr );
    ComPtr<IDirect3D9> api;
    api.Attach( Direct3DCreate9( D3D_SDK_VERSION ) );
    ASSERT_TRUE( api );
    D3DPRESENT_PARAMETERS pp{};
    pp.Windowed = TRUE;
    pp.hDeviceWindow = window.hwnd;
    pp.BackBufferWidth = w;
    pp.BackBufferHeight = h;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    ComPtr<IDirect3DDevice9> dev;
    ASSERT_EQ( S_OK, api->CreateDevice( D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window.hwnd,
                                      D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_FPU_PRESERVE, &pp, &dev ) );
    ComPtr<IDirect3DSurface9> color, depth, cpu;
    ASSERT_EQ( S_OK, dev->CreateRenderTarget( w, h, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &color, nullptr ) );
    ASSERT_EQ( S_OK, dev->CreateDepthStencilSurface( w, h, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, 0, FALSE, &depth, nullptr ) );
    ASSERT_EQ( S_OK, dev->CreateOffscreenPlainSurface( w, h, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &cpu, nullptr ) );
    ASSERT_EQ( S_OK, dev->SetRenderTarget( 0, color.Get() ) );
    ASSERT_EQ( S_OK, dev->SetDepthStencilSurface( depth.Get() ) );
    ASSERT_EQ( S_OK, dev->Clear( 0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, 0, 1, 0 ) );
    ASSERT_EQ( S_OK, dev->SetRenderState( D3DRS_CULLMODE, D3DCULL_NONE ) );
    ASSERT_EQ( S_OK, dev->SetRenderState( D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL ) );
    ASSERT_EQ( S_OK, dev->SetFVF( D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1 ) );
    for ( size_t i = 0; i < passes.size(); ++i )
    {
        SCOPED_TRACE( i );
        const auto &p = passes[i];
        if ( p.clear )
            ASSERT_EQ( S_OK, dev->Clear( 0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, 0, 1, 0 ) );
        ASSERT_EQ( S_OK, dev->SetRenderState( D3DRS_CULLMODE, p.cull ) );
        ComPtr<IDirect3DVertexShader9> vs;
        ComPtr<IDirect3DPixelShader9> ps;
        ASSERT_EQ( S_OK, dev->CreateVertexShader( p.vs.code.data(), &vs ) );
        ASSERT_EQ( S_OK, dev->CreatePixelShader( p.ps.code.data(), &ps ) );
        ASSERT_EQ( S_OK, dev->SetVertexShader( vs.Get() ) );
        ASSERT_EQ( S_OK, dev->SetPixelShader( ps.Get() ) );
        ASSERT_EQ( S_OK, dev->SetVertexShaderConstantF( 0, p.vc.data(), 256 ) );
        ASSERT_EQ( S_OK, dev->SetPixelShaderConstantF( 0, p.pc.data(), 224 ) );
        ASSERT_EQ( S_OK, dev->SetRenderState( D3DRS_ALPHATESTENABLE, p.alpha ) );
        ASSERT_EQ( S_OK, dev->SetRenderState( D3DRS_ALPHAREF, p.reference ) );
        ASSERT_EQ( S_OK, dev->SetRenderState( D3DRS_ALPHABLENDENABLE, p.blend != 0 ) );
        ASSERT_EQ( S_OK, dev->SetRenderState( D3DRS_SRCBLEND, p.blend == 2 ? D3DBLEND_ONE : D3DBLEND_SRCALPHA ) );
        ASSERT_EQ( S_OK, dev->SetRenderState( D3DRS_DESTBLEND, p.blend == 2 ? D3DBLEND_ONE : D3DBLEND_INVSRCALPHA ) );
        ASSERT_EQ( S_OK, dev->SetRenderState( D3DRS_COLORWRITEENABLE, p.writeMask ) );
        ASSERT_EQ( S_OK, dev->SetRenderState( D3DRS_SRGBWRITEENABLE, p.srgbWrite ) );
        ASSERT_EQ( S_OK, dev->SetRenderState( D3DRS_ZENABLE, p.depthFunc != 0 ) );
        ASSERT_EQ( S_OK, dev->SetRenderState( D3DRS_ZWRITEENABLE, p.depthWrite ) );
        ASSERT_EQ( S_OK, dev->SetRenderState( D3DRS_ZFUNC, p.depthFunc ? p.depthFunc : D3DCMP_ALWAYS ) );
        ASSERT_EQ( S_OK, dev->SetRenderState( D3DRS_STENCILENABLE, p.stencil.m_bEnable ) );
        ASSERT_EQ( S_OK, dev->SetRenderState( D3DRS_STENCILFUNC, p.stencil.m_CompareFunc ) );
        ASSERT_EQ( S_OK, dev->SetRenderState( D3DRS_STENCILFAIL, p.stencil.m_FailOp ) );
        ASSERT_EQ( S_OK, dev->SetRenderState( D3DRS_STENCILZFAIL, p.stencil.m_ZFailOp ) );
        ASSERT_EQ( S_OK, dev->SetRenderState( D3DRS_STENCILPASS, p.stencil.m_PassOp ) );
        ASSERT_EQ( S_OK, dev->SetRenderState( D3DRS_STENCILREF, p.stencil.m_nReferenceValue ) );
        ASSERT_EQ( S_OK, dev->SetRenderState( D3DRS_STENCILMASK, p.stencil.m_nTestMask ) );
        ASSERT_EQ( S_OK, dev->SetRenderState( D3DRS_STENCILWRITEMASK, p.stencil.m_nWriteMask ) );
        ASSERT_EQ( S_OK, dev->SetSamplerState( 0, D3DSAMP_ADDRESSU, p.addressU ) );
        ASSERT_EQ( S_OK, dev->SetSamplerState( 0, D3DSAMP_ADDRESSV, p.addressV ) );
        ASSERT_EQ( S_OK, dev->SetSamplerState( 0, D3DSAMP_SRGBTEXTURE, p.srgbRead ) );
        for ( auto setting : { D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER } )
            ASSERT_EQ( S_OK, dev->SetSamplerState( 0, setting, p.linear ? D3DTEXF_LINEAR : D3DTEXF_POINT ) );
        ComPtr<IDirect3DTexture9> texture;
        ASSERT_EQ( S_OK, dev->CreateTexture( p.width, p.height, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &texture, nullptr ) );
        D3DLOCKED_RECT locked{};
        ASSERT_EQ( S_OK, texture->LockRect( 0, &locked, nullptr, 0 ) );
        for ( UINT y = 0; y < p.height; ++y )
        {
            auto *row = static_cast<unsigned char *>( locked.pBits ) + locked.Pitch*y;
            memcpy( row, p.rgba.data()+y*p.width*4, p.width*4 );
            for ( UINT x = 0; x < p.width; ++x ) std::swap( row[4*x], row[4*x+2] );
        }
        ASSERT_EQ( S_OK, texture->UnlockRect( 0 ) );
        ASSERT_EQ( S_OK, dev->SetTexture( 0, texture.Get() ) );
        // The recorded DX9 first index addresses a shared IB. DX11 receives
        // the equivalent slice rebased to zero. Prefix zeros form degenerate
        // triangles, so accidentally drawing the prefix is observable.
        ComPtr<IDirect3DVertexBuffer9> vb;
        ComPtr<IDirect3DIndexBuffer9> ib;
        const UINT vbSize = UINT(p.vertices.size()*sizeof(Vertex));
        const UINT ibSize = UINT((p.first+p.indices.size())*sizeof(uint16_t));
        ASSERT_EQ( S_OK, dev->CreateVertexBuffer( vbSize, 0, 0, D3DPOOL_MANAGED, &vb, nullptr ) );
        ASSERT_EQ( S_OK, dev->CreateIndexBuffer( ibSize, 0, D3DFMT_INDEX16, D3DPOOL_MANAGED, &ib, nullptr ) );
        void *ptr = nullptr;
        ASSERT_EQ( S_OK, vb->Lock( 0, vbSize, &ptr, 0 ) );
        memcpy( ptr, p.vertices.data(), vbSize );
        ASSERT_EQ( S_OK, vb->Unlock() );
        ASSERT_EQ( S_OK, ib->Lock( 0, ibSize, &ptr, 0 ) );
        memset( ptr, 0, p.first*sizeof(uint16_t) );
        memcpy( static_cast<uint16_t *>(ptr)+p.first, p.indices.data(), p.indices.size()*sizeof(uint16_t) );
        ASSERT_EQ( S_OK, ib->Unlock() );
        ASSERT_EQ( S_OK, dev->SetStreamSource( 0, vb.Get(), 0, sizeof(Vertex) ) );
        ASSERT_EQ( S_OK, dev->SetIndices( ib.Get() ) );
        ASSERT_EQ( S_OK, dev->BeginScene() );
        const HRESULT hr = dev->DrawIndexedPrimitive( D3DPT_TRIANGLELIST, 0, 0, UINT(p.vertices.size()),
                                                      p.first, UINT(p.indices.size()/3) );
        ASSERT_EQ( S_OK, dev->EndScene() );
        ASSERT_EQ( S_OK, hr );
        if ( !p.readback ) continue;
        ASSERT_EQ( S_OK, dev->GetRenderTargetData( color.Get(), cpu.Get() ) );
        ASSERT_EQ( S_OK, cpu->LockRect( &locked, nullptr, D3DLOCK_READONLY ) );
        Write( out/(std::to_string(i)+"-color.raw"), locked.pBits, locked.Pitch, w, h );
        ASSERT_EQ( S_OK, cpu->UnlockRect() );
    }
}

// No game/SDK content dependency on ordinary test runs.
TEST( NativeInputReplay, DISABLED_ExternalFixture )
{
    wchar_t path[32768];
    DWORD n = GetEnvironmentVariableW( L"L4D2_INPUT_REPLAY", path, DWORD(std::size(path)) );
    ASSERT_GT( n, 0u );
    ASSERT_LT( n, std::size(path) );
    fs::path root( path );
    Input input( root/"packet.bin" );
    const auto magic = input.number( UINT_MAX );
    const bool sequence = magic == 0x3352494cu;
    ASSERT_TRUE( sequence || magic == 0x3252494cu );
    UINT w = input.number( 4096 ), h = input.number( 4096 ), count = input.number( sequence ? 512 : 64 );
    ASSERT_TRUE( w && h && count );
    std::vector<Pass> passes;
    for ( UINT i = 0; i < count; ++i )
    {
        auto &p = passes.emplace_back( input );
        if ( sequence )
        {
            p.clear = input.number( 1 ) != 0;
            p.readback = input.number( 1 ) != 0;
            p.cull = input.number( 3 );
            ASSERT_NE( p.cull, 0u );
            ASSERT_EQ( p.clear, i == 0 || passes[i-1].readback );
        }
    }
    ASSERT_TRUE( passes.back().readback );
    ASSERT_EQ( input.stream.peek(), EOF );
    // Preserve packet frame boundaries. Intermediate snapshots must not
    // clear the accumulated color, depth or stencil before the next draw.
    if ( sequence && GetEnvironmentVariableW( L"L4D2_INPUT_PER_DRAW", nullptr, 0 ) )
        for ( auto &pass : passes ) pass.readback = true;
    ASSERT_NO_FATAL_FAILURE( Original( w, h, passes, root/"dx9" ) );
    ASSERT_NO_FATAL_FAILURE( Native( w, h, passes, root/"dx11" ) );
}
}

// LIS1: one captured, unskinned Infected draw per frame, with explicit texture reuse.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <d3d9.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <bit>
#include <filesystem>
#include <fstream>
#include <vector>
#include "../../src/materialsystem/shaderapidx11/native_sm5.h"

namespace
{
using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;
using Vertex = std::array<float,8>;
using Registers = std::array<float,256*4>;

void Require( bool value, const char *message )
{
    if ( !value ) throw std::runtime_error( message );
}

void Check( HRESULT hr )
{
    if ( FAILED( hr ) ) throw std::runtime_error( "LIS1 HRESULT " + std::to_string( hr ) );
}

void Read( std::istream &in, void *ptr, size_t bytes )
{
    Require( bool( in.read( static_cast<char *>( ptr ), bytes ) ), "truncated LIS1" );
}

std::vector<DWORD> Shader( const fs::path &path )
{
    const auto size = fs::file_size( path );
    Require( size >= 8 && size <= 131072 && !(size % 4), "invalid VCS record size" );
    std::vector<DWORD> data( size/4 );
    std::ifstream file( path, std::ios::binary );
    Read( file, data.data(), size );
    Require( data.back() == 0xffff, "invalid VCS record" );
    return data;
}

void Save( const fs::path &path, UINT w, UINT h, const void *ptr, UINT pitch )
{
    std::ofstream file( path, std::ios::binary );
    file.exceptions( std::ios::badbit | std::ios::failbit );
    for ( UINT y=0; y<h; ++y )
        file.write( static_cast<const char *>( ptr ) + y*pitch, w*4 );
    file.close();
}

struct Frame
{
    struct Header { UINT w,h,vs,nv,ni,srgb,cull,depth,primitive,count; } info;
    Registers vc{}, pc{};
    BOOL light[4]{};
    std::vector<Vertex> vertices;
    std::vector<WORD> indices;
    float clearDepth() const { return info.depth==D3DCMP_GREATER || info.depth==D3DCMP_GREATEREQUAL ? 0.f : 1.f; }

    explicit Frame( std::istream &in )
    {
        static_assert( sizeof(Header)==40 && sizeof(Vertex)==32 );
        Read( in, &info, sizeof(info) );
        const auto &f = info;
        Require( f.w && f.h && f.w<=8192 && f.h<=8192 && (f.vs==0 || f.vs==16) &&
                 f.nv>=3 && f.nv<=65536 && f.ni>=3 && f.ni<=4194304 && f.srgb<=1 &&
                 f.cull>=1 && f.cull<=3 && f.depth>=1 && f.depth<=8 &&
                 ((f.primitive==4 && !(f.ni%3)) || f.primitive==5) && f.count==4, "invalid LIS1 frame" );
        Read( in, vc.data(), sizeof(vc) );
        Read( in, pc.data(), 224*16 );
        Read( in, light, sizeof(light) );
        vertices.resize(f.nv);
        indices.resize(f.ni);
        Read( in, vertices.data(), f.nv*sizeof(Vertex) );
        Read( in, indices.data(), f.ni*sizeof(WORD) );
        Require( *std::max_element(indices.begin(),indices.end()) < f.nv, "invalid LIS1 index" );
    }
};

struct Texture
{
    struct Header { UINT slot,w,h,mips,format,srgb,u,v,min,mag,mip,aniso,bytes; } info{};
    ComPtr<IDirect3DTexture9> tex;
    ComPtr<ID3D11ShaderResourceView> view;

    void Bind( std::istream &in, Header h, IDirect3DDevice9 *dx9, ID3D11Device *dev, ID3D11DeviceContext *ctx )
    {
        static_assert( sizeof(Header)==52 );
        Require( h.w && h.h && h.w<=8192 && h.h<=8192 && h.mips &&
                 h.mips<=std::bit_width(std::max(h.w,h.h)) && h.srgb<=1 &&
                 h.u>=1 && h.u<=5 && h.v>=1 && h.v<=5 && h.min>=1 && h.min<=3 &&
                 h.mag>=1 && h.mag<=3 && h.mip<=2 && h.aniso>=1 && h.aniso<=16, "invalid LIS1 sampler" );
        const bool bc3 = h.format==D3DFMT_DXT5;
        Require( bc3 || h.format==D3DFMT_A8R8G8B8 || h.format==D3DFMT_X8R8G8B8, "invalid LIS1 texture format" );
        if ( h.bytes )
        {
            Require( h.bytes<=256*1024*1024, "oversized LIS1 texture" );
            std::vector<BYTE> data(h.bytes);
            Read( in, data.data(), h.bytes );
            std::vector<D3D11_SUBRESOURCE_DATA> levels;
            Check( dx9->CreateTexture(h.w,h.h,h.mips,0,D3DFORMAT(h.format),D3DPOOL_MANAGED,&tex,nullptr) );
            UINT offset=0;
            for ( UINT m=0; m<h.mips; ++m )
            {
                const UINT w=std::max(1u,h.w>>m), height=std::max(1u,h.h>>m);
                const UINT row=bc3 ? ((w+3)/4)*16 : w*4, rows=bc3 ? (height+3)/4 : height;
                Require( row*rows<=h.bytes-offset, "short LIS1 mip chain" );
                levels.push_back({data.data()+offset,row,0});
                D3DLOCKED_RECT lock{};
                Check( tex->LockRect(m,&lock,nullptr,0) );
                for ( UINT y=0; y<rows; ++y )
                    memcpy(static_cast<BYTE *>(lock.pBits)+y*lock.Pitch,data.data()+offset+y*row,row);
                Check( tex->UnlockRect(m) );
                offset+=row*rows;
            }
            Require( offset==h.bytes, "extra LIS1 mip data" );
            DXGI_FORMAT format = bc3 ? DXGI_FORMAT_BC3_UNORM :
                                  h.format==D3DFMT_A8R8G8B8 ? DXGI_FORMAT_B8G8R8A8_UNORM : DXGI_FORMAT_B8G8R8X8_UNORM;
            if ( h.srgb )
                format = bc3 ? DXGI_FORMAT_BC3_UNORM_SRGB :
                         h.format==D3DFMT_A8R8G8B8 ? DXGI_FORMAT_B8G8R8A8_UNORM_SRGB : DXGI_FORMAT_B8G8R8X8_UNORM_SRGB;
            D3D11_TEXTURE2D_DESC desc{h.w,h.h,h.mips,1,format,{1,0},D3D11_USAGE_IMMUTABLE,D3D11_BIND_SHADER_RESOURCE};
            ComPtr<ID3D11Texture2D> texture;
            Check( dev->CreateTexture2D(&desc,levels.data(),&texture) );
            Check( dev->CreateShaderResourceView(texture.Get(),nullptr,&view) );
            info=h;
        }
        else
            Require( tex && view && info.w==h.w && info.h==h.h && info.mips==h.mips &&
                     info.format==h.format && info.srgb==h.srgb, "invalid LIS1 texture reuse" );

        Check( dx9->SetTexture(h.slot,tex.Get()) );
        Check( dx9->SetSamplerState(h.slot,D3DSAMP_SRGBTEXTURE,h.srgb) );
        Check( dx9->SetSamplerState(h.slot,D3DSAMP_ADDRESSU,h.u) );
        Check( dx9->SetSamplerState(h.slot,D3DSAMP_ADDRESSV,h.v) );
        Check( dx9->SetSamplerState(h.slot,D3DSAMP_MINFILTER,h.min) );
        Check( dx9->SetSamplerState(h.slot,D3DSAMP_MAGFILTER,h.mag) );
        Check( dx9->SetSamplerState(h.slot,D3DSAMP_MIPFILTER,h.mip) );
        Check( dx9->SetSamplerState(h.slot,D3DSAMP_MAXANISOTROPY,h.aniso) );
        D3D11_SAMPLER_DESC sd{};
        sd.AddressU=D3D11_TEXTURE_ADDRESS_MODE(h.u);
        sd.AddressV=D3D11_TEXTURE_ADDRESS_MODE(h.v);
        sd.AddressW=D3D11_TEXTURE_ADDRESS_WRAP;
        sd.MaxAnisotropy=h.aniso;
        sd.MaxLOD=h.mip ? D3D11_FLOAT32_MAX : 0.f;
        sd.ComparisonFunc=D3D11_COMPARISON_NEVER;
        sd.Filter = (h.min==3 || h.mag==3) ? D3D11_FILTER_ANISOTROPIC :
                    D3D11_FILTER((h.min==2 ? 16 : 0) | (h.mag==2 ? 4 : 0) | (h.mip==2 ? 1 : 0));
        ComPtr<ID3D11SamplerState> sampler;
        Check( dev->CreateSamplerState(&sd,&sampler) );
        ctx->PSSetSamplers(h.slot,1,sampler.GetAddressOf());
        ctx->PSSetShaderResources(h.slot,1,view.GetAddressOf());
    }
};

struct Runner
{
    struct Window
    {
        HWND handle=CreateWindowExW(0,L"STATIC",L"",WS_POPUP,0,0,1,1,nullptr,nullptr,nullptr,nullptr);
        ~Window() { if (handle) DestroyWindow(handle); }
    } window;
    ComPtr<IDirect3D9> api;
    ComPtr<IDirect3DDevice9> dx9;
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    std::array<Texture,8> textures;

    Runner()
    {
        api.Attach(Direct3DCreate9(D3D_SDK_VERSION));
        Require( api && window.handle, "D3D9 unavailable" );
        D3DPRESENT_PARAMETERS pp{};
        pp.Windowed=TRUE;
        pp.hDeviceWindow=window.handle;
        pp.BackBufferWidth=pp.BackBufferHeight=32;
        pp.SwapEffect=D3DSWAPEFFECT_DISCARD;
        Check( api->CreateDevice(0,D3DDEVTYPE_HAL,window.handle,
               D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_FPU_PRESERVE,&pp,&dx9) );
        Check( dx9->SetFVF(D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_TEX1) );
        wchar_t hw[2]{};
        const bool hardware=GetEnvironmentVariableW(L"L4D2_INPUT_HARDWARE",hw,2)==1 && hw[0]==L'1';
        Check( D3D11CreateDevice(nullptr,hardware ? D3D_DRIVER_TYPE_HARDWARE : D3D_DRIVER_TYPE_WARP,
                                  nullptr,0,nullptr,0,D3D11_SDK_VERSION,&dev,nullptr,&ctx) );
    }

    void Retail( const Frame &frame, const fs::path &folder, const fs::path &output )
    {
        const auto &f=frame.info;
        ComPtr<IDirect3DSurface9> color, depth, cpu;
        Check( dx9->CreateRenderTarget(f.w,f.h,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&color,nullptr) );
        Check( dx9->CreateDepthStencilSurface(f.w,f.h,D3DFMT_D24S8,D3DMULTISAMPLE_NONE,0,TRUE,&depth,nullptr) );
        Check( dx9->CreateOffscreenPlainSurface(f.w,f.h,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&cpu,nullptr) );
        Check( dx9->SetDepthStencilSurface(nullptr) );
        Check( dx9->SetRenderTarget(0,color.Get()) );
        Check( dx9->SetDepthStencilSurface(depth.Get()) );
        Check( dx9->SetRenderState(D3DRS_CULLMODE,f.cull) );
        Check( dx9->SetRenderState(D3DRS_SRGBWRITEENABLE,f.srgb) );
        Check( dx9->SetRenderState(D3DRS_ZENABLE,TRUE) );
        Check( dx9->SetRenderState(D3DRS_ZWRITEENABLE,TRUE) );
        Check( dx9->SetRenderState(D3DRS_ZFUNC,f.depth) );
        ComPtr<IDirect3DVertexShader9> vs;
        ComPtr<IDirect3DPixelShader9> ps;
        Check( dx9->CreateVertexShader(Shader(folder/("infected_vs30-"+std::to_string(f.vs)+"-0.bin")).data(),&vs) );
        Check( dx9->CreatePixelShader(Shader(folder/"infected_ps30-60-0.bin").data(),&ps) );
        Check( dx9->SetVertexShader(vs.Get()) );
        Check( dx9->SetPixelShader(ps.Get()) );
        Check( dx9->SetVertexShaderConstantF(0,frame.vc.data(),256) );
        Check( dx9->SetVertexShaderConstantB(0,frame.light,4) );
        Check( dx9->SetPixelShaderConstantF(0,frame.pc.data(),224) );
        Check( dx9->Clear(0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,0,frame.clearDepth(),0) );
        Check( dx9->BeginScene() );
        Check( dx9->DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE(f.primitive),0,f.nv,f.primitive==4 ? f.ni/3 : f.ni-2,
                                          frame.indices.data(),D3DFMT_INDEX16,frame.vertices.data(),sizeof(Vertex)) );
        Check( dx9->EndScene() );
        Check( dx9->GetRenderTargetData(color.Get(),cpu.Get()) );
        D3DLOCKED_RECT lock{};
        Check( cpu->LockRect(&lock,nullptr,D3DLOCK_READONLY) );
        Save(output,f.w,f.h,lock.pBits,lock.Pitch);
        Check( cpu->UnlockRect() );
    }

    ComPtr<ID3D11Buffer> Buffer( const void *data, UINT size, UINT flags=D3D11_BIND_CONSTANT_BUFFER )
    {
        D3D11_BUFFER_DESC desc{size,D3D11_USAGE_IMMUTABLE,flags};
        D3D11_SUBRESOURCE_DATA input{data};
        ComPtr<ID3D11Buffer> result;
        Check( dev->CreateBuffer(&desc,&input,&result) );
        return result;
    }

    void Native( const Frame &frame, const fs::path &output )
    {
        const auto &f=frame.info;
        DXGI_FORMAT format=f.srgb ? DXGI_FORMAT_B8G8R8A8_UNORM_SRGB : DXGI_FORMAT_B8G8R8A8_UNORM;
        D3D11_TEXTURE2D_DESC desc{f.w,f.h,1,1,format,{1,0},D3D11_USAGE_DEFAULT,D3D11_BIND_RENDER_TARGET};
        ComPtr<ID3D11Texture2D> color, depth, cpu;
        ComPtr<ID3D11RenderTargetView> rt;
        ComPtr<ID3D11DepthStencilView> dsv;
        Check( dev->CreateTexture2D(&desc,nullptr,&color) );
        Check( dev->CreateRenderTargetView(color.Get(),nullptr,&rt) );
        desc.Usage=D3D11_USAGE_STAGING;
        desc.BindFlags=0;
        desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        Check( dev->CreateTexture2D(&desc,nullptr,&cpu) );
        desc.Format=DXGI_FORMAT_D24_UNORM_S8_UINT;
        desc.Usage=D3D11_USAGE_DEFAULT;
        desc.BindFlags=D3D11_BIND_DEPTH_STENCIL;
        desc.CPUAccessFlags=0;
        Check( dev->CreateTexture2D(&desc,nullptr,&depth) );
        Check( dev->CreateDepthStencilView(depth.Get(),nullptr,&dsv) );
        ctx->OMSetRenderTargets(1,rt.GetAddressOf(),dsv.Get());
        D3D11_DEPTH_STENCIL_DESC ds{};
        ds.DepthEnable=TRUE;
        ds.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL;
        ds.DepthFunc=D3D11_COMPARISON_FUNC(f.depth);
        ComPtr<ID3D11DepthStencilState> state;
        Check( dev->CreateDepthStencilState(&ds,&state) );
        ctx->OMSetDepthStencilState(state.Get(),0);
        D3D11_RASTERIZER_DESC rs{};
        rs.FillMode=D3D11_FILL_SOLID;
        rs.CullMode=D3D11_CULL_MODE(f.cull);
        rs.DepthClipEnable=TRUE;
        ComPtr<ID3D11RasterizerState> raster;
        Check( dev->CreateRasterizerState(&rs,&raster) );
        ctx->RSSetState(raster.Get());
        const D3D11_VIEWPORT vp{0,0,float(f.w),float(f.h),0,1};
        ctx->RSSetViewports(1,&vp);
        auto v=DX11::FindSM5(true,"infected_vs30",f.vs,0);
        auto p=DX11::FindSM5(false,"infected_ps30",60,0);
        Require( v.data && p.data, "missing LIS1 program" );
        ComPtr<ID3D11VertexShader> vs;
        ComPtr<ID3D11PixelShader> ps;
        Check( dev->CreateVertexShader(v.data,v.size,nullptr,&vs) );
        Check( dev->CreatePixelShader(p.data,p.size,nullptr,&ps) );
        ctx->VSSetShader(vs.Get(),nullptr,0);
        ctx->PSSetShader(ps.Get(),nullptr,0);

        const D3D11_INPUT_ELEMENT_DESC elements[]{
            {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0},
            {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12},
            {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,24}
        };
        ComPtr<ID3D11InputLayout> layout;
        Check( dev->CreateInputLayout(elements,3,v.data,v.size,&layout) );
        ctx->IASetInputLayout(layout.Get());
        auto vb=Buffer(frame.vertices.data(),UINT(f.nv*sizeof(Vertex)),D3D11_BIND_VERTEX_BUFFER);
        auto ib=Buffer(frame.indices.data(),UINT(f.ni*sizeof(WORD)),D3D11_BIND_INDEX_BUFFER);
        UINT stride=sizeof(Vertex), offset=0;
        ctx->IASetVertexBuffers(0,1,vb.GetAddressOf(),&stride,&offset);
        ctx->IASetIndexBuffer(ib.Get(),DXGI_FORMAT_R16_UINT,0);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY(f.primitive));
        const float center[]{1.f/f.w,-1.f/f.h,0,0};
        int integer[20*4]{};
        memcpy(integer+64,frame.light,sizeof(frame.light));
        Registers zero{};
        auto vc=Buffer(frame.vc.data(),sizeof(Registers));
        auto pc=Buffer(frame.pc.data(),sizeof(Registers));
        auto ic=Buffer(integer,sizeof(integer));
        auto viewport=Buffer(center,sizeof(center));
        auto zeros=Buffer(zero.data(),sizeof(zero));
        ID3D11Buffer *buffers[]{vc.Get(),ic.Get(),viewport.Get(),zeros.Get()};
        ctx->VSSetConstantBuffers(0,4,buffers);
        ctx->PSSetConstantBuffers(0,1,pc.GetAddressOf());
        ctx->PSSetConstantBuffers(2,1,zeros.GetAddressOf());
        ctx->PSSetConstantBuffers(4,1,viewport.GetAddressOf());
        ctx->ClearRenderTargetView(rt.Get(),zero.data());
        ctx->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,frame.clearDepth(),0);
        ctx->DrawIndexed(f.ni,0,0);
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
        ctx->CopyResource(cpu.Get(),color.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        Check( ctx->Map(cpu.Get(),0,D3D11_MAP_READ,0,&mapped) );
        Save(output,f.w,f.h,mapped.pData,mapped.RowPitch);
        ctx->Unmap(cpu.Get(),0);
    }
};

TEST( NativeInfectedSequence, DISABLED_CompareRetail )
{
    wchar_t path[32768]{};
    DWORD length=GetEnvironmentVariableW(L"L4D2_INFECTED_SEQUENCE",path,DWORD(std::size(path)));
    ASSERT_GT(length,0u);
    ASSERT_LT(length,std::size(path));
    fs::path folder(path);
    std::ifstream in(folder/"infected-sequence.bin",std::ios::binary);
    char magic[4];
    UINT frames;
    Read(in,magic,4);
    Read(in,&frames,4);
    ASSERT_EQ(memcmp(magic,"LIS1",4),0);
    ASSERT_GE(frames,1u);
    ASSERT_LE(frames,4096u);
    Runner runner;
    for ( UINT i=0; i<frames; ++i )
    {
        SCOPED_TRACE(i);
        Frame frame(in);
        UINT mask=0;
        for ( UINT j=0; j<frame.info.count; ++j )
        {
            Texture::Header h;
            Read(in,&h,sizeof(h));
            ASSERT_LT(h.slot,8u);
            ASSERT_FALSE(mask & (1u<<h.slot));
            mask|=1u<<h.slot;
            runner.textures[h.slot].Bind(in,h,runner.dx9.Get(),runner.dev.Get(),runner.ctx.Get());
        }
        ASSERT_EQ(mask,0xb1u);
        const auto name=std::to_string(i)+".bgra";
        runner.Retail(frame,folder,folder/("dx9-"+name));
        runner.Native(frame,folder/("dx11-"+name));
    }
    EXPECT_EQ(in.peek(),EOF);
}
}

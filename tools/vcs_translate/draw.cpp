// Offline differential test for original Infected PS 2.b/3.0 and translated PS 5.0.
// Default mode isolates PS translation with synthetic interpolants. Optional
// linked mode supplies identical vertices and constants to both VS programs.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d9.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <array>
#include <filesystem>
#include <fstream>
#include <map>
#include <vector>
#include <algorithm>
#include <cstdio>
#include <stdexcept>

namespace fs = std::filesystem;
using Microsoft::WRL::ComPtr;
namespace {
constexpr int N = 32;
constexpr DWORD clearColor = 0xffff00ff;
using Image = std::array<DWORD, N*N>;
using Code = std::vector<DWORD>;
using Float4 = std::array<float,4>;

void checked(HRESULT hr, const char *name) {
    if (FAILED(hr)) {
        char buf[512];
        snprintf(buf, sizeof buf, "%s (0x%08lx)", name, hr);
        throw std::runtime_error(buf);
    }
}
#define CHECK(expr) checked((expr), #expr)

Code read(const fs::path& path) {
    const auto size = fs::file_size(path);
    if (size < 8 || size % 4 || size > 1024*1024)
        throw std::runtime_error("invalid shader size");
    Code data(size/4);
    if (!std::ifstream(path, std::ios::binary).read(reinterpret_cast<char*>(data.data()), size))
        throw std::runtime_error("short read");
    return data;
}

Image rows(const void *src, UINT pitch) {
    Image dst;
    for (int y=0; y<N; ++y)
        memcpy(&dst[y*N], static_cast<const char*>(src)+y*pitch, N*4);
    return dst;
}

Image texture(int slot) {
    Image out;
    for (int y=0; y<N; ++y) for (int x=0; x<N; ++x) {
        DWORD p=0;
        for (int i=0; i<4; ++i)
            p = (p<<8) | (24 + (x*(i+1)+y*(5-i)+slot*13+i*47)%200);
        out[y*N+x]=p;
    }
    return out;
}

struct Fixture {
    Float4 c[256];
    int ib[80]{};
    Fixture() {
        for (int i=0; i<256; ++i) c[i]={.25f+i/512.f,.55f,.375f,.75f};
        c[3]={.2f,.8f,.72f,.5f};
        c[11]={.3f,.4f,3.f,4.f};
        c[12]={.25f,3.f,.3f,.2f};
        c[14]={.75f,.2f,2.f,1.f};
        c[15]={.75f,0,0,.125f};
        c[16]={0,.75f,0,.125f};
        c[17]={0,0,.25f,.25f};
        c[18]={0,0,0,1};
        c[32]={1.f/N,1.f/N,.5f/N,.5f/N};
        for (int i=0; i<80; ++i) ib[i]=i%2;
    }
};

struct Vertex {
    Float4 position, normal, uv, tangent;
    Float4 weights{.5f,.25f,.25f,0};
    DWORD indices{0x00020100};
};
const Vertex triangle[]={
    {{-1,1,.5f,1},{0,0,1,0},{.015625f,.015625f},{.5f,.625f,.75f,1}},
    {{3,1,.5f,1},{0,0,1,0},{2.015625f,.015625f},{.5f,.625f,.75f,1}},
    {{-1,-3,.5f,1},{0,0,1,0},{.015625f,2.015625f},{.5f,.625f,.75f,1}},
};

struct VertexFixture {
    Float4 c[256]{};
    int ib[80]{};
    VertexFixture() {
        c[0]={0,1,2,.5f};
        c[2]={0,0,2,1};
        for (int i=0;i<4;++i) c[8+i][i]=1;
        c[12]={0,0,-1,0};
        c[15]={1,0,0,1.25f};
        c[16]={.25f,0,.9f,.125f};
        c[50]={1,0};
        c[51]={0,1};
        c[53]={0,0,1};
        c[54]={0,1,0};
        c[55]={1,0,0};
        c[57]={0,0,1};
        for(int bone=0;bone<3;++bone)
            for(int i=0;i<3;++i) c[58+bone*3+i][i]=1;
        c[61][3]=.0625f;
        c[64][3]=-.0625f;
    }
};

// DX11 links by register order. Build the feeder VS from PS reflection, so
// absent varyings cannot shift later TEXCOORDs. DX9 links by usage/index.
std::string vertexSource(const std::string& signature, bool dx9) {
    std::string src="struct Out{";
    std::string body = dx9 ?
        "Out main(float3 p:POSITION){float2 uv=p.xy;Out o;" :
        "Out main(uint id:SV_VertexID){float2 uv=float2((id<<1)&2,id&2);Out o;";
    const char *values[] = {
        "float4(uv,uv.yx)", "float4(.55,.5,.45,.4)", "float4(uv,uv)",
        "float4(.25,.125,.875,.75)", "float4(uv,.5,.25+uv.y*.25)",
        "float4(.25+uv*.25,.5,1)", "float4(uv,.5,1)", "float4(uv,.75,1.25)"
    };
    for (char ch: signature) {
        if (ch=='p') {
            src += dx9 ? "float4 p:POSITION;" : "float4 p:SV_Position;";
            body += "o.p=float4(uv*float2(2,-2)+float2(-1,1),.5,1);";
            if (dx9) body+="o.p.xy+=float2(-1,1)/"+std::to_string(N)+".0;";
        } else {
            auto field = std::string("t")+ch;
            src += "float4 "+field+":TEXCOORD"+ch+";";
            body += "o."+field+"="+values[ch-'0']+";";
        }
    }
    return src+"};"+body+"return o;}";
}

ComPtr<ID3DBlob> compile(const std::string& src, const char *profile) {
    ComPtr<ID3DBlob> result, errors;
    HRESULT hr=D3DCompile(src.data(),src.size(),nullptr,nullptr,nullptr,"main",profile,0,0,&result,&errors);
    if (FAILED(hr) && errors) throw std::runtime_error(static_cast<char*>(errors->GetBufferPointer()));
    CHECK(hr);
    return result;
}

struct Window {
    HWND handle=CreateWindowW(L"STATIC",L"",WS_POPUP,0,0,N,N,nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
    ~Window(){ if(handle) DestroyWindow(handle); }
};

class Original {
    Window window;
    ComPtr<IDirect3D9> api;
    ComPtr<IDirect3DDevice9> dev;
    ComPtr<IDirect3DSurface9> target, staging;
    ComPtr<IDirect3DVertexShader9> vs[2];
    ComPtr<IDirect3DVertexShader9> linked;
public:
    explicit Original(const Fixture& f) {
        api.Attach(Direct3DCreate9(D3D_SDK_VERSION));
        if (!api || !window.handle) throw std::runtime_error("DX9 unavailable");
        D3DPRESENT_PARAMETERS pp{};
        pp.BackBufferWidth=pp.BackBufferHeight=N;
        pp.Windowed=TRUE;
        pp.SwapEffect=D3DSWAPEFFECT_DISCARD;
        pp.hDeviceWindow=window.handle;
        CHECK(api->CreateDevice(0,D3DDEVTYPE_HAL,window.handle,
              D3DCREATE_HARDWARE_VERTEXPROCESSING|D3DCREATE_FPU_PRESERVE,&pp,&dev));
        CHECK(dev->CreateRenderTarget(N,N,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&target,nullptr));
        CHECK(dev->CreateOffscreenPlainSurface(N,N,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&staging,nullptr));
        CHECK(dev->SetRenderTarget(0,target.Get()));
        CHECK(dev->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE));
        CHECK(dev->SetRenderState(D3DRS_ZENABLE,FALSE));
        CHECK(dev->SetFVF(D3DFVF_XYZ));
        for (int i=0; i<2; ++i) {
            auto code=compile(vertexSource("p01234567",true),i?"vs_3_0":"vs_2_0");
            CHECK(dev->CreateVertexShader(static_cast<DWORD*>(code->GetBufferPointer()),&vs[i]));
        }
        CHECK(dev->SetPixelShaderConstantF(0,f.c[0].data(),224));
        CHECK(dev->SetPixelShaderConstantI(0,f.ib,16));
        CHECK(dev->SetPixelShaderConstantB(0,f.ib+64,16));
        for (int i=0; i<16; ++i) {
            ComPtr<IDirect3DTexture9> tex;
            CHECK(dev->CreateTexture(N,N,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&tex,nullptr));
            D3DLOCKED_RECT r;
            CHECK(tex->LockRect(0,&r,nullptr,0));
            auto data=texture(i);
            for(int y=0;y<N;++y) memcpy(static_cast<char*>(r.pBits)+y*r.Pitch,&data[y*N],N*4);
            CHECK(tex->UnlockRect(0));
            CHECK(dev->SetTexture(i,tex.Get()));
        }
    }

    void vertex(const Code& code, const VertexFixture& f) {
        if (code.front()!=0xfffe0300 || code.back()!=0xffff)
            throw std::runtime_error("expected DX9 vertex shader 3.0");
        D3DVERTEXELEMENT9 elements[]={
            {0,0,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_POSITION,0},
            {0,16,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_NORMAL,0},
            {0,32,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,0},
            {0,48,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TANGENT,0},
            {0,64,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_BLENDWEIGHT,0},
            {0,80,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_BLENDINDICES,0}, D3DDECL_END()
        };
        ComPtr<IDirect3DVertexDeclaration9> layout;
        CHECK(dev->CreateVertexDeclaration(elements,&layout));
        CHECK(dev->SetVertexDeclaration(layout.Get()));
        CHECK(dev->CreateVertexShader(code.data(),&linked));
        CHECK(dev->SetVertexShaderConstantF(0,f.c[0].data(),256));
        CHECK(dev->SetVertexShaderConstantI(0,f.ib,16));
        CHECK(dev->SetVertexShaderConstantB(0,f.ib+64,16));
    }

    Image draw(const Code& code) {
        if ((code.front()!=0xffff0300 && code.front()!=0xffff0200 && code.front()!=0xffff0201) || code.back()!=0xffff)
            throw std::runtime_error("expected DX9 pixel shader");
        ComPtr<IDirect3DPixelShader9> ps;
        CHECK(dev->CreatePixelShader(code.data(),&ps));
        CHECK(dev->SetPixelShader(nullptr));
        CHECK(dev->SetVertexShader(linked?linked.Get():vs[code.front()==0xffff0300].Get()));
        CHECK(dev->SetPixelShader(ps.Get()));
        CHECK(dev->Clear(0,nullptr,D3DCLEAR_TARGET,clearColor,1,0));
        const float verts[]={0,0,0, 2,0,0, 0,2,0};
        CHECK(dev->BeginScene());
        auto hr=linked ? dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST,1,triangle,sizeof(Vertex))
                       : dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST,1,verts,12);
        CHECK(dev->EndScene());
        CHECK(hr);
        CHECK(dev->GetRenderTargetData(target.Get(),staging.Get()));
        D3DLOCKED_RECT r;
        CHECK(staging->LockRect(&r,nullptr,D3DLOCK_READONLY));
        auto image=rows(r.pBits,r.Pitch);
        CHECK(staging->UnlockRect());
        return image;
    }
};

class Translated {
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<ID3D11Texture2D> target, staging;
    ComPtr<ID3D11RenderTargetView> view;
    std::map<std::string,ComPtr<ID3D11VertexShader>> shaders;

    ComPtr<ID3D11VertexShader> linked;
    void constants(UINT slot, UINT bytes, const void *data, bool vertex=false) {
        D3D11_BUFFER_DESC desc{bytes,D3D11_USAGE_IMMUTABLE,D3D11_BIND_CONSTANT_BUFFER};
        D3D11_SUBRESOURCE_DATA init{data};
        ComPtr<ID3D11Buffer> buf;
        CHECK(dev->CreateBuffer(&desc,&init,&buf));
        if (vertex) ctx->VSSetConstantBuffers(slot,1,buf.GetAddressOf());
        else ctx->PSSetConstantBuffers(slot,1,buf.GetAddressOf());
    }

    ID3D11VertexShader *feeder(const Code& code) {
        ComPtr<ID3D11ShaderReflection> info;
        CHECK(D3DReflect(code.data(),code.size()*4,IID_PPV_ARGS(&info)));
        D3D11_SHADER_DESC desc;
        CHECK(info->GetDesc(&desc));
        if (desc.OutputParameters!=1)
            throw std::runtime_error("multiple render outputs");
        std::string sig;
        for (UINT i=0; i<desc.InputParameters; ++i) {
            D3D11_SIGNATURE_PARAMETER_DESC input;
            CHECK(info->GetInputParameterDesc(i,&input));
            if(input.Register!=i) throw std::runtime_error("packed varying");
            if (input.SystemValueType==D3D_NAME_POSITION) sig+='p';
            else if (!_stricmp(input.SemanticName,"TEXCOORD") && input.SemanticIndex<8)
                sig+=char('0'+input.SemanticIndex);
            else throw std::runtime_error("unsupported varying");
        }
        if (sig.find('p')==std::string::npos) sig+='p';
        auto& shader=shaders[sig];
        if (!shader) {
            auto blob=compile(vertexSource(sig,false),"vs_5_0");
            CHECK(dev->CreateVertexShader(blob->GetBufferPointer(),blob->GetBufferSize(),nullptr,&shader));
        }
        return shader.Get();
    }
public:
    explicit Translated(const Fixture& f) {
        CHECK(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,
                                D3D11_SDK_VERSION,&dev,nullptr,&ctx));
        D3D11_TEXTURE2D_DESC d{N,N,1,1,DXGI_FORMAT_B8G8R8A8_UNORM,{1,0},
                               D3D11_USAGE_DEFAULT,D3D11_BIND_RENDER_TARGET};
        CHECK(dev->CreateTexture2D(&d,nullptr,&target));
        CHECK(dev->CreateRenderTargetView(target.Get(),nullptr,&view));
        ctx->OMSetRenderTargets(1,view.GetAddressOf(),nullptr);
        d.Usage=D3D11_USAGE_STAGING;
        d.BindFlags=0;
        d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        CHECK(dev->CreateTexture2D(&d,nullptr,&staging));
        D3D11_VIEWPORT vp{0,0,N,N,0,1};
        ctx->RSSetViewports(1,&vp);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        constants(0,sizeof f.c,f.c);
        constants(1,sizeof f.ib,f.ib);
        D3D11_SAMPLER_DESC sd{};
        sd.Filter=D3D11_FILTER_MIN_MAG_MIP_POINT;
        sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_WRAP;
        sd.ComparisonFunc=D3D11_COMPARISON_NEVER;
        sd.MaxAnisotropy=1;
        ComPtr<ID3D11SamplerState> sampler;
        CHECK(dev->CreateSamplerState(&sd,&sampler));
        d.Usage=D3D11_USAGE_IMMUTABLE;
        d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        d.CPUAccessFlags=0;
        for (int i=0; i<16; ++i) {
            auto pixels=texture(i);
            D3D11_SUBRESOURCE_DATA init{pixels.data(),N*4};
            ComPtr<ID3D11Texture2D> tex;
            ComPtr<ID3D11ShaderResourceView> srv;
            CHECK(dev->CreateTexture2D(&d,&init,&tex));
            CHECK(dev->CreateShaderResourceView(tex.Get(),nullptr,&srv));
            ctx->PSSetShaderResources(i,1,srv.GetAddressOf());
            ctx->PSSetSamplers(i,1,sampler.GetAddressOf());
        }
    }

    void vertex(const Code& code, const VertexFixture& f) {
        D3D11_INPUT_ELEMENT_DESC elements[]={
            {"POSITION",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,0},
            {"NORMAL",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,16},
            {"TEXCOORD",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,32},
            {"TANGENT",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,48},
            {"BLENDWEIGHT",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,64},
            {"BLENDINDICES",0,DXGI_FORMAT_R8G8B8A8_UINT,0,80}
        };
        ComPtr<ID3D11InputLayout> layout;
        CHECK(dev->CreateInputLayout(elements,6,code.data(),code.size()*4,&layout));
        CHECK(dev->CreateVertexShader(code.data(),code.size()*4,nullptr,&linked));
        D3D11_BUFFER_DESC d{sizeof triangle,D3D11_USAGE_IMMUTABLE,D3D11_BIND_VERTEX_BUFFER};
        D3D11_SUBRESOURCE_DATA init{triangle};
        ComPtr<ID3D11Buffer> verts;
        CHECK(dev->CreateBuffer(&d,&init,&verts));
        UINT stride=sizeof(Vertex),offset=0;
        ctx->IASetVertexBuffers(0,1,verts.GetAddressOf(),&stride,&offset);
        ctx->IASetInputLayout(layout.Get());
        constants(0,sizeof f.c,f.c,true);
        constants(1,sizeof f.ib,f.ib,true);
        // Match DX9 pixel centers while preserving projected TEXCOORD values.
        D3D11_VIEWPORT vp{.5f,.5f,N,N,0,1};
        ctx->RSSetViewports(1,&vp);
    }

    Image draw(const Code& code) {
        ctx->VSSetShader(linked?linked.Get():feeder(code),nullptr,0);
        ComPtr<ID3D11PixelShader> ps;
        CHECK(dev->CreatePixelShader(code.data(),code.size()*4,nullptr,&ps));
        ctx->PSSetShader(ps.Get(),nullptr,0);
        const float magenta[]={1,0,1,1};
        ctx->ClearRenderTargetView(view.Get(),magenta);
        ctx->Draw(3,0);
        ctx->CopyResource(staging.Get(),target.Get());
        D3D11_MAPPED_SUBRESOURCE mapped;
        CHECK(ctx->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped));
        auto image=rows(mapped.pData,mapped.RowPitch);
        ctx->Unmap(staging.Get(),0);
        return image;
    }
};

bool varied(const Image& image) {
    DWORD first=clearColor;
    for(auto p:image) if(p!=clearColor) {
        if(first==clearColor) first=p;
        if((first^p)&0xffffff) return true;
    }
    return false;
}

bool compare(const std::string& name,const Image& a,const Image& b) {
    int peak=0, mismatch=0, exact=0;
    for(size_t i=0;i<a.size();++i) {
        int delta=0;
        for(int shift=0;shift<32;shift+=8)
            delta=std::max(delta,abs(int((a[i]>>shift)&255)-int((b[i]>>shift)&255)));
        peak=std::max(delta,peak);
        exact+=!delta;
        mismatch+=delta>2 || ((a[i]==clearColor)!=(b[i]==clearColor));
    }
    const char *status=mismatch?"diff":(!varied(a)||!varied(b))?"flat":"pass";
    printf("%s %s peak=%d mismatch=%d exact=%d\n",status,name.c_str(),peak,mismatch,exact);
    return !mismatch && varied(a) && varied(b);
}
} // namespace

int wmain(int argc,wchar_t **argv) try {
    if (argc!=2 && argc!=4)
        throw std::runtime_error("usage: vcs_draw <ps-directory> [<vs.bin> <linked-ps-directory>]");
    Fixture fixture;
    Original original(fixture);
    Translated translated(fixture);
    if (argc==4) {
        VertexFixture vf;
        original.vertex(read(argv[2]),vf);
        translated.vertex(read(fs::path(argv[2]).replace_extension(L".cso")),vf);
    }
    int total=0,passed=0;
    for(auto& entry:fs::directory_iterator(argv[1])) {
        auto path=entry.path();
        if (path.extension()!=L".bin") continue;
        auto name=path.stem().string();
        ++total;
        try {
            auto reference=original.draw(read(path));
            if (argc==4) path=fs::path(argv[3])/path.filename();
            auto result=translated.draw(read(path.replace_extension(L".cso")));
            passed+=compare(name,reference,result);
        } catch(const std::exception& e) {
            printf("error %s %s\n",name.c_str(),e.what());
        }
    }
    fprintf(stderr,"passed %d/%d\n",passed,total);
    return total && passed==total ? 0 : 1;
} catch(const std::exception& e) {
    fprintf(stderr,"%s\n",e.what());
    return 2;
}

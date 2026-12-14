#include "lab_timing.h"
#include "../render/shader_test_includes.h"
#include "../../src/materialsystem/shaderapidx11/thirdparty/smaa/AreaTex.h"
#include "../../src/materialsystem/shaderapidx11/thirdparty/smaa/SearchTex.h"
#include <array>
#include <fstream>
#include <stdexcept>
#include <cstring>

namespace {
using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;
using View = ComPtr<ID3D11ShaderResourceView>;
using Pixel = std::array<float,4>;
constexpr UINT edge = 64;

void require(HRESULT result, const char* step)
{
    if (FAILED(result)) throw std::runtime_error(std::string(step) + ": " + std::to_string(result));
}

ComPtr<ID3DBlob> compile(const fs::path& file, const char* entry, const char* profile)
{
    ShaderTestIncludes includes;
    ComPtr<ID3DBlob> bytecode, errors;
    D3D_SHADER_MACRO macros[] = {{"SMAA_PRESET_HIGH","1"}, {nullptr,nullptr}};
    auto hr = D3DCompileFromFile(file.c_str(), macros, &includes, entry, profile,
        D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_WARNINGS_ARE_ERRORS, 0, &bytecode, &errors);
    if (FAILED(hr) && errors) throw std::runtime_error(static_cast<const char*>(errors->GetBufferPointer()));
    require(hr, entry);
    return bytecode;
}

D3D11_TEXTURE2D_DESC textureDesc(UINT w, UINT h, DXGI_FORMAT format)
{
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = w;
    desc.Height = h;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = format;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    return desc;
}
}

void RunEffects(ID3D11Device* device, ID3D11DeviceContext* ctx, const fs::path& out)
{
    const auto post = fs::path(DX11_SHADER_ROOT) / "post.hlsl";
    const auto smaa = fs::path(DX11_SHADER_ROOT) / "post_smaa.hlsl";
    const auto lab = fs::path(RENDERLAB_SHADER_PATH).parent_path() / "effects.hlsl";
    auto input = [&](UINT w, UINT h, DXGI_FORMAT format, const void* data, UINT pitch) {
        auto desc = textureDesc(w,h,format);
        D3D11_SUBRESOURCE_DATA initial{data,pitch,0};
        ComPtr<ID3D11Texture2D> texture;
        View view;
        require(device->CreateTexture2D(&desc,&initial,&texture),"input texture");
        require(device->CreateShaderResourceView(texture.Get(),nullptr,&view),"input SRV");
        return view;
    };
    auto vsCode = compile(post,"PostVS","vs_5_0");
    ComPtr<ID3D11VertexShader> vs;
    require(device->CreateVertexShader(vsCode->GetBufferPointer(),vsCode->GetBufferSize(),nullptr,&vs),"PostVS");
    ctx->ClearState();
    ctx->VSSetShader(vs.Get(),nullptr,0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    D3D11_VIEWPORT vp{0,0,edge,edge,0,1};
    ctx->RSSetViewports(1,&vp);
    ComPtr<ID3D11SamplerState> samplers[2];
    for (UINT i=0; i<2; ++i) {
        D3D11_SAMPLER_DESC sampler{};
        sampler.Filter = i ? D3D11_FILTER_MIN_MAG_MIP_POINT : D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sampler.MaxLOD = D3D11_FLOAT32_MAX;
        sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
        require(device->CreateSamplerState(&sampler,&samplers[i]),"post sampler");
        ctx->PSSetSamplers(i,1,samplers[i].GetAddressOf());
    }
    std::array<float,44> settings{};
    D3D11_BUFFER_DESC bd{};
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.ByteWidth = sizeof(settings);
    ComPtr<ID3D11Buffer> constants;
    require(device->CreateBuffer(&bd,nullptr,&constants),"post constants");
    ctx->PSSetConstantBuffers(0,1,constants.GetAddressOf());
    ctx->PSSetConstantBuffers(10,1,constants.GetAddressOf());
    constexpr auto format = DXGI_FORMAT_R32G32B32A32_FLOAT;
    auto desc = textureDesc(edge,edge,format);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> staging;
    require(device->CreateTexture2D(&desc,nullptr,&staging),"post staging");
    auto draw = [&](const char* name, const fs::path& path, const char* entry,
                    View a={}, View b={}, View c={}) {
        auto code = compile(path,entry,"ps_5_0");
        ComPtr<ID3D11PixelShader> ps;
        require(device->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&ps),entry);
        auto target = textureDesc(edge,edge,format);
        target.BindFlags |= D3D11_BIND_RENDER_TARGET;
        ComPtr<ID3D11Texture2D> texture;
        ComPtr<ID3D11RenderTargetView> rtv;
        require(device->CreateTexture2D(&target,nullptr,&texture),"post target");
        require(device->CreateRenderTargetView(texture.Get(),nullptr,&rtv),"post RTV");
        const float zero[4]{};
        ctx->ClearRenderTargetView(rtv.Get(),zero);
        ctx->OMSetRenderTargets(1,rtv.GetAddressOf(),nullptr);
        ID3D11ShaderResourceView* resources[] = {a.Get(),b.Get(),c.Get()};
        ctx->PSSetShaderResources(0,3,resources);
        ctx->UpdateSubresource(constants.Get(),0,nullptr,settings.data(),0,0);
        ctx->PSSetShader(ps.Get(),nullptr,0);
        LabDraw(name,ctx,[&]{ ctx->Draw(3,0); });
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
        ctx->CopyResource(staging.Get(),texture.Get());
        D3D11_MAPPED_SUBRESOURCE read{};
        require(ctx->Map(staging.Get(),0,D3D11_MAP_READ,0,&read),"post readback");
        std::ofstream file(out/(std::string(name)+".rgba"),std::ios::binary);
        for (UINT y=0; y<edge; ++y)
            file.write(static_cast<const char*>(read.pData)+y*read.RowPitch,edge*sizeof(Pixel));
        ctx->Unmap(staging.Get(),0);
        file.close();
        if (!file) throw std::runtime_error(name);
        View view;
        require(device->CreateShaderResourceView(texture.Get(),nullptr,&view),"post SRV");
        return view;
    };
    std::vector<float> depth(edge*edge);
    std::vector<Pixel> staircase(edge*edge);
    for (UINT y=0; y<edge; ++y) for (UINT x=0; x<edge; ++x) {
        depth[y*edge+x] = x<32 ? .25f : .75f;
        float value = x+.5f > 10.2f+.61f*(y+.5f) ? 1.f : 0.f;
        staircase[y*edge+x] = {value,value,value,1};
    }
    auto shadow = input(edge,edge,DXGI_FORMAT_R32_FLOAT,depth.data(),edge*sizeof(float));
    ctx->PSSetShaderResources(14,1,shadow.GetAddressOf());
    settings = {64,1.25f,0,0};
    draw("shadow",lab,"ShadowPS");
    settings = {};
    draw("point",lab,"PointPS");
    settings[0] = 2.f/edge;
    draw("point_move",lab,"PointPS");
    settings[2] = 1;
    draw("point_off",lab,"PointPS");
    settings = {};
    draw("brdf",lab,"BrdfPS");
    draw("particle",lab,"ParticlePS");
    draw("refraction",lab,"RefractPS");

    // One small emitter per 4x4 block inside the center square.
    std::vector<Pixel> hdr(256*256);
    for (UINT y=96; y<160; ++y) for (UINT x=96; x<160; ++x)
        if (x%4<2 && y%4<2) hdr[256*y+x] = {2,2,2,1};
    const float one = 1;
    auto exposure = input(1,1,DXGI_FORMAT_R32_FLOAT,&one,sizeof(one));
    auto scene = input(256,256,format,hdr.data(),256*sizeof(Pixel));
    settings[3] = settings[4] = 1;
    draw("bloom_base",post,"PostBloomPS",scene,exposure);
    const UINT enabled = 1;
    std::memcpy(&settings[34],&enabled,sizeof(enabled));
    auto bloom = draw("bloom",post,"PostBloomPS",scene,exposure);
    settings[0] = 1.f/edge;
    auto blur = draw("bloom_x",post,"PostBlurPS",bloom);
    settings[0] = 0;
    settings[1] = 1.f/edge;
    draw("bloom_xy",post,"PostBlurPS",blur);

    // Meter a checker of isolated highlights and dark background before
    // averaging. The center and exterior have different geometric means.
    draw("meter",post,"PostReducePS",scene);
    settings = {};
    settings[2] = .1f;
    const float logMean = -1;
    auto meter = input(1,1,DXGI_FORMAT_R32_FLOAT,&logMean,sizeof(logMean));
    draw("adapt",post,"PostExposurePS",meter,exposure);
    std::vector<Pixel> gradient(edge*edge);
    for (UINT y=0; y<edge; ++y) for (UINT x=0; x<edge; ++x) {
        const float peak = (x+.5f)/8;
        gradient[y*edge+x] = {peak,peak*.5f,peak*.25f,.375f};
    }
    settings = {};
    settings[4] = 1;
    draw("tonemap",post,"PostCompositePS",input(edge,edge,format,gradient.data(),edge*sizeof(Pixel)),exposure);
    // The last column of the left viewport must participate in blur.
    for (UINT i=0; i<edge*edge; ++i)
        gradient[i] = {i%edge==31 ? .5f : 0.f,i%edge>=32 ? .5f : 0.f,0,1};
    settings[24] = -2.f/edge;
    settings[28] = settings[29] = -1;
    settings[30] = 2;
    settings[31] = 31.f/63;
    settings[32] = .25f;
    settings[33] = 2;
    std::memcpy(&settings[34],&enabled,sizeof(enabled));
    draw("viewport",post,"PostCompositePS",input(edge,edge,format,gradient.data(),edge*sizeof(Pixel)),exposure);
    draw("fog",lab,"FogPS");

    settings = {1.f/edge,1.f/edge,edge,edge};
    auto area = input(AREATEX_WIDTH,AREATEX_HEIGHT,DXGI_FORMAT_R8G8_UNORM,areaTexBytes,AREATEX_PITCH);
    auto search = input(SEARCHTEX_WIDTH,SEARCHTEX_HEIGHT,DXGI_FORMAT_R8_UNORM,searchTexBytes,SEARCHTEX_PITCH);
    auto line = input(edge,edge,format,staircase.data(),edge*sizeof(Pixel));
    auto edges = draw("smaa_edges",smaa,"PostSmaaEdgePS",line);
    auto weights = draw("smaa_weights",smaa,"PostSmaaWeightPS",edges,area,search);
    draw("smaa",smaa,"PostSmaaBlendPS",line,weights);
    ctx->ClearState();
}

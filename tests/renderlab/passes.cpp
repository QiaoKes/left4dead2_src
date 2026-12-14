// Render actual screen-space passes on synthetic MRTs. Half-resolution buffers
// are resolved by SceneCompositePS, not by an approximation in the test harness.
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <array>
#include <stdexcept>
#include <filesystem>
#include <fstream>
#include <iostream>
#include "lab_timing.h"
#include "../render/shader_test_includes.h"

namespace {
using Microsoft::WRL::ComPtr;
using Pixel = std::array<float, 4>;
using Image = std::array<Pixel, 64 * 64>;
using Matrix = std::array<float, 16>;
using Flags = std::array<UINT, 4>;
using Path = std::filesystem::path;
constexpr Matrix identity = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};

// Right-handed infinite perspective, z_ndc = 1 - 1 / eyeDepth.
struct Inputs {
    Matrix inverseProjection = {1,0,0,0, 0,1,0,0, 0,0,0,-1, 0,0,-1,1};
    Matrix view = identity;
    Matrix projection = {1,0,0,0, 0,1,0,0, 0,0,-1,-1, 0,0,-1,0};
    Pixel dimensions = {64,64,1.f/64,1.f/64};
    UINT debug = 0, history = 0, quality = 3, frame = 0;
    Matrix previous = identity;
    Pixel depth = {0,1,1,1};
    Pixel guard = {.5f/64,.5f/64,.25f,.005f};
};
static_assert(sizeof(Inputs) == 320);

void check(HRESULT hr, const char* what)
{
    if (FAILED(hr)) {
        std::cerr << "Render Lab " << what << " failed 0x" << std::hex << hr << '\n';
        throw std::runtime_error(what);
    }
}

ComPtr<ID3DBlob> compile(const wchar_t* file, const char* entry, const char* profile)
{
    ComPtr<ID3DBlob> code, errors;
    ShaderTestIncludes includes;
    auto path = Path(DX11_SHADER_ROOT) / file;
    HRESULT hr = D3DCompileFromFile(path.c_str(), nullptr, &includes, entry, profile,
        D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_WARNINGS_ARE_ERRORS, 0, &code, &errors);
    if (errors) std::cerr << static_cast<const char*>(errors->GetBufferPointer());
    check(hr, entry);
    return code;
}

struct Target {
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> view;
    ComPtr<ID3D11RenderTargetView> output;
    UINT size = 64;
};

class Passes {
    ID3D11Device* device;
    ID3D11DeviceContext* context;
    Path out;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ao, gi, ssr, composite;
    ComPtr<ID3D11Buffer> inputs, effects;
    ComPtr<ID3D11Texture2D> staging;
    std::array<Target, 14> slots;
    Target resolved;
    bool benchmark = true;

    Target create(UINT size, bool render)
    {
        Target target;
        target.size = size;
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = desc.Height = size;
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | (render ? D3D11_BIND_RENDER_TARGET : 0);
        check(device->CreateTexture2D(&desc, nullptr, &target.texture), "texture");
        check(device->CreateShaderResourceView(target.texture.Get(), nullptr, &target.view), "SRV");
        if (render) check(device->CreateRenderTargetView(target.texture.Get(), nullptr, &target.output), "RTV");
        return target;
    }

    void draw(const char* name, ID3D11PixelShader* shader, Target& target, const Inputs& params, Flags mask = {})
    {
        context->UpdateSubresource(inputs.Get(), 0, nullptr, &params, 0, 0);
        context->UpdateSubresource(effects.Get(), 0, nullptr, &mask, 0, 0);
        ID3D11Buffer* constants[] = {inputs.Get(), effects.Get()};
        context->PSSetConstantBuffers(0, 2, constants);
        ID3D11ShaderResourceView* sources[14]{};
        for (size_t i = 0; i < slots.size(); ++i)
            if (&target != &slots[i]) sources[i] = slots[i].view.Get();
        context->PSSetShaderResources(0, 14, sources);
        context->OMSetRenderTargets(1, target.output.GetAddressOf(), nullptr);
        const float size = static_cast<float>(target.size);
        D3D11_VIEWPORT viewport{0,0,size,size,0,1};
        context->RSSetViewports(1, &viewport);
        context->VSSetShader(vs.Get(), nullptr, 0);
        context->PSSetShader(shader, nullptr, 0);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        if (benchmark) LabDraw(name, context, [&] { context->Draw(3, 0); });
        else context->Draw(3, 0);
        context->OMSetRenderTargets(0, nullptr, nullptr);
        ID3D11ShaderResourceView* empty[14]{};
        context->PSSetShaderResources(0, 14, empty);
    }

    void save(const char* name, const Target& target)
    {
        context->CopyResource(staging.Get(), target.texture.Get());
        D3D11_MAPPED_SUBRESOURCE data{};
        check(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &data), "readback");
        std::ofstream file(out / (std::string(name) + ".rgba"), std::ios::binary);
        for (size_t y = 0; y < 64; ++y)
            file.write(static_cast<const char*>(data.pData) + y * data.RowPitch, 64 * sizeof(Pixel));
        context->Unmap(staging.Get(), 0);
        file.close();
        if (!file) check(E_FAIL, name);
    }

    void resolve(const char* name, Flags enabled)
    {
        draw("composite", composite.Get(), resolved, Inputs{}, enabled);
        save(name, resolved);
    }

    template<class F> void fill(UINT slot, F sample)
    {
        Image image;
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x)
                image[y*64+x] = sample(x, y);
        context->UpdateSubresource(slots[slot].texture.Get(), 0, nullptr, image.data(), 64*sizeof(Pixel), 0);
    }

    void clear(UINT slot, Pixel value)
    {
        fill(slot, [=](int, int) { return value; });
    }

    static Pixel depth(float distance) { return {1-1/distance,0,0,0}; }
    static constexpr Pixel wall{.5f,.5f,.1f,1.f/255};
    static constexpr Pixel one{1,1,1,1};

public:
    Passes(ID3D11Device* dev, ID3D11DeviceContext* ctx, const Path& dir) : device(dev), context(ctx), out(dir)
    {
        context->ClearState();
        auto vertex = compile(L"post.hlsl", "PostVS", "vs_5_0");
        check(device->CreateVertexShader(vertex->GetBufferPointer(), vertex->GetBufferSize(), nullptr, &vs), "VS");
        auto pixel = [&](const wchar_t* file, const char* entry, ID3D11PixelShader** ps) {
            auto blob = compile(file, entry, "ps_5_0");
            check(device->CreatePixelShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, ps), entry);
        };
        pixel(L"gtao.hlsl", "GtaoPS", &ao);
        pixel(L"ssgi.hlsl", "SsgiPS", &gi);
        pixel(L"ssr.hlsl", "SsrPS", &ssr);
        pixel(L"scene_composite.hlsl", "SceneCompositePS", &composite);
        D3D11_BUFFER_DESC cb{};
        cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        cb.ByteWidth = sizeof(Inputs);
        check(device->CreateBuffer(&cb, nullptr, &inputs), "scene inputs");
        cb.ByteWidth = sizeof(Flags);
        check(device->CreateBuffer(&cb, nullptr, &effects), "effect flags");
        for (UINT i=0; i<slots.size(); ++i) {
            slots[i] = create(i >= 10 && i != 12 ? 32 : 64, i >= 10);
            if (i < 10) clear(i, {});
            else context->ClearRenderTargetView(slots[i].output.Get(), Pixel{}.data());
        }
        resolved = create(64, true);
        D3D11_TEXTURE2D_DESC desc{};
        resolved.texture->GetDesc(&desc);
        desc.BindFlags = 0;
        desc.Usage = D3D11_USAGE_STAGING;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        check(device->CreateTexture2D(&desc, nullptr, &staging), "staging");
    }

    void visibility()
    {
        // A white ambient-only receiver exposes the exact resolved visibility.
        clear(0, one);
        clear(1, depth(64));
        clear(2, wall);
        clear(4, one);
        clear(7, {0,0,0,1});
        draw("gtao", ao.Get(), slots[10], {});
        resolve("ao_open", {1});
        fill(1, [](int x, int) { return depth(x >= 32 ? 54.f : 64.f); });
        draw("gtao", ao.Get(), slots[10], {});
        resolve("ao_contact", {1});
    }

    void bounce()
    {
        // Two opposing lobes at equal eye depth. Only the right patch emits.
        clear(0, {0,0,0,1});
        clear(1, depth(64));
        fill(2, [](int x, int) { return Pixel{x < 32 ? .875f : .125f,.5f,.8f,1.f/255}; });
        clear(4, {});
        clear(5, one);
        context->CopyResource(slots[8].texture.Get(), slots[1].texture.Get());
        context->CopyResource(slots[9].texture.Get(), slots[2].texture.Get());
        auto emitter = [&](float scale) {
            fill(3, [=](int x, int) { return x >= 32 ? Pixel{scale,scale*.5f,scale*.25f,0} : Pixel{}; });
        };
        auto run = [&](const char* label, const Inputs& params) {
            draw("ssgi", gi.Get(), slots[11], params);
            resolve(label, {0,1});
        };
        emitter(.8f);
        run("gi_seed", {});
        std::swap(slots[11], slots[13]); // real half-resolution history, shared by paired controls
        emitter(1);
        run("gi_lit", {});
        Inputs history{};
        history.history = 1;
        run("gi_history", history);
        history.previous[12] = 2; // cut to a view wholly outside the previous viewport
        run("gi_cut", history);
        history.previous[12] = -4.f/64; // camera shift by one half-resolution cell
        run("gi_moved", history);
        history.previous = identity;
        clear(8, depth(40));
        run("gi_disoccluded", history);
        clear(8, depth(64));
        emitter(0);
        run("gi_off", history);
        emitter(1);
        fill(1, [](int x, int) { return depth(x >= 29 && x < 32 ? 32.f : 64.f); });
        run("gi_blocked", {});
        clear(1, depth(64));
        run("gi_stable", {});

        // Compare the same eight angular phases with and without feedback.
        // The time-varying sweep is for correctness, not a repeated benchmark.
        benchmark = false;
        for (UINT frame = 0; frame < 8; ++frame) {
            Inputs phase{};
            phase.frame = frame;
            run(("gi_raw" + std::to_string(frame)).c_str(), phase);
            phase.history = frame != 0;
            run(("gi_seq" + std::to_string(frame)).c_str(), phase);
            std::swap(slots[11], slots[13]);
        }
        benchmark = true;
    }

    void reflection()
    {
        clear(5, {});
        fill(0, [](int x, int) { return x < 32 ? Pixel{.25f,.25f,.25f,.75f} : Pixel{1,.5f,.25f,.75f}; });
        fill(6, [](int x, int) { return x < 32 ? Pixel{.0625f,.0625f,.0625f,0} : Pixel{}; });
        fill(7, [](int x, int) { return x < 32 ? Pixel{.25f,.25f,.25f,1} : Pixel{0,0,0,1}; });
        auto surface = [&](float roughness) {
            fill(2, [=](int x, int) { return x < 32 ? Pixel{.817f,.5f,roughness,1.f/255} : wall; });
        };
        auto background = [&](float z) {
            fill(1, [=](int x, int) { return depth(x < 32 ? 64.f : z); });
        };
        surface(.1f);
        background(80);
        draw("ssr", ssr.Get(), slots[12], {});
        save("ssr_hit", slots[12]);
        resolve("composite_base", {});
        resolve("composite_final", {0,0,1});
        background(1024);
        draw("ssr", ssr.Get(), slots[12], {});
        save("ssr_miss", slots[12]);
        background(80);
        surface(.65f);
        draw("ssr", ssr.Get(), slots[12], {});
        save("ssr_rough", slots[12]);
        context->ClearState();
    }
};
} // namespace

void RunPasses(ID3D11Device* device, ID3D11DeviceContext* context, const std::filesystem::path& out)
{
    Passes lab(device, context, out);
    lab.visibility();
    lab.bounce();
    lab.reflection();
}

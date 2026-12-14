#include <dxgi1_4.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <map>
#include <stdexcept>
#include <string_view>
#include <d3d11.h>
#include <d3d11_1.h>
#include <d3dcompiler.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>
#include <wrl/client.h>
#include "lab_timing.h"
#ifdef LAB_RENDERDOC_DLL
#include <renderdoc_app.h>
#endif

using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;

static void check(HRESULT hr, const char* what)
{
    if (FAILED(hr)) {
        std::cerr << what << " failed: 0x" << std::hex << static_cast<unsigned>(hr) << "\n";
        throw std::runtime_error(what);
    }
}


namespace {
using Clock = std::chrono::steady_clock;
constexpr UINT warmup = 128;
constexpr UINT batches = 24;
constexpr UINT repetitions = 32;

struct Statistics {
    std::vector<double> cpu, gpu;
    UINT disjoint = 0;
};
struct Timers {
    ComPtr<ID3D11Query> begin, end, frequency;
    double submitted = 0;
};

bool hardware = false;
bool capturing = false;
std::map<std::string, Statistics> measurements;

#ifdef LAB_RENDERDOC_DLL
class Capture {
    RENDERDOC_API_1_4_0* api = nullptr;
    ID3D11Device* active = nullptr;
    uint32_t index = 0;

public:
    void Load(const fs::path& out)
    {
        // Load before creating the only D3D11 device, and keep the module
        // resident for its entire lifetime. Never search the game directory.
        HMODULE module = LoadLibraryExW(LAB_RENDERDOC_DLL, nullptr,
            LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        auto get = module ? reinterpret_cast<pRENDERDOC_GetAPI>(GetProcAddress(module, "RENDERDOC_GetAPI")) : nullptr;
        if (!get || !get(eRENDERDOC_API_Version_1_4_0, reinterpret_cast<void**>(&api)) || !api)
            throw std::runtime_error("RenderDoc 1.47 is unavailable");
        const auto file = fs::absolute(out / "renderlab").u8string();
        api->SetCaptureFilePathTemplate(reinterpret_cast<const char*>(file.c_str()));
        api->SetCaptureKeys(nullptr, 0);
        api->MaskOverlayBits(0, 0);
    }

    void Begin(ID3D11Device* device)
    {
        if (api->IsFrameCapturing()) throw std::runtime_error("Overlapping RenderDoc capture");
        index = api->GetNumCaptures();
        api->StartFrameCapture(device, nullptr);
        if (!api->IsFrameCapturing()) throw std::runtime_error("RenderDoc failed to start offscreen capture");
        active = device;
    }

    void Finish(const fs::path& out)
    {
        if (!api->EndFrameCapture(active, nullptr))
            throw std::runtime_error("RenderDoc failed to finish capture");
        active = nullptr;
        uint32_t length = 0;
        if (api->GetNumCaptures() != index + 1 || !api->GetCapture(index, nullptr, &length, nullptr) || !length)
            throw std::runtime_error("Missing RenderDoc capture");
        std::vector<char> name(length + 1);
        if (!api->GetCapture(index, name.data(), &length, nullptr))
            throw std::runtime_error("Cannot read RenderDoc capture path");
        const fs::path path(reinterpret_cast<const char8_t*>(name.data()));
        if (!fs::equivalent(path.parent_path(), out) || path.extension() != ".rdc" || !fs::file_size(path))
            throw std::runtime_error("Invalid RenderDoc capture file");
    }

    ~Capture()
    {
        if (active && api->IsFrameCapturing()) api->DiscardFrameCapture(active, nullptr);
    }
};
#endif

template<class T>
T ReadQuery(ID3D11DeviceContext* context, ID3D11Query* query)
{
    T value{};
    const auto deadline = Clock::now() + std::chrono::seconds(5);
    for (;;) {
        const HRESULT hr = context->GetData(query, &value, sizeof(value), D3D11_ASYNC_GETDATA_DONOTFLUSH);
        if (hr == S_OK) return value;
        check(hr, "Read timestamp");
        if (Clock::now() >= deadline) throw std::runtime_error("GPU timestamp timed out");
        Sleep(1);
    }
}

void WriteDistribution(std::ostream& out, std::vector<double>& samples)
{
    std::sort(samples.begin(), samples.end());
    const auto quantile = [&](double p) { return samples.at(size_t(std::ceil(p * samples.size())) - 1); };
    out << "{\"count\":" << samples.size() << ",\"p50\":" << quantile(.5)
        << ",\"p95\":" << quantile(.95) << ",\"p99\":" << quantile(.99) << "}";
}

void WriteHardware(const fs::path& out, IDXGIAdapter1* adapter, const DXGI_ADAPTER_DESC1& id)
{
    char name[512]{};
    if (!WideCharToMultiByte(CP_UTF8, 0, id.Description, -1, name, sizeof(name), nullptr, nullptr))
        throw std::runtime_error("Cannot convert adapter name");
    for (char& c : name) if (c && static_cast<unsigned char>(c) < 32) c = ' ';
    std::ofstream json(out / "hardware.json");
    json.exceptions(std::ios_base::failbit | std::ios_base::badbit);
    json << std::setprecision(12) << "{\"schema\":1,\"backend\":\"d3d11-hardware\",\"adapter\":" << std::quoted(name)
         << ",\"vendor_id\":" << id.VendorId << ",\"device_id\":" << id.DeviceId
         << ",\"dedicated_bytes\":" << id.DedicatedVideoMemory << ",\"driver_version\":";
    LARGE_INTEGER version{};
    if (SUCCEEDED(adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &version)))
        json << '"' << HIWORD(version.HighPart) << '.' << LOWORD(version.HighPart) << '.'
             << HIWORD(version.LowPart) << '.' << LOWORD(version.LowPart) << '"';
    else json << "null";

    ComPtr<IDXGIAdapter3> vram;
    DXGI_QUERY_VIDEO_MEMORY_INFO local{};
    if (SUCCEEDED(adapter->QueryInterface(IID_PPV_ARGS(&vram))) &&
        SUCCEEDED(vram->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &local))) {
        json << ",\"local_usage_bytes\":" << local.CurrentUsage << ",\"local_budget_bytes\":" << local.Budget;
    } else json << ",\"local_usage_bytes\":null,\"local_budget_bytes\":null";
    json << ",\"warmup\":" << warmup << ",\"batches\":" << batches
         << ",\"repetitions\":" << repetitions << ",\"workloads\":[";
    bool first = true;
    for (auto& [label, stats] : measurements) {
        if (!first) json << ',';
        first = false;
        json << "{\"name\":" << std::quoted(label) << ",\"disjoint_batches\":" << stats.disjoint
             << ",\"cpu_submit_ms\":";
        WriteDistribution(json, stats.cpu);
        json << ",\"gpu_ms\":";
        WriteDistribution(json, stats.gpu);
        json << "}";
    }
    json << "]}\n";
    json.close();
}
} // namespace

void LabDraw(const std::string& name, ID3D11DeviceContext* context, const std::function<void()>& submit)
{
    if (capturing) {
        ComPtr<ID3DUserDefinedAnnotation> events;
        context->QueryInterface(IID_PPV_ARGS(&events));
        if (events) events->BeginEvent(std::wstring(name.begin(), name.end()).c_str());
        submit();
        if (events) events->EndEvent();
        return;
    }
    if (!hardware) {
        submit();
        return;
    }

    // Queue all timestamps before waiting. Neither CPU wait nor readback
    // belongs to the cost of submitting a batch of identical draws.
    ComPtr<ID3D11Device> device;
    context->GetDevice(&device);
    auto& stats = measurements[name];
    std::vector<Timers> queries(batches);
    const D3D11_QUERY_DESC stamp{D3D11_QUERY_TIMESTAMP, 0};
    const D3D11_QUERY_DESC frequency{D3D11_QUERY_TIMESTAMP_DISJOINT, 0};
    for (auto& q : queries) {
        check(device->CreateQuery(&stamp, &q.begin), "Create start timestamp");
        check(device->CreateQuery(&stamp, &q.end), "Create end timestamp");
        check(device->CreateQuery(&frequency, &q.frequency), "Create frequency query");
    }
    for (UINT i = 0; i < warmup; ++i) submit();
    for (auto& q : queries) {
        context->Begin(q.frequency.Get());
        context->End(q.begin.Get());
        const auto start = Clock::now();
        for (UINT i = 0; i < repetitions; ++i) submit();
        q.submitted = std::chrono::duration<double, std::milli>(Clock::now() - start).count() / repetitions;
        context->End(q.end.Get());
        context->End(q.frequency.Get());
    }
    context->Flush();
    UINT valid = 0;
    for (const auto& q : queries) {
        const auto timing = ReadQuery<D3D11_QUERY_DATA_TIMESTAMP_DISJOINT>(context, q.frequency.Get());
        if (timing.Disjoint || !timing.Frequency) {
            ++stats.disjoint;
            continue;
        }
        const auto begin = ReadQuery<UINT64>(context, q.begin.Get());
        const auto end = ReadQuery<UINT64>(context, q.end.Get());
        if (end <= begin) throw std::runtime_error("Non-increasing GPU timestamps");
        stats.gpu.push_back(1000.0 * (end - begin) / timing.Frequency / repetitions);
        stats.cpu.push_back(q.submitted);
        ++valid;
    }
    if (valid < batches * 3 / 4) throw std::runtime_error("Too many disjoint GPU timestamp batches");
}

int RunLab(int argc, wchar_t** argv)
{
    hardware = argc == 3 && std::wstring_view(argv[2]) == L"--hardware";
    capturing = argc == 3 && std::wstring_view(argv[2]) == L"--capture";
    if (argc != 2 && !hardware && !capturing) {
        std::cerr << "usage: renderlab_warp <output-dir> [--hardware|--capture]\n";
        return 2;
    }
    const fs::path out(argv[1]);
    std::error_code error;
    fs::create_directories(out, error);
    if (error) {
        std::cerr << "cannot create output directory\n";
        return 2;
    }

    UINT flags = D3D11_CREATE_DEVICE_SINGLETHREADED;
    D3D_FEATURE_LEVEL level{};
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
#ifdef LAB_RENDERDOC_DLL
    Capture capture;
    if (capturing) capture.Load(out);
#else
    if (capturing) throw std::runtime_error("Rebuild with RenderDoc 1.47 under build/tools/renderdoc/RenderDoc_1.47_64");
#endif
    const bool requireHardware = hardware || capturing;
    const auto driver = requireHardware ? D3D_DRIVER_TYPE_HARDWARE : D3D_DRIVER_TYPE_WARP;
    check(D3D11CreateDevice(nullptr, driver, nullptr, flags, nullptr, 0,
        D3D11_SDK_VERSION, &device, &level, &context), requireHardware ? "D3D11CreateDevice(hardware)" : "D3D11CreateDevice(WARP)");
    if (level < D3D_FEATURE_LEVEL_11_0) throw std::runtime_error("D3D11 feature level 11 required");
    ComPtr<IDXGIAdapter1> adapter;
    DXGI_ADAPTER_DESC1 id{};
    if (requireHardware) {
        ComPtr<IDXGIDevice> dxgi;
        ComPtr<IDXGIAdapter> base;
        check(device.As(&dxgi), "Get DXGI device");
        check(dxgi->GetAdapter(&base), "Get hardware adapter");
        check(base.As(&adapter), "Get adapter info");
        check(adapter->GetDesc1(&id), "Get adapter description");
        if (id.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) throw std::runtime_error("Software adapter refused");
    }

    const fs::path shaderPath = fs::path(RENDERLAB_SHADER_PATH);
    ComPtr<ID3DBlob> code;
    ComPtr<ID3DBlob> errors;
    HRESULT hr = D3DCompileFromFile(shaderPath.c_str(), nullptr, nullptr, "CSMain", "cs_5_0",
        D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_WARNINGS_ARE_ERRORS, 0, &code, &errors);
    if (FAILED(hr)) {
        if (errors) std::cerr << static_cast<const char*>(errors->GetBufferPointer()) << "\n";
        check(hr, "D3DCompile lab.hlsl");
    }

    ComPtr<ID3D11ComputeShader> shader;
    check(device->CreateComputeShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &shader),
        "CreateComputeShader");

    constexpr UINT width = 64;
    constexpr UINT height = 64;
    constexpr UINT frames = 1;
    constexpr UINT count = width * height * frames;
    // Each BC5 block holds two BC4 blocks. Zero indices select the first
    // endpoint in each channel. Keep all XY pairs inside the unit disk.
    constexpr UINT pitch = width / 4 * 16;
    std::vector<BYTE> blocks(pitch * (height / 4), 0);
    for (UINT y = 0; y < height / 4; ++y) {
        for (UINT x = 0; x < width / 4; ++x) {
            auto* block = blocks.data() + y * pitch + x * 16;
            block[0] = static_cast<BYTE>(45 + x * 11);
            block[8] = static_cast<BYTE>(45 + y * 11);
        }
    }
    D3D11_TEXTURE2D_DESC inputDesc{};
    inputDesc.Width = width;
    inputDesc.Height = height;
    inputDesc.MipLevels = inputDesc.ArraySize = 1;
    inputDesc.Format = DXGI_FORMAT_BC5_UNORM;
    inputDesc.SampleDesc.Count = 1;
    inputDesc.Usage = D3D11_USAGE_IMMUTABLE;
    inputDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA data{blocks.data(), pitch, 0};
    ComPtr<ID3D11Texture2D> input;
    check(device->CreateTexture2D(&inputDesc, &data, &input), "Create BC5 texture");
    ComPtr<ID3D11ShaderResourceView> srv;
    check(device->CreateShaderResourceView(input.Get(), nullptr, &srv), "Create BC5 view");
    D3D11_BUFFER_DESC bufferDesc{};
    bufferDesc.ByteWidth = sizeof(float) * 4 * count;
    bufferDesc.Usage = D3D11_USAGE_DEFAULT;
    bufferDesc.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
    bufferDesc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    bufferDesc.StructureByteStride = sizeof(float) * 4;
    ComPtr<ID3D11Buffer> buffer;
    check(device->CreateBuffer(&bufferDesc, nullptr, &buffer), "CreateBuffer");

    D3D11_UNORDERED_ACCESS_VIEW_DESC uavDesc{};
    uavDesc.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
    uavDesc.Format = DXGI_FORMAT_UNKNOWN;
    uavDesc.Buffer.NumElements = count;
    ComPtr<ID3D11UnorderedAccessView> uav;
    check(device->CreateUnorderedAccessView(buffer.Get(), &uavDesc, &uav), "CreateUAV");

    D3D11_BUFFER_DESC stagingDesc = bufferDesc;
    stagingDesc.Usage = D3D11_USAGE_STAGING;
    stagingDesc.BindFlags = 0;
    stagingDesc.MiscFlags = 0;
    stagingDesc.StructureByteStride = 0;
    stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Buffer> staging;
    check(device->CreateBuffer(&stagingDesc, nullptr, &staging), "CreateStaging");

    ID3D11UnorderedAccessView* views[] = {uav.Get()};
#ifdef LAB_RENDERDOC_DLL
    if (capturing) capture.Begin(device.Get());
#endif
    context->CSSetShader(shader.Get(), nullptr, 0);
    context->CSSetShaderResources(0, 1, srv.GetAddressOf());
    context->CSSetUnorderedAccessViews(0, 1, views, nullptr);
    LabDraw("bc5_probe", context.Get(), [&] { context->Dispatch(width / 8, height / 8, 1); });
    ID3D11ShaderResourceView* unbound = nullptr;
    context->CSSetShaderResources(0, 1, &unbound);
    views[0] = nullptr;
    context->CSSetUnorderedAccessViews(0, 1, views, nullptr);
    context->CopyResource(staging.Get(), buffer.Get());
    context->Flush();

    D3D11_MAPPED_SUBRESOURCE mapped{};
    check(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped), "Map");
    // Check both channel order and reconstructed Z independently of the game.
    const float *values = static_cast<const float *>(mapped.pData);
    for (UINT i = 0; i < count; ++i) {
        const float x = (45 + (i % width) / 4 * 11) * (2.f / 255.f) - 1.f;
        const float y = (45 + (i / width) / 4 * 11) * (2.f / 255.f) - 1.f;
        const float expected[] = {x, y, std::sqrt(1 - x*x - y*y), 1.f};
        for (UINT c = 0; c < 4; ++c) {
            const float actual = values[4*i+c];
            if (std::abs(actual - expected[c]) <= 1e-5f) continue;
            context->Unmap(staging.Get(), 0);
            std::cerr << "BC5 mismatch at (" << i % width << ", " << i / width << "), channel "
                      << c << ": expected " << expected[c] << ", got " << actual << "\n";
            return 2;
        }
    }
    std::ofstream output(out / "frames.bin", std::ios::binary);
    if (!output) {
        context->Unmap(staging.Get(), 0);
        std::cerr << "cannot open frames.bin\n";
        return 2;
    }
    output.write(static_cast<const char*>(mapped.pData), sizeof(float) * 4 * count);

    output.close();
    context->Unmap(staging.Get(), 0);
    if (!output) {
        std::cerr << "cannot write frames.bin\n";
        return 2;
    }

    context->ClearState();
#ifdef LAB_RENDERDOC_DLL
    if (capturing) capture.Finish(out);
#endif
    if (hardware) WriteHardware(out, adapter.Get(), id);
    std::ofstream manifest(out / "manifest.json");
    manifest << "{\"backend\":\"" << (capturing ? "capture" : hardware ? "hardware" : "warp")
             << "\",\"probe\":\"standalone_bc5\",\"width\":64,\"height\":64,\"frames\":" << frames
             << ",\"elements\":" << count << "}\n";
    manifest.close();
    return manifest.good() ? 0 : 2;
}

int wmain(int argc, wchar_t** argv)
{
    try {
        return RunLab(argc, argv);
    } catch (const std::exception& error) {
        std::cerr << "Render Lab: " << error.what() << '\n';
        return 2;
    }
}

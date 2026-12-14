#pragma once

#include <d3dcompiler.h>
#include <filesystem>
#include <wrl/client.h>
#include <vector>

// D3D_COMPILE_STANDARD_FILE_INCLUDE resolves nested includes relative to the
// test file. Production FXC resolves these names from shaderapidx11 instead.
class ShaderTestIncludes final : public ID3DInclude
{
public:
    HRESULT STDMETHODCALLTYPE Open(D3D_INCLUDE_TYPE, LPCSTR name, LPCVOID, LPCVOID *data, UINT *size) override
    {
        const auto file = std::filesystem::path(DX11_SHADER_ROOT) / name;
        Microsoft::WRL::ComPtr<ID3DBlob> blob;
        const HRESULT hr = D3DReadFileToBlob(file.c_str(), &blob);
        if (FAILED(hr)) return hr;
        *data = blob->GetBufferPointer();
        *size = static_cast<UINT>(blob->GetBufferSize());
        inputs.emplace_back(std::move(blob));
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Close(LPCVOID) override { return S_OK; }

private:
    std::vector<Microsoft::WRL::ComPtr<ID3DBlob>> inputs;
};

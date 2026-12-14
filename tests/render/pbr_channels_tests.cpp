#include <gtest/gtest.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

// Exercise the production HLSL with actual BC blocks, including on headless machines.
TEST(DX11Pbr, LinearBcChannelsMatchSourceAxesOrmAndConstants)
{
    ComPtr<ID3DBlob> shader, errors;
    ASSERT_EQ(D3DCompileFromFile(PBR_TEST_SHADER, nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE,
              "main", "cs_5_0", D3DCOMPILE_ENABLE_STRICTNESS, 0, &shader, &errors), S_OK)
        << (errors ? static_cast<const char*>(errors->GetBufferPointer()) : "cannot open test shader");
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ASSERT_EQ(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
              D3D11_SDK_VERSION, &device, nullptr, &context), S_OK);
    ComPtr<ID3D11ComputeShader> compute;
    ASSERT_EQ(device->CreateComputeShader(shader->GetBufferPointer(), shader->GetBufferSize(),
              nullptr, &compute), S_OK);
    context->CSSetShader(compute.Get(), nullptr, 0);

    // Selector zero picks each block's first endpoint. X=+0.6, Y=-0.2.
    const unsigned char normal[16] = {204, 0, 0, 0, 0, 0, 0, 0, 102};
    const unsigned char roughness[8] = {51};
    for (UINT slot = 0; slot < 2; ++slot)
    {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = desc.Height = 4;
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = slot ? DXGI_FORMAT_BC4_UNORM : DXGI_FORMAT_BC5_UNORM;
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA data{slot ? roughness : normal, slot ? 8u : 16u, 0};
        ComPtr<ID3D11Texture2D> texture;
        ASSERT_EQ(device->CreateTexture2D(&desc, &data, &texture), S_OK);
        ComPtr<ID3D11ShaderResourceView> view;
        ASSERT_EQ(device->CreateShaderResourceView(texture.Get(), nullptr, &view), S_OK);
        context->CSSetShaderResources(slot, 1, view.GetAddressOf());
    }

    // BC7 mode 6, identical endpoints, zero selectors and P-bits. Each tail
    // level occupies a whole block even at 2x2 and 1x1.
    unsigned char blocks[3][16]{};
    D3D11_SUBRESOURCE_DATA mips[3]{};
    for (unsigned level = 0; level < 3; ++level)
    {
        blocks[level][0] = 0x40;
        for (unsigned endpoint = 0; endpoint < 8; ++endpoint)
        {
            const unsigned bit = 7 + endpoint * 7;
            const unsigned value = (32 * (level + 1)) << (bit % 8);
            blocks[level][bit / 8] |= static_cast<unsigned char>(value);
            blocks[level][bit / 8 + 1] |= static_cast<unsigned char>(value >> 8);
        }
        mips[level] = {blocks[level], 16, 0};
    }
    D3D11_TEXTURE2D_DESC bc7{};
    bc7.Width = bc7.Height = 4;
    bc7.MipLevels = 3;
    bc7.ArraySize = bc7.SampleDesc.Count = 1;

    bc7.Usage = D3D11_USAGE_IMMUTABLE;
    bc7.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    for (UINT slot = 2; slot <= 3; ++slot)
    {
        bc7.Format = slot == 2 ? DXGI_FORMAT_BC7_UNORM_SRGB : DXGI_FORMAT_BC7_UNORM;
        ComPtr<ID3D11Texture2D> color;
        ASSERT_EQ(device->CreateTexture2D(&bc7, mips, &color), S_OK);
        ComPtr<ID3D11ShaderResourceView> v;
        ASSERT_EQ(device->CreateShaderResourceView(color.Get(), nullptr, &v), S_OK);
        context->CSSetShaderResources(slot, 1, v.GetAddressOf());
    }
    D3D11_SAMPLER_DESC sampling{};
    sampling.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampling.AddressU = sampling.AddressV = sampling.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampling.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampling.MaxAnisotropy = 1;
    sampling.MaxLOD = D3D11_FLOAT32_MAX;
    ComPtr<ID3D11SamplerState> sampler;
    ASSERT_EQ(device->CreateSamplerState(&sampling, &sampler), S_OK);
    context->CSSetSamplers(0, 1, sampler.GetAddressOf());
    D3D11_BUFFER_DESC buffer{};
    constexpr unsigned rows = 39;
    buffer.ByteWidth = rows * 4 * sizeof(float);
    buffer.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
    ComPtr<ID3D11Buffer> output, readback;
    ASSERT_EQ(device->CreateBuffer(&buffer, nullptr, &output), S_OK);
    D3D11_UNORDERED_ACCESS_VIEW_DESC desc{};
    desc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
    desc.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
    desc.Buffer.NumElements = rows;
    ComPtr<ID3D11UnorderedAccessView> view;
    ASSERT_EQ(device->CreateUnorderedAccessView(output.Get(), &desc, &view), S_OK);
    context->CSSetUnorderedAccessViews(0, 1, view.GetAddressOf(), nullptr);
    context->Dispatch(1, 1, 1);
    buffer.BindFlags = 0;
    buffer.Usage = D3D11_USAGE_STAGING;
    buffer.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ASSERT_EQ(device->CreateBuffer(&buffer, nullptr, &readback), S_OK);
    context->CopyResource(readback.Get(), output.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    ASSERT_EQ(context->Map(readback.Get(), 0, D3D11_MAP_READ, 0, &mapped), S_OK);
    constexpr float mid = 96.f / 255;
    const float expected[rows][3] = {
        {0.6f, -0.2f, 0.7745967f}, {0, 0, 1}, {0.7071068f, -0.7071068f, 0}, {0, 0, -1},
        {1, 0.2f, 0.25f}, {1, 0.2f, 0.25f}, {1, 0.2f, 0.25f}, {0.3f, 0.8f, 1},
        {0.051269f, 0.215861f, 0.527115f}, {64.f/255, 128.f/255, 192.f/255},
        {0.6f, 0.2f, 0.7745967f}, {-0.6f, 0.2f, 0.7745967f}, {0.6f, -0.2f, 0.7745967f},
        {0, 0, 1}, {0, 0, 1},
        {0.75f, 0, 0.64f}, {1, 0.5f, 0}, {3, 1.5f, 0.75f}, {3, 2, 1}, {0, 0, 0},
        {1, 0.0625f, 0}, {0.1f, 0.2f, 0.4f}, {0, 0.2f, 0.8f}, {0, 0.05f, 0.4f},
        {2*mid-1, 2*mid-1, 2*mid-1}, {mid, mid, mid},
        {0.6f, -0.2f, 0.7745967f}, {0.6f, -0.2f, 0.7745967f},
        {mid, mid, mid}, {1, mid, mid}, {1, 1, 0}, {0, 0, 4},
        {0.15625f, 0.84375f, 0.25f}, {0.25f, 0, 0.25f}, {0, 0.125f, 0.375f},
        {0.6f, 0.3f, 0}, {0.05f, 0.5f, 0}, {0, 0.05f, 0.2f}, {-2, 2, 0}
    };
    for (unsigned row = 0; row < rows; ++row)
        for (int channel = 0; channel < 3; ++channel)
            EXPECT_NEAR(static_cast<const float*>(mapped.pData)[4 * row + channel],
                        expected[row][channel], row == 8 ? 0.002f : 0.0001f) << row << "," << channel;
    EXPECT_FLOAT_EQ(static_cast<const float*>(mapped.pData)[4 * 17 + 3], 0.25f);
    context->Unmap(readback.Get(), 0);
}

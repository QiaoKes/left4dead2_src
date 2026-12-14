#include <gtest/gtest.h>
#include <cstring>
#include <iterator>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include "shader_test_includes.h"

namespace
{
using Microsoft::WRL::ComPtr;

struct Pixel { float r, g, b, a; };
struct Sample { float x, y; };

class ScreenSpaceResolve : public testing::Test
{
protected:
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11Texture2D> output, staging;
    Sample result[6][6]{};

    void SetUp() override { Initialize(); }

    void Initialize(const char *variant = nullptr)
    {
        ComPtr<ID3DBlob> shader, errors;
        const D3D_SHADER_MACRO macros[] = {{variant, "1"}, {nullptr, nullptr}};
        ShaderTestIncludes includes;
        ASSERT_EQ(D3DCompileFromFile(SCREEN_TEST_SHADER, variant ? macros : nullptr, &includes,
                  "main", "cs_5_0", D3DCOMPILE_ENABLE_STRICTNESS, 0, &shader, &errors), S_OK)
            << (errors ? static_cast<const char*>(errors->GetBufferPointer()) : "cannot open test shader");
        ASSERT_EQ(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                  D3D11_SDK_VERSION, &device, nullptr, &context), S_OK);
        ComPtr<ID3D11ComputeShader> compute;
        ASSERT_EQ(device->CreateComputeShader(shader->GetBufferPointer(), shader->GetBufferSize(),
                  nullptr, &compute), S_OK);
        context->CSSetShader(compute.Get(), nullptr, 0);

        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = desc.Height = 6;
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_R32G32_FLOAT;
        desc.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
        ASSERT_EQ(device->CreateTexture2D(&desc, nullptr, &output), S_OK);
        ComPtr<ID3D11UnorderedAccessView> view;
        ASSERT_EQ(device->CreateUnorderedAccessView(output.Get(), nullptr, &view), S_OK);
        context->CSSetUnorderedAccessViews(0, 1, view.GetAddressOf(), nullptr);
        desc.BindFlags = 0;
        desc.Usage = D3D11_USAGE_STAGING;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ASSERT_EQ(device->CreateTexture2D(&desc, nullptr, &staging), S_OK);
    }

    void Bind(UINT slot, UINT size, const void *data, bool scalar = false)
    {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = desc.Height = size;
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = scalar ? DXGI_FORMAT_R32_FLOAT : DXGI_FORMAT_R32G32B32A32_FLOAT;
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA init{data, size * (scalar ? 4u : 16u), 0};
        ComPtr<ID3D11Texture2D> texture;
        ASSERT_EQ(device->CreateTexture2D(&desc, &init, &texture), S_OK);
        ComPtr<ID3D11ShaderResourceView> view;
        ASSERT_EQ(device->CreateShaderResourceView(texture.Get(), nullptr, &view), S_OK);
        context->CSSetShaderResources(slot, 1, view.GetAddressOf());
    }

    enum class Edge { None, DifferentClass, ClearDepth };

    struct Inputs
    {
        float inverse[16], view[16], projection[16], dimensions[4];
        UINT debug, history, quality, frame;
        float previous[16], depth[4], guard[4];
    };
    static_assert(sizeof(Inputs) == 320);

    void SetInputs(const Inputs &cb)
    {
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = sizeof(cb);
        desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        D3D11_SUBRESOURCE_DATA values{&cb, 0, 0};
        ComPtr<ID3D11Buffer> constants;
        ASSERT_EQ(device->CreateBuffer(&desc, &values, &constants), S_OK);
        context->CSSetConstantBuffers(0, 1, constants.GetAddressOf());
    }

    void Resolve(UINT size, UINT quality, Edge edge = Edge::None)
    {
        // SceneInputs b0: make all valid depths reconstruct to eye distance 1.
        Inputs cb{};
        cb.inverse[14] = -1;
        cb.inverse[15] = 1;
        cb.dimensions[0] = cb.dimensions[1] = float(size);
        cb.dimensions[2] = cb.dimensions[3] = 1.f / size;
        cb.quality = quality;
        cb.depth[0] = 0.1f;
        cb.depth[1] = 0.9f;
        ASSERT_NO_FATAL_FAILURE(SetInputs(cb));

        float depth[36], ao[9];
        Pixel surface[36], gi[9];
        for (UINT i = 0; i < size * size; ++i)
        {
            depth[i] = 0.5f;
            surface[i] = {0.5f, 0.5f, 1, 1.f / 255};
        }
        // A linear diagonal ramp at half resolution, with the same values in AO and GI.
        for (UINT i = 0; i < 9; ++i)
        {
            ao[i] = 0.25f * (i % 3 + i / 3);
            gi[i] = {ao[i], 0, 0, 1};
        }
        if (edge == Edge::DifferentClass) surface[3 * size + 3].a = 2.f / 255;
        if (edge == Edge::ClearDepth)
        {
            depth[3 * size + 3] = cb.depth[1];
            gi[4].a = 0; // SsgiPS writes zero at invalid depth.
        }
        ASSERT_NO_FATAL_FAILURE(Bind(1, size, depth, true));
        ASSERT_NO_FATAL_FAILURE(Bind(2, size, surface));
        ASSERT_NO_FATAL_FAILURE(Bind(10, 3, ao, true));
        ASSERT_NO_FATAL_FAILURE(Bind(11, 3, gi));
        Dispatch(size);
    }

    void Dispatch(UINT size)
    {
        context->Dispatch(1, 1, 1);
        context->CopyResource(staging.Get(), output.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        ASSERT_EQ(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped), S_OK);
        for (UINT y = 0; y < size; ++y)
            std::memcpy(result[y], static_cast<const char*>(mapped.pData) + y * mapped.RowPitch, size * sizeof(Sample));
        context->Unmap(staging.Get(), 0);
    }

    void Check(UINT x, UINT y, float expected)
    {
        EXPECT_NEAR(result[y][x].x, expected, 1e-5f) << "AO " << x << ", " << y;
        EXPECT_NEAR(result[y][x].y, expected, 1e-5f) << "GI " << x << ", " << y;
    }
};

TEST_F(ScreenSpaceResolve, HalfResolutionRampsStayCenteredAtEvenAndOddExtents)
{
    for (UINT quality : {2u, 3u})
    {
        SCOPED_TRACE(quality);
        ASSERT_NO_FATAL_FAILURE(Resolve(6, quality));
        Check(2, 2, 0.25f);
        Check(3, 3, 0.5f);
        Check(4, 3, 0.625f);
        Check(5, 5, quality == 3 ? 0.9375f : 1.f);
        ASSERT_NO_FATAL_FAILURE(Resolve(5, quality));
        Check(2, 2, 0.25f);
        Check(3, 3, 0.5f);
        Check(4, 4, quality == 3 ? 0.9375f : 1.f);
    }
}

TEST_F(ScreenSpaceResolve, RejectsOtherSurfacesAndClearedViewportDepth)
{
    for (UINT quality : {2u, 3u})
    {
        SCOPED_TRACE(quality);
        ASSERT_NO_FATAL_FAILURE(Resolve(6, quality, Edge::DifferentClass));
        Check(2, 2, 1.f / 6);
        ASSERT_NO_FATAL_FAILURE(Resolve(6, quality, Edge::ClearDepth));
        Check(2, 2, 1.f / 6);
        EXPECT_FLOAT_EQ(result[3][3].x, 1);
        EXPECT_FLOAT_EQ(result[3][3].y, 0);
    }
}

class ScreenTransport : public ScreenSpaceResolve
{
    void SetUp() override { Initialize("TEST_TRANSPORT"); }
};

TEST_F(ScreenTransport, ReflectionEligibilityOcclusionAndHistory)
{
    Inputs cb{};
    cb.dimensions[0] = cb.dimensions[1] = 6;
    cb.dimensions[2] = cb.dimensions[3] = 1.f / 6;
    cb.inverse[14] = -3;
    cb.inverse[11] = -1;
    cb.inverse[15] = 1;
    cb.depth[1] = cb.depth[2] = 1;
    cb.depth[3] = 3;
    cb.history = 1;
    cb.guard[2] = 0.5f;
    cb.previous[0] = cb.previous[5] = cb.previous[10] = cb.previous[15] = 1;
    ASSERT_NO_FATAL_FAILURE(SetInputs(cb));
    Pixel surface[36], previous[36], colors[36]{};
    float depth[36], oldDepth[36];
    for (UINT i = 0; i < 36; ++i)
    {
        surface[i] = previous[i] = {0.5f, 0.5f, 0.2f, 1.f / 255};
        depth[i] = oldDepth[i] = 0.5f; // six units
    }
    previous[1].r = 1; // perpendicular normal
    previous[2].a = 2.f / 255;
    previous[3].a = 129.f / 255;
    oldDepth[4] = 0.75f;
    depth[6 + 1] = 0; // three units, blocks the first quarter
    depth[6 + 3] = 1; // empty
    colors[6 + 1] = colors[6 + 2] = {0, 100, 0, 0};
    surface[6 + 2].a = 2.f / 255;
    colors[12 + 1] = {1, 0, 0, 0};
    colors[12 + 2] = {3, 0, 0, 0};
    ASSERT_NO_FATAL_FAILURE(Bind(0, 6, colors));
    ASSERT_NO_FATAL_FAILURE(Bind(1, 6, depth, true));
    ASSERT_NO_FATAL_FAILURE(Bind(2, 6, surface));
    ASSERT_NO_FATAL_FAILURE(Bind(8, 6, oldDepth, true));
    ASSERT_NO_FATAL_FAILURE(Bind(9, 6, previous));
    ASSERT_NO_FATAL_FAILURE(Dispatch(6));
    for (UINT i = 0; i < 6; ++i)
    {
        Check(i, 0, i >= 1 && i <= 4 ? 1.f : 0.f);
        Check(i, 1, 0);
        EXPECT_FLOAT_EQ(result[5][i].x, i == 0 || i == 5 ? 1.f : 0.f);
        EXPECT_FLOAT_EQ(result[5][i].y, 0);
    }
    EXPECT_NEAR(result[2][0].x, 0.9576033f, 1e-5f);
    EXPECT_NEAR(result[2][0].y, 0.5f, 1e-5f);
    EXPECT_FLOAT_EQ(result[2][1].x, 1);
    EXPECT_FLOAT_EQ(result[2][1].y, 0.25f);
    EXPECT_NEAR(result[2][2].x, 1.41421356f, 1e-5f);
    EXPECT_FLOAT_EQ(result[2][2].y, 4);
    EXPECT_NEAR(result[2][3].x, 0.87f, 1e-5f);
    EXPECT_FLOAT_EQ(result[2][3].y, 0);
    EXPECT_FLOAT_EQ(result[2][4].x, 1);
    EXPECT_FLOAT_EQ(result[2][4].y, 0);
    Check(5, 2, 0);
    EXPECT_FLOAT_EQ(result[3][1].x, 1);
    EXPECT_FLOAT_EQ(result[3][1].y, 0);
    Check(2, 3, 0); // reciprocal interpolation yields 6, linear would yield 8
    Check(3, 3, 0);
    EXPECT_NEAR(result[4][0].x, 2, 1e-5f);
    EXPECT_FLOAT_EQ(result[4][0].y, 0);
    EXPECT_FLOAT_EQ(result[4][1].x, 2);
    EXPECT_FLOAT_EQ(result[4][1].y, 1);
    EXPECT_FLOAT_EQ(result[4][2].x, 0.5f);
    EXPECT_FLOAT_EQ(result[4][2].y, 0.25f);
}

class ProjectorVisibility : public ScreenSpaceResolve
{
    void SetUp() override { Initialize("TEST_PROJECTOR"); }
};

TEST_F(ProjectorVisibility, AreaFilterTracksSubtexelMotionAndPreservesLegacySampling)
{
    // The depth comparison switches from blocked to lit at x=3. Depth 0.5
    // equals 0.25 + bias in the last sample, so the boundary must be lit.
    struct Case { Pixel centerRadiusBias; float smooth, legacy; };
    constexpr Case samples[] = {
        {{2.5f, 3, 1.5f, 0}, 1.f / 3, 1.f / 3},
        {{3,    3, 1.5f, 0}, 0.5f,    2.f / 3},
        {{3.5f, 3, 1.5f, 0}, 2.f / 3, 2.f / 3},
        {{2.5f, 3, 1,    0}, 0.25f,   1.f / 3},
        {{2.75f, 3, 0.5f, 0}, 0.25f,  1.f / 3},
        {{2.5f, 3, 0,    0}, 0, 0},
        {{3.5f, 3, 0,    0}, 1, 1},
        {{3,    3, 2,    0}, 2.f / 3, 2.f / 3},
        {{0,    0, 1.5f, 0}, 0, 0},
        {{6,    6, 1.5f, 0}, 1, 1},
        {{2.5f, 3, 1.5f, 0.25f}, 1, 1}
    };
    Pixel inputs[36]{};
    float depth[36]{};
    for (UINT i = 0; i < 36; ++i) depth[i] = i % 6 < 3 ? 0.25f : 0.75f;
    for (UINT i = 0; i < std::size(samples); ++i) inputs[i] = samples[i].centerRadiusBias;
    ASSERT_NO_FATAL_FAILURE(Bind(0, 6, inputs));
    ASSERT_NO_FATAL_FAILURE(Bind(14, 6, depth, true));
    ASSERT_NO_FATAL_FAILURE(Dispatch(6));
    for (UINT i = 0; i < std::size(samples); ++i)
    {
        const Sample value = result[i / 6][i % 6];
        EXPECT_NEAR(value.x, samples[i].smooth, 1e-5f) << "area filter case " << i;
        EXPECT_NEAR(value.y, samples[i].legacy, 1e-5f) << "legacy case " << i;
    }

    // With only the lower-right quadrant lit, coverage is the area of the
    // intersection in both axes. At (2.5, 3) it is (1/3)*(1/2).
    for (UINT i = 0; i < 18; ++i) depth[i] = 0.25f;
    ASSERT_NO_FATAL_FAILURE(Bind(14, 6, depth, true));
    ASSERT_NO_FATAL_FAILURE(Dispatch(6));
    EXPECT_NEAR(result[0][0].x, 1.f / 6, 1e-5f);
    EXPECT_NEAR(result[0][0].y, 2.f / 9, 1e-5f);
    EXPECT_NEAR(result[0][1].x, 0.25f, 1e-5f);
    EXPECT_NEAR(result[0][1].y, 4.f / 9, 1e-5f);
}
}

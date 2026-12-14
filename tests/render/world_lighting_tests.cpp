#include <gtest/gtest.h>
#include <d3d11.h>
#include "shader_test_includes.h"
#include "../../src/materialsystem/shaderapidx11/dx11_world_probes.h"
#include "materialsystem/dx11_world_uv.h"

TEST( WorldLighting, DisplacementBlendWeightIsNotShadowCoverage )
{
    EXPECT_EQ( DX11::WorldCasterColor( 0x00123456u, true ), 0xff123456u );
    EXPECT_EQ( DX11::WorldCasterColor( 0x80123456u, true ), 0xff123456u );
    EXPECT_EQ( DX11::WorldCasterColor( 0x80123456u, false ), 0x80123456u );
}

TEST( WorldLighting, RequireResolvedFilteredCubeForAllProbeSources )
{
    EXPECT_TRUE( DX11::IsWorldProbe( true, 2, false, false ) );
    EXPECT_FALSE( DX11::IsWorldProbe( true, 1, false, false ) );
    EXPECT_FALSE( DX11::IsWorldProbe( false, 6, false, false ) );
    EXPECT_FALSE( DX11::IsWorldProbe( true, 6, true, false ) );
    EXPECT_FALSE( DX11::IsWorldProbe( true, 6, false, true ) );
}

TEST( WorldLighting, TransitionMasksDirectionalPagesAndProbeReplacement )
{
    using Microsoft::WRL::ComPtr;
    ComPtr<ID3DBlob> binary, errors;
    ShaderTestIncludes includes;
    ASSERT_EQ( D3DCompileFromFile( WORLD_LIGHT_TEST_SHADER, nullptr, &includes,
        "main", "cs_5_0", D3DCOMPILE_ENABLE_STRICTNESS, 0, &binary, &errors ), S_OK )
        << ( errors ? static_cast<const char *>( errors->GetBufferPointer() ) : "test shader missing" );
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ASSERT_EQ( D3D11CreateDevice( nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
        D3D11_SDK_VERSION, &device, nullptr, &context ), S_OK );
    ComPtr<ID3D11ComputeShader> shader;
    ASSERT_EQ( device->CreateComputeShader( binary->GetBufferPointer(), binary->GetBufferSize(),
        nullptr, &shader ), S_OK );
    context->CSSetShader( shader.Get(), nullptr, 0 );
    constexpr float expected[][4] = {
        {.25f, .5f, .5f, .5f}, {0, 1, .5f, 1}, {.7f, .1f, .6f, 0}, {1, 0, 0, 0},
        {1, 1, .5f, 0}, {.5f, .25f, 0, .4f}, {.5f, .25f, 0, .4f},
        {0, 0, 0, 1}, {0, 0, 0, 1}, {0, 0, 0, 1}, {0, 0, 0, 1},
        {.8f, .8f, .8f, .5f}, {.25f, .125f, 0, 1}, {0, 0, 0, 0}, {1, .5f, 0, 0},
        {0, 0, 0, 1}, {1, 0, 0, 1}, {0, 0, 0, 1}
    };
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = sizeof( expected );
    desc.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
    ComPtr<ID3D11Buffer> out, staging;
    ASSERT_EQ( device->CreateBuffer( &desc, nullptr, &out ), S_OK );
    D3D11_UNORDERED_ACCESS_VIEW_DESC uav{};
    uav.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
    uav.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
    uav.Buffer.NumElements = ARRAYSIZE( expected );
    ComPtr<ID3D11UnorderedAccessView> view;
    ASSERT_EQ( device->CreateUnorderedAccessView( out.Get(), &uav, &view ), S_OK );
    context->CSSetUnorderedAccessViews( 0, 1, view.GetAddressOf(), nullptr );
    context->Dispatch( 1, 1, 1 );
    desc.BindFlags = 0;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ASSERT_EQ( device->CreateBuffer( &desc, nullptr, &staging ), S_OK );
    context->CopyResource( staging.Get(), out.Get() );
    D3D11_MAPPED_SUBRESOURCE read{};
    ASSERT_EQ( context->Map( staging.Get(), 0, D3D11_MAP_READ, 0, &read ), S_OK );
    for ( unsigned row = 0; row < ARRAYSIZE( expected ); ++row )
        for ( unsigned i = 0; i < 4; ++i )
            EXPECT_NEAR( static_cast<const float *>( read.pData )[4 * row + i], expected[row][i], .0001f )
                << row << ", " << i;
    context->Unmap( staging.Get(), 0 );
}

#include "shaderapi/idynamiclightmap.h"
TEST(WorldLighting, DynamicPageSeparatesOnlyTheCurrentContribution)
{
    using namespace DynamicLightmap;
    EXPECT_EQ(Channel(1.0f, 1.0f), 0);
    EXPECT_EQ(Channel(0.0f, 1.0f), 0);
    EXPECT_EQ(Channel(2.5f, 0.5f), 8192);
    EXPECT_EQ(Channel(18.0f, 0.5f), 65535);
    EXPECT_TRUE(Fits(512, 256, 500, 250, 12, 6));
    EXPECT_FALSE(Fits(512, 256, 500, 250, 13, 6));
    EXPECT_FALSE(Fits(512, 256, -1, 0, 12, 6));
    EXPECT_FALSE(Fits(512, 256, 0, 0, 0, 6));
    EXPECT_FALSE(Fits(512, 256, 1, 1, 0x7fffffff, 6));
}

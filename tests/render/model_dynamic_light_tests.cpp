#include <gtest/gtest.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include "shader_test_includes.h"
#include "../../src/engine/model_dynamic_light.h"
#include "materialsystem/dx11_model_light.h"

namespace
{
TEST( ModelDynamicLight, SparseLightsKeepOriginalSlotsForModelsAndProps )
{
    using ModelDynamicLight::ActiveSlot;
    constexpr int slots[] = { 3, 9, 31 };
    constexpr unsigned mask = ( 1u << 3 ) | ( 1u << 9 ) | ( 1u << 31 );
    for ( int slot : slots )
        EXPECT_EQ( ActiveSlot( slot, mask ), slot );
    for ( int slot : { -1, 0, 1, 2, 32 } )
        EXPECT_EQ( ActiveSlot( slot, mask ), -1 );
    EXPECT_EQ( ActiveSlot( 9, mask & ~( 1u << 9 ) ), -1 );
}

TEST( ModelDynamicLight, RejectsUnrelatedLightsAndStaleOrRestrictedSlots )
{
    using namespace ModelDynamicLight;
    constexpr int frame = 21;
    struct WorldLight { int flags; };
    WorldLight pool[4]{}, baked{};
    int frames[2] = { SourceFrame( frame, 0, false, 0, 64 ), 0 };
    EXPECT_TRUE( IsCurrentPoint( &pool[0], pool, frames, frame ) );
    EXPECT_FALSE( IsCurrentPoint( &pool[0], pool, frames, frame + 1 ) );
    EXPECT_FALSE( IsCurrentPoint( &pool[1], pool, frames, frame ) );
    EXPECT_FALSE( IsCurrentPoint( &pool[2], pool, frames, frame ) ); // elights start here
    baked.flags = -1;
    EXPECT_FALSE( IsCurrentPoint( &baked, pool, frames, frame ) );
    for ( int flags : { 1, 2, 4, 8, 16 } )
        EXPECT_LT( SourceFrame( frame, flags, false, 0, 64 ), 0 );
    EXPECT_LT( SourceFrame( frame, 0, true, 0, 64 ), 0 );
    EXPECT_LT( SourceFrame( frame, 0, false, 30, 64 ), 0 );
    EXPECT_LT( SourceFrame( frame, 0, false, 0, 0 ), 0 );
}

TEST( ModelDynamicLight, RequiresExactSourceTagAcrossStudioCopies )
{
    using namespace DX11ModelLight;
    LightDesc_t desc;
    desc.m_Type = MATERIAL_LIGHT_POINT;
    desc.m_Attenuation0 = desc.m_Attenuation1 = 0;
    desc.m_Attenuation2 = 0.25f;
    desc.m_Range = 12;
    desc.m_Flags = Quadratic | Derived;
    EXPECT_FALSE( IsScenePoint( desc ) );
    desc.m_Flags |= ScenePoint;
    EXPECT_TRUE( IsScenePoint( desc ) );
    desc.m_Flags &= ~Derived;
    EXPECT_TRUE( IsScenePoint( desc ) );
    desc.m_Flags |= 0x80000000u;
    EXPECT_FALSE( IsScenePoint( desc ) );
    desc.m_Flags = Quadratic | ScenePoint;
    desc.m_Type = MATERIAL_LIGHT_SPOT;
    EXPECT_FALSE( IsScenePoint( desc ) );
    desc.m_Type = MATERIAL_LIGHT_POINT;
    desc.m_Attenuation2 = 0;
    EXPECT_FALSE( IsScenePoint( desc ) );
}

TEST( ModelDynamicLight, ShaderSeparatesBakedAndRuntimeDiffuseWithoutChangingDirectLight )
{
    using Microsoft::WRL::ComPtr;
    ComPtr<ID3DBlob> binary, errors;
    ShaderTestIncludes includes;
    ASSERT_EQ( D3DCompileFromFile( MODEL_LIGHT_TEST_SHADER, nullptr, &includes,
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
    constexpr float expected[][3] = {
        {0, 0, 0}, {2, 1, .5f}, {2, 1, .5f}, {1, .5f, .5f}, {0, 0, 0},
        {0, 0, 0}, {.96f, .48f, .24f}, {0, 0, 0}, {0, 0, 0},
        {0, 0, 0}, {.5f, .5f, 0}, {.2f, .8f, 0},
        {.01f, .005f, .0025f}, {0, 0, 0}, {.5f, .25f, 1},
        {.2f, .8f, .5f}, {.5f, .5f, .5f}, {0, 0, 1}, {0, -1, 0},
        {1, 2, 1}, {-1, 2, -1}, {0, 0, 1}, {.08f, .02f, .25f}, {-.04f, -.04f, -.04f},
        {.25f, .75f, 0}, {.375f, .625f, 0}, {.5f, .5f, .5375f},
        {0, .5f, 1}, {0, .5f, 0}, {-2, 1, 1}
    };
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = ARRAYSIZE( expected ) * 4 * sizeof( float );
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
        for ( unsigned i = 0; i < 3; ++i )
            EXPECT_NEAR( static_cast<const float *>( read.pData )[4 * row + i], expected[row][i], .0001f )
                << row << ", " << i;
    context->Unmap( staging.Get(), 0 );
}
}

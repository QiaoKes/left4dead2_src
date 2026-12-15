#include <gtest/gtest.h>
#include <array>
#include "../../src/materialsystem/shaderapidx11/native_render_context.h"

namespace
{
TEST( NativeRenderContext, SnapshotGenerationInvalidatesAfterReset )
{
    DX11::SourceRenderContext context;
    DX11::SourceSnapshot snapshot;
    const StateSnapshot_t id = context.CreateSnapshot( snapshot );
    ASSERT_GE( id, 0 );
    EXPECT_NE( context.FindSnapshot( id ), nullptr );

    const auto generation = context.Generation();
    context.Reset();
    EXPECT_GT( context.Generation(), generation );
    EXPECT_EQ( context.FindSnapshot( id ), nullptr );
    EXPECT_TRUE( context.IsInvalidated() );
}

TEST( NativeRenderContext, PassRetainsRenderTargetViewportAndMeshOffsets )
{
    DX11::SourceRenderContext context;
    DX11::SourceSnapshot snapshot;
    const StateSnapshot_t id = context.CreateSnapshot( snapshot );
    context.SetRenderTarget( 17, 23 );
    ShaderViewport_t viewport;
    viewport.Init( 4, 5, 640, 480, 0.0f, 1.0f );
    context.SetViewport( viewport );
    context.SetMeshDraw( {.primitiveType = 4, .vertexBase = 12, .primitiveFirstIndex = 7,
                          .vertexCount = 36, .indexCount = 54, .instanceCount = 2} );
    context.BeginPass( id );
    context.SetPassIndex( 1, 2 );

    EXPECT_TRUE( context.InPass() );
    EXPECT_EQ( context.PassState().color, 17 );
    EXPECT_EQ( context.PassState().depth, 23 );
    EXPECT_EQ( context.PassState().passIndex, 1 );
    EXPECT_EQ( context.PassState().passCount, 2 );
    EXPECT_EQ( context.PassState().viewport.m_nTopLeftX, 4 );
    EXPECT_EQ( context.PassState().viewport.m_nTopLeftY, 5 );
    EXPECT_EQ( context.MeshDraw().vertexBase, 12 );
    EXPECT_EQ( context.MeshDraw().primitiveFirstIndex, 7 );
    EXPECT_EQ( context.MeshDraw().instanceCount, 2 );
}

TEST( NativeRenderContext, UnbindClearsAllAliasesAcrossShaderStages )
{
    DX11::SourceRenderContext context;
    context.BindTexture( SHADER_SAMPLER0, 7 );
    context.BindTexture( SHADER_SAMPLER1, 8 );
    context.BindVertexTexture( VertexTextureSampler_t( 0 ), 7 );
    context.UnbindTexture( 7 );
    EXPECT_EQ( context.BoundTexture( SHADER_SAMPLER0 ), INVALID_SHADERAPI_TEXTURE_HANDLE );
    EXPECT_EQ( context.BoundTexture( SHADER_SAMPLER1 ), 8 );
    EXPECT_EQ( context.BoundVertexTexture( VertexTextureSampler_t( 0 ) ), INVALID_SHADERAPI_TEXTURE_HANDLE );
}

TEST( NativeRenderContext, ConstantWritesMarkDirtyAndRejectInvalidRanges )
{
    DX11::SourceRenderContext context;
    const std::array<float, 8> values = {1, 2, 3, 4, 5, 6, 7, 8};
    EXPECT_TRUE( context.SetVertexConstants( 3, values.data(), 2 ) );
    EXPECT_TRUE( context.VertexConstantsDirty() );
    EXPECT_FLOAT_EQ( context.VertexConstant( 3 )[0], 1.0f );
    EXPECT_FLOAT_EQ( context.VertexConstant( 4 )[3], 8.0f );
    context.ClearConstantDirtyFlags();
    EXPECT_FALSE( context.VertexConstantsDirty() );

    EXPECT_FALSE( context.SetPixelConstants( -1, values.data(), 1 ) );
    EXPECT_FALSE( context.SetPixelConstants( 255, values.data(), 2 ) );
    EXPECT_FALSE( context.SetPixelConstants( 0, nullptr, 1 ) );
}
}

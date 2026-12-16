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

TEST( NativeRenderContext, StaticSnapshotsRetainBlendFactorsButClearIncompatibleCoverage )
{
    DX11::SourceRenderContext context;
    auto &shadow = context.Shadow();
    shadow.vertexProgram = { "test_vs", 24 };
    shadow.pixelProgram = { "test_ps", 8 };
    const auto opaque = context.TakeSnapshot();
    shadow.colorBlend = { SHADER_BLEND_SRC_ALPHA, SHADER_BLEND_ONE_MINUS_SRC_ALPHA };
    shadow.alphaToCoverage = true;
    EXPECT_EQ( context.TakeSnapshot(), opaque );
    shadow.translucent = true;
    const auto blended = context.TakeSnapshot();
    ASSERT_NE( opaque, blended );
    ASSERT_NE( context.FindSnapshot( blended ), nullptr );
    EXPECT_EQ( context.FindSnapshot( blended )->alphaRef, 1 );
    EXPECT_FALSE( context.FindSnapshot( blended )->alphaToCoverage );
    EXPECT_FALSE( shadow.alphaToCoverage );
    shadow.pixelProgram.staticIndex++;
    EXPECT_NE( context.TakeSnapshot(), blended );
    context.SetPixelIndex( 3 );
    context.BeginPass( blended );
    EXPECT_EQ( context.PixelIndex(), 3 );
    context.InvalidateAll();
    EXPECT_FALSE( context.InPass() );
    EXPECT_EQ( context.FindSnapshot( blended ), nullptr );
    EXPECT_EQ( context.TakeSnapshot(), 0 );
}

TEST( NativeRenderContext, RebuiltSnapshotsReusePurgedHandlesInReverseReleaseOrder )
{
    DX11::SourceRenderContext context;
    context.SetProgram( true, "z_vs", 0 );
    context.SetProgram( true, "keep_vs", 0 );
    context.SetProgram( true, "a_vs", 0 );
    context.ClearProgramReferences();
    context.SetProgram( true, "keep_vs", 0 );
    const auto kept = context.TakeSnapshot();
    context.PurgePrograms();
    context.SetProgram( true, "x_vs", 0 );
    const auto reusedHigh = context.TakeSnapshot();
    context.SetProgram( true, "y_vs", 0 );
    const auto reusedLow = context.TakeSnapshot();
    EXPECT_LT( context.CompareSnapshots( reusedLow, kept ), 0 );
    EXPECT_LT( context.CompareSnapshots( kept, reusedHigh ), 0 );
}

TEST( NativeRenderContext, SnapshotOrderUsesFirstStaticProgramRequestPerStage )
{
    DX11::SourceRenderContext context;
    context.SetProgram( true, "Z_vs", 18 );
    context.SetProgram( false, "z_ps", 10 );
    context.SetProgram( true, "a_vs", 0 );
    const auto laterVS = context.TakeSnapshot();
    context.SetProgram( true, "z_VS", 18 );
    context.SetProgram( false, "a_ps", 0 );
    const auto laterPS = context.TakeSnapshot();
    context.SetProgram( false, "Z_PS", 10 );
    const auto first = context.TakeSnapshot();
    const auto *stable = context.FindSnapshot( first );
    ASSERT_NE( stable, nullptr );
    EXPECT_LT( context.CompareSnapshots( first, laterPS ), 0 );
    EXPECT_LT( context.CompareSnapshots( laterPS, laterVS ), 0 );
    EXPECT_GT( context.CompareSnapshots( laterVS, first ), 0 );
    context.SetProgram( false, "z_ps", 10 );
    EXPECT_EQ( context.TakeSnapshot(), first );
    context.Shadow().alphaWrite = true;
    const auto next = context.TakeSnapshot();
    EXPECT_LT( context.CompareSnapshots( first, next ), 0 );
    EXPECT_EQ( context.FindSnapshot( first ), stable );
    context.InvalidateAll();
    context.SetProgram( true, "a_vs", 0 );
    const auto reloaded = context.TakeSnapshot();
    context.SetProgram( true, "z_vs", 18 );
    EXPECT_LT( context.CompareSnapshots( context.TakeSnapshot(), reloaded ), 0 );
}

TEST( NativeRenderContext, FailedOutputsStayBlockedUntilTheAffectedSlotsRecover )
{
    DX11::SourceRenderContext context;
    const auto id = context.TakeSnapshot();
    context.MarkTargetFailed( 2 );
    context.MarkViewportFailed();
    context.BeginPass( id );
    EXPECT_TRUE( context.PassState().bindingFailed );
    context.EndPass();
    context.CommitTargetSlot( 0, 17, 19 );
    context.BeginPass( id );
    EXPECT_TRUE( context.PassState().bindingFailed );
    context.CommitTargetSlot( 2, 23, SHADER_RENDERTARGET_NONE );
    EXPECT_TRUE( context.OutputBindingFailed() );
    EXPECT_EQ( context.PassState().color, 17 );
    EXPECT_EQ( context.PassState().depth, 19 );
    ShaderViewport_t viewport;
    viewport.Init( 0, 0, 640, 480 );
    context.SetViewport( viewport );
    EXPECT_FALSE( context.PassState().bindingFailed );
    context.MarkTargetFailed( 1 );
    context.InvalidateAll();
    EXPECT_TRUE( context.OutputBindingFailed() );
    context.SetRenderTarget( SHADER_RENDERTARGET_BACKBUFFER, SHADER_RENDERTARGET_DEPTHBUFFER );
    EXPECT_FALSE( context.OutputBindingFailed() );
}

TEST( NativeRenderContext, InvalidConstantsCannotDrawWithThePreviousValues )
{
    DX11::SourceRenderContext context;
    const auto id = context.TakeSnapshot();
    const float value[4]{ 1, 2, 3, 4 };
    ASSERT_TRUE( context.SetPixelConstants( 255, value, 1 ) );
    context.ClearConstantDirtyFlags();
    EXPECT_FALSE( context.SetPixelConstants( 255, value, 2 ) );
    EXPECT_FALSE( context.PixelConstantsDirty() );
    context.BeginPass( id );
    EXPECT_TRUE( context.PassState().bindingFailed );
    context.EndPass();
    context.BeginPass( id );
    EXPECT_FALSE( context.PassState().bindingFailed );
    EXPECT_FALSE( context.SetVertexConstants( 0, nullptr, 1 ) );
    EXPECT_TRUE( context.PassState().bindingFailed );
    context.EndPass();
    context.BeginPass( -1 );
    EXPECT_TRUE( context.IsInvalidated() );
    EXPECT_FALSE( context.InPass() );
    context.BeginPass( id );
    EXPECT_FALSE( context.IsInvalidated() );
    EXPECT_TRUE( context.InPass() );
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
    context.MarkBindingFailed();
    EXPECT_TRUE( context.PassState().bindingFailed );
    context.EndPass();
    EXPECT_FALSE( context.InPass() );
    EXPECT_EQ( context.CurrentSnapshot(), -1 );
    context.BeginPass( id );
    EXPECT_EQ( context.MeshDraw().vertexBase, 12 );
    EXPECT_EQ( context.PassState().passCount, 0 );
    EXPECT_FALSE( context.PassState().bindingFailed );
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
    EXPECT_TRUE( context.SetVertexConstants( 256, nullptr, 0 ) );
    EXPECT_TRUE( context.SetVertexConstants( 3, values.data(), 2 ) );
    EXPECT_FALSE( context.VertexConstantsDirty() );
    EXPECT_TRUE( context.SetPixelConstants( 254, values.data(), 2 ) );
    EXPECT_TRUE( context.PixelConstantsDirty() );
    context.ClearConstantDirtyFlags();
    EXPECT_TRUE( context.SetPixelConstants( 254, values.data(), 2 ) );
    EXPECT_FALSE( context.PixelConstantsDirty() );
    EXPECT_TRUE( context.SetPixelConstants( 255, values.data(), 1 ) );
    EXPECT_TRUE( context.PixelConstantsDirty() );

    EXPECT_FALSE( context.SetPixelConstants( -1, values.data(), 1 ) );
    EXPECT_FALSE( context.SetPixelConstants( 255, values.data(), 2 ) );
    EXPECT_FALSE( context.SetPixelConstants( 0, nullptr, 1 ) );
}
}

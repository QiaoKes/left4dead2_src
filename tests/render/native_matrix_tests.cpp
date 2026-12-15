#include <gtest/gtest.h>
#include "../../src/materialsystem/shaderapidx11/native_matrix.h"
#include "../../src/materialsystem/shaderapidx11/native_render_context.h"
#include "materialsystem/imesh.h"
#include "materialsystem/ishader.h"

namespace
{
using DX11::SourceMatrices;
using DX11::SourceRenderContext;

TEST( NativeMatrix, LocalAndGlobalProductsAndIndependentStacks )
{
    SourceMatrices m;
    m.Translate( 2, 3, 4 );
    m.Push();
    m.Scale( 2, 3, 4 );
    EXPECT_FLOAT_EQ( m.Get( MATERIAL_MODEL )[12], 2 );
    ASSERT_TRUE( m.Mode( MATERIAL_VIEW ) );
    m.Translate( 5, 0, 0 );
    EXPECT_FALSE( m.Pop() );
    ASSERT_TRUE( m.Mode( MATERIAL_MODEL ) );
    ASSERT_TRUE( m.Pop() );
    const SourceMatrices::Matrix scale{ 2,0,0,0, 0,3,0,0, 0,0,4,0, 0,0,0,1 };
    m.Multiply( scale.data(), false );
    EXPECT_FLOAT_EQ( m.Get( MATERIAL_MODEL )[12], 4 );
    EXPECT_FLOAT_EQ( m.Get( MATERIAL_MODEL )[13], 9 );
    EXPECT_FLOAT_EQ( m.Get( MATERIAL_VIEW )[12], 5 );
    EXPECT_FALSE( m.Mode( NUM_MATRIX_MODES ) );
}

TEST( NativeMatrix, CameraAndRegisterTransposePreservePerPassWrites )
{
    SourceMatrices m;
    SourceRenderContext c;
    m.Translate( 7, 8, 9 );
    m.Mode( MATERIAL_VIEW );
    m.Translate( -2, -3, 0 );
    m.FogZ( 12, c );
    ASSERT_TRUE( m.Commit( c, false ) );
    EXPECT_EQ( c.VertexConstant( VERTEX_SHADER_CAMERA_POS ), ( SourceMatrices::Plane{ 2, 3, 0.01f, 12 } ) );
    EXPECT_FLOAT_EQ( m.Direction()[2], -1 );
    EXPECT_FLOAT_EQ( c.VertexConstant( VERTEX_SHADER_MODEL )[3], 7 );
    EXPECT_FLOAT_EQ( c.VertexConstant( VERTEX_SHADER_VIEWPROJ )[3], -2 );
    EXPECT_FLOAT_EQ( c.VertexConstant( VERTEX_SHADER_MODELVIEWPROJ )[3], 5 );
    const float custom[4] = { 1, 2, 3, 4 };
    ASSERT_TRUE( c.SetVertexConstants( VERTEX_SHADER_MODELVIEWPROJ, custom, 1 ) );
    c.ClearConstantDirtyFlags();
    ASSERT_TRUE( m.Commit( c, true ) );
    EXPECT_FALSE( c.VertexConstantsDirty() );
    EXPECT_FLOAT_EQ( c.VertexConstant( VERTEX_SHADER_MODELVIEWPROJ )[3], 4 );
    m.Mode( MATERIAL_PROJECTION );
    m.Scale( 2, 3, 1 );
    ASSERT_TRUE( m.Commit( c, true ) );
    EXPECT_FLOAT_EQ( c.VertexConstant( VERTEX_SHADER_MODELVIEWPROJ )[3], 10 );
    EXPECT_FLOAT_EQ( c.VertexConstant( VERTEX_SHADER_MODELVIEWPROJ + 1 )[3], 15 );
}

TEST( NativeMatrix, CameraInverseDropsTranslationAndNearIdentitySnaps )
{
    SourceMatrices m;
    m.Mode( MATERIAL_VIEW );
    m.Translate( -10, -20, -30 );
    m.Scale( 2, 4, 8 );
    m.Mode( MATERIAL_MODEL );
    ASSERT_TRUE( m.CameraToWorld() );
    EXPECT_FLOAT_EQ( m.Get( MATERIAL_MODEL )[5], 0.25f );
    EXPECT_FLOAT_EQ( m.Get( MATERIAL_MODEL )[14], 0 );
    auto value = m.Get( MATERIAL_PROJECTION );
    value[12] = 0.0009f;
    m.Load( value.data() );
    EXPECT_FLOAT_EQ( m.Get( MATERIAL_MODEL )[12], 0 );
    value[12] = 0.0011f;
    m.Load( value.data() );
    EXPECT_FLOAT_EQ( m.Get( MATERIAL_MODEL )[12], value[12] );
}

TEST( NativeMatrix, HorizontalFovOffCenterAndHistoricalPickingAxes )
{
    SourceMatrices m;
    m.Mode( MATERIAL_PROJECTION );
    m.Perspective( 90, 2, 1, 32 );
    EXPECT_FLOAT_EQ( m.Get( MATERIAL_PROJECTION )[0], 1 );
    EXPECT_FLOAT_EQ( m.Get( MATERIAL_PROJECTION )[5], 2 );
    EXPECT_FLOAT_EQ( m.Get( MATERIAL_PROJECTION )[11], -1 );
    EXPECT_NEAR( m.NearFar()[1], 32, 1e-4f );
    m.Identity();
    m.Perspective( 90, 2, 1, 32, 0, 1, 0.5, 1 );
    EXPECT_FLOAT_EQ( m.Get( MATERIAL_PROJECTION )[0], 2 );
    EXPECT_FLOAT_EQ( m.Get( MATERIAL_PROJECTION )[8], 1 );
    m.Identity();
    m.Ortho( 0, 0, 64, 32, 0, 1 );
    EXPECT_FLOAT_EQ( m.Get( MATERIAL_PROJECTION )[5], 1.f / 16 );
    m.Identity();
    ShaderViewport_t v;
    v.Init( 10, 20, 100, 50, 0.f, 1.f );
    ASSERT_TRUE( m.Pick( 60, 35, 10, 5, v ) );
    EXPECT_FLOAT_EQ( m.Get( MATERIAL_PROJECTION )[13], 0 );
}

TEST( NativeMatrix, ProjectionClipPlaneUsesInverseTransposeWithOptionalOverride )
{
    SourceMatrices m;
    SourceRenderContext c;
    m.Mode( MATERIAL_VIEW );
    m.Translate( -2, 0, 0 );
    const float plane[4] = { 1, 0, 0, 5 };
    m.UserPlane( 5, plane );
    m.UserClip( 5, true );
    ASSERT_TRUE( m.Commit( c, false ) );
    EXPECT_EQ( m.Planes().mask, 32u );
    EXPECT_FLOAT_EQ( m.Planes().planes[5][3], -3 );
    m.OverrideTransform( true );
    ASSERT_TRUE( m.Commit( c, false ) );
    EXPECT_FLOAT_EQ( m.Planes().planes[5][3], -5 );
    m.UserClip( 5, false );
    m.OverrideTransform( false );
    m.Scale( 0, 1, 1 );
    m.UserClip( 5, true );
    EXPECT_FALSE( m.Commit( c, false ) );
}

TEST( NativeMatrix, FastClipKeepsOriginalProjectionForQueries )
{
    SourceMatrices m;
    SourceRenderContext c;
    m.Mode( MATERIAL_PROJECTION );
    m.Perspective( 90, 1, 1, 16 );
    const auto original = m.Get( MATERIAL_PROJECTION );
    m.HeightMode( MATERIAL_HEIGHTCLIPMODE_RENDER_ABOVE_HEIGHT );
    ASSERT_TRUE( m.Commit( c, false ) );
    EXPECT_EQ( m.Get( MATERIAL_PROJECTION ), original );
    EXPECT_FLOAT_EQ( c.VertexConstant( VERTEX_SHADER_VIEWPROJ + 2 )[3], original[14] / 2 );
    m.HeightMode( MATERIAL_HEIGHTCLIPMODE_DISABLE );
    ASSERT_TRUE( m.Commit( c, false ) );
    EXPECT_FLOAT_EQ( c.VertexConstant( VERTEX_SHADER_VIEWPROJ + 2 )[3], original[14] );
}

TEST( NativeMatrix, BoneZeroUpdatesModelAndRemapWritesOnlySelectedRows )
{
    SourceMatrices m;
    SourceRenderContext c;
    const float bone[12] = { 1,0,0,7, 0,1,0,8, 0,0,1,9 };
    m.SetWeights( 2 );
    EXPECT_FALSE( m.LoadBone( NUM_MODEL_TRANSFORMS, bone ) );
    ASSERT_TRUE( m.LoadBone( 0, bone ) );
    ASSERT_TRUE( m.LoadBone( 2, bone ) );
    EXPECT_FLOAT_EQ( m.Get( MATERIAL_MODEL )[12], 7 );
    MeshInstanceData_t instance{};
    m.FillInstance( instance );
    EXPECT_EQ( instance.m_nBoneCount, 3 );
    MeshBoneRemap_t remap{};
    remap.m_nActualBoneIndex = 5;
    remap.m_nSrcBoneIndex = 2;
    instance.m_nBoneCount = 1;
    instance.m_pBoneRemap = &remap;
    ASSERT_TRUE( m.CommitSkinning( c, instance, false ) );
    EXPECT_FLOAT_EQ( c.VertexConstant( VERTEX_SHADER_BONE_TRANSFORM( 5 ) + 2 )[3], 9 );
    EXPECT_FLOAT_EQ( c.VertexConstant( VERTEX_SHADER_MODEL )[3], 0 );
    remap.m_nActualBoneIndex = NUM_MODEL_TRANSFORMS;
    EXPECT_FALSE( m.CommitSkinning( c, instance, false ) );
}
}

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <d3dcompiler.h>
#include <d3d11shader.h>
#include <wrl/client.h>
#include <gtest/gtest.h>
#include "../../src/materialsystem/shaderapidx11/native_sm5.h"

namespace
{
using DX11::FindSM5;
using Microsoft::WRL::ComPtr;

void CheckBinding( ID3D11ShaderReflection *reflection, const char *name, D3D_SHADER_INPUT_TYPE kind, UINT slot )
{
    D3D11_SHADER_INPUT_BIND_DESC binding{};
    ASSERT_EQ( reflection->GetResourceBindingDescByName( name, &binding ), S_OK ) << name;
    EXPECT_EQ( binding.Type, kind );
    EXPECT_EQ( binding.BindPoint, slot );
}

void CheckShader( DX11::SM5Bytecode code, bool vertex )
{
    ASSERT_NE( code.data, nullptr );
    ComPtr<ID3D11ShaderReflection> reflection;
    ASSERT_EQ( D3DReflect( code.data, code.size, IID_PPV_ARGS( &reflection ) ), S_OK );
    D3D11_SHADER_DESC desc{};
    ASSERT_EQ( reflection->GetDesc( &desc ), S_OK );
    EXPECT_EQ( D3D11_SHVER_GET_TYPE( desc.Version ),
               vertex ? D3D11_SHVER_VERTEX_SHADER : D3D11_SHVER_PIXEL_SHADER );
    EXPECT_EQ( D3D11_SHVER_GET_MAJOR( desc.Version ), 5u );
    CheckBinding( reflection.Get(), "SourceConstants", D3D_SIT_CBUFFER, 0 );
    D3D11_SHADER_VARIABLE_DESC registers{};
    ASSERT_EQ( reflection->GetConstantBufferByName( "SourceConstants" )->GetVariableByName( "c" )
                   ->GetDesc( &registers ), S_OK );
    EXPECT_EQ( registers.StartOffset, 0u );
    EXPECT_EQ( registers.Size, 256u * 16u );
    if ( vertex )
    {
        CheckBinding( reflection.Get(), "Viewport", D3D_SIT_CBUFFER, 2 );
        CheckBinding( reflection.Get(), "MatrixClipPlanes", D3D_SIT_CBUFFER, 3 );
        bool color = false;
        for ( UINT i = 0; i < desc.InputParameters; ++i )
        {
            D3D11_SIGNATURE_PARAMETER_DESC input{};
            ASSERT_EQ( reflection->GetInputParameterDesc( i, &input ), S_OK );
            if ( !_stricmp( input.SemanticName, "COLOR" ) ) color = true;
        }
        EXPECT_EQ( color, code.vertexColor );
    }
    else
    {
        CheckBinding( reflection.Get(), "PixelState", D3D_SIT_CBUFFER, 2 );
        CheckBinding( reflection.Get(), "baseTexture", D3D_SIT_TEXTURE, 0 );
        CheckBinding( reflection.Get(), "baseSampler", D3D_SIT_SAMPLER, 0 );
    }
}

// Original PC combo keys observed in the hotel and streets. These variants may
// omit s0 or b0, so validate their actual stage independently of CheckShader.
TEST( NativeSM5, CampaignPassesResolveToOriginalStages )
{
    struct Key { bool vertex; const char *name; int fixed, dynamic; };
    const Key keys[]{
        { true, "spritecard_vs20", 4224, 0 }, { false, "spritecard_ps20b", 43200, 0 },
        { true, "refract_vs20", 8, 0 }, { false, "refract_ps20b", 32, 0 },
        { false, "haloadd_ps20b", 0, 0 },
        { true, "lightmappedgeneric_flashlight_vs30", 2, 0 }, { false, "flashlight_ps30", 12, 0 },
        { true, "eye_refract_vs30", 152, 3 }, { false, "eye_refract_ps30", 90, 0 },
        { false, "infected_ps30", 1990, 0 }, { false, "infected_ps30", 70, 0 },
        { false, "vertexlit_and_unlit_generic_ps30", 528, 0 },
        { false, "vertexlit_and_unlit_generic_ps30", 532, 0 },
        { false, "vertexlit_and_unlit_generic_ps30", 246288, 0 },
        { true, "black_vs20", 0, 0 }, { false, "black_ps20b", 0, 0 },
        { false, "luminance_compare_ps20b", 0, 0 },
        { true, "eye_refract_vs30", 136, 4 }, { true, "eye_refract_vs30", 136, 7 },
        { false, "eye_refract_ps30", 80, 1 }, { false, "eye_refract_ps30", 80, 2 },
        { false, "lightmappedgeneric_ps20b", 9437952, 2 },
        { true, "splinecard_vs20", 0, 0 }, { true, "splinerope_vs20", 0, 0 },
        { false, "splinerope_ps20b", 0, 0 }, { false, "spritecard_ps20b", 3, 0 },
        { true, "spritecard_vs20", 1036, 0 }, { true, "spritecard_vs20", 12, 0 },
        { false, "vertexlit_and_unlit_generic_bump_ps30", 240, 12 },
        { false, "vertexlit_and_unlit_generic_bump_ps30", 240, 14 },
    };
    for ( const auto &key : keys )
    {
        SCOPED_TRACE( key.name );
        auto code = FindSM5( key.vertex, key.name, key.fixed, key.dynamic );
        ASSERT_NE( nullptr, code.data );
        ComPtr<ID3D11ShaderReflection> reflection;
        ASSERT_EQ( S_OK, D3DReflect( code.data, code.size, IID_PPV_ARGS( &reflection ) ) );
        D3D11_SHADER_DESC desc{};
        ASSERT_EQ( S_OK, reflection->GetDesc( &desc ) );
        EXPECT_EQ( D3D11_SHVER_GET_TYPE( desc.Version ),
                   key.vertex ? D3D11_SHVER_VERTEX_SHADER : D3D11_SHVER_PIXEL_SHADER );
    }
}

TEST( NativeSM5, OriginalGenericOffsetsAndIndependentVertexAlpha )
{
    // VS20 with static control flow, pixel fog, vertex alpha but no RGB tint.
    CheckShader( FindSM5( true, "VertexLit_and_unlit_Generic_vs20", 147456 + 294912 + 48, 0 ), true );
    CheckShader( FindSM5( false, "vertexlit_and_unlit_generic_ps20b", 15728640, 0 ), false );
    CheckShader( FindSM5( true, "vertexlit_and_unlit_generic_vs30", 98304, 0 ), true );
    CheckShader( FindSM5( false, "vertexlit_and_unlit_generic_ps30", 7864320 + 256, 2 ), false );
}

TEST( NativeSM5, RejectsInvalidOrUnportedVariants )
{
    const char *ps = "vertexlit_and_unlit_generic_ps30";
    EXPECT_EQ( FindSM5( true, ps, 0, 0 ).data, nullptr );
    EXPECT_EQ( FindSM5( false, nullptr, 0, 0 ).data, nullptr );
    EXPECT_EQ( FindSM5( false, "UnlitGeneric", 0, 0 ).data, nullptr );
    EXPECT_EQ( FindSM5( false, ps, 0, -1 ).data, nullptr );
    EXPECT_EQ( FindSM5( false, ps, 0, 1 ).data, nullptr ); // shadows without flashlight
    EXPECT_EQ( FindSM5( false, ps, 2048, 0 ).data, nullptr ); // detail mode without texture
    EXPECT_NE( FindSM5( false, ps, 2048 + 4, 0 ).data, nullptr );
    EXPECT_EQ( FindSM5( false, ps, 2048 + 4 + 245760, 0 ).data, nullptr );
}

TEST( NativeSM5, PreservesWorldFastPathSkipAndSharesEquivalentBytecode )
{
    const int world = 81788928 + 12 * 786432 + 16;
    const char *ps = "lightmappedgeneric_ps20b";
    CheckShader( FindSM5( true, "lightmappedgeneric_vs20", 32768 + 128, 1 ), true );
    CheckShader( FindSM5( false, ps, world, 2 ), false );
    EXPECT_EQ( FindSM5( false, ps, world, 1 ).data, nullptr );
    EXPECT_EQ( FindSM5( false, ps, world, 0 ).data, FindSM5( false, ps, world, 3 ).data );
}
TEST( NativeSM5, LitInputTypesMatchPcCompressedDeclaration )
{
    const char *vs = "vertexlit_and_unlit_generic_vs30";
    const auto code = FindSM5( true, vs, 98304 + 64, 1 + 2 + 4 + 8 );
    ASSERT_NE( code.data, nullptr );
    ComPtr<ID3D11ShaderReflection> reflection;
    ASSERT_EQ( D3DReflect( code.data, code.size, IID_PPV_ARGS( &reflection ) ), S_OK );
    D3D11_SHADER_DESC desc{};
    ASSERT_EQ( reflection->GetDesc( &desc ), S_OK );
    int found = 0;
    for ( UINT i = 0; i < desc.InputParameters; ++i )
    {
        D3D11_SIGNATURE_PARAMETER_DESC input{};
        ASSERT_EQ( reflection->GetInputParameterDesc( i, &input ), S_OK );
        if ( input.SemanticIndex == 0 &&
             ( !_stricmp( input.SemanticName, "NORMAL" ) || !_stricmp( input.SemanticName, "BLENDINDICES" ) ) )
        {
            EXPECT_EQ( input.ComponentType, D3D_REGISTER_COMPONENT_UINT32 );
            ++found;
        }
        if ( !_stricmp( input.SemanticName, "BLENDWEIGHT" ) )
        {
            EXPECT_EQ( input.ComponentType, D3D_REGISTER_COMPONENT_SINT32 );
            ++found;
        }
        if ( !_stricmp( input.SemanticName, "COLOR" ) )
        {
            EXPECT_EQ( input.SemanticIndex, 1u );
            ++found;
        }
    }
    EXPECT_EQ( found, 4 );
    EXPECT_EQ( FindSM5( true, vs, 98304 + 16, 4 ).data, nullptr ); // COLOR0 + static lighting
}

TEST( NativeSM5, WorldDirectionsAndPostProcessSkipRules )
{
    const int ssBump = 81788928 + 12 * 786432 + 2 * 32 + 6144;
    CheckShader( FindSM5( true, "lightmappedgeneric_vs20", 32768 + 8 + 32, 1 ), true );
    CheckShader( FindSM5( false, "lightmappedgeneric_ps20b", ssBump, 2 ), false );
    EXPECT_EQ( FindSM5( false, "engine_post_ps20b", 0, 64 ).data, nullptr );
    EXPECT_NE( FindSM5( false, "engine_post_ps20b", 8192, 64 + 32 + 3 ).data, nullptr );
    EXPECT_EQ( FindSM5( false, "blurfilter_ps20b", 10, 0 ).data, nullptr );
    EXPECT_NE( FindSM5( false, "blurfilter_ps20b", 14, 0 ).data, nullptr );
    EXPECT_NE( FindSM5( true, "Downsample_vs20", 0, 0 ).data, nullptr );
    EXPECT_NE( FindSM5( false, "motion_blur_ps20b", 0, 14 ).data, nullptr );
    EXPECT_EQ( FindSM5( false, "motion_blur_ps20b", 0, 15 ).data, nullptr );
}

TEST( NativeSM5, ScreenSkyAndProjectedShadowPrograms )
{
    CheckShader( FindSM5( true, "sky_vs20", 0, 0 ), true );
    CheckShader( FindSM5( false, "sky_hdr_compressed_rgbs_ps20b", 0, 0 ), false );
    CheckShader( FindSM5( false, "floatcombine_autoexpose_ps20b", 0, 0 ), false );
    const auto copy = FindSM5( false, "floatcombine_ps20b", 0, 0 );
    ASSERT_NE( copy.data, nullptr );
    EXPECT_EQ( copy.data, FindSM5( false, "floattoscreen_vanilla_ps20b", 0, 0 ).data );
    CheckShader( FindSM5( true, "shadow_vs20", 2, 0 ), true );
    CheckShader( FindSM5( false, "shadow_ps20b", 0, 0 ), false );
    CheckShader( FindSM5( false, "shadow_ps20b", 1, 0 ), false );
    EXPECT_EQ( FindSM5( true, "shadow_vs20", 3, 0 ).data, nullptr );
}

TEST( NativeSM5, WorldDetailAndParticleKeys )
{
    constexpr int world = 81788928 + 16;
    constexpr int directional = 32 + 6144;
    constexpr int detail = 786432;
    const char *ps = "lightmappedgeneric_ps20b";
    CheckShader( FindSM5( true, "lightmappedgeneric_vs20", 32768 + 128 + 16 + 8 + 32, 0 ), true );
    CheckShader( FindSM5( false, ps, world + directional + 10 * detail, 3 ), false );
    CheckShader( FindSM5( false, ps, world + 11 * detail, 0 ), false );
    EXPECT_EQ( FindSM5( false, ps, world + 10 * detail, 0 ).data, nullptr );
    EXPECT_EQ( FindSM5( false, ps, world + directional + 11 * detail, 0 ).data, nullptr );
    EXPECT_EQ( FindSM5( false, ps, world + 6 * detail, 0 ).data, nullptr );
    for ( int orientation = 0; orientation < 4; ++orientation )
        CheckShader( FindSM5( true, "spritecard_vs20", 128 + 256 + 1024, orientation ), true );
    CheckShader( FindSM5( false, "spritecard_ps20b", 192, 0 ), false );
    CheckShader( FindSM5( false, "spritecard_ps20b", 1536 + 3072, 0 ), false );
    EXPECT_EQ( FindSM5( false, "spritecard_ps20b", 1536 + 3072 + 192, 0 ).data, nullptr );
}

TEST( NativeSM5, SelfIlluminationUsesSeparateModelMaskAndWorldTint )
{
    const auto model = FindSM5( false, "vertexlit_and_unlit_generic_ps30", 7864320 + 128 + 16, 0 );
    ASSERT_NE( model.data, nullptr );
    ComPtr<ID3D11ShaderReflection> reflection;
    ASSERT_EQ( D3DReflect( model.data, model.size, IID_PPV_ARGS( &reflection ) ), S_OK );
    CheckBinding( reflection.Get(), "selfIllumMask", D3D_SIT_TEXTURE, 11 );
    const char *ps = "lightmappedgeneric_ps20b";
    constexpr int world = 81788928 + 12 * 786432 + 1536;
    CheckShader( FindSM5( false, ps, world, 0 ), false );
    CheckShader( FindSM5( false, ps, world, 2 ), false );
    EXPECT_NE( FindSM5( false, ps, world, 0 ).data, FindSM5( false, ps, world, 2 ).data );
    EXPECT_EQ( FindSM5( false, ps, world + 40894464, 0 ).data, nullptr );
}
}

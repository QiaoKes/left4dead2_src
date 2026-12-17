#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <d3dcompiler.h>
#include <d3d11shader.h>
#include <wrl/client.h>
#include <filesystem>
#include <fstream>
#include <vector>
#include <gtest/gtest.h>
#include "../../src/materialsystem/shaderapidx11/native_sm5.h"
#include "../../src/materialsystem/shaderapidx11/native_shadow_sampling.h"

namespace
{
using DX11::FindSM5;
using Microsoft::WRL::ComPtr;

TEST( NativeSM5, WorkshopModelCombinationsResolveOffline )
{
    ASSERT_TRUE( DX11::EnsureSM5() );
    for ( int fixed : {120, 680, 720, 740, 760, 31380, 232960, 233000} )
    {
        for ( int dynamic : {0, 2, 4} )
            EXPECT_NE( FindSM5( false, "phong_ps30", fixed, dynamic ).data, nullptr ) << fixed << "/" << dynamic;
    }
    for ( int fixed : {232960, 233000} )
        EXPECT_NE( FindSM5( false, "phong_ps30", fixed, 6 ).data, nullptr );
    EXPECT_NE( FindSM5( false, "phong_ps30", 31700, 10 ).data, nullptr );
    const auto generic = FindSM5( false, "vertexlit_and_unlit_generic_ps30", 9830552, 0 );
    ASSERT_NE( generic.data, nullptr );
    ComPtr<ID3D11ShaderReflection> reflection;
    ASSERT_EQ( S_OK, D3DReflect( generic.data, generic.size, IID_PPV_ARGS( &reflection ) ) );
    D3D11_SHADER_INPUT_BIND_DESC binding{};
    ASSERT_EQ( S_OK, reflection->GetResourceBindingDescByName( "SourceComboIndex", &binding ) );
    EXPECT_EQ( binding.BindPoint, 6u );
    EXPECT_EQ( FindSM5( false, "phong_ps30", 120, 20 ).data, nullptr );
}

TEST( NativeSM5, ValidatesArchiveAndRejectsDamagedCopies )
{
    ASSERT_TRUE( DX11::EnsureSM5() );
    wchar_t file[32768];
    auto length = GetModuleFileNameW( nullptr, file, DWORD( std::size( file ) ) );
    ASSERT_GT( length, 0u );
    ASSERT_LT( length, std::size( file ) );
    auto path = std::filesystem::path( file ).parent_path() / L"shaders" / L"dx11_sm5.bin";
    std::ifstream input( path, std::ios::binary );
    ASSERT_TRUE( input );
    std::vector<unsigned char> bytes{ std::istreambuf_iterator<char>( input ), {} };
    ASSERT_GT( bytes.size(), 64u );
    ASSERT_TRUE( DX11::ValidateSM5( bytes ) );
    EXPECT_FALSE( DX11::ValidateSM5( std::span( bytes ).first( 63 ) ) );
    for ( size_t pos : { size_t( 0 ), size_t( 8 ), size_t( 64 ), bytes.size() - 1 } )
    {
        bytes[pos] ^= 1;
        EXPECT_FALSE( DX11::ValidateSM5( bytes ) ) << pos;
        bytes[pos] ^= 1;
    }
    bytes.pop_back();
    EXPECT_FALSE( DX11::ValidateSM5( bytes ) );
}

TEST( NativeSM5, SharedBytecodeAddressSurvivesOtherBlockLoads )
{
    auto a = FindSM5( false, "decalmodulate_ps20b", 0, 0 );
    ASSERT_NE( a.data, nullptr );
    ASSERT_NE( FindSM5( true, "windowimposter_vs20", 1, 0 ).data, nullptr );
    auto b = FindSM5( false, "DECALMODULATE_PS30", 0, 0 );
    EXPECT_EQ( a.data, b.data );
    EXPECT_EQ( a.size, b.size );
    EXPECT_EQ( std::memcmp( a.data, "DXBC", 4 ), 0 );
}

TEST( NativeSM5, LighthouseBrokenWallUsesRetailDetailAlias )
{
    const char *ps = "vertexlit_and_unlit_generic_bump_ps30";
    for ( int fog : { 0, 1720320 } )
    {
        for ( int lights = 0; lights <= 4; ++lights )
            for ( int flags = 0; flags < 4; ++flags )
            {
                const int dynamic = lights + 5 * flags;
                const auto wall = FindSM5( false, ps, fog + 77560, dynamic );
                ASSERT_NE( wall.data, nullptr );
                EXPECT_EQ( wall.data, FindSM5( false, ps, fog + 5880, dynamic ).data );
            }
        EXPECT_NE( FindSM5( false, ps, fog + 80080, 20 ).data, nullptr );
    }
}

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
            // COLOR1..3 carry baked light on the secondary stream.
            if ( input.SemanticIndex == 0 && !_stricmp( input.SemanticName, "COLOR" ) ) color = true;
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

TEST( NativeSM5, InfectedDepthOnlyReadsWoundMask )
{
    const auto code = FindSM5( false, "infected_ps30", 720, 0 );
    ASSERT_NE( code.data, nullptr );
    UINT comparison = 0, textures = 0;
    ASSERT_TRUE( DX11::PixelBindings( code, comparison, textures ) );
    EXPECT_EQ( comparison, 0u );
    EXPECT_EQ( textures, 1u << 6 );
}

TEST( NativeSM5, SpecialInfectedPhongDetailUsesTheOriginalLightAndShadowSlots )
{
    CheckShader( FindSM5( true, "phong_vs30", 16, 3 ), true );
    for ( int warp : { 0, 640 } )
    {
        SCOPED_TRACE( warp );
        for ( int dynamicIndex = 0; dynamicIndex < 10; ++dynamicIndex )
        {
            SCOPED_TRACE( dynamicIndex );
            const int lights = dynamicIndex / 2;
            const auto code = FindSM5( false, "phong_ps30", 23040 + warp, dynamicIndex );
            ASSERT_NE( code.data, nullptr );
            UINT comparison = 0, textures = 0;
            ASSERT_TRUE( DX11::PixelBindings( code, comparison, textures ) );
            EXPECT_EQ( comparison, 0u );
            EXPECT_NE( textures & ( 1u << 13 ), 0u );
            EXPECT_EQ( textures & ( 1u << 2 ), warp && lights ? 1u << 2 : 0u );
        }
        const auto projected = FindSM5( false, "phong_ps30", 23360 + warp, 10 );
        ASSERT_NE( projected.data, nullptr );
        UINT comparison = 0, textures = 0;
        ASSERT_TRUE( DX11::PixelBindings( projected, comparison, textures ) );
        EXPECT_EQ( comparison, 1u << 4 );
        EXPECT_NE( textures & ( 1u << 13 ), 0u );
        EXPECT_EQ( textures & ( 1u << 2 ), 0u );
    }
    EXPECT_EQ( FindSM5( false, "phong_ps30", 23360, 10 ).data,
               FindSM5( false, "phong_ps30", 24000, 10 ).data );
}

TEST( NativeSM5, LegacyPhongTintKeepsEnvironmentReflection )
{
    for ( int dynamicIndex = 0; dynamicIndex < 10; ++dynamicIndex )
    {
        SCOPED_TRACE( dynamicIndex );
        const auto code = FindSM5( false, "phong_ps30", 215080, dynamicIndex );
        ASSERT_NE( code.data, nullptr );
        UINT comparison = 0, textures = 0;
        ASSERT_TRUE( DX11::PixelBindings( code, comparison, textures ) );
        EXPECT_EQ( comparison, 0u );
        EXPECT_NE( textures & ( 1u << 8 ), 0u );
    }
}

TEST( NativeSM5, ShatteredGlassBindsMaskDetailAndBothCubemaps )
{
    CheckShader( FindSM5( true, "shatteredglass_vs20", 5, 0 ), true );
    for ( int hdr = 0; hdr <= 2; ++hdr )
    {
        const auto code = FindSM5( false, "shatteredglass_ps20b", 5 + 16 * hdr, 0 );
        CheckShader( code, false );
        UINT comparison = 0, textures = 0;
        ASSERT_TRUE( DX11::PixelBindings( code, comparison, textures ) );
        EXPECT_EQ( comparison, 0u );
        EXPECT_EQ( textures, 0x6fu ); // base, lightmap, reflection, detail, mask, normalization
    }
}

// Original PC combo keys observed or modeled across stock campaigns. These variants may
// omit s0 or b0, so validate their actual stage independently of CheckShader.
TEST( NativeSM5, CampaignPassesResolveToOriginalStages )
{
    struct Key { bool vertex; const char *name; int fixed, dynamic; };
    const Key keys[]{
        { true, "lightmappedgeneric_vs20", 33280, 1 }, { false, "lightmappedgeneric_ps20b", 91422720, 2 },
        { true, "vertexlit_and_unlit_generic_vs30", 98816, 3 },
        { false, "vertexlit_and_unlit_generic_ps30", 7909396, 2 },
        { true, "windowimposter_vs20", 1, 0 }, { false, "windowimposter_ps20b", 0, 0 },
        { true, "windowimposter_vs20", 2, 0 }, { false, "windowimposter_ps20", 0, 0 },
        { true, "cable_vs20", 1, 0 }, { false, "cable_ps20b", 0, 0 },
        { true, "lightmappedgeneric_vs20", 32940, 1 },
        { true, "lightmappedgeneric_vs20", 32828, 0 },
        { true, "lightmappedgeneric_vs20", 34988, 1 },
        { true, "lightmappedgeneric_vs20", 35000, 0 },
        { false, "lightmappedgeneric_ps20b", 81893456, 2 },
        { true, "lightmappedgeneric_vs20", 36908, 1 },
        { false, "lightmappedgeneric_ps20b", 91237120, 2 },
        { false, "lightmappedgeneric_ps20b", 91334000, 2 },
        { false, "lightmappedgeneric_ps20b", 91334000, 6 },
        { false, "lightmappedgeneric_ps20b", 87303424, 2 },
        { false, "lightmappedgeneric_ps20b", 89662720, 2 },
        { false, "lightmappedgeneric_ps20b", 81795328, 2 },
        { true, "lightmappedgeneric_vs20", 32788, 0 },
        { true, "lightmappedgeneric_vs20", 32956, 0 },
        { false, "lightmappedgeneric_ps20b", 81798416, 2 },
        { false, "lightmappedgeneric_ps20b", 81789888, 3 },
        { false, "flashlight_ps30", 7636, 1 },
        { true, "vertexlit_and_unlit_generic_vs30", 16384, 7 },
        { false, "lightmappedgeneric_ps20b", 81798368, 3 },
        { false, "lightmappedgeneric_ps20b", 81798400, 2 },
        { false, "lightmappedgeneric_ps20b", 81795104, 6 },
        { false, "lightmappedgeneric_ps20b", 83361792, 6 },
        { false, "lightmappedgeneric_ps20b", 84148224, 6 },
        { false, "vertexlit_and_unlit_generic_ps30", 7864380, 0 },
        { false, "vertexlit_and_unlit_generic_ps30", 7864380, 2 },
        { false, "lightmappedgeneric_ps20b", 91226688, 4 },
        { false, "lightmappedgeneric_ps20b", 91235408, 2 },
        { false, "lightmappedgeneric_ps20b", 91235584, 6 },
        { false, "lightmappedgeneric_ps20b", 91235552, 6 },
        { false, "vertexlit_and_unlit_generic_ps30", 7864340, 2 },
        { false, "lightmappedgeneric_ps20b", 91235600, 2 },
        { true, "vertexlit_and_unlit_generic_vs30", 98336, 11 },
        { false, "phong_ps30", 17960, 2 },
        { false, "phong_ps30", 448020, 2 },
        { false, "vertexlit_and_unlit_generic_bump_ps30", 1725520, 14 },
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

TEST( NativeSM5, ProjectedShadowFilterFollowsCompiledProgram )
{
    // PC flashlight_ps30: static filter * 1152; dynamic shadow bit = 1.
    const char *name = "flashlight_ps30";
    for ( int mode = 0; mode < 3; ++mode )
    {
        for ( int enabled = 0; enabled <= 1; ++enabled )
        {
            SCOPED_TRACE( mode );
            auto code = FindSM5( false, name, 6912 + mode * 1152, enabled );
            ASSERT_NE( code.data, nullptr );
            UINT mask = ~0u;
            UINT texturesRead = 0;
            ASSERT_TRUE( DX11::PixelBindings( code, mask, texturesRead ) );
            EXPECT_EQ( mask, enabled && mode == 0 ? 1u << 7 : 0u );
            if ( enabled )
            {
                ComPtr<ID3D11ShaderReflection> reflection;
                ASSERT_EQ( S_OK, D3DReflect( code.data, code.size, IID_PPV_ARGS( &reflection ) ) );
                CheckBinding( reflection.Get(), "flashDepth", D3D_SIT_TEXTURE, 7 );
                CheckBinding( reflection.Get(), "randomRotation", D3D_SIT_TEXTURE, 5 );
                CheckBinding( reflection.Get(), "FlashViewport", D3D_SIT_CBUFFER, 4 );
            }
        }
    }
}

TEST( NativeSM5, SwampShadowAndWindPasses )
{
    struct Entry { const char *name; int fixed, dynamic; UINT slot; };
    const Entry keys[]{
        { "water_ps20b", 1272, 1, 7 }, { "infected_ps30", 1990, 5, 1 }, { "eye_refract_ps30", 90, 5, 6 },
        { "phong_ps30", 2240, 10, 4 }, { "flashlight_ps30", 6934, 1, 7 },
        { "vertexlit_and_unlit_generic_ps30", 7865088, 1, 8 },
        { "vertexlit_and_unlit_generic_bump_ps30", 1723600, 20, 8 },
    };
    for ( const auto &key : keys )
    {
        SCOPED_TRACE( key.name );
        auto code = FindSM5( false, key.name, key.fixed, key.dynamic );
        ASSERT_NE( code.data, nullptr );
        UINT mask = 0;
        UINT texturesRead = 0;
        ASSERT_TRUE( DX11::PixelBindings( code, mask, texturesRead ) );
        EXPECT_EQ( mask, 1u << key.slot );
    }
    CheckShader( FindSM5( true, "water_vs20", 12, 0 ), true );
    CheckShader( FindSM5( true, "depthwrite_vs30", 4, 1 ), true );
    CheckShader( FindSM5( true, "vertexlit_and_unlit_generic_vs30", 16384, 5 ), true );
    CheckShader( FindSM5( true, "vertexlit_and_unlit_generic_vs30", 16512, 1 ), true );
    CheckShader( FindSM5( true, "vertexlit_and_unlit_generic_vs30", 98448, 0 ), true );
    CheckShader( FindSM5( false, "vertexlit_and_unlit_generic_ps30", 7864468, 2 ), false );
    CheckShader( FindSM5( false, "vertexlit_and_unlit_generic_ps30", 10076216, 2 ), false );
    CheckShader( FindSM5( false, "vertexlit_and_unlit_generic_bump_ps30", 1721080, 13 ), false );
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
    for ( int skipped : { 1, 4, 6 } )
        EXPECT_EQ( FindSM5( false, ps, skipped * 2048 + 4, 0 ).data, nullptr );
    EXPECT_EQ( FindSM5( false, ps, 4096, 0 ).data, nullptr ); // detail mode without texture
    EXPECT_NE( FindSM5( false, ps, 4096 + 4, 0 ).data, nullptr );
    EXPECT_EQ( FindSM5( false, ps, 4096 + 4 + 245760, 0 ).data, nullptr );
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

#include <gtest/gtest.h>
#include <string>
#include <vector>
#include "../../src/materialsystem/pbr_pack.h"

namespace
{
using namespace PbrPack;

TEST( PbrPack, NativeDeclarationAlwaysWinsBeforeDefaults )
{
    KeyValues::AutoDelete vmt( "LightmappedGeneric" );
    vmt->SetString( "$basetexture", "test/floor" );
    EXPECT_TRUE( AllowsPack( *vmt ) );
    for ( int version : { 0, 1, 2 } )
    {
        vmt->SetInt( "$pbrversion", version );
        EXPECT_FALSE( AllowsPack( *vmt ) );
    }
    vmt->SetString( "$pbrversion", "bad" );
    EXPECT_FALSE( AllowsPack( *vmt ) );
    vmt->Clear();
    vmt->SetString( "$PbrNormal", "test/normal" );
    EXPECT_FALSE( AllowsPack( *vmt ) );
    vmt->Clear();
    vmt->SetString( "dx9?$basetexture", "test/other" );
    EXPECT_FALSE( AllowsPack( *vmt ) );
    vmt->Clear();
    vmt->SetInt( " $PBRVERSION", 0 );
    EXPECT_FALSE( AllowsPack( *vmt ) );
    vmt->Clear();
    vmt->SetString( "$phongexponenttexture\t", "test/exponent" );
    EXPECT_FALSE( AllowsPack( *vmt ) );
}

TEST( PbrPack, DigestUsesAuthoredTexturesInStableShaderOrder )
{
    KeyValues::AutoDelete vmt( "VertexLitGeneric" );
    vmt->SetString( "$PhongExponentTexture", "mod/exponent" );
    vmt->SetString( "$Detail", "mod/detail" );
    vmt->SetString( "$Envmap", "mod/cube" );
    vmt->SetString( "$basetexture", "stock/body" );
    vmt->SetString( "$bumpmap", "stock/body_normal" );
    vmt->SetString( "$color", "[1 1 1]" );
    vmt->SetString( "$customlookup", "mod/lookup" );
    const char *params[] = { "$BASETexture", "$envmap", nullptr, "$detail", "$bumpmap",
                             "$customlookup", "$phongexponenttexture", "$flashlighttexture" };
    auto textureAt = [&]( int index ) { return params[index]; };
    std::vector<std::string> seen;
    auto record = [&]( const char *value ) { seen.emplace_back( value ); return true; };
    ASSERT_TRUE( VisitTextureSources( *vmt, int( std::size( params ) ), textureAt, record ) );
    EXPECT_EQ( seen, ( std::vector<std::string>{ "stock/body", "stock/body_normal", "mod/detail",
                                                "mod/cube", "mod/lookup", "mod/exponent" } ) );
    vmt->SetString( "$Envmap", "ENV_CUBEMAP" );
    seen.clear();
    ASSERT_TRUE( VisitTextureSources( *vmt, int( std::size( params ) ), textureAt, record ) );
    EXPECT_EQ( seen, ( std::vector<std::string>{ "stock/body", "stock/body_normal", "mod/detail",
                                                "mod/lookup", "mod/exponent" } ) );
}

TEST( PbrPack, UnresolvedOrAmbiguousExtraTexturesRejectTheWholeDigest )
{
    KeyValues::AutoDelete vmt( "LightmappedGeneric" );
    auto textureAt = []( int ) { return "$albedo"; };
    auto available = []( const char *path ) { return V_stricmp( path, "missing" ) != 0; };
    EXPECT_FALSE( VisitTextureSources( *vmt, 1, textureAt, available ) );
    vmt->SetString( "$basetexture", "stock/floor" );
    ASSERT_TRUE( VisitTextureSources( *vmt, 1, textureAt, available ) );
    vmt->SetString( "$albedo", "missing" );
    EXPECT_FALSE( VisitTextureSources( *vmt, 1, textureAt, available ) );
    vmt->SetInt( "$albedo", 1 );
    EXPECT_FALSE( VisitTextureSources( *vmt, 1, textureAt, available ) );
    vmt->SetString( "$albedo", "mod/a" );
    ASSERT_TRUE( VisitTextureSources( *vmt, 1, textureAt, available ) );
    vmt->AddSubKey( new KeyValues( "$ALBEDO", nullptr, "mod/b" ) );
    EXPECT_FALSE( VisitTextureSources( *vmt, 1, textureAt, available ) );
}

TEST( PbrPack, RejectsAbsoluteAndNonCanonicalPaths )
{
    EXPECT_TRUE( Relative( "floor/sub_folder/img-2.dds" ) );
    for ( auto *path : { "", "C:/x.dds", "//host/x.dds", "../x.dds", "dir/../x.dds", "dir//x.dds",
                         "dir/./x.dds", "dir\\x.dds", "dir./x.dds", "/x.dds", "dir/" } )
        EXPECT_FALSE( Relative( path ) ) << path;
}

TEST( PbrPack, SelectsCompleteWorldInputsOrLeavesPriorSelectionIntact )
{
    KeyValues::AutoDelete entry( "floor" );
    ASSERT_TRUE( entry->LoadFromBuffer( "test.kv", R"kv(
        "floor" { "albedo" "a.dds" "normal" "n.dds" "roughness" "r.dds"
                  "detail" "d.dds" "detail_scale" "1" "detail_factor" "0.72"
                  "probe" "maps/example/c0_0_0" }
    )kv" ) );
    Inputs result;
    ASSERT_TRUE( ReadInputs( *entry, true, result ) );
    EXPECT_STREQ( result.roughnessMap, "r.dds" );
    EXPECT_FLOAT_EQ( result.factor, .72f );
    EXPECT_FLOAT_EQ( result.metallic, 0.f );
    EXPECT_FALSE( ReadInputs( *entry, false, result ) );
    entry->SetString( "orm", "o.dds" );
    EXPECT_FALSE( ReadInputs( *entry, true, result ) );
    EXPECT_EQ( result.orm, nullptr );
}

TEST( PbrPack, RejectsBrokenOrAmbiguousChannels )
{
    Inputs result;
    KeyValues::AutoDelete entry( "floor" );
    EXPECT_FALSE( ReadInputs( *entry, true, result ) );
    entry->SetString( "albedo", "a.dds" );
    ASSERT_TRUE( ReadInputs( *entry, false, result ) );
    EXPECT_FLOAT_EQ( result.roughness, .5f );
    entry->SetFloat( "roughness", .7f );
    ASSERT_TRUE( ReadInputs( *entry, false, result ) );
    EXPECT_FLOAT_EQ( result.roughness, .7f );
    entry->SetFloat( "roughness", 2.f );
    EXPECT_FALSE( ReadInputs( *entry, true, result ) );
    entry->SetString( "roughness", "bad.vtf" );
    EXPECT_FALSE( ReadInputs( *entry, true, result ) );
    entry->SetString( "roughness", "r.dds" );
    entry->SetString( "normal", "../outside.dds" );
    EXPECT_FALSE( ReadInputs( *entry, true, result ) );
    entry->SetString( "normal", "n.dds" );
    entry->AddSubKey( new KeyValues( "ALBEDO", nullptr, "second.dds" ) );
    EXPECT_FALSE( ReadInputs( *entry, true, result ) );
}
}

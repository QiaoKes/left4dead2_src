#include <gtest/gtest.h>
#include <string>
#include "../../src/materialsystem/shaderapidx11/dx11_world_probes.h"
#include <vector>
#include "../../src/materialsystem/pbr_pack.h"

namespace
{
using namespace PbrPack;

TEST( WorldProbes, CachesMissesAndInvalidatesBorrowedTexturesOnMapChange )
{
    struct Map { mutable int queries = 0; } a, b;
    auto lookup = []( const void *owner, const float *point ) -> ITexture * {
        ++static_cast<const Map *>( owner )->queries;
        return point[0] > 0 ? reinterpret_cast<ITexture *>( const_cast<void *>( owner ) ) : nullptr;
    };
    DX11::WorldProbes probes;
    bool miss;
    float point[3] = { 1, 2, 3 };
    probes.SetWorld( &a, lookup );
    EXPECT_EQ( probes.Find( point, miss ), reinterpret_cast<ITexture *>( &a ) );
    EXPECT_TRUE( miss );
    probes.Find( point, miss );
    EXPECT_FALSE( miss );
    EXPECT_EQ( a.queries, 1 );
    probes.SetWorld( &b, lookup );
    probes.ClearWorld( &a );
    EXPECT_EQ( probes.Find( point, miss ), reinterpret_cast<ITexture *>( &b ) );
    point[0] = -1;
    EXPECT_EQ( probes.Find( point, miss ), nullptr );
    EXPECT_TRUE( miss );
    EXPECT_EQ( probes.Find( point, miss ), nullptr );
    EXPECT_FALSE( miss );
    EXPECT_EQ( b.queries, 2 );
    probes.ClearWorld( &b );
    EXPECT_FALSE( probes.Active() );
    EXPECT_EQ( probes.Find( point, miss ), nullptr );
    EXPECT_EQ( b.queries, 2 );
}

TEST( WorldProbes, CollidingFacesDoNotRepeatQueriesOrExhaustTheMapTrace )
{
    // All five points have the same low ten FNV-1a bits on Windows x64.
    const float points[][3] = { {33,2,3}, {454,2,3}, {969,2,3}, {1175,2,3}, {2206,2,3} };
    auto lookup = []( const void *owner, const float *point ) -> ITexture * {
        return point[0] == 33 ? reinterpret_cast<ITexture *>( const_cast<void *>( owner ) ) : nullptr;
    };
    DX11::WorldProbes probes;
    probes.SetWorld( points, lookup );
    bool miss = false;
    for ( int pass = 0; pass < 2; ++pass )
        for ( int i = 0; i < 4; ++i )
        {
            EXPECT_EQ( probes.Find( points[i], miss ), lookup( points, points[i] ) );
            EXPECT_EQ( miss, pass == 0 );
            EXPECT_EQ( probes.FirstReport( points[i] ), pass == 0 );
        }
    probes.Find( points[4], miss );
    EXPECT_TRUE( miss );
    EXPECT_EQ( probes.Find( points[0], miss ), lookup( points, points[0] ) );
    EXPECT_TRUE( miss );
    EXPECT_FALSE( probes.FirstReport( points[0] ) );
    for ( int i = 0; i < 93; ++i )
    {
        const float point[3] = { float( i ), 0, 0 };
        EXPECT_EQ( probes.FirstReport( point ), i < 92 );
    }
    // CModelLoader reuses one worldbrushdata_t across maps.
    probes.SetWorld( points, lookup );
    EXPECT_TRUE( probes.FirstReport( points[0] ) );
    probes.Find( points[0], miss );
    EXPECT_TRUE( miss );
}

TEST( WorldProbes, SplitsFacesOnAnchorOrEdgeChange )
{
    const unsigned short indices[] = { 6,7,8, 6,8,9, 6,9,10, 6,12,13, 15,13,14 };
    EXPECT_EQ( DX11::FanEnd( indices, 0, 15 ), 9u );
    EXPECT_EQ( DX11::FanEnd( indices, 9, 15 ), 12u );
    EXPECT_EQ( DX11::FanEnd( indices, 12, 15 ), 15u );
}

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

TEST( PbrPack, MapSsBumpPinsBothReflectionSources )
{
    KeyValues::AutoDelete vmt( "LightmappedGeneric" );
    vmt->SetString( "$basetexture", "stock/tile" );
    vmt->SetString( "$envmap", "maps/hall/c0_0_0" );
    auto textureAt = []( int ) { return "$envmap"; };
    std::vector<std::string> seen;
    auto record = [&]( const char *value ) { seen.emplace_back( value ); return true; };
    ASSERT_TRUE( VisitTextureSources( *vmt, 1, textureAt, record ) );
    EXPECT_EQ( seen.size(), 2u );
    seen.clear();
    vmt->SetInt( "$ssbump", 1 );
    ASSERT_TRUE( VisitTextureSources( *vmt, 1, textureAt, record ) );
    EXPECT_EQ( seen, ( std::vector<std::string>{ "stock/tile", "maps/hall/c0_0_0", "maps/hall/c0_0_0.hdr" } ) );
    EXPECT_FALSE( VisitTextureSources( *vmt, 1, textureAt, []( const char *s ) { return !strstr( s, ".hdr" ); } ) );
}

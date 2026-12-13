#include <gtest/gtest.h>
#include "../../src/materialsystem/pbr_pack.h"

namespace
{
TEST( PbrPack, AcceptsOnlyReflectionCoefficientsInSelectedModelHdrBlock )
{
    KeyValues::AutoDelete root( "VertexLitGeneric" );
    auto *hdr = root->FindKey( "vertexlitgeneric_HDR_dx9", true );
    hdr->SetString( "$envmaptint", "[.19 .32 .22]" );
    hdr->SetFloat( "$envmapsaturation", .9f );
    hdr->ChainKeyValue( &*root );
    EXPECT_TRUE( PbrPack::SameTextureSources( *root, *hdr ) );
    EXPECT_TRUE( PbrPack::SameTextureSources( *root, *root ) );
    for ( auto *key : { "$basetexture", "$envmapmask", "$pbrversion", "Proxies", "$unknown" } )
    {
        hdr->SetString( key, "override" );
        EXPECT_FALSE( PbrPack::SameTextureSources( *root, *hdr ) ) << key;
        auto *field = hdr->FindKey( key );
        hdr->RemoveSubKey( field );
        field->deleteThis();
    }
    KeyValues::AutoDelete other( "VertexLitGeneric_HDR_dx9" );
    EXPECT_FALSE( PbrPack::SameTextureSources( *root, *other ) );
}

TEST( PbrPack, OriginalAlbedoRequiresExclusiveExplicitSelectionAndEnhancement )
{
    KeyValues::AutoDelete entry( "carpet" );
    PbrPack::Inputs result;
    entry->SetInt( "original_albedo", 1 );
    entry->SetString( "source_digest", "crc32:c8041e2b" );
    EXPECT_FALSE( PbrPack::ReadInputs( *entry, true, result ) );
    entry->SetFloat( "roughness", .37f );
    ASSERT_TRUE( PbrPack::ReadInputs( *entry, false, result ) );
    EXPECT_TRUE( result.originalAlbedo );
    EXPECT_EQ( result.albedo, nullptr );
    entry->SetInt( "original_albedo", 0 );
    EXPECT_FALSE( PbrPack::ReadInputs( *entry, false, result ) );
    entry->SetString( "original_albedo", "1" );
    EXPECT_FALSE( PbrPack::ReadInputs( *entry, false, result ) );
    entry->SetInt( "original_albedo", 1 );
    entry->SetString( "albedo", "a.dds" );
    EXPECT_FALSE( PbrPack::ReadInputs( *entry, true, result ) );
    EXPECT_TRUE( result.originalAlbedo );
}

TEST( PbrPack, RejectsMalformedSourceDigestWithoutChangingOutput )
{
    KeyValues::AutoDelete entry( "floor" );
    entry->SetString( "albedo", "floor/albedo.dds" );
    PbrPack::Inputs result;
    result.roughness = .23f;

    for ( const char *digest : { "crc32:0123456", "crc32:0123456z", "crc32:01234567x", "sha256:0123456789abcdef",
                                 "CRC32:01234567" } )
    {
        entry->SetString( "source_digest", digest );
        EXPECT_FALSE( PbrPack::ReadInputs( *entry, false, result ) ) << digest;
        EXPECT_FLOAT_EQ( result.roughness, .23f );
    }

    entry->SetString( "source_digest", "crc32:01234567" );
    ASSERT_TRUE( PbrPack::ReadInputs( *entry, false, result ) );
    EXPECT_STREQ( result.albedo, "floor/albedo.dds" );
}
}

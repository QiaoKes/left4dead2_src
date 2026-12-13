#include <gtest/gtest.h>
#include "../../src/materialsystem/pbr_pack.h"

namespace
{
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

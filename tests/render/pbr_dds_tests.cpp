#include <gtest/gtest.h>
#include <vector>
#include "../../src/materialsystem/pbr_dds.h"

namespace
{
using namespace PbrDds;
using Bytes = std::vector<unsigned char>;

void Put( Bytes &data, unsigned offset, unsigned value )
{
    for ( unsigned i = 0; i < 4; ++i ) data[offset+i] = static_cast<unsigned char>( value >> ( i*8 ) );
}

Bytes Fixture( unsigned format )
{
    const bool legacy = format > 255;
    const unsigned start = legacy ? 128 : 148;
    const unsigned block = format == 80 || format == 0x31495441 ? 8 : 16;
    Bytes data( start + 5 * block );
    Put( data, 0, 0x20534444 );
    Put( data, 4, 124 );
    Put( data, 8, 0xa1007 );
    Put( data, 12, 4 );
    Put( data, 16, 8 );
    Put( data, 20, block*2 );
    Put( data, 28, 4 );
    Put( data, 76, 32 );
    Put( data, 80, 4 );
    Put( data, 84, legacy ? format : 0x30315844 );
    Put( data, 108, 0x401008 );
    if ( !legacy )
    {
        Put( data, 128, format );
        Put( data, 132, 3 );
        Put( data, 140, 1 );
    }
    for ( unsigned i = start; i < data.size(); ++i ) data[i] = static_cast<unsigned char>( ( i-start )/block );
    return data;
}

TEST( PbrDds, PreservesBlocksAndMipTail )
{
    for ( unsigned f : { 80u, 83u, 98u, 99u, 0x31495441u, 0x32495441u } )
    {
        const auto data = Fixture( f );
        const auto channel = f == 80 || f == 0x31495441 ? Channel::Roughness :
                             f == 83 || f == 0x32495441 ? Channel::Normal : Channel::Albedo;
        Layout result{};
        ASSERT_TRUE( Parse( data.data(), unsigned( data.size() ), channel, result ) );
        EXPECT_EQ( result.count, 4u );
        EXPECT_EQ( result.levels[0].pitch, channel == Channel::Roughness ? 16u : 32u );
        EXPECT_EQ( result.levels[3].width, 1u );
        EXPECT_EQ( result.levels[3].height, 1u );
        for ( unsigned i = 1; i < result.count; ++i )
            EXPECT_EQ( data[result.levels[i].offset], i + 1 );
        for ( unsigned size = 0; size < data.size(); ++size )
            EXPECT_FALSE( Parse( data.data(), size, channel, result ) );
    }
}

TEST( PbrDds, RejectsUnsupportedSemanticsAndMalformedHeaders )
{
    Layout result{};
    auto data = Fixture( 98 );
    ASSERT_TRUE( Parse( data.data(), unsigned( data.size() ), Channel::Orm, result ) );
    EXPECT_FALSE( Parse( data.data(), unsigned( data.size() ), Channel::Normal, result ) );
    for ( const auto &field : std::vector<std::pair<unsigned,unsigned>>{
              {0,0}, {4,0}, {8,0}, {12,0}, {16,16388}, {16,7}, {20,8}, {24,2}, {28,5}, {28,0},
              {76,16}, {80,0}, {108,0}, {112,0x200}, {128,99}, {128,97}, {132,4}, {136,4}, {140,2} } )
    {
        auto bad = data;
        Put( bad, field.first, field.second );
        EXPECT_FALSE( Parse( bad.data(), unsigned( bad.size() ), Channel::Orm, result ) ) << field.first;
    }
    data.push_back( 0 );
    EXPECT_FALSE( Parse( data.data(), unsigned( data.size() ), Channel::Orm, result ) );
}
}

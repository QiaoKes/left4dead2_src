#pragma once

// A DDS is only opened for a validated material manifest entry, never by VTF lookup.
namespace PbrDds
{
enum class Channel { Albedo, Normal, Roughness, Orm, Detail };
struct Level
{
    unsigned width, height, offset, pitch, bytes;
};
struct Layout
{
    unsigned count;
    Level levels[15];
};

constexpr unsigned MaxFileBytes = 358 * 1024 * 1024; // Full 16384-square BC7 chain with header.

// DDS header fields are little endian. Read by byte so mapped data need not be aligned.
inline bool Parse( const unsigned char *data, unsigned size, Channel channel, Layout &out )
{
    if ( !data || size < 128 || size > MaxFileBytes ) return false;
    auto word = [data]( unsigned offset ) {
        auto *p = data + offset;
        return unsigned( p[0] ) | unsigned( p[1] ) << 8 | unsigned( p[2] ) << 16 | unsigned( p[3] ) << 24;
    };
    const unsigned flags = word( 8 );
    if ( word( 0 ) != 0x20534444 || word( 4 ) != 124 || ( flags & 0x1007 ) != 0x1007 ||
         word( 76 ) != 32 || !( word( 80 ) & 4 ) || !( word( 108 ) & 0x1000 ) ||
         ( flags & 0x800000 ) || word( 24 ) > 1 || ( word( 112 ) & 0x20fe00 ) )
        return false; // Only a single 2D surface, no cube faces or volumes.

    unsigned width = word( 16 ), height = word( 12 );
    if ( !width || !height || width > 16384 || height > 16384 || ( width | height ) % 4 )
        return false; // D3D11 BC alignment applies to the top level only.
    const unsigned fourCC = word( 84 );
    unsigned offset = 128, format;
    if ( fourCC == 0x30315844 ) // DX10
    {
        if ( size < 148 || word( 132 ) != 3 || ( word( 136 ) & 4 ) || word( 140 ) != 1 )
            return false;
        format = word( 128 );
        offset = 148;
    }
    else if ( fourCC == 0x31495441 || fourCC == 0x55344342 ) format = 80; // ATI1, BC4U
    else if ( fourCC == 0x32495441 || fourCC == 0x55354342 ) format = 83; // ATI2, BC5U
    else return false;

    switch ( channel )
    {
    case Channel::Albedo: if ( format != 98 && format != 99 ) return false; break; // BC7, sample as sRGB
    case Channel::Detail:
    case Channel::Orm: if ( format != 98 ) return false; break;
    case Channel::Normal: if ( format != 83 ) return false; break;
    case Channel::Roughness: if ( format != 80 ) return false; break;
    default: return false;
    }
    Layout result{};
    result.count = ( flags & 0x20000 ) ? word( 28 ) : 1;
    if ( !result.count || result.count > 15 || ( !( flags & 0x20000 ) && word( 28 ) > 1 ) )
        return false;
    for ( unsigned i = 0; i < result.count; ++i )
    {
        const unsigned pitch = ( ( width + 3 ) / 4 ) * ( format == 80 ? 8 : 16 );
        const unsigned bytes = pitch * ( ( height + 3 ) / 4 );
        if ( bytes > size - offset || ( i == 0 && ( flags & 0x80000 ) && word( 20 ) != bytes ) )
            return false;
        result.levels[i] = { width, height, offset, pitch, bytes };
        offset += bytes;
        if ( width == 1 && height == 1 && i + 1 != result.count ) return false;
        if ( width > 1 ) width >>= 1;
        if ( height > 1 ) height >>= 1;
    }
    if ( offset != size ) return false;
    out = result;
    return true;
}
}

class ITextureInternal;
// The caller validates the pack root. The returned reference belongs to TextureManager.
ITextureInternal *FindOrLoadPbrDds( const char *absolutePath, PbrDds::Channel channel );

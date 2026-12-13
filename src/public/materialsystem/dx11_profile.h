#pragma once
#include "materialsystem/dx11_quality.h"
#include <stdio.h>
#include <string.h>

namespace DX11Quality
{
// Exactly one versioned record. Never execute a cfg or accept arbitrary launch arguments.
inline bool Decode( const char *data, size_t length, Settings &out )
{
    if ( length != 10 || memcmp( data, "v1 ", 3 ) || data[9] != '\n' ||
         data[3] < '0' || data[3] > '3' ) return false;
    for ( int i = 4; i <= 8; ++i )
        if ( data[i] != '0' && data[i] != '1' ) return false;
    const auto s = Resolve( data[3]-'0', data[4]-'0', data[5]-'0', data[6]-'0', data[7]-'0', data[8]-'0' );
    if ( s.ibl != (data[5]=='1') || s.ssr != (data[8]=='1') ) return false;
    out = s;
    return true;
}

inline bool ProfilePath( char (&path)[1024], const char *game )
{
    if ( !game || !*game ) return false;
    const int n = snprintf( path, sizeof(path), "%s/cfg/dx11_quality.txt", game );
    return n > 0 && n < sizeof(path);
}

inline bool LoadProfile( const char *game, Settings &out )
{
    char path[1024], data[11];
    if ( !ProfilePath( path, game ) ) return false;
    FILE *f = fopen( path, "rb" );
    if ( !f ) return false;
    const size_t n = fread( data, 1, sizeof(data), f );
    const bool valid = !ferror(f) && Decode( data, n, out );
    fclose(f);
    return valid;
}

#ifdef _WIN64
inline bool SaveProfile( const char *game, const Settings &s )
{
    char path[1024], temp[1056], data[11];
    if ( !ProfilePath( path, game ) ) return false;
    snprintf( temp, sizeof(temp), "%s.%lu.tmp", path, GetCurrentProcessId() );
    if ( snprintf( data, sizeof(data), "v1 %d%d%d%d%d%d\n", s.preset, s.pbr, s.ibl, s.gtao, s.ssgi, s.ssr ) != 10 ) return false;
    Settings checked;
    if ( !Decode( data, 10, checked ) ) return false;
    FILE *f = fopen( temp, "wb" );
    if ( !f ) return false;
    const bool written = fwrite( data, 1, 10, f ) == 10;
    if ( !fclose(f) && written && MoveFileExA( temp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH ) ) return true;
    remove( temp );
    return false;
}
#endif

// An explicit preset replaces the whole saved profile. Individual flags override only their own field.
template<class Args> inline void ApplyProfile( Args &args, const Settings &s )
{
    if ( args.FindParm( "-dx11quality" ) ) return;
    const char *names[] = { "-dx11quality", "-dx11pbr", "-dx11ibl", "-dx11gtao", "-dx11ssgi", "-dx11ssr" };
    const int values[] = { s.preset, s.pbr, s.ibl, s.gtao, s.ssgi, s.ssr };
    for ( int i = 0; i < 6; ++i )
    {
        char value[] = { char('0' + values[i]), 0 };
        if ( !args.FindParm( names[i] ) ) args.AppendParm( names[i], value );
    }
}
}

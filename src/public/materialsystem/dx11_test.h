#pragma once
#include "materialsystem/dx11_quality.h"

// One ordered material marker transports the complete request across DLLs.
// No mutable state is shared between client and render threads.
namespace DX11Test
{
struct State
{
    bool gtao = true, ssgi = true, ssr = true, ibl = true, shadow = true;
    unsigned view = 0;

    constexpr bool Reflections() const { return ssr && ibl; }
    constexpr unsigned Pack() const
    {
        return gtao | ( ssgi << 1 ) | ( ssr << 2 ) | ( ibl << 3 ) | ( shadow << 4 ) | ( view << 5 );
    }
    static constexpr State Unpack( unsigned bits )
    {
        return { !!( bits & 1 ), !!( bits & 2 ), !!( bits & 4 ), !!( bits & 8 ), !!( bits & 16 ), bits >> 5 };
    }
};

constexpr int Parse( const char *value, int limit )
{
    if ( !value || *value < '0' || *value > '9' ) return -1;
    int n = *value - '0';
    if ( value[1] )
    {
        if ( n != 1 || value[1] < '0' || value[1] > '9' || value[2] ) return -1;
        n = 10 + value[1] - '0';
    }
    return n <= limit ? n : -1;
}

constexpr bool Supported( const DX11Quality::Settings &q )
{
    return q.preset == 3 && q.gtao && q.ssgi && q.ssr && q.ibl && !q.smaa;
}
inline bool Enabled()
{
    static const bool enabled = CommandLine()->FindParm( "-dx11test" ) &&
        CommandLine()->FindParm( "-localbaseline" ) && CommandLine()->FindParm( "-insecure" ) &&
        !CommandLine()->FindParm( "-dx11legacyshadowfilter" ) && !DX11Quality::SceneDebug() &&
        Supported( DX11Quality::Current() );
    return enabled;
}
}

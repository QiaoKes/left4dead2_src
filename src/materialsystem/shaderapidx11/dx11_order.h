#pragma once

#include "dx11_backend.h"
#include "tier0/dbg.h"
#include "tier0/icommandline.h"
#include <cstring>

namespace DX11
{
// Only accessed on the immediate render thread. Client markers travel through
// the material queue with the draws, including when mat_queue_mode is enabled.
struct OrderTrace
{
    unsigned frame = 0, sequence = 0, seen = 0;
    bool active = false;
    char view[24] = "outside";
};
inline OrderTrace orderTrace;

inline void OrderEvent( const char *stage, unsigned oncePerView = 0 )
{
    if ( !orderTrace.active || ( orderTrace.seen & oncePerView ) ) return;
    orderTrace.seen |= oncePerView;
    Msg( "DX11_ORDER frame=%u seq=%u mainRT=%d view=%s stage=%s\n",
         orderTrace.frame, ++orderTrace.sequence, IsMainTarget(), orderTrace.view, stage );
    if ( !std::strcmp( stage, "present" ) ) orderTrace.active = false;
}

inline void OrderMarker( unsigned frame, const char *name )
{
    static const bool enabled = CommandLine()->FindParm( "-dx11order" ) != 0;
    constexpr char prefix[] = "DX11_ORDER:";
    if ( !enabled || !name || std::strncmp( name, prefix, sizeof( prefix ) - 1 ) ) return;
    const char *stage = name + sizeof( prefix ) - 1;
    if ( !std::strcmp( stage, "frame" ) )
        orderTrace = { frame, 0, 0, true };
    if ( orderTrace.frame != frame ) return;
    const bool endView = !std::strcmp( stage, "view.end" );
    if ( !endView && !std::strncmp( stage, "view.", 5 ) )
    {
        orderTrace.seen = 0;
        // MaterialSystem can own the marker string only for this queued call.
        const size_t length = std::strlen( stage + 5 );
        if ( length >= sizeof( orderTrace.view ) ) return;
        std::memcpy( orderTrace.view, stage + 5, length + 1 );
    }
    OrderEvent( stage );
    if ( endView ) std::memcpy( orderTrace.view, "outside", sizeof( "outside" ) );
}
}

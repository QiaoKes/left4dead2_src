#pragma once

// A single shared Tracy client keeps zones from all four modules on one clock.
#if defined( L4D2_CLIENT_TRACE )
#include <tracy/TracyC.h>
namespace ClientTrace
{
struct EndZone
{
    TracyCZoneCtx ctx;
    ~EndZone() { TracyCZoneEnd( ctx ); }
};
}
#define CLIENT_TRACE_ZONE( label ) \
    TracyCZoneN( TracyConcat( clientZone, __LINE__ ), label, 1 ) \
    ClientTrace::EndZone TracyConcat( endClientZone, __LINE__ ){ TracyConcat( clientZone, __LINE__ ) }
#define CLIENT_TRACE_FRAME() TracyCFrameMark
#define CLIENT_TRACE_MESSAGE( label ) TracyCMessageL( label )
#else
#define CLIENT_TRACE_ZONE( label ) ((void)0)
#define CLIENT_TRACE_FRAME() ((void)0)
#define CLIENT_TRACE_MESSAGE( label ) ((void)0)
#endif

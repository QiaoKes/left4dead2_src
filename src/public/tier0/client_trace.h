#pragma once

// A single shared Tracy client keeps zones from all modules on one clock.
#if defined( L4D2_CLIENT_TRACE )
#include "tier0/perf_trace.h"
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
    TracyCZoneN( TracyConcat( clientZone, __LINE__ ), label, PerfTrace::Enabled() ) \
    ClientTrace::EndZone TracyConcat( endClientZone, __LINE__ ){ TracyConcat( clientZone, __LINE__ ) }
#define CLIENT_TRACE_FRAME() do { if (PerfTrace::Enabled()) { TracyCFrameMark; } } while (0)
#define CLIENT_TRACE_MESSAGE( label ) do { if (PerfTrace::Enabled()) { TracyCMessageL( label ); } } while (0)
#define CLIENT_TRACE_PLOT( label, value ) do { if (PerfTrace::Enabled()) { TracyCPlotI( label, value ); } } while (0)
#else
#define CLIENT_TRACE_ZONE( label ) ((void)0)
#define CLIENT_TRACE_FRAME() ((void)0)
#define CLIENT_TRACE_MESSAGE( label ) ((void)0)
#define CLIENT_TRACE_PLOT( label, value ) ((void)0)
#endif

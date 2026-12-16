#define REPLAY_TRACE_EXPORT
#include "tier0/replay_trace.h"
#include <windows.h>
#include <cstring>

namespace ReplayTrace
{
// All participating DLLs share this worker-local cursor. Nested calls charge
// only the innermost scope, including commands which issue multiple draws.
static thread_local Sample *current;
static thread_local Stage active;
static thread_local long long last;

void Begin( Sample &data, long long start )
{
    data = {};
    current = &data;
    active = Queue;
    last = start;
}

void End( long long stop )
{
    current->ticks[active] += stop - last;
    current = nullptr;
}

Stage Switch( Stage next )
{
    if ( !current ) return Queue;
    LARGE_INTEGER now;
    QueryPerformanceCounter( &now );
    current->ticks[active] += now.QuadPart - last;
    last = now.QuadPart;
    const auto old = active;
    active = next;
    return old;
}

Stage Command( const char *name )
{
    if ( !current ) return Queue;
    ++current->commands;
    if ( !name ) return Switch( External );
    if ( strstr( name, "Instances" ) ) return Switch( Instances );
    if ( strstr( name, "Copy" ) || strstr( name, "Blit" ) ) return Switch( Copy );
    if ( strstr( name, "Target" ) || strstr( name, "Clear" ) || strstr( name, "Viewport" ) )
        return Switch( Targets );
    if ( strstr( name, "Draw" ) || strstr( name, "Mesh" ) || strstr( name, "Unlock" ) )
        return Switch( Dynamic );
    return Switch( State );
}
}

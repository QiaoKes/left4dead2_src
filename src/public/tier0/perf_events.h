#pragma once

#include "tier0/platform.h"

// Owned by the launcher. All clients in this process submit to one tier0
// stream; producers never perform file I/O or wait for the disk writer.
namespace PerfTrace
{
PLATFORM_OVERLOAD bool Start();
PLATFORM_OVERLOAD void Stop();
PLATFORM_OVERLOAD bool Active();
PLATFORM_OVERLOAD void Emit( const char *format, ... );
}

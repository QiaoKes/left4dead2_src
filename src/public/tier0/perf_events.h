#pragma once

#include "tier0/platform.h"

// Owned by the launcher. All clients in this process submit to one tier0
// stream; producers never perform file I/O or wait for the disk writer.
namespace PerfTrace
{
PLATFORM_OVERLOAD bool Start();
PLATFORM_OVERLOAD bool StartPlay( bool detailed );
PLATFORM_OVERLOAD bool Detailed();

// Client view and server simulation own disjoint fields. Read the snapshot
// on the host thread only after Host_FinishAsyncServer has joined the worker.
struct PlayContext
{
    int viewFrame = -1, flashlight = -1;
    float x = 0, y = 0, z = 0, pitch = 0, yaw = 0;
    int infected = -1, attackers = -1, sampleTick = -1;
};
PLATFORM_OVERLOAD PlayContext &Context();
PLATFORM_OVERLOAD void Stop();
PLATFORM_OVERLOAD bool Active();
PLATFORM_OVERLOAD void Emit( const char *format, ... );
}

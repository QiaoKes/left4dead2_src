#pragma once

#include "tier0/icommandline.h"

// Only diagnostic runs staged by measure-perf may collect detailed events.
// Sample the immutable launch options once per module, never per draw.
namespace PerfTrace
{
template <typename Options>
inline bool Requested( const Options &cmd )
{
    return cmd.FindParm( "-perftrace" ) && cmd.FindParm( "-perfmonitor" ) &&
           cmd.FindParm( "-localbaseline" ) && cmd.FindParm( "-insecure" ) &&
           cmd.FindParm( "-testscript" );
}

inline bool Enabled()
{
    static const bool enabled = Requested( *CommandLine() );
    return enabled;
}
}

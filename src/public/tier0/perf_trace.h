#pragma once

#include "tier0/icommandline.h"

#include "tier0/perf_events.h"

// Cache immutable launch options per module, but honor a live stop request.
// Diagnostics never grant permission to run simulation experiments.
namespace PerfTrace
{
template <typename Options>
inline bool PlayRequested( const Options &cmd )
{
    return cmd.FindParm( "-perfplay" ) && cmd.FindParm( "-perfmonitor" ) &&
           cmd.FindParm( "-localbaseline" );
}

template <typename Options>
inline bool Requested( const Options &cmd )
{
    return cmd.FindParm( "-perftrace" ) && cmd.FindParm( "-perfmonitor" ) &&
           cmd.FindParm( "-localbaseline" ) &&
           ( cmd.FindParm( "-testscript" ) || cmd.FindParm( "-perfplay" ) );
}

inline bool PlayEnabled()
{
    static const bool play = PlayRequested( *CommandLine() );
    return play && Active();
}

inline bool TimingEnabled()
{
    static const bool timing = PlayRequested( *CommandLine() ) || Requested( *CommandLine() );
    return timing && Active();
}

inline bool Enabled()
{
    static const bool enabled = Requested( *CommandLine() );
    return enabled && Active();
}
}

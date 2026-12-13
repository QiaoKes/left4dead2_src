#pragma once
#include "tier0/icommandline.h"

// Explicitly opt in on an isolated local listen server. No gameplay state is changed.
inline bool C1CampaignAuditRequested()
{
    return CommandLine()->FindParm( "-c1audit" ) && CommandLine()->FindParm( "-localbaseline" ) &&
           CommandLine()->FindParm( "-insecure" ) && !CommandLine()->FindParm( "-dedicated" );
}

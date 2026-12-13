#include "server_pch.h"
#include "precache_diagnostics.h"
#include "tier0/memdbgon.h"

PrecacheDiagnostics g_ServerPrecacheDiagnostics;

void PrecacheDiagnostics::Record( PrecacheUsage &usage, const char *side, const char *map,
                                  INetworkStringTable *table, const char *resource, const char *failure )
{
    static const bool enabled = CommandLine()->FindParm( "-precachetrace" ) != 0;
    if ( !enabled )
        return;

    const int count = table->GetNumStrings();
    const int limit = table->GetMaxStrings();
    const bool nearLimit = usage.Observe( count, limit );
    const bool first = failure && usage.FirstFailure();
    if ( nearLimit || first )
    {
        char path[MAX_PATH] = {};
        const bool lookup = first && g_pFileSystem && PrecacheTrace::LookupPath( resource, &usage == &sounds, path, sizeof( path ) );
        const char *source = first ? "unknown" : "not_queried";
        const char *status = "not_queried";
        char *resolved = nullptr;
        if ( lookup )
        {
            FileHandle_t file = g_pFileSystem->OpenEx( path, "rb", 0, "GAME", &resolved );
            status = file ? "opened" : "open_failed";
            if ( file )
            {
                if ( resolved )
                {
                    V_FixSlashes( resolved, '/' );
                    source = PrecacheTrace::ResolvedSource( resolved, path );
                }
                g_pFileSystem->Close( file );
            }
        }
        ConMsg( "PrecacheTrace side=%s map=%s table=%s used=%d/%d near_limit=%d first_error=%s resource=%s lookup_source=%s lookup_path=\"%s\" lookup_status=%s lookup_resolved=\"%s\"\n",
                side, map, table->GetTableName(), count, limit, nearLimit, first ? failure : "none",
                resource ? resource : "", source, path, status, resolved ? resolved : "" );
        free( resolved );
    }
}

void PrecacheDiagnostics::Finish( const char *side, const char *map )
{
    if ( models.capacity || sounds.capacity )
    {
        ConMsg( "PrecacheTrace side=%s map=%s peak_models=%d/%d peak_sounds=%d/%d\n",
                side, map, models.peak, models.capacity, sounds.peak, sounds.capacity );
    }
    *this = {};
}

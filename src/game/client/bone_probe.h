// Included by c_baseanimating.cpp. Capture only the isolated local benchmark.
// Keep all file IO and model-name formatting outside the capture window.
#pragma once
#include "bone_probe_source.h"

namespace BoneProbe
{
struct Row
{
    long long qpc;
    const char *source;
    int frame, entity, model;
    unsigned mask, readable;
    unsigned total, blend, ik, matrix;
    const char *result;
    const char *reset;
};
constexpr unsigned Capacity = 2 * 1024 * 1024;
static Row *rows;
static std::atomic<bool> enabled{ false };
static std::atomic<unsigned> nextRow{}, writers{};

static long long Now()
{
    LARGE_INTEGER stamp;
    QueryPerformanceCounter( &stamp );
    return stamp.QuadPart;
}

struct Request
{
    Row *r = nullptr;
    Request( C_BaseAnimating *entity, int mask )
    {
        if ( !enabled.load( std::memory_order_relaxed ) ) return;
        ++writers;
        if ( enabled.load() )
        {
            unsigned i = nextRow++;
            if ( i < Capacity )
            {
                r = &rows[i];
                r->qpc = Now();
                r->frame = gpGlobals->framecount;
                r->entity = entity->GetRefEHandle().ToInt();
                r->model = entity->GetModelIndex();
                r->source = BoneProbeSource::Current();
                r->mask = unsigned( mask );
                r->result = "no_sequence";
                r->reset = "none";
                return;
            }
        }
        --writers;
    }
    ~Request()
    {
        if ( !r ) return;
        r->total = unsigned( Now() - r->qpc );
        --writers;
    }
};

static void Flush()
{
    if ( !enabled.exchange( false ) ) return;
    while ( writers.load() ) Sleep( 1 );
    BoneProbeSource::Enable( false );
    const unsigned count = nextRow.load();
    FILE *out = nullptr;
    char path[80];
    V_snprintf( path, sizeof(path), "perf_bones_%lu.csv", GetCurrentProcessId() );
    if ( count > Capacity || fopen_s( &out, path, "wx" ) || !out )
    {
        Warning( "PERF_BONES output unavailable, requested %u records\n", count );
    }
    else
    {
        setvbuf( out, nullptr, _IOFBF, 65536 );
        fprintf( out, "qpc,frame,entity,model,source,mask,readable,result,reset,total,blend,ik,matrix\n" );
        // Resolve model IDs once after collection. No extra lookups in SetupBones.
        std::unordered_set<int> models;
        for ( unsigned i = 0; i < count; ++i )
        {
            const auto &v = rows[i];
            models.insert( v.model );
            fprintf( out, "%lld,%d,%d,%d,%s,%u,%u,%s,%s,%u,%u,%u,%u\n", v.qpc, v.frame,
                     v.entity, v.model, v.source, v.mask, v.readable, v.result, v.reset,
                     v.total, v.blend, v.ik, v.matrix );
        }
        for ( int id : models )
        {
            const model_t *model = id > 0 ? modelinfo->GetModel( id ) : nullptr;
            const char *name = model ? modelinfo->GetModelName( model ) : nullptr;
            fprintf( out, "model,%d,\"", id );
            for ( const char *c = name; c && *c; ++c )
            {
                if ( *c == '"' ) fputc( '"', out );
                fputc( *c, out );
            }
            fprintf( out, "\"\n" );
        }
        fprintf( out, "end,%u\n", count );
        if ( fclose( out ) ) Warning( "PERF_BONES flush failed\n" );
    }
    VirtualFree( rows, 0, MEM_RELEASE );
    rows = nullptr;
}
}

CON_COMMAND_F( perf_bones_phase, "Isolated bone benchmark", FCVAR_RELEASE | FCVAR_DONTRECORD )
{
    auto *cmd = CommandLine();
    if ( !cmd->FindParm( "-perfbones" ) || !cmd->FindParm( "-localbaseline" ) ||
         !cmd->FindParm( "-perfdetail" ) || !cmd->FindParm( "-insecure" ) ||
         !cmd->FindParm( "-testscript" ) || !ThreadInMainThread() || args.ArgC() != 2 ) return;
    if ( !V_strcmp( args[1], "0" ) ) BoneProbe::Flush();
    if ( !V_strcmp( args[1], "1" ) && !BoneProbe::enabled.load() )
    {
        BoneProbe::rows = static_cast<BoneProbe::Row *>( VirtualAlloc( nullptr,
            BoneProbe::Capacity * sizeof( BoneProbe::Row ), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE ) );
        if ( !BoneProbe::rows ) { Warning( "PERF_BONES allocation failed\n" ); return; }
        BoneProbe::nextRow = 0;
        BoneProbeSource::Enable( true );
        BoneProbe::enabled = true;
    }
}

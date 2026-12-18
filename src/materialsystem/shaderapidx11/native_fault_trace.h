#pragma once
#include "native_api_trace.h"
#include "native_resource_trace.h"
#include <cstdio>

namespace DX11::FaultTrace
{
// Only copy values at submission time. A failure dump never queries resource
// objects or waits for an event from the failed device.
struct Draw
{
    unsigned frame, stage, first, count;
    int hostFrame, pass, vs, ps, vsStatic, psStatic, target, bones, vertexBase, vertices;
    uint64_t texture;
    char material[128], vertex[64], pixel[64], base[128];
};
template<size_t N>
struct History
{
    Draw entries[N]{};
    uint64_t count{};
    void Push( const Draw &draw ) { entries[count++ % N] = draw; }
    template<typename F> void Visit( F visit ) const
    {
        for ( auto i = count > N ? count - N : 0; i < count; ++i ) visit( entries[i % N] );
    }
};
inline History<512> history;
inline SRWLOCK lock = SRWLOCK_INIT;
inline std::atomic<bool> written{false};

template<size_t N> inline void Copy( char (&out)[N], const char *name )
{
    if ( !name ) name = "-";
    size_t i = 0;
    for ( ; i + 1 < N && name[i]; ++i )
        out[i] = static_cast<unsigned char>( name[i] ) <= 32 || name[i] == '=' ? '_' : name[i];
    out[i] = 0;
}

inline void Record( const Draw &draw )
{
    AcquireSRWLockExclusive( &lock );
    history.Push( draw );
    ReleaseSRWLockExclusive( &lock );
}

template<size_t N>
inline void Write( FILE *out, unsigned frame, HRESULT reason, const ResourceTrace::Snapshot &s, const History<N> &draws )
{
    fprintf( out, "PERF_FAULT frame=%u reason=%lu textures=%u buffers=%u texture_bytes=%llu buffer_bytes=%llu vram_bytes=%lld budget_bytes=%lld\n",
             frame, ULONG( reason ), s.textures, s.buffers, s.textureBytes, s.bufferBytes, s.usage, s.budget );
    draws.Visit( [&]( const Draw &d ) {
        fprintf( out, "PERF_RECENT frame=%u host_frame=%d stage=%u pass=%d material=%s vs=%s vs_combo=%d ps=%s ps_combo=%d rt=%d texture=%llu base=%s first=%u count=%u vs_static=%d ps_static=%d bones=%d vertex_base=%d vertices=%d\n",
                 d.frame, d.hostFrame, d.stage, d.pass, d.material, d.vertex, d.vs, d.pixel, d.ps, d.target, d.texture, d.base, d.first, d.count,
                 d.vsStatic, d.psStatic, d.bones, d.vertexBase, d.vertices );
    } );
}

inline void Dump( HRESULT reason )
{
    if ( !ResourceTrace::Enabled() || written.exchange( true ) ) return;
    const auto frame = ResourceTrace::frame.load();
    char file[80];
    sprintf_s( file, "perf_fault_%lu.log", GetCurrentProcessId() );
    FILE *out = nullptr;
    fopen_s( &out, file, "wb" );
    PerfTrace::Emit( "PERF_FAULT frame=%u reason=%lu saved=%u\n", frame, ULONG( reason ), unsigned( out != nullptr ) );
    if ( !out ) return;
    AcquireSRWLockShared( &ResourceTrace::lock );
    const auto s = ResourceTrace::totals;
    ReleaseSRWLockShared( &ResourceTrace::lock );
    AcquireSRWLockShared( &lock );
    Write( out, frame, reason, s, history );
    ReleaseSRWLockShared( &lock );
    fclose( out );
}
}

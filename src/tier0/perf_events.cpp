#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include "tier0/perf_events.h"

namespace PerfTrace
{
namespace
{
// Two banks. Producers append a complete record under a short critical
// section, and the consumer writes the detached bank without the lock.
struct Bank
{
    char data[1024 * 1024];
    unsigned size;
    unsigned records;
};
SRWLOCK lock = SRWLOCK_INIT;
Bank *banks;
unsigned current;
std::atomic<bool> active;
unsigned long long dropped;
HANDLE wake, writer;
FILE *output;

DWORD WINAPI Drain( void * )
{
    unsigned long long written = 0;
    for ( ;; )
    {
        WaitForSingleObject( wake, 20 );
        AcquireSRWLockExclusive( &lock );
        const bool last = !active.load( std::memory_order_relaxed );
        Bank &batch = banks[current];
        current ^= 1;
        ReleaseSRWLockExclusive( &lock );
        if ( batch.size )
        {
            if ( fwrite( batch.data, 1, batch.size, output ) == batch.size && fflush( output ) == 0 )
                written += batch.records;
            else
            {
                AcquireSRWLockExclusive( &lock );
                dropped += batch.records;
                ReleaseSRWLockExclusive( &lock );
            }
            batch.size = batch.records = 0;
        }
        if ( last ) break;
    }
    fprintf( output, "PERF_END_SESSION written=%llu dropped=%llu\n", written, dropped );
    return 0;
}

void Close()
{
    if ( writer ) CloseHandle( writer );
    if ( wake ) CloseHandle( wake );
    if ( output ) fclose( output );
    if ( banks ) VirtualFree( banks, 0, MEM_RELEASE );
    writer = wake = nullptr;
    output = nullptr;
    banks = nullptr;
}
}

bool Start()
{
    if ( writer ) return false;
    char path[96];
    snprintf( path, sizeof path, "perf_events_%lu.log", GetCurrentProcessId() );
    if ( fopen_s( &output, path, "wbx" ) || !output ) return false;
    LARGE_INTEGER frequency;
    QueryPerformanceFrequency( &frequency );
    fprintf( output, "PERF_SESSION pid=%lu frequency=%lld version=1\n", GetCurrentProcessId(), frequency.QuadPart );
    current = 0;
    dropped = 0;
    banks = static_cast<Bank *>( VirtualAlloc( nullptr, 2 * sizeof( Bank ), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE ) );
    wake = CreateEventW( nullptr, FALSE, FALSE, nullptr );
    if ( !banks || !wake ) { Close(); return false; }
    AcquireSRWLockExclusive( &lock );
    writer = CreateThread( nullptr, 0, Drain, nullptr, 0, nullptr );
    active.store( writer != nullptr, std::memory_order_release );
    ReleaseSRWLockExclusive( &lock );
    if ( !writer ) Close();
    return writer != nullptr;
}

void Stop()
{
    if ( !writer ) return;
    AcquireSRWLockExclusive( &lock );
    active.store( false, std::memory_order_release );
    ReleaseSRWLockExclusive( &lock );
    SetEvent( wake );
    WaitForSingleObject( writer, INFINITE );
    Close();
}

bool Active()
{
    return active.load( std::memory_order_acquire );
}

void Emit( const char *format, ... )
{
    if ( !Active() ) return;
    LARGE_INTEGER now;
    QueryPerformanceCounter( &now );
    char line[4096];
    va_list args;
    va_start( args, format );
    int len = vsnprintf( line, sizeof line, format, args );
    va_end( args );
    bool valid = len > 0 && len < int( sizeof line );
    if ( valid )
    {
        while ( len && (line[len - 1] == '\n' || line[len - 1] == '\r') ) --len;
        for ( int i = 0; i < len; ++i )
            if ( line[i] == '\n' || line[i] == '\r' || !line[i] ) line[i] = '_';
        const int tail = snprintf( line + len, sizeof line - len, " tid=%lu event_qpc=%lld\n",
                                   GetCurrentThreadId(), now.QuadPart );
        valid = tail > 0 && len + tail < int( sizeof line );
        len += tail;
    }
    AcquireSRWLockExclusive( &lock );
    if ( active.load( std::memory_order_relaxed ) )
    {
        Bank &batch = banks[current];
        if ( valid && unsigned( len ) <= sizeof batch.data - batch.size )
        {
            memcpy( batch.data + batch.size, line, len );
            batch.size += len;
            ++batch.records;
            if ( batch.size >= sizeof batch.data / 2 && batch.size - len < sizeof batch.data / 2 )
                SetEvent( wake );
        }
        else ++dropped;
    }
    ReleaseSRWLockExclusive( &lock );
}
}

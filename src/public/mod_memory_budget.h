#pragma once

namespace ModMemory
{
using Bytes = unsigned long long;
constexpr int MiB = 1024 * 1024;

// The cache LRU is independent of the engine hunk. Respect its 512 MiB
// convar ceiling and leave headroom for decompression and other applications.
constexpr int CacheTarget( int original, Bytes physical, Bytes commit )
{
    if ( original < 64 * MiB || original > 512 * MiB ) return original;
    const Bytes available = ( physical < commit ? physical : commit ) / MiB;
    if ( available < 1024 ) return 64 * MiB;
    if ( available < 2048 ) return original < 128 * MiB ? original : 128 * MiB;
    const int elastic = available >= 8192 ? 512 : int( available / 1024 ) * 64;
    return elastic * MiB > original ? elastic * MiB : original;
}

struct Pressure
{
    bool high = false;
    // Trim only once per pressure episode. Live texture content stays resident
    // from the application's perspective, including non-reloadable render targets.
    bool Enter( Bytes usage, Bytes budget )
    {
        if ( !budget ) return false;
        if ( usage <= budget - budget / 5 ) high = false;
        if ( high || usage < budget - budget / 10 ) return false;
        high = true;
        return true;
    }
};
}

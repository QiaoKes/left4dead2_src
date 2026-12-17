#pragma once

#include <cstdint>

namespace WorkshopDownload
{
// A stalled transfer may have lost its Steam callback while offline.
constexpr double StallSeconds = 90.0;
constexpr unsigned RetryDelay( unsigned retries )
{
	return retries < 3 ? ( 2u << ( 2u * retries ) ) : 0u;
}

// Query failure is not an unsubscribe. Only a complete subscription snapshot
// can authorize replacing an installed file or dropping an obsolete version.
enum class Action { Wait, Discard, Install };
constexpr Action Decide( bool complete, bool subscribed, bool hasDetails, uint64_t current, uint64_t staged )
{
	if ( !complete ) return Action::Wait;
	if ( !subscribed ) return Action::Discard;
	if ( !hasDetails ) return Action::Wait;
	return current && current == staged ? Action::Install : Action::Discard;
}

constexpr int ChunkSize = 4 * 1024 * 1024;

// Steam update times are UTC seconds. GetFileAttributesEx returns FILETIME
// in 100 ns intervals since 1601, with a different epoch from Steam.
constexpr bool CurrentFile( uint64_t size, uint64_t written, int32_t expected, uint32_t updated )
{
	return size > 0 && size <= INT32_MAX && ( expected <= 0 || size == uint64_t( expected ) ) &&
		( !updated || written / 10000000 >= uint64_t( updated ) + 11644473600ULL );
}

constexpr bool MatchingSizes( int32_t metadata, int32_t result, int32_t details )
{
	return details > 0 && details == result && ( metadata <= 0 || metadata == details );
}

constexpr int NextRead( int size, int offset )
{
	return offset < 0 || offset >= size ? 0 : ( size - offset < ChunkSize ? size - offset : ChunkSize );
}
}

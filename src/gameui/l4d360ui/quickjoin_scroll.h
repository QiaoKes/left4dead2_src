#pragma once

#include <cstdint>

namespace QuickJoinScroll
{
// Bound the number of live controls even if a config sets an extreme count.
// Two rows are required for the fading transition with only one friend.
constexpr int Capacity( int value )
{
	return value < 2 ? 2 : value > 64 ? 64 : value;
}

struct Position
{
	int wrap;
	int offset;
};

constexpr Position Calculate( uint32_t millis, int rate, int height, int capacity )
{
	// The VGUI clock is a signed 32-bit millisecond counter on Windows.
	const uint32_t pixels = millis / ( rate > 0 ? rate : 90 );
	const uint32_t row = height >= 2 ? height : 2;
	return { int( pixels / row ) % ( INT32_MAX - 64 ) + Capacity( capacity ), int( pixels % row ) };
}

constexpr int FriendIndex( int wrap, int row, int count )
{
	if ( count <= 0 ) return -1;
	const auto index = ( int64_t( wrap ) - row ) % count;
	return int( index < 0 ? index + count : index );
}
}

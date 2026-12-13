#pragma once

#include <cstdint>
#include <cstring>
#include <string_view>

namespace ReadOnlyAddons
{
inline bool IsVpkName( std::string_view name )
{
	// Only immediate children of addons and addons/workshop are package sources.
	if ( name.size() > 9 && !_strnicmp( name.data(), "workshop", 8 ) &&
		( name[8] == '/' || name[8] == '\\' ) )
		name.remove_prefix( 9 );
	return name.size() > 4 && name.find_first_of( "\\/:*?\"<>|" ) == name.npos &&
		!_strnicmp( name.data() + name.size() - 4, ".vpk", 4 );
}

// Return stable diagnostic names. A short read or unsupported format does
// not prove a broken subscription.
inline const char *CheckHeader( const uint32_t (&header)[3], uint64_t length )
{
	if ( length < sizeof( header ) ) return "short_header";
	if ( header[0] != 0x55aa1234 ) return "bad_signature";
	if ( header[1] != 1 ) return "unsupported_version";
	if ( !header[2] || header[2] > 64 * 1024 * 1024 ) return "tree_size";
	if ( header[2] > length - sizeof( header ) ) return "short_tree";
	return nullptr;
}

// CPackedStore expects a complete v1 tree and embedded data for a standalone
// .vpk. Check the directory and byte ranges before it creates its hash tables.
inline bool IsCompleteTree( std::string_view tree, uint64_t payloadSize )
{
	auto readName = [&]() {
		const auto end = tree.find( '\0' );
		if ( end == tree.npos )
			return false;
		tree.remove_prefix( end + 1 );
		return true;
	};
	auto read = [&]( auto &value ) {
		if ( tree.size() < sizeof( value ) )
			return false;
		std::memcpy( &value, tree.data(), sizeof( value ) );
		tree.remove_prefix( sizeof( value ) );
		return true;
	};
	bool hasFile = false;
	while ( !tree.empty() && tree.front() )
	{
		if ( !readName() )
			return false;
		while ( !tree.empty() && tree.front() )
		{
			if ( !readName() )
				return false;
			while ( !tree.empty() && tree.front() )
			{
				uint32_t crc, offset, size;
				uint16_t preload, archive, terminator;
				if ( !readName() || !read( crc ) || !read( preload ) || !read( archive ) ||
					archive != 0x7fff || !read( offset ) || !read( size ) || !read( terminator ) ||
					terminator != 0xffff || uint64_t( offset ) + size > payloadSize || preload > tree.size() )
					return false;
				tree.remove_prefix( preload );
				hasFile = true;
			}
			if ( !readName() )
				return false;
		}
		if ( !readName() )
			return false;
	}
	return hasFile && tree.size() == 1 && !tree.front();
}
}

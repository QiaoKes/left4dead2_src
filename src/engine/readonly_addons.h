#pragma once

#include <charconv>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace ReadOnlyAddons
{
// A refresh hint only. Never use this in place of validation on first mount.
struct FileStamp
{
    uint64_t volume, file, size, written, changed;
    bool Matches( const FileStamp &other ) const
    {
        return volume && file && size && written && changed &&
            volume == other.volume && file == other.file && size == other.size &&
            written == other.written && changed == other.changed;
    }
};

constexpr uint64_t MaxListBytes = 4 * 1024 * 1024;

inline bool ValidListSize( uint64_t bytes )
{
	return bytes > 0 && bytes <= MaxListBytes;
}

// KeyValues reports parse errors but may still return a partially populated
// root. Only hand a complete, flat addon list to the native value parser.
template <class Char>
inline bool HasCompleteList( std::basic_string_view<Char> text, size_t *entries = nullptr )
{
	if ( text.find( Char{} ) != text.npos ) return false;
	auto equals = []( std::basic_string_view<Char> token, std::string_view lower ) {
		if ( token.size() != lower.size() ) return false;
		for ( size_t i = 0; i < token.size(); ++i )
		{
			auto c = token[i];
			if ( c >= 'A' && c <= 'Z' ) c += 'a' - 'A';
			if ( c != lower[i] ) return false;
		}
		return true;
	};
	bool opened = false, closed = false;
	size_t tokens = 0;
	while ( !text.empty() )
	{
		const Char ch = text.front();
		text.remove_prefix( 1 );
		if ( ch == ' ' || ch == '\r' || ch == '\n' || ch == '\t' ) continue;
		if ( ch == '/' && !text.empty() && text.front() == '/' )
		{
			while ( !text.empty() && text.front() != '\n' ) text.remove_prefix( 1 );
			continue;
		}
		if ( closed ) return false;
		if ( ch == '{' )
		{
			if ( opened || tokens != 1 ) return false;
			opened = true;
			tokens = 0;
			continue;
		}
		if ( ch == '}' )
		{
			if ( !opened || tokens % 2 ) return false;
			closed = true;
			continue;
		}
		std::basic_string_view<Char> token;
		if ( ch == '"' )
		{
			const auto end = text.find( '"' );
			if ( end == text.npos ) return false;
			token = text.substr( 0, end );
			text.remove_prefix( end + 1 );
		}
		else
		{
			const Char *start = text.data() - 1;
			while ( !text.empty() && uint32_t( text.front() ) > ' ' && text.front() != '{' &&
				text.front() != '}' && text.front() != '"' ) text.remove_prefix( 1 );
			token = { start, size_t( text.data() - start ) };
			if ( token.find( '[' ) != token.npos || token.find( ']' ) != token.npos ) return false;
		}
		// Match the native token limit. Never let an include, a conditional,
		// or a malformed switch silently discard part of the previous list.
		if ( token.empty() || token.size() >= 1024 || equals( token, "#include" ) || equals( token, "#base" ) )
			return false;
		if ( !opened && !equals( token, "addonlist" ) ) return false;
		if ( opened && tokens % 2 && !equals( token, "0" ) && !equals( token, "1" ) ) return false;
		++tokens;
	}
	if ( closed && entries ) *entries = tokens / 2;
	return closed;
}

// Only canonical numeric Steam filenames can be retired by subscription sync.
inline uint64_t WorkshopID( std::string_view name )
{
	if ( name.size() <= 4 || name.front() < '1' || name.front() > '9' ) return 0;
	const char *extension = name.data() + name.size() - 4;
	if ( _strnicmp( extension, ".vpk", 4 ) && _strnicmp( extension, ".jpg", 4 ) ) return 0;
	uint64_t id = 0;
	const auto result = std::from_chars( name.data(), extension, id );
	return result.ec == std::errc{} && result.ptr == extension ? id : 0;
}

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
template <class Visitor>
inline bool VisitEntries( std::string_view tree, uint64_t payloadSize, Visitor visit )
{
	auto readName = [&]( std::string_view *out = nullptr ) {
		const auto end = tree.find( '\0' );
		if ( end == tree.npos )
			return false;
		if ( out ) *out = tree.substr( 0, end );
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
	std::string_view extension, directory, stem;
	bool hasFile = false;
	while ( !tree.empty() && tree.front() )
	{
		if ( !readName( &extension ) )
			return false;
		while ( !tree.empty() && tree.front() )
		{
			if ( !readName( &directory ) )
				return false;
			while ( !tree.empty() && tree.front() )
			{
				uint32_t crc, offset, size;
				uint16_t preload, archive, terminator;
				if ( !readName( &stem ) || !read( crc ) || !read( preload ) || !read( archive ) ||
					archive != 0x7fff || !read( offset ) || !read( size ) || !read( terminator ) ||
					terminator != 0xffff || uint64_t( offset ) + size > payloadSize || preload > tree.size() )
					return false;
				visit( extension, directory, stem, crc, tree.substr( 0, preload ), offset, size );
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

template <class Visitor>
inline bool VisitTree( std::string_view tree, uint64_t payloadSize, Visitor visit )
{
	return VisitEntries( tree, payloadSize, [&]( auto ext, auto dir, auto name, auto crc, auto, auto, auto ) {
		visit( ext, dir, name, crc );
	} );
}

inline bool IsCompleteTree( std::string_view tree, uint64_t payloadSize )
{
	return VisitTree( tree, payloadSize, []( auto, auto, auto, auto ) {} );
}
}

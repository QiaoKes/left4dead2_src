#pragma once

#include <string>
#include <unordered_map>
#include <vector>
#include "../../engine/readonly_addons.h"

namespace AddonConflicts
{
struct Package
{
	std::string path;
	int row;
	bool campaign;
};

struct Index
{
	ReadOnlyAddons::FileStamp stamp{};
	bool campaign = false;
	std::vector<std::string> files;
	size_t bytes = 0;

	bool Matches( const ReadOnlyAddons::FileStamp &current, bool missionOnly ) const
	{
		return campaign == missionOnly && stamp.Matches( current );
	}
};

// Never publish a partial directory when a later record is invalid.
inline const char *Parse( Index &index, std::string_view tree, uint64_t payload, bool campaign )
{
	Index pending;
	pending.campaign = campaign;
	bool oversized = false;
	const bool valid = ReadOnlyAddons::VisitTree( tree, payload, [&]( auto ext, auto dir, auto stem, uint32_t ) {
		if ( oversized ) return;
		if ( dir == " " ) dir = {};
		if ( ext == " " ) ext = {};
		if ( dir.size() + stem.size() + ext.size() > 4096 )
		{
			oversized = true;
			return;
		}
		std::string path;
		if ( !dir.empty() ) path.append( dir ).push_back( '/' );
		path.append( stem );
		if ( !ext.empty() ) path.append( "." ).append( ext );
		for ( char &c : path )
		{
			if ( c == '\\' ) c = '/';
			else if ( c >= 'A' && c <= 'Z' ) c += 'a' - 'A';
		}
		if ( campaign )
		{
			if ( !path.starts_with( "missions/" ) || !path.ends_with( ".txt" ) ||
				path.find( '/', 9 ) != path.npos ) return;
		}
		else if ( path == "addoninfo.txt" || path == "addonimage.jpg" || path == "addonimage.vtf" ||
			path.ends_with( ".smd" ) || path.ends_with( ".qc" ) || path.ends_with( ".qci" ) ) return;

		pending.bytes += sizeof( std::string ) + path.capacity() + 1;
		if ( pending.bytes > 64 * 1024 * 1024 )
		{
			oversized = true;
			return;
		}
		pending.files.push_back( std::move( path ) );
	} );
	if ( !valid ) return "invalid_tree_or_payload";
	if ( oversized ) return "index_limit";
	index = std::move( pending );
	return nullptr;
}

struct Finding
{
	int other = -1;
	std::string example;
	const char *error = nullptr;
};

class Owners
{
	std::unordered_map<std::string, int> first;

public:
	void Add( const std::string &file, int row, std::vector<Finding> &results )
	{
		auto [it, inserted] = first.try_emplace( file, row );
		const int other = it->second;
		if ( inserted || other == row ) return;
		if ( results[row].other < 0 ) results[row] = { other, file };
		if ( results[other].other < 0 ) results[other] = { row, file };
	}
};
}

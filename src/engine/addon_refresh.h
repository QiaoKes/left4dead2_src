#pragma once
#include <string_view>

namespace AddonRefresh
{
enum : unsigned { Audio = 1, Graphics = 2, Particles = 4, Interface = 8, Full = 15 };

// Both the removed and replacement trees matter. Unknown roots, campaign
// manifests and scripts must go through normal discovery and dependency reload.
inline unsigned Category( std::string_view ext, std::string_view dir, std::string_view stem )
{
	if ( dir == " " && ( ( stem == "addoninfo" && ext == "txt" ) ||
		( stem == "addonimage" && ( ext == "jpg" || ext == "vtf" ) ) ) ) return 0;
	if ( dir.find( ".." ) != dir.npos || dir.find( '\\' ) != dir.npos ) return Full;
	const auto root = dir.substr( 0, dir.find( '/' ) );
	if ( root == "sound" && ( ext == "wav" || ext == "mp3" ) ) return Audio;
	if ( root == "particles" && ext == "pcf" ) return Particles;
	if ( root == "materials" && ( ext == "vtf" || ext == "vmt" ) )
	{
		if ( dir.starts_with( "materials/models/" ) || dir.starts_with( "materials/weapons/" ) ) return Graphics;
		if ( dir.starts_with( "materials/vgui/" ) ) return Graphics | Interface;
		return Graphics | Particles | Interface;
	}
	if ( root == "models" && ( ext == "mdl" || ext == "vvd" || ext == "vtx" ||
		ext == "phy" || ext == "ani" ) ) return Graphics;
	if ( root == "resource" && ext == "res" ) return Interface;
	return Full;
}
}

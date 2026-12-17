#pragma once

#include <cstring>

// Call after loading an optional material input, before choosing shader combos.
// An unbound parameter has no failure to report. The engine also represents
// env_cubemap as a texture, but resolves it from the current view at draw time.
template <typename Var>
inline bool IsFailedOptionalTexture( Var *var )
{
	if ( !var || !var->IsTexture() )
		return false;

	// CMaterialVar returns this canonical name for its local cubemap sentinel.
	if ( std::strcmp( var->GetStringValue(), "env_cubemap" ) == 0 )
		return false;

	auto *texture = var->GetTextureValue();
	return texture && texture->IsError();
}

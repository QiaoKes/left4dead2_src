#pragma once

#include <set>
#include <string>
#include "tier1/iconvar.h"

// SavedConvar carries a name, never a value or a console command.
// Keep canonical names: a ConVar pointer may no longer be valid at level shutdown.
class SavedReplicatedConVars
{
public:
	bool Remember( const char *name, auto &registry )
	{
		auto *var = registry.FindVar( name );
		if ( var && var->IsFlagSet( FCVAR_REPLICATED ) )
			return m_names.emplace( var->GetName() ).second;
		return false;
	}

	int Restore( auto &registry )
	{
		decltype( m_names ) pending;
		pending.swap( m_names );
		int restored = 0;
		for ( const auto &name : pending )
		{
			auto *var = registry.FindVar( name.c_str() );
			if ( var && var->IsFlagSet( FCVAR_REPLICATED ) )
			{
				var->Revert();
				++restored;
			}
		}
		return restored;
	}

private:
	std::set<std::string> m_names;
};

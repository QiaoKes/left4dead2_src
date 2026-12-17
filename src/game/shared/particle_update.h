#pragma once

namespace ParticleUpdate
{
// Only register effects with a live definition. Failed instances are still
// owned by the particle manager until it is notified.
template<class Effect, class Manager>
bool AcceptCreated( Effect *effect, Manager *manager )
{
	if ( !effect )
		return false;
	if ( effect->IsValid() )
		return true;
	manager->RemoveEffect( effect );
	return false;
}

// Attachment callbacks can relocate or remove the current effect. Keep the
// work bounded to the points present at entry and resolve the owner each time.
template<class Lookup, class Update>
void ForEachPoint( int count, Lookup lookup, Update update )
{
	for ( int i = 0; i < count; ++i )
	{
		auto *entry = lookup();
		if ( !entry || i >= entry->pControlPoints.Count() )
			break;
		update( entry, i );
	}
}
}

#pragma once

#include "mathlib/vector.h"

// Keep live handles and the original accumulation order. A touch may move
// either participant or invalidate a later handle, so never batch callbacks.
template <typename Neighbors, typename Actor, typename Touch>
inline Vector ResolveCrowdContacts( Vector pos, float width, const Neighbors &neighbors, Actor &me, Touch touch )
{
	Vector avoid( 0, 0, 0 );
	float total = 0.0f;
	const float widthSq = width * width;
	for ( int i = 0; i < neighbors.Count(); ++i )
	{
		Actor *them = neighbors[i];
		if ( !them )
			continue;

		Vector delta = them->GetAbsOrigin() - me.GetAbsOrigin();
		delta.z = 0.0f;
		if ( delta.LengthSqr() > widthSq )
			continue;

		const float range = delta.NormalizeInPlace();
		if ( range < width )
		{
			touch( them );
			const float weight = 1.0f + ( 2.0f * ( width - range ) / width );
			avoid += -weight * delta;
			total += weight;
		}
	}
	if ( total > 0.0f )
		pos += 3.0f * ( avoid / total );
	return pos;
}

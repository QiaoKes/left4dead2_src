#include <gtest/gtest.h>
#include "../../src/game/shared/particle_update.h"

namespace {
struct Effect
{
	bool valid;
	bool IsValid() const { return valid; }
};
struct Manager
{
	Effect *removed = nullptr;
	void RemoveEffect( Effect *effect ) { removed = effect; }
};
TEST( ParticleUpdate, RejectsMissingAndUnregisteredEffects )
{
	Manager manager;
	Effect live{true}, invalid{false};
	EXPECT_FALSE( ParticleUpdate::AcceptCreated<Effect>( nullptr, &manager ) );
	EXPECT_TRUE( ParticleUpdate::AcceptCreated( &live, &manager ) );
	EXPECT_EQ( nullptr, manager.removed );
	EXPECT_FALSE( ParticleUpdate::AcceptCreated( &invalid, &manager ) );
	EXPECT_EQ( &invalid, manager.removed );
}

struct Entry
{
	struct Points
	{
		int count;
		int Count() const { return count; }
	} pControlPoints;
};
TEST( ParticleUpdate, ReacquiresEntryAndStopsOnRemoval )
{
	Entry first{{3}}, moved{{3}};
	Entry *active = &first;
	int calls = 0;
	ParticleUpdate::ForEachPoint( 3, [&] { return active; }, [&]( Entry *entry, int point ) {
		EXPECT_EQ( entry, point ? &moved : &first );
		active = point ? nullptr : &moved;
		++calls;
	} );
	EXPECT_EQ( calls, 2 );
}
TEST( ParticleUpdate, IgnoresNewPointsAndStopsOnShrink )
{
	for ( int size : {1, 5} )
	{
		Entry entry{{3}};
		int calls = 0;
		ParticleUpdate::ForEachPoint( 3, [&] { return &entry; }, [&]( Entry *, int ) {
			entry.pControlPoints.count = size;
			++calls;
		} );
		EXPECT_EQ( calls, size == 1 ? 1 : 3 );
	}
}
}

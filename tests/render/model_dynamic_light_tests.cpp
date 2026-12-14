#include <gtest/gtest.h>
#include "../../src/engine/model_dynamic_light.h"

TEST( ModelDynamicLight, SparseLightsKeepOriginalSlotsForModelsAndProps )
{
    using ModelDynamicLight::ActiveSlot;
    constexpr int slots[] = { 3, 9, 31 };
    constexpr unsigned mask = ( 1u << 3 ) | ( 1u << 9 ) | ( 1u << 31 );
    for ( int slot : slots )
        EXPECT_EQ( ActiveSlot( slot, mask ), slot );
    for ( int slot : { -1, 0, 1, 2, 32 } )
        EXPECT_EQ( ActiveSlot( slot, mask ), -1 );
    EXPECT_EQ( ActiveSlot( 9, mask & ~( 1u << 9 ) ), -1 );
}

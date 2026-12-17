#include <gtest/gtest.h>
#include "../../src/engine/addon_refresh.h"

TEST(AddonRefresh, IncludesBothRemovedAndAddedResources)
{
    using namespace AddonRefresh;
    EXPECT_EQ(Audio | Particles, Category("wav","sound/music","old") | Category("pcf","particles","new"));
    EXPECT_EQ(Graphics, Category("vtf","materials/weapons/fists","phongwarp_steel"));
    EXPECT_EQ(0u, Category("txt"," ","addoninfo"));
    EXPECT_EQ(Graphics | Interface | Particles, Category("vtf","materials/ui","icon"));
}

TEST(AddonRefresh, UncertainChangesRequireFullDiscovery)
{
    using namespace AddonRefresh;
    EXPECT_EQ(Full, Category("txt","missions","test"));
    EXPECT_EQ(Full, Category("nut","scripts/vscripts","test"));
    EXPECT_EQ(Full, Category("wav","sound/../other","test"));
    EXPECT_EQ(Full, Category("txt","modes","test"));
}

#include "../../src/matchmaking/left4dead2/mission_tail.h"
TEST(AddonRefresh, RepairsOnlyCompleteCoopBlockWithOuterClosersMissing)
{
    const std::string opening = R"("mission" { "modes" { "coop" { "1" { "map" "x" } )";
    EXPECT_EQ(2, MissingMissionClosers(opening + "} // tail"));
    EXPECT_EQ(0, MissingMissionClosers(opening + "}}}"));
    EXPECT_EQ(0, MissingMissionClosers(opening));
    EXPECT_EQ(0, MissingMissionClosers(opening + "} \"partial"));
    EXPECT_EQ(0, MissingMissionClosers("\"other\" { \"modes\" { \"coop\" {}"));
}

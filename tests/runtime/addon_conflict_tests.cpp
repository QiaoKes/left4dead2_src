#include <gtest/gtest.h>
#include "../../src/gameui/l4d360ui/addon_conflicts.h"

namespace
{
std::string Tree( std::string ext, std::string dir, std::string stem )
{
	std::string tree = ext + '\0' + dir + '\0' + stem + '\0';
	tree.append( 6, '\0' ).append( "\xff\x7f", 2 ).append( 8, '\0' ).append( "\xff\xff", 2 ).append( 3, '\0' );
	return tree;
}
}

TEST(AddonConflicts, FiltersCampaignContentAndMetadata)
{
	AddonConflicts::Index index;
	EXPECT_EQ(nullptr, AddonConflicts::Parse(index, Tree("TXT", "MISSIONS", "Demo"), 0, true));
	ASSERT_EQ(1u, index.files.size());
	EXPECT_EQ("missions/demo.txt", index.files[0]);
	EXPECT_EQ(nullptr, AddonConflicts::Parse(index, Tree("vtf", "materials", "demo"), 0, true));
	EXPECT_TRUE(index.files.empty());
	EXPECT_EQ(nullptr, AddonConflicts::Parse(index, Tree("txt", " ", "AddonInfo"), 0, false));
	EXPECT_TRUE(index.files.empty());
	EXPECT_EQ(nullptr, AddonConflicts::Parse(index, Tree("QC", "models", "demo"), 0, false));
	EXPECT_TRUE(index.files.empty());
	EXPECT_EQ(nullptr, AddonConflicts::Parse(index, Tree("VTF", "Materials\\VGUI", "Demo"), 0, false));
	ASSERT_EQ(1u, index.files.size());
	EXPECT_EQ("materials/vgui/demo.vtf", index.files[0]);
}

TEST(AddonConflicts, RejectsPartialRecordsAndInvalidatesCache)
{
	AddonConflicts::Index index;
	auto tree = Tree("vmt", "materials", "abc");
	tree.pop_back();
	EXPECT_NE(nullptr, AddonConflicts::Parse(index, tree, 0, false));
	EXPECT_TRUE(index.files.empty());
	index.stamp = {1,2,3,4,5};
	EXPECT_TRUE(index.Matches(index.stamp, false));
	EXPECT_FALSE(index.Matches(index.stamp, true));
	EXPECT_FALSE(index.Matches({1,2,3,4,6}, false));
}

TEST(AddonConflicts, MarksEveryDistinctOwnerButNeverSelf)
{
	AddonConflicts::Owners owners;
	std::vector<AddonConflicts::Finding> rows(4);
	owners.Add("shared", 1, rows);
	owners.Add("shared", 1, rows);
	EXPECT_EQ(-1, rows[1].other);
	owners.Add("shared", 0, rows);
	owners.Add("shared", 3, rows);
	EXPECT_EQ(1, rows[0].other);
	EXPECT_EQ(0, rows[1].other);
	EXPECT_EQ(-1, rows[2].other);
	EXPECT_EQ(1, rows[3].other);
}

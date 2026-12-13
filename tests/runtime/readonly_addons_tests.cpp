#include <gtest/gtest.h>
#include <string>
#include "../../src/engine/readonly_addons.h"

TEST(ReadOnlyAddons, LimitsSourcesToLocalAndWorkshopPackages)
{
    for (const char* name : {"local skin.VPK", "workshop/123.vpk", "WORKSHOP\\42.vpk"})
        EXPECT_TRUE(ReadOnlyAddons::IsVpkName(name)) << name;
    for (const char* name : {"", ".vpk", "loose", "test.vpk.tmp", "a.dll", "C:\\x.vpk",
                             "../x.vpk", "workshop/../x.vpk", "workshop/sub/a.vpk", "other/x.vpk"})
        EXPECT_FALSE(ReadOnlyAddons::IsVpkName(name)) << name;
}

TEST(ReadOnlyAddons, DistinguishesIncompleteAndUnsupportedHeaders)
{
    uint32_t header[] = {0x55aa1234, 1, 4};
    EXPECT_EQ(ReadOnlyAddons::CheckHeader(header, 16), nullptr);
    EXPECT_STREQ(ReadOnlyAddons::CheckHeader(header, 11), "short_header");
    EXPECT_STREQ(ReadOnlyAddons::CheckHeader(header, 15), "short_tree");
    header[2] = 64 * 1024 * 1024;
    EXPECT_EQ(ReadOnlyAddons::CheckHeader(header, sizeof(header) + header[2]), nullptr);
    ++header[2];
    EXPECT_STREQ(ReadOnlyAddons::CheckHeader(header, UINT64_MAX), "tree_size");
    header[2] = 0;
    EXPECT_STREQ(ReadOnlyAddons::CheckHeader(header, 12), "tree_size");
    header[1] = 2;
    EXPECT_STREQ(ReadOnlyAddons::CheckHeader(header, 12), "unsupported_version");
    header[0] = 0;
    EXPECT_STREQ(ReadOnlyAddons::CheckHeader(header, 12), "bad_signature");
}

namespace {
std::string MakeTree()
{
    using namespace std::string_literals;
    return "txt\0scripts\0example\0"s +
        "\0\0\0\0\x02\0\xff\x7f\x01\0\0\0\x03\0\0\0\xff\xff"s +
        "ab\0\0\0"s;
}
}

TEST(ReadOnlyAddons, RejectsIncompleteDirectoryAndMissingPayload)
{
    auto tree = MakeTree();
    EXPECT_TRUE(ReadOnlyAddons::IsCompleteTree(tree, 4));
    EXPECT_FALSE(ReadOnlyAddons::IsCompleteTree(tree, 3));
    for (size_t i = 0; i < tree.size(); ++i)
        EXPECT_FALSE(ReadOnlyAddons::IsCompleteTree(std::string_view(tree).substr(0, i), 4)) << i;
    EXPECT_FALSE(ReadOnlyAddons::IsCompleteTree(tree + "unexpected", 4));
}

TEST(ReadOnlyAddons, RejectsExternalChunksAndInvalidFileBounds)
{
    auto tree = MakeTree();
    const size_t record = tree.size() - 5 - 18;
    tree[record + 6] = 0;
    EXPECT_FALSE(ReadOnlyAddons::IsCompleteTree(tree, 4));
    tree = MakeTree();
    tree[record + 16] = 0;
    EXPECT_FALSE(ReadOnlyAddons::IsCompleteTree(tree, 4));
    tree = MakeTree();
    std::memset(tree.data() + record + 8, 0xff, 4);
    EXPECT_FALSE(ReadOnlyAddons::IsCompleteTree(tree, 4));
}

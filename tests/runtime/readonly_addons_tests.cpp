#include <gtest/gtest.h>
#include <string>
#include "../../src/engine/readonly_addons.h"

TEST(ReadOnlyAddons, ReuseRequiresKnownIdentityAndBothTimestamps)
{
    const ReadOnlyAddons::FileStamp original{1,2,3,4,5};
    EXPECT_TRUE(original.Matches(original));
    for (auto field : { &ReadOnlyAddons::FileStamp::volume, &ReadOnlyAddons::FileStamp::file,
                        &ReadOnlyAddons::FileStamp::size, &ReadOnlyAddons::FileStamp::written,
                        &ReadOnlyAddons::FileStamp::changed })
    {
        auto updated = original;
        ++(updated.*field);
        EXPECT_FALSE(original.Matches(updated));
        updated.*field = 0;
        EXPECT_FALSE(updated.Matches(updated));
    }
}

TEST(ReadOnlyAddons, EmptyAndDisabledListsAreExplicitUnmounts)
{
    using namespace std::literals;
    EXPECT_TRUE(ReadOnlyAddons::HasCompleteList("AddonList {}"sv));
    EXPECT_TRUE(ReadOnlyAddons::HasCompleteList(R"("AddonList" { "workshop\42.vpk" "0" })"sv));
    EXPECT_TRUE(ReadOnlyAddons::HasCompleteList(L"AddonList { \"\u6d4b\u8bd5.vpk\" 1 }"sv));
    EXPECT_TRUE(ReadOnlyAddons::HasCompleteList("// {\nAddonList { \"a}b.vpk\" 1 // }\n } // comment"sv));
    size_t entries = 0;
    EXPECT_TRUE(ReadOnlyAddons::HasCompleteList(R"(ADDONLIST { "[skin] a.vpk" 1 workshop/42.vpk 0 })"sv, &entries));
    EXPECT_EQ(entries, 2u);
}

TEST(ReadOnlyAddons, BoundsListReadsAndRejectsPartialKeyValuesSyntax)
{
    using namespace std::literals;
    EXPECT_FALSE(ReadOnlyAddons::ValidListSize(0));
    EXPECT_TRUE(ReadOnlyAddons::ValidListSize(ReadOnlyAddons::MaxListBytes));
    EXPECT_FALSE(ReadOnlyAddons::ValidListSize(ReadOnlyAddons::MaxListBytes + 1));
    EXPECT_FALSE(ReadOnlyAddons::ValidListSize(UINT64_MAX));
    for (auto invalid : {"#include {}"sv, "OtherList {}"sv, "#BASE \"other.txt\" AddonList {}"sv,
                         "AddonList { #include 1 }"sv, "AddonList { \"#BaSe\" 0 }"sv,
                         "AddonList { \"\" 1 }"sv, "AddonList { a.vpk \"\" }"sv,
                         "AddonList { a.vpk disabled }"sv, "AddonList { a.vpk 1 [$WIN32] 0 }"sv})
        EXPECT_FALSE(ReadOnlyAddons::HasCompleteList(invalid)) << invalid;
    const auto tooLong = "AddonList { \"" + std::string(1024,'a') + "\" 1 }";
    EXPECT_FALSE(ReadOnlyAddons::HasCompleteList(std::string_view(tooLong)));
}

TEST(ReadOnlyAddons, RefusesPartialListsBeforeReplacingTheCurrentMounts)
{
    using namespace std::literals;
    const auto list = R"("AddonList" { "workshop\123.vpk" "1" "local.vpk" "0" })"sv;
    EXPECT_TRUE(ReadOnlyAddons::HasCompleteList(list));
    for (size_t i = 0; i < list.size(); ++i)
        EXPECT_FALSE(ReadOnlyAddons::HasCompleteList(list.substr(0,i))) << i;
    for (auto invalid : {"AddonList { a.vpk }"sv, "AddonList { a.vpk 1 // }"sv,
                         "AddonList { \"a\0.vpk\" 1 }"sv, "AddonList { a.vpk \"1 }"sv,
                         "AddonList { { } }"sv, "AddonList {} {}"sv, "AddonList {} junk"sv})
        EXPECT_FALSE(ReadOnlyAddons::HasCompleteList(invalid));
}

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

TEST(ReadOnlyAddons, OnlyCanonicalWorkshopFilesHaveSubscriptionIds)
{
    EXPECT_EQ(3787239937ULL, ReadOnlyAddons::WorkshopID("3787239937.vpk"));
    EXPECT_EQ(123ULL, ReadOnlyAddons::WorkshopID("123.JPG"));
    for (auto name : {"01.vpk", "0.jpg", "-1.vpk", "123.vpk.tmp", "123a.vpk", "name.jpg",
                      "1/2.vpk", "18446744073709551616.vpk", ""})
        EXPECT_EQ(0ULL, ReadOnlyAddons::WorkshopID(name));
}

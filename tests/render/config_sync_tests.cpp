// SPDX-License-Identifier: GPL-3.0-only
#include "../../src/engine/config_sync.h"
#include <gtest/gtest.h>

namespace {
using namespace ClientConfig;
TEST(ConfigSync, InitialAndUnchanged) {
    EXPECT_STREQ(CloudKey, "cfg/config_x64.cfg");
    EXPECT_EQ(Compare("", "", ""), Action::Keep);
    EXPECT_EQ(Compare("local", "", ""), Action::Keep);
    EXPECT_EQ(Compare("", "remote", ""), Action::Download);
    EXPECT_EQ(Compare("", "remote", "remote"), Action::Download);
    EXPECT_EQ(Compare("same", "same", "old"), Action::Keep);
}
TEST(ConfigSync, OfflineAndRemoteChanges) {
    EXPECT_EQ(Compare("offline", "old", "old"), Action::Keep);
    EXPECT_EQ(Compare("old", "new", "old"), Action::Download);
    EXPECT_EQ(Compare("offline", "new", "old"), Action::Conflict);
    EXPECT_EQ(Compare("local", "remote", ""), Action::Conflict);
}
TEST(ConfigSync, PrivateLinesRemainLocal) {
    std::string settings = "unbindall\nbind \"F\" \"+use\"\ncl_font_scale \"100\"\n";
    std::string secret = "password \"example\"\nrcon_password \"example\"\nsv_password \"example\"\n";
    std::string saved;
    EXPECT_EQ(PublicSettings(settings + secret, &saved), settings);
    EXPECT_EQ(saved, secret);
    EXPECT_TRUE(Generated(settings));
    EXPECT_FALSE(Generated(settings + '\0' + settings));
    EXPECT_FALSE(Generated(settings + "partial"));
    EXPECT_FALSE(Generated("unbindall\n"));
    EXPECT_FALSE(Generated(settings + std::string(MaxConfigBytes, 'a') + "\n"));
}
}

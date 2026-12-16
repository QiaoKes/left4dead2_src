#include <gtest/gtest.h>
#include "../../src/gameui/l4d360ui/settings_lifetime.h"

namespace {
struct Session {
    int *settings;
    int *GetSessionSettings() const { return settings; }
};
using L4D360UI::SettingsAreCurrent;
using L4D360UI::DetachSettings;

TEST(GameSettingsLifetime, LocalCopyNeverClosesAMatch)
{
    int local{}, active{};
    Session current{&active};
    int *view = &local;
    bool close = true;
    EXPECT_TRUE(SettingsAreCurrent(view, false, &current));
    EXPECT_EQ(DetachSettings(view, false, close, &current), nullptr);
    EXPECT_EQ(view, nullptr);
    EXPECT_FALSE(close);
    EXPECT_FALSE(SettingsAreCurrent(view, false, &current));
}

TEST(GameSettingsLifetime, ExpiredOrReplacedSessionCannotBeClosed)
{
    int old{}, active{};
    Session replacement{&active};
    Session *gone = nullptr;
    for (Session *current : {gone, &replacement}) {
        int *view = &old;
        bool close = true;
        EXPECT_FALSE(SettingsAreCurrent(view, true, current));
        EXPECT_EQ(DetachSettings(view, true, close, current), nullptr);
        EXPECT_EQ(view, nullptr);
        EXPECT_FALSE(close);
    }
}

TEST(GameSettingsLifetime, OnlyCloseTheCurrentSessionOnceOnCancel)
{
    int active{};
    Session current{&active};
    for (bool cancel : {true, false}) {
        bool close = cancel;
        int *view = &active;
        EXPECT_TRUE(SettingsAreCurrent(view, true, &current));
        EXPECT_EQ(DetachSettings(view, true, close, &current), cancel ? &current : nullptr);
        EXPECT_FALSE(close);
        EXPECT_EQ(DetachSettings(view, true, close, &current), nullptr);
    }
}
}

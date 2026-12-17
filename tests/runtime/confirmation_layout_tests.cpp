#include <gtest/gtest.h>
#include "../../src/gameui/l4d360ui/confirmation_layout.h"

using L4D360UI::ConfirmationRect;

TEST(ConfirmationLayout, ResourceButtonsStackAtAuthoredPositions)
{
    for (int height : {480, 720, 810, 1080, 1440, 2160})
    {
        auto scaled = [height](int units) { return units * height / 480; };
        const ConfirmationRect ok{scaled(110), scaled(260), scaled(200), scaled(15)};
        const ConfirmationRect cancel{scaled(110), scaled(240), scaled(200), scaled(16)};
        EXPECT_TRUE(ok.Inside(scaled(640), scaled(300)));
        EXPECT_TRUE(cancel.Inside(scaled(640), scaled(300)));
        EXPECT_TRUE(cancel.Separate(ok));
        EXPECT_TRUE(ok.Separate(cancel));
        EXPECT_FALSE(ok.Separate(ok));
        EXPECT_FALSE(ok.Inside(scaled(640), scaled(270)));
    }
}

TEST(ConfirmationLayout, FullWidthImageButtonsFitAt1440p)
{
    const ConfirmationRect ok{0, 765, 2560, 132};
    const ConfirmationRect cancel{0, 942, 2560, 132};
    EXPECT_TRUE(ok.Inside(2560, 1440));
    EXPECT_TRUE(cancel.Inside(2560, 1440));
    EXPECT_TRUE(ok.Separate(cancel));
    EXPECT_FALSE(ok.Separate({0, 850, 2560, 132}));
}

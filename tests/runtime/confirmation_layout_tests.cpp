#include <gtest/gtest.h>
#include "../../src/gameui/l4d360ui/confirmation_layout.h"

using L4D360UI::LayoutConfirmationRow;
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

TEST(ConfirmationLayout, ShortLocalizedButtonsKeepMinimumWidth)
{
    for (int height : {480, 720, 810, 1080, 1440, 2160})
    {
        auto scaled = [height](int units) { return units * height / 480; };
        const int dialog = scaled(334);
        const auto row = LayoutConfirmationRow(dialog, scaled(8), scaled(45),
            scaled(30), scaled(36), scaled(40));
        EXPECT_EQ(row.okWidth, scaled(45));
        EXPECT_EQ(row.cancelWidth, scaled(45));
        EXPECT_GE(row.okX, scaled(8));
        EXPECT_EQ(row.okX + row.okWidth + scaled(8), row.cancelX);
        EXPECT_EQ(row.cancelX + row.cancelWidth, dialog - scaled(40) - scaled(8));
    }
}

TEST(ConfirmationLayout, BothButtonsFitEvenWithLongLabels)
{
    for (const int ok : {30, 150, 200, 400})
    for (const int cancel : {30, 150, 200, 400})
    {
        const auto row = LayoutConfirmationRow(235, 8, 45, ok, cancel, 0);
        EXPECT_GE(row.okX, 8);
        EXPECT_GE(row.okWidth, 45);
        EXPECT_GE(row.cancelWidth, 45);
        EXPECT_EQ(row.okX + row.okWidth + 8, row.cancelX);
        EXPECT_LE(row.cancelX + row.cancelWidth, 235 - 8);
        EXPECT_NEAR(row.okX, 235 - row.cancelX - row.cancelWidth, 1);
    }
}

TEST(ConfirmationLayout, SingleButtonCentered)
{
    const auto ok = LayoutConfirmationRow(235, 8, 45, 25, 0, 40);
    EXPECT_EQ(ok.okX, 95);
    EXPECT_EQ(ok.cancelWidth, 0);
    const auto cancel = LayoutConfirmationRow(235, 8, 45, 0, 400, 40);
    EXPECT_EQ(cancel.cancelX, 8);
    EXPECT_EQ(cancel.cancelWidth, 219);
    EXPECT_EQ(cancel.okWidth, 0);
}

// SPDX-License-Identifier: GPL-3.0-only
// L4D2 Reborn contributors. GPLv3 section 7(b) applies only to authorized
// Reborn contributions. See README.md#attribution-under-gplv3-section-7b.
#include "../../src/gameui/l4d360ui/flyout_layout.h"
#include <gtest/gtest.h>

using L4D360UI::FitFlyoutY;

TEST( FlyoutLayout, CampaignAndCustomRowsFitAt1440p )
{
	// DropDownMission uses a 480-unit reference height.
	const int y = FitFlyoutY( 675, 305 * 3, 0, 1440 );
	EXPECT_EQ( 525, y );
	EXPECT_LE( y + ( 260 + 20 ) * 3, 1440 );
	EXPECT_LE( y + ( 280 + 20 ) * 3, 1440 );
}

TEST( FlyoutLayout, RespectsClippedParentAndOriginalPosition )
{
	EXPECT_EQ( 155, FitFlyoutY( 225, 325, 0, 480 ) );
	EXPECT_EQ( 225, FitFlyoutY( 225, 105, 0, 480 ) );
	EXPECT_EQ( 15, FitFlyoutY( -35, 85, 15, 395 ) );
	EXPECT_EQ( 90, FitFlyoutY( 225, 305, 15, 395 ) );
}

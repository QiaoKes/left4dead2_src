// SPDX-License-Identifier: GPL-3.0-only
// L4D2 Reborn contributors. GPLv3 section 7(b) applies only to authorized
// Reborn contributions. See README.md#attribution-under-gplv3-section-7b.
#pragma once

namespace L4D360UI
{
	inline int FitFlyoutY( int y, int height, int top, int bottom )
	{
		if ( height <= 0 || bottom <= top )
			return y;
		if ( y + height > bottom )
			y = bottom - height;
		return y < top ? top : y;
	}
}

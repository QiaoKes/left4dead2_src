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

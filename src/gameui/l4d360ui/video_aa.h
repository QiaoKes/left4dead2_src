#pragma once

namespace L4D360UI
{
struct VideoAAModes
{
	struct Mode
	{
		int samples;
		int quality;
		const char *label;
	};

	// Preserve the original PC order and localization, including DX9 CSAA.
	static constexpr Mode candidates[] = {
		{ 1, 0, "#GameUI_None" },
		{ 2, 0, "#GameUI_2X" },
		{ 4, 0, "#GameUI_4X" },
		{ 6, 0, "#GameUI_6X" },
		{ 4, 2, "#GameUI_8X_CSAA" },
		{ 4, 4, "#GameUI_16X_CSAA" },
		{ 8, 0, "#GameUI_8X" },
		{ 8, 2, "#GameUI_16XQ_CSAA" }
	};
	Mode items[10] = { candidates[0] }; // _antialias0 through _antialias9
	int count = 1;

	template <class Capabilities>
	void Refresh( Capabilities &caps )
	{
		static_assert( sizeof( candidates ) <= sizeof( items ) );
		count = 0;
		for ( const auto &mode : candidates )
		{
			if ( mode.samples == 1 ||
			     ( mode.quality ? caps.SupportsCSAAMode( mode.samples, mode.quality )
			                    : caps.SupportsMSAAMode( mode.samples ) ) )
				items[count++] = mode;
		}
	}

	int Find( int samples, int quality ) const
	{
		for ( int i = 0; i < count; ++i )
			if ( items[i].samples == samples && items[i].quality == quality )
				return i;
		return 0;
	}
};
}

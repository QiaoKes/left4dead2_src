#pragma once

// The caller owns the returned module for the lifetime of the function pointers.
namespace inputsystem
{
struct XInputApi
{
	HMODULE module;
	decltype( &XInputGetState ) getState;
	decltype( &XInputSetState ) setState;
	decltype( &XInputGetCapabilities ) getCapabilities;
};

inline XInputApi LoadXInput( auto load, auto resolve, auto unload )
{
	// Match the retail client. Legacy 1.3 can block the game thread in device enumeration.
	const wchar_t *const names[] = { L"XInput1_4.dll", L"XInput9_1_0.dll" };
	for ( const auto name : names )
	{
		HMODULE module = load( name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32 );
		if ( !module )
			continue;

		XInputApi api {
			module,
			reinterpret_cast<decltype( &XInputGetState )>( resolve( module, "XInputGetState" ) ),
			reinterpret_cast<decltype( &XInputSetState )>( resolve( module, "XInputSetState" ) ),
			reinterpret_cast<decltype( &XInputGetCapabilities )>( resolve( module, "XInputGetCapabilities" ) )
		};
		if ( api.getState && api.setState && api.getCapabilities )
			return api;
		unload( module );
	}
	return {};
}
}

#include <gtest/gtest.h>
#include <windows.h>
#include <Xinput.h>
#include "../src/inputsystem/xinput_loader.h"

namespace
{
struct XInputLoaderTest : testing::Test
{
	int attempts = 0;
	int releases = 0;
	HMODULE modules[2] = {};
	const char *missing = nullptr;

	inputsystem::XInputApi Load()
	{
		return inputsystem::LoadXInput(
			[&]( const wchar_t *name, HANDLE file, DWORD flags ) -> HMODULE {
				EXPECT_EQ( file, nullptr );
				EXPECT_EQ( flags, LOAD_LIBRARY_SEARCH_SYSTEM32 );
				EXPECT_LT( attempts, 2 );
				if ( attempts >= 2 )
					return nullptr;
				EXPECT_STREQ( name, attempts == 0 ? L"XInput1_4.dll" : L"XInput9_1_0.dll" );
				return modules[attempts++];
			},
			[&]( HMODULE module, const char *name ) -> FARPROC {
				if ( module == modules[0] && missing && !strcmp( name, missing ) )
					return nullptr;
				return GetProcAddress( module, name );
			},
			[&]( HMODULE module ) {
				EXPECT_EQ( module, modules[0] );
				++releases;
			} );
	}

	void TearDown() override
	{
		for ( auto module : modules )
			if ( module )
				FreeLibrary( module );
	}
};

TEST_F( XInputLoaderTest, PrefersSystem14 )
{
	modules[0] = LoadLibraryExW( L"XInput1_4.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32 );
	ASSERT_NE( modules[0], nullptr );
	auto api = Load();
	EXPECT_EQ( api.module, modules[0] );
	EXPECT_EQ( attempts, 1 );
	EXPECT_EQ( releases, 0 );
	ASSERT_NE( api.getState, nullptr );
	XINPUT_STATE state{};
	const DWORD result = api.getState( 0, &state );
	EXPECT_TRUE( result == ERROR_SUCCESS || result == ERROR_DEVICE_NOT_CONNECTED );
}

TEST_F( XInputLoaderTest, Missing14UsesSystem910 )
{
	modules[1] = LoadLibraryExW( L"XInput9_1_0.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32 );
	ASSERT_NE( modules[1], nullptr );
	EXPECT_EQ( Load().module, modules[1] );
	EXPECT_EQ( attempts, 2 );
	EXPECT_EQ( releases, 0 );
}

TEST_F( XInputLoaderTest, ReleasesIncompleteModuleBeforeFallback )
{
	modules[0] = LoadLibraryExW( L"XInput1_4.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32 );
	modules[1] = LoadLibraryExW( L"XInput9_1_0.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32 );
	ASSERT_NE( modules[0], nullptr );
	ASSERT_NE( modules[1], nullptr );
	for ( auto name : { "XInputGetState", "XInputSetState", "XInputGetCapabilities" } )
	{
		attempts = releases = 0;
		missing = name;
		auto api = Load();
		EXPECT_EQ( api.module, modules[1] );
		EXPECT_EQ( releases, 1 );
		EXPECT_EQ( reinterpret_cast<FARPROC>( api.getState ), GetProcAddress( modules[1], "XInputGetState" ) );
	}
}

TEST_F( XInputLoaderTest, BothMissingLeavesNoCallablePointers )
{
	auto api = Load();
	EXPECT_EQ( attempts, 2 );
	EXPECT_EQ( releases, 0 );
	EXPECT_EQ( api.module, nullptr );
	EXPECT_EQ( api.getState, nullptr );
	EXPECT_EQ( api.setState, nullptr );
	EXPECT_EQ( api.getCapabilities, nullptr );
}
}

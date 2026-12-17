#pragma once
#include <string_view>

// Only close a complete coop block whose outer modes/mission braces were omitted.
inline int MissingMissionClosers( std::string_view text )
{
	if ( text.find( '\0' ) != text.npos ) return 0;
	std::string_view key, stack[32];
	int depth = 0;
	bool closedCoop = false;
	while ( !text.empty() )
	{
		char c = text.front();
		text.remove_prefix( 1 );
		if ( c == '/' && text.starts_with( "/" ) )
		{
			auto nl = text.find_first_of( "\r\n" );
			if ( nl == text.npos ) break;
			text.remove_prefix( nl );
		}
		else if ( c == '"' )
		{
			auto n = text.find( '"' );
			if ( n == text.npos ) return 0;
			key = text.substr( 0, n );
			text.remove_prefix( n + 1 );
			closedCoop = false;
		}
		else if ( c == '{' )
		{
			if ( depth >= 32 || key.empty() ) return 0;
			stack[depth++] = key;
			key = {};
			closedCoop = false;
		}
		else if ( c == '}' )
		{
			if ( !depth ) return 0;
			--depth;
			closedCoop = depth == 2 && stack[2] == "coop";
			key = {};
		}
		else if ( c != ' ' && c != '\t' && c != '\r' && c != '\n' ) return 0;
	}
	return closedCoop && stack[0] == "mission" && stack[1] == "modes" ? 2 : 0;
}

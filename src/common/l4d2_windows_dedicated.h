#pragma once

#ifdef L4D2_SERVER_WIN32_ALIASES
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <windows.h>

// These Win32 aliases collide with unrelated methods in the engine and game ABI.
#undef CreateEvent
#undef GetClassName
#undef GetProp
#undef MessageBox
#undef RegisterClass
#endif

#pragma push_macro("fopen")
#undef fopen
#include <cstdio>
#pragma pop_macro("fopen")
#include <cstdlib>

// Use the same stream as common/randoverride.cpp without defining a CRT symbol.
int L4D2LegacyRand();
void L4D2IgnoreLegacySeed( unsigned int );
#define rand L4D2LegacyRand
#define srand L4D2IgnoreLegacySeed

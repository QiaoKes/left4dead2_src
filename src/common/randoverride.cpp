//========= Copyright 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose:
//
//=============================================================================//
#if !defined(_STATIC_LINKED) || defined(_SHARED_LIB)

#include "stdlib.h"
#include "vstdlib/random.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#ifdef GNUC
#define __cdecl 
#endif

#ifdef L4D2_DEDICATED_CRT
void L4D2IgnoreLegacySeed( unsigned int )
{
}

int L4D2LegacyRand()
{
	return RandomInt( 0, VALVE_RAND_MAX );
}
#else
void __cdecl srand(unsigned int)
{
}

int __cdecl rand()
{
	return RandomInt( 0, VALVE_RAND_MAX );
}
#endif

#endif // !_STATIC_LINKED || _SHARED_LIB

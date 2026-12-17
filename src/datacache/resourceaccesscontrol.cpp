//===== Copyright © 1996-2005, Valve Corporation, All rights reserved. ======//
//
// Purpose:
//
//===========================================================================//

#include "datacache/iresourceaccesscontrol.h"
#include "tier1/utlvector.h"
#include "tier1/utlstring.h"
#include "tier1/tier1.h"
#include "tier1/convar.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"


//-----------------------------------------------------------------------------
// NOTE: Necessary until we have all our resources wrangled.
//-----------------------------------------------------------------------------
static ConVar res_restrict_access( "res_restrict_access", "0" );


//-----------------------------------------------------------------------------
// Implementation class
//-----------------------------------------------------------------------------
class CResourceAccessControl : public CTier1AppSystem< IResourceAccessControl >
{
	typedef CTier1AppSystem< IResourceAccessControl > BaseClass;

	// Inherited from IAppSystem
public:
	virtual void Shutdown();

	// Inherited from IResourceAccessControl
public:
	virtual ResourceList_t CreateResourceList( const char *pDebugName );
	virtual void DestroyAllResourceLists( );
	virtual void AddResource( ResourceList_t hResourceList, ResourceType_t nType, const char *pResourceName );
	virtual void LimitAccess( ResourceList_t hResourceList );
	virtual bool IsAccessAllowed( ResourceType_t nType, const char *pResource );

	// Other public methods
public:
	CResourceAccessControl();

private:

	struct ResourceInfo_t
	{
		CUtlString m_DebugName;
		CUtlVector< CUtlString > m_Resources[RESOURCE_TYPE_COUNT]; 
	};

	void FixupResourceName( const char *pResourceName, char *pBuf, int nBufLen );

	CUtlVector< ResourceInfo_t > m_ResourceLists;
	unsigned m_nGeneration = 0;
	CThreadMutex m_Mutex;
};


//-----------------------------------------------------------------------------
// Singleton
//-----------------------------------------------------------------------------
CResourceAccessControl g_ResourceAccessControl;

EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CResourceAccessControl, IResourceAccessControl, 
	RESOURCE_ACCESS_CONTROL_INTERFACE_VERSION, g_ResourceAccessControl );


//-----------------------------------------------------------------------------
// Resource type names
//-----------------------------------------------------------------------------
static const char *s_pResourceTypeName[] = 
{
	"vgui panel",		// .res file
	"material",			// .vmt file
	"model",			// .mdl file
	"particle system",	// particle system
	"game sound",		// game sound
};


//-----------------------------------------------------------------------------
// Constructor, destructor
//-----------------------------------------------------------------------------
CResourceAccessControl::CResourceAccessControl() : BaseClass( false )
{
}


//-----------------------------------------------------------------------------
// Shutdown
//-----------------------------------------------------------------------------
void CResourceAccessControl::Shutdown()
{
	DestroyAllResourceLists();
	BaseClass::Shutdown();
}


//-----------------------------------------------------------------------------
// Each worker owns its restriction. Generation changes invalidate stale indices on map exit.
//-----------------------------------------------------------------------------
static thread_local int s_nAccessList = -1;
static thread_local unsigned s_nAccessGeneration = 0;


//-----------------------------------------------------------------------------
// Fixes up the asset name
//-----------------------------------------------------------------------------
void CResourceAccessControl::FixupResourceName( const char *pResourceName, char *pBuf, int nBufLen )
{
	Q_StripExtension( pResourceName, pBuf, nBufLen );
	Q_FixSlashes( pBuf, '/' );
	V_RemoveDotSlashes( pBuf, '/' );
}


//-----------------------------------------------------------------------------
// Creates a resource list
//-----------------------------------------------------------------------------
ResourceList_t CResourceAccessControl::CreateResourceList( const char *pDebugName )
{
	AUTO_LOCK( m_Mutex );
	int nIndex = m_ResourceLists.AddToTail();
	m_ResourceLists[nIndex].m_DebugName.Set( pDebugName );
	return (ResourceList_t)(intp)nIndex;
}

void CResourceAccessControl::DestroyAllResourceLists( )
{
	AUTO_LOCK( m_Mutex );
	++m_nGeneration;
	m_ResourceLists.Purge();
}

void CResourceAccessControl::AddResource( ResourceList_t hResourceList, ResourceType_t nType, const char *pResourceName )
{
	AUTO_LOCK( m_Mutex );
	int nIndex = (int)(intp)hResourceList;
	if ( !m_ResourceLists.IsValidIndex( nIndex ) )
		return;
	int nSubIndex = m_ResourceLists[nIndex].m_Resources[nType].AddToTail();

	char pBuf[MAX_PATH];
	FixupResourceName( pResourceName, pBuf, sizeof(pBuf) );
	m_ResourceLists[nIndex].m_Resources[nType][nSubIndex].Set( pBuf );
}

void CResourceAccessControl::LimitAccess( ResourceList_t hResourceList )
{
	if ( hResourceList == RESOURCE_LIST_INVALID )
	{
		s_nAccessList = -1;
		return;
	}
	if ( !res_restrict_access.GetInt() )
		return;

	{
		AUTO_LOCK( m_Mutex );
		if ( s_nAccessList < 0 || s_nAccessGeneration != m_nGeneration )
		{
			s_nAccessGeneration = m_nGeneration;
			s_nAccessList = (int)(intp)hResourceList;
			return;
		}
	}
	Warning( "Attempted to limit access while already limiting access!\n" );
}

bool CResourceAccessControl::IsAccessAllowed( ResourceType_t nType, const char *pResourceName )
{
	if ( s_nAccessList < 0 )
		return true;

	char pBuf[MAX_PATH];
	FixupResourceName( pResourceName, pBuf, sizeof(pBuf) );

	CUtlString debugName;
	{
		AUTO_LOCK( m_Mutex );
		if ( s_nAccessGeneration != m_nGeneration )
		{
			s_nAccessList = -1;
			return true;
		}
		if ( !m_ResourceLists.IsValidIndex( s_nAccessList ) )
			return false;
		const ResourceInfo_t &info = m_ResourceLists[s_nAccessList];
		const auto &list = info.m_Resources[nType];
		for ( int i = 0; i < list.Count(); ++i )
		{
			if ( !Q_stricmp( pBuf, list[i].Get() ) )
				return true;
		}
		debugName.Set( info.m_DebugName.Get() );
	}

	COMPILE_TIME_ASSERT( ARRAYSIZE( s_pResourceTypeName ) == RESOURCE_TYPE_COUNT );
	Warning( "Access to %s resource \"%s\" denied. Missing precache in %s?\n",
		s_pResourceTypeName[nType], pResourceName, debugName.Get() );

	return false;
}

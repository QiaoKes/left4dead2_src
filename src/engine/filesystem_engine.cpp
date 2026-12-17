//===== Copyright (c) 1996-2005, Valve Corporation, All rights reserved. ======//
//
// Purpose: 
//
// $NoKeywords: $
//===========================================================================//

#if defined( _WIN32 ) && !defined( _X360 )
#undef PROTECTED_THINGS_ENABLE
#include <windows.h>
#endif
#include "readonly_addons.h"
#include "addon_refresh.h"
#include <map>
#include <set>
#include <string>
#include <vector>
#include "tier1/checksum_crc.h"
#include "materialsystem/itexture.h"
#include "quakedef.h" // for max_ospath
#include <stdlib.h>
#include <assert.h>
#include <malloc.h>
#include "filesystem.h"
#include "bitmap/tgawriter.h"
#include <tier2/tier2.h>
#include "filesystem_init.h"
#include "keyvalues.h"
#include "server.h"
#include "host.h"
#include "sound.h"
#include "snd_audio_source.h"
#include "client.h"
#include "server.h"
#include "fmtstr.h"
#include "matchmaking/imatchframework.h"
#include "matchmaking/left4dead/imatchext_l4d.h"

#if !defined( NO_STEAM )
#include "workshop.h"
#include "ugc_utils.h"
#include "tier0/icommandline.h"
#endif // !NO_STEAM

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#if !defined( NO_STEAM )

extern IWorkshop *workshop;

#endif // !NO_STEAM

#define ADDONLIST_FILENAME			"addonlist.txt"
#define ADDONS_DIRNAME				"addons"

IFileSystem *g_pFileSystem = NULL;

// This comes is in filesystem_init.cpp
extern KeyValues* ReadKeyValuesFile( const char *pFilename );

void fs_whitelist_spew_flags_changefn( IConVar *pConVar, const char *pOldValue, float flOldValue )
{
	if ( g_pFileSystem )
	{
		ConVarRef var( pConVar );
		g_pFileSystem->SetWhitelistSpewFlags( var.GetInt() );
	}
}

#if defined( _DEBUG )
ConVar fs_whitelist_spew_flags( "fs_whitelist_spew_flags", "0", 0,
	"Set whitelist spew flags to a combination of these values:\n"
	"   0x0001 - list files as they are added to the CRC tracker\n"
	"   0x0002 - show files the filesystem is telling the engine to reload\n"
	"   0x0004 - show files the filesystem is NOT telling the engine to reload",
	fs_whitelist_spew_flags_changefn );
#endif

CON_COMMAND( path, "Show the engine filesystem path." )
{
	if( g_pFileSystem )
	{
		g_pFileSystem->PrintSearchPaths();
	}
}

CON_COMMAND( fs_printopenfiles, "Show all files currently opened by the engine." )
{
	if( g_pFileSystem )
	{
		g_pFileSystem->PrintOpenedFiles();
	}
}

CON_COMMAND( fs_warning_level, "Set the filesystem warning level." )
{
	if( args.ArgC() != 2 )
	{
		Warning( "\"fs_warning_level n\" where n is one of:\n" );
		Warning( "\t0:\tFILESYSTEM_WARNING_QUIET\n" );
		Warning( "\t1:\tFILESYSTEM_WARNING_REPORTUNCLOSED\n" );
		Warning( "\t2:\tFILESYSTEM_WARNING_REPORTUSAGE\n" );
		Warning( "\t3:\tFILESYSTEM_WARNING_REPORTALLACCESSES\n" );
		Warning( "\t4:\tFILESYSTEM_WARNING_REPORTALLACCESSES_READ\n" );
		Warning( "\t5:\tFILESYSTEM_WARNING_REPORTALLACCESSES_READWRITE\n" );
		Warning( "\t6:\tFILESYSTEM_WARNING_REPORTALLACCESSES_ASYNC\n" );
		return;
	}

	int level = atoi( args[ 1 ] );
	switch( level )
	{
	case FILESYSTEM_WARNING_QUIET:
		Warning( "fs_warning_level = FILESYSTEM_WARNING_QUIET\n" );
		break;
	case FILESYSTEM_WARNING_REPORTUNCLOSED:
		Warning( "fs_warning_level = FILESYSTEM_WARNING_REPORTUNCLOSED\n" );
		break;
	case FILESYSTEM_WARNING_REPORTUSAGE:
		Warning( "fs_warning_level = FILESYSTEM_WARNING_REPORTUSAGE\n" );
		break;
	case FILESYSTEM_WARNING_REPORTALLACCESSES:
		Warning( "fs_warning_level = FILESYSTEM_WARNING_REPORTALLACCESSES\n" );
		break;
	case FILESYSTEM_WARNING_REPORTALLACCESSES_READ:
		Warning( "fs_warning_level = FILESYSTEM_WARNING_REPORTALLACCESSES_READ\n" );
		break;
	case FILESYSTEM_WARNING_REPORTALLACCESSES_READWRITE:
		Warning( "fs_warning_level = FILESYSTEM_WARNING_REPORTALLACCESSES_READWRITE\n" );
		break;
	case FILESYSTEM_WARNING_REPORTALLACCESSES_ASYNC:
		Warning( "fs_warning_level = FILESYSTEM_WARNING_REPORTALLACCESSES_ASYNC\n" );
		break;

	default:
		Warning( "fs_warning_level = UNKNOWN!!!!!!!\n" );
		return;
		break;
	}
	g_pFileSystem->SetWarningLevel( ( FileWarningLevel_t )level );
}


//-----------------------------------------------------------------------------
// Purpose: Wrap Sys_LoadModule() with a filesystem GetLocalCopy() call to
//			ensure have the file to load when running Steam.
//-----------------------------------------------------------------------------
CSysModule *FileSystem_LoadModule(const char *path)
{
	if ( g_pFileSystem )
		return g_pFileSystem->LoadModule( path );
	else
		return Sys_LoadModule(path);
}

//-----------------------------------------------------------------------------
// Purpose: Provided for symmetry sake with FileSystem_LoadModule()...
//-----------------------------------------------------------------------------
void FileSystem_UnloadModule(CSysModule *pModule)
{
	Sys_UnloadModule(pModule);
}


void FileSystem_SetWhitelistSpewFlags()
{
#if defined( _DEBUG )
	if ( !g_pFileSystem )
	{
		Assert( !"FileSystem_InitSpewFlags - no filesystem." );
		return;
	}
	
	g_pFileSystem->SetWhitelistSpewFlags( fs_whitelist_spew_flags.GetInt() );
#endif
}

CON_COMMAND( fs_syncdvddevcache, "Force the 360 to get updated files that are in your p4 changelist(s) from the host PC when running with -dvddev." )
{
	if( g_pFileSystem )
	{
		g_pFileSystem->SyncDvdDevCache();
	}
}

//---------------------------------------------------------------------------------------------------------------------
// Loads the optional addonlist.txt file which lives in the same location as gameinfo.txt and defines additional search
// paths for content add-ons to mods.
//---------------------------------------------------------------------------------------------------------------------
bool LoadAddonListFile( const char *pDirectoryName, KeyValues *&pAddons )
{
	char addoninfoFilename[MAX_PATH];

	V_snprintf( addoninfoFilename, sizeof( addoninfoFilename), "%s%s", pDirectoryName, ADDONLIST_FILENAME );
	pAddons = ReadKeyValuesFile( addoninfoFilename );
	if ( pAddons == NULL )
		return false;

	// The local enable list is authoritative while Steam is still enumerating.
	// Reconcile only after a successful subscription snapshot, never on missing details.
	return true;
}

//---------------------------------------------------------------------------------------------------------------------
// Copies any addons staged under <STEAMDIR>\steamapps\SourceMods\addons\<APPID> to the addons directory
//---------------------------------------------------------------------------------------------------------------------
static void CopyStagedAddons( IFileSystem *pFileSystem, const char *pModPath )
{
#if (defined( WIN32 ) && !defined( _X360 )  ) || defined( OSX )

#ifdef IS_WINDOWS_PC
	HKEY hKey;

	// Find the Steam installation path in the registry
	if ( ERROR_SUCCESS == RegOpenKeyEx( HKEY_CURRENT_USER, "Software\\Valve\\Steam", 0, KEY_READ, &hKey) )
	{
		DWORD nReadLength = MAX_PATH;
		char szAddonInstallPath[MAX_PATH];

		if ( ERROR_SUCCESS == RegQueryValueEx( hKey, "SourceModInstallPath", NULL, NULL, (LPBYTE)szAddonInstallPath,  &nReadLength ) )
		{
#else
	{
		{
			char szAddonInstallPath[MAX_PATH];
			char *pszHomeDir = getenv("HOME");
			V_snprintf( szAddonInstallPath, sizeof(szAddonInstallPath), "%s/Library/Application Support/Steam/SteamApps/sourcemods", pszHomeDir );			
#endif
			char szAddonsWildcard[MAX_PATH];
			FileFindHandle_t findHandleDir;
			
			//
			// Loop through the .vpk files in the staged location 
			//
			CUtlVector< CUtlString > vecAddonVPKs;
			V_snprintf( szAddonsWildcard, sizeof( szAddonsWildcard ), "%s%c%s%c%i%c%s", szAddonInstallPath, CORRECT_PATH_SEPARATOR, ADDONS_DIRNAME, 
						CORRECT_PATH_SEPARATOR, GetSteamAppID(), CORRECT_PATH_SEPARATOR, "*.vpk" );
			const char *pFileName = pFileSystem->FindFirst( szAddonsWildcard, &findHandleDir );

			while ( pFileName )
			{	
				char szSrcVPKPath[MAX_PATH];

				V_snprintf( szSrcVPKPath, sizeof( szSrcVPKPath), "%s%c%s%c%i%c%s", szAddonInstallPath, CORRECT_PATH_SEPARATOR, ADDONS_DIRNAME, 
							CORRECT_PATH_SEPARATOR, GetSteamAppID(), CORRECT_PATH_SEPARATOR, pFileName);
				vecAddonVPKs.AddToTail( CUtlString( szSrcVPKPath ) );
				pFileName = pFileSystem->FindNext( findHandleDir );
			}

			pFileSystem->FindClose( findHandleDir );

			//
			// Copy each of the VPKs to the addons directory
			//
			FOR_EACH_VEC( vecAddonVPKs, i )
			{
				char szDestPath[MAX_PATH];

				V_snprintf( szDestPath, sizeof( szDestPath ),"%s%s%c%s", pModPath, ADDONS_DIRNAME, CORRECT_PATH_SEPARATOR, V_UnqualifiedFileName( vecAddonVPKs[i] ) );
				pFileSystem->RemoveFile( szDestPath );
				pFileSystem->RenameFile( vecAddonVPKs[i], szDestPath );
			}
		}

#ifdef IS_WINDOWS_PC
		RegCloseKey( hKey );
#endif
	}
#endif
}

#define WORKSHOP_PATH	"workshop"

//---------------------------------------------------------------------------------------------------------------------
// Deletes old workshop VPKs and JPGs from the disk if the user is no longer subscribed to them
//---------------------------------------------------------------------------------------------------------------------
static bool ConfirmedUnsubscribed( const char *filename )
{
#if !defined( NO_STEAM )
	if ( !sv.IsDedicated() && workshop && workshop->AddOnQueryComplete() )
	{
		const uint64_t id = ReadOnlyAddons::WorkshopID( filename );
		return id && !Workshop_IsSubscribedFile( id );
	}
#endif
	return false;
}

static void RemoveOldWorkshopFiles( IFileSystem *pFileSystem, const char *pModPath )
{
#if !defined( NO_STEAM )
	// We need valid metadata before we can deal with these files
	if ( sv.IsDedicated() || !workshop || !workshop->AddOnQueryComplete() )
		return;

	// Find all files in the Workshop directory and account for their existence
	char addonsWildcard[MAX_PATH];
	V_snprintf( addonsWildcard, sizeof( addonsWildcard ), "%s%s%c%s%c%s", pModPath, ADDONS_DIRNAME, CORRECT_PATH_SEPARATOR, WORKSHOP_PATH, CORRECT_PATH_SEPARATOR, "*.*" );

	FileFindHandle_t findHandleDir;
	const char *pFileName = pFileSystem->FindFirst( addonsWildcard, &findHandleDir );

	CUtlVector< CUtlString > vecFilesFound;
	while ( pFileName )
	{	
		// Ignore subdirectories, if present
		if ( pFileSystem->FindIsDirectory( findHandleDir ) || ( pFileName[0] == '.' ) )
		{
			pFileName = pFileSystem->FindNext( findHandleDir );
			continue;
		}

		// We only delete VPKs and JPGs -- we don't want to accidentally clear out something the user put there by mistake
		const char *lpszExt = V_GetFileExtension( pFileName );
		if ( lpszExt == NULL || ( V_stricmp( lpszExt, "JPG" ) && V_stricmp( lpszExt, "VPK" ) ) )
		{
			pFileName = pFileSystem->FindNext( findHandleDir );
			continue;
		}

		vecFilesFound.AddToTail( CUtlString( pFileName ) );
		pFileName = pFileSystem->FindNext( findHandleDir );
	}

	// Now delete unknown files
	char szFilename[MAX_PATH];
	for ( int i = 0; i < vecFilesFound.Count(); i++ )
	{
		V_snprintf( szFilename, sizeof( szFilename ), "%s%c%s%c%s", ADDONS_DIRNAME, CORRECT_PATH_SEPARATOR, WORKSHOP_PATH, CORRECT_PATH_SEPARATOR, vecFilesFound[i].String() );	
		if ( ConfirmedUnsubscribed( vecFilesFound[i].String() ) )
		{
			Msg("Deleting file %s\n", szFilename );
			pFileSystem->RemoveFile( CFmtStr( "%s%s", pModPath, szFilename ) );
		}
	}
#endif
}

//---------------------------------------------------------------------------------------------------------------------
// Reconciles the contents of the addonlist.txt file with the addon folders located under <MODPATH>/addons. If the 
// contains directory names that no longer exist they are removed. If there are directories present that are not in
// the file they are added. Added directories default to the disabled state in the file.
//---------------------------------------------------------------------------------------------------------------------
static KeyValues *ReconcileAddonListFile( IFileSystem *pFileSystem, const char *pModPath )
{
	bool changed = false;
	KeyValues *pAddonList = nullptr;

	// Load the existing addonlist.txt file 
	LoadAddonListFile( pModPath, pAddonList );

	// If there is no addonlist.txt then create an empty KeyValues
	if ( !pAddonList )
	{
		pAddonList = new KeyValues( "AddonList" );
	}

	// Get the list of subdirectories of addons
	char addonsWildcard[MAX_PATH];

	FileFindHandle_t findHandleDir;

	//
	// Loop through the .vpk files
	//
	CUtlVector< CUtlString > vecAddonVPKs;
	V_snprintf( addonsWildcard, sizeof( addonsWildcard ), "%s%s%c%s", pModPath, ADDONS_DIRNAME, CORRECT_PATH_SEPARATOR, "*.vpk" );
	const char *pFileName = pFileSystem->FindFirst( addonsWildcard, &findHandleDir );
	char szFixedFilename[MAX_PATH];
	
	while ( pFileName )
	{	
		// NOTE: We must force the backslash here regardless of platform because keyvalues interprets forward slashes in the key as a key->subkey directive -- jdw
		V_strncpy( szFixedFilename, pFileName, sizeof(szFixedFilename) );
		V_FixSlashes( szFixedFilename, '\\' );
		vecAddonVPKs.AddToTail( CUtlString( szFixedFilename ) );
		pFileName = pFileSystem->FindNext( findHandleDir );
	}

	pFileSystem->FindClose( findHandleDir );

	//
	// Loop through the loose directories
	//
	CUtlVector< CUtlString > vecAddonDirs;
	V_snprintf( addonsWildcard, sizeof( addonsWildcard ), "%s%s%c%s", pModPath, ADDONS_DIRNAME, CORRECT_PATH_SEPARATOR, "*.*" );
	pFileName = pFileSystem->FindFirst( addonsWildcard, &findHandleDir );

	while ( pFileName )
	{	
		// We only want directories that is not already represented by a .vpk and that contains a valid addoninfo.txt
		if ( pFileSystem->FindIsDirectory( findHandleDir ) && ( pFileName[0] != '.' ) )
		{
#if !defined( NO_STEAM ) 

			// Don't kick out Workshop directories
			if ( !V_stricmp( pFileName, WORKSHOP_PATH ) )
			{
				pFileName = pFileSystem->FindNext( findHandleDir );
				continue;
			}

#endif // !NO_STEAM

			char szVPKized[MAX_PATH];
			V_snprintf( szVPKized, sizeof( szVPKized ), "%s.vpk", pFileName );

			if ( !vecAddonVPKs.IsValidIndex( vecAddonVPKs.Find( CUtlString( szVPKized ) ) ) )
			{
				char addonsInfoFile[MAX_PATH];
				FileFindHandle_t findHandleConfig;

				// NOTE: We must force the backslash here regardless of platform because keyvalues interprets forward slashes in the key as a key->subkey directive -- jdw
				V_snprintf( addonsInfoFile, sizeof( addonsInfoFile ), "%s%s\\%s\\%s", pModPath, ADDONS_DIRNAME, pFileName, "addoninfo.txt" );

				if ( pFileSystem->FindFirst( addonsInfoFile, &findHandleConfig ) )
				{
					vecAddonDirs.AddToTail( CUtlString( pFileName ) ); 
				}

				pFileSystem->FindClose( findHandleConfig );
			}
		}
		pFileName = pFileSystem->FindNext( findHandleDir );
	}

	pFileSystem->FindClose( findHandleDir );

#if !defined( NO_STEAM ) 

	// Add Workshop files
	bool bWorkshopFileReady = ( workshop && workshop->AddOnQueryComplete() );
	if ( bWorkshopFileReady )
	{
		int numWorkshopAddOns = workshop->GetNumAddOnFiles();
		for ( int i = 0; i < numWorkshopAddOns; i++ )
		{
			PublishedFileId_t unFileID = workshop->GetAddOnByIndex( i );
			const PublishedFileInfo_t *pFileInfo = workshop->GetPublishedFileInfoByID( unFileID );
			if ( pFileInfo != NULL )
			{
				// If the file is done and downloaded, add it in
				if ( workshop->WorkshopManager()->GetUGCFileRequestStatus( pFileInfo->m_hFile ) == UGCFILEREQUEST_FINISHED )
				{
					// Add the filename into our list
					char szTargetFilename[MAX_PATH];
					// NOTE: We must force the backslash here regardless of platform because keyvalues interprets forward slashes in the key as a key->subkey directive -- jdw
					V_snprintf( szTargetFilename, sizeof(szTargetFilename), "workshop\\%llu.vpk", pFileInfo->m_nPublishedFileId );
					vecAddonVPKs.AddToTail( szTargetFilename );
				}
			}
		}
	}
	else if ( sv.IsDedicated() )
	{
		//
		// Loop through the .vpk files in the workshop directory
		//
		FileFindHandle_t hWorkshopFile;
		char workshopWildcard[MAX_PATH];
		V_snprintf( workshopWildcard, sizeof( workshopWildcard ), "%s%s%c%s%c%s", pModPath, ADDONS_DIRNAME, CORRECT_PATH_SEPARATOR, WORKSHOP_PATH, CORRECT_PATH_SEPARATOR, "*.vpk" );
		const char *pFileName = pFileSystem->FindFirst( workshopWildcard, &hWorkshopFile );

		while ( pFileName )
		{	
			// NOTE: We must force the backslash here regardless of platform because keyvalues interprets forward slashes in the key as a key->subkey directive -- jdw
			char szFixedFilename[MAX_PATH];
			V_snprintf( szFixedFilename, ARRAYSIZE( szFixedFilename ), "%s\\%s", WORKSHOP_PATH, pFileName );
			vecAddonVPKs.AddToTail( CUtlString( szFixedFilename ) );
			pFileName = pFileSystem->FindNext( hWorkshopFile );
		}

		pFileSystem->FindClose( hWorkshopFile );
	}

#endif // !NO_STEAM

	// Add missing, existing directories to the KeyValues
	FOR_EACH_VEC( vecAddonDirs, i )
	{
		// We found a directory that wasn't included in the file - add it
		if ( !pAddonList->FindKey( vecAddonDirs[i] ) )
		{
			pAddonList->SetInt( vecAddonDirs[i], 1 );
			changed = true;
		}
	}

	// Add missing, existing VPKs to the KeyValues
	FOR_EACH_VEC( vecAddonVPKs, i )
	{
		// We found a VPK that wasn't included in the file - add it
		if ( !pAddonList->FindKey( vecAddonVPKs[i] ) )
		{
			pAddonList->SetInt( vecAddonVPKs[i], 1 );
			changed = true;
		}
	}

#if !defined( NO_STEAM ) 
	char szWorkshopPath[MAX_PATH];
	V_snprintf( szWorkshopPath, sizeof(szWorkshopPath), "%s%c", WORKSHOP_PATH, CORRECT_PATH_SEPARATOR );
	int nDirectoryLength = V_strlen( szWorkshopPath );
#endif // !NO_STEAM

	// Remove any non-existent directories from the KeyValues
	CUtlVector<KeyValues*> vecDoomedSubkeys;	

	KeyValues* pIter = pAddonList->GetFirstSubKey();
	while( pIter )
	{
		if ( !vecAddonDirs.IsValidIndex( vecAddonDirs.Find( CUtlString( pIter->GetName() ) ) ) && 
			!vecAddonVPKs.IsValidIndex( vecAddonVPKs.Find( CUtlString( pIter->GetName() ) ) ) )
		{			
#if !defined( NO_STEAM ) 
			// Fix up our slashes
			char szAddonName[MAX_PATH];
			V_strncpy( szAddonName, pIter->GetName(), sizeof(szAddonName) );
			V_FixSlashes( szAddonName );
			
			// Determine what to do with a Workshop file at this point (depending on the state of our data)
			if ( V_strnicmp( szAddonName, szWorkshopPath, nDirectoryLength ) == 0 )
			{
				if ( bWorkshopFileReady && ConfirmedUnsubscribed( szAddonName + nDirectoryLength ) )
					vecDoomedSubkeys.AddToTail( pIter );
				else if ( sv.IsDedicated() )
				{
					// Dedicated servers can't query the workshop, just nuke it
					vecDoomedSubkeys.AddToTail( pIter );
				}
			}
			else
#endif // !NO_STEAM
			{
				vecDoomedSubkeys.AddToTail( pIter );
			}
		}

		pIter = pIter->GetNextKey();
	} 

	// Now actually delete the missing directories
	FOR_EACH_VEC( vecDoomedSubkeys, j )
	{
		pAddonList->RemoveSubKey( vecDoomedSubkeys[j] );
		vecDoomedSubkeys[j]->deleteThis();
	}

	// Keep the parsed list for mounting, avoiding a write/read round trip.
	if ( !changed && !vecDoomedSubkeys.Count() )
		return pAddonList;
	char addoninfoFilename[MAX_PATH];

	V_snprintf( addoninfoFilename, sizeof( addoninfoFilename), "%s%s", pModPath, ADDONLIST_FILENAME );

	if ( pAddonList->GetFirstSubKey() )
	{
		pAddonList->SaveToFile( pFileSystem, addoninfoFilename );	
	}
	else
	{
		if ( pFileSystem->FileExists( addoninfoFilename ) )
		{
			pFileSystem->RemoveFile( addoninfoFilename );
		}
	}

	return pAddonList;
}

//-----------------------------------------------------------------------------
// Purpose: A simple meta data object that can be used to know if the addon is a
//			pure content addon or one that contains a campaign (uses the missioninfo.txt)
//			If we want to add further addon filtering we can extend this object.
//-----------------------------------------------------------------------------
#define ADDON_CONTENT_OTHER		0
#define ADDON_CONTENT_CAMPAIGN	0x01
#define ADDON_CONTENT_MODE		0x02

struct SAddOnMetaData
{
	SAddOnMetaData( const char *pszName, const char *pszContentName = NULL, const uint iContentType = ADDON_CONTENT_OTHER ) : m_iContentType(iContentType)
	{
		m_AddOnName[0] = NULL;
		m_ContentName[0] = NULL;

		if ( pszName )
		{
			V_strncpy( m_AddOnName, pszName, ARRAYSIZE(m_AddOnName) );
		}

		if ( pszContentName )
		{
			V_strncpy( m_ContentName, pszContentName, ARRAYSIZE(m_ContentName) );
		}

		m_iContentType = iContentType;
	}

	SAddOnMetaData& operator=(const SAddOnMetaData &rhs)	
	{
		V_strncpy( m_AddOnName, rhs.m_AddOnName, ARRAYSIZE(m_AddOnName) );
		V_strncpy( m_ContentName, rhs.m_ContentName, ARRAYSIZE(m_ContentName) );
		m_iContentType = rhs.m_iContentType;
		return *this;
	}

	SAddOnMetaData( const SAddOnMetaData &rhs )
	{
		*this = rhs;
	}

	bool operator==(const SAddOnMetaData &rhs ) const
	{
		// Only compare content type and content name if rhs has those set.
		return	( rhs.m_iContentType != ADDON_CONTENT_OTHER ? m_iContentType == rhs.m_iContentType : true ) &&
				( rhs.m_ContentName[0] ? !V_strncmp( m_ContentName, rhs.m_ContentName, ARRAYSIZE(m_ContentName) ) : true ) &&
				( !V_strncmp( m_AddOnName, rhs.m_AddOnName, ARRAYSIZE(m_AddOnName) ) );
	}

	// Data members

	char	m_AddOnName[MAX_PATH];
	char	m_ContentName[128];
	uint	m_iContentType;
};

// The vector of the available (active, not "de-selected") mission, mode, and content addons
static CUtlVector< SAddOnMetaData >  s_vecAddonMetadata;

//-----------------------------------------------------------------------------
// Purpose: Add all addon vpks and search paths to the filesystem
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
// Purpose: Remove all addon vpks and search paths
//-----------------------------------------------------------------------------
static void FileSystem_RemoveAllAddonSearchPaths( const char *pModPath )
{
	char gameSearchPath[10*MAX_PATH];
	char addonSearchString[MAX_PATH];
	CUtlStringList gameSearchPathList;

	// Construct the search string for determining whether the search path component is an add-on
	V_snprintf( addonSearchString, sizeof( addonSearchString ), "%s%s", pModPath, ADDONS_DIRNAME );

	g_pFileSystem->GetSearchPath( "GAME", false, gameSearchPath, sizeof( gameSearchPath ) );
	V_SplitString(gameSearchPath, ";", gameSearchPathList );

	FOR_EACH_VEC( gameSearchPathList, i )
	{
		if ( V_stristr( gameSearchPathList[i], addonSearchString ) )
		{
			g_pFileSystem->RemoveSearchPath( gameSearchPathList[i], "GAME" );
		}
	}

	CUtlVector< CUtlString > loadedVPKs;
	g_pFileSystem->GetVPKFileNames( loadedVPKs );

	FOR_EACH_VEC( loadedVPKs, i )
	{
		if ( V_stristr( loadedVPKs[i], addonSearchString ) )
		{
			g_pFileSystem->RemoveVPKFile( loadedVPKs[i] );
		}
	}
}

//-----------------------------------------------------------------------------
static bool IsReadOnlyMount( const char *path );
static bool s_readOnlyRefreshCurrent = false;
static bool s_localMountsCurrent = false;
static ConVar addon_ui_generation( "addon_ui_generation", "0", FCVAR_HIDDEN );
static ConVar addon_mount_generation( "addon_mount_generation", "0", FCVAR_HIDDEN );
static void CollectAddonsOfType( const char *pSearchPattern, const uint eType )
{
	// Now we're going to gather addons of the particular type
	char szVPKCachePath[MAX_PATH];
	Q_snprintf( szVPKCachePath, sizeof( szVPKCachePath ), pSearchPattern );
	Q_FixSlashes( szVPKCachePath );

	CUtlVector< CUtlString >  vpkMapFiles;
	g_pFileSystem->FindFileAbsoluteList( vpkMapFiles, szVPKCachePath, "GAME" );

	FOR_EACH_VEC_BACK( vpkMapFiles, hh )
	{
		// Only want to track the addon files and not the base game ones
		if ( V_stristr( vpkMapFiles[hh], "addons" ) )
		{	
			// We want the file path to end with .vpk so we'll strip the last dir and trailing slash
			char szAddonPath[MAX_PATH];
			V_strncpy( szAddonPath, vpkMapFiles[hh], ARRAYSIZE(szAddonPath) );
			V_StripLastDir( szAddonPath, ARRAYSIZE(szAddonPath) ); // rip off the file extension
			V_StripLastDir( szAddonPath, ARRAYSIZE(szAddonPath) ); // rip off the directory
			V_StripTrailingSlash( szAddonPath );

			char szContentName[MAX_PATH];
			V_FileBase( vpkMapFiles[hh], szContentName, sizeof(szContentName) );

			if ( CommandLine()->FindParm( "-readonlyaddons" ) && !IsReadOnlyMount( szAddonPath ) )
				continue;

			SAddOnMetaData addonData( szAddonPath, szContentName, eType );
			int elemIdx = s_vecAddonMetadata.Find(addonData);
			if ( elemIdx == s_vecAddonMetadata.InvalidIndex() )
			{
				s_vecAddonMetadata.AddToTail( addonData );
			}
		}
	}
}

struct ResourceLocker 
{
	ResourceLocker()
	{
		g_pFileSystem->AsyncFinishAll();
		g_pFileSystem->AsyncSuspend();

		// Need to temporarily disable queued material system, then lock it
		m_QMS = Host_AllowQueuedMaterialSystem( false );
		m_MatLock = g_pMaterialSystem->Lock();
	}

	~ResourceLocker()
	{
		// Restore QMS
		materials->Unlock( m_MatLock );
		Host_AllowQueuedMaterialSystem( m_QMS );

		g_pFileSystem->AsyncResume();
	}

	bool			m_QMS;
	MaterialLock_t	m_MatLock;
};

static void ReloadAddonResources( unsigned mask = AddonRefresh::Full )
{
	// none of the below is needed on dedicated servers
#if !defined( SWDS )
	if ( mask & AddonRefresh::Audio )
	{
		if ( host_initialized ) GetBaseLocalClient().ClearSounds();
		wavedatacache->Flush();
		S_ReloadAudioCaches();
	}

	// Depending on the game mode we need to reload the rosetta
	extern IVEngineClient *engineClient;
	if ( ( mask & AddonRefresh::Interface ) && engineClient )
	{
		engineClient->ClientCmd_Unrestricted( "cl_engine_reload_rosetta" );
		engineClient->ClientCmd_Unrestricted( "hud_reloadscheme" );
	}

	// Let the clients reload their particle definitions
	extern IBaseClientDLL *g_ClientDLL;
	if ( ( mask & AddonRefresh::Particles ) && g_ClientDLL )
	{
		g_ClientDLL->ReloadClientParticleDefinitions();
	}
#endif

	// Reload the materials and models..
	if ( mask & AddonRefresh::Graphics )
	{
		g_pMaterialSystem->UncacheAllMaterials();
		modelloader->Studio_ReloadModels( IModelLoader::RELOAD_EVERYTHING );
	}
}

// Both game DLLs request the same menu mounts in PostInit. Install paths
// before mission discovery, then refresh caches once with both DLLs ready.
static bool s_startingAddons = false;
static bool s_startupRefresh = false;
static double s_startupBegan = 0;

void FileSystem_BeginAddonStartup()
{
	s_startingAddons = !sv.IsDedicated() && !CommandLine()->FindParm( "-localbaseline" );
	s_startupRefresh = false;
	s_startupBegan = Plat_FloatTime();
}

void FileSystem_EndAddonStartup()
{
	if ( !s_startingAddons ) return;
	s_startingAddons = false;
	const double start = Plat_FloatTime();
	if ( s_startupRefresh )
	{
		ResourceLocker lock;
		ReloadAddonResources();
	}
	Msg( "Addons: startup ready refresh=%.2f elapsed=%.2f ms\n",
		( Plat_FloatTime() - start ) * 1000, ( Plat_FloatTime() - s_startupBegan ) * 1000 );
}

// Based on the game type and mode, we need to change the ordering of the addon VPK files.
// In general, custom content comes first, then base game content, then custom campaigns.
// If we're playing a custom campaign, that gets moved before the base content and after the custom content.
// If this is a vanilla server, then all custom content is removed. Custom campaigns are still valid.
void FileSystem_ManageAddonsForActiveSession( bool bIsVanilla, const char *pMissionName, const char *pGameMode )
{
	const bool initialMenu = s_startingAddons && !bIsVanilla && !pMissionName && !pGameMode;
	if ( initialMenu && s_startupRefresh ) return;
	// Session restrictions can remove or reorder packages even with the same list.
	s_localMountsCurrent = false;
	s_readOnlyRefreshCurrent = false;
	if ( IsX360() || !g_pFileSystem )
		return;

	// If we don't have any active addons, then we can exit out now
	if ( s_vecAddonMetadata.Count() == 0 )
		return;

	// Arrange the addons into the correct search path order:
	// [ Custom content ]
	// [ Active custom mode ]
	// [ Active custom mission ]
	// [ Base Content ]
	// [ Inactive mission(s) ]
	// [ Inactive mode(s) ]

	// Excptions:
	// - On vanilla servers, custom content is removed.
	// - On clients, the inactive missions and modes are removed. (On dedicated servers, inactive missions and modes 
	// need to stay mounted for advertising purposes - tests show it may be reasonable to keep inactive content active on 
	// clients as well, but that would be a significant change from shipped behavior and currently the only advantage 
	// that offers is allowing a server operator to do a manual changelevel to a custom mission.)

	ResourceLocker crashPreventer;
	CUtlSymbolTable activeAddons;

	bool bActiveGame = pGameMode || pMissionName;

	bool bKeepActiveMissionAddon = pMissionName != NULL;
	bool bKeepActiveModeAddon = pGameMode != NULL;

	if ( bIsVanilla )
	{
		// Check if the campaign or mode are trying to override the built-in ones. That's not allowed on vanilla servers.
		if ( char const *szMissionIdx = StringAfterPrefix( pMissionName, L4D2_OFFICIAL_MISSION_SUBSTR ) )
		{
			const int idx = atoi( szMissionIdx );
			if ( idx >= L4D2_FIRST_OFFICIAL_MISSION_IDX && idx <= L4D2_LAST_OFFICIAL_MISSION_IDX )
			{
				bKeepActiveMissionAddon = false;
			}
		}

		KeyValues *pGameSettings = g_pMatchFramework->GetMatchNetworkMsgController()->GetActiveServerGameDetails( NULL );
		KeyValues::AutoDelete autodelete_pGameSettings( pGameSettings );
		if ( pGameSettings )
		{
			bool bAddon = pGameSettings->GetBool( "Game/ModeInfo/addon", false );
			if ( !bAddon )
			{
				bKeepActiveModeAddon = false;
			}
		}
	}

	if ( bActiveGame && ( bKeepActiveMissionAddon || bKeepActiveModeAddon ) )
	{
		// Find the vpk(s) that contain the active mission and mode and record their names
		FOR_EACH_VEC( s_vecAddonMetadata, metaIdx )
		{
			SAddOnMetaData &metaData = s_vecAddonMetadata[metaIdx];

			if ( bKeepActiveMissionAddon && metaData.m_iContentType == ADDON_CONTENT_CAMPAIGN )
			{
				if ( !V_stricmp( pMissionName, metaData.m_ContentName ) )
				{
					activeAddons.AddString( metaData.m_AddOnName );
				}
			}
			else if ( bKeepActiveModeAddon && metaData.m_iContentType == ADDON_CONTENT_MODE )
			{
				if ( !V_stricmp( pGameMode, metaData.m_ContentName ) )
				{
					activeAddons.AddString( metaData.m_AddOnName );
				}
			}
		}
	}

	// addon metadata is stored in the following order: campaigns, modes, content.
	FOR_EACH_VEC( s_vecAddonMetadata, metaIdx )
	{
		SAddOnMetaData &metaData = s_vecAddonMetadata[metaIdx];

		// Handle custom content
		if ( metaData.m_iContentType == ADDON_CONTENT_OTHER )
		{
			// Undone: Some users have developed content-only vpk's that are meant to run on dedicated servers, so allow them.
			if ( /*sv.IsDedicated() ||*/ bIsVanilla )
			{
				// No custom content on dedicated or vanilla servers
				g_pFileSystem->RemoveVPKFile( metaData.m_AddOnName );
			}
			else
			{
				g_pFileSystem->MoveOrAddVPKFile( metaData.m_AddOnName, PATH_ADD_TO_HEAD );
			}
		}
		else
		{
			if ( bActiveGame ) // We're loading into a game...
			{
				if ( activeAddons.Find( metaData.m_AddOnName ).IsValid() )
				{
					// This vpk contains the custom mode or mission that we're playing, so move it to the head
					g_pFileSystem->MoveOrAddVPKFile( metaData.m_AddOnName, PATH_ADD_TO_HEAD );
				}
				else
				{
					if ( sv.IsDedicated() )
					{
						// On dedicated servers we just move inactive missions and modes to the end of the search path.
						g_pFileSystem->MoveOrAddVPKFile( metaData.m_AddOnName, PATH_ADD_TO_TAIL );
					}
					else
					{
						// On clients, remove inactive missions and modes entirely
						g_pFileSystem->RemoveVPKFile( metaData.m_AddOnName );
					}
				}
			}
			else // We're loading the main menu
			{
				if ( metaData.m_iContentType == ADDON_CONTENT_CAMPAIGN )
				{
					// Undone: Move all custom campaigns to the end
					// Some campaign vpk's also contain custom menu layouts to expose new options.
					g_pFileSystem->MoveOrAddVPKFile( metaData.m_AddOnName, PATH_ADD_TO_HEAD );
				}
				else if ( metaData.m_iContentType == ADDON_CONTENT_MODE )
				{
					// Move modes ahead of base when game isn't active. Some mode packs include
					// custom menu skins to access the modes is various ways. This allows those
					// custom skins to appear correctly. 
					g_pFileSystem->MoveOrAddVPKFile( metaData.m_AddOnName, PATH_ADD_TO_HEAD );
				}
			}
		}
	}

	if ( initialMenu )
		s_startupRefresh = true;
	else
	{
		s_startupRefresh = false;
		ReloadAddonResources();
	}
}

// This list owns only the external VPK mounts. Never add the source as a MOD
// or GAME directory, and never pass it to the installer or Workshop cleanup.
static CUtlVector<CUtlString> s_readOnlyMounts;
static CUtlVector<ReadOnlyAddons::FileStamp> s_readOnlyStamps;

static ReadOnlyAddons::FileStamp ReadOnlyStamp( HANDLE handle )
{
	BY_HANDLE_FILE_INFORMATION id{};
	FILE_BASIC_INFO info{};
	if ( !GetFileInformationByHandle( handle, &id ) ||
		!GetFileInformationByHandleEx( handle, FileBasicInfo, &info, sizeof( info ) ) )
		return {};
	return { id.dwVolumeSerialNumber, ( uint64_t( id.nFileIndexHigh ) << 32 ) | id.nFileIndexLow,
		( uint64_t( id.nFileSizeHigh ) << 32 ) | id.nFileSizeLow,
		uint64_t( info.LastWriteTime.QuadPart ), uint64_t( info.ChangeTime.QuadPart ) };
}

static bool IsReadOnlyMount( const char *path )
{
	FOR_EACH_VEC( s_readOnlyMounts, i )
	{
		if ( !V_stricmp( s_readOnlyMounts[i], path ) )
			return true;
	}
	return false;
}

static void UnmountReadOnlyAddons()
{
	s_readOnlyRefreshCurrent = false;
	s_readOnlyStamps.Purge();
	FOR_EACH_VEC( s_readOnlyMounts, i )
		g_pFileSystem->RemoveVPKFile( s_readOnlyMounts[i] );
	s_readOnlyMounts.Purge();
}

static const char *MountCheckedVpk( const char *path, ReadOnlyAddons::FileStamp &stamp )
{
	if ( IsReadOnlyMount( path ) ) return "duplicate";
	if ( GetFileAttributesA( CFmtStr( "%s_dir.vpk", path ) ) != INVALID_FILE_ATTRIBUTES )
		return "ambiguous_store";

	// A writer in progress must finish before the next explicit refresh.
	HANDLE file = CreateFileA( path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
		FILE_ATTRIBUTE_NORMAL, NULL );
	if ( file == INVALID_HANDLE_VALUE )
	{
		const DWORD error = GetLastError();
		if ( error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ) return "missing";
		if ( error == ERROR_SHARING_VIOLATION ) return "busy";
		return "open_failed";
	}

	LARGE_INTEGER length;
	DWORD bytes;
	uint32_t header[3] = {};
	const char *error = "read_failed";
	if ( GetFileSizeEx( file, &length ) && ReadFile( file, header, sizeof( header ), &bytes, NULL ) )
		error = bytes != sizeof( header ) ? "short_header" : ReadOnlyAddons::CheckHeader( header, length.QuadPart );
	stamp = ReadOnlyStamp( file );
	if ( !error )
	{
		CUtlVector<char> tree;
		tree.SetCount( header[2] );
		if ( !ReadFile( file, tree.Base(), header[2], &bytes, NULL ) || bytes != header[2] )
			error = "read_failed";
		else if ( !ReadOnlyAddons::IsCompleteTree( { tree.Base(), bytes }, length.QuadPart - sizeof( header ) - bytes ) )
			error = "invalid_tree_or_payload";
		else
		{
			g_pFileSystem->AddVPKFile( path, PATH_ADD_TO_TAIL );
		}
	}
	CloseHandle( file );
	return error;
}

static bool ReadOnlyAddonList( char (&modPath)[MAX_PATH], KeyValues *list )
{
	const char *root = CommandLine()->ParmValue( "-readonlyaddons", "" );
	const DWORD length = GetFullPathNameA( root, sizeof( modPath ), modPath, NULL );
	if ( !root[0] || root[1] != ':' || ( root[2] != '/' && root[2] != '\\' ) ||
		!length || length + sizeof( ADDONLIST_FILENAME ) + 1 > sizeof( modPath ) )
	{
		Warning( "Addons: -readonlyaddons requires an absolute game directory.\n" );
		return false;
	}
	V_FixSlashes( modPath );
	V_AppendSlash( modPath, sizeof( modPath ) );
	char listPath[MAX_PATH];
	V_snprintf( listPath, sizeof( listPath ), "%s%s", modPath, ADDONLIST_FILENAME );
	HANDLE file = CreateFileA( listPath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
		FILE_ATTRIBUTE_NORMAL, NULL );
	if ( file == INVALID_HANDLE_VALUE )
	{
		Warning( "Addons: cannot open local list %s (Win32 %lu).\n", listPath, GetLastError() );
		return false;
	}
	// Snapshot the list before disturbing working mounts. Refuse partial reads
	// and leave space for the native KeyValues UTF-16 terminator.
	LARGE_INTEGER size;
	DWORD bytes = 0;
	CUtlVector<char> data;
	if ( GetFileSizeEx( file, &size ) && ReadOnlyAddons::ValidListSize( size.QuadPart ) )
	{
		data.SetCount( int( size.QuadPart ) + 2 );
		if ( !ReadFile( file, data.Base(), DWORD( size.QuadPart ), &bytes, NULL ) || bytes != size.QuadPart )
			bytes = 0;
	}
	CloseHandle( file );
	if ( !bytes ) return false;
	data[bytes] = data[bytes + 1] = 0;
	const char *text = data.Base();
	size_t expectedEntries = 0;
	if ( bytes >= 2 && !memcmp( text, "\xff\xfe", 2 ) )
	{
		if ( bytes % 2 || !ReadOnlyAddons::HasCompleteList( std::wstring_view(
			reinterpret_cast<const wchar_t *>( text + 2 ), ( bytes - 2 ) / 2 ), &expectedEntries ) ) return false;
	}
	else
	{
		if ( bytes >= 3 && !memcmp( text, "\xef\xbb\xbf", 3 ) ) { text += 3; bytes -= 3; }
		if ( !ReadOnlyAddons::HasCompleteList( std::string_view( text, bytes ), &expectedEntries ) ) return false;
	}
	if ( !list->LoadFromBuffer( listPath, text ) || V_stricmp( list->GetName(), "AddonList" ) ||
		list->GetNextKey() || list->GetFirstTrueSubKey() ) return false;
	size_t parsed = 0;
	for ( KeyValues *entry = list->GetFirstValue(); entry; entry = entry->GetNextValue() ) ++parsed;
	return parsed == expectedEntries;
}

static bool SameReadOnlyMounts( const char *modPath, KeyValues *list )
{
	if ( !s_readOnlyRefreshCurrent || !s_readOnlyMounts.Count() ||
		s_readOnlyMounts.Count() != s_readOnlyStamps.Count() ) return false;
	int index = 0;
	for ( KeyValues *entry = list->GetFirstValue(); entry; entry = entry->GetNextValue() )
	{
		if ( !entry->GetInt() ) continue;
		const char *name = entry->GetName();
		char path[MAX_PATH];
		if ( index >= s_readOnlyMounts.Count() || !ReadOnlyAddons::IsVpkName( name ) ||
			V_strlen( modPath ) + sizeof( "addons/" ) + V_strlen( name ) + sizeof( "_dir.vpk" ) > sizeof( path ) )
			return false;
		V_snprintf( path, sizeof( path ), "%s%s%c%s", modPath, ADDONS_DIRNAME, CORRECT_PATH_SEPARATOR, name );
		V_FixSlashes( path );
		if ( V_strcmp( path, s_readOnlyMounts[index] ) ||
			GetFileAttributesA( CFmtStr( "%s_dir.vpk", path ) ) != INVALID_FILE_ATTRIBUTES ) return false;
		HANDLE file = CreateFileA( path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL );
		if ( file == INVALID_HANDLE_VALUE ) return false;
		const bool same = s_readOnlyStamps[index++].Matches( ReadOnlyStamp( file ) );
		CloseHandle( file );
		if ( !same ) return false;
	}
	return index == s_readOnlyMounts.Count();
}

static void MountReadOnlyAddons( const char *modPath, KeyValues *list )
{
	int skipped = 0;
	for ( KeyValues *entry = list->GetFirstValue(); entry; entry = entry->GetNextValue() )
	{
		if ( !entry->GetInt() )
			continue;

		const char *name = entry->GetName();
		char path[MAX_PATH];
		// CPackedStore also probes <path>_dir.vpk. Refuse ambiguous sources.
		if ( !ReadOnlyAddons::IsVpkName( name ) ||
			V_strlen( modPath ) + sizeof( "addons/" ) + V_strlen( name ) + sizeof( "_dir.vpk" ) > sizeof( path ) )
		{
			Warning( "Addons: unsupported local entry %s.\n", name );
			++skipped;
			continue;
		}
		V_snprintf( path, sizeof( path ), "%s%s%c%s", modPath, ADDONS_DIRNAME, CORRECT_PATH_SEPARATOR, name );
		V_FixSlashes( path );
		ReadOnlyAddons::FileStamp stamp{};
		if ( const char *reason = MountCheckedVpk( path, stamp ) )
		{
			Warning( "Addons: skipped VPK reason=%s path=\"%s\"\n", reason, path );
			++skipped;
			continue;
		}
		s_readOnlyStamps.AddToTail( stamp );
		s_readOnlyMounts.AddToTail( CUtlString( path ) );
	}
	Msg( "Addons: read-only list %s%s, accepted=%d skipped=%d\n", modPath, ADDONLIST_FILENAME, s_readOnlyMounts.Count(), skipped );
}

//-----------------------------------------------------------------------------
// A successful background sync may change only Steam metadata. Keep the
// current mounts only when the order, file identities and loose trees agree.
struct LocalMount
{
	CUtlString path;
	ReadOnlyAddons::FileStamp stamp{};
	HANDLE changes = INVALID_HANDLE_VALUE;
	bool loose = false;
};
static CUtlVector<LocalMount> s_localMounts;

static void ClearLocalMounts()
{
	s_localMountsCurrent = false;
	FOR_EACH_VEC( s_localMounts, i )
		if ( s_localMounts[i].changes != INVALID_HANDLE_VALUE )
			FindCloseChangeNotification( s_localMounts[i].changes );
	s_localMounts.Purge();
}

static bool SameLocalMounts( const char *root, KeyValues *list )
{
	if ( !s_localMountsCurrent ) return false;
	int index = 0;
	for ( KeyValues *entry = list->GetFirstValue(); entry; entry = entry->GetNextValue() )
	{
		if ( !entry->GetInt() ) continue;
		if ( index >= s_localMounts.Count() ) return false;
		const auto &mount = s_localMounts[index++];
		CFmtStr path( "%saddons\\%s", root, entry->GetName() );
		if ( V_stricmp( mount.path.Get(), path ) ) return false;
		if ( mount.loose )
		{
			if ( mount.changes == INVALID_HANDLE_VALUE ||
				WaitForSingleObject( mount.changes, 0 ) != WAIT_TIMEOUT ) return false;
			continue;
		}
		HANDLE file = CreateFileA( path, FILE_READ_ATTRIBUTES, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL );
		if ( file == INVALID_HANDLE_VALUE ) return false;
		bool same = mount.stamp.Matches( ReadOnlyStamp( file ) );
		CloseHandle( file );
		if ( !same ) return false;
	}
	return index == s_localMounts.Count();
}

static void MountLocalAddons( const char *root, KeyValues *list )
{
	int packages = 0, loose = 0, skipped = 0;
	for ( KeyValues *entry = list->GetFirstValue(); entry; entry = entry->GetNextValue() )
	{
		if ( !entry->GetInt() ) continue;
		const char *name = entry->GetName();
		CFmtStr path( "%saddons\\%s", root, name );
		LocalMount &mount = s_localMounts[s_localMounts.AddToTail()];
		mount.path = path.Access();
		if ( ReadOnlyAddons::IsVpkName( name ) )
		{
			if ( const char *reason = MountCheckedVpk( path, mount.stamp ) )
			{
				Warning( "Addons: skipped %s (%s)\n", name, reason );
				++skipped;
				continue;
			}
			++packages;
		}
		else if ( !strpbrk( name, "\\/:" ) && name[0] != '.' )
		{
			mount.loose = true;
			mount.changes = FindFirstChangeNotificationA( path, TRUE, FILE_NOTIFY_CHANGE_FILE_NAME |
				FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE );
			g_pFileSystem->AddSearchPath( path, "GAME", PATH_ADD_TO_HEAD );
			++loose;
		}
		else ++skipped;
	}
	Msg( "Addons: local packages=%d loose=%d skipped=%d\n", packages, loose, skipped );
}

#if !defined( NO_STEAM )
struct PackageEntry
{
	unsigned category;
	uint32_t crc;
	std::string_view preload, payload;
};

struct PackageSnapshot
{
	std::vector<char> bytes;
	std::map<std::string, PackageEntry> files;
	bool Read( const char *path )
	{
		HANDLE file = CreateFileA( path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL );
		if ( file == INVALID_HANDLE_VALUE ) return false;
		uint32_t header[3];
		LARGE_INTEGER size;
		DWORD read;
		bool ok = GetFileSizeEx( file, &size ) && ReadFile( file, header, sizeof( header ), &read, NULL ) &&
			read == sizeof( header ) && !ReadOnlyAddons::CheckHeader( header, size.QuadPart );
		// Bound the per-frame comparison. Large archives retain the directory-only path.
		if ( ok )
		{
			bytes.resize( size.QuadPart <= 32 * 1024 * 1024 ? size.QuadPart - sizeof( header ) : header[2] );
			ok = ReadFile( file, bytes.data(), DWORD( bytes.size() ), &read, NULL ) && read == bytes.size();
		}
		CloseHandle( file );
		if ( !ok ) return false;
		const std::string_view data( bytes.data(), bytes.size() );
		bool valid = true;
		return ReadOnlyAddons::VisitEntries( data.substr( 0, header[2] ), size.QuadPart - 12 - header[2],
			[&]( auto ext, auto dir, auto stem, auto crc, auto preload, auto offset, auto length ) {
				if ( !valid ) return;
				unsigned category = AddonRefresh::Category( ext, dir, stem );
				if ( files.size() >= 65536 || dir.size()+stem.size()+ext.size() >= MAX_PATH )
				{
					valid = false;
					return;
				}
				std::string name;
				if ( dir != " " ) name.append( dir ).push_back( '/' );
				name.append( stem ).append( "." ).append( ext );
				if ( name.find_first_of( ":\\/" ) == 0 || name.find( ".." ) != name.npos ||
					name.find_first_of( "\\:" ) != name.npos ) { valid = false; return; }
				auto payload = bytes.size() == header[2] ? std::string_view{} : data.substr( header[2] + offset, length );
				valid = files.emplace( name, PackageEntry{ category, crc, preload, payload } ).second;
			} ) && valid;
	}
};

static void VerifyAddonRead( const std::string &name, const char *package, uint32_t expected, const char *phase )
{
	if ( !CommandLine()->FindParm( "-testworkshop" ) || !CommandLine()->FindParm( "-testscript" ) ) return;
	char *source = nullptr;
	auto file = g_pFileSystem->OpenEx( name.c_str(), "rb", 0, "GAME", &source );
	CRC32_t crc;
	CRC32_Init( &crc );
	if ( file )
	{
		char block[32768];
		int count;
		while ( ( count = g_pFileSystem->Read( block, sizeof( block ), file ) ) > 0 )
			CRC32_ProcessBuffer( &crc, block, count );
		g_pFileSystem->Close( file );
	}
	CRC32_Final( &crc );
	const bool winner = source && !V_strnicmp( source, package, V_strlen( package ) );
	Msg( "Addon read %s %s file=%s crc=%08x expected=%08x source=%s\n", phase,
		!file ? "missing" : !winner ? "shadowed" : crc == expected ? "pass" : "mismatch",
		name.c_str(), crc, expected, source ? source : "" );
	free( source );
}

// Replace only an already active content package. New subscriptions, changed
// order, campaigns and ambiguous sources fall back to full reconciliation.
static bool ReplaceContentAddons( const char *root, KeyValues *list )
{
	const int count = StagedWorkshopDownloadCount();
	if ( count <= 0 || !SameLocalMounts( root, list ) ) return false;
	CUtlVector<CUtlString> order;
	g_pFileSystem->GetVPKFileNames( order );
	struct Check { std::string name; int position; uint32_t crc; };
	std::vector<Check> checks;
	std::set<std::string> changed;
	std::map<int, int> mounts;
	unsigned mask = 0;

	// Classify the entire batch before unmounting anything. Only keep one
	// pair of payloads resident, even when several downloads finish together.
	for ( int index = 0; index < count; ++index )
	{
		const char *target = nullptr, *staged = nullptr;
		if ( !GetStagedWorkshopDownload( index, target, staged ) ) return false;
		int active = -1, position = -1;
		FOR_EACH_VEC( s_localMounts, i )
			if ( !s_localMounts[i].loose && !V_stricmp( target, s_localMounts[i].path.Get() ) ) active = i;
		FOR_EACH_VEC( order, i )
			if ( !V_stricmp( target, order[i].Get() ) ) position = i;
		if ( active < 0 || position < 0 || !mounts.emplace( position, active ).second ) return false;
		PackageSnapshot oldPack, newPack;
		if ( !oldPack.Read( order[position] ) || !newPack.Read( staged ) ) return false;
		for ( const auto &[name, old] : oldPack.files )
		{
			const auto it = newPack.files.find( name );
			if ( it != newPack.files.end() && old.crc == it->second.crc &&
				old.payload.data() && it->second.payload.data() &&
				old.preload == it->second.preload && old.payload == it->second.payload ) continue;
			if ( old.category == AddonRefresh::Full || ( it != newPack.files.end() && it->second.category == AddonRefresh::Full ) ) return false;
			changed.insert( name );
			mask |= old.category;
			if ( it != newPack.files.end() ) checks.push_back( { name, position, it->second.crc } );
			VerifyAddonRead( name, order[position], old.crc, "before" );
		}
		for ( const auto &[name, added] : newPack.files )
			if ( !oldPack.files.contains( name ) )
			{
				if ( added.category == AddonRefresh::Full ) return false;
				changed.insert( name );
				mask |= added.category;
				checks.push_back( { name, position, added.crc } );
			}

		if ( checks.size() > 65536 || changed.size() > 65536 ) return false;
	}

	ResourceLocker lock;
	for ( const auto &[position, active] : mounts )
		g_pFileSystem->RemoveVPKFile( order[position] );
	ApplyStagedWorkshopDownloads();
	for ( const auto &[position, active] : mounts )
		if ( MountCheckedVpk( order[position], s_localMounts[active].stamp ) ) return false;
	for ( int i = mounts.rbegin()->first; i >= 0; --i )
		g_pFileSystem->MoveOrAddVPKFile( order[i], PATH_ADD_TO_HEAD );
	CUtlVector<CUtlString> after;
	g_pFileSystem->GetVPKFileNames( after );
	if ( order.Count() != after.Count() ) return false;
	FOR_EACH_VEC( after, i )
		if ( V_stricmp( order[i], after[i] ) ) return false;
	for ( const auto &check : checks )
		VerifyAddonRead( check.name, order[check.position], check.crc, "after" );
	for ( const auto &name : changed )
	{
		if ( name.starts_with( "materials/" ) && name.ends_with( ".vtf" ) )
		{
			auto texture = name.substr( 10, name.size() - 14 );
			if ( g_pMaterialSystem->IsTextureLoaded( texture.c_str() ) )
			{
				auto *loaded = g_pMaterialSystem->FindTexture( texture.c_str(), "Other textures", false );
				if ( loaded && !loaded->IsError() ) loaded->Download();
			}
		}
	}
	// An indexed WAV/MP3 change does not replace sound.cache itself.
	// Stop references before discarding old wave data, then refresh the affected sources.
	if ( mask & AddonRefresh::Audio )
	{
		S_StopAllSounds( true );
		wavedatacache->Flush();
	}
	ReloadAddonResources( mask & ~AddonRefresh::Audio );
	for ( const auto &name : changed )
	{
		if ( name.starts_with( "sound/" ) && ( name.ends_with( ".wav" ) || name.ends_with( ".mp3" ) ) ) S_ReloadSound( name.c_str() + 6 );
	}
	Msg( "Addons: changed entries=%d\n", int( changed.size() ) );
	if ( mask & AddonRefresh::Interface ) addon_ui_generation.SetValue( addon_ui_generation.GetInt() + 1 );
	Msg( "Addons: incremental mask=%u packages=%d order=preserved\n", mask, count );
	return true;
}
#endif

static bool s_incrementalRefresh = false;

// Purpose: Unloads all addons, copies over any addons that have been downloaded
//			but aren't yet in the addons directory, then mounts all addons
//			in the correct order based on their contents
//-----------------------------------------------------------------------------
static void FileSystem_UpdateAddonSearchPaths( bool background = false )
{
	s_incrementalRefresh = false;
	const double start = Plat_FloatTime();
	if ( !g_pFileSystem || CommandLine()->FindParm( "-localbaseline" ) )
		return;

	char modPath[MAX_PATH];
	const bool readOnly = CommandLine()->FindParm( "-readonlyaddons" ) != 0;
	if ( readOnly )
	{
		KeyValues::AutoDelete list( "" );
		if ( !ReadOnlyAddonList( modPath, list ) )
		{
			Warning( "Addons: read-only refresh deferred, retained=%d\n", s_readOnlyMounts.Count() );
			return;
		}
		if ( SameReadOnlyMounts( modPath, list ) )
		{
			Msg( "Addons: read-only refresh reused=%d\n", s_readOnlyMounts.Count() );
			return;
		}
		const bool hadMounts = s_readOnlyMounts.Count() != 0;
		ResourceLocker lock;
		s_vecAddonMetadata.Purge();
		UnmountReadOnlyAddons();
		MountReadOnlyAddons( modPath, list );
		if ( !s_readOnlyMounts.Count() )
		{
			// With no metadata, session management will not refresh cached resources.
			if ( hadMounts )
				ReloadAddonResources();
			return;
		}
	}
	else
	{
		// Get the path to the mod dir
		g_pFileSystem->GetSearchPath( "MOD", false, modPath, sizeof( modPath ) );

		// It's possible that we have multiple MOD directories if there is DLC installed. If that's the case get the last one
		// in the semi-colon delimited list
		char *pSemi = V_strrchr( modPath, ';');
		if ( pSemi )
		{
			V_strncpy( modPath, ++pSemi, MAX_PATH );
		}

		bool staged = false;
#if !defined( NO_STEAM )
		staged = HasStagedWorkshopDownloads();
#endif
		KeyValues *list = nullptr;
		if ( background )
		{
			list = ReconcileAddonListFile( g_pFileSystem, modPath );
#if !defined( NO_STEAM )
			if ( staged && ReplaceContentAddons( modPath, list ) )
			{
				list->deleteThis();
				RemoveOldWorkshopFiles( g_pFileSystem, modPath );
				s_incrementalRefresh = true;
				addon_mount_generation.SetValue( addon_mount_generation.GetInt() + 1 );
				Msg( "Addons: incremental total=%.2f ms\n", ( Plat_FloatTime() - start ) * 1000 );
				return;
			}
#endif
			if ( !staged && SameLocalMounts( modPath, list ) )
			{
				list->deleteThis();
				RemoveOldWorkshopFiles( g_pFileSystem, modPath );
				Msg( "Addons: unchanged, kept mounts in %.2f ms\n", ( Plat_FloatTime() - start ) * 1000 );
				return;
			}
		}
		ClearLocalMounts();
		s_vecAddonMetadata.Purge();
		FileSystem_RemoveAllAddonSearchPaths( modPath );
#if !defined( NO_STEAM )
		if ( staged )
		{
			ApplyStagedWorkshopDownloads();
			if ( list ) list->deleteThis();
			list = nullptr;
		}
#endif
		if ( !background && !CommandLine()->FindParm( "-testworkshop" ) )
			CopyStagedAddons( g_pFileSystem, modPath );
		if ( !list ) list = ReconcileAddonListFile( g_pFileSystem, modPath );
		RemoveOldWorkshopFiles( g_pFileSystem, modPath );
		MountLocalAddons( modPath, list );
		list->deleteThis();
	}

	const double mapped = Plat_FloatTime();
	// Collect all addons which contain missions and modes
	CollectAddonsOfType( "missions/*.txt", ADDON_CONTENT_CAMPAIGN );
	CollectAddonsOfType( "modes/*.txt", ADDON_CONTENT_MODE );

	CUtlVector<CUtlString> loadedVPKs;
	g_pFileSystem->GetVPKFileNames( loadedVPKs );

	// Construct the search string for determining whether the search path component is an add-on
	char addonSearchString[MAX_PATH];
	V_snprintf( addonSearchString, sizeof( addonSearchString ), "%s%s", modPath, ADDONS_DIRNAME );

	// Collect remaining content-only addons
	FOR_EACH_VEC_BACK( loadedVPKs, i )
	{
		const char *pszAddonFullPath = loadedVPKs[i];
		if ( readOnly ? IsReadOnlyMount( pszAddonFullPath ) : V_stristr( pszAddonFullPath, addonSearchString ) != NULL )
		{
			SAddOnMetaData addonData( pszAddonFullPath );
			if ( s_vecAddonMetadata.Find( addonData ) == s_vecAddonMetadata.InvalidIndex() )
			{
				s_vecAddonMetadata.AddToTail( addonData );
			}
		}
	}

	const double indexed = Plat_FloatTime();
	const bool previouslyLoaded = addon_mount_generation.GetInt() > 0;
	FileSystem_ManageAddonsForActiveSession( false, NULL, NULL );
	if ( previouslyLoaded && !s_vecAddonMetadata.Count() )
		ReloadAddonResources();
	s_localMountsCurrent = !readOnly;
	addon_ui_generation.SetValue( addon_ui_generation.GetInt() + 1 );
	addon_mount_generation.SetValue( addon_mount_generation.GetInt() + 1 );
	Msg( "Addons: generation=%d mount=%.2f index=%.2f resources=%.2f total=%.2f ms\n",
		addon_mount_generation.GetInt(), ( mapped - start ) * 1000, ( indexed - mapped ) * 1000,
		( Plat_FloatTime() - indexed ) * 1000, ( Plat_FloatTime() - start ) * 1000 );
	if ( readOnly && s_vecAddonMetadata.Count() )
	{
		int mounted = 0;
		FOR_EACH_VEC( loadedVPKs, i )
			if ( IsReadOnlyMount( loadedVPKs[i] ) ) ++mounted;
		s_readOnlyRefreshCurrent = mounted == s_readOnlyMounts.Count();
	}
}

// Need to prevent players from running this command while connected to a game. They could cheat and change the order of the addons
// which can allow hacked content to be accessed.
CON_COMMAND_F( update_addon_paths, "Reloads the search paths for game addons.", 0 )
{
#ifndef DEDICATED
	if ( GetBaseLocalClient().IsConnected() )
		return;
#endif
	FileSystem_UpdateAddonSearchPaths();
}

CON_COMMAND_F( Test_AddonReady, "Record time to a main-menu command in an isolated Workshop test.", FCVAR_HIDDEN )
{
	if ( !CommandLine()->FindParm( "-testworkshop" ) || !CommandLine()->FindParm( "-testscript" ) ) return;
	Msg( "Addons: menu command after %.2f ms, generation=%d\n",
		( Plat_FloatTime() - s_startupBegan ) * 1000, addon_mount_generation.GetInt() );
}

CON_COMMAND_F( sync_addon_paths, "Apply completed Workshop changes from the main menu.", FCVAR_HIDDEN )
{
#ifndef DEDICATED
	if ( GetBaseLocalClient().IsConnected() || sv.IsActive() ) return;
#endif
	if ( CommandLine()->FindParm( "-readonlyaddons" ) || sv.IsDedicated() ) return;
	const int generation = addon_mount_generation.GetInt();
	FileSystem_UpdateAddonSearchPaths( true );
	if ( !s_incrementalRefresh && addon_mount_generation.GetInt() != generation )
	{
		if ( auto *reload = g_pCVar->FindCommand( "mission_reload" ) )
		{
			const char *argv[] = { "mission_reload" };
			reload->Dispatch( CCommand( 1, argv ) );
		}
	}
}

CON_COMMAND_F( unload_all_addons, "Unloads all addons and addon search paths.", 0 )
{
#ifndef DEDICATED
	if ( GetBaseLocalClient().IsConnected() )
		return;
#endif

	if ( CommandLine()->FindParm( "-readonlyaddons" ) )
	{
		if ( !s_readOnlyMounts.Count() )
			return;
		ResourceLocker lock;
		s_vecAddonMetadata.Purge();
		UnmountReadOnlyAddons();
		ReloadAddonResources();
		return;
	}

	// Get the path to the mod dir
	char modPath[MAX_PATH];
	g_pFileSystem->GetSearchPath( "MOD", false, modPath, sizeof( modPath ) );

	// It's possible that we have multiple MOD directories if there is DLC installed. If that's the case get the last one
	// in the semi-colon delimited list
	char *pSemi = V_strrchr( modPath, ';');
	if ( pSemi )
	{
		V_strncpy( modPath, ++pSemi, MAX_PATH );
	}

	ClearLocalMounts();
	FileSystem_RemoveAllAddonSearchPaths( modPath );
}

//-----------------------------------------------------------------------------
// Purpose: Displays the name of all loaded addons and the order they were loaded.
//-----------------------------------------------------------------------------
CON_COMMAND_F( show_addon_load_order, "Display's the load order for custom addon files.", FCVAR_RELEASE )
{
	CUtlVector<CUtlString> loadedVPKs;
	g_pFileSystem->GetVPKFileNames( loadedVPKs );

	if ( !loadedVPKs.Count() )
	{
		Msg( "No custom addon files are loaded!\n" );
	}

	FOR_EACH_VEC( loadedVPKs, hh )
	{
		Msg( "%s\n", loadedVPKs[hh].String() );
	}
}

//-----------------------------------------------------------------------------
// Purpose: Displays a list of missions, modes, and content and the addon in which each is contained.
//-----------------------------------------------------------------------------
CON_COMMAND_F( show_addon_metadata, "Display's the collected metadata for custom addon files.", FCVAR_RELEASE )
{
	if ( !s_vecAddonMetadata.Count() )
	{
		Msg( "No custom addon files are loaded!\n" );
	}

	FOR_EACH_VEC( s_vecAddonMetadata, i )
	{
		SAddOnMetaData &metadata = s_vecAddonMetadata[i];
		switch( metadata.m_iContentType )
		{
		case ADDON_CONTENT_OTHER:	
			Msg( "CONTENT: (%s)\n", metadata.m_AddOnName );	
			break;
		case ADDON_CONTENT_CAMPAIGN:	
			Msg( "MISSION: %s \t(%s)\n", metadata.m_ContentName, metadata.m_AddOnName ); 
			break;
		case ADDON_CONTENT_MODE:	
			Msg( "MODE: %s \t(%s)\n", metadata.m_ContentName, metadata.m_AddOnName ); 
			break;
		default: 
			break;
		}
	}
}

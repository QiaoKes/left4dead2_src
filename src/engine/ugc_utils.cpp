//========= Copyright © Valve Corporation, All rights reserved. ============//
//
// Utility helper functions for dealing with UGC files
//
//==========================================================================//

#if defined( _WIN32 ) && !defined( _X360 )
#undef PROTECTED_THINGS_ENABLE
#include <windows.h>
#endif
#include "ugc_utils.h"
#include "logging.h"
#include "globalvars_base.h"
#include "cdll_int.h"

#define FILEREQUEST_IO_STALL_DELAY	(15.0f * 0.1f) // Seconds

#if !defined( NO_STEAM )

#include "workshop.h"
#include "readonly_addons.h"
#include "ugc_download_checks.h"

extern IWorkshop *workshop;

namespace
{
struct PendingWorkshopUpdate
{
	PublishedFileId_t id;
	UGCHandle_t handle;
	int32 bytes;
	ReadOnlyAddons::FileStamp stamp;
	char temporary[MAX_PATH];
	char destination[MAX_PATH];
};
CUtlVector<PendingWorkshopUpdate> s_updates;

bool ModFilePath( const char *relative, char (&result)[MAX_PATH] )
{
	char roots[4096];
	const int needed = g_pFullFileSystem->GetSearchPath( "MOD", false, roots, sizeof( roots ) );
	if ( needed <= 0 || needed >= sizeof( roots ) )
		return false;
	const char *last = V_strrchr( roots, ';' );
	const char *root = last ? last + 1 : roots;
	if ( !V_IsAbsolutePath( root ) || V_strlen( root ) + V_strlen( relative ) + 2 > sizeof( result ) )
		return false;
	V_ComposeFileName( root, relative, result, sizeof( result ) );
	return true;
}

// A Workshop publisher can replace a ZIP with a real addon. Cache only the
// immutable Steam content handle, never an error or a subscription decision.
bool KnownZip( PublishedFileId_t id, UGCHandle_t handle, bool remember )
{
	char name[96], path[MAX_PATH];
	V_snprintf( name, sizeof( name ), "cache/workshop_zip_%llu.bin", id );
	if ( !ModFilePath( name, path ) ) return false;
	if ( remember ) g_pFullFileSystem->CreateDirHierarchy( "cache", "MOD" );
	auto file = g_pFullFileSystem->Open( path, remember ? "wb" : "rb" );
	if ( !file ) return false;
	UGCHandle_t stored = 0;
	if ( remember )
		g_pFullFileSystem->Write( &handle, sizeof( handle ), file );
	else if ( g_pFullFileSystem->Read( &stored, sizeof( stored ), file ) != sizeof( stored ) )
		stored = 0;
	g_pFullFileSystem->Close( file );
	return stored && stored == handle;
}

// Reopen the actual on-disk download before promotion. Short writes, incomplete
// directory trees and non-VPK archives must leave the last working copy alone.
bool CompleteAddon( const char *path, int32 bytes, bool *zip = nullptr )
{
	auto file = g_pFullFileSystem->Open( path, "rb" );
	if ( !file ) return false;
	uint32_t header[3]{};
	bool valid = g_pFullFileSystem->Size( file ) == bytes &&
		g_pFullFileSystem->Read( header, sizeof( header ), file ) == sizeof( header ) &&
		!ReadOnlyAddons::CheckHeader( header, bytes );
	if ( zip ) *zip = header[0] == 0x04034b50;
	if ( valid )
	{
		CUtlBuffer tree( 0, header[2] );
		valid = g_pFullFileSystem->Read( tree.Base(), header[2], file ) == header[2] &&
			ReadOnlyAddons::IsCompleteTree( { static_cast<const char *>( tree.Base() ), header[2] },
				bytes - sizeof( header ) - header[2] );
	}
	g_pFullFileSystem->Close( file );
	return valid;
}

#if defined( _WIN32 ) && !defined( _X360 )
// Reconstruct paths from trusted Steam IDs only. Anonymous partial writes never
// receive the ready name. Only an atomic rename publishes a completed package.
bool UpdatePaths( PendingWorkshopUpdate &update )
{
	char relative[96];
	V_snprintf( relative, sizeof( relative ), "addons\\workshop\\%llu.vpk", update.id );
	if ( !ModFilePath( relative, update.destination ) ) return false;
	V_snprintf( relative, sizeof( relative ), "addons\\workshop\\.ugc-%llu-%llu.ready", update.id, update.handle );
	return ModFilePath( relative, update.temporary );
}

ReadOnlyAddons::FileStamp StagedIdentity( const char *path )
{
	HANDLE file = CreateFileA( path, FILE_READ_ATTRIBUTES, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
		FILE_FLAG_OPEN_REPARSE_POINT, nullptr );
	if ( file == INVALID_HANDLE_VALUE ) return {};
	BY_HANDLE_FILE_INFORMATION info{};
	FILE_BASIC_INFO basic{};
	const bool valid = GetFileInformationByHandle( file, &info ) &&
		GetFileInformationByHandleEx( file, FileBasicInfo, &basic, sizeof( basic ) ) &&
		!( info.dwFileAttributes & ( FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT ) ) &&
		info.nNumberOfLinks == 1 && info.nFileSizeHigh == 0;
	CloseHandle( file );
	if ( !valid ) return {};
	return { info.dwVolumeSerialNumber, ( uint64_t( info.nFileIndexHigh ) << 32 ) | info.nFileIndexLow,
		info.nFileSizeLow, uint64_t( basic.LastWriteTime.QuadPart ), uint64_t( basic.ChangeTime.QuadPart ) };
}

bool QueueStaged( PendingWorkshopUpdate &update, bool recovering )
{
	if ( update.bytes <= 0 || !Workshop_IsSubscribedFile( update.id ) ) return false;
	update.stamp = StagedIdentity( update.temporary );
	if ( update.stamp.size != uint64_t( update.bytes ) || !update.stamp.Matches( update.stamp ) )
		return false;
	if ( recovering && !CompleteAddon( update.temporary, update.bytes ) ) return false;
	FOR_EACH_VEC( s_updates, i )
	{
		if ( s_updates[i].id != update.id ) continue;
		s_updates[i] = update;
		return true;
	}
	s_updates.AddToTail( update );
	return true;
}
#endif
}

void CancelStagedWorkshopDownload( PublishedFileId_t id )
{
#if defined( _WIN32 ) && !defined( _X360 )
	FOR_EACH_VEC_BACK( s_updates, index )
	{
		const auto &update = s_updates[index];
		if ( update.id != id ) continue;
		if ( update.stamp.Matches( StagedIdentity( update.temporary ) ) )
			DeleteFileA( update.temporary );
		s_updates.FastRemove( index );
	}
#endif
}

int StagedWorkshopDownloadCount()
{
	return s_updates.Count();
}

bool GetStagedWorkshopDownload( int index, const char *&destination, const char *&temporary )
{
	temporary = destination = nullptr;
	if ( !s_updates.IsValidIndex( index ) ) return false;
	destination = s_updates[index].destination;
	temporary = s_updates[index].temporary;
	return true;
}

bool HasStagedWorkshopDownloads()
{
	return s_updates.Count() != 0;
}

void ApplyStagedWorkshopDownloads()
{
#if defined( _WIN32 ) && !defined( _X360 )
	FOR_EACH_VEC_BACK( s_updates, index )
	{
		const auto &update = s_updates[index];
		const auto *info = workshop->GetPublishedFileInfoByID( update.id );
		const auto action = WorkshopDownload::Decide( workshop->AddOnQueryComplete(),
			Workshop_IsSubscribedFile( update.id ), info != nullptr, info ? info->m_hFile : 0, update.handle );
		if ( action == WorkshopDownload::Action::Wait ) continue;
		if ( !update.stamp.Matches( StagedIdentity( update.temporary ) ) )
			Warning( "[UGC] Staged package changed, keeping installed version %llu\n", update.id );
		else if ( action == WorkshopDownload::Action::Discard ||
			( info->m_nFileSize > 0 && update.bytes != info->m_nFileSize ) ||
			!CompleteAddon( update.temporary, update.bytes ) )
		{
			DeleteFileA( update.temporary );
			Warning( "[UGC] Discarding stale or invalid workshop update %llu\n", update.id );
		}
		else if ( !MoveFileExA( update.temporary, update.destination, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH ) )
		{
			Warning( "[UGC] Cannot install workshop update %llu (%lu), retaining previous version\n", update.id, GetLastError() );
			continue;
		}
		s_updates.FastRemove( index );
	}
#endif
}

Color g_WorkshopLogColor( 0, 255, 255, 255 );
BEGIN_DEFINE_LOGGING_CHANNEL( LOG_WORKSHOP, "Workshop", LCF_DO_NOT_ECHO, LS_MESSAGE, g_WorkshopLogColor );
ADD_LOGGING_CHANNEL_TAG( "UGCOperation" );
ADD_LOGGING_CHANNEL_TAG( "WorkshopOperation" );
END_DEFINE_LOGGING_CHANNEL();

#if !defined( SWDS )
extern IVEngineClient *engineClient;
#endif

//-----------------------------------------------------------------------------
// Purpose: Helper function for Steam's remote storage interface
//-----------------------------------------------------------------------------
ISteamRemoteStorage *GetISteamRemoteStorage()
{
#if !defined( SWDS )
	auto *context = engineClient ? engineClient->GetSteamAPIContext() : nullptr;
	return context ? context->SteamRemoteStorage() : nullptr;
#endif
	return NULL;
}

//-----------------------------------------------------------------------------
// Constructor
//-----------------------------------------------------------------------------
CUGCFileRequest::CUGCFileRequest( void ) :
	m_hCloudID( k_UGCHandleInvalid ),
	m_UGCStatus( UGCFILEREQUEST_READY ),
	m_AsyncControl( NULL ),
	m_flIOStartTime( 0 ),
	m_flDownloadProgress( 0.0f )
{
	// Start with these disabled
	m_szFileName[0] = '\0';
	m_szTargetDirectory[0] = '\0';
	m_szTargetFilename[0] = '\0';
	m_szErrorText[0] = '\0';

#ifdef FILEREQUEST_IO_STALL
	m_nIOStallType = FILEREQUEST_STALL_WRITE;
	m_flIOStallDuration = FILEREQUEST_IO_STALL_DELAY;	// seconds
#endif // FILEREQUEST_IO_STALL
}

//-----------------------------------------------------------------------------
// Destructor
//-----------------------------------------------------------------------------
CUGCFileRequest::~CUGCFileRequest( void )
{
	// Finish the file i/o
	if ( m_AsyncControl != NULL )
	{
		g_pFullFileSystem->AsyncFinish( m_AsyncControl );
		g_pFullFileSystem->AsyncRelease( m_AsyncControl );
		m_AsyncControl = NULL;
	}

#if defined( _WIN32 ) && !defined( _X360 )
	if ( m_temporary[0] ) DeleteFileA( m_temporary );
#endif
	// Clear our internal buffer
	m_bufContents.Clear();
}

//-----------------------------------------------------------------------------
// Purpose: Check if the file is in sync with the cloud
//-----------------------------------------------------------------------------
bool CUGCFileRequest::FileInSync( const char *lpszTargetDirectory, const char *lpszTargetFilename, uint32 timeUpdated )
{
	if ( lpszTargetFilename == NULL )
		return false;

#ifdef FILEREQUEST_IO_STALL
	return false;
#endif // FILEREQUEST_IO_STALL

	char szFilename[MAX_PATH];
	V_SafeComposeFilename( lpszTargetDirectory, lpszTargetFilename, szFilename, ARRAYSIZE(szFilename) );

	char local[MAX_PATH];
	if ( !ModFilePath( szFilename, local ) )
		return false;
#if defined( _WIN32 ) && !defined( _X360 )
	WIN32_FILE_ATTRIBUTE_DATA data;
	if ( !GetFileAttributesExA( local, GetFileExInfoStandard, &data ) ||
		( data.dwFileAttributes & ( FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT ) ) )
		return false;
	const uint64 written = ( uint64( data.ftLastWriteTime.dwHighDateTime ) << 32 ) | data.ftLastWriteTime.dwLowDateTime;
	const uint64 size = ( uint64( data.nFileSizeHigh ) << 32 ) | data.nFileSizeLow;
	return WorkshopDownload::CurrentFile( size, written, m_expectedSize, timeUpdated );
#else
	return g_pFullFileSystem->FileExists( local ) && ( !timeUpdated || g_pFullFileSystem->GetFileTime( local ) >= timeUpdated );
#endif
}

bool CUGCFileRequest::TryLocalDownload( UGCHandle_t handle, const char *directory, const char *filename, uint32 updated )
{
	if ( !FileInSync( directory, filename, updated ) )
	{
#if defined( _WIN32 ) && !defined( _X360 )
		PendingWorkshopUpdate update{ m_addonID, handle, m_expectedSize };
		if ( !m_addonID || !UpdatePaths( update ) || !QueueStaged( update, true ) )
			return false;
		Msg( "[UGC] Recovered pending update %llu (%d bytes)\n", m_addonID, m_expectedSize );
#else
		return false;
#endif
	}
	m_hCloudID = handle;
	if ( directory )
	{
		V_strncpy( m_szTargetDirectory, directory, sizeof( m_szTargetDirectory ) );
		V_FixSlashes( m_szTargetDirectory );
	}
	V_strncpy( m_szTargetFilename, filename, sizeof( m_szTargetFilename ) );
	m_flIOStartTime = Plat_FloatTime();
	MarkCompleteAndFree();
	return true;
}

//-----------------------------------------------------------------------------
// Purpose: Start a download by handle
//-----------------------------------------------------------------------------
UGCFileRequestStatus_t CUGCFileRequest::StartDownload(	UGCHandle_t hFileHandle, 
	const char *lpszTargetDirectory /*= NULL*/, 
	const char *lpszTargetFilename /*= NULL*/, 
	uint32 timeUpdated /*=0*/,
	bool bForceUpdate /*=false*/ )
{
	// Start with the assumption of failure
	m_UGCStatus = UGCFILEREQUEST_ERROR;

	// First, see if this file is already down on the disk (unless we're overriding the call)
	if ( !bForceUpdate && TryLocalDownload( hFileHandle, lpszTargetDirectory, lpszTargetFilename, timeUpdated ) )
		return m_UGCStatus;

#ifdef LOG_FILEREQUEST_PROGRESS
	Log_Msg( LOG_WORKSHOP, "[UGC] Beginning download of %s%c%s. (%f)\n", lpszTargetDirectory, CORRECT_PATH_SEPARATOR, lpszTargetFilename, Plat_FloatTime() );
#endif // LOG_FILEREQUEST_PROGRESS

	if ( m_addonID && !Workshop_IsSubscribedFile( m_addonID ) )
		return ThrowError( "Subscription removed" );
	if ( !bForceUpdate && m_addonID && KnownZip( m_addonID, hFileHandle, false ) )
		return ThrowError( "Skipped known ZIP content %llu", hFileHandle );

	// Start the download request
	uint32 nPriority = 0; // FIXME: For now, we always download at an equal priority
	auto *storage = GetISteamRemoteStorage();
	SteamAPICall_t hSteamAPICall = storage ? storage->UGCDownload( hFileHandle, nPriority ) : k_uAPICallInvalid;
	if ( hSteamAPICall != k_uAPICallInvalid )
	{
		m_callbackUGCDownload.Set( hSteamAPICall, this, &CUGCFileRequest::Steam_OnUGCDownload );
		// Mark download as in progress
		m_UGCStatus = UGCFILEREQUEST_DOWNLOADING;
		m_hCloudID = hFileHandle;
		m_received = 0;
		m_lastProgress = Plat_FloatTime();
		m_flIOStartTime = Plat_FloatTime();

		// Take a target directory for the file
		if ( lpszTargetDirectory != NULL )
		{
			V_strncpy( m_szTargetDirectory, lpszTargetDirectory, MAX_PATH );
			V_FixSlashes( m_szTargetDirectory );
		}

		// Take a target filename for the file
		if ( lpszTargetFilename != NULL )
		{
			V_strncpy( m_szTargetFilename,	lpszTargetFilename, MAX_PATH );
		}

#ifdef FILEREQUEST_IO_STALL
		m_flIOStallStart = Plat_FloatTime();
#endif // FILEREQUEST_IO_STALL

		// Start with an initialized value for our progress
		m_flDownloadProgress = 0.0f;

		// Done!
		return m_UGCStatus;
	}

	return RetryDownload( "Cannot start Steam download" );
}

//-----------------------------------------------------------------------------
// Purpose: Start an upload of a buffer by filename
//-----------------------------------------------------------------------------

UGCFileRequestStatus_t CUGCFileRequest::StartUpload( CUtlBuffer &buffer, const char *lpszFilename )
{
	// Start with the assumption of failure
	m_UGCStatus = UGCFILEREQUEST_ERROR;

#ifdef LOG_FILEREQUEST_PROGRESS
	Log_Msg( LOG_WORKSHOP, "[UGC] Saving %s to user cloud. (%f)\n", lpszFilename, Plat_FloatTime() );
#endif // LOG_FILEREQUEST_PROGRESS

	// Write the local copy of the file
	ISteamRemoteStorage *pRemoteStorage = GetISteamRemoteStorage();
	if ( pRemoteStorage == NULL )
		return ThrowError( "[UGC] Failed to write file to cloud\n" );

	UGCFileWriteStreamHandle_t hWriteStream = pRemoteStorage->FileWriteStreamOpen( lpszFilename );
	if ( hWriteStream == k_UGCFileStreamHandleInvalid )
		return ThrowError( "[UGC] Failed to write file to cloud\n" );

	uint32 nBytesWritten = 0;
	uint32 nBytesToWrite = buffer.TellPut();
	while ( nBytesToWrite )
	{
		uint32 nChunkSize = MIN( nBytesToWrite, (100*1024*1024) ); // 100Mb limit
		if ( !pRemoteStorage->FileWriteStreamWriteChunk( hWriteStream, buffer.PeekGet(nBytesWritten), nChunkSize ) )
		{
			// NOTE: This won't be necessary in future updates
			pRemoteStorage->FileWriteStreamCancel( hWriteStream );
			return ThrowError( "[UGC] Failed to write file to cloud\n" );
		}

		// Decrement the amount of bytes remaining
		nBytesToWrite -= nChunkSize;
	}

	if ( !pRemoteStorage->FileWriteStreamClose( hWriteStream ) )
	{
		return ThrowError( "[UGC] Failed to write file to cloud\n" );
	}

#ifdef LOG_FILEREQUEST_PROGRESS
	Log_Msg( LOG_WORKSHOP, "[UGC] Sharing %s to user cloud. (%f)\n", lpszFilename, Plat_FloatTime() );
#endif // LOG_FILEREQUEST_PROGRESS

	// Now share the file (uploads it to the cloud)
	SteamAPICall_t hSteamAPICall = pRemoteStorage->FileShare( lpszFilename );
	m_callbackFileShare.Set( hSteamAPICall, this, &CUGCFileRequest::Steam_OnFileShare );

#ifdef FILEREQUEST_IO_STALL
	m_flIOStallStart = Plat_FloatTime();
#endif // FILEREQUEST_IO_STALL

	// Now, hold onto the filename
	V_ExtractFilePath( lpszFilename, m_szTargetDirectory, ARRAYSIZE( m_szTargetDirectory ) );
	V_StripTrailingSlash( m_szTargetDirectory );
	V_FixSlashes( m_szTargetDirectory );
	V_strncpy( m_szTargetFilename, V_UnqualifiedFileName( lpszFilename ), ARRAYSIZE( m_szTargetFilename ) );

	m_UGCStatus = UGCFILEREQUEST_UPLOADING;
	m_flIOStartTime = Plat_FloatTime();

	return m_UGCStatus;
}

//-----------------------------------------------------------------------------
// Purpose: FileShare complete for a file request
//-----------------------------------------------------------------------------
void CUGCFileRequest::Steam_OnFileShare( RemoteStorageFileShareResult_t *pResult, bool bError )
{
	char szFilename[MAX_PATH];
	GetFullPath( szFilename, ARRAYSIZE(szFilename) );
	
	if ( bError )
	{
		ThrowError( "[UGC] Upload of file %s to Steam cloud failed!\n", szFilename );
		return;
	}

#ifdef LOG_FILEREQUEST_PROGRESS
	Log_Msg( LOG_WORKSHOP, "[UGC] File %s shared to user cloud. UGC ID: %llu (%f)\n", szFilename, pResult->m_hFile, Plat_FloatTime() );
#endif // LOG_FILEREQUEST_PROGRESS

	// Save the return handle
	m_hCloudID = pResult->m_hFile;

	MarkCompleteAndFree();
}

//-----------------------------------------------------------------------------
// Purpose: UGDownload complete for a file request
//-----------------------------------------------------------------------------
UGCFileRequestStatus_t CUGCFileRequest::RetryDownload( const char *reason )
{
	m_callbackUGCDownload.Cancel();
	const unsigned delay = WorkshopDownload::RetryDelay( m_retryCount );
	if ( !delay || !m_addonID || !Workshop_IsSubscribedFile( m_addonID ) || m_AsyncControl )
		return ThrowError( "%s", reason );
	ThrowError( "%s", reason ); // release the previous write buffer and private temporary
	++m_retryCount;
	m_retryAt = Plat_FloatTime() + delay;
	Msg( "[UGC] %s for %llu, retry in %u seconds\n", reason, m_addonID, delay );
	return m_UGCStatus = UGCFILEREQUEST_READY;
}

void CUGCFileRequest::Steam_OnUGCDownload( RemoteStorageDownloadUGCResult_t *pResult, bool bError )
{
	if ( bError || !pResult || pResult->m_eResult != k_EResultOK || pResult->m_hFile != m_hCloudID )
	{
		if ( bError || !pResult || pResult->m_eResult == k_EResultNoConnection ||
			pResult->m_eResult == k_EResultFail || pResult->m_eResult == k_EResultBusy ||
			pResult->m_eResult == k_EResultTimeout || pResult->m_eResult == k_EResultServiceUnavailable )
			RetryDownload( "Steam download interrupted" );
		else
			ThrowError( "[UGC] Download of file %llu failed", m_hCloudID );
		return;
	}

	// Fetch file details
	AppId_t nAppID;
	char *pchName;
	int32 nFileSizeInBytes = -1;
	CSteamID steamIDOwner;
	ISteamRemoteStorage *pRemoteStorage = GetISteamRemoteStorage();
	if ( !pRemoteStorage || !pRemoteStorage->GetUGCDetails( m_hCloudID, &nAppID, &pchName, &nFileSizeInBytes, &steamIDOwner ) || !pchName ||
		!WorkshopDownload::MatchingSizes( m_expectedSize, pResult->m_nSizeInBytes, nFileSizeInBytes ) )
	{
		ThrowError( "[UGC] Unable to retrieve cloud file %s (%llu) info from Steam\n", pResult->m_pchFileName, pResult->m_hFile );
		return;
	}

	if ( m_addonID && !Workshop_IsSubscribedFile( m_addonID ) )
	{
		ThrowError( "Subscription removed" );
		return;
	}
	m_downloadSize = nFileSizeInBytes;
	m_downloadOffset = 0;

	// Save our name
	V_strncpy( m_szFileName, pchName, sizeof(m_szFileName) );

	// Take this as our target if we haven't specified one
	if ( m_szTargetFilename[0] == '\0' )
	{		
		V_strncpy( m_szTargetFilename, V_UnqualifiedFileName( pchName ), sizeof(m_szTargetFilename) );
	}

#ifdef LOG_FILEREQUEST_PROGRESS
	Log_Msg( LOG_WORKSHOP, "[UGC] Read cloud file %s%c%s (%llu) (%f)\n", m_szTargetDirectory, CORRECT_PATH_SEPARATOR, m_szTargetFilename, m_hCloudID, Plat_FloatTime() );
#endif // LOG_FILEREQUEST_PROGRESS

	GetFullPath( m_destination, sizeof( m_destination ) );
#if defined( _WIN32 ) && !defined( _X360 )
	if ( m_addonID )
	{
		char relative[MAX_PATH], directory[MAX_PATH];
		V_snprintf( relative, sizeof( relative ), "addons\\workshop\\%llu.vpk", m_addonID );
		if ( !ModFilePath( relative, m_destination ) ||
			!V_ExtractFilePath( m_destination, directory, sizeof( directory ) ) ||
			V_strlen( directory ) > MAX_PATH - 14 )
		{
			ThrowError( "[UGC] Invalid Workshop path for %llu\n", m_addonID );
			return;
		}
		g_pFullFileSystem->CreateDirHierarchy( directory, "MOD" );
		if ( !GetTempFileNameA( directory, "ugc", 0, m_temporary ) )
		{
			m_temporary[0] = 0;
			ThrowError( "[UGC] Cannot stage Workshop file %llu\n", m_addonID );
			return;
		}
	}
	else
#endif
	if ( m_szTargetDirectory[0] )
		g_pFullFileSystem->CreateDirHierarchy( m_szTargetDirectory, "DEFAULT_WRITE_PATH" );

	WriteDownloadChunk();
}

// Bound both Steam reads on the main thread and the outstanding write buffer.
// Do not reuse the buffer until the previous async write has finished.
void CUGCFileRequest::WriteDownloadChunk()
{
	const int chunk = WorkshopDownload::NextRead( m_downloadSize, m_downloadOffset );
	m_bufContents.Clear();
	m_bufContents.EnsureCapacity( chunk );
	auto *storage = GetISteamRemoteStorage();
	const int read = storage ? storage->UGCRead( m_hCloudID, m_bufContents.Base(), chunk, m_downloadOffset ) : 0;
	if ( read <= 0 || read > chunk )
	{
		RetryDownload( "Steam read interrupted" );
		return;
	}
	const char *path = m_temporary[0] ? m_temporary : m_destination;
	if ( g_pFullFileSystem->AsyncWrite( path, m_bufContents.Base(), read, false, m_downloadOffset != 0, &m_AsyncControl ) < 0 )
	{
		ThrowError( "[UGC] Async write of downloaded file %s failed\n", path );
		return;
	}
	m_downloadOffset += read;
	m_UGCStatus = UGCFILEREQUEST_DOWNLOAD_WRITING;
}

bool CUGCFileRequest::FinishDownload()
{
	if ( !m_temporary[0] )
		return g_pFullFileSystem->Size( m_destination, "DEFAULT_WRITE_PATH" ) == m_downloadSize;
	bool zip = false;
	if ( !CompleteAddon( m_temporary, m_downloadSize, &zip ) )
	{
		if ( zip ) KnownZip( m_addonID, m_hCloudID, true );
		return false;
	}
#if defined( _WIN32 ) && !defined( _X360 )
	PendingWorkshopUpdate update{ m_addonID, m_hCloudID, m_downloadSize };
	if ( !Workshop_IsSubscribedFile( m_addonID ) || !UpdatePaths( update ) ||
		V_stricmp( m_destination, update.destination ) ||
		!MoveFileExA( m_temporary, update.temporary, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH ) )
		return false;
	m_temporary[0] = 0;
	return QueueStaged( update, false );
#else
	return false;
#endif
}

//-----------------------------------------------------------------------------
// Purpose: Poll for status and drive the process forward
//-----------------------------------------------------------------------------

UGCFileRequestStatus_t CUGCFileRequest::Update( void )
{
	switch ( m_UGCStatus )
	{
		// Handle the async write of the file to disc
	case UGCFILEREQUEST_DOWNLOAD_WRITING:
		{
#ifdef FILEREQUEST_IO_STALL
			if ( m_nIOStallType == FILEREQUEST_STALL_WRITE )
			{
				// If we're stalling, then pretend that we're going at a uniformly slow pace through the duration of the stall time
				const float flStallTime = Plat_FloatTime() - m_flIOStallStart;
				m_flDownloadProgress = RemapValClamped( flStallTime, 0, m_flIOStallDuration, 0.0f, 1.0f );
				
				if ( flStallTime < m_flIOStallDuration )
					return UGCFILEREQUEST_DOWNLOAD_WRITING;
			}
#endif // FILEREQUEST_IO_STALL

			// Monitor the async write progress and clean up after we're done
			if ( m_AsyncControl )
			{
				FSAsyncStatus_t status = g_pFullFileSystem->AsyncStatus( m_AsyncControl );
				if ( status == FSASYNC_STATUS_PENDING || status == FSASYNC_STATUS_INPROGRESS || status == FSASYNC_STATUS_UNSERVICED )
					return UGCFILEREQUEST_DOWNLOAD_WRITING;

				// Finish the write
				g_pFullFileSystem->AsyncFinish( m_AsyncControl );
				g_pFullFileSystem->AsyncRelease( m_AsyncControl );
				m_AsyncControl = NULL;
				if ( status != FSASYNC_OK )
					return ThrowError( "[UGC] Async file write failed (%d)\n", status );
				if ( m_downloadOffset < m_downloadSize )
				{
					WriteDownloadChunk();
					return m_UGCStatus;
				}
				if ( !FinishDownload() )
					return ThrowError( "[UGC] Invalid or incomplete download %s\n", m_destination );

#ifdef LOG_FILEREQUEST_PROGRESS
				Log_Msg( LOG_WORKSHOP, "[UGC] Async write completed for %s%c%s (%llu) (%f)\n", m_szTargetDirectory, CORRECT_PATH_SEPARATOR, m_szTargetFilename, m_hCloudID, Plat_FloatTime() );
#endif // LOG_FILEREQUEST_PROGRESS

				MarkCompleteAndFree();
				return m_UGCStatus;
			}

			// Somehow we lost the handle to our async status or got a spurious call in here!
			return ThrowError( "[UGC] Lost handle to async handle for downloaded file write!\n" );
		}
		break;

		// Handle starting up a download
	case UGCFILEREQUEST_READY:
	case UGCFILEREQUEST_UPLOADING:
		return m_UGCStatus;
		break;

	case UGCFILEREQUEST_FINISHED:
		// Progress is complete
		m_flDownloadProgress = 1.0f;
		return m_UGCStatus;
		break;

	case UGCFILEREQUEST_DOWNLOADING:
		{
#ifdef FILEREQUEST_IO_STALL
			// If we're stalling, then pretend that we're going at a uniformly slow pace through the duration of the stall time
			m_flDownloadProgress = RemapValClamped( ( Plat_FloatTime() - m_flIOStallStart ), 0, m_flIOStallDuration, 0.0f, 1.0f );
#else
			// Find the progress of our current download
			int32 nBytesDownloaded = 0, nBytesExpected = 0;
			auto *storage = GetISteamRemoteStorage();
			if ( storage && storage->GetUGCDownloadProgress( m_hCloudID, &nBytesDownloaded, &nBytesExpected ) && nBytesExpected > 0 )
			{
				// Store off our progress on this file
				m_flDownloadProgress = ((float)nBytesDownloaded/(float)nBytesExpected);
				if ( nBytesDownloaded > m_received )
				{
					m_received = nBytesDownloaded;
					m_lastProgress = Plat_FloatTime();
				}
			}
			if ( m_addonID && !Workshop_IsSubscribedFile( m_addonID ) )
			{
				m_callbackUGCDownload.Cancel();
				return ThrowError( "Subscription removed" );
			}
			if ( Plat_FloatTime() - m_lastProgress >= WorkshopDownload::StallSeconds )
				return RetryDownload( "Steam download stalled" );
#endif // FILEREQUEST_IO_STALL

			return m_UGCStatus;
		}
		break;

		// An error has occurred while trying to handle the user's request
	default:
	case UGCFILEREQUEST_ERROR:
		return UGCFILEREQUEST_ERROR;
		break;
	}
}

//-----------------------------------------------------------------------------
// Purpose: Get the local file name on disk, accounting for target directories and filenames
//-----------------------------------------------------------------------------
void CUGCFileRequest::GetFullPath( char *pDest, size_t strSize ) const
{
	V_SafeComposeFilename( GetDirectory(), GetFilename(), pDest, strSize );
}

//-----------------------------------------------------------------------------
// Purpose: Name on disk if not the same as in the cloud
//-----------------------------------------------------------------------------
const char *CUGCFileRequest::GetFilename( void ) const 
{ 
	return ( m_szTargetFilename[0] == '\0' ) ? m_szFileName : m_szTargetFilename; 
}

//-----------------------------------------------------------------------------
// Purpose: Get the local directory on disk, accounting for target directories
//-----------------------------------------------------------------------------
const char *CUGCFileRequest::GetDirectory( void ) const
{
	return ( m_szTargetDirectory[0] == '\0' ) ? NULL : m_szTargetDirectory;
}

//
// Marks the file request as complete and frees its internal buffers
//

void CUGCFileRequest::MarkCompleteAndFree( void ) 
{ 
	m_bufContents.Purge();
	m_flDownloadProgress = 1.0f;
	m_UGCStatus = UGCFILEREQUEST_FINISHED;

#ifdef LOG_FILEREQUEST_PROGRESS
	char szFilename[MAX_PATH];
	GetFullPath( szFilename, ARRAYSIZE(szFilename) );

	Log_Msg( LOG_WORKSHOP, "[UGC] File %s (%llu) finished all operations! (Duration: %f seconds)\n", szFilename, m_hCloudID, Plat_FloatTime()-m_flIOStartTime );
#endif // LOG_FILEREQUEST_PROGRESS
}

//
//  Sets the file request into an error state
//

UGCFileRequestStatus_t CUGCFileRequest::ThrowError( const char *lpszFormat, ... )
{
	va_list marker;
	va_start( marker, lpszFormat );
	Q_vsnprintf( m_szErrorText, sizeof( m_szErrorText ), lpszFormat, marker );
	va_end( marker );	

#ifdef LOG_FILEREQUEST_PROGRESS
	Log_Warning( LOG_WORKSHOP, "%s", m_szErrorText );
#endif // LOG_FILEREQUEST_PROGRESS

	if ( !m_AsyncControl )
	{
		m_bufContents.Purge();
#if defined( _WIN32 ) && !defined( _X360 )
		if ( m_temporary[0] )
		{
			DeleteFileA( m_temporary );
			m_temporary[0] = 0;
		}
#endif
	}
	m_UGCStatus = UGCFILEREQUEST_ERROR;

	return m_UGCStatus;
}

#endif // !NO_STEAM

//-----------------------------------------------------------------------------
// Purpose: Same as V_ComposeFilename but can deal with NULL pointers for the directory (meaning non-existant)
//-----------------------------------------------------------------------------
void V_SafeComposeFilename( const char *pPathIn, const char *pFilenameIn, char *pDest, size_t nDestSize )
{
	// If we've passed in a directory, then start with it
	if ( pPathIn != NULL )
	{
		V_strncpy( pDest, pPathIn, nDestSize );
		V_FixSlashes( pDest );
		V_AppendSlash( pDest, nDestSize );
	}
	else
	{
		// Make sure we're clear
		pDest[0] = '\0';
	}

	if ( pFilenameIn != NULL )
	{
		// Tack on the filename and fix slashes
		V_strncat( pDest, pFilenameIn, nDestSize, COPY_ALL_CHARACTERS );
		V_FixSlashes( pDest );
	}
}


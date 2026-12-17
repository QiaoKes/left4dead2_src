//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Manager for handling UGC file information requests
//
//========================================================================//

#include "ugc_file_info_manager.h"

#if !defined( NO_STEAM )

CWorkshopFileInfoManager::CWorkshopFileInfoManager( IWorkshopFileInfoManagerCallbackInterface *pCallbackInterface ) :
	m_bActiveVotingRequest( false ),
	m_pCallbackInterface( pCallbackInterface )
{
	m_mapPublishedFileInfoDepot.SetLessFunc( DefLessFunc( PublishedFileId_t ) );
}

static void FreePublishedTags( PublishedFileInfo_t &info )
{
	// V_SplitString uses AllocString (new char[]).
	FOR_EACH_VEC( info.m_vTags, i )
		delete[] info.m_vTags[i];
	info.m_vTags.Purge();
}

CWorkshopFileInfoManager::~CWorkshopFileInfoManager( void )
{
#if !defined( _GAMECONSOLE )
	for ( auto &slot : m_detailSlots )
	{
		slot.callback.Cancel();
		delete slot.request;
	}
#endif
	while ( m_vecPublishedFileInfoQueryList.Count() )
		delete m_vecPublishedFileInfoQueryList.RemoveAtHead();
	FOR_EACH_MAP( m_mapPublishedFileInfoDepot, i )
		FreePublishedTags( m_mapPublishedFileInfoDepot[i] );
}

//-----------------------------------------------------------------------------
// Purpose: Drive our requests forward
//-----------------------------------------------------------------------------
void CWorkshopFileInfoManager::Update( void )
{
	UpdatePublishedFileInfoQueries();
	UpdatePublishedFileVotingInfoQueries();
}

//-----------------------------------------------------------------------------
// Purpose: Adds a published file to the query 
// Return:	If true, the published file already exists and the data can be immediately queried for. Otherwise, the caller will need to wait
//-----------------------------------------------------------------------------
bool CWorkshopFileInfoManager::AddFileInfoQuery( CBasePublishedFileRequest *pRequest, bool bAllowUpdate /*= false*/ )
{
	Log_Msg( LOG_WORKSHOP, "[BaseModPanel] Added query for published file %llu\n", pRequest->GetTargetID() );

	// If they don't want redundant calls in the hopper, early out
	if ( bAllowUpdate == false && m_mapPublishedFileInfoDepot.Find( pRequest->GetTargetID() ) != m_mapPublishedFileInfoDepot.InvalidIndex() )
	{
		// FIXME: ICK!
		delete pRequest;
		return true;
	}

	// FIXME: How do we ensure we're not colliding with data already present?
	m_vecPublishedFileInfoQueryList.Insert( pRequest );
	
	return false;
}

#if !defined( _GAMECONSOLE )

//-----------------------------------------------------------------------------
// Purpose: Callbacks for retrieving information about a published file
//-----------------------------------------------------------------------------
void CWorkshopFileInfoManager::DetailSlot::Start( double now )
{
	++attempts;
	deadline = now + 10.0;
	ISteamRemoteStorage *storage = GetISteamRemoteStorage();
	const SteamAPICall_t call = storage ? storage->GetPublishedFileDetails( request->GetTargetID() ) : k_uAPICallInvalid;
	if ( call != k_uAPICallInvalid )
		callback.Set( call, this, &DetailSlot::OnResult );
	else
		OnResult( nullptr, true );
}

void CWorkshopFileInfoManager::DetailSlot::OnResult( RemoteStorageGetPublishedFileDetailsResult_t *details, bool ioError )
{
	if ( ioError || !details || ( details->m_eResult == k_EResultOK && details->m_nPublishedFileId != request->GetTargetID() ) )
		result.m_eResult = k_EResultFail;
	else
		result = *details;

	if ( attempts < 2 && ( result.m_eResult == k_EResultFail || result.m_eResult == k_EResultNoConnection ||
		result.m_eResult == k_EResultBusy || result.m_eResult == k_EResultTimeout ) )
	{
		deadline = Plat_FloatTime() + 1.0;
		return;
	}
	complete = true;
}

void CWorkshopFileInfoManager::PublishDetails( CBasePublishedFileRequest *request, RemoteStorageGetPublishedFileDetailsResult_t *pResult )
{
	const PublishedFileId_t id = request->GetTargetID();
	if ( pResult->m_eResult != k_EResultOK )
	{
		request->OnError( pResult->m_eResult );
		if ( m_pCallbackInterface ) m_pCallbackInterface->OnFileRequestError( id );
		delete request;
		return;
	}

	// We're going to either update a current copy of this information, or create a new entry
	int nIndex = m_mapPublishedFileInfoDepot.Find( pResult->m_nPublishedFileId );
	if ( nIndex != m_mapPublishedFileInfoDepot.InvalidIndex() )
	{
		Log_Msg( LOG_WORKSHOP, "[BaseModPanel] Updated file information for %llu\n", pResult->m_nPublishedFileId );

		m_mapPublishedFileInfoDepot[nIndex].m_eVisibility = pResult->m_eVisibility;
		m_mapPublishedFileInfoDepot[nIndex].m_hFile = pResult->m_hFile;
		m_mapPublishedFileInfoDepot[nIndex].m_hPreviewFile = pResult->m_hPreviewFile;
		m_mapPublishedFileInfoDepot[nIndex].m_rtimeCreated = pResult->m_rtimeCreated;
		m_mapPublishedFileInfoDepot[nIndex].m_rtimeUpdated = pResult->m_rtimeUpdated;
		m_mapPublishedFileInfoDepot[nIndex].m_ulSteamIDOwner = pResult->m_ulSteamIDOwner;
		m_mapPublishedFileInfoDepot[nIndex].m_bTagsTruncated = pResult->m_bTagsTruncated;
		memcpy( m_mapPublishedFileInfoDepot[nIndex].m_rgchTitle, pResult->m_rgchTitle, ARRAYSIZE( m_mapPublishedFileInfoDepot[nIndex].m_rgchTitle ) );
		memcpy( m_mapPublishedFileInfoDepot[nIndex].m_rgchDescription, pResult->m_rgchDescription, ARRAYSIZE( m_mapPublishedFileInfoDepot[nIndex].m_rgchDescription ) );
		memcpy( m_mapPublishedFileInfoDepot[nIndex].m_pchFileName, pResult->m_pchFileName, ARRAYSIZE( m_mapPublishedFileInfoDepot[nIndex].m_pchFileName ) );
		memcpy( m_mapPublishedFileInfoDepot[nIndex].m_rgchTags, pResult->m_rgchTags, ARRAYSIZE( m_mapPublishedFileInfoDepot[nIndex].m_rgchTags ) );
	}
	else
	{
		Log_Msg( LOG_WORKSHOP, "[BaseModPanel] Added file information for %llu\n", pResult->m_nPublishedFileId );

		// Package up the info block for insertion into our master depot
		PublishedFileInfo_t info( pResult->m_nPublishedFileId );
		info.m_eVisibility = pResult->m_eVisibility;
		info.m_hFile = pResult->m_hFile;
		info.m_hPreviewFile = pResult->m_hPreviewFile;
		info.m_rtimeCreated = pResult->m_rtimeCreated;
		info.m_rtimeUpdated = pResult->m_rtimeUpdated;
		info.m_ulSteamIDOwner = pResult->m_ulSteamIDOwner;
		info.m_bTagsTruncated = pResult->m_bTagsTruncated;
		memcpy( info.m_rgchTitle, pResult->m_rgchTitle, ARRAYSIZE( info.m_rgchTitle ) );
		memcpy( info.m_rgchDescription, pResult->m_rgchDescription, ARRAYSIZE( info.m_rgchDescription ) );
		memcpy( info.m_pchFileName, pResult->m_pchFileName, ARRAYSIZE( info.m_pchFileName ) );
		memcpy( info.m_rgchTags, pResult->m_rgchTags, ARRAYSIZE( info.m_rgchTags ) );

		// Add it into our master list
		nIndex = m_mapPublishedFileInfoDepot.Insert( pResult->m_nPublishedFileId, info );
	}

	m_mapPublishedFileInfoDepot[nIndex].m_nFileSize = pResult->m_nFileSize;
	m_mapPublishedFileInfoDepot[nIndex].m_nPreviewFileSize = pResult->m_nPreviewFileSize;

	//Store all the tags
	FreePublishedTags( m_mapPublishedFileInfoDepot[nIndex] );
	V_SplitString( m_mapPublishedFileInfoDepot[nIndex].m_rgchTags, ",", m_mapPublishedFileInfoDepot[nIndex].m_vTags );

	// Call our post-load operation
	request->OnLoaded( m_mapPublishedFileInfoDepot[nIndex] );

	if ( m_pCallbackInterface )
	{
		m_pCallbackInterface->OnFileRequestFinished( pResult->m_nPublishedFileId );
	}

	delete request;
}

//-----------------------------------------------------------------------------
// Purpose: Update our voting info queries
//-----------------------------------------------------------------------------
void CWorkshopFileInfoManager::Steam_OnGetPublishedItemVoteDetails( RemoteStorageGetPublishedItemVoteDetailsResult_t *pResult, bool bError )
{
	m_bActiveVotingRequest = false;
	if ( bError || !pResult || pResult->m_eResult != k_EResultOK ) return;
	const int index = m_mapPublishedFileInfoDepot.Find( pResult->m_unPublishedFileId );
	if ( index == m_mapPublishedFileInfoDepot.InvalidIndex() ) return;
	PublishedFileInfo_t *pInfo = &m_mapPublishedFileInfoDepot[index];

	// Update the data
	pInfo->m_bVotingDataValid = true;
	pInfo->m_flVotingScore = pResult->m_fScore;
	pInfo->m_unUpVotes = pResult->m_nVotesFor;
	pInfo->m_unDownVotes = pResult->m_nVotesAgainst;
	pInfo->m_unNumReports = pResult->m_nReports;
}

#endif // !_GAMECONSOLE

//-----------------------------------------------------------------------------
// Purpose: Move our information requests forward
//-----------------------------------------------------------------------------
void CWorkshopFileInfoManager::UpdatePublishedFileInfoQueries( void )
{
#if !defined( _GAMECONSOLE )
	const double now = Plat_FloatTime();
	for ( auto &slot : m_detailSlots )
	{
		if ( !slot.request || slot.complete || now < slot.deadline )
			continue;
		if ( slot.callback.IsActive() )
		{
			slot.callback.Cancel();
			slot.OnResult( nullptr, true );
		}
		else
			slot.Start( now );
	}

	// Publish in submission order to preserve addon ordering. Detach before
	// invoking external code, which may cancel another pending request.
	while ( m_detailOrder.Count() && m_detailOrder[0]->complete )
	{
		DetailSlot *slot = m_detailOrder[0];
		m_detailOrder.Remove( 0 );
		auto *request = slot->request;
		slot->request = nullptr;
		PublishDetails( request, &slot->result );
	}

	for ( auto &slot : m_detailSlots )
	{
		if ( !m_vecPublishedFileInfoQueryList.Count() ) break;
		if ( slot.request ) continue;
		slot.request = m_vecPublishedFileInfoQueryList.RemoveAtHead();
		slot.complete = false;
		slot.attempts = 0;
		m_detailOrder.AddToTail( &slot );
		slot.Start( now );
	}
#endif // !_GAMECONSOLE
}

//-----------------------------------------------------------------------------
// Purpose: Update our voting info queries
//-----------------------------------------------------------------------------
void CWorkshopFileInfoManager::UpdatePublishedFileVotingInfoQueries( void )
{
	// We must have work to do...
	if ( m_vecVotingInfoRequests.Count() == 0 )
		return;

#if !defined( _GAMECONSOLE )
	
	// If we have queries to service and none are in flight, start a new query
	if ( m_bActiveVotingRequest == false ) // FIXME: Need to only let one be active at a time
	{
		// Iterate over all our files until we hit one that's valid
		while ( m_vecVotingInfoRequests.Count() )
		{
			PublishedFileId_t nTargetID = m_vecVotingInfoRequests.RemoveAtHead();

			ISteamRemoteStorage *storage = GetISteamRemoteStorage();
			if ( !storage || !GetPublishedFileInfoByID( nTargetID ) ) continue;
			SteamAPICall_t hSteamAPICall = storage->GetPublishedItemVoteDetails( nTargetID );
			if ( hSteamAPICall == k_uAPICallInvalid )
			{
				//TODO: Handle the error case
				Log_Msg( LOG_WORKSHOP, "[CWorkshopFileInfoManager] Failed to query for voting details on published file: %llu\n", nTargetID );
				continue;
			}

			Log_Msg( LOG_WORKSHOP, "[CWorkshopFileInfoManager] Querying for voting details of published file: %llu\n", nTargetID );

			// Query for the details of this file and mark it as the active query
			// NOTE: Only only query may be active at any given time, so these requests are done serially
			m_callbackGetPublishedItemVoteDetails.Set( hSteamAPICall, this, &CWorkshopFileInfoManager::Steam_OnGetPublishedItemVoteDetails );
			m_bActiveVotingRequest = true;
			break;
		}
	}

#endif // !_GAMECONSOLE
}

//-----------------------------------------------------------------------------
// Purpose: Get published file information by its ID number
//-----------------------------------------------------------------------------
const PublishedFileInfo_t *CWorkshopFileInfoManager::GetPublishedFileInfoByID( PublishedFileId_t nID ) const
{
	int nIndex = m_mapPublishedFileInfoDepot.Find( nID );
	if ( nIndex == m_mapPublishedFileInfoDepot.InvalidIndex() )
		return NULL;

	return &(m_mapPublishedFileInfoDepot[nIndex]);
}

//-----------------------------------------------------------------------------
// Purpose: Requests voting information for a published file
// Return:	If true, the voting data already exists and can be immediately accessed. Otherwise, the caller will need to wait
//-----------------------------------------------------------------------------
bool CWorkshopFileInfoManager::AddFileVoteInfoRequest( const PublishedFileInfo_t *pInfo, bool bForceUpdate /*=false*/ )
{
	Assert( pInfo );
	if ( pInfo == NULL )
		return false;

	// If we're not forcing the update, check our current data first
	if ( bForceUpdate == false )
	{
		// We've already got this data
		if ( pInfo->HasVoteData() )
			return true;
	}

#if !defined( _GAMECONSOLE )	
		m_vecVotingInfoRequests.Insert( pInfo->m_nPublishedFileId );
#endif

	Log_Msg( LOG_WORKSHOP, "[BaseModPanel] Added voting info query for %llu\n", pInfo->m_nPublishedFileId );
	return false;
}

//-----------------------------------------------------------------------------
// Purpose: Remove a published file's information from our depot
//-----------------------------------------------------------------------------
bool CWorkshopFileInfoManager::RemovePublishedFileInfo( PublishedFileId_t nID )
{
	bool bFound = false;
#if !defined( _GAMECONSOLE )
	for ( auto &slot : m_detailSlots )
	{
		if ( !slot.request || slot.request->GetTargetID() != nID ) continue;
		slot.callback.Cancel();
		m_detailOrder.FindAndRemove( &slot );
		delete slot.request;
		slot.request = nullptr;
		bFound = true;
	}
#endif
	const int index = m_mapPublishedFileInfoDepot.Find( nID );
	if ( index != m_mapPublishedFileInfoDepot.InvalidIndex() )
	{
		FreePublishedTags( m_mapPublishedFileInfoDepot[index] );
		m_mapPublishedFileInfoDepot.RemoveAt( index );
		bFound = true;
	}

	// Delete it from our pending queries
	if ( m_vecPublishedFileInfoQueryList.Count() )
	{
		// FIXME: This is an abomination -- JDW

		// Move through the queue looking for our ID to delete
		CUtlQueue< CBasePublishedFileRequest * > tempQueue;
		CBasePublishedFileRequest *pRequest = NULL;
		while ( m_vecPublishedFileInfoQueryList.Count() )
		{
			pRequest = m_vecPublishedFileInfoQueryList.RemoveAtHead();

			if ( pRequest->GetTargetID() == nID )
			{
				// Nuke our target
				delete pRequest;
				bFound = true;
				continue;
			}
			
			tempQueue.Insert( pRequest );
		}

		// Clear our current queue (should be done already)
		m_vecPublishedFileInfoQueryList.RemoveAll();
		
		// Now add them all back -- and we cry
		while ( tempQueue.Count() )
		{
			m_vecPublishedFileInfoQueryList.Insert( tempQueue.RemoveAtHead() );
		}
	}

	return bFound;
}

#endif // !NO_STEAM

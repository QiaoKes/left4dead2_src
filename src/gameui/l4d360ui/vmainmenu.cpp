//========= Copyright � 1996-2008, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
//=====================================================================================//

#include "vmainmenu.h"
#include "gameui_interface.h"
#include "engineinterface.h"
#include "vfooterpanel.h"
#include "vhybridbutton.h"
#include "vflyoutmenu.h"
#include "vgenericconfirmation.h"
#include "vquickjoin.h"
#include "l4dbasepanel.h"
#include "uigamedata.h"
#include "vgamesettings.h"
#include "vsteamcloudconfirmation.h"
#include "l4d360ui/vblogpost.h"
#include "vaddonassociation.h"
#include "vaddons.h"

#include "vsignindialog.h"
#include "vguisystemmoduleloader.h"
#include "vattractscreen.h"
#include "../l4d360ui/gamemodes.h"

#include "vgui/ilocalize.h"
#include "vgui_controls/label.h"
#include "vgui_controls/button.h"
#include "vgui_controls/tooltip.h"
#include "vgui_controls/imagepanel.h"
#include "vgui_controls/image.h"

#include "steam/isteamremotestorage.h"
#include "materialsystem/materialsystem_config.h"

#include "vgui/isurface.h"
#include "tier0/icommandline.h"
#include "fmtstr.h"

#include "matchmaking/left4dead/imatchext_l4d.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace vgui;
using namespace L4D360UI;

//=============================================================================
static ConVar connect_lobby( "connect_lobby", "", FCVAR_HIDDEN, "Sets the lobby ID to connect to on start." );
static ConVar ui_old_options_menu( "ui_old_options_menu", "0", FCVAR_HIDDEN, "Brings up the old tabbed options dialog from Keyboard/Mouse when set to 1." );
static ConVar ui_play_online_browser( "ui_play_online_browser",
#if defined( _DEMO ) && !defined( _X360 )
									 "0",
									 FCVAR_NONE,
#else
									 "1",
									 FCVAR_RELEASE,
#endif
									 "Whether play online displays a browser or plain search dialog." );

void Demo_DisableButton( Button *pButton );
void OpenGammaDialog( VPANEL parent );

#if !defined( NO_STEAM )
extern IWorkshop *workshop;

class CLoadAddOnsAsyncOperation : public IMatchAsyncOperation
{
public:
	CLoadAddOnsAsyncOperation() : m_eState( AOS_RUNNING ) {}

public:
	virtual bool IsFinished() { return false; }
	virtual AsyncOperationState_t GetState() { return m_eState; }
	virtual uint64 GetResult() { return 0ull; }
	virtual void Abort();
	virtual void Release() { Assert( 0 ); } // we are a global object, cannot release

public:
	IMatchAsyncOperation * Prepare() { m_eState = AOS_RUNNING; return this; }

protected:
	AsyncOperationState_t m_eState;
}
g_LoadAddOnsAsyncOperation;

void CLoadAddOnsAsyncOperation::Abort()
{
	m_eState = AOS_ABORTING;

	// Tell the main menu to abort any pending addons
	MainMenu *pFrame = dynamic_cast<MainMenu *>(CL4DBasePanel::GetSingleton().GetWindow( WT_MAINMENU ));
	if ( pFrame )
	{
		// FIXME: Resolve
		// pFrame->CancelPendingAddOns();
	}

	CL4DBasePanel::GetSingleton().CloseAllWindows();
	CL4DBasePanel::GetSingleton().OpenFrontScreen();
}

#endif // !NO_STEAM

static ConVar ui_mainmenu_challenge( "ui_mainmenu_challenge", "mutation1", FCVAR_HIDDEN );

char const *GetCurrentCustomMode( char const *szTeam = "" )
{
	static char s_chChallengeBuffer[64];
	Q_snprintf( s_chChallengeBuffer, sizeof( s_chChallengeBuffer ), "%s%s", szTeam, ui_mainmenu_challenge.GetString() );
	return s_chChallengeBuffer;
}

//=============================================================================
MainMenu::MainMenu( Panel *parent, const char *panelName ):
	BaseClass( parent, panelName, true, true, false, false ),
	m_flNewBlogPostColorAnim( 0 ),
	m_uiNewBlogPostVersion( 0 )
{
	SetProportional( true );
	SetTitle( "", false );
	SetMoveable( false );
	SetSizeable( false );

	SetLowerGarnishEnabled( true );

	AddFrameListener( this );

	m_iQuickJoinHelpText = MMQJHT_NONE;

	SetDeleteSelfOnClose( true );

	g_pMatchFramework->GetEventsSubscription()->Subscribe( this );

#if !defined( NO_STEAM )
	m_bWaitingForAddOns = false; 
	m_strDeferredCommand.Clear();
	m_pImgAddonSpinner = NULL;
#endif // !NO_STEAM
}

//=============================================================================
MainMenu::~MainMenu()
{
	g_pMatchFramework->GetEventsSubscription()->Unsubscribe( this );

	RemoveFrameListener( this );
}

//=============================================================================
void MainMenu::MsgOnMutationModeSelected( int chapter, const char *campaign )
{
	OnCommand( CFmtStr( "ChangeMutation_%s", campaign ) );
}

//=============================================================================
const char *ResolveGameModeName( const char *pString )
{
	if ( !Q_stricmp( "challenge", pString ) )
	{
		pString = GetCurrentCustomMode();
	}
	else if ( !Q_stricmp( "teamchallenge", pString ) )
	{
		pString = GetCurrentCustomMode( "team" );
		if ( !g_pIMatchExtL4D->GetGameModeInfo( pString ) )
		{
			pString = GetCurrentCustomMode();
		}
	}
	return pString;
}

#if !defined( NO_STEAM )
//=============================================================================
void MainMenu::ForceAddonWaitScreen( const char *lpszCommand )
{
	// Wait screen options to cancel async process
	m_bWaitingForAddOns = true;
	m_strDeferredCommand = lpszCommand;	// FIXME: Resolve!
	KeyValues *pSettings = new KeyValues( "WaitScreen" );
	KeyValues::AutoDelete autodelete_pSettings( pSettings );
	pSettings->SetPtr( "Options/asyncoperation", g_LoadAddOnsAsyncOperation.Prepare() );
	CUIGameData::Get()->OpenWaitScreen( "#L4D360UI_ADDON_WAIT_FOR_DOWNLOAD", 0.0f, pSettings );	
}

#endif // !NO_STEAM

//=============================================================================
void MainMenu::OnCommand( const char *command )
{
	int iUserSlot = CL4DBasePanel::GetSingleton().GetLastActiveUserId();

	if ( UI_IsDebug() )
	{
		Msg("[L4DUI] Handling main menu command %s from user%d ctrlr%d\n",
			command, iUserSlot, XBX_GetUserId( iUserSlot ) );
	}

	bool bOpeningFlyout = false;

	if ( char const *szQuickMatch = StringAfterPrefix( command, "QuickMatch_" ) )
	{
		szQuickMatch = ResolveGameModeName( szQuickMatch );

		if ( CheckAndDisplayErrorIfNotLoggedIn() ||
			CUIGameData::Get()->CheckAndDisplayErrorIfNotSignedInToLive( this ) )
			return;

		KeyValues *pSettings = KeyValues::FromString(
			"Settings",
			" System { "
				" network LIVE "
			" } "
			" Game { "
				" mode = "
			" } "
			" Options { "
				" action quickmatch "
			" } "
			);
		KeyValues::AutoDelete autodelete( pSettings );

		pSettings->SetString( "Game/mode", szQuickMatch );

		// TCR: We need to respect the default difficulty
		if ( GameModeHasDifficulty( szQuickMatch ) )
			pSettings->SetString( "Game/difficulty", GameModeGetDefaultDifficulty( szQuickMatch ) );

		g_pMatchFramework->MatchSession( pSettings );
	}
	else if ( char const *szCustomMatch = StringAfterPrefix( command, "CustomMatch_" ) )
	{
		szCustomMatch = ResolveGameModeName( szCustomMatch );

		if ( CheckAndDisplayErrorIfNotLoggedIn() ||
			 CUIGameData::Get()->CheckAndDisplayErrorIfNotSignedInToLive( this ) )
			return;

		KeyValues *pSettings = KeyValues::FromString(
			"Settings",
			" System { "
				" network LIVE "
			" } "
			" Game { "
				" mode = "
			" } "
			" Options { "
				" action custommatch "
			" } "
			);
		KeyValues::AutoDelete autodelete( pSettings );

		pSettings->SetString( "Game/mode", szCustomMatch );

		CL4DBasePanel::GetSingleton().OpenWindow(
			ui_play_online_browser.GetBool() ? WT_FOUNDPUBLICGAMES : WT_GAMESETTINGS,
			this, true, pSettings );
	}
	else if ( char const *szFriendsMatch = StringAfterPrefix( command, "FriendsMatch_" ) )
	{
		szFriendsMatch = ResolveGameModeName( szFriendsMatch );

		if ( CheckAndDisplayErrorIfNotLoggedIn() )
			return;

		if ( StringHasPrefix( szFriendsMatch, "team" ) &&
			CUIGameData::Get()->CheckAndDisplayErrorIfNotSignedInToLive( this ) )
			// Team games require to be signed in to LIVE
			return;

		KeyValues *pSettings = KeyValues::FromString(
			"Settings",
			" Game { "
				" mode = "
			" } "
			);
		KeyValues::AutoDelete autodelete( pSettings );

		pSettings->SetString( "Game/mode", szFriendsMatch );

		if ( m_ActiveControl )
		{
			m_ActiveControl->NavigateFrom( );
		}
		CL4DBasePanel::GetSingleton().OpenWindow( WT_ALLGAMESEARCHRESULTS, this, true, pSettings );
	}	
	else if ( char const *szGroupServer = StringAfterPrefix( command, "GroupServer_" ) )
	{
		szGroupServer = ResolveGameModeName( szGroupServer );

		if ( CheckAndDisplayErrorIfNotLoggedIn() )
			return;

		KeyValues *pSettings = KeyValues::FromString(
			"Settings",
			" Game { "
				// " mode = "
			" } "
			" Options { "
				" action groupserver "
			" } "
			);
		KeyValues::AutoDelete autodelete( pSettings );

		if ( *szGroupServer )
			pSettings->SetString( "Game/mode", szGroupServer );

		if ( m_ActiveControl )
		{
			m_ActiveControl->NavigateFrom( );
		}
		CL4DBasePanel::GetSingleton().OpenWindow( WT_STEAMGROUPSERVERS, this, true, pSettings );
	}
	else if ( char const *szLeaderboards = StringAfterPrefix( command, "Leaderboards_" ) )
	{
		if ( CheckAndDisplayErrorIfNotLoggedIn() ||
			CUIGameData::Get()->CheckAndDisplayErrorIfOffline( this,
			"#L4D360UI_MainMenu_SurvivalLeaderboards_Tip_Disabled" ) )
			return;

		KeyValues *pSettings = KeyValues::FromString(
			"Settings",
			" Game { "
				" mode = "
			" } "
			);
		KeyValues::AutoDelete autodelete( pSettings );

		pSettings->SetString( "Game/mode", szLeaderboards );

		if ( m_ActiveControl )
		{
			m_ActiveControl->NavigateFrom( );
		}
		CL4DBasePanel::GetSingleton().OpenWindow( WT_LEADERBOARD, this, true, pSettings );
	}
	else if( !Q_strcmp( command, "VersusSoftLock" ) )
	{
		OnCommand( "FlmVersusFlyout" );
		return;
	}
	else if ( !Q_strcmp( command, "SurvivalCheck" ) )
	{
		OnCommand( "FlmSurvivalFlyout" );
		return;
	}
	else if ( char const *szSoloPlay = StringAfterPrefix( command, "SoloPlay_" ) )
	{
		KeyValues *kvGameMode = g_pIMatchExtL4D->GetGameModeInfo( ResolveGameModeName( szSoloPlay ) );
		if ( !kvGameMode )
			return;

#ifdef _X360
		if ( XBX_GetNumGameUsers() > 1 )
		{
			GenericConfirmation* confirmation = 
				static_cast< GenericConfirmation* >( CL4DBasePanel::GetSingleton().OpenWindow( WT_GENERICCONFIRMATION, this, false ) );

			GenericConfirmation::Data_t data;

			data.pWindowTitle = "#L4D360UI_MainMenu_SplitscreenDisableConf";
			CFmtStr sMsg( "#L4D360UI_MainMenu_PlayChallenge_ss_%s", kvGameMode->GetName() );
			data.pMessageText = sMsg;

			data.bOkButtonEnabled = true;
			data.pfnOkCallback = &AcceptSplitscreenDisableCallback;
			data.bCancelButtonEnabled = true;

			confirmation->SetUsageData(data);
			return;
		}
#endif
		KeyValues *pSettings = KeyValues::FromString(
			"Settings",
			" System { "
				" network offline "
			" } "
			" Game { "
				" mode = "
			" } "
			);
		KeyValues::AutoDelete autodelete( pSettings );
		pSettings->SetString( "Game/mode", kvGameMode->GetName() );

		// TCR: We need to respect the default difficulty
		if ( GameModeHasDifficulty( kvGameMode->GetName() ) )
			pSettings->SetString( "Game/difficulty", GameModeGetDefaultDifficulty( pSettings->GetString( "Game/mode" ) ) );

		g_pMatchFramework->CreateSession( pSettings );
	}
	else if ( !Q_stricmp( command, "PlayChallenge" ) )
	{

		KeyValues *kvGameMode = g_pIMatchExtL4D->GetGameModeInfo( GetCurrentCustomMode() );
		if ( !kvGameMode )
		{
			OnCommand( "ChooseChallengeMode" );
			return;
		}

		// Make sure that the user owns the DLC
		uint64 uiDlcRequiredMask = ( 1 << 1 );
		if ( !IsX360() )
			uiDlcRequiredMask = 0ull;
		if ( ( GetDlcInstalledMask() & uiDlcRequiredMask ) != uiDlcRequiredMask )
		{
			// Show them a confirmation prompt
			GenericConfirmation* confirmation = 
				static_cast<GenericConfirmation*>( CL4DBasePanel::GetSingleton().OpenWindow( WT_GENERICCONFIRMATION, this, false ) );

			CUIGameData::Get()->PrepareDlcRequiredMessageData( confirmation, "Join", 1 );
			return;
		}

		int numSlots = kvGameMode->GetInt( "maxplayers" );
		if ( numSlots <= 1 )
		{
			// Single player
			OnCommand( "FlmChallengeFlyout1" );
		}
		else if ( numSlots <= 4 )
		{
			// Coop mode
			OnCommand( "FlmChallengeFlyout4" );
		}
		else
		{
			// team-vs-team mode
			OnCommand( "FlmChallengeFlyout8" );
		}
		return;
	}
	else if ( !Q_strcmp( command, "ChooseChallengeMode" ) )
	{
		KeyValues *pSettings = KeyValues::FromString(
			"Settings",
			" Game { "
			" mode = "
			" } "
			);
		KeyValues::AutoDelete autodelete( pSettings );

		pSettings->SetString( "Game/mode", "holdout" );

		if ( m_ActiveControl )
		{
			m_ActiveControl->NavigateFrom( );
		}
		CL4DBasePanel::GetSingleton().OpenWindow( WT_SCRIPTEDMODES, this, true, pSettings );
	}
	else if ( !Q_strcmp( command, "ScavengeCheck" ) )
	{
		OnCommand( "FlmScavengeFlyout" );
		return;
	}
	else if ( !Q_strcmp( command, "SoloPlay" ) )
	{
		KeyValues *pSettings = KeyValues::FromString(
			"Settings",
			" System { "
				" network offline "
			" } "
			" Game { "
				" mode coop "
			" } "
			);
		KeyValues::AutoDelete autodelete( pSettings );

		// TCR: We need to respect the default difficulty
		pSettings->SetString( "Game/difficulty", GameModeGetDefaultDifficulty( pSettings->GetString( "Game/mode" ) ) );

		g_pMatchFramework->CreateSession( pSettings );
	}
	else if ( !Q_strcmp( command, "DeveloperCommentary" ) )
	{
#ifdef _X360
		if ( XBX_GetNumGameUsers() > 1 )
		{
			GenericConfirmation* confirmation = 
				static_cast< GenericConfirmation* >( CL4DBasePanel::GetSingleton().OpenWindow( WT_GENERICCONFIRMATION, this, false ) );

			GenericConfirmation::Data_t data;

			data.pWindowTitle = "#L4D360UI_MainMenu_SplitscreenDisableConf";
			data.pMessageText = "#L4D360UI_Extras_Commentary_ss_Msg";

			data.bOkButtonEnabled = true;
			data.pfnOkCallback = &AcceptSplitscreenDisableCallback;
			data.bCancelButtonEnabled = true;

			confirmation->SetUsageData(data);
			return;
		}
#endif
		// Explain the rules of commentary
		GenericConfirmation* confirmation = 
			static_cast< GenericConfirmation* >( CL4DBasePanel::GetSingleton().OpenWindow( WT_GENERICCONFIRMATION, this, false ) );

		GenericConfirmation::Data_t data;

		data.pWindowTitle = "#GAMEUI_CommentaryDialogTitle";
		data.pMessageText = "#L4D360UI_Commentary_Explanation";

		data.bOkButtonEnabled = true;
		data.pfnOkCallback = &AcceptCommentaryRulesCallback;
		data.bCancelButtonEnabled = true;

		confirmation->SetUsageData(data);
		NavigateFrom();
	}
	else if ( !Q_strcmp( command, "StatsAndAchievements" ) )
	{
		// If PC make sure that the Steam user is logged in
		if ( CheckAndDisplayErrorIfNotLoggedIn() )
			return;

#ifdef _X360
		// If 360 make sure that the user is not a guest
		if ( XBX_GetUserIsGuest( CL4DBasePanel::GetSingleton().GetLastActiveUserId() ) )
		{
			GenericConfirmation* confirmation = 
				static_cast<GenericConfirmation*>( CL4DBasePanel::GetSingleton().OpenWindow( WT_GENERICCONFIRMATION, this, false ) );
			GenericConfirmation::Data_t data;
			data.pWindowTitle = "#L4D360UI_MsgBx_AchievementsDisabled";
			data.pMessageText = "#L4D360UI_MsgBx_GuestsUnavailableToGuests";
			data.bOkButtonEnabled = true;
			confirmation->SetUsageData(data);

			return;
		}
#endif //_X360
		if ( m_ActiveControl )
		{
			m_ActiveControl->NavigateFrom( );
		}

		CL4DBasePanel::GetSingleton().OpenWindow( WT_ACHIEVEMENTS, this, true );
	}
	else if ( !Q_strcmp( command, "FlmExtrasFlyoutCheck" ) )
	{
		if ( IsX360() && CUIGameData::Get()->SignedInToLive() )
			OnCommand( "FlmExtrasFlyout_Live" );
		else
			OnCommand( "FlmExtrasFlyout_Simple" );
		return;
	}
	else if ( char const *szInviteType = StringAfterPrefix( command, "InviteUI_" ) )
	{
		if ( IsX360() )
		{
			CUIGameData::Get()->OpenInviteUI( szInviteType );
		}
		else
		{
			CUIGameData::Get()->ExecuteOverlayCommand( "LobbyInvite" );
		}
	}
	else if (!Q_strcmp(command, "Game"))
	{
		if ( m_ActiveControl )
		{
			m_ActiveControl->NavigateFrom( );
		}
		CL4DBasePanel::GetSingleton().OpenWindow(WT_GAMEOPTIONS, this, true );
	}
	else if (!Q_strcmp(command, "AudioVideo"))
	{
		if ( m_ActiveControl )
		{
			m_ActiveControl->NavigateFrom( );
		}
		CL4DBasePanel::GetSingleton().OpenWindow(WT_AUDIOVIDEO, this, true );
	}
	else if (!Q_strcmp(command, "Controller"))
	{
		if ( m_ActiveControl )
		{
			m_ActiveControl->NavigateFrom( );
		}
		CL4DBasePanel::GetSingleton().OpenWindow(WT_CONTROLLER, this, true );
	}
	else if (!Q_strcmp(command, "Storage"))
	{
#ifdef _X360
		if ( XBX_GetUserIsGuest( iUserSlot ) )
		{
			CL4DBasePanel::GetSingleton().PlayUISound( UISOUND_INVALID );
			return;
		}
#endif
		if ( m_ActiveControl )
		{
			m_ActiveControl->NavigateFrom( );
		}

		// Trigger storage device selector
		CUIGameData::Get()->SelectStorageDevice( new CChangeStorageDevice( XBX_GetUserId( iUserSlot ) ) );
	}
	else if (!Q_strcmp(command, "Credits"))
	{
#ifdef _X360
		if ( XBX_GetNumGameUsers() > 1 )
		{
			GenericConfirmation* confirmation = 
				static_cast< GenericConfirmation* >( CL4DBasePanel::GetSingleton().OpenWindow( WT_GENERICCONFIRMATION, this, false ) );

			GenericConfirmation::Data_t data;

			data.pWindowTitle = "#L4D360UI_MainMenu_SplitscreenDisableConf";
			data.pMessageText = "#L4D360UI_Extras_Credits_ss_Msg";

			data.bOkButtonEnabled = true;
			data.pfnOkCallback = &AcceptSplitscreenDisableCallback;
			data.bCancelButtonEnabled = true;

			confirmation->SetUsageData(data);
			return;
		}
#endif
		KeyValues *pSettings = KeyValues::FromString(
			"Settings",
			" System { "
				" network offline "
			" } "
			" Game { "
				" mode coop "
			" } "
			" Options { "
				" play credits "
			" } "
			);
		KeyValues::AutoDelete autodelete( pSettings );

		g_pMatchFramework->CreateSession( pSettings );

		// Automatically start the credits session, no configuration required
		if ( IMatchSession *pMatchSession = g_pMatchFramework->GetMatchSession() )
		{
			pMatchSession->Command( KeyValues::AutoDeleteInline( new KeyValues( "Start" ) ) );
		}
	}
	else if (!Q_strcmp(command, "QuitGame"))
	{
		if ( IsPC() )
		{
			GenericConfirmation* confirmation = 
				static_cast< GenericConfirmation* >( CL4DBasePanel::GetSingleton().OpenWindow( WT_GENERICCONFIRMATION, this, true ) );

			GenericConfirmation::Data_t data;

			data.pWindowTitle = "#L4D360UI_MainMenu_Quit_Confirm";
			data.pMessageText = "#L4D360UI_MainMenu_Quit_ConfirmMsg";

			data.bOkButtonEnabled = true;
			data.pfnOkCallback = &AcceptQuitGameCallback;
			data.bCancelButtonEnabled = true;

			confirmation->SetUsageData(data);

			NavigateFrom();
		}

		if ( IsX360() )
		{
			engine->ExecuteClientCmd( "demo_exit" );
		}
	}
	else if ( !Q_stricmp( command, "QuitGame_NoConfirm" ) )
	{
		if ( IsPC() )
		{
			engine->ClientCmd_Unrestricted( "quit" );
		}
	}
	else if ( !Q_strcmp( command, "EnableSplitscreen" ) )
	{
		Msg( "Enabling splitscreen from main menu...\n" );

		CL4DBasePanel::GetSingleton().CloseAllWindows();
		CAttractScreen::SetAttractMode( CAttractScreen::ATTRACT_GOSPLITSCREEN );
		CL4DBasePanel::GetSingleton().OpenWindow( WT_ATTRACTSCREEN, NULL, true );
	}
	else if ( !Q_strcmp( command, "DisableSplitscreen" ) )
	{
		GenericConfirmation* confirmation = 
			static_cast< GenericConfirmation* >( CL4DBasePanel::GetSingleton().OpenWindow( WT_GENERICCONFIRMATION, this, false ) );

		GenericConfirmation::Data_t data;

		data.pWindowTitle = "#L4D360UI_MainMenu_SplitscreenDisableConf";
		data.pMessageText = "#L4D360UI_MainMenu_SplitscreenDisableConfMsg";

		data.bOkButtonEnabled = true;
		data.pfnOkCallback = &AcceptSplitscreenDisableCallback;
		data.bCancelButtonEnabled = true;

		confirmation->SetUsageData(data);
	}
	else if ( !Q_strcmp( command, "DisableSplitscreen_NoConfirm" ) )
	{
		Msg( "Disabling splitscreen from main menu...\n" );

		CAttractScreen::SetAttractMode( CAttractScreen::ATTRACT_GAMESTART  );
		OnCommand( "ActivateAttractScreen" );
	}
	else if (!Q_strcmp(command, "ChangeGamers"))	// guest SIGN-IN command
	{
		CAttractScreen::SetAttractMode( CAttractScreen::ATTRACT_GUESTSIGNIN, XBX_GetUserId( iUserSlot ) );
		OnCommand( "ActivateAttractScreen" );
	}
	else if (!Q_strcmp(command, "ActivateAttractScreen"))
	{
		if ( IsX360() )
		{
			Close();
			CL4DBasePanel::GetSingleton().CloseAllWindows();
			CAttractScreen::SetAttractMode( CAttractScreen::ATTRACT_GAMESTART );
			CL4DFrame *pWnd = CL4DBasePanel::GetSingleton().OpenWindow( WT_ATTRACTSCREEN, NULL, true );
			if ( pWnd )
			{
				pWnd->PostMessage( pWnd, new KeyValues( "ChangeGamers" ) );
			}
		}		
	}
	else if (!Q_strcmp(command, "Audio"))
	{
		if ( ui_old_options_menu.GetBool() )
		{
			CL4DBasePanel::GetSingleton().OpenOptionsDialog( this );
		}
		else
		{
			// audio options dialog, PC only
			if ( m_ActiveControl )
			{
				m_ActiveControl->NavigateFrom( );
			}
			CL4DBasePanel::GetSingleton().OpenWindow(WT_AUDIO, this, true );
		}
	}
	else if (!Q_strcmp(command, "Video"))
	{
		if ( ui_old_options_menu.GetBool() )
		{
			CL4DBasePanel::GetSingleton().OpenOptionsDialog( this );
		}
		else
		{
			// video options dialog, PC only
			if ( m_ActiveControl )
			{
				m_ActiveControl->NavigateFrom( );
			}
			CL4DBasePanel::GetSingleton().OpenWindow(WT_VIDEO, this, true );
		}
	}
	else if (!Q_strcmp(command, "Brightness"))
	{
		if ( ui_old_options_menu.GetBool() )
		{
			CL4DBasePanel::GetSingleton().OpenOptionsDialog( this );
		}
		else
		{
			// brightness options dialog, PC only
			OpenGammaDialog( GetVParent() );
		}
	}
#ifdef _WIN64
	else if ( !Q_strcmp( command, "SteamController" ) )
	{
		GameUI().ShowSteamControllerBindings( iUserSlot );
	}
#endif
	else if (!Q_strcmp(command, "KeyboardMouse"))
	{
		if ( ui_old_options_menu.GetBool() )
		{
			CL4DBasePanel::GetSingleton().OpenOptionsDialog( this );
		}
		else
		{
			// standalone keyboard/mouse dialog, PC only
			if ( m_ActiveControl )
			{
				m_ActiveControl->NavigateFrom( );
			}
			CL4DBasePanel::GetSingleton().OpenWindow(WT_KEYBOARDMOUSE, this, true );
		}
	}
	else if (!Q_strcmp(command, "Enhancements"))
	{
		if ( m_ActiveControl ) m_ActiveControl->NavigateFrom();
		CL4DBasePanel::GetSingleton().OpenWindow(WT_ENHANCEMENTS,this,true);
	}
	else if (!Q_strcmp(command, "FontSettings"))
	{
		if ( m_ActiveControl ) m_ActiveControl->NavigateFrom();
		CL4DBasePanel::GetSingleton().OpenWindow(WT_FONTSETTINGS,this,true);
	}
	else if (!Q_strcmp(command, "MinimapSettings"))
	{
		if ( m_ActiveControl ) m_ActiveControl->NavigateFrom();
		CL4DBasePanel::GetSingleton().OpenWindow(WT_MINIMAP,this,true);
	}
	else if (!Q_strcmp(command, "MultiplayerSettings"))
	{
		if ( ui_old_options_menu.GetBool() )
		{
			CL4DBasePanel::GetSingleton().OpenOptionsDialog( this );
		}
		else
		{
			// standalone multiplayer settings dialog, PC only
			if ( m_ActiveControl )
			{
				m_ActiveControl->NavigateFrom( );
			}
			CL4DBasePanel::GetSingleton().OpenWindow(WT_MULTIPLAYER, this, true );
		}
	}
	else if (!Q_strcmp(command, "CloudSettings"))
	{
		// standalone cloud settings dialog, PC only
		if ( m_ActiveControl )
		{
			m_ActiveControl->NavigateFrom( );
		}
		CL4DBasePanel::GetSingleton().OpenWindow(WT_CLOUD, this, true );
	}
	else if (!Q_strcmp(command, "SeeAll"))
	{
		if ( CheckAndDisplayErrorIfNotLoggedIn() )
			return;

		KeyValues *pSettings = KeyValues::FromString(
			"Settings",
			" Game { "
			// passing empty game settings to indicate no preference
			" } "
			);
		KeyValues::AutoDelete autodelete( pSettings );

		if ( m_ActiveControl )
		{
			m_ActiveControl->NavigateFrom( );
		}
		CL4DBasePanel::GetSingleton().OpenWindow( WT_ALLGAMESEARCHRESULTS, this, true, pSettings );
		CL4DBasePanel::GetSingleton().PlayUISound( UISOUND_ACCEPT );
	}
	else if ( !Q_stricmp( command, "ShowBlogPost" ) )
	{
		CL4DBasePanel::GetSingleton().OpenWindow( WT_BLOGPOST, this, true, NULL );
		CL4DBasePanel::GetSingleton().PlayUISound( UISOUND_ACCEPT );
		OnPlayerSeenBlogPost();
	}
	else if ( !Q_strcmp( command, "OpenServerBrowser" ) )
	{
		if ( CheckAndDisplayErrorIfNotLoggedIn() )
			return;

		// on PC, bring up the server browser and switch it to the LAN tab (tab #5)
		engine->ClientCmd_Unrestricted( "openserverbrowser" );
	}
	else if ( !Q_strcmp( command, "DemoConnect" ) )
	{
		g_pMatchFramework->GetMatchTitle()->PrepareClientForConnect( NULL );
		engine->ClientCmd_Unrestricted( CFmtStr( "connect %s", demo_connect_string.GetString() ) );
	}
	else if (command && command[0] == '#')
	{
		// Pass it straight to the engine as a command
		engine->ClientCmd_Unrestricted( command+1 );
	}
	else if( !Q_strcmp( command, "Addons" ) )
	{
		
		CL4DBasePanel::GetSingleton().OpenWindow( WT_ADDONS, this, true );
	}
	if ( char const *szDLC = StringAfterPrefix( command, "DLC" ) )
	{
		int iDlcRequired = V_atoi( szDLC );
		if ( iDlcRequired )
		{
			GenericConfirmation* confirmation = static_cast<GenericConfirmation*>( CL4DBasePanel::GetSingleton().OpenWindow( WT_GENERICCONFIRMATION, this, false ) );
			CUIGameData::Get()->PrepareDlcRequiredMessageData( confirmation, "Join", iDlcRequired );
		}
	}
	else
	{
		const char *pchCommand = command;
		if ( !Q_strcmp(command, "FlmOptionsFlyout") )
		{
#ifdef _X360
			if ( XBX_GetPrimaryUserIsGuest() )
			{
				pchCommand = "FlmOptionsGuestFlyout";
			}
#endif
		}
		else if ( !Q_strcmp(command, "FlmVersusFlyout") )
		{
			command = "VersusSoftLock";
		}
		else if ( !Q_strcmp( command, "FlmSurvivalFlyout" ) )
		{
			command = "SurvivalCheck";
		}
		else if ( !Q_strcmp( command, "FlmScavengeFlyout" ) )
		{
			command = "ScavengeCheck";
		}
		else if ( !Q_strcmp( command, "FlmChallengeFlyout1" ) || !Q_strcmp( command, "FlmChallengeFlyout4" ) || !Q_strcmp( command, "FlmChallengeFlyout8" ) )
		{
			command = "PlayChallenge";
		}
		else if ( StringHasPrefix( command, "FlmExtrasFlyout_" ) )
		{
			command = "FlmExtrasFlyoutCheck";
		}
		else if ( char const *szMutation = StringAfterPrefix( command, "ChangeMutation_" ) )
		{
			ui_mainmenu_challenge.SetValue( szMutation );
			UpdateCurrentCustomMode();
			OnCommand( "PlayChallenge" );
			return;
		}

		// does this command match a flyout menu?
		L4D360UI::FlyoutMenu *flyout = dynamic_cast< FlyoutMenu* >( FindChildByName( pchCommand ) );
		if ( flyout )
		{
			bOpeningFlyout = true;

			// If so, enumerate the buttons on the menu and find the button that issues this command.
			// (No other way to determine which button got pressed; no notion of "current" button on PC.)
			for ( int iChild = 0; iChild < GetChildCount(); iChild++ )
			{
				bool bFound = false;
				GameModes *pGameModes = dynamic_cast< GameModes *>( GetChild( iChild ) );
				if ( pGameModes )
				{
					for ( int iGameMode = 0; iGameMode < pGameModes->GetNumGameInfos(); iGameMode++ )
					{
						L4D360HybridButton *pHybrid = pGameModes->GetHybridButton( iGameMode );
						if ( pHybrid && pHybrid->GetCommand() && !Q_strcmp( pHybrid->GetCommand()->GetString( "command"), command ) )
						{
							pHybrid->NavigateFrom();
							// open the menu next to the button that got clicked
							flyout->OpenMenu( pHybrid );
							flyout->SetListener( this );
							bFound = true;
							break;
						}
					}
				}

				if ( !bFound )
				{
					L4D360HybridButton *hybrid = dynamic_cast<L4D360HybridButton *>( GetChild( iChild ) );
					if ( hybrid && hybrid->IsVisible() && hybrid->GetCommand() &&
						( !Q_stricmp( hybrid->GetCommand()->GetString( "command" ), command ) ||
						  !Q_stricmp( hybrid->GetCommand()->GetString( "command" ), pchCommand ) ) )
					{
						hybrid->NavigateFrom();
						// open the menu next to the button that got clicked
						flyout->OpenMenu( hybrid );
						flyout->SetListener( this );
						break;
					}
				}
			}
		}
		else
		{
			BaseClass::OnCommand( command );
		}
	}

	if( !bOpeningFlyout )
	{
		FlyoutMenu::CloseActiveMenu(); //due to unpredictability of mouse navigation over keyboard, we should just close any flyouts that may still be open anywhere.
	}
}

//=============================================================================
void MainMenu::OpenMainMenuJoinFailed( const char *msg )
{
	// This is called when accepting an invite or joining friends game fails
	CUIGameData::Get()->OpenWaitScreen( msg );
	CUIGameData::Get()->CloseWaitScreen( NULL, NULL );
}

//=============================================================================
void MainMenu::OnNotifyChildFocus( vgui::Panel* child )
{
}

void MainMenu::OnFlyoutMenuClose( vgui::Panel* flyTo )
{
	SetFooterState();
}

void MainMenu::OnFlyoutMenuCancelled()
{
}

//=============================================================================
void MainMenu::OnKeyCodePressed( KeyCode code )
{
	int userId = GetJoystickForCode( code );
	L4D360UI::CL4DBasePanel::GetSingleton().SetLastActiveUserId( userId );

	switch( GetBaseButtonCode( code ) )
	{
	case KEY_XBUTTON_B:
		// Capture the B key so it doesn't play the cancel sound effect
		break;
	case KEY_XBUTTON_X:
		{
			QuickJoinPanel *pQuickJoin = dynamic_cast<QuickJoinPanel*>( FindChildByName( "PnlQuickJoin" ) );
			if ( pQuickJoin && pQuickJoin->ShouldBeVisible() )
			{
				// X shortcut only works if the panel is showing
				OnCommand( "SeeAll" );
			}

			break;
		}

	case KEY_XBUTTON_BACK:
#ifdef _X360
		if ( XBX_GetNumGameUsers() > 1 )
		{
			OnCommand( "DisableSplitscreen" );
		}
#endif
		break;

	case KEY_XBUTTON_INACTIVE_START:
#ifdef _X360
		if ( !XBX_GetPrimaryUserIsGuest() &&
			 userId != (int) XBX_GetPrimaryUserId() &&
			 userId >= 0 &&
			 CUIGameData::Get()->CanPlayer2Join() )
		{
			// Pass the index of controller which wanted to join splitscreen
			CL4DBasePanel::GetSingleton().CloseAllWindows();
			CAttractScreen::SetAttractMode( CAttractScreen::ATTRACT_GOSPLITSCREEN, userId );
			CL4DBasePanel::GetSingleton().OpenWindow( WT_ATTRACTSCREEN, NULL, true );
		}
#endif
		break;

	default:
		BaseClass::OnKeyCodePressed( code );
		break;
	}
}

//=============================================================================
static ConVar ui_mainmenu_blogpost_animation( "ui_mainmenu_blogpost_animation", "125 125 125 255 : 155 135 105 255 : 9.0 : 0 255" );
void MainMenu::OnThink()
{
	// need to change state of flyout if user suddenly disconnects
	// while flyout is open
	L4D360UI::FlyoutMenu *flyout = dynamic_cast< FlyoutMenu* >( FindChildByName( "FlmCampaignFlyout" ) );
	if ( flyout )
	{
		L4D360HybridButton *pButton = dynamic_cast< L4D360HybridButton* >( flyout->FindChildButtonByCommand( "QuickMatchCoOp" ) );
		if ( pButton )
		{
			if ( !CUIGameData::Get()->SignedInToLive() )
			{
				pButton->SetText( "#L4D360UI_QuickStart" );
				if ( m_iQuickJoinHelpText != MMQJHT_QUICKSTART )
				{
					pButton->SetHelpText( "#L4D360UI_QuickMatch_Offline_Tip" );
					m_iQuickJoinHelpText = MMQJHT_QUICKSTART;
				}
			}
			else
			{
				pButton->SetText( "#L4D360UI_QuickMatch" );
				if ( m_iQuickJoinHelpText != MMQJHT_QUICKMATCH )
				{
					pButton->SetHelpText( "#L4D360UI_QuickMatch_Tip" );
					m_iQuickJoinHelpText = MMQJHT_QUICKMATCH;
				}
			}
		}
	}

	if ( IsPC() )
	{
		FlyoutMenu *pFlyout = dynamic_cast< FlyoutMenu* >( FindChildByName( "FlmOptionsFlyout" ) );
		if ( pFlyout )
		{
			const MaterialSystem_Config_t &config = materials->GetCurrentConfigForVideoCard();
			pFlyout->SetControlEnabled( "BtnBrightness", !config.Windowed() );
		}
	}

	//
	// Animate the new blog post color
	//
	if ( m_flNewBlogPostColorAnim )
	{
		L4D360HybridButton *button = dynamic_cast< L4D360HybridButton* >( FindChildByName( "BtnBlogPost" ) );
		vgui::ImagePanel *pImg = dynamic_cast< vgui::ImagePanel * >( FindChildByName( "IconBlogPost" ) );
		if ( button && pImg )
		{
			unsigned int params[8]; float flSpeed; unsigned int imgAlpha[2];
			sscanf( ui_mainmenu_blogpost_animation.GetString(), "%u %u %u %u : %u %u %u %u : %f : %d %d",
				&params[0], &params[1], &params[2], &params[3], &params[4], &params[5], &params[6], &params[7],
				&flSpeed, &imgAlpha[0], &imgAlpha[1]
				);

			Color clr( params[0], params[1], params[2], params[3] );
			Color dst( params[4], params[5], params[6], params[7] );

			for ( int k = 0; k < 4; ++ k )
				clr[k] = clr[k] + ( dst[k] - clr[k] ) * ( fabs( m_flNewBlogPostColorAnim ) / 100.0f );
			
			button->SetClrEnabledOverride( clr );

			pImg->SetFrame( 1 );
			pImg->SetAlpha( imgAlpha[0] + ( imgAlpha[1] - imgAlpha[0] ) * ( fabs( m_flNewBlogPostColorAnim ) / 100.0f ) );

			if ( IsX360() )
			{
				m_flNewBlogPostColorAnim += flSpeed;
				if ( m_flNewBlogPostColorAnim > 100.0f )
					m_flNewBlogPostColorAnim = -100.0f;
				if ( !m_flNewBlogPostColorAnim )
					m_flNewBlogPostColorAnim = 1;
			}
			else
			{
				m_flNewBlogPostColorAnim = 100.0f;
			}
		}
	}

	BaseClass::OnThink();
}

//=============================================================================
void MainMenu::OnOpen()
{
	if ( Addons::NeedsUpdate() )
	{
		engine->ExecuteClientCmd( "update_addon_paths; mission_reload" );	
#if !defined( NO_STEAM )
		AddOnLoadComplete();
#endif
	}

	if ( IsPC() && connect_lobby.GetString()[0] )
	{
		
		// if we were launched with "+connect_lobby <lobbyid>" on the command line, join that lobby immediately
		uint64 nLobbyID;
		sscanf( connect_lobby.GetString(), "%lld", &nLobbyID );
		if ( nLobbyID != 0 )
		{
			KeyValues *pSettings = KeyValues::FromString(
				"Settings",
				" System { "
					" network LIVE "
				" } "
				" Options { "
					" action joinsession "
				" } "
				);
			pSettings->FindKey( "Options" )->SetUint64( "sessionid", nLobbyID );
			KeyValues::AutoDelete autodelete( pSettings );

			g_pMatchFramework->MatchSession( pSettings );
		}
		// clear the convar so we don't try to join that lobby every time we return to the main menu
		connect_lobby.SetValue( "" );
	}

	BaseClass::OnOpen();

	SetFooterState();

#ifndef _X360
	// Isolated test runs must not prompt for persistent cloud or file association choices.
	if ( CommandLine()->FindParm( "-localbaseline" ) || CommandLine()->FindParm( "-readonlyaddons" ) )
		return;
	bool bSteamCloudVisible = false;

	{
		static CGameUIConVarRef cl_cloud_settings( "cl_cloud_settings" );
		if ( cl_cloud_settings.GetInt() == -1 )
		{
			CL4DBasePanel::GetSingleton().OpenWindow( WT_STEAMCLOUDCONFIRM, this, false );
			bSteamCloudVisible = true;
		}
	}

	if ( !bSteamCloudVisible )
	{
		if ( AddonAssociation::CheckAndSeeIfShouldShow() )
		{
			CL4DBasePanel::GetSingleton().OpenWindow( WT_ADDONASSOCIATION, this, false );
		}
	}
#endif
}

//=============================================================================
void MainMenu::RunFrame()
{
#if !defined( NO_STEAM )

	// Setup our add-on spinner based on our current state
	MaintainAddonSpinner();

#endif // !NO_STEAM

	BaseClass::RunFrame();
}

//=============================================================================
#ifdef _X360
void MainMenu::Activate()
{
	BaseClass::Activate();
	OnFlyoutMenuClose( NULL );
}
#endif

//=============================================================================
void MainMenu::PaintBackground() 
{
}

void MainMenu::SetFooterState()
{
	CL4DFooterPanel *footer = L4D360UI::CL4DBasePanel::GetSingleton().GetFooterPanel();
	if ( footer )
	{
		CL4DFooterPanel::FooterButtons_t buttons = FB_ABUTTON;
#if defined( _X360 )
		if ( XBX_GetPrimaryUserIsGuest() == 0 )
		{
			buttons |= FB_XBUTTON;
		}
#endif

		footer->SetButtons( buttons, FF_MAINMENU, false );
		footer->SetButtonText( FB_ABUTTON, "#L4D360UI_Select" );
		footer->SetButtonText( FB_XBUTTON, "#L4D360UI_MainMenu_SeeAll" );
	}
}

//=============================================================================
void MainMenu::ApplySchemeSettings( IScheme *pScheme )
{
	BaseClass::ApplySchemeSettings( pScheme );

	const char *pSettings = "Resource/UI/L4D360UI/MainMenu.res";

#if !defined( _X360 )
	if ( !g_pMatchFramework->GetMatchSystem()->GetPlayerManager()->GetLocalPlayer( 0 ) )
	{
		pSettings = "Resource/UI/L4D360UI/MainMenuStub.res";
	}
#endif

	LoadControlSettings( pSettings );

	UpdateBlogPostStatus();

	L4D360HybridButton *button = dynamic_cast< L4D360HybridButton* >( FindChildByName( "BtnPlaySolo" ) );
	if ( button )
	{
#ifdef _X360
		button->SetText( ( XBX_GetNumGameUsers() > 1 ) ? ( "#L4D360UI_MainMenu_PlaySplitscreen" ) : ( "#L4D360UI_MainMenu_PlaySolo" ) );
		button->SetHelpText( ( XBX_GetNumGameUsers() > 1 ) ? ( "#L4D360UI_MainMenu_OfflineCoOp_Tip" ) : ( "#L4D360UI_MainMenu_PlaySolo_Tip" ) );
#endif
	}

#ifdef _X360
	if ( !XBX_GetPrimaryUserIsGuest() )
	{
		wchar_t wszListText[ 128 ];
		wchar_t wszPlayerName[ 128 ];

		IPlayer *player1 = NULL;
		if ( XBX_GetNumGameUsers() > 0 )
		{
			player1 = g_pMatchFramework->GetMatchSystem()->GetPlayerManager()->GetLocalPlayer( XBX_GetUserId( 0 ) );
		}

		IPlayer *player2 = NULL;
		if ( XBX_GetNumGameUsers() > 1 )
		{
			player2 = g_pMatchFramework->GetMatchSystem()->GetPlayerManager()->GetLocalPlayer( XBX_GetUserId( 1 ) );
		}

		if ( player1 )
		{
			Label *pLblPlayer1GamerTag = dynamic_cast< Label* >( FindChildByName( "LblPlayer1GamerTag" ) );
			if ( pLblPlayer1GamerTag )
			{
				g_pVGuiLocalize->ConvertANSIToUnicode( player1->GetName(), wszPlayerName, sizeof( wszPlayerName ) );
				g_pVGuiLocalize->ConstructString( wszListText, sizeof( wszListText ), g_pVGuiLocalize->Find( "#L4D360UI_MainMenu_LocalProfilePlayer1" ), 1, wszPlayerName );

				pLblPlayer1GamerTag->SetVisible( true );
				pLblPlayer1GamerTag->SetText( wszListText );
			}
		}

		if ( player2 )
		{
			Label *pLblPlayer2GamerTag = dynamic_cast< Label* >( FindChildByName( "LblPlayer2GamerTag" ) );
			if ( pLblPlayer2GamerTag )
			{
				g_pVGuiLocalize->ConvertANSIToUnicode( player2->GetName(), wszPlayerName, sizeof( wszPlayerName ) );
				g_pVGuiLocalize->ConstructString( wszListText, sizeof( wszListText ), g_pVGuiLocalize->Find( "#L4D360UI_MainMenu_LocalProfilePlayer2" ), 1, wszPlayerName );

				pLblPlayer2GamerTag->SetVisible( true );
				pLblPlayer2GamerTag->SetText( wszListText );

				// in split screen, have player2 gamer tag instead of enable, and disable
				SetControlVisible( "LblPlayer2DisableIcon", true );
				SetControlVisible( "LblPlayer2Disable", true );
				SetControlVisible( "LblPlayer2Enable", false );
			}
		}
		else
		{
			SetControlVisible( "LblPlayer2DisableIcon", false );
			SetControlVisible( "LblPlayer2Disable", false );

			// not in split screen, no player2 gamertag, instead have enable
			SetControlVisible( "LblPlayer2GamerTag", false );
			SetControlVisible( "LblPlayer2Enable", true );
		}
	}
#endif

	if ( IsPC() )
	{
		FlyoutMenu *pFlyout = dynamic_cast< FlyoutMenu* >( FindChildByName( "FlmOptionsFlyout" ) );
		if ( pFlyout )
		{
			bool bUsesCloud = false;

#if defined(IS_WINDOWS_PC) || defined(POSIX)
			ISteamRemoteStorage *pRemoteStorage = SteamClient()?(ISteamRemoteStorage *)SteamClient()->GetISteamGenericInterface(
				SteamAPI_GetHSteamUser(), SteamAPI_GetHSteamPipe(), STEAMREMOTESTORAGE_INTERFACE_VERSION ):NULL;
#else
			ISteamRemoteStorage *pRemoteStorage =  NULL; 
			AssertMsg( false, "This branch run on a PC build without IS_WINDOWS_PC defined." );
#endif

			int32 availableBytes, totalBytes = 0;
			if ( pRemoteStorage && pRemoteStorage->GetQuota( &totalBytes, &availableBytes ) )
			{
				if ( totalBytes > 0 )
				{
					bUsesCloud = true;
				}
			}

			pFlyout->SetControlEnabled( "BtnCloud", bUsesCloud );
		}
	}

	SetFooterState();

	if ( IsX360() )
	{		
		GameModes *pGameModes =  dynamic_cast< GameModes* >( FindChildByName( "BtnGameModes" ) );	
		if ( pGameModes )
		{
			char lastActive[MAX_PATH];
			if ( pGameModes->GetLastActiveNameId( lastActive, sizeof( lastActive ) ) )
			{
				pGameModes->SetActive( lastActive, true );
			}
			else
			{
				pGameModes->SetActive( "BtnPlaySolo", true );
			}
			m_ActiveControl = pGameModes;
		}
	}

	if ( IsPC() )
	{
		vgui::Panel *firstPanel = FindChildByName( "BtnCoOp" );
		if ( firstPanel )
		{
			if ( m_ActiveControl )
			{
				m_ActiveControl->NavigateFrom( );
			}
			firstPanel->NavigateTo();
		}
	}

#if defined( _X360 ) && defined( _DEMO )
	SetControlVisible( "BtnExtras", !engine->IsDemoHostedFromShell() );
	SetControlVisible( "BtnQuit", engine->IsDemoHostedFromShell() );
#endif

	if ( !FindChildByName( "BtnGameModes" ) )
	{
		for ( int i = 0; i < GetChildCount(); ++i )
		{
			auto *button = dynamic_cast<L4D360HybridButton *>( GetChild( i ) );
			if ( button && button->IsVisible() && button->GetCommand() )
				button->FitMenuLabel( pScheme );
		}
	}

	// The official Simplified Chinese update translates Add-ons and Extras
	// identically. Keep both actions and respect distinct labels from mods.
	auto *addons = dynamic_cast< Button* >( FindChildByName( "BtnAddons" ) );
	auto *extras = dynamic_cast< Button* >( FindChildByName( "BtnExtras" ) );
	if ( addons && extras )
	{
		wchar_t addonsLabel[128], extrasLabel[128];
		addons->GetText( addonsLabel, sizeof( addonsLabel ) );
		extras->GetText( extrasLabel, sizeof( extrasLabel ) );
		if ( !wcscmp( addonsLabel, L"\u9644\u52a0\u5185\u5bb9" ) && !wcscmp( addonsLabel, extrasLabel ) )
			extras->SetText( L"\u989d\u5916\u5185\u5bb9" );
	}

	// Enable the blog post button
	if ( vgui::Panel *btn = FindChildByName( "BtnBlogPost" ) )
	{
		btn->SetVisible( true );
	}

	UpdateCurrentCustomMode();

	// CERT CATCH ALL JUST IN CASE!
#ifdef _X360
	bool bAllUsersCorrectlySignedIn = ( XBX_GetNumGameUsers() > 0 );
	for ( int k = 0; k < ( int ) XBX_GetNumGameUsers(); ++ k )
	{
		if ( !g_pMatchFramework->GetMatchSystem()->GetPlayerManager()->GetLocalPlayer( XBX_GetUserId( k ) ) )
			bAllUsersCorrectlySignedIn = false;
	}
	if ( !bAllUsersCorrectlySignedIn )
	{
		Warning( "======= SIGNIN FAIL SIGNIN FAIL SIGNIN FAIL SIGNIN FAIL ==========\n" );
		Assert( 0 );
		CL4DBasePanel::GetSingleton().CloseAllWindows( CL4DBasePanel::CLOSE_POLICY_EVEN_MSGS );
		CAttractScreen::SetAttractMode( CAttractScreen::ATTRACT_GAMESTART );
		CL4DBasePanel::GetSingleton().OpenWindow( WT_ATTRACTSCREEN, NULL, true );
		Warning( "======= SIGNIN RESET SIGNIN RESET SIGNIN RESET SIGNIN RESET ==========\n" );
	}
#endif

#if !defined( NO_STEAM )
	m_pImgAddonSpinner = dynamic_cast< vgui::ImagePanel * >( FindChildByName( "IconAddons" ) );
#endif // !NO_STEAM
}

void MainMenu::OnEvent( KeyValues *pEvent )
{
	if ( !Q_stricmp( pEvent->GetName(), "OnDatacenterUpdate" ) )
	{
		UpdateBlogPostStatus();
		UpdateCurrentCustomMode();
	}
}

void MainMenu::UpdateCurrentCustomMode()
{
	// Find the challenge button
	if ( GameModes *pGameModes =  dynamic_cast< GameModes* >( FindChildByName( "BtnGameModes" ) ) )
	{
		int numInfos = pGameModes->GetNumGameInfos();
		for ( int k = 0; k < numInfos; ++ k )
		{
			GameModeInfo_t const &gmi = * pGameModes->GetGameInfo( k );
			if ( gmi.m_nCustomMode )
			{
				char descBuffer[2048];
				const char *pMode = GetCurrentCustomMode();
				const char *pStr = "Choose a Mode";
				if ( GameModeIsAddon( pMode ) )
				{
					KeyValues *kvGameMode = g_pIMatchExtL4D->GetGameModeInfo( pMode );
					if ( kvGameMode )
					{
						Q_snprintf( descBuffer, ARRAYSIZE( descBuffer ), "%s - %s", kvGameMode->GetString( "DisplayTitle", pMode ), kvGameMode->GetString( "ShortDescription", kvGameMode->GetString( "Description", "" ) ) );
						pStr = descBuffer;
					}
				}
				else
				{
					pStr = CFmtStr( "#L4D360UI_MainMenu_PlayChallenge_Tip_%s", pMode );
				}
				gmi.m_pHybridButton->SetHelpText( pStr );
				return;
			}
		}
	}
}

void MainMenu::UpdateBlogPostStatus()
{
	L4D360HybridButton *button = dynamic_cast< L4D360HybridButton* >( FindChildByName( "BtnBlogPost" ) );
	if ( !button )
		return;

	uint32 uiBlogVersion = BlogPost::GetBlogConfigVersion();
	if ( !uiBlogVersion )
	{
		// Hide the BLOG POST button
		if ( button == m_ActiveControl )
		{
			if ( Panel *pUp = button->GetNavUp() )
			{
				button->NavigateFrom();
				pUp->NavigateTo();
			}
		}

		button->SetVisible( false );
		return;
	}

	// Show the BLOG POST button
	button->SetVisible( true );

	// Determine whether it is a new blog post for the user
	uint32 uiPlayerSeenBlogVersion = 0;
	if ( IPlayerLocal *pPlayer = g_pMatchFramework->GetMatchSystem()->GetPlayerManager()->GetLocalPlayer( XBX_GetPrimaryUserId() ) )
	{
		if ( TitleData2 const *pTD2 = ( TitleData2 const * ) pPlayer->GetPlayerTitleData( 1 ) )
			uiPlayerSeenBlogVersion = pTD2->uiBlogPostSeenVersion;
	}

	if ( uiBlogVersion > uiPlayerSeenBlogVersion )
	{
		button->SetText( "#L4D360UI_MainMenu_BlogPost_New" );
		m_flNewBlogPostColorAnim = 1;
		m_uiNewBlogPostVersion = uiBlogVersion;
	}
}

void MainMenu::OnPlayerSeenBlogPost()
{
	if ( m_flNewBlogPostColorAnim )
	{
		if ( IPlayerLocal *pPlayer = g_pMatchFramework->GetMatchSystem()->GetPlayerManager()->GetLocalPlayer( XBX_GetPrimaryUserId() ) )
		{
			if ( TitleData2 const *pTD2 = ( TitleData2 const * ) pPlayer->GetPlayerTitleData( 1 ) )
			{
				TitleData2 td2( *pTD2 );
				td2.uiBlogPostSeenVersion = m_uiNewBlogPostVersion;
				pPlayer->UpdatePlayerTitleData( 1, &td2.uiBlogPostSeenVersion, offsetof( TitleData2, uiBlogPostSeenVersion ), sizeof( td2.uiBlogPostSeenVersion ) );
			}
		}
	}

	m_flNewBlogPostColorAnim = 0;
	
	L4D360HybridButton *button = dynamic_cast< L4D360HybridButton* >( FindChildByName( "BtnBlogPost" ) );
	if ( button )
	{
		button->SetClrEnabledOverride( Color( 0, 0, 0, 0 ) );	// disable override
		button->SetText( "#L4D360UI_MainMenu_BlogPost" );
	}

	if ( vgui::ImagePanel *pImg = dynamic_cast< vgui::ImagePanel * >( FindChildByName( "IconBlogPost" ) ) )
	{
		pImg->SetFrame( 0 );
	}
}

const char *pDemoDisabledButtons[] = { "BtnVersus", "BtnSurvival", "BtnStatsAndAchievements", "BtnExtras" };

void MainMenu::Demo_DisableButtons( void )
{
	for ( int i = 0; i < ARRAYSIZE( pDemoDisabledButtons ); i++ )
	{
		L4D360HybridButton *pButton = dynamic_cast< L4D360HybridButton* >( FindChildByName( pDemoDisabledButtons[i] ) );

		if ( pButton )
		{
			Demo_DisableButton( pButton );
		}
	}
}

void MainMenu::AcceptCommentaryRulesCallback() 
{
	if ( MainMenu *pMainMenu = static_cast< MainMenu* >( CL4DBasePanel::GetSingleton().GetWindow( WT_MAINMENU ) ) )
	{
		KeyValues *pSettings = KeyValues::FromString(
			"Settings",
			" System { "
				" network offline "
			" } "
			" Game { "
				" mode coop "
			" } "
			" Options { "
				" play commentary "
			" } "
			);
		KeyValues::AutoDelete autodelete( pSettings );

		g_pMatchFramework->CreateSession( pSettings );
	}

}

void MainMenu::AcceptSplitscreenDisableCallback()
{
	if ( MainMenu *pMainMenu = static_cast< MainMenu* >( CL4DBasePanel::GetSingleton().GetWindow( WT_MAINMENU ) ) )
	{
		pMainMenu->OnCommand( "DisableSplitscreen_NoConfirm" );
	}
}

void MainMenu::AcceptQuitGameCallback()
{
	if ( MainMenu *pMainMenu = static_cast< MainMenu* >( CL4DBasePanel::GetSingleton().GetWindow( WT_MAINMENU ) ) )
	{
		pMainMenu->OnCommand( "QuitGame_NoConfirm" );
	}
}

void MainMenu::AcceptVersusSoftLockCallback()
{
	if ( MainMenu *pMainMenu = static_cast< MainMenu* >( CL4DBasePanel::GetSingleton().GetWindow( WT_MAINMENU ) ) )
	{
		pMainMenu->OnCommand( "FlmVersusFlyout" );
	}
}

#if !defined( NO_STEAM )

//=============================================================================
void MainMenu::MaintainAddonSpinner( void )
{
	// Don't allow this to be called until we've been setup
	if ( m_pImgAddonSpinner == NULL )
		return;
	
	int nAnimFrame = ( uint64 )( Plat_FloatTime() * 10 );
	m_pImgAddonSpinner->SetFrame( nAnimFrame );
	m_pImgAddonSpinner->SetVisible( CL4DBasePanel::GetSingleton().AddOnsLoaded() == false );
}

// Reload materials and refresh the main menu to pick up any custom skins and layouts
void MainMenu::AddOnLoadComplete( void )
{
	if ( g_pMaterialSystem && materials )
	{
		MaterialLock_t m_MatLock = g_pMaterialSystem->Lock();
		g_pMaterialSystem->UncacheAllMaterials();
		materials->Unlock( m_MatLock );
	}

	InvalidateLayout( false, true );
}

//=============================================================================
void MainMenu::OnDeferredCommand( const char *lpszCommand )
{
	OnCommand( lpszCommand );
}

#endif // !NO_STEAM

#ifndef _X360
// Resource skins can expose actions as standalone buttons without GameModes.
static Button *MenuAction( Panel *menu, const char *action )
{
	for ( int i = 0; menu && i < menu->GetChildCount(); ++i )
	{
		auto *button = dynamic_cast<Button *>( menu->GetChild( i ) );
		if ( button && button->IsVisible() && button->IsEnabled() && button->GetCommand() &&
			!V_stricmp( button->GetCommand()->GetString( "command" ), action ) )
			return button;
	}
	return nullptr;
}

static void AuditMenuButtons( Panel *menu )
{
	int checked = 0, clipped = 0, overlap = 0, truncated = 0;
	int sw, sh;
	vgui::surface()->GetScreenSize( sw, sh );
	for ( int i = 0; i < menu->GetChildCount(); ++i )
	{
		auto *button = dynamic_cast<L4D360HybridButton *>( menu->GetChild( i ) );
		if ( !button || !button->IsVisible() || !button->GetCommand() ) continue;
		++checked;
		int x, y, w, h;
		button->GetBounds( x, y, w, h );
		int sx = 0, sy = 0;
		button->LocalToScreen( sx, sy );
		if ( sx < 0 || sy < 0 || w <= 0 || h <= 0 || sx + w > sw || sy + h > sh )
		{
			++clipped;
			Msg( "[GameUI] bounds %s %d,%d %dx%d\n", button->GetName(), sx, sy, w, h );
		}
		wchar_t text[512] = {};
		button->GetText( text, sizeof( text ) );
		if ( text[0] && button->GetLabelFont() )
		{
			int tw, th;
			vgui::surface()->GetTextSize( button->GetLabelFont(), text, tw, th );
			if ( tw > w - button->GetLabelInset() * 2 || th > h )
			{
				++truncated;
				Msg( "[GameUI] text risk %s %dx%d in %dx%d\n", button->GetName(), tw, th, w, h );
			}
		}
		for ( int j = 0; j < i; ++j )
		{
			auto *other = dynamic_cast<L4D360HybridButton *>( menu->GetChild( j ) );
			if ( !other || !other->IsVisible() || !other->GetCommand() ) continue;
			int a, b, c, d;
			other->GetBounds( a, b, c, d );
			if ( x < a + c && a < x + w && y < b + d && b < y + h )
			{
				++overlap;
				Msg( "[GameUI] overlap %s %s\n", button->GetName(), other->GetName() );
			}
		}
	}
	Msg( "[GameUI] audit %dx%d buttons=%d bounds=%d overlap=%d text=%d\n", sw, sh, checked, clipped, overlap, truncated );
}

CON_COMMAND( Test_MenuAction, "Exercise resource-defined buttons in an isolated menu test." )
{
	if ( !CommandLine()->FindParm( "-testscript" ) || !CommandLine()->FindParm( "-testworkshop" ) || args.ArgC() != 2 ) return;
	auto &base = CL4DBasePanel::GetSingleton();
	auto *menu = base.GetWindow( WT_MAINMENU );
	if ( !V_stricmp( args[1], "check" ) )
	{
		auto *active = FlyoutMenu::GetActiveMenu();
		Msg( "[GameUI] flyout=%s video=%d addons=%d\n", active ? active->GetName() : "none",
			base.GetWindow( WT_VIDEO ) && base.GetWindow( WT_VIDEO )->IsVisible(),
			base.GetWindow( WT_ADDONS ) && base.GetWindow( WT_ADDONS )->IsVisible() );
		FlyoutMenu::CloseActiveMenu();
		return;
	}
	if ( !menu || !menu->IsVisible() ) return;
	for ( const char *action : { "FlmCampaignFlyout", "Video", "Addons" } )
		if ( !V_stricmp( action, args[1] ) )
			if ( auto *button = MenuAction( menu, action ) )
				button->DoClick();
}

// Resolve real menu controls without opening an online session or changing focus.
CON_COMMAND( Test_MainMenuControls, "Check loaded main-menu labels and dynamic game mode flyouts." )
{
	if ( ( !CommandLine()->FindParm( "-localbaseline" ) && !CommandLine()->FindParm( "-testworkshop" ) ) || !CommandLine()->FindParm( "-testscript" ) )
		return;
	auto *menu = CL4DBasePanel::GetSingleton().GetWindow( WT_MAINMENU );
	if ( !menu || !menu->IsVisible() )
	{
		Warning( "[GameUI] menu controls=fail missing main menu\n" );
		return;
	}

	AuditMenuButtons( menu );
	if ( !menu->FindChildByName( "BtnGameModes" ) && CommandLine()->FindParm( "-testworkshop" ) )
	{
		int actions = 0;
		for ( const char *command : { "Addons", "Video", "QuitGame", "FlmCampaignFlyout" } )
		{
			auto *button = MenuAction( menu, command );
			wchar_t label[128] = {};
			if ( button ) button->GetText( label, sizeof( label ) );
			if ( label[0] ) ++actions;
			else Warning( "[GameUI] missing action %s\n", command );
		}
		auto *campaign = dynamic_cast<FlyoutMenu *>( menu->FindChildByName( "FlmCampaignFlyout" ) );
		Msg( "[GameUI] menu controls=%s layout=standalone actions=%d\n",
			actions == 4 && campaign && campaign->GetChildCount() ? "pass" : "fail", actions );
		return;
	}

	auto *addons = dynamic_cast< Button* >( menu->FindChildByName( "BtnAddons" ) );
	auto *extras = dynamic_cast< Button* >( menu->FindChildByName( "BtnExtras" ) );
	wchar_t a[128] = {}, b[128] = {};
	if ( addons && addons->IsVisible() ) addons->GetText( a, sizeof( a ) );
	if ( extras && extras->IsVisible() ) extras->GetText( b, sizeof( b ) );
	const bool distinct = a[0] && b[0] && wcscmp( a, b );

	auto *modes = dynamic_cast< GameModes* >( menu->FindChildByName( "BtnGameModes" ) );
	int matched = 0;
	const char *names[] = { "Realism", "RealismVersus", "VersusSurvival" };
	for ( const char *name : names )
	{
		CFmtStr command( "Flm%sFlyout", name );
		auto *flyout = dynamic_cast< FlyoutMenu* >( menu->FindChildByName( command ) );
		if ( !modes || !flyout || !flyout->GetChildCount() )
			continue;
		for ( int i = 0; i < modes->GetNumGameInfos(); ++i )
		{
			auto *button = modes->GetHybridButton( i );
			if ( button && button->GetCommand() && !Q_strcmp( button->GetCommand()->GetString( "command" ), command ) )
			{
				++matched;
				break;
			}
		}
	}
	Msg( "[GameUI] menu controls=%s distinct=%d flyouts=%d\n",
		distinct && matched == 3 ? "pass" : "fail", distinct, matched );
}

CON_COMMAND( openserverbrowser, "Opens server browser" )
{
	bool isSteam = IsPC() && steamapicontext->SteamFriends() && steamapicontext->SteamUtils();
	if ( isSteam )
	{
		// show the server browser
		g_VModuleLoader.ActivateModule("Servers");

		// if an argument was passed, that's the tab index to show, send a message to server browser to switch to that tab
		if ( args.ArgC() > 1 )
		{
			KeyValues *pKV = new KeyValues( "ShowServerBrowserPage" );
			pKV->SetInt( "page", atoi( args[1] ) );
			g_VModuleLoader.PostMessageToAllModules( pKV );
		}
	}
}
#endif

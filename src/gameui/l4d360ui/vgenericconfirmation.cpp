//========= Copyright © 1996-2008, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
//=====================================================================================//

#include "uigamedata.h"
#include "confirmation_layout.h"
#include "vfooterpanel.h"
#include "tier0/icommandline.h"

#include "vgui_controls/label.h"
#include "vgui/isurface.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace vgui;
using namespace L4D360UI;

int GenericConfirmation::sm_currentUsageId = 0;

GenericConfirmation::Data_t::Data_t() : 
	pWindowTitle( NULL ),
	pWindowTitleW( NULL ),
	pMessageText( NULL ),
	pMessageTextW( NULL ),
	bOkButtonEnabled( false ),
	pfnOkCallback( NULL ),
	bCancelButtonEnabled( false ),
	pfnCancelCallback( NULL ),
	bCheckBoxEnabled( false ),
	pCheckBoxLabelText( NULL ),
	pCheckBoxCvarName( NULL )
{
}

//=============================================================================
GenericConfirmation::GenericConfirmation( Panel *parent, const char *panelName ):
	BaseClass( parent, panelName, true, true, true, true ),
	m_pCheckBox( 0 ),
	m_pLblMessage( 0 ),
	m_pLblCheckBox( 0 ),
	m_data(),
	m_usageId( 0 ),
	m_bNeedsMoveToFront( false )
{
	SetProportional( true );

	m_bShouldBeModalInputFocus = true; // Generic confirmation windows are modal

	SetTitle( "", false );
	SetDeleteSelfOnClose( true );
	SetUpperGarnishEnabled( true );
	SetLowerGarnishEnabled( true );
	SetMoveable( false );
}

//=============================================================================
GenericConfirmation::~GenericConfirmation()
{
	delete m_pLblMessage;
}

//=============================================================================
void GenericConfirmation::OnCommand(const char *command)
{
	if ( Q_stricmp( command, "OK" ) == 0 )
	{
		OnKeyCodePressed( ButtonCodeToJoystickButtonCode( KEY_XBUTTON_A, CL4DBasePanel::GetSingleton().GetLastActiveUserId() ) );
	}
	else if ( Q_stricmp( command, "cancel" ) == 0 )
	{
		OnKeyCodePressed( ButtonCodeToJoystickButtonCode( KEY_XBUTTON_B, CL4DBasePanel::GetSingleton().GetLastActiveUserId() ) );
	}
}

//=============================================================================
void GenericConfirmation::OnKeyCodePressed( KeyCode keycode )
{
	int userId = GetJoystickForCode( keycode );
	vgui::KeyCode code = GetBaseButtonCode( keycode );
	L4D360UI::CL4DBasePanel::GetSingleton().SetLastActiveUserId( userId );

	switch ( code )
	{
	case KEY_XBUTTON_A:
		if ( m_OkButtonEnabled )
		{
			if ( m_pCheckBox )
			{
				m_pCheckBox->ApplyChanges();
			}

			CL4DBasePanel::GetSingleton().PlayUISound( UISOUND_ACCEPT );
			if ( !NavigateBack() )
			{
				Close();
			}

			if ( m_data.pfnOkCallback != 0 )
			{
				m_data.pfnOkCallback();
			}
		}
		break;

	case KEY_XBUTTON_B:
		if ( m_CancelButtonEnabled )
		{
			if ( m_pCheckBox )
			{
				m_pCheckBox->ApplyChanges();
			}

			CL4DBasePanel::GetSingleton().PlayUISound( UISOUND_BACK );
			if ( !NavigateBack() )
			{
				Close();
			}

			if ( m_data.pfnCancelCallback != 0 )
			{
				m_data.pfnCancelCallback();
			}
		}
		break;
	default:
		BaseClass::OnKeyCodePressed(keycode);
		break;
	}
}

#ifndef _X360
void GenericConfirmation::OnKeyCodeTyped( vgui::KeyCode code )
{
	// For PC, this maps space bar and enter to OK and esc to cancel
	switch ( code )
	{
	case KEY_SPACE:
	case KEY_ENTER:
		return OnKeyCodePressed( ButtonCodeToJoystickButtonCode( KEY_XBUTTON_A, CL4DBasePanel::GetSingleton().GetLastActiveUserId() ) );

	case KEY_ESCAPE:
		return OnKeyCodePressed( ButtonCodeToJoystickButtonCode( KEY_XBUTTON_B, CL4DBasePanel::GetSingleton().GetLastActiveUserId() ) );
	}

	BaseClass::OnKeyTyped( code );
}
#endif

void GenericConfirmation::OnOpen( )
{
	BaseClass::OnOpen();

	m_bNeedsMoveToFront = true;
}

// Mac-Port f09f0c2: let the active .res own the button stack and images.
// The Windows input interface has no IsSteamControllerActive query. Keep
// mouse targets available even when the footer also offers controller input.
void GenericConfirmation::UpdateFooter()
{
	auto show = [this]( const char *name, bool enabled ) {
		if ( Panel *control = FindChildByName( name ) )
			control->SetVisible( enabled );
	};
	show( "IconForwardArrow", m_data.bOkButtonEnabled );
	show( "BtnOK", m_data.bOkButtonEnabled );
	show( "IconBackArrow", m_data.bCancelButtonEnabled );
	show( "BtnCancel", m_data.bCancelButtonEnabled );
	if ( m_pCheckBox ) m_pCheckBox->SetVisible( true );
	if ( m_pLblCheckBox ) m_pLblCheckBox->SetVisible( true );

	if ( auto *footer = CL4DBasePanel::GetSingleton().GetFooterPanel() )
	{
		CL4DFooterPanel::FooterButtons_t buttons = FB_NONE;
		if ( m_data.bOkButtonEnabled ) buttons |= FB_ABUTTON;
		if ( m_data.bCancelButtonEnabled ) buttons |= FB_BBUTTON;
		footer->SetButtons( buttons, FF_AB_ONLY, false );
		footer->SetButtonText( FB_ABUTTON, "#L4D360UI_OK" );
		footer->SetButtonText( FB_BBUTTON, "#L4D360UI_Cancel" );
	}
}

void GenericConfirmation::LoadLayout()
{
	BaseClass::LoadLayout();
	UpdateFooter();
	SetupAsDialogStyle();
}

void GenericConfirmation::PaintBackground()
{
	wchar_t title[256] = {};
	m_LblTitle->GetText( title, sizeof( title ) );
	BaseClass::DrawDialogBackground( NULL, title, NULL, NULL );

	if ( m_bNeedsMoveToFront )
	{
		vgui::ipanel()->MoveToFront( GetVPanel() );
		m_bNeedsMoveToFront = false;
	}
}

//=============================================================================
// returns the usageId, which gets incremented each time this function is called
int GenericConfirmation::SetUsageData( const Data_t & data )
{
	m_data = data;

	if ( data.pWindowTitleW )
		SetTitle( data.pWindowTitleW, false );
	else
		SetTitle( data.pWindowTitle, false );

	if ( m_pLblMessage )
	{
		m_pLblMessage->DeletePanel();
		m_pLblMessage = NULL;
	}
	
	if ( data.pMessageTextW )
		m_pLblMessage = new Label( this, "LblMessage", data.pMessageTextW );
	else
		m_pLblMessage = new Label( this, "LblMessage", data.pMessageText );

	// tell our base version so input is disabled
	m_OkButtonEnabled = data.bOkButtonEnabled;
	m_CancelButtonEnabled = data.bCancelButtonEnabled;

	if ( m_pCheckBox )
	{
		m_pCheckBox->DeletePanel();
		m_pCheckBox = NULL;
	}
	if ( m_pLblCheckBox )
	{
		m_pLblCheckBox->DeletePanel();
		m_pLblCheckBox = NULL;
	}
	if ( data.bCheckBoxEnabled && data.pCheckBoxCvarName )
	{
		m_pCheckBox = new CvarToggleCheckButton<CGameUIConVarRef>( 
			this, 
			"CheckButton", 
			"",
			data.pCheckBoxCvarName,
			true );

		m_pLblCheckBox = new Label( this, "LblCheckButton", data.pCheckBoxLabelText );
	}

	if ( UI_IsDebug() )
	{
		Msg( "[L4DUI] GenericConfirmation::SetWindowTitle : %s\n", data.pWindowTitle!=NULL ? data.pWindowTitle : ( data.pWindowTitleW ? "<<WCHARSTR>>" : "<NULL>" ) );
		Msg( "[L4DUI] GenericConfirmation::SetMessageText : %s\n", data.pMessageText!=NULL ? data.pMessageText : ( data.pMessageTextW ? "<<WCHARSTR>>" : "<NULL>" ) );
	}

	// the window may need to be resized.
	LoadLayout();

	return m_usageId = ++sm_currentUsageId;
}


//=============================================================================
void GenericConfirmation::ApplySchemeSettings(IScheme *pScheme)
{
	BaseClass::ApplySchemeSettings(pScheme);

	m_LblTitle->SetVisible( false );
	SetPaintBackgroundEnabled( true );
	UpdateFooter();
}

#ifndef _X360
// Exercise the actual resource button commands without disconnecting a session.
static void TestConfirmationOK() { Msg( "[GameUI] confirmation callback=ok\n" ); }
static void TestConfirmationCancel() { Msg( "[GameUI] confirmation callback=cancel\n" ); }

CON_COMMAND( Test_Confirmation, "Check the localized leave dialog in an isolated test script: open, ok, cancel." )
{
	if ( ( !CommandLine()->FindParm( "-localbaseline" ) && !CommandLine()->FindParm( "-readonlyaddons" ) ) ||
	     !CommandLine()->FindParm( "-testscript" ) ||
	     args.ArgC() != 2 )
		return;

	CL4DBasePanel &panel = CL4DBasePanel::GetSingleton();
	auto *dialog = static_cast< GenericConfirmation* >( panel.GetWindow( WT_GENERICCONFIRMATION ) );
	if ( !Q_stricmp( args[1], "open" ) && !dialog )
	{
		dialog = static_cast< GenericConfirmation* >( panel.OpenWindow( WT_GENERICCONFIRMATION,
			panel.GetWindow( panel.GetActiveWindowType() ), true ) );
		if ( !dialog )
			return;
		GenericConfirmation::Data_t data;
		data.pWindowTitle = "#L4D360UI_LeaveMultiplayerConf";
		data.pMessageText = "#L4D360UI_LeaveMultiplayerConfMsg";
		data.bOkButtonEnabled = data.bCancelButtonEnabled = true;
		data.pfnOkCallback = TestConfirmationOK;
		data.pfnCancelCallback = TestConfirmationCancel;
		dialog->SetUsageData( data );
		return;
	}
	if ( !dialog || dialog->GetUsageData().pfnOkCallback != TestConfirmationOK ||
	     dialog->GetUsageData().pfnCancelCallback != TestConfirmationCancel )
		return;

	Button *ok = dynamic_cast< Button* >( dialog->FindChildByName( "BtnOK" ) );
	Button *cancel = dynamic_cast< Button* >( dialog->FindChildByName( "BtnCancel" ) );
	ConfirmationRect a{}, b{};
	auto inside = [dialog]( Button *button, ConfirmationRect &bounds ) {
		if ( !button || !button->IsVisible() || !button->IsEnabled() || !button->IsMouseInputEnabled() )
			return false;
		button->GetBounds( bounds.x, bounds.y, bounds.w, bounds.h );
		return bounds.Inside( dialog->GetWide(), dialog->GetTall() );
	};
	auto hasCaption = [dialog]( Button *button, const char *image ) {
		wchar_t label[128] = {};
		if ( button ) button->GetText( label, sizeof( label ) );
		Panel *icon = dialog->FindChildByName( image );
		return label[0] || ( icon && icon->IsVisible() && icon->GetWide() > 0 && icon->GetTall() > 0 );
	};
	if ( !hasCaption( ok, "IconForwardArrow" ) || !hasCaption( cancel, "IconBackArrow" ) ||
	     !dialog->IsVisible() || !inside( ok, a ) || !inside( cancel, b ) || !a.Separate( b ) )
	{
		Warning( "[GameUI] confirmation bounds=fail\n" );
		return;
	}
	Msg( "[GameUI] confirmation bounds=pass style=resource ok=%d,%d,%d,%d cancel=%d,%d,%d,%d\n",
		a.x, a.y, a.w, a.h, b.x, b.y, b.w, b.h );
	if ( !Q_stricmp( args[1], "ok" ) )
		ok->DoClick();
	else if ( !Q_stricmp( args[1], "cancel" ) )
		cancel->DoClick();
}
#endif

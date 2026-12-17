//========= Copyright © 1996-2008, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
//=====================================================================================//

#include "vpasswordentry.h"
#include "tier0/icommandline.h"

#include "vgui_controls/label.h"
#include "vgui/isurface.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace vgui;
using namespace L4D360UI;

namespace
{
class PasswordField : public TextEntry
{
public:
	using TextEntry::TextEntry;

	void ApplySettings( KeyValues *data ) override
	{
		TextEntry::ApplySettings( data );
		SetTextHidden( true );
		auto *scheme = vgui::scheme()->GetIScheme( GetScheme() );
		if ( scheme )
		{
			const auto font = scheme->GetFont( data->GetString( "font", "MainBold" ), IsProportional() );
			SetFont( font );
			if ( !data->FindKey( "tall" ) || GetTall() <= 0 )
				SetTall( surface()->GetFontTall( font ) + vgui::scheme()->GetProportionalScaledValue( 4 ) );
		}
	}
};

bool FitsDialog( Panel *dialog, Panel *const *controls, int count )
{
	for ( int i = 0; i < count; ++i )
	{
		if ( !controls[i] ) continue;
		int x, y, w, h;
		controls[i]->GetBounds( x, y, w, h );
		if ( x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > dialog->GetWide() || y + h > dialog->GetTall() )
			return false;
		for ( int j = 0; j < i; ++j )
		{
			if ( !controls[j] ) continue;
			int a, b, c, d;
			controls[j]->GetBounds( a, b, c, d );
			if ( x < a + c && a < x + w && y < b + d && b < y + h )
				return false;
		}
	}
	return true;
}
}

int PasswordEntry::sm_currentUsageId = 0;

PasswordEntry::Data_t::Data_t() : 
	pWindowTitle( NULL ),
	pMessageText( NULL ),
	bOkButtonEnabled( false ),
	pfnOkCallback( NULL ),
	bCancelButtonEnabled( false ),
	pfnCancelCallback( NULL )
{
}

//=============================================================================
PasswordEntry::PasswordEntry( Panel *parent, const char *panelName ):
	BaseClass( parent, panelName, true, true, false ),
	m_pLblMessage( 0 ),
	m_data(),
	m_usageId( 0 )
{
	SetProportional( true );
	m_bShouldBeModalInputFocus = true; // This is modal

	m_pLblOkButton = new vgui::Label( this, "LblOkButton", "#GameUI_Icons_A_3DBUTTON" );
	m_pLblOkText = new vgui::Label( this, "LblOkText", "#L4D360UI_Ok" );
	m_pLblCancelButton = new vgui::Label( this, "LblCancelButton", "#GameUI_Icons_B_3DBUTTON" );
	m_pLblCancelText = new vgui::Label( this, "LblCancelText", "#L4D360UI_Cancel" );
	m_pPnlLowerGarnish = new vgui::Panel( this, "PnlLowerGarnish" );

	m_pInputField = new PasswordField( this, "TxtPasswordEntry" );
	m_pInputField->SetTextHidden( true );

	SetTitle( "", false );
	SetDeleteSelfOnClose( true );
	SetLowerGarnishEnabled( false );
}

//=============================================================================
PasswordEntry::~PasswordEntry()
{
	delete m_pLblOkButton;
	delete m_pLblOkText;
	delete m_pLblCancelButton;
	delete m_pLblCancelText;
	delete m_pPnlLowerGarnish;
}

//=============================================================================
void PasswordEntry::OnCommand(const char *command)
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
void PasswordEntry::OnKeyCodePressed( KeyCode keycode )
{
	int userId = GetJoystickForCode( keycode );
	vgui::KeyCode code = GetBaseButtonCode( keycode );
	L4D360UI::CL4DBasePanel::GetSingleton().SetLastActiveUserId( userId );

	switch ( code )
	{
	case KEY_XBUTTON_A:
	case KEY_XBUTTON_B:
	{
		const bool accept = code == KEY_XBUTTON_A;
		if ( !( accept ? m_OkButtonEnabled : m_CancelButtonEnabled ) ) return;

		// FinishPasswordUI looks up the entry via GetWindow. Dispatch before
		// unregistering, and guard against reentrant cancellation or replacement.
		const auto callback = accept ? m_data.pfnOkCallback : m_data.pfnCancelCallback;
		const int usage = m_usageId;
		vgui::DHANDLE<PasswordEntry> self;
		self = this;
		m_OkButtonEnabled = m_CancelButtonEnabled = false;
		CL4DBasePanel::GetSingleton().PlayUISound( accept ? UISOUND_ACCEPT : UISOUND_BACK );
		if ( callback ) callback();
		auto *base = CL4DBasePanel::GetSingletonPtr();
		if ( !base || !self.Get() || base->GetWindow( WT_PASSWORDENTRY ) != self.Get() ||
			self->GetUsageId() != usage ) return;
		if ( CanNavBack() ) NavigateBack();
		else Close();
		return;
	}
	default:
		BaseClass::OnKeyCodePressed(keycode);
		break;
	}
}

#ifndef _X360
void PasswordEntry::OnKeyCodeTyped( vgui::KeyCode code )
{
	// For PC, this maps space bar to OK and esc to cancel
	switch ( code )
	{
	case KEY_SPACE:
		return OnKeyCodePressed( ButtonCodeToJoystickButtonCode( KEY_XBUTTON_A, CL4DBasePanel::GetSingleton().GetLastActiveUserId() ) );

	case KEY_ESCAPE:
		return OnKeyCodePressed( ButtonCodeToJoystickButtonCode( KEY_XBUTTON_B, CL4DBasePanel::GetSingleton().GetLastActiveUserId() ) );
	}

	BaseClass::OnKeyTyped( code );
}
#endif

void PasswordEntry::OnOpen( )
{
	BaseClass::OnOpen();

	m_bNeedsMoveToFront = true;
}

//=============================================================================
void PasswordEntry::ApplySettings( KeyValues *data )
{
	BaseClass::ApplySettings( data );
	m_hasResourceSize = data->FindKey( "wide" ) && data->FindKey( "tall" );
	m_hasResourcePosition = data->FindKey( "xpos" ) && data->FindKey( "ypos" );
}

void PasswordEntry::LoadLayout()
{
	BaseClass::LoadLayout();

	vgui::Label *pLblTitle = dynamic_cast< vgui::Label* >( FindChildByName( "LblTitle" ) );
	ErrorIfNot( pLblTitle, ( "PasswordEntry Missing Title" ) );


	int screenWidth, screenHeight;
	CL4DBasePanel::GetSingleton().GetSize( screenWidth, screenHeight );

	auto *pOkButton = dynamic_cast<Button *>( FindChildByName( "BtnOk" ) );
	auto *pCancelButton = dynamic_cast<Button *>( FindChildByName( "BtnCancel" ) );
	m_pLblCancelButton->SetVisible( false );
	m_pLblCancelText->SetVisible( false );
	m_pLblOkButton->SetVisible( false );
	m_pLblOkText->SetVisible( false );
	if ( pOkButton ) pOkButton->SetVisible( m_data.bOkButtonEnabled );
	if ( pCancelButton ) pCancelButton->SetVisible( m_data.bCancelButtonEnabled );

	Panel *controls[] = { pLblTitle, m_pLblMessage, m_pInputField,
		m_data.bOkButtonEnabled ? pOkButton : nullptr, m_data.bCancelButtonEnabled ? pCancelButton : nullptr };
	if ( m_hasResourceSize && FitsDialog( this, controls, ARRAYSIZE( controls ) ) )
	{
		if ( !m_hasResourcePosition )
			SetPos( ( screenWidth - GetWide() ) / 2, ( screenHeight - GetTall() ) / 2 );
		return;
	}

	// Stock PasswordEntry.res supplies no frame size and stacks both buttons at (0,0).
	int dialogWidth = m_hasResourceSize ? GetWide() : vgui::scheme()->GetProportionalScaledValueEx( GetScheme(), 100 );

	// need a border gap to inset all controls
	int borderGap = vgui::scheme()->GetProportionalScaledValueEx( GetScheme(), 8 );

	// first solve the size of the parent window
	int titleWide = 0;
	int titleTall = 0;
	int titleX = 0;
	int titleY = 0;

	if ( pLblTitle )
	{
		// account for size of the title and a gap
		pLblTitle->GetPos( titleX, titleY );
		pLblTitle->GetContentSize( titleWide, titleTall );
		int shim = vgui::scheme()->GetProportionalScaledValueEx( GetScheme(), 15 );
		if ( dialogWidth < titleWide + shim )
		{
			dialogWidth = titleWide + shim;
		}
	}

	if ( m_pLblMessage )
	{
		// account for the size of the message and a gap
		int msgWide, msgTall;
		m_pLblMessage->GetContentSize( msgWide, msgTall );

		if ( msgWide > screenWidth - 100 )
		{
			m_pLblMessage->SetWrap( true );
			m_pLblMessage->SetWide( screenWidth - 100 );
			m_pLblMessage->SetTextInset( 0, 0 );
			m_pLblMessage->GetContentSize( msgWide, msgTall );
		}

		int shimX = vgui::scheme()->GetProportionalScaledValueEx( GetScheme(), 20 );
		if ( dialogWidth < msgWide + shimX )
		{
			dialogWidth = msgWide + shimX;
		}
	}

	// In the Xbox, OK/Cancel xbox buttons use the same font and are the same size, use the OK button
	int buttonWide = 0;
	int buttonTall = 0;
	if ( IsX360() )
	{
		m_pLblOkButton->GetContentSize( buttonWide, buttonTall );
	}
	// On the PC, the buttons will be the same size, use the OK button
	if ( IsPC() )
	{
		if ( pOkButton ) pOkButton->GetSize( buttonWide, buttonTall );
		if ( pCancelButton ) buttonTall = MAX( buttonTall, pCancelButton->GetTall() );
		const int cancelWide = pCancelButton && m_data.bCancelButtonEnabled ? pCancelButton->GetWide() : 0;
		dialogWidth = MAX( dialogWidth, cancelWide + buttonWide + 3 * borderGap );
	}

	// Account for input button
	int inputTall = m_pInputField->GetTall();

	int nextY = titleY;

	if ( pLblTitle )
	{
		// horizontally center and vertically inset the title
		pLblTitle->SetPos( ( dialogWidth - titleWide ) / 2, nextY );
		pLblTitle->SetSize( titleWide, titleTall );

		nextY += ( titleTall + borderGap );
	}

	if ( m_pLblMessage )
	{
		// center the message
		int msgWide, msgTall;
		m_pLblMessage->GetContentSize( msgWide, msgTall );
		m_pLblMessage->SetPos( ( dialogWidth - msgWide ) / 2, nextY );
		m_pLblMessage->SetSize( msgWide, msgTall );

		nextY += ( msgTall + borderGap );
	}

	m_pInputField->SetPos( borderGap, nextY );
	m_pInputField->SetSize( dialogWidth - 2 * borderGap, inputTall );

	nextY += ( inputTall + borderGap );

	// Room for buttons
	int nButtonY = nextY;

	nextY += ( buttonTall + borderGap );

	int dialogHeight = m_hasResourceSize ? MAX( nextY, GetTall() ) : nextY;
	SetSize( dialogWidth, dialogHeight );
	if ( !m_hasResourcePosition )
		SetPos( ( screenWidth - dialogWidth ) / 2, ( screenHeight - dialogHeight ) / 2 );

	if ( IsPC() )
	{
		const bool both = m_data.bOkButtonEnabled && m_data.bCancelButtonEnabled && pOkButton && pCancelButton;
		if ( pOkButton )
			pOkButton->SetPos( both ? dialogWidth - borderGap - buttonWide : ( dialogWidth - buttonWide ) / 2, nButtonY );
		if ( pCancelButton )
			pCancelButton->SetPos( both ? borderGap : ( dialogWidth - pCancelButton->GetWide() ) / 2, nButtonY );
	}
}

void PasswordEntry::PaintBackground()
{
	BaseClass::DrawGenericBackground();

	if ( m_bNeedsMoveToFront )
	{
		vgui::ipanel()->MoveToFront( GetVPanel() );
		m_bNeedsMoveToFront = false;
	}
}

//=============================================================================
// returns the usageId, which gets incremented each time this function is called
int PasswordEntry::SetUsageData( const Data_t & data )
{
	m_data = data;

	SetTitle( data.pWindowTitle, false );

	if ( m_pLblMessage )
	{
		m_pLblMessage->DeletePanel();
		m_pLblMessage = NULL;
	}
	m_pLblMessage = new Label( this, "LblMessage", data.pMessageText );

	// tell our base version so input is disabled
	m_OkButtonEnabled = data.bOkButtonEnabled;
	m_CancelButtonEnabled = data.bCancelButtonEnabled;

	if ( UI_IsDebug() )
	{
		Msg( "[L4DUI] PasswordEntry::SetWindowTitle : %s\n", data.pWindowTitle!=NULL ? data.pWindowTitle : "<NULL>" );
		Msg( "[L4DUI] PasswordEntry::SetMessageText : %s\n", data.pMessageText!=NULL ? data.pMessageText : "<NULL>" );
	}

	m_pInputField->SetText( data.m_szCurrentPW );

	// the window may need to be resized.
	LoadLayout();

	return m_usageId = ++sm_currentUsageId;
}


//=============================================================================
void PasswordEntry::ApplySchemeSettings(IScheme *pScheme)
{
	BaseClass::ApplySchemeSettings(pScheme);

	m_pLblOkButton->SetFont( pScheme->GetFont( "GameUIButtons" ) );
	m_pLblCancelButton->SetFont( pScheme->GetFont( "GameUIButtons" ) );

	SetPaintBackgroundEnabled( true );
	LoadLayout();
}

void PasswordEntry::GetPassword( char *buf, size_t bufsize )
{
	m_pInputField->GetText( buf, bufsize );
}

extern ConVar cl_quick_join_panel_fakecount;
extern ConVar cl_quick_join_scroll_rate;
extern ConVar cl_quick_join_scroll_max;

static void TestPasswordCallback()
{
	const bool live = CL4DBasePanel::GetSingleton().GetWindow( WT_PASSWORDENTRY ) != nullptr;
	Msg( "[GameUI] password callback=%s\n", live ? "pass" : "fail" );
}

CON_COMMAND( Test_UILayout, "Inspect password and video layouts in isolated UI tests." )
{
	if ( !CommandLine()->FindParm( "-testscript" ) || args.ArgC() != 2 ||
		( !CommandLine()->FindParm( "-localbaseline" ) && !CommandLine()->FindParm( "-readonlyaddons" ) &&
		  !CommandLine()->FindParm( "-testworkshop" ) ) )
		return;
	auto &panel = CL4DBasePanel::GetSingleton();
	auto *parent = panel.GetWindow( panel.GetActiveWindowType() );
	if ( !V_stricmp( args[1], "password" ) && !panel.GetWindow( WT_PASSWORDENTRY ) )
	{
		auto *dialog = static_cast<PasswordEntry *>( panel.OpenWindow( WT_PASSWORDENTRY, parent, true ) );
		if ( !dialog ) return;
		PasswordEntry::Data_t data;
		data.pWindowTitle = "#L4D360UI_PasswordEntry_Title";
		data.pMessageText = "#L4D360UI_PasswordEntry_Prompt";
		data.bOkButtonEnabled = data.bCancelButtonEnabled = true;
		data.pfnOkCallback = data.pfnCancelCallback = TestPasswordCallback;
		dialog->SetUsageData( data );
	}
	else if ( !V_stricmp( args[1], "quickjoin_zero" ) )
	{
		cl_quick_join_scroll_rate.SetValue( 0 );
		cl_quick_join_scroll_max.SetValue( -1 );
		cl_quick_join_panel_fakecount.SetValue( 6 );
	}
	else if ( !V_stricmp( args[1], "quickjoin" ) )
		cl_quick_join_panel_fakecount.SetValue( 6 );
	else if ( !V_stricmp( args[1], "cancel" ) )
	{
		auto *dialog = static_cast<PasswordEntry *>( panel.GetWindow( WT_PASSWORDENTRY ) );
		if ( dialog && dialog->IsVisible() && dialog->GetUsageData().pfnCancelCallback == TestPasswordCallback )
		{
			vgui::DHANDLE<CL4DFrame> previous;
			previous = dialog->GetNavBack();
			static_cast<Panel *>( dialog )->OnCommand( "Cancel" );
			const bool restored = !panel.GetWindow( WT_PASSWORDENTRY ) && previous.Get() &&
				previous->IsVisible() && previous.Get() == panel.GetWindow( panel.GetActiveWindowType() );
			Msg( "[GameUI] password cancel=%s\n", restored ? "pass" : "fail" );
		}
		else if ( parent && parent == panel.GetWindow( WT_VIDEO ) )
			static_cast<Panel *>( parent )->OnCommand( "Cancel" );
	}
	else if ( parent && !V_stricmp( args[1], "filter" ) && parent == panel.GetWindow( WT_VIDEO ) )
	{
		if ( auto *filter = parent->FindChildByName( "DrpFiltering" ) )
			filter->OnCommand( "FlmFiltering" );
	}
	else if ( !V_stricmp( args[1], "video" ) && !panel.GetWindow( WT_VIDEO ) )
		panel.OpenWindow( WT_VIDEO, parent, true );
	else if ( parent && !V_stricmp( args[1], "advanced" ) && parent == panel.GetWindow( WT_VIDEO ) )
		static_cast<Panel *>( parent )->OnCommand( "ShowAdvanced" );
}

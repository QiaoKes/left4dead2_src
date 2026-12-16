//========= Copyright © 1996-2008, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
//=====================================================================================//

#include "uigamedata.h"
#include "confirmation_layout.h"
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
	BaseClass( parent, panelName, true, true, false ),
	m_pLblMessage( 0 ),
	m_pLblCheckBox( 0 ),
	m_data(),
	m_usageId( 0 ),
	m_pCheckBox( 0 ),
	m_bNeedsMoveToFront( false ),
	m_bResourceDialog( false )
{
	SetProportional( true );

	m_bShouldBeModalInputFocus = true; // Generic confirmation windows are modal

	m_pLblOkButton = new vgui::Label( this, "LblOkButton", "#GameUI_Icons_A_3DBUTTON" );
	m_pLblOkText = new vgui::Label( this, "LblOkText", "#L4D360UI_Ok" );
	m_pLblCancelButton = new vgui::Label( this, "LblCancelButton", "#GameUI_Icons_B_3DBUTTON" );
	m_pLblCancelText = new vgui::Label( this, "LblCancelText", "#L4D360UI_Cancel" );
	m_pPnlLowerGarnish = new vgui::Panel( this, "PnlLowerGarnish" );

	SetTitle( "", false );
	SetDeleteSelfOnClose( true );
	SetLowerGarnishEnabled( false );
	SetMoveable( false );
}

//=============================================================================
GenericConfirmation::~GenericConfirmation()
{
	delete m_pLblMessage;
	delete m_pLblOkButton;
	delete m_pLblOkText;
	delete m_pLblCancelButton;
	delete m_pLblCancelText;
	delete m_pPnlLowerGarnish;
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

static int MeasureConfirmationButton( Button *button, bool visible, int padding )
{
	if ( !button )
		return 0;

	button->SetVisible( visible );
	if ( !visible )
		return 0;

	int wide, tall;
	button->GetContentSize( wide, tall );
	return wide + padding;
}

//=============================================================================
void GenericConfirmation::LoadLayout()
{
	BaseClass::LoadLayout();

	// The current PC resource supplies its own vertical button stack, arrows,
	// text bounds and fonts. Older compact skins can omit the arrows.
	Panel *forward = FindChildByName( "IconForwardArrow" );
	Panel *back = FindChildByName( "IconBackArrow" );
	Button *okButton = dynamic_cast<Button *>( FindChildByName( "BtnOK" ) );
	Button *cancelButton = dynamic_cast<Button *>( FindChildByName( "BtnCancel" ) );
	// PC uses the compact modal frame. The resource footer requires the console footer panel.
	m_bResourceDialog = false;
	m_LblTitle->SetVisible( !m_bResourceDialog );
	if ( forward ) forward->SetVisible( m_bResourceDialog && m_data.bOkButtonEnabled );
	if ( back ) back->SetVisible( m_bResourceDialog && m_data.bCancelButtonEnabled );
	if ( okButton ) okButton->SetVisible( false );
	if ( cancelButton ) cancelButton->SetVisible( false );
	if ( m_bResourceDialog )
	{
		m_pLblOkButton->SetVisible( false );
		m_pLblOkText->SetVisible( false );
		m_pLblCancelButton->SetVisible( false );
		m_pLblCancelText->SetVisible( false );
		okButton->SetVisible( m_data.bOkButtonEnabled );
		cancelButton->SetVisible( m_data.bCancelButtonEnabled );
		if ( m_pCheckBox ) m_pCheckBox->SetVisible( true );
		if ( m_pLblCheckBox ) m_pLblCheckBox->SetVisible( true );
		SetupAsDialogStyle();
		return;
	}

	int screenWidth, screenHeight;
	CL4DBasePanel::GetSingleton().GetSize( screenWidth, screenHeight );

	int dialogWidth = vgui::scheme()->GetProportionalScaledValueEx( GetScheme(), 100 );
	int dialogHeight = vgui::scheme()->GetProportionalScaledValueEx( GetScheme(), 66 );

	// need a border gap to inset all controls
	int borderGap = vgui::scheme()->GetProportionalScaledValueEx( GetScheme(), 8 );

	int checkBoxGap = 0;

	// first solve the size of the parent window
	int titleWide = 0;
	int titleTall = 0;
	vgui::Label *pLblTitle = dynamic_cast< vgui::Label* >( FindChildByName( "LblTitle" ) );
	if ( pLblTitle )
	{
		// account for size of the title and a gap
		pLblTitle->GetContentSize( titleWide, titleTall );
		int shim = vgui::scheme()->GetProportionalScaledValueEx( GetScheme(), IsPC() ? 90 : 15 );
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

		int shimX = vgui::scheme()->GetProportionalScaledValueEx( GetScheme(), IsPC() ? 80 : 20 );
		int shimY = vgui::scheme()->GetProportionalScaledValueEx( GetScheme(), 50 );
		if ( dialogWidth < msgWide + shimX )
		{
			dialogWidth = msgWide + shimX;
		}
		if ( dialogHeight < msgTall + shimY )
		{
			dialogHeight = msgTall + shimY;
		}

		if ( m_pCheckBox )
		{
			int boxWide, boxTall;
			m_pCheckBox->GetContentSize( boxWide, boxTall );
			checkBoxGap = boxTall * 2;
			dialogHeight += checkBoxGap;
		}
	}


	// In the Xbox, OK/Cancel xbox buttons use the same font and are the same size, use the OK button
	int buttonWide = 0;
	int buttonTall = 0;
	if ( IsX360() )
	{
		m_pLblOkButton->GetContentSize( buttonWide, buttonTall );
	}
	// PC resources can specify different heights for OK and Cancel.
	vgui::Button *pOkButton = NULL;
	vgui::Button *pCancelButton = NULL;
	if ( IsPC() )
	{
		pOkButton = okButton;
		pCancelButton = cancelButton;
		if ( pOkButton && m_data.bOkButtonEnabled )
			buttonTall = pOkButton->GetTall();
		if ( pCancelButton && m_data.bCancelButtonEnabled && pCancelButton->GetTall() > buttonTall )
			buttonTall = pCancelButton->GetTall();
	}

	if ( m_data.bOkButtonEnabled || m_data.bCancelButtonEnabled )
	{
		// account for the buttons
		dialogHeight += IsPC() ? buttonTall : vgui::scheme()->GetProportionalScaledValueEx( GetScheme(), buttonTall );
		dialogHeight += borderGap;
	}

	// don't get smaller than a minimum width
	int minWidth = vgui::scheme()->GetProportionalScaledValueEx( GetScheme(), 235 );
	if ( dialogWidth < minWidth )
		dialogWidth = minWidth;

	// now have final dialog dimensions, center the dialog
	SetPos( ( screenWidth - dialogWidth ) / 2, ( screenHeight - dialogHeight ) / 2 );
	SetSize( dialogWidth, dialogHeight );

	if ( pLblTitle )
	{
		// horizontally center and vertically inset the title
		pLblTitle->SetPos( ( dialogWidth - titleWide ) / 2, borderGap );
		pLblTitle->SetSize( titleWide, titleTall );
	}

	if ( m_pLblMessage )
	{
		// center the message
		int msgWide, msgTall;
		m_pLblMessage->GetContentSize( msgWide, msgTall );
		m_pLblMessage->SetPos( ( dialogWidth - msgWide ) / 2, ( dialogHeight - checkBoxGap - msgTall ) / 2 );
		m_pLblMessage->SetSize( msgWide, msgTall );

		if ( m_pCheckBox )
		{
			int boxWide, boxTall;
			m_pCheckBox->GetContentSize( boxWide, boxTall );
			m_pCheckBox->SetVisible( true );

			int boxX = ( dialogWidth - boxWide ) / 2;
			int boxY = ( dialogHeight - checkBoxGap - msgTall ) / 2 + msgTall + checkBoxGap / 2;

			if ( m_pLblCheckBox )
			{
				int lblCheckBoxWide, lblCheckBoxTall;
				m_pLblCheckBox->GetContentSize( lblCheckBoxWide, lblCheckBoxTall );
				boxX = ( dialogWidth - ( boxWide + lblCheckBoxWide ) ) / 2;

				m_pLblCheckBox->SetVisible( true );
				m_pLblCheckBox->SetPos( boxX + boxWide, boxY );
				m_pLblCheckBox->SetSize( lblCheckBoxWide, lblCheckBoxTall );
			}
			
			m_pCheckBox->SetPos( boxX, boxY );
		}

	}

	if ( IsX360() )
	{
		// the OK/Cancel button icons and text are for 360 only
		// they just refer to the A/B buttons on controller
		m_pLblCancelButton->SetVisible( m_data.bCancelButtonEnabled );
		m_pLblCancelText->SetVisible( m_data.bCancelButtonEnabled );
		m_pLblOkButton->SetVisible( m_data.bOkButtonEnabled );
		m_pLblOkText->SetVisible( m_data.bOkButtonEnabled );
	
		if ( m_data.bCancelButtonEnabled || m_data.bOkButtonEnabled )
		{
			// The xbox has to assemble a graphic icon and text to the right of it.
			// Calculate the positions for proper centering. The scripts can't do this.
			// The buttons are the same size, but the text size varies, thus the calculations.
			// Before I got to it, it was hardcoded, and it looked noob (crap) aligned in every case except for 1.
			// The buttons are aligned to the left and right bottom edges
			int buttonY = dialogHeight - borderGap - buttonTall;
			int textY = buttonY + buttonTall/2;

			// when only one button is enabled, center that button
			vgui::Label *pLblButton = NULL;
			vgui::Label *pLblText = NULL;
			bool bSingleButton = false;
			if (  m_data.bCancelButtonEnabled && !m_data.bOkButtonEnabled )
			{
				// cancel is centered
				bSingleButton = true;
				pLblButton = m_pLblCancelButton;
				pLblText = m_pLblCancelText;
			}
			else if ( !m_data.bCancelButtonEnabled && m_data.bOkButtonEnabled )
			{
				// OK is centered
				bSingleButton = true;
				pLblButton = m_pLblOkButton;
				pLblText = m_pLblOkText;
			}
			
			if ( bSingleButton )
			{
				// center the button and its text
				// only the cancel button should be visible, center CANCEL
				int textWide, textTall;
				pLblText->GetContentSize( textWide, textTall );
				int totalWidth = 5*buttonWide/4 + textWide;
				int buttonX = ( dialogWidth - totalWidth ) / 2;
				pLblButton->SetPos( buttonX, buttonY );
				pLblButton->SetSize( buttonWide, buttonTall );
				int textX = buttonX + 5*buttonWide/4;
				// back up half the text height
				textY -= textTall/2;
				pLblText->SetPos( textX, textY );
			}
			else
			{
				// Both buttons enabled
				// Align the CANCEL button to the bottom left edge
				int buttonX = buttonWide;
				m_pLblCancelButton->SetPos( buttonX, buttonY );
				m_pLblCancelButton->SetSize( buttonWide, buttonTall );

				// advance past the button and a gap
				int textX = buttonX + 5*buttonWide/4;
				int textWide, textTall;
				m_pLblCancelText->GetContentSize( textWide, textTall );
				// back up half the text height
				textY -= textTall/2;
				m_pLblCancelText->SetPos( textX, textY );

				// Align the OK text to the bottom right edge
				m_pLblOkText->GetContentSize( textWide, textTall );
				textX = dialogWidth - buttonWide - textWide;
				// back up by the text width
				m_pLblOkText->SetPos( textX, textY );
				// back up by the button width and a gap
				m_pLblOkButton->SetPos( textX - 5*buttonWide/4, buttonY );
				m_pLblOkButton->SetSize( buttonWide, buttonTall );
			}
		}
	}
	else
	{
		m_pLblCancelButton->SetVisible( false );
		m_pLblCancelText->SetVisible( false );
		m_pLblOkButton->SetVisible( false );
		m_pLblOkText->SetVisible( false );
	}

	if ( IsPC() )
	{
		// Short localized labels used to restore the .res width (200 each)
		// in a dialog as narrow as 235. Measure both labels before positioning.
		const int ok = MeasureConfirmationButton( pOkButton, m_data.bOkButtonEnabled, borderGap );
		const int cancel = MeasureConfirmationButton( pCancelButton, m_data.bCancelButtonEnabled, borderGap );
		const int minimum = scheme()->GetProportionalScaledValueEx( GetScheme(), 45 );
		const int inset = dialogWidth > minWidth ? scheme()->GetProportionalScaledValueEx( GetScheme(), 40 ) : 0;
		const ConfirmationRow row = LayoutConfirmationRow( dialogWidth, borderGap, minimum, ok, cancel, inset );
		const int y = dialogHeight - borderGap - buttonTall;
		if ( ok )
			pOkButton->SetBounds( row.okX, y, row.okWidth, buttonTall );
		if ( cancel )
			pCancelButton->SetBounds( row.cancelX, y, row.cancelWidth, buttonTall );
	}
}

//=============================================================================
void GenericConfirmation::PaintBackground()
{
	if ( m_bResourceDialog )
	{
		wchar_t title[256] = {};
		m_LblTitle->GetText( title, sizeof( title ) );
		BaseClass::DrawDialogBackground( NULL, title, NULL, NULL );
	}
	else
		BaseClass::DrawGenericBackground();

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

	LoadLayout();

	SetPaintBackgroundEnabled( true );
	if ( m_bResourceDialog ) return;

	//
	// Override title and msg font
	//
	m_pLblOkButton->SetFont( pScheme->GetFont( "GameUIButtonsMini", true ) );
	m_pLblCancelButton->SetFont( pScheme->GetFont( "GameUIButtonsMini", true ) );

	m_hTitleFont = pScheme->GetFont( "MainBold", true );
	m_hMessageFont = pScheme->GetFont( "Default", true );

	if ( m_LblTitle )
	{
		m_LblTitle->SetFont( m_hTitleFont );
	}

	if ( m_pLblMessage )
	{
		m_pLblMessage->SetFont( m_hMessageFont );
	}

	if ( m_pLblCheckBox )
	{
		m_pLblCheckBox->SetFont( m_hMessageFont );
	}
}

#ifndef _X360
// Exercise the actual resource button commands without disconnecting a session.
static void TestConfirmationOK() { Msg( "[GameUI] confirmation callback=ok\n" ); }
static void TestConfirmationCancel() { Msg( "[GameUI] confirmation callback=cancel\n" ); }

CON_COMMAND( Test_Confirmation, "Check the localized leave dialog in an isolated test script: open, ok, cancel." )
{
	if ( !CommandLine()->FindParm( "-localbaseline" ) || !CommandLine()->FindParm( "-testscript" ) ||
	     args.ArgC() != 2 )
		return;

	CL4DBasePanel &panel = CL4DBasePanel::GetSingleton();
	auto *dialog = static_cast< GenericConfirmation* >( panel.GetWindow( WT_GENERICCONFIRMATION ) );
	if ( !Q_stricmp( args[1], "open" ) && !dialog )
	{
		dialog = static_cast< GenericConfirmation* >( panel.OpenWindow( WT_GENERICCONFIRMATION,
			panel.GetWindow( panel.GetActiveWindowType() ), false ) );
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
	if ( !dialog->IsVisible() || !inside( ok, a ) || !inside( cancel, b ) || !a.Separate( b ) )
	{
		Warning( "[GameUI] confirmation bounds=fail\n" );
		return;
	}
	Msg( "[GameUI] confirmation bounds=pass style=%s ok=%d,%d,%d,%d cancel=%d,%d,%d,%d\n",
		dialog->UsesResourceDialog() ? "resource" : "compact",
		a.x, a.y, a.w, a.h, b.x, b.y, b.w, b.h );
	if ( !Q_stricmp( args[1], "ok" ) )
		ok->DoClick();
	else if ( !Q_stricmp( args[1], "cancel" ) )
		cancel->DoClick();
}
#endif

/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// FILE: OnlineHead.cpp ///////////////////////////////////////////////////////////////////////////
//
// The online pages' tabs, settings key and power menu.  See OnlineHead.h.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include <vector>

#include "Common/GameEngine.h"
#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "GameClient/Display.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/MessageBox.h"
#include "GameClient/Mouse.h"
#include "GameClient/OnlineHead.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/OnlinePlay.h"
#include "GameClient/Shell.h"
#include "GameClient/TouchUI.h"
#include "GameClient/UIStyle.h"
#include "GameClient/WindowLayout.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/GameSpy/MainMenuUtils.h"
#include "GameNetwork/Online/OnlineProfile.h"
#include "GameNetwork/Online/OnlineQueues.h"

struct HeadTab
{
	UIStyle::OnlineTab tab;
	UnicodeString words;
	IRegion2D box;
};
static std::vector<HeadTab> s_tabs;
static Int s_tabText = HOME_TAB_TEXT;			///< the size they all fit at
static IRegion2D s_gear, s_power;
static IRegion2D s_online;						///< the offline game's key to the online one

static OnlinePlayPage s_page;
static GameWindow *s_head = NULL;
static GameWindow *s_menu = NULL;					///< the power menu, over the whole page while it is open
static HomePress s_signIn = NULL;
static Bool s_isOverBar = FALSE;
static Bool s_hasMissions = FALSE, s_hasPass = FALSE;		///< as the server last said, for a page that was cut off
static Bool s_optionsOpen = FALSE;

static Bool menuOpen( void )
{
	return s_menu && !s_menu->winIsHidden();
}

/// one of the offline game's pages (SoloShell.h)
static Bool isSolo( void )
{
	return s_page.tab >= UIStyle::SOLO_TAB_HOME;
}

/// -nomultiplayer, the launcher's Play past a waiting update
static Bool isLocked( UIStyle::OnlineTab tab )
{
	return tab == UIStyle::SOLO_TAB_LAN && TheGlobalData->m_noMultiplayer;
}

static Bool isHeld( void )
{
	return onlinePlayWaiting() || ( s_page.busy && s_page.busy() );
}

/// Where the page's own head is, or the home's board where a bar covers that one (a menu board narrower than 16:9)
static Bool standsOnMenuBoard( void )
{
	if (!s_page.menuBoard || !s_isOverBar || TouchUI_enabled())
		return s_page.menuBoard;
	homeStandOn( TRUE );
	const Int rule = homeRect( 0, UIStyle::MENU_HEADER_RULE, 0, 0 ).lo.y;
	homeStandOn( FALSE );
	return rule <= homeBarPane().lo.y;
}

//-------------------------------------------------------------------------------------------------
// The tabs and the two keys.
//-------------------------------------------------------------------------------------------------

/// the tabs from left on in room, at that size: as wide as each other, else as their words ask and a share of the rest.
/// FALSE when the words want more, unless they are to be shortened
static Bool standTabs( Int left, Int room, Int text, Bool isShortened )
{
	enum { WIDEST = 162, SOLO_WIDEST = 188, TOUCH_WIDEST = 236, GAP = 8, PAD = 20, MOST_SHARE = 24 };
	const Int count = (Int)s_tabs.size(), gap = homeHeadPx( GAP ), widestDrawn = TouchUI_enabled() ? TOUCH_WIDEST : isSolo() ? SOLO_WIDEST : WIDEST;
	const Int equal = min( homeHeadPx( (Real)widestDrawn ), ( room + gap ) / count - gap );
	GameFont *font = homeHeadFont( text, TRUE );
	std::vector<Int> widths( count );
	Int widest = 0, all = ( count - 1 ) * gap;
	for (Int i = 0; i < count; ++i)
	{
		widths[ i ] = homeWidth( s_tabs[ i ].words, font ) + homeHeadPx( PAD );
		widest = max( widest, widths[ i ] );
		all += widths[ i ];
	}
	const Bool isEqual = widest <= equal || isShortened;
	if (!isEqual && all > room)
		return FALSE;
	const Int share = min( ( room - all ) / count, homeHeadPx( MOST_SHARE ) );
	for (Int i = 0; i < count; ++i)
	{
		IRegion2D &box = s_tabs[ i ].box;
		box.lo.x = left;
		box.hi.x = left + ( isEqual ? equal : widths[ i ] + share );
		left = box.hi.x + gap;
	}
	s_tabText = text;
	return TRUE;
}

/// beside the title where the drawings have them; 4:3 has no room for that, and they start nearer the title and end
/// nearer the keys, the server's words leaving first the city and then the count
static void fitTabs( void )
{
	enum { TABS_LEFT = 440, SERVER_ROOM = 250, TITLE_GAP = 32, SERVER_LEAST = 150, LEAST_TEXT = 14 };		// a ping of three digits and its light
	const Int drawnLeft = homeRect( TABS_LEFT, 0, 0, 0 ).lo.x, nearLeft = min( drawnLeft, homeTitleRight() + homeHeadPx( TITLE_GAP ) );
	const Int soloEnd = ( OnlineIsEnabled() ? s_online.lo.x : s_gear.lo.x ) - homeHeadPx( TITLE_GAP );
	const Int drawnEnd = isSolo() ? soloEnd : s_gear.lo.x - homeHeadPx( SERVER_ROOM );
	const Int nearRoom = ( isSolo() ? soloEnd : s_gear.lo.x - homeHeadPx( SERVER_LEAST ) ) - nearLeft;
	for (Int text = HOME_TAB_TEXT; text >= LEAST_TEXT; --text)
		if (standTabs( drawnLeft, drawnEnd - drawnLeft, text, FALSE ))
			return;
	for (Int text = HOME_TAB_TEXT; text >= LEAST_TEXT; --text)
		if (standTabs( nearLeft, nearRoom, text, FALSE ))
			return;
	standTabs( nearLeft, nearRoom, LEAST_TEXT, TRUE );
}

static void addTab( UIStyle::OnlineTab tab, const char *label )
{
	HeadTab added;
	added.tab = tab;
	added.words = UIStyle::capitals( TheGameText->fetch( label ) );
	s_tabs.push_back( added );
}

static void addOnlineTabs( void )
{
	if (s_signIn == NULL)
	{
		s_hasMissions = OnlineCoopAvailable();
		s_hasPass = OnlineLevelsAvailable();
	}
	addTab( UIStyle::ONLINE_TAB_HOME, "GUI:OnlineTabHome" );
	addTab( UIStyle::ONLINE_TAB_CUSTOM, "GUI:OnlineTabCustom" );
	if (s_hasMissions)
		addTab( UIStyle::ONLINE_TAB_MISSIONS, "GUI:OnlineHubMissions" );
	addTab( UIStyle::ONLINE_TAB_LADDER, "GUI:OnlineLadderButton" );
	if (s_hasPass)
		addTab( UIStyle::ONLINE_TAB_PASS, "GUI:OnlineTabPass" );
	addTab( UIStyle::ONLINE_TAB_SKINS, "GUI:OnlineSkinsButton" );
}

static void addSoloTabs( void )
{
	addTab( UIStyle::SOLO_TAB_HOME, "GUI:OnlineTabHome" );
	addTab( UIStyle::SOLO_TAB_SKIRMISH, "GUI:Skirmish" );
	addTab( UIStyle::SOLO_TAB_MISSIONS, "GUI:OnlineHubMissions" );
	addTab( UIStyle::SOLO_TAB_LAN, "GUI:SoloTabLan" );
	addTab( UIStyle::SOLO_TAB_SAVED, "GUI:SoloTabSaved" );
}

static void layHead( void )
{
	s_tabs.clear();
	if (isSolo())
		addSoloTabs();
	else
		addOnlineTabs();

	homeStandOn( standsOnMenuBoard() );
	if (TouchUI_enabled())
	{
		s_gear = homeRect( 1684, 42, 1768, 98 );
		s_power = homeRect( 1776, 42, 1860, 98 );
	}
	else
	{
		s_gear = homeRect( 1776, 50, 1814, 88 );
		s_power = homeRect( 1822, 50, 1860, 88 );
		s_online = homeRect( 1580, 50, 1764, 88 );
	}
	fitTabs();
	for (size_t i = 0; i < s_tabs.size(); ++i)
	{
		s_tabs[ i ].box.lo.y = s_gear.lo.y;
		s_tabs[ i ].box.hi.y = s_gear.hi.y;
	}
	homeHeadRoom( s_tabs.back().box.hi.x, s_gear.lo.x );
	homeStandOn( FALSE );
}

/// what a finger hits: from the screen's top to the header's rule
static IRegion2D pressedPart( const IRegion2D &pane, const IRegion2D &box )
{
	IRegion2D hit = box;
	if (TouchUI_enabled())
	{
		hit.lo.y = pane.lo.y;
		hit.hi.y = pane.hi.y;
	}
	return hit;
}

static void pressTab( Int tab )
{
	if (isHeld() || isLocked( (UIStyle::OnlineTab)tab ))
		return;
	if (tab == s_page.tab)
	{
		// what lies open over the page he asks for
		if (isSolo())
			s_page.escape();
		else
			onlinePlayEscape();
	}
	else if (s_signIn)
		s_signIn( 0 );
	else
		UIStyle::onlineTabPress( (UIStyle::OnlineTab)tab, s_page.leave );
}

Bool onlineHeadPress( UIStyle::OnlineTab tab )
{
	if (s_page.parent == NULL)
		return FALSE;
	pressTab( tab );
	return TRUE;
}

/// the game's settings over the page, which goes on under them: the connection, a search and his room with it
static void pressGear( Int )
{
	if (onlinePlayWaiting() || TheShell->getOptionsLayout( FALSE ))
		return;
	WindowLayout *options = TheShell->getOptionsLayout( TRUE );
	if (options == NULL)
		return;
	options->runInit();
	options->hide( FALSE );
	options->bringForward();
	s_optionsOpen = TRUE;
	if (TouchUI_enabled())
		s_page.parent->winHide( TRUE );		// a phone's settings are glass from edge to edge
}

static void closeMenu( void )
{
	if (s_menu)
		s_menu->winHide( TRUE );
}

/// to the online game's sign-in, as the launcher's own key opens it
static void pressOnline( Int )
{
	if (!isHeld())
		StartPatchCheck();
}

static void pressPower( Int )
{
	if (menuOpen())
		closeMenu();
	else if (s_menu)
	{
		s_menu->winHide( FALSE );
		s_menu->winBringToTop();
	}
}

static void drawIconKey( GameWindow *window, const IRegion2D &pane, const IRegion2D &box, const char *icon, Bool open, HomePress press )
{
	enum { ICON = 22, GROUND = 120, LIT = 90 };
	const IRegion2D hit = pressedPart( pane, box );
	const Bool isLit = open || homeHovered( window, hit );
	homeFill( box, isLit ? UIStyle::withAlpha( UIStyle::EDGE, LIT ) : GameMakeColor( 0, 0, 0, GROUND ) );
	homeEdge( box, isLit ? UIStyle::EDGE_LIT : UIStyle::EDGE );
	homeIcon( icon, ( box.lo.x + box.hi.x ) / 2, ( box.lo.y + box.hi.y ) / 2, ICON, UIStyle::INK );
	homeCell( window, hit, press );
}

static void drawHead( GameWindow *window, WinInstanceData *instData )
{
	const IRegion2D pane = homePaneBegin( window );
	const Bool onMenuBoard = standsOnMenuBoard();
	homeStandOn( onMenuBoard );
	if (onMenuBoard != s_page.menuBoard)
	{
		// the page's own head lies under the bar: this one is whole
		enum { GROUND = 235 };
		homeFill( pane, GameMakeColor( 8, 12, 18, GROUND ) );
		UIStyle::litLine( pane.lo.x, pane.hi.y - homeHeadPx( 2 ), pane.hi.x - pane.lo.x, homeHeadPx( 2 ), UIStyle::FRAME );
		homeHeadWords();
	}
	for (size_t i = 0; i < s_tabs.size(); ++i)
	{
		const HeadTab &tab = s_tabs[ i ];
		GameWindow *master = UIStyle::onlineTabWindow( tab.tab );
		const Bool open = tab.tab == s_page.tab, live = open || s_signIn || ( master ? master->winGetEnabled() : !isLocked( tab.tab ) );
		const IRegion2D hit = pressedPart( pane, tab.box );
		UIStyle::menuTab( tab.box, NULL, open, live && !open && homeHovered( window, hit ) );
		homeWords( tab.words, homeHeadFont( s_tabText, TRUE ), ( tab.box.lo.x + tab.box.hi.x ) / 2, ( tab.box.lo.y + tab.box.hi.y ) / 2,
			open ? UIStyle::ACTIVE : live ? UIStyle::INK : UIStyle::MUTED, HOME_CENTRE, tab.box.hi.x - tab.box.lo.x - homeHeadPx( 8 ) );
		if (live)
			homeCell( window, hit, pressTab, tab.tab );
		else if (isLocked( tab.tab ) && homeHovered( window, hit ))
			TheMouse->setCursorTooltip( TheGameText->fetch( "TOOLTIP:MainMenuMultiLocked" ) );
	}
	if (isSolo() && OnlineIsEnabled())
		homeKey( window, s_online, UIStyle::capitals( TheGameText->fetch( "GUI:OnlineLabel" ) ), pressOnline, 0, TRUE, HOME_TAB_TEXT );
	drawIconKey( window, pane, s_gear, "Gear", s_optionsOpen, pressGear );
	drawIconKey( window, pane, s_power, "Power", menuOpen(), pressPower );
	homeStandOn( FALSE );
}

//-------------------------------------------------------------------------------------------------
// The power menu.
//-------------------------------------------------------------------------------------------------
enum PowerDeed { DEED_EDITOR, DEED_CREDITS, DEED_SINGLE, DEED_REPLAYS, DEED_SIGN_OUT, DEED_QUIT, POWER_DEEDS };		// a rule stands over the last two
static const struct { const char *label, *icon; } POWER_ROWS[ POWER_DEEDS ] = { { "GUI:SoloWorldBuilder", "Map" }, { "GUI:SoloCredits", "Leader" },
	{ "GUI:OnlinePowerSingle", "Graphics" }, { "GUI:SPReplays", "Replay" }, { "GUI:OnlinePowerSignOut", "Leave" }, { "GUI:OnlinePowerQuit", "Power" } };

static Bool hasDeed( Int deed )
{
	if (deed == DEED_QUIT)
		return TRUE;
	if (isSolo())
		return deed <= DEED_CREDITS;
	return deed > DEED_CREDITS && ( deed != DEED_SIGN_OUT || s_signIn == NULL );
}

static void quitGame( void )
{
	TheGameEngine->setQuitting( TRUE );
	if (TheGameLogic->isInGame())
		TheMessageStream->appendMessage( GameMessage::MSG_CLEAR_GAME_DATA );		// the shell map
}

/// off the service by way of the home, which alone says goodbye to it
static void leaveService( Int deed )
{
	if (deed == DEED_SIGN_OUT)
		WOLWelcomeMenuSignOut();
	else
		WOLWelcomeMenuGoToMainMenu( deed == DEED_REPLAYS );
	UIStyle::onlineTabPress( UIStyle::ONLINE_TAB_HOME, s_page.leave );
}

static void pressDeed( Int deed )
{
	closeMenu();
	if (isHeld())
		return;
	if (deed == DEED_QUIT)
		QuitMessageBoxYesNo( TheGameText->fetch( "GUI:MainMenuExitTitle" ), TheGameText->fetch( "GUI:MainMenuExitMessage" ), quitGame, NULL );
	else if (deed == DEED_EDITOR)
		MainMenuOpenWorldBuilder();
	else if (deed == DEED_CREDITS)
		TheShell->push( "Menus/CreditsMenu.wnd" );
	else
		onlinePlayLeaveRoom( leaveService, deed );
}

static void drawMenu( GameWindow *window, WinInstanceData *instData )
{
	enum { WIDE = 400, PAD = 5, ROW = 44, TOUCH_ROW = 70, RULE_BAND = 6, RULE_INSET = 16, ICON_CENTRE = 34, ICON = 20, TEXT_LEFT = 62, TEXT_PAD = 18, UNDER_KEY = 8 };
	const IRegion2D pane = homePaneBegin( window );
	homeCell( window, pane, pressPower );
	homeStandOn( standsOnMenuBoard() );
	const Int row = TouchUI_enabled() ? TOUCH_ROW : ROW;
	Int rows = 0;
	for (Int deed = 0; deed < POWER_DEEDS; ++deed)
		rows += hasDeed( deed );
	IRegion2D box;
	box.hi.x = s_power.hi.x;
	box.lo.x = box.hi.x - homePx( WIDE );
	box.lo.y = s_power.hi.y + homeHeadPx( UNDER_KEY );
	box.hi.y = box.lo.y + homePx( (Real)( 2 * PAD + rows * row + RULE_BAND ) );
	homeFill( box, GameMakeColor( 8, 12, 18, 255 ) );
	homeEdge( box, UIStyle::EDGE );
	homeCell( window, box, NULL );
	Int top = PAD;
	for (Int deed = 0; deed < POWER_DEEDS; ++deed)
	{
		if (deed == DEED_SIGN_OUT)
		{
			const IRegion2D rule = homeIn( box, RULE_INSET, (Real)( top + RULE_BAND / 2 ), WIDE - RULE_INSET, 0 );
			TheDisplay->drawFillRect( rule.lo.x, rule.lo.y, rule.hi.x - rule.lo.x, 1, UIStyle::FRAME );
			top += RULE_BAND;
		}
		if (!hasDeed( deed ))
			continue;
		const IRegion2D at = homeIn( box, 1, (Real)top, WIDE - 1, (Real)( top + row ) );
		const Int middle = ( at.lo.y + at.hi.y ) / 2;
		const Bool hovered = homeHovered( window, at );
		if (hovered)
			UIStyle::menuRow( at, UIStyle::ROW_HOVER );
		homeIcon( POWER_ROWS[ deed ].icon, homeIn( box, ICON_CENTRE, 0, 0, 0 ).lo.x, middle, ICON, hovered ? UIStyle::INK : UIStyle::MUTED );
		homeWords( TheGameText->fetch( POWER_ROWS[ deed ].label ), homeFont( UIStyle::MENU_TEXT_BODY ), homeIn( box, TEXT_LEFT, 0, 0, 0 ).lo.x, middle,
			UIStyle::INK, HOME_LEFT, homePx( WIDE - TEXT_LEFT - TEXT_PAD ) );
		homeCell( window, at, pressDeed, deed );
		top += row;
	}
	homeStandOn( FALSE );
}

//-------------------------------------------------------------------------------------------------
// The windows.
//-------------------------------------------------------------------------------------------------
static WindowMsgHandledType headSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	switch (msg)
	{
		case GWM_DESTROY:
			if (window == s_head)
				s_head = NULL;
			else if (window == s_menu)
				s_menu = NULL;
			return MSG_HANDLED;
		case GWM_INPUT_FOCUS:
			// the page keeps the keyboard
			if (mData1 == TRUE)
				*(Bool *)mData2 = FALSE;
			return MSG_HANDLED;
		default:
			return MSG_IGNORED;
	}
}

static void placeWindows( void )
{
	if (s_head == NULL || s_menu == NULL)
		return;
	Int x = 0, y = 0;
	s_page.parent->winGetScreenPosition( &x, &y );
	homeStandOn( standsOnMenuBoard() );
	const Int foot = homeRect( 0, UIStyle::MENU_HEADER_RULE + 2, 0, 0 ).lo.y;
	homeStandOn( FALSE );
	s_head->winSetPosition( -x, -y );
	s_head->winSetSize( TheDisplay->getWidth(), foot );
	s_menu->winSetPosition( -x, -y );
	s_menu->winSetSize( TheDisplay->getWidth(), TheDisplay->getHeight() );
	if (s_isOverBar && !TouchUI_enabled())		// a phone's bar is a sheet over all of the page
		s_head->winBringToTop();
	if (menuOpen())
		s_menu->winBringToTop();
}

void onlineHeadAttach( const OnlinePlayPage &page )
{
	s_page = page;
	s_signIn = NULL;
	s_isOverBar = s_optionsOpen = FALSE;
	homeHeadOffline( isSolo() );
	for (Int each = 0; each < UIStyle::ONLINE_TAB_COUNT; ++each)
		if (GameWindow *master = UIStyle::onlineTabWindow( (UIStyle::OnlineTab)each ))
			master->winHide( TRUE );
	s_head = homeMakePane( page.parent, "OnlineHead.wnd:Head", headSystem, drawHead );
	s_menu = homeMakePane( page.parent, "OnlineHead.wnd:Menu", headSystem, drawMenu );
	closeMenu();
	layHead();
	placeWindows();
}

static void leaveOptions( void )
{
	s_optionsOpen = FALSE;
	if (s_head == NULL)
		return;		// the page's windows went first
	if (TouchUI_enabled())
		s_page.parent->winHide( FALSE );
	TheWindowManager->winSetFocus( s_page.parent );
}

void onlineHeadTick( Bool isOverBar )
{
	if (s_page.parent == NULL)
		return;
	s_isOverBar = isOverBar;
	if (s_optionsOpen && TheShell->getOptionsLayout( FALSE ) == NULL)
		leaveOptions();
	layHead();
	placeWindows();
}

void onlineHeadDetach( void )
{
	if (s_page.parent == NULL)
		return;
	if (s_optionsOpen)
	{
		OptionsMenuDiscard();
		leaveOptions();
	}
	GameWindow *const made[] = { s_head, s_menu };
	for (size_t i = 0; i < ARRAY_SIZE( made ); ++i)
		if (made[ i ])
			TheWindowManager->winDestroy( made[ i ] );
	s_head = s_menu = NULL;
	s_page.parent = NULL;
	homeHeadRoom( 0, 0 );
	homeHeadOffline( FALSE );
}

Bool onlineHeadEscape( void )
{
	if (!menuOpen())
		return FALSE;
	closeMenu();
	return TRUE;
}

void onlineHeadSignIn( HomePress press )
{
	s_signIn = press;
	closeMenu();
}

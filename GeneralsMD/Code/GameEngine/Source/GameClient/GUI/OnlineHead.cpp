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
// The bar over the menus' pages and its power menu.  See OnlineHead.h.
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
#include "GameClient/Image.h"
#include "GameClient/MessageBox.h"
#include "GameClient/Mouse.h"
#include "GameClient/OnlineHead.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/OnlinePlay.h"
#include "GameClient/Shell.h"
#include "GameClient/UIStyle.h"
#include "GameClient/WindowLayout.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/GameSpy/MainMenuUtils.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/Online/OnlineProfile.h"
#include "GameNetwork/Online/OnlineQueues.h"

// at 1080, from the screen's left up to HOME_LEFT_ANCHORED and from its right past it (homeRect).  BAR_FOOT and SLANT
// are Tools/top_bar_art.py's too
enum { BAR_FOOT = 62, BAR_MIDDLE = 31, ROW_MIDDLE = 86, SLANT = 16, TABS_LEFT = 424, ACCOUNT_LEFT = 1590, POWER_LEFT = 1840, SCREEN_RIGHT = 1920 };
enum { BAR_ICON = 26, STEP_ICON = 22 };

struct HeadTab
{
	UIStyle::OnlineTab tab;
	UnicodeString words;
};
static std::vector<HeadTab> s_tabs;
static Int s_tabWide = 0;							///< in pixels, each as wide as the others
static Int s_tabText = 0;							///< the size they all fit at

static OnlinePlayPage s_page;
static GameWindow *s_head = NULL;
static GameWindow *s_menu = NULL;					///< the power menu, over the whole page while it is open
static HomePress s_signIn = NULL;
static Bool s_isOverBar = FALSE;
static Bool s_hasMissions = FALSE, s_hasPass = FALSE;		///< as the server last said, for a page that was cut off
static Bool s_optionsOpen = FALSE;
static HeadTrail s_trail;

static Bool menuOpen( void )
{
	return s_menu && !s_menu->winIsHidden();
}

/// one of the offline game's pages (SoloShell.h)
static Bool isSolo( void )
{
	return s_page.tab >= UIStyle::SOLO_TAB_HOME;
}

static UIStyle::OnlineTab homeTab( void )
{
	return isSolo() ? UIStyle::SOLO_TAB_HOME : UIStyle::ONLINE_TAB_HOME;
}

/// -nomultiplayer, the launcher's Play past a waiting update
static Bool isLocked( UIStyle::OnlineTab tab )
{
	return tab == UIStyle::SOLO_TAB_LAN && TheGlobalData->m_noMultiplayer;
}

static Bool isLive( UIStyle::OnlineTab tab )
{
	GameWindow *master = UIStyle::onlineTabWindow( tab );
	return s_signIn || ( master ? master->winGetEnabled() : !isLocked( tab ) );
}

static Bool isHeld( void )
{
	return onlinePlayWaiting() || ( s_page.busy && s_page.busy() );
}

//-------------------------------------------------------------------------------------------------
// The way back.
//-------------------------------------------------------------------------------------------------

void HeadTrail::visit( UIStyle::OnlineTab tab )
{
	if (!m_visited.empty() && ( m_visited.front() >= UIStyle::SOLO_TAB_HOME ) != ( tab >= UIStyle::SOLO_TAB_HOME ))
		m_visited.clear();
	if (m_visited.empty())
	{
		m_visited.push_back( tab );
		m_at = 0;
	}
	else if (tab == getBefore())
		--m_at;
	else if (tab == getAfter())
		++m_at;
	else if (tab != m_visited[ m_at ])
	{
		m_visited.resize( ++m_at );
		m_visited.push_back( tab );
	}
}

UIStyle::OnlineTab HeadTrail::getBefore( void ) const
{
	return m_at > 0 ? m_visited[ m_at - 1 ] : UIStyle::ONLINE_TAB_NONE;
}

UIStyle::OnlineTab HeadTrail::getAfter( void ) const
{
	return m_at + 1 < m_visited.size() ? m_visited[ m_at + 1 ] : UIStyle::ONLINE_TAB_NONE;
}

//-------------------------------------------------------------------------------------------------
// The tabs, and the pages under each.
//-------------------------------------------------------------------------------------------------

/// a page, the tab it stands under and its name in that tab's row.  A tab is the first of its pages, tabLabel its own name
static const struct { UIStyle::OnlineTab page, tab; const char *label, *tabLabel; } PAGES[] =
{
	{ UIStyle::ONLINE_TAB_HOME,			UIStyle::ONLINE_TAB_HOME,			"GUI:OnlineTabHome",			"GUI:OnlineTabHome" },
	{ UIStyle::ONLINE_TAB_PASS,			UIStyle::ONLINE_TAB_HOME,			"GUI:OnlineTabPass",			NULL },
	{ UIStyle::ONLINE_TAB_UNITS,		UIStyle::ONLINE_TAB_UNITS,		"GUI:UnitsTab",						"GUI:UnitsTab" },
	{ UIStyle::ONLINE_TAB_CUSTOM,		UIStyle::ONLINE_TAB_CUSTOM,		"GUI:OnlineTabCustom",		"GUI:GamesTab" },
	{ UIStyle::ONLINE_TAB_MISSIONS,	UIStyle::ONLINE_TAB_CUSTOM,		"GUI:OnlineHubMissions",	NULL },
	{ UIStyle::ONLINE_TAB_LADDER,		UIStyle::ONLINE_TAB_LADDER,		"GUI:OnlineLadderButton",	"GUI:OnlineLadderButton" },
	{ UIStyle::ONLINE_TAB_REPLAYS,	UIStyle::ONLINE_TAB_REPLAYS,	"GUI:SPReplays",					"GUI:SPReplays" },
	{ UIStyle::SOLO_TAB_HOME,				UIStyle::SOLO_TAB_HOME,				"GUI:OnlineTabHome",			"GUI:OnlineTabHome" },
	{ UIStyle::SOLO_TAB_UNITS,			UIStyle::SOLO_TAB_UNITS,			"GUI:UnitsTab",						"GUI:UnitsTab" },
	{ UIStyle::SOLO_TAB_SKIRMISH,		UIStyle::SOLO_TAB_SKIRMISH,		"GUI:Skirmish",						"GUI:Skirmish" },
	{ UIStyle::SOLO_TAB_MISSIONS,		UIStyle::SOLO_TAB_MISSIONS,		"GUI:OnlineHubMissions",	"GUI:OnlineHubMissions" },
	{ UIStyle::SOLO_TAB_LAN,				UIStyle::SOLO_TAB_LAN,				"GUI:SoloTabLan",					"GUI:SoloTabLan" },
	{ UIStyle::SOLO_TAB_SAVED,			UIStyle::SOLO_TAB_SAVED,			"GUI:SoloTabSaved",				"GUI:SoloTabSaved" },
};

static Bool isOffered( UIStyle::OnlineTab page )
{
	if (page == UIStyle::ONLINE_TAB_MISSIONS)
		return s_hasMissions;
	if (page == UIStyle::ONLINE_TAB_PASS)
		return s_hasPass;
	return ( page >= UIStyle::SOLO_TAB_HOME ) == isSolo();
}

/// ONLINE_TAB_NONE for a player's profile, which is under none
static UIStyle::OnlineTab tabOf( UIStyle::OnlineTab page )
{
	for (size_t i = 0; i < ARRAY_SIZE( PAGES ); ++i)
		if (PAGES[ i ].page == page)
			return PAGES[ i ].tab;
	return UIStyle::ONLINE_TAB_NONE;
}

static Int widestTab( Int text )
{
	GameFont *font = homeFont( text, TRUE );
	Int widest = 0;
	for (size_t i = 0; i < s_tabs.size(); ++i)
		widest = max( widest, homeWidth( s_tabs[ i ].words, font ) );
	return widest;
}

enum { TAB_PAD = 24 };		///< clear of a tab's words, both sides together

static void layTabs( void )
{
	enum { WIDEST = 186, TEXT = 20, LEAST_TEXT = 14 };
	if (s_signIn == NULL)
	{
		s_hasMissions = OnlineCoopAvailable();
		s_hasPass = OnlineLevelsAvailable();
	}
	s_tabs.clear();
	for (size_t i = 0; i < ARRAY_SIZE( PAGES ); ++i)
	{
		if (PAGES[ i ].tabLabel == NULL || !isOffered( PAGES[ i ].tab ))
			continue;
		HeadTab added;
		added.tab = PAGES[ i ].tab;
		added.words = UIStyle::capitals( TheGameText->fetch( PAGES[ i ].tabLabel ) );
		s_tabs.push_back( added );
	}

	const Bool hasRightCell = !isSolo() || OnlineIsEnabled();		// the account, or the offline game's key to the online one
	const IRegion2D room = homeRect( TABS_LEFT, 0, hasRightCell ? ACCOUNT_LEFT : POWER_LEFT, 0 );
	s_tabWide = min( homePx( (Real)WIDEST ), ( room.hi.x - room.lo.x - homePx( (Real)SLANT ) ) / (Int)s_tabs.size() );
	s_tabText = TEXT;
	while (s_tabText > LEAST_TEXT && widestTab( s_tabText ) > s_tabWide - homePx( (Real)TAB_PAD ))
		--s_tabText;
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
		else if (!onlinePlayEscape() && s_page.escape)
			s_page.escape();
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

/// out of what lies open on the page first
static void pressBack( Int )
{
	if (isHeld() || ( s_page.escape && s_page.escape() ))
		return;
	const UIStyle::OnlineTab before = s_trail.getBefore();
	pressTab( before == UIStyle::ONLINE_TAB_NONE ? homeTab() : before );
}

static void pressForward( Int )
{
	pressTab( s_trail.getAfter() );
}

static void pressAccount( Int )
{
	WOLProfileScreenOpen( TheGameSpyInfo->getLocalProfileID(), TheGameSpyInfo->getLocalName() );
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

//-------------------------------------------------------------------------------------------------
// The bar.
//-------------------------------------------------------------------------------------------------

/// one of Tools/top_bar_art.py's
static void drawPiece( const char *piece, const IRegion2D &at, Color color = UIStyle::INK )
{
	AsciiString name;
	name.format( "ReforgedTopBar%s", piece );
	if (const Image *image = TheMappedImageCollection->findImageByName( name ))
		TheDisplay->drawImage( image, at.lo.x, at.lo.y, at.hi.x, at.hi.y, color );
}

/// the bar's height, from left on that wide in pixels
static IRegion2D barBox( Int left, Int wide )
{
	IRegion2D box = homeRect( 0, 0, 0, BAR_FOOT );
	box.lo.x = left;
	box.hi.x = left + wide;
	return box;
}

/// the cut between two cells whose feet meet at foot
static void drawSeam( Int foot )
{
	enum { WIDE = 24, FOOT_IN = 2 };
	drawPiece( "Seam", barBox( foot - homePx( (Real)FOOT_IN ), homePx( (Real)WIDE ) ) );
}

static void drawTabPlate( Int left, Color color )
{
	const Int slant = homePx( (Real)SLANT );
	drawPiece( "OpenLeft", barBox( left, slant ), color );
	drawPiece( "OpenMiddle", barBox( left + slant, s_tabWide - slant ), color );
	drawPiece( "OpenRight", barBox( left + s_tabWide, slant ), color );
}

static void drawTab( GameWindow *window, const HeadTab &tab, Int left )
{
	enum { LINE = 3, HOVER = 90 };
	const Bool isOpen = tabOf( s_page.tab ) == tab.tab, live = isOpen || isLive( tab.tab );
	const IRegion2D cell = barBox( left + homePx( SLANT / 2.0f ), s_tabWide );
	const Bool hovered = homeHovered( window, cell );
	if (isOpen)
	{
		const Int line = homePx( (Real)LINE );
		drawTabPlate( left, UIStyle::INK );
		UIStyle::litLine( left, cell.hi.y - line, s_tabWide, line, UIStyle::ACTIVE );
	}
	else if (live && hovered)
		drawTabPlate( left, UIStyle::withAlpha( UIStyle::INK, HOVER ) );
	homeWords( tab.words, homeFont( s_tabText, TRUE ), ( cell.lo.x + cell.hi.x ) / 2, homeRect( 0, BAR_MIDDLE, 0, 0 ).lo.y,
		isOpen || ( live && hovered ) ? UIStyle::INK : UIStyle::MUTED, HOME_CENTRE, s_tabWide - homePx( (Real)TAB_PAD ) );
	if (live)
		homeCell( window, cell, pressTab, tab.tab );
	else if (isLocked( tab.tab ) && hovered)
		TheMouse->setCursorTooltip( TheGameText->fetch( "TOOLTIP:MainMenuMultiLocked" ) );
}

/// one without a press is grey
static void drawIconKey( GameWindow *window, const IRegion2D &box, const char *icon, Int size, Bool isLit, HomePress press )
{
	static const Color DEAD = GameMakeColor( 70, 76, 96, 255 );
	const Bool lit = isLit || homeHovered( window, box );
	homeIcon( icon, ( box.lo.x + box.hi.x ) / 2, ( box.lo.y + box.hi.y ) / 2, size, press == NULL ? DEAD : lit ? UIStyle::EDGE_LIT : UIStyle::INK );
	if (press)
		homeCell( window, box, press );
}

static void drawLeftKeys( GameWindow *window )
{
	const Bool hasBefore = s_trail.getBefore() != UIStyle::ONLINE_TAB_NONE || s_page.tab != homeTab();
	drawIconKey( window, homeRect( 32, 8, 80, 54 ), "Gear", BAR_ICON, s_optionsOpen, pressGear );
	homeFill( homeRect( 90, 14, 91, 48 ), UIStyle::FRAME );
	drawIconKey( window, homeRect( 104, 8, 132, 54 ), "Back", STEP_ICON, FALSE, hasBefore ? pressBack : NULL );
	drawIconKey( window, homeRect( 134, 8, 162, 54 ), "Forward", STEP_ICON, FALSE,
		s_trail.getAfter() != UIStyle::ONLINE_TAB_NONE ? pressForward : NULL );
}

static void drawAccount( GameWindow *window )
{
	enum { NAME_LEFT = 1670, NAME_ROOM = 164, NAME_TEXT = 18, LEAST_TEXT = 14, HOVER = 90 };
	if (TheGameSpyInfo == NULL)
		return;		// signed out, and the page on its way off the screen
	const Int id = TheGameSpyInfo->getLocalProfileID();
	const AsciiString nick = TheGameSpyInfo->getLocalName();
	const IRegion2D cell = homeRect( ACCOUNT_LEFT + SLANT, 0, POWER_LEFT, BAR_FOOT );
	if (homeHovered( window, cell ))
		homeFill( cell, UIStyle::withAlpha( UIStyle::EDGE, HOVER ) );
	drawSeam( homeRect( ACCOUNT_LEFT, 0, 0, 0 ).lo.x );
	homePortrait( homePlayerPortrait( id, nick ), homeRect( 1614, 9, 1658, 53 ) );
	homeName( nick, NAME_TEXT, TRUE, homeRect( NAME_LEFT, 0, 0, 0 ).lo.x, homeRect( 0, BAR_MIDDLE, 0, 0 ).lo.y, UIStyle::INK, HOME_LEFT,
		homePx( (Real)NAME_ROOM ), LEAST_TEXT );
	homeCell( window, cell, pressAccount );
}

static IRegion2D powerBox( void )
{
	return homeRect( POWER_LEFT, 0, SCREEN_RIGHT, BAR_FOOT );
}

static void drawPower( GameWindow *window )
{
	enum { ICON_CENTRE = 1886 };
	static const Color EMBER = GameMakeColor( 255, 132, 92, 255 );
	const IRegion2D box = powerBox();
	drawPiece( "Power", box );
	drawSeam( box.lo.x );
	homeIcon( "Power", homeRect( ICON_CENTRE, 0, 0, 0 ).lo.x, homeRect( 0, BAR_MIDDLE, 0, 0 ).lo.y, BAR_ICON,
		menuOpen() || homeHovered( window, box ) ? UIStyle::INK : EMBER );
	homeCell( window, box, pressPower );
}

//-------------------------------------------------------------------------------------------------
// The row under it.
//-------------------------------------------------------------------------------------------------

/// the open tab's pages, none for a tab that is one page
static OnlineHeadRow rowOfTab( void )
{
	OnlineHeadRow row;
	const UIStyle::OnlineTab open = tabOf( s_page.tab );
	for (size_t i = 0; i < ARRAY_SIZE( PAGES ); ++i)
		if (PAGES[ i ].tab == open && isOffered( PAGES[ i ].page ))
			row.links.push_back( OnlineHeadLink( TheGameText->fetch( PAGES[ i ].label ), pressTab, PAGES[ i ].page, PAGES[ i ].page == s_page.tab ) );
	if (row.links.size() == 1)
		row.links.clear();
	return row;
}

/// where they end
static Int drawLinks( GameWindow *window, const std::vector<OnlineHeadLink> &links, IRegion2D row )
{
	enum { TEXT = 18, SLASH = 14, REACH = 8 };
	GameFont *font = homeFont( TEXT, TRUE );
	const Int middle = homeRect( 0, ROW_MIDDLE, 0, 0 ).lo.y, slash = homePx( (Real)SLASH ), reach = homePx( (Real)REACH );
	Int x = homeRect( TABS_LEFT + SLANT, 0, 0, 0 ).lo.x;
	for (size_t i = 0; i < links.size(); ++i)
	{
		const OnlineHeadLink &link = links[ i ];
		if (i > 0)
		{
			homeWords( UnicodeString( u"/" ), homeFont( TEXT ), x + slash, middle, UIStyle::withAlpha( UIStyle::MUTED, 130 ), HOME_CENTRE );
			x += 2 * slash;
		}
		const UnicodeString words = UIStyle::capitals( link.words );
		row.lo.x = x - reach;
		row.hi.x = x + homeWidth( words, font ) + reach;
		homeWords( words, font, x, middle, link.isOpen ? UIStyle::INK : homeHovered( window, row ) ? UIStyle::EDGE_LIT : UIStyle::MUTED );
		if (!link.isOpen)
			homeCell( window, row, link.press, link.index );
		x = row.hi.x - reach;
	}
	return x;
}

/// what stands before or after the thing the page shows, with an arrow at the screen's edge
static void drawRowEnd( GameWindow *window, const OnlineHeadLink &link, Bool isBefore )
{
	enum { ROOM = 330 };
	static const Real LARGER = 1.6f;
	if (link.words.isEmpty())
		return;
	const Int middle = homeRect( 0, ROW_MIDDLE, 0, 0 ).lo.y;
	IRegion2D box = isBefore ? homeRect( 32, BAR_FOOT + 2, 68, UIStyle::MENU_HEADER_RULE ) : homeRect( 1852, BAR_FOOT + 2, 1888, UIStyle::MENU_HEADER_RULE );
	const IRegion2D arrow = box;
	const Int from = isBefore ? box.hi.x + homePx( 4.0f ) : box.lo.x - homePx( 4.0f );
	const UnicodeString words = UIStyle::capitals( link.words );
	const Int wide = min( homePx( (Real)ROOM ), homeWidth( words, homeFont( UIStyle::MENU_TEXT_HINT, TRUE ) ) );
	if (isBefore)
		box.hi.x = from + wide;
	else
		box.lo.x = from - wide;
	const Color color = homeHovered( window, box ) ? UIStyle::EDGE_LIT : UIStyle::INK;
	homeMark( arrow, isBefore ? HOME_MARK_BACK : HOME_MARK_CLOSED, color, LARGER );
	homeWords( words, homeFont( UIStyle::MENU_TEXT_HINT, TRUE ), from, middle, color, isBefore ? HOME_LEFT : HOME_RIGHT, homePx( (Real)ROOM ), TRUE );
	homeCell( window, box, link.press, link.index );
}

static void drawRow( GameWindow *window, const IRegion2D &at )
{
	enum { SERVER_GAP = 28 };
	OnlineHeadRow row;
	if (s_page.headRow == NULL || !s_page.headRow( row ))
		row = rowOfTab();
	const Int linksEnd = drawLinks( window, row.links, at );
	drawRowEnd( window, row.before, TRUE );
	drawRowEnd( window, row.after, FALSE );
	if (row.after.words.isEmpty() && !isSolo())
		homeServerWords( homeRect( UIStyle::ONLINE_RIGHT, 0, UIStyle::ONLINE_RIGHT, 0 ).hi.x, homeRect( 0, ROW_MIDDLE, 0, 0 ).lo.y,
			linksEnd + homePx( (Real)SERVER_GAP ) );
}

static void drawHead( GameWindow *window, WinInstanceData *instData )
{
	enum { ROW_DARK = 150 };
	const IRegion2D pane = homePaneBegin( window );
	IRegion2D bar = pane, row = pane;
	bar.hi.y = homeRect( 0, 0, 0, BAR_FOOT ).hi.y;
	row.lo.y = bar.hi.y;
	drawPiece( "Steel", bar );
	homeFill( row, GameMakeColor( 0, 0, 0, ROW_DARK ) );
	UIStyle::litLine( pane.lo.x, bar.hi.y, pane.hi.x - pane.lo.x, homePx( 1.0f ), UIStyle::EDGE );
	UIStyle::litLine( pane.lo.x, pane.hi.y - homePx( 2.0f ), pane.hi.x - pane.lo.x, homePx( 2.0f ), UIStyle::FRAME );

	drawLeftKeys( window );
	const Int tabsLeft = homeRect( TABS_LEFT, 0, 0, 0 ).lo.x;
	for (size_t i = 0; i < s_tabs.size(); ++i)
		drawTab( window, s_tabs[ i ], tabsLeft + (Int)i * s_tabWide );
	for (size_t i = 0; i <= s_tabs.size(); ++i)
		drawSeam( tabsLeft + (Int)i * s_tabWide );
	drawRow( window, row );
	drawPiece( "Crest", homeRect( 178, 0, 422, 76 ) );		// it hangs over the row
	homeCell( window, homeRect( 196, 0, 404, 72 ), pressTab, homeTab() );
	if (!isSolo())
		drawAccount( window );
	else if (OnlineIsEnabled())
		homeKey( window, homeRect( 1640, 12, 1826, 50 ), UIStyle::capitals( TheGameText->fetch( "GUI:OnlineLabel" ) ), pressOnline, 0, TRUE, HOME_TAB_TEXT );
	drawPower( window );
}

//-------------------------------------------------------------------------------------------------
// The power menu.
//-------------------------------------------------------------------------------------------------
enum PowerDeed { DEED_EDITOR, DEED_CREDITS, DEED_SINGLE, DEED_SIGN_OUT, DEED_QUIT, POWER_DEEDS };		// a rule stands over the last two
static const struct { const char *label, *icon; } POWER_ROWS[ POWER_DEEDS ] = { { "GUI:SoloWorldBuilder", "Map" }, { "GUI:SoloCredits", "Leader" },
	{ "GUI:OnlinePowerSingle", "Graphics" }, { "GUI:OnlinePowerSignOut", "Leave" }, { "GUI:OnlinePowerQuit", "Power" } };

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
		WOLWelcomeMenuGoToMainMenu();
	UIStyle::onlineTabPress( UIStyle::ONLINE_TAB_HOME, s_page.leave );
}

static void pressDeed( Int deed )
{
	closeMenu();
	// Quit waits for nothing, as the window's close does not: a room he sits in or makes (a LAN room, the
	// online host's answer) holds the page's other deeds until he has left it, never the way out
	if (deed == DEED_QUIT)
	{
		QuitMessageBoxYesNo( TheGameText->fetch( "GUI:MainMenuExitTitle" ), TheGameText->fetch( "GUI:MainMenuExitMessage" ), quitGame, NULL );
		return;
	}
	if (isHeld())
		return;
	if (deed == DEED_EDITOR)
		MainMenuOpenWorldBuilder();
	else if (deed == DEED_CREDITS)
		TheShell->push( "Menus/CreditsMenu.wnd" );
	else
		onlinePlayLeaveRoom( leaveService, deed );
}

static void drawMenu( GameWindow *window, WinInstanceData *instData )
{
	enum { WIDE = 400, PAD = 5, ROW = 44, RULE_BAND = 6, RULE_INSET = 16, ICON_CENTRE = 34, ICON = 20, TEXT_LEFT = 62, TEXT_PAD = 18, OFF_SCREEN_EDGE = 12,
		UNDER_KEY = 8 };
	const IRegion2D pane = homePaneBegin( window );
	homeCell( window, pane, pressPower );
	const Int row = ROW;
	Int rows = 0;
	for (Int deed = 0; deed < POWER_DEEDS; ++deed)
		rows += hasDeed( deed );
	IRegion2D box = powerBox();
	box.hi.x -= homePx( (Real)OFF_SCREEN_EDGE );
	box.lo.x = box.hi.x - homePx( WIDE );
	box.lo.y = box.hi.y + homePx( (Real)UNDER_KEY );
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
	s_head->winSetPosition( -x, -y );
	s_head->winSetSize( TheDisplay->getWidth(), homeRect( 0, UIStyle::MENU_HEADER_RULE + 2, 0, 0 ).lo.y );
	s_menu->winSetPosition( -x, -y );
	s_menu->winSetSize( TheDisplay->getWidth(), TheDisplay->getHeight() );
	if (s_isOverBar)
		s_head->winBringToTop();
	if (menuOpen())
		s_menu->winBringToTop();
}

void onlineHeadAttach( const OnlinePlayPage &page )
{
	s_page = page;
	s_signIn = NULL;
	s_isOverBar = s_optionsOpen = FALSE;
	s_trail.visit( page.tab );
	homeHeadOffline( isSolo() );
	homeHeadCovered( TRUE );
	for (Int each = 0; each < UIStyle::ONLINE_TAB_COUNT; ++each)
		if (GameWindow *master = UIStyle::onlineTabWindow( (UIStyle::OnlineTab)each ))
			master->winHide( TRUE );
	s_head = homeMakePane( page.parent, "OnlineHead.wnd:Head", headSystem, drawHead );
	s_menu = homeMakePane( page.parent, "OnlineHead.wnd:Menu", headSystem, drawMenu );
	closeMenu();
	layTabs();
	placeWindows();
}

static void leaveOptions( void )
{
	s_optionsOpen = FALSE;
	if (s_head == NULL)
		return;		// the page's windows went first
	TheWindowManager->winSetFocus( s_page.parent );
}

void onlineHeadTick( Bool isOverBar )
{
	if (s_page.parent == NULL)
		return;
	s_isOverBar = isOverBar;
	if (s_optionsOpen && TheShell->getOptionsLayout( FALSE ) == NULL)
		leaveOptions();
	layTabs();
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
	homeHeadCovered( FALSE );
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

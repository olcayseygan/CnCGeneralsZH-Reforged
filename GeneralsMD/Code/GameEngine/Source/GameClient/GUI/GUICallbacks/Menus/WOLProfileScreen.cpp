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

// FILE: WOLProfileScreen.cpp /////////////////////////////////////////////////////////////////////
//
// A player's page, his own or another's: the unit on its stage at the right, the sections' tabs over the sections
// (OnlineProfilePage.h) at the left, and the box he changes his name in.  The master holds its parent alone; the page is
// one pane over the screen.  The battle pass's tab opens the same screen with its own page in that pane
// (OnlinePassPage.h).
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/NameKeyGenerator.h"
#include "Common/PlayerTemplate.h"
#include "Common/ThingFactory.h"
#include "GameClient/Display.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/OnlineHead.h"
#include "GameClient/OnlinePassPage.h"
#include "GameClient/OnlinePlay.h"
#include "GameClient/OnlineProfilePage.h"
#include "GameClient/OnlineRoom.h"
#include "GameClient/Shell.h"
#include "GameClient/TouchUI.h"
#include "GameClient/WindowLayout.h"
#include "GameNetwork/GameSpyOverlay.h"
#include "GameNetwork/GUIUtil.h"
#include "GameNetwork/GameSpy/BuddyDefs.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/Online/OnlineUnits.h"

static const Real TOUCH_SCALE = 1.5f;		///< a phone's page is wide enough for the sections at this size, not at the home's
enum { CONTENT_LEFT = 60, CONTENT_TOP = 176, CONTENT_FOOT = 1028, TOUCH_HEAD = 40 };		///< TOUCH_HEAD: the line that says whose page it is

static const char *nextScreen = NULL;
static GameWindow *s_parent = NULL;
static GameWindow *s_page = NULL;
static UIStyle::OnlineTab s_tab = UIStyle::ONLINE_TAB_PROFILE;		///< the battle pass's page is this screen too
static UIStyle::OnlineTab s_back = UIStyle::ONLINE_TAB_HOME;			///< where Escape goes from a player's

static Int s_wantedId = 0;
static AsciiString s_wantedNick;
static OnlineProfileView s_view;
static OnlineProfileSection s_section = PROFILE_SECTION_PROFILE;
static UnsignedInt s_profileSerial = 0, s_xpSerial = 0;

static GameWindow *s_rename = NULL;		///< over everything, while he types
static GameWindow *s_entry = NULL;
static AsciiString s_refusal;					///< the string for the last answer's code, empty for none

static Bool isPass( void )
{
	return s_tab == UIStyle::ONLINE_TAB_PASS;
}

//-------------------------------------------------------------------------------------------------
// Whose page it is.
//-------------------------------------------------------------------------------------------------

/// the account number a shown name ends in ("#0a0"), 0 without one
static Int idOfNick( const AsciiString &nick )
{
	const UnicodeString tag = OnlineSplitNick( nick ).tag;
	Int id = 0;
	for (Int i = 1; i < tag.getLength(); ++i)
	{
		const WideChar digit = tag.getCharAt( i );
		const Int value = digit >= '0' && digit <= '9' ? digit - '0' : digit >= 'a' && digit <= 'f' ? digit - 'a' + 10
			: digit >= 'A' && digit <= 'F' ? digit - 'A' + 10 : -1;
		if (value < 0)
			return 0;
		id = id * 16 + value;
	}
	return id;
}

static Bool hasUnit( const OnlineProfileUnit &each )
{
	return TheThingFactory->findTemplate( each.unit, FALSE ) != NULL;
}

/// the three he builds most with the one on his stage first in sight; my own are this computer's
static void readUnits( void )
{
	std::vector<OnlineProfileUnit> units = s_view.page.units;
	AsciiString onStage = s_view.page.stage;
	if (s_view.isMine)
	{
		const PlayerTemplate *army = onlinePlayArmy() >= 0 ? ThePlayerTemplateStore->getNthPlayerTemplate( onlinePlayArmy() ) : NULL;
		const AsciiString side = army ? army->getBaseSide() : AsciiString::TheEmptyString;
		const OnlineUnits store;
		units.clear();
		store.getUnitsToTell( side, units );
		onStage = store.getUnitToShow( side );
	}
	s_view.units.clear();
	s_view.unit = -1;
	for (size_t i = 0; i < units.size(); ++i)
	{
		if (!hasUnit( units[ i ] ))		// a mod without it
			continue;
		if (s_view.unit < 0 || units[ i ].unit == onStage)
			s_view.unit = (Int)s_view.units.size();
		s_view.units.push_back( units[ i ] );
	}
}

static void showStage( void )
{
	if (TouchUI_enabled())
		return;
	homeSetStage( HOME_STAGE_PROFILE );
	TheShell->hideBackground( s_view.unit >= 0 && TheDisplay->openUnitStage( s_view.units[ s_view.unit ].unit ) );
}

static void showPlayer( void )
{
	s_view = OnlineProfileView();
	s_view.id = s_wantedId;
	s_view.nick = s_wantedNick;
	s_view.isMine = s_wantedId == TheGameSpyInfo->getLocalProfileID();
	s_view.table = ONLINE_HISTORY_QM;
	s_section = PROFILE_SECTION_PROFILE;
	s_profileSerial = 0;
	OnlineRequestProfile( s_view.id );
	readUnits();
	showStage();
}

/// the answers as they come in
static void readPlayer( void )
{
	OnlineXp xp;
	const UnsignedInt xpSerial = OnlineGetXp( xp ), serial = OnlineGetProfileSerial( s_view.id );
	if (s_view.isMine && xpSerial != s_xpSerial)		// a match has ended since
		OnlineRequestProfile( s_view.id );
	s_xpSerial = xpSerial;
	if (serial != s_profileSerial)
	{
		s_profileSerial = serial;
		s_view.asked = OnlineGetProfile( s_view.id, s_view.page );
		if (s_view.page.nick.isNotEmpty())
			s_view.nick = s_view.page.nick;
		if (!s_view.isMine && s_view.asked == ONLINE_ASK_READY)
		{
			readUnits();
			showStage();
		}
	}
	if (s_view.isMine)
		s_view.nick = TheGameSpyInfo->getLocalName();
	OnlineGetPlayerInfo( s_view.nick, s_view.card );
}

Bool WOLProfileScreenOpen( Int id, const AsciiString &nick )
{
	const UIStyle::OnlineTab open = UIStyle::onlineTabOpen();
	const Int wanted = id > 0 ? id : idOfNick( nick );
	if (!OnlineIsEnabled() || !OnlineLevelsAvailable() || open == UIStyle::ONLINE_TAB_NONE || wanted <= 0)
		return FALSE;
	s_wantedId = wanted;
	s_wantedNick = nick;
	if (!onlineHeadPress( UIStyle::ONLINE_TAB_PROFILE ))
		return FALSE;
	if (open != UIStyle::ONLINE_TAB_PROFILE)
		s_back = open;
	else if (!onlinePlayWaiting())
		showPlayer();
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
// What the sections press.
//-------------------------------------------------------------------------------------------------

static void leaveTo( UIStyle::OnlineTab to )
{
	nextScreen = UIStyle::onlineTabScreen( to );
	TheShell->pop();
}

void onlineProfileOpenSection( Int section )
{
	s_section = (OnlineProfileSection)section;
	s_view.first = 0;
}

void onlineProfileShowUnit( Int index )
{
	if (index >= (Int)s_view.units.size())
		return;
	s_view.unit = index;
	showStage();
}

void onlineProfileChangeUnit( Int )
{
	WOLWelcomeMenuPickUnit();
	onlineHeadPress( UIStyle::ONLINE_TAB_HOME );
}

UnicodeString onlineProfileUnitName( const AsciiString &unit )
{
	const OnlineUnits store;
	return unit == store.getPicked() ? store.getPickedName() : UnicodeString::TheEmptyString;
}

Bool onlineProfileMayRename( void )
{
	return !onlineRoomLive() && !onlinePlayWaiting() && onlinePlaySearch().isEmpty();
}

//-------------------------------------------------------------------------------------------------
// The page's pane.
//-------------------------------------------------------------------------------------------------

/// a phone turns the first section and the trophies a page at a time; these are where each page's drawing starts
static const ICoord2D TOUCH_PROFILE[] = { { 0, 0 }, { 0, 436 }, { 1212, 514 } };
static const ICoord2D TOUCH_TROPHIES[] = { { 0, 0 }, { 0, 464 } };

static Int mostTurned( void )
{
	if (!TouchUI_enabled())
		return 0;
	if (s_section == PROFILE_SECTION_PROFILE)
		return ARRAY_SIZE( TOUCH_PROFILE ) - 1;
	return s_section == PROFILE_SECTION_TROPHIES ? ARRAY_SIZE( TOUCH_TROPHIES ) - 1 : onlineProfileMostTurned( s_view, s_section );
}

static void turnTo( Int first )
{
	s_view.first = max( 0, min( first, mostTurned() ) );
}

static void turnPage( Int lines )
{
	if (isPass())
		onlinePassPageTurn( lines );
	else
		turnTo( s_view.first + lines );
}

static void drawSectionTabs( GameWindow *pane )
{
	enum { PITCH = 192, WIDE = 184, TOP = 128, FOOT = 164, TOUCH_PITCH = 228, TOUCH_WIDE = 220, TOUCH_TOP = 916, TOUCH_FOOT = 1028 };
	static const char *const LABELS[ PROFILE_SECTIONS ] = { "GUI:OnlineSectionProfile", "GUI:OnlineSectionStats", "GUI:OnlineSectionMates",
		"GUI:OnlineSectionTrophies" };
	const Bool touch = TouchUI_enabled();
	for (Int i = 0; i < PROFILE_SECTIONS; ++i)
	{
		const Int left = CONTENT_LEFT + i * ( touch ? TOUCH_PITCH : PITCH );
		const IRegion2D at = homeRect( left, touch ? TOUCH_TOP : TOP, left + ( touch ? TOUCH_WIDE : WIDE ), touch ? TOUCH_FOOT : FOOT );
		homeTab( pane, at, UIStyle::capitals( TheGameText->fetch( LABELS[ i ] ) ), i == s_section, onlineProfileOpenSection, i );
	}
}

/// dark where words stand on the live scene: the head, the ground between the cards, and under the unit
static void drawGround( void )
{
	enum { HEAD_FOOT = 260, HEAD_DARK = 215, CARDS_RIGHT = 1400, PASS_CARDS_RIGHT = 620, CARDS_DARK = 170, WORDS_TOP = 700, WORDS_FADE = 110,
		WORDS_DARK = 200 };
	homeFade( homeRect( UIStyle::MENU_PANEL_LEFT, UIStyle::MENU_PANEL_TOP, UIStyle::MENU_PANEL_RIGHT, HEAD_FOOT ), HEAD_DARK, 0, FALSE );
	homeFade( homeRect( UIStyle::MENU_PANEL_LEFT, UIStyle::MENU_HEADER_RULE + 2, isPass() ? PASS_CARDS_RIGHT : CARDS_RIGHT, UIStyle::MENU_PANEL_BOTTOM ),
		CARDS_DARK, 0, TRUE );
	homeFade( homeRect( UIStyle::MENU_PANEL_LEFT, WORDS_TOP - WORDS_FADE, UIStyle::MENU_PANEL_RIGHT, WORDS_TOP ), 0, WORDS_DARK, FALSE );
	homeFill( homeRect( UIStyle::MENU_PANEL_LEFT, WORDS_TOP, UIStyle::MENU_PANEL_RIGHT, UIStyle::MENU_PANEL_BOTTOM ), GameMakeColor( 0, 0, 0, WORDS_DARK ) );
	homeHeadFrame();
}

/// the drawing stands on a phone's page with this part of it at the page's corner
static void standBoard( const IRegion2D &sight, Int headTall, const ICoord2D &from )
{
	s_view.board.sight = sight;
	s_view.board.sight.lo.y += headTall ? homePx( (Real)headTall ) : 0;
	s_view.board.zero.lo.x = sight.lo.x - homePx( (Real)( CONTENT_LEFT + from.x ) );
	s_view.board.zero.lo.y = s_view.board.sight.lo.y - homePx( (Real)( CONTENT_TOP + from.y ) );
}

static void drawTouchPage( GameWindow *pane )
{
	enum { TOP = 126, RIGHT = 1860, FOOT = 868, BAR_LEFT = 1192, BAR_RIGHT = 1196 };
	const ICoord2D whole = { 0, 0 };
	const IRegion2D sight = homeRect( CONTENT_LEFT, TOP, RIGHT, FOOT );
	const Bool isFirst = s_section == PROFILE_SECTION_PROFILE;
	const Int headTall = isFirst ? 0 : TOUCH_HEAD;
	const Real tall = homeUnits( sight.hi.y - sight.lo.y );
	s_view.foot = CONTENT_TOP + tall - headTall;
	if (!isFirst)
	{
		standBoard( sight, 0, whole );
		onlineProfileWhose( s_view, s_view.board, CONTENT_LEFT, CONTENT_TOP );
	}
	standBoard( sight, headTall, isFirst ? TOUCH_PROFILE[ s_view.first ] : s_section == PROFILE_SECTION_TROPHIES ? TOUCH_TROPHIES[ s_view.first ] : whole );
	onlineProfileDraw( s_view, s_section );
	if (isFirst)
		onlineProfileUnit( s_view );
	const Int most = mostTurned(), shown = isFirst || s_section == PROFILE_SECTION_TROPHIES ? 1 : 5;
	if (most > 0)
		homeScrollBar( homeIn( sight, BAR_LEFT, 0, BAR_RIGHT, tall ), s_view.first, s_view.first + shown, most + shown, pane, turnTo );
}

static void drawPage( GameWindow *pane, WinInstanceData *instData )
{
	const IRegion2D screen = homePaneBegin( pane );
	homeStandOn( TRUE, TOUCH_SCALE );
	s_view.board.pane = pane;
	if (isPass())
	{
		s_view.board.zero = homeRect( 0, 0, 0, 0 );
		s_view.board.sight = screen;
		if (TouchUI_enabled())
			homeHead( FALSE );
		else
			drawGround();
		onlinePassPageDraw( s_view.board );
		homeStandOn( FALSE );
		return;
	}
	turnTo( s_view.first );
	if (TouchUI_enabled())
	{
		homeHead( FALSE );
		drawTouchPage( pane );
	}
	else
	{
		drawGround();
		s_view.foot = CONTENT_FOOT;
		s_view.board.zero = homeRect( 0, 0, 0, 0 );
		s_view.board.sight = screen;
		onlineProfileDraw( s_view, s_section );
		onlineProfileUnit( s_view );
		if (s_section != PROFILE_SECTION_PROFILE)
			onlineProfileWhose( s_view, s_view.board, 1272, 128 );
	}
	drawSectionTabs( pane );
	homeStandOn( FALSE );
}

//-------------------------------------------------------------------------------------------------
// The box he changes his name in: the clan before what he types and the tag after it stay as they are.
//-------------------------------------------------------------------------------------------------
enum { NAME_LEAST = 2, NAME_MOST = 16 };		///< the site's rule (PlayerName.php)
enum { RENAME_WIDE = 560, RENAME_TALL = 300, RENAME_PAD = 32, FIELD_TOP = 112, FIELD_FOOT = 160, NAME_TEXT = 26 };

static IRegion2D renameBox( void )
{
	enum { LEFT = 680, TOP = 390, TOUCH_TOP = 24 };
	if (!TouchUI_enabled())
		return homeRect( LEFT, TOP, LEFT + RENAME_WIDE, TOP + RENAME_TALL );
	IRegion2D box = homeRect( 0, TOUCH_TOP, 0, 0 );		// over the keyboard
	box.lo.x = ( TheDisplay->getWidth() - homePx( (Real)RENAME_WIDE ) ) / 2;
	return homeIn( box, 0, 0, RENAME_WIDE, RENAME_TALL );
}

static UnicodeString typedName( void )
{
	UnicodeString name = GadgetTextEntryGetText( s_entry );
	name.trim();
	return name;
}

static void closeRename( Int )
{
	if (s_rename == NULL)
		return;
	TheWindowManager->winDestroy( s_rename );
	s_rename = s_entry = NULL;
	if (s_parent)
		TheWindowManager->winSetFocus( s_parent );
}

static Bool canSaveName( void )
{
	return !OnlineIsNameAsked() && typedName().getLength() >= NAME_LEAST;
}

static void saveName( Int )
{
	if (!canSaveName())
		return;
	s_refusal.clear();
	OnlineSetName( typedName() );
}

static void takeNameAnswer( void )
{
	static const struct { const char *code, *words; } REFUSALS[] = { { "badname", "GUI:OnlineNameBad" }, { "throttled", "GUI:OnlineNameThrottled" },
		{ "locked", "GUI:OnlineNameLocked" }, { "busy", "GUI:OnlineNameLater" } };
	AsciiString code;
	if (!OnlineTakeNameAnswer( code ))
		return;
	DEBUG_LOG(( "ONLINE NAME answer %s\n", code.isEmpty() ? "ok" : code.str() ));
	if (code.isEmpty())
	{
		closeRename( 0 );
		return;
	}
	s_refusal = "GUI:OnlineNameUnavailable";
	for (size_t i = 0; i < ARRAY_SIZE( REFUSALS ); ++i)
		if (code == REFUSALS[ i ].code)
			s_refusal = REFUSALS[ i ].words;
}

/// where the typed words go between the clan and the tag, both drawn in quiet
static IRegion2D renameField( const IRegion2D &box, const OnlineNickParts &nick )
{
	enum { INSET = 16, GAP = 8, TEXT_AT = 7 };		// TEXT_AT: pixels, where W3DTextEntry.cpp starts the text at every size
	GameFont *font = homeFont( NAME_TEXT );
	IRegion2D field = homeIn( box, RENAME_PAD, FIELD_TOP, RENAME_WIDE - RENAME_PAD, FIELD_FOOT );
	field.lo.x += homePx( INSET ) - TEXT_AT;
	if (!nick.clan.isEmpty())
		field.lo.x += homeWidth( nick.clan, font ) + homePx( GAP );
	field.hi.x -= homePx( INSET + GAP ) + homeWidth( nick.tag, font );
	return field;
}

static void drawRename( GameWindow *pane, WinInstanceData *instData )
{
	enum { DARK = 168, HEAD = 82, FOOT_RULE = 216, KEY_TOP = 234, KEY_FOOT = 282, KEY_MIDDLE = 280, KEY_GAP = 12, UNDER_FIELD = 182, INSET = 16 };
	const IRegion2D screen = homePaneBegin( pane );
	homeStandOn( TRUE );
	TheDisplay->drawBackdropBlur( screen.lo.x, screen.lo.y, screen.hi.x, screen.hi.y );
	homeFill( screen, GameMakeColor( 0, 0, 0, DARK ) );
	homeCell( pane, screen, closeRename );
	const IRegion2D box = renameBox();
	homeCell( pane, box, NULL );
	homeFill( box, GameMakeColor( 8, 12, 18, 236 ) );
	UIStyle::litEdge( box, UIStyle::EDGE );
	homeWords( UIStyle::capitals( TheGameText->fetch( "GUI:OnlineNameChange" ) ), homeFont( UIStyle::MENU_TEXT_BOX_TITLE, TRUE ),
		( box.lo.x + box.hi.x ) / 2, homeIn( box, 0, 41, 0, 0 ).lo.y, UIStyle::INK, HOME_CENTRE, homePx( RENAME_WIDE - 2 * RENAME_PAD ) );
	UIStyle::litLine( box.lo.x, homeIn( box, 0, HEAD, 0, 0 ).lo.y, box.hi.x - box.lo.x, 1, UIStyle::FRAME );
	UIStyle::litLine( box.lo.x, homeIn( box, 0, FOOT_RULE, 0, 0 ).lo.y, box.hi.x - box.lo.x, 1, UIStyle::FRAME );

	const OnlineNickParts nick = OnlineSplitNick( TheGameSpyInfo->getLocalName() );
	const IRegion2D field = homeIn( box, RENAME_PAD, FIELD_TOP, RENAME_WIDE - RENAME_PAD, FIELD_FOOT );
	const Int middle = ( field.lo.y + field.hi.y ) / 2;
	homeFill( field, GameMakeColor( 0, 0, 0, 200 ) );
	homeEdge( field, UIStyle::EDGE_LIT );
	homeWords( nick.clan, homeFont( NAME_TEXT ), field.lo.x + homePx( INSET ), middle, UIStyle::MUTED );
	homeWords( nick.tag, homeFont( NAME_TEXT ), field.hi.x - homePx( INSET ), middle, UIStyle::MUTED, HOME_RIGHT );

	const Int under = homeIn( box, 0, UNDER_FIELD, 0, 0 ).lo.y;
	GameFont *hint = homeFont( UIStyle::MENU_TEXT_HINT );
	UnicodeString words;
	words.format( u"%d / %d", typedName().getLength(), (Int)NAME_MOST );
	const Int countWide = homeWords( words, hint, field.hi.x, under, UIStyle::INK, HOME_RIGHT );
	if (s_refusal.isNotEmpty())
		words = TheGameText->fetch( s_refusal );
	else
		words.format( TheGameText->fetch( "GUI:OnlineNameTagStays" ), nick.tag.str() );
	homeWords( words, hint, field.lo.x, under, s_refusal.isNotEmpty() ? HOME_RED : UIStyle::MUTED, HOME_LEFT,
		field.hi.x - field.lo.x - countWide - homePx( INSET ) );

	homeKey( pane, homeIn( box, RENAME_PAD, KEY_TOP, KEY_MIDDLE - KEY_GAP / 2, KEY_FOOT ), UIStyle::capitals( TheGameText->fetch( "GUI:Cancel" ) ), closeRename, 0,
		TRUE, HOME_TAB_TEXT );
	homeMainKey( pane, homeIn( box, KEY_MIDDLE + KEY_GAP / 2, KEY_TOP, RENAME_WIDE - RENAME_PAD, KEY_FOOT ),
		UIStyle::capitals( TheGameText->fetch( "GUI:OnlineSkinsSave" ) ), UnicodeString::TheEmptyString, saveName, canSaveName(), TRUE, HOME_TAB_TEXT );
	homeStandOn( FALSE );
}

static WindowMsgHandledType renameSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	switch (msg)
	{
		case GEM_EDIT_DONE:
			saveName( 0 );
			return MSG_HANDLED;
		case GEM_UPDATE_TEXT:
			s_refusal.clear();
			return MSG_HANDLED;
		case GWM_INPUT_FOCUS:
			return MSG_HANDLED;		// the field alone takes the keyboard
		case GWM_DESTROY:
			if (window == s_rename)
				s_rename = s_entry = NULL;
			return MSG_HANDLED;
		default:
			return MSG_IGNORED;
	}
}

static GameWinInputFunc s_renamePaneInput = NULL;

/// what the field makes nothing of ends here: Escape closes the box as it is let go
static WindowMsgHandledType renameInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	if (msg != GWM_CHAR)
		return s_renamePaneInput( window, msg, mData1, mData2 );
	if (mData1 == KEY_ESC && BitTest( mData2, KEY_STATE_UP ))
		closeRename( 0 );
	return MSG_HANDLED;
}

void onlineProfileRename( Int )
{
	if (s_rename || !onlineProfileMayRename())
		return;
	s_refusal.clear();
	s_rename = homeMakePane( NULL, "WOLProfileScreen.wnd:Rename", renameSystem, drawRename );
	s_renamePaneInput = s_rename->winGetInputFunc();
	s_rename->winSetInputFunc( renameInput );
	s_rename->winSetPosition( 0, 0 );
	s_rename->winSetSize( TheDisplay->getWidth(), TheDisplay->getHeight() );

	const OnlineNickParts nick = OnlineSplitNick( TheGameSpyInfo->getLocalName() );
	s_entry = homeMakeEntry( s_rename, "WOLProfileScreen.wnd:EntryName", s_rename );
	homeStandOn( TRUE );
	homeEntry( s_entry, renameField( renameBox(), nick ), UnicodeString::TheEmptyString, NAME_MOST );
	s_entry->winSetFont( homeFont( NAME_TEXT ) );
	homeStandOn( FALSE );
	// the box draws the field, with the clan and the tag in it
	GadgetTextEntrySetEnabledColor( s_entry, WIN_COLOR_UNDEFINED );
	GadgetTextEntrySetEnabledBorderColor( s_entry, WIN_COLOR_UNDEFINED );
	GadgetTextEntrySetHiliteColor( s_entry, WIN_COLOR_UNDEFINED );
	GadgetTextEntrySetHiliteBorderColor( s_entry, WIN_COLOR_UNDEFINED );
	GadgetTextEntrySetText( s_entry, nick.name );
	TheWindowManager->winSetModal( s_rename );
	TheWindowManager->winSetFocus( s_entry );
}

//-------------------------------------------------------------------------------------------------
// The screen.
//-------------------------------------------------------------------------------------------------

void WOLProfileScreenInit( WindowLayout *layout, void *userData )
{
	TheShell->showShellMap( TRUE );
	nextScreen = NULL;
	s_parent = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "WOLProfileScreen.wnd:ProfileParent" ) );
	s_tab = UIStyle::onlineTabAsked() == UIStyle::ONLINE_TAB_PASS ? UIStyle::ONLINE_TAB_PASS : UIStyle::ONLINE_TAB_PROFILE;
	UIStyle::onlinePageInit( s_parent, "WOLProfileScreen.wnd", s_tab );
	if (s_wantedId <= 0)
	{
		s_wantedId = TheGameSpyInfo->getLocalProfileID();
		s_wantedNick = TheGameSpyInfo->getLocalName();
	}
	OnlineXp xp;
	s_xpSerial = OnlineGetXp( xp );
	if (isPass())
		onlinePassPageOpen();
	else
		showPlayer();

	s_page = homeMakePane( s_parent, "WOLProfileScreen.wnd:Page", NULL, drawPage, turnPage );
	s_page->winSetPosition( 0, 0 );
	s_page->winSetSize( TheDisplay->getWidth(), TheDisplay->getHeight() );
	OnlinePlayPage page;
	page.parent = s_parent;
	page.tab = s_tab;
	page.menuBoard = TRUE;
	page.leave = leaveTo;
	onlinePlayAttach( page );

	layout->hide( FALSE );
	TheWindowManager->winSetFocus( s_parent );
}

void WOLProfileScreenShutdown( WindowLayout *layout, void *userData )
{
	closeRename( 0 );
	onlinePlayDetach();
	UIStyle::onlinePageShutdown( s_parent );
	TheDisplay->closeUnitStage();
	TheShell->hideBackground( FALSE );
	s_parent = s_page = NULL;
	layout->hide( TRUE );

	// a tab's screen goes over the hub this uncovers
	TheShell->shutdownComplete( layout, nextScreen != NULL );
	if (nextScreen != NULL)
		TheShell->push( AsciiString( nextScreen ) );
	nextScreen = NULL;
}

void WOLProfileScreenUpdate( WindowLayout *layout, void *userData )
{
	OnlineUpdate();		// the lines this screen waits on, whatever lies under it on the shell stack
	if (TheShell->top() != layout || layout->isHidden())
		return;		// a match that began here
	onlinePlayTick();
	if (!TheShell->isAnimFinished())
		return;
	onlinePlayPump();
	if (TheShell->top() != layout || s_parent == NULL)
		return;
	if (isPass())
		onlinePassPageTick();
	else
	{
		readPlayer();
		takeNameAnswer();
	}
	FriendsCornerUpdate();
}

WindowMsgHandledType WOLProfileScreenInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	if (msg != GWM_CHAR || mData1 != KEY_ESC)
		return MSG_IGNORED;
	if (BitTest( mData2, KEY_STATE_UP ) && !onlinePlayEscape() && !onlinePlayWaiting())
		onlineHeadPress( isPass() ? UIStyle::ONLINE_TAB_HOME : s_back );
	return MSG_HANDLED;
}

WindowMsgHandledType WOLProfileScreenSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	switch (msg)
	{
		case GWM_CREATE:
		case GWM_DESTROY:
			return MSG_HANDLED;
		case GWM_INPUT_FOCUS:
			if (mData1 == TRUE)
				*(Bool *)mData2 = TRUE;
			return MSG_HANDLED;
		default:
			return MSG_IGNORED;
	}
}

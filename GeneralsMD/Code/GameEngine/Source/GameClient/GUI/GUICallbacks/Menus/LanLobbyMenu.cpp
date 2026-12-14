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
// Modified 2025-2026 by Olcay Seygan for Zero Hour Reforged; see the git history.
// Modified 2026 by İlyas Akın for the macOS/Linux port; see NOTICE.md and the git history.

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

///////////////////////////////////////////////////////////////////////////////////////
// FILE: LanLobbyMenu.cpp
// Author: Chris Huybregts, October 2001
// Description: Lan Lobby Menu
///////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Lib/BaseType.h"
#include "Common/crc.h"
#include "Common/GameEngine.h"
#include "Common/GlobalData.h"
#include "Common/MultiplayerSettings.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerTemplate.h"
#include "Common/QuotedPrintable.h"
#include "Common/UserPreferences.h"
#include "GameClient/AnimateWindowManager.h"
#include "GameClient/GameText.h"
#include "GameClient/MapUtil.h"
#include "GameClient/Mouse.h"
#include "GameClient/WindowLayout.h"
#include "GameClient/Gadget.h"
#include "GameClient/Shell.h"
#include "GameClient/ShellHooks.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/GameInfoWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/MessageBox.h"
#include "GameClient/GameWindowTransitions.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/GUIUtil.h"
#include "GameNetwork/IPEnumeration.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameNetwork/LANGameInfo.h"
#include "GameNetwork/GameSpy/LobbyUtils.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/MenuBoxParts.h"
#include "GameClient/TouchUI.h"
#include "GameClient/UIStyle.h"

Bool LANisShuttingDown = false;
Bool LANbuttonPushed = false;
Bool LANSocketErrorDetected = FALSE;
char *LANnextScreen = NULL;

static Int	initialGadgetDelay = 2;
static Bool justEntered = FALSE;



LANPreferences::LANPreferences( void )
{
	// note, the superclass will put this in the right dir automatically, this is just a leaf name
	load("Network.ini");
}

LANPreferences::~LANPreferences()
{
}

UnicodeString LANPreferences::getUserName(void)
{
	UnicodeString ret;
	LANPreferences::const_iterator it = find("UserName");
	if (it == end())
	{
		IPEnumeration IPs;
		ret.translate(IPs.getMachineName());
		return ret;
	}

	ret = QuotedPrintableToUnicodeString(it->second);
	ret.trim();
	if (ret.isEmpty())
	{
		IPEnumeration IPs;
		ret.translate(IPs.getMachineName());
		return ret;
	}
	
	return ret;
}

Int LANPreferences::getPreferredColor(void)
{
	Int ret;
	LANPreferences::const_iterator it = find("Color");
	if (it == end())
	{
		return -1;
	}

	ret = atoi(it->second.str());
	if (ret < -1 || ret >= TheMultiplayerSettings->getNumColors())
		ret = -1;

	return ret;
}

Int LANPreferences::getPreferredFaction(void)
{
	Int ret;
	LANPreferences::const_iterator it = find("PlayerTemplate");
	if (it == end())
	{
		return PLAYERTEMPLATE_RANDOM;
	}

	ret = PlayerTemplateFromPreference(it->second);
	if (ret == PLAYERTEMPLATE_OBSERVER || !IsValidPlayerTemplatePick(ret))
		ret = PLAYERTEMPLATE_RANDOM;

	if (ret >= 0)
	{
		const PlayerTemplate *fac = ThePlayerTemplateStore->getNthPlayerTemplate(ret);
		if (!fac)
			ret = PLAYERTEMPLATE_RANDOM;
		else if (fac->getStartingBuilding().isEmpty())
			ret = PLAYERTEMPLATE_RANDOM;
	}

	return ret;
}

Bool LANPreferences::usesSystemMapDir(void)
{
	OptionPreferences::const_iterator it = find("UseSystemMapDir");
	if (it == end())
		return TRUE;

	if (strcasecmp(it->second.str(), "yes") == 0) {
		return TRUE;
	}
	return FALSE;
}

AsciiString LANPreferences::getPreferredMap(void)
{
	AsciiString ret;
	LANPreferences::const_iterator it = find("Map");
	if (it == end())
	{
		ret = getDefaultMap(TRUE);
		return ret;
	}

	ret = QuotedPrintableToAsciiString(it->second);
	ret.trim();
	// a mode's generated map is that mode room's, never a classic room's starting map
	if (ret.isEmpty() || !isValidMap(ret, TRUE) || IsDirectStrikeMap(ret) || IsApocalypseMap(ret) || IsAodMap(ret) || IsKothMap(ret))
	{
		ret = getDefaultMap(TRUE);
		return ret;
	}
	
	return ret;
}

Int LANPreferences::getNumRemoteIPs(void)
{
	Int ret;
	LANPreferences::const_iterator it = find("NumRemoteIPs");
	if (it == end())
	{
		ret = 0;
		return ret;
	}

	ret = atoi(it->second.str());
	return ret;
}

UnicodeString LANPreferences::getRemoteIPEntry(Int i)
{
	UnicodeString ret;
	AsciiString key;
	key.format("RemoteIP%d", i);

	AsciiString ipstr;
	AsciiString asciientry;

	LANPreferences::const_iterator it = find(key.str());
	if (it == end())
	{
		asciientry = "";
		return ret;
	}

	asciientry = it->second;

	asciientry.nextToken(&ipstr, ":");
	asciientry.set(asciientry.str() + 1); // skip the ':'

	ret.translate(ipstr);
	if (asciientry.getLength() > 0)
	{
		ret.concat(u"(");
		ret.concat(QuotedPrintableToUnicodeString(asciientry));
		ret.concat(u")");
	}

	return ret;
}

static const char superweaponRestrictionKey[] = "SuperweaponRestrict";

Int LANPreferences::getSuperweaponRestriction(void) const
{
  LANPreferences::const_iterator it = find(superweaponRestrictionKey);
  if (it == end())
  {
    return SUPERWEAPONS_ALLOW;
  }

  return SuperweaponRestrictionFromPreference( it->second );
}

void LANPreferences::setSuperweaponRestriction( Int restriction )
{
  AsciiString val;
  val.format( "%d", restriction );
  (*this)[superweaponRestrictionKey] = val;
}

static const char startingCashKey[] = "StartingCash";
Money LANPreferences::getStartingCash(void) const
{
  LANPreferences::const_iterator it = find(startingCashKey);
  if (it == end())
  {
    return TheMultiplayerSettings->getDefaultStartingMoney();
  }

  return TheMultiplayerSettings->getListedStartingMoney( strtoulAsWindows( it->second.str() ) );
}

void LANPreferences::setStartingCash( const Money & startingCash )
{
  AsciiString option;

  option.format( "%d", startingCash.countMoney() );

  (*this)[startingCashKey] = option;
}

// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////


// window ids ------------------------------------------------------------------------------
static NameKeyType parentLanLobbyID = NAMEKEY_INVALID;
static NameKeyType buttonBackID = NAMEKEY_INVALID;
static NameKeyType buttonClearID = NAMEKEY_INVALID;
static NameKeyType buttonHostID = NAMEKEY_INVALID;
static NameKeyType buttonJoinID = NAMEKEY_INVALID;
static NameKeyType buttonDirectConnectID = NAMEKEY_INVALID;
static NameKeyType buttonEmoteID = NAMEKEY_INVALID;
static NameKeyType staticToolTipID = NAMEKEY_INVALID;
static NameKeyType textEntryPlayerNameID = NAMEKEY_INVALID;
static NameKeyType textEntryChatID = NAMEKEY_INVALID;
static NameKeyType listboxPlayersID = NAMEKEY_INVALID;
static NameKeyType staticTextGameInfoID = NAMEKEY_INVALID;


// Window Pointers ------------------------------------------------------------------------
static GameWindow *parentLanLobby = NULL;
static GameWindow *buttonBack = NULL;
static GameWindow *buttonClear = NULL;
static GameWindow *buttonHost = NULL;
static GameWindow *buttonJoin = NULL;
static GameWindow *buttonDirectConnect = NULL;
static GameWindow *buttonEmote = NULL;
static GameWindow *staticToolTip = NULL;
static GameWindow *textEntryPlayerName = NULL;
static GameWindow *textEntryChat = NULL;
static GameWindow *staticTextGameInfo = NULL;

// Create Game asks the three modes (AskGameMode) and its answer comes here, for a Classic room or one that
// stands on a Direct Strike island or an Apocalypse map from the start (TheHostGameMode, spent by the room)
static void hostRoom( Int mode )
{
	if (TheLAN == NULL)
		return;	// the lobby went while the question was up
	TheHostGameMode = mode;
	TheLAN->RequestGameCreate( UnicodeString(u""), FALSE );
}

/// the Missions picker's CO-OP: a room on TheCoopPick's mission (LanGameOptionsMenu spends the pick)
static void hostCoopRoom( void )
{
	hostRoom( HOST_MODE_COOP );
}

/* MISSIONS, left of JOIN GAME as CREATE GAME stands right of it: the online hub's picker over the lobby.
	 The master has no window for it, so it is made once on the panel the foot's keys sit on.
	 ponytail: desktop only, a phone's foot row has no room left; a fourth key there when touch wants co-op */
static GameWindow *buttonMissions = NULL;
static const char *const MISSIONS_KEY = "LanLobbyMenu.wnd:ButtonMissions";

static void makeMissionsKey( void )
{
	buttonMissions = NULL;
	GameWindow *panel = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "LanLobbyMenu.wnd:GadgetParent" ) );
	if (panel == NULL || TouchUI_enabled())
		return;
	const NameKeyType id = NAMEKEY( MISSIONS_KEY );
	buttonMissions = TheWindowManager->winGetWindowFromId( panel, id );		// the lobby's next init
	if (buttonMissions == NULL)
	{
		WinInstanceData inst;
		inst.init();
		BitSet( inst.m_style, GWS_PUSH_BUTTON | GWS_MOUSE_TRACK );
		inst.m_decoratedNameString = MISSIONS_KEY;
		inst.m_id = (Int)id;
		buttonMissions = TheWindowManager->gogoGadgetPushButton( panel, WIN_STATUS_ENABLED, 0, 0, 1, 1, &inst,
			UIStyle::menuFont( UIStyle::MENU_TEXT_LABEL, TRUE ), FALSE );
		if (buttonMissions == NULL)
			return;
	}
	GadgetButtonSetText( buttonMissions, TheGameText->fetch( "GUI:OnlineHubMissions" ) );
	LobbyMenuKey( buttonMissions, FALSE );
	LobbyPlaceOnBoard( buttonMissions, 928, 976, 1228, 1028 );
	buttonMissions->winHide( FALSE );
	buttonMissions->winBringToTop();
}

//external declarations of the Gadgets the callbacks can use
NameKeyType listboxChatWindowID = NAMEKEY_INVALID;
GameWindow *listboxChatWindow = NULL;
GameWindow *listboxPlayers = NULL;
NameKeyType listboxGamesID = NAMEKEY_INVALID;
GameWindow *listboxGames = NULL;

// hack to disable framerate limiter in LAN games
//static Bool shellmapOn;
static Bool useFpsLimit;
static UnicodeString defaultName;

static void playerTooltip(GameWindow *window,
													WinInstanceData *instData,
													UnsignedInt mouse)
{
	Int x, y, row, col;
	x = LOLONGTOSHORT(mouse);
	y = HILONGTOSHORT(mouse);

	GadgetListBoxGetEntryBasedOnXY(window, x, y, row, col);

	if (row == -1 || col == -1)
	{
		//TheMouse->setCursorTooltip( TheGameText->fetch("TOOLTIP:LobbyPlayers") );
		return;
	}

	// Back deletes TheLAN at once and the lobby stays on screen while its exit animation plays, so the
	// pointer can still be resting on this list.
	if (!TheLAN)
		return;

	UnsignedInt playerIP = (UnsignedInt)(uintptr_t)GadgetListBoxGetItemData( window, row, col );
	LANPlayer *player = TheLAN->LookupPlayer(playerIP);
	if (!player)
	{
		DEBUG_CRASH(("No player info in listbox!"));
		//TheMouse->setCursorTooltip( TheGameText->fetch("TOOLTIP:LobbyPlayers") );
		return;
	}
	UnicodeString tooltip;
	tooltip.format(TheGameText->fetch("TOOLTIP:LANPlayer"), player->getName().str(), player->getLogin().str(), player->getHost().str());
	TheMouse->setCursorTooltip( tooltip );
}


//-------------------------------------------------------------------------------------------------
// The lobby in the menu language (MENU-REDESIGN.md package 10, README-game-lists.md "lists-lan"): frame A
// round the board, the title with "Local network", the player's name at the title row's right end, the
// games (LobbyUtils.cpp's list), the chat, the picked game (GameInfoWindow.cpp) over the players, the keys.
// Every number is at 1080 on the board; Tools/lanlobby_layout.py holds the windows' rects.
//-------------------------------------------------------------------------------------------------
static GameWinDrawFunc s_panelDraw = NULL;
static Int s_pickedOffset = -2;			///< the list row the picked block shows, -1 for none
static Int s_keysLit = -1;					///< which key is lit: 1 Join Game, 2 Create Game
static Bool s_joinLit = FALSE;
static Int s_playersTop = 752;			///< the players' head on the board

/// a listed game as its row reads
static Bool lanRow( LANGameInfo *game, LobbyGameRow &row )
{
	if (game == NULL)
		return FALSE;
	row.name = game->getPlayerName( 0 );
	row.mode = game->getCoopKind() > 0 ? HOST_MODE_COOP : LobbyMapMode( game->getMap() );
	row.map = LobbyMapName( game->getMap() );
	row.seated = 0;
	row.seats = 0;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const GameSlot *slot = game->getConstSlot( i );
		if (slot == NULL || slot->getState() == SLOT_CLOSED)
			continue;
		++row.seats;
		if (slot->isOccupied())
			++row.seated;
	}
	row.ping = -1;
	row.password = FALSE;
	// a LAN announcement carries no build: the host refuses another build's join, and says so
	row.state = LobbyGameStateOf( FALSE, game->isGameInProgress(), FALSE, row.seated >= row.seats );
	return TRUE;
}

static void drawLanGameRow( GameWindow *list, Int row, const IRegion2D &rect, const IRegion2D &clip )
{
	(void)clip;
	LobbyGameRow game;
	if (TheLAN && lanRow( TheLAN->LookupGameByListOffset( row ), game ))
		LobbyDrawGameRow( row, game, rect, TRUE );
}

static void drawLanGames( GameWindow *window, WinInstanceData * )
{
	LobbyDrawRows( window, drawLanGameRow );
	LobbyDrawGameFoot( window, FALSE, TheGameText->fetch( "GUI:LobbyEmptyLan" ) );
}

static void drawLanPlayerRow( GameWindow *list, Int row, const IRegion2D &rect, const IRegion2D &clip )
{
	IRegion2D inset = rect;
	inset.lo.x += UIStyle::px( 2.0f );
	// the player's platform mark where the name starts, the name after it
	if (TheLAN)
	{
		const UnsignedInt ip = (UnsignedInt)(uintptr_t)GadgetListBoxGetItemData( list, row, 0 );
		const Int size = min( UIStyle::tallPx( 18.0f ), rect.hi.y - rect.lo.y );
		inset.lo.x += UIStyle::drawPlatform( TheLAN->getPlatform( ip ), inset.lo.x + UIStyle::tallPx( 10.0f ), ( rect.lo.y + rect.hi.y ) / 2,
			size, UIStyle::INK );
	}
	LobbyDrawCell( list, row, 0, inset, clip, LOBBY_ALIGN_LEFT );
}

static UnicodeString s_lanWholeName;		///< touch: the local name before the protocol's 12 letters cut it

/* touch: the LAN carries 12 letters of a name, so a longer one goes out cut with the ellipsis (LanLobbyMenuInit);
	 our own row knows the whole name and shows it as far as the column takes it, cut there only if it must */
static void showWholeLocalName( GameWindow *list, Int row )
{
	const UnicodeString cut = LobbyCutName( s_lanWholeName, g_lanPlayerNameLength );
	Color color;
	const UnicodeString shown = GadgetListBoxGetTextAndColor( list, &color, row, 0 );
	if (s_lanWholeName.compare( cut ) == 0 || shown.compare( cut ) != 0)
		return;
	Int x, y, left, width;
	list->winGetScreenPosition( &x, &y );
	LobbyColumnSpan( list, x, 0, left, width );
	const UnicodeString whole = UIStyle::fitName( s_lanWholeName, list->winGetFont(),
		width - 2 * UIStyle::tallPx( 10.0f ) - UIStyle::px( 2.0f ) );
	if (whole.compare( shown ) != 0)
		GadgetListBoxAddEntryText( list, whole, color, row, 0 );
}

/* touch: the name field holds the protocol's 12 letters (MAXLEN 12), so a longer name sits in it cut with the
	 ellipsis; while nobody types in it the field shows the whole name as far as its width takes it, as our row in the
	 players' list does.  The entry draws its well with its own words hidden, then the whole name where they stand. */
static GameWinDrawFunc s_nameEntryDraw = NULL;
static DisplayString *s_nameWhole = NULL;

static void drawLanNameEntry( GameWindow *window, WinInstanceData *instData )
{
	const UnicodeString cut = LobbyCutName( s_lanWholeName, g_lanPlayerNameLength );
	const Bool whole = s_lanWholeName.compare( cut ) != 0 && GadgetTextEntryGetText( window ).compare( cut ) == 0
		&& TheWindowManager->winGetFocus() != window && BitTest( window->winGetStatus(), WIN_STATUS_ENABLED );
	if (!whole)
	{
		if (s_nameEntryDraw)
			s_nameEntryDraw( window, instData );
		return;
	}
	const Color enabled = window->winGetEnabledTextColor(), enabledBorder = window->winGetEnabledTextBorderColor();
	const Color hilite = window->winGetHiliteTextColor(), hiliteBorder = window->winGetHiliteTextBorderColor();
	window->winSetEnabledTextColors( WIN_COLOR_UNDEFINED, enabledBorder );
	window->winSetHiliteTextColors( WIN_COLOR_UNDEFINED, hiliteBorder );
	if (s_nameEntryDraw)
		s_nameEntryDraw( window, instData );
	window->winSetEnabledTextColors( enabled, enabledBorder );
	window->winSetHiliteTextColors( hilite, hiliteBorder );

	// where W3DGadgetTextEntryDraw puts a line that fits: 7 in, centred, 14 of the width its room
	Int x, y, width, height;
	window->winGetScreenPosition( &x, &y );
	window->winGetSize( &width, &height );
	GameFont *font = window->winGetFont();
	// fitted again only for a new string, font or width: the whole name is set once a visit (LanLobbyMenuInit),
	// and the string goes with the screen (shutdownComplete)
	static Int fittedWidth = -1;
	if (s_nameWhole == NULL)
	{
		s_nameWhole = TheDisplayStringManager->newDisplayString();
		fittedWidth = -1;
	}
	if (s_nameWhole->getFont() != font)
	{
		s_nameWhole->setFont( font );
		fittedWidth = -1;
	}
	if (fittedWidth != width)
	{
		fittedWidth = width;
		s_nameWhole->setText( UIStyle::fitName( s_lanWholeName, font, width - 14 ) );
	}
	const Bool lit = BitTest( instData->getState(), WIN_STATE_HILITED );
	s_nameWhole->draw( x + 7, y + max( 1, ( height - TheWindowManager->winFontHeight( font ) ) / 2 ),
		lit ? hilite : enabled, lit ? hiliteBorder : enabledBorder );
}

/// the players, the local one gold
static void drawLanPlayers( GameWindow *window, WinInstanceData * )
{
	Int local = -1;
	for (Int row = 0; TheLAN && row < GadgetListBoxGetNumEntries( window ); ++row)
		if ((UnsignedInt)(uintptr_t)GadgetListBoxGetItemData( window, row, 0 ) == TheLAN->GetLocalIP())
			local = row;
	if (TouchUI_enabled() && local >= 0)
		showWholeLocalName( window, local );
	LobbyDrawRows( window, drawLanPlayerRow, local );
}

/* The phone's games head (LanLobbyMenuTouch.wnd): GAMES and its count at 180 beside the players' head, the
	 column words a line under them at 238, the rule at 260 over the list's 264.  LobbyDrawGameHead's 33 between
	 its two lines holds desktop type, not the 13 dp floor's 30 px.
	 ponytail: the LAN column words copied from LobbyUtils.cpp's HEAD_KEYS; LobbyDrawGameHead taking the touch
	 spacing itself would retire this and fix the online list's head too */
static void drawLanTouchGameHead( const UnicodeString &count )
{
	LobbyDrawSection( TheGameText->fetch( "GUI:Games" ), count, UIStyle::ONLINE_LEFT, 180, 1310, 0 );
	static const struct { Int column; const char *key; } HEADS[] = {
		{ LOBBY_COL_GAME, "GUI:OnlineLobbyColGame" }, { LOBBY_COL_MODE, "GUI:OnlineHeadMode" },
		{ LOBBY_COL_MAP, "GUI:OnlineMapLabel" }, { LOBBY_COL_PLAYERS, "GUI:OnlineLobbyColPlayers" },
		{ LOBBY_COL_STATE, "GUI:DisconnectState" } };
	GameFont *font = UIStyle::menuFont( UIStyle::MENU_TEXT_LABEL, TRUE );
	const Int middle = LobbyBoardY( 238.0f );
	for (Int i = 0; i < (Int)ARRAY_SIZE( HEADS ); ++i)
	{
		Int left, right;
		if (LobbyGameColumnSpan( HEADS[ i ].column, TRUE, left, right ))
			UIStyle::drawTracked( UIStyle::capitals( TheGameText->fetch( HEADS[ i ].key ) ), font, LobbyBoardX( (Real)left ),
				middle - font->height / 2, UIStyle::MUTED, UIStyle::MENU_LABEL_TRACKING );
	}
	UIStyle::litLine( LobbyBoardX( (Real)UIStyle::ONLINE_LEFT ), LobbyBoardY( 260.0f ),
		LobbyBoardX( 1286.0f ) - LobbyBoardX( (Real)UIStyle::ONLINE_LEFT ), 1, UIStyle::FRAME );
}

/* touch: the foot one row of 64 dp keys on the content's edges, JOIN GAME the main key at the right, CREATE GAME
	 8 dp before it, DIRECT CONNECT at the left; the chat's entry and SEND 48 dp high and the players' list end 8 dp
	 over the keys, the chat's log 8 dp over the entry.  On the spread board (LobbySpreadBoard), in screen pixels. */
static Int lanTouchKeysTop( void )
{
	return LobbyBoardY( 1028.0f ) - TouchUI_primaryKeyHeight();
}

static void placeLanTouchFoot( void )
{
	const Int top = lanTouchKeysTop(), bottom = top + TouchUI_primaryKeyHeight();
	const Int left = LobbyBoardX( (Real)UIStyle::ONLINE_LEFT ), right = LobbyBoardX( (Real)UIStyle::ONLINE_RIGHT );
	const Int width = TouchUI_primaryKeyWidth(), gap = TouchUI_gap();
	LobbyPlaceOnScreen( buttonDirectConnect, MenuBox::region( left, top, left + width, bottom ) );
	LobbyPlaceOnScreen( buttonJoin, MenuBox::region( right - width, top, right, bottom ) );
	LobbyPlaceOnScreen( buttonHost, MenuBox::region( right - 2 * width - gap, top, right - width - gap, bottom ) );
	const Int entryBottom = top - gap, entryTop = entryBottom - TouchUI_target();
	const Int chatRight = LobbyBoardX( 1310.0f ), sendLeft = LobbyBoardX( 1110.0f );
	LobbyPlaceOnScreen( textEntryChat, MenuBox::region( left, entryTop, sendLeft - gap, entryBottom ) );
	LobbyPlaceOnScreen( buttonEmote, MenuBox::region( sendLeft, entryTop, chatRight, entryBottom ) );
	LobbyPlaceOnScreen( listboxChatWindow, MenuBox::region( left, LobbyBoardY( 582.0f ), chatRight, entryTop - gap ) );
}

/// the panel: frame A on its glass, the head, the games', the chat's and the players' heads, the foot's hint
static void drawLanPanel( GameWindow *window, WinInstanceData *instData )
{
	// on a phone the board is spread over the safe area (LobbySpreadBoard) and stands on it as every sheet does
	// (TouchBox::drawSheetFrame): the screen veiled, the glass and the touch frame, the strips beside it dark
	const Bool touch = TouchUI_enabled();
	const IRegion2D panel = LobbyBoardRect( UIStyle::MENU_PANEL_LEFT, UIStyle::MENU_PANEL_TOP, UIStyle::MENU_PANEL_RIGHT,
		UIStyle::MENU_PANEL_BOTTOM );
	if (touch)
	{
		UIStyle::veil( 150 );
		UIStyle::glass( panel, 216 );
		UIStyle::frameTouch( panel, 240 );
	}
	else
	{
		UIStyle::glass( panel, 168 );
		UIStyle::frameA( panel );
	}

	// the title in 40 px bold spaced capitals from the content's 60, "Local network" after it, the lit rule.
	// On a phone the row is 40 to 152 for the 48 dp name field, BACK at 60 to 300 with the title 24 after it, the
	// rule at 166 (LanLobbyMenuTouch.wnd)
	GameFont *titleFont = UIStyle::menuFont( UIStyle::MENU_TEXT_TITLE, TRUE );
	const Int titleMiddle = LobbyBoardY( touch ? 96.0f : 70.0f );
	const Int titleLeft = LobbyBoardX( touch ? 324.0f : 60.0f );
	const UnicodeString title = UIStyle::capitals( TheGameText->fetch( "GUI:LANLobby" ) );
	const Int titleWidth = UIStyle::drawTracked( title, titleFont, titleLeft, titleMiddle - titleFont->height / 2,
		UIStyle::INK, 4.0f );
	LobbyDrawWords( 13, TheGameText->fetch( "GUI:LocalNetwork" ), 20, FALSE, titleLeft + titleWidth + UIStyle::px( 24.0f ),
		titleMiddle + UIStyle::px( 4.0f ), UIStyle::MUTED );
	// touch: the rule on the content's edges, inside the frame's sides as a sheet's bar rule
	const Int ruleLeft = touch ? LobbyBoardX( (Real)UIStyle::ONLINE_LEFT ) : panel.lo.x;
	const Int ruleRight = touch ? LobbyBoardX( (Real)UIStyle::ONLINE_RIGHT ) : panel.hi.x;
	UIStyle::litLine( ruleLeft, LobbyBoardY( touch ? 166.0f : (Real)UIStyle::MENU_HEADER_RULE ), ruleRight - ruleLeft,
		max( 1, UIStyle::px( 2.0f ) ), UIStyle::FRAME );
	GameFont *label = UIStyle::menuFont( UIStyle::MENU_TEXT_LABEL, TRUE );
	const UnicodeString nameLabel = UIStyle::capitals( TheGameText->fetch( "GUI:LobbyPlayerName" ) );
	UIStyle::drawTracked( nameLabel, label, LobbyBoardX( 1346.0f ) - UIStyle::trackedWidth( nameLabel, label, UIStyle::MENU_LABEL_TRACKING ),
		titleMiddle - label->height / 2, UIStyle::INK, UIStyle::MENU_LABEL_TRACKING );

	// the games' head with its count; the chat's; the players' with theirs
	Int open = 0, playing = 0;
	for (LANGameInfo *game = TheLAN ? TheLAN->LookupGameByListOffset( 0 ) : NULL; game; game = game->getNext())
	{
		LobbyGameRow row;
		lanRow( game, row );
		if (row.state == LOBBY_STATE_PLAYING)
			++playing;
		else if (row.state == LOBBY_STATE_OPEN)
			++open;
	}
	UnicodeString count;
	if (playing > 0)
		count.format( TheGameText->fetch( "GUI:OnlineLobbyCount" ), open, playing );
	else
		count.format( TheGameText->fetch( "GUI:OnlineLobbyCountOpen" ), open );
	// the heads stand 62 and 28 over their lists, wherever the master put them
	if (touch)
		drawLanTouchGameHead( count );
	else
		LobbyDrawGameHead( 132, TRUE, count, -1 );
	LobbyDrawSection( TheGameText->fetch( "GUI:RoomChat" ), UnicodeString::TheEmptyString, UIStyle::ONLINE_LEFT, touch ? 548 : 454, 1310, 14 );
	count.format( u"%d", listboxPlayers ? GadgetListBoxGetNumEntries( listboxPlayers ) : 0 );
	LobbyDrawSection( TheGameText->fetch( "GUI:Players" ), count, 1334, s_playersTop, 1860, 15 );

	// a phone's foot has no room for the hint, and a tap on the list and JOIN GAME need none
	const Int hintLeft = 684;
	if (!LANbuttonPushed && !touch)
		LobbyDrawWords( 12, TheGameText->fetch( s_joinLit ? "GUI:LobbyHintJoin" : "GUI:LobbyHintHost" ), UIStyle::MENU_TEXT_HINT, FALSE,
			LobbyBoardX( (Real)hintLeft ), LobbyBoardY( 1002.0f ), UIStyle::MUTED );
	(void)window;
	(void)instData;
}

/// the players under the picked game, or the whole column while nothing is picked
static void placeLanPlayers( Bool picked )
{
	// 32 over the foot's keys at 976; on a phone under the picked game's 596, 8 dp over the foot's keys
	if (TouchUI_enabled())
	{
		s_playersTop = picked ? 606 : 180;
		LobbyPlaceOnScreen( listboxPlayers, MenuBox::region( LobbyBoardX( 1334.0f ), LobbyBoardY( s_playersTop + 34.0f ),
			LobbyBoardX( 1860.0f ), lanTouchKeysTop() - TouchUI_gap() ) );
		return;
	}
	s_playersTop = picked ? 752 : 130;
	LobbyPlaceOnBoard( listboxPlayers, 1334, s_playersTop + 34, 1860, 944 );
}

/* Each frame: the first game is picked while games exist and none is; the picked block follows the pick; Join
	 Game takes any game, lit for one it can take, else Create Game is the lit key. */
static void syncLanPicked( void )
{
	if (TheLAN == NULL || listboxGames == NULL || buttonJoin == NULL || buttonHost == NULL)
		return;
	Int selected = -1;
	GadgetListBoxGetSelected( listboxGames, &selected );
	if (selected < 0 && GadgetListBoxGetNumEntries( listboxGames ) > 0)
	{
		GadgetListBoxSetSelected( listboxGames, 0 );
		selected = 0;
	}
	LANGameInfo *game = selected >= 0 ? TheLAN->LookupGameByListOffset( selected ) : NULL;
	const Int offset = game ? selected : -1;
	if (offset != s_pickedOffset)
	{
		s_pickedOffset = offset;
		placeLanPlayers( game != NULL );
		if (game)
			RefreshGameInfoWindow( game, game->getName() );
		else
			HideGameInfoWindow( TRUE );
	}
	LobbyGameRow row;
	s_joinLit = lanRow( game, row ) && row.state == LOBBY_STATE_OPEN;
	buttonJoin->winEnable( game != NULL );
	const Int lit = s_joinLit ? 1 : 2;
	if (lit != s_keysLit)
	{
		s_keysLit = lit;
		LobbyMenuKey( buttonJoin, lit == 1 );
		LobbyMenuKey( buttonHost, lit == 2 );
	}
}

/// the look on the master's windows, from init
static void initLanLook( void )
{
	GameWindow *panel = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "LanLobbyMenu.wnd:GadgetParent" ) );
	if (panel && panel->winGetDrawFunc() != drawLanPanel)
	{
		s_panelDraw = panel->winGetDrawFunc();
		panel->winSetDrawFunc( drawLanPanel );
	}
	(void)s_panelDraw;
	if (listboxGames)
	{
		static const Int percent[ 2 ] = { 100, 0 };
		LobbySetColumns( listboxGames, 2, percent );
		listboxGames->winSetDrawFunc( drawLanGames );
	}
	if (listboxPlayers)
	{
		GadgetListBoxSetFont( listboxPlayers, UIStyle::menuFont( UIStyle::MENU_TEXT_BODY ) );
		listboxPlayers->winSetDrawFunc( drawLanPlayers );
	}
	LobbyMenuChat( listboxChatWindow, UIStyle::MENU_TEXT_LABEL + 2 );
	LobbyMenuEntry( textEntryChat, UIStyle::MENU_TEXT_BODY, UIStyle::INK );
	LobbyMenuEntry( textEntryPlayerName, UIStyle::MENU_TEXT_ROW_FIGURE, UIStyle::GOLD );
	if (TouchUI_enabled() && textEntryPlayerName)
	{
		s_nameEntryDraw = textEntryPlayerName->winGetDrawFunc();
		textEntryPlayerName->winSetDrawFunc( drawLanNameEntry );
	}
	GameWindow *keys[] = { buttonBack, buttonDirectConnect, buttonClear, buttonEmote };
	for (Int k = 0; k < (Int)ARRAY_SIZE( keys ); ++k)
		LobbyMenuKey( keys[ k ], FALSE );
	s_pickedOffset = -2;
	s_keysLit = -1;
	s_joinLit = FALSE;
}

//-------------------------------------------------------------------------------------------------
/** Initialize the Lan Lobby Menu */
//-------------------------------------------------------------------------------------------------
void LanLobbyMenuInit( WindowLayout *layout, void *userData )
{
	LANnextScreen = NULL;
	LANbuttonPushed = false;
	LANisShuttingDown = false;

	// get the ids for our controls
	parentLanLobbyID = TheNameKeyGenerator->nameToKey( AsciiString( "LanLobbyMenu.wnd:LanLobbyMenuParent" ) );
	buttonBackID = TheNameKeyGenerator->nameToKey( AsciiString( "LanLobbyMenu.wnd:ButtonBack" ) );
	buttonClearID = TheNameKeyGenerator->nameToKey( AsciiString( "LanLobbyMenu.wnd:ButtonClear" ) );
	buttonHostID = TheNameKeyGenerator->nameToKey( AsciiString( "LanLobbyMenu.wnd:ButtonHost" ) );
	buttonJoinID = TheNameKeyGenerator->nameToKey( AsciiString( "LanLobbyMenu.wnd:ButtonJoin" ) );
	buttonDirectConnectID = TheNameKeyGenerator->nameToKey( AsciiString( "LanLobbyMenu.wnd:ButtonDirectConnect" ) );
	buttonEmoteID = TheNameKeyGenerator->nameToKey( AsciiString( "LanLobbyMenu.wnd:ButtonEmote" ) );
	staticToolTipID = TheNameKeyGenerator->nameToKey( AsciiString( "LanLobbyMenu.wnd:StaticToolTip" ) );
	textEntryPlayerNameID = TheNameKeyGenerator->nameToKey( AsciiString( "LanLobbyMenu.wnd:TextEntryPlayerName" ) );
	textEntryChatID = TheNameKeyGenerator->nameToKey( AsciiString( "LanLobbyMenu.wnd:TextEntryChat" ) );
	listboxPlayersID = TheNameKeyGenerator->nameToKey( AsciiString( "LanLobbyMenu.wnd:ListboxPlayers" ) );
	listboxChatWindowID = TheNameKeyGenerator->nameToKey( AsciiString( "LanLobbyMenu.wnd:ListboxChatWindowLanLobby" ) );
	listboxGamesID = TheNameKeyGenerator->nameToKey( AsciiString( "LanLobbyMenu.wnd:ListboxGames" ) );
	staticTextGameInfoID = TheNameKeyGenerator->nameToKey( AsciiString( "LanLobbyMenu.wnd:StaticTextGameInfo" ) );


	// Get pointers to the window buttons
	parentLanLobby = TheWindowManager->winGetWindowFromId( NULL, parentLanLobbyID );
	buttonBack = TheWindowManager->winGetWindowFromId( NULL,  buttonBackID);
	buttonClear = TheWindowManager->winGetWindowFromId( NULL,  buttonClearID);
	buttonHost = TheWindowManager->winGetWindowFromId( NULL, buttonHostID );
	buttonJoin = TheWindowManager->winGetWindowFromId( NULL, buttonJoinID );
	buttonDirectConnect = TheWindowManager->winGetWindowFromId( NULL, buttonDirectConnectID );
	buttonEmote = TheWindowManager->winGetWindowFromId( NULL,buttonEmoteID  );
	staticToolTip = TheWindowManager->winGetWindowFromId( NULL, staticToolTipID );
	textEntryPlayerName = TheWindowManager->winGetWindowFromId( NULL, textEntryPlayerNameID );
	textEntryChat = TheWindowManager->winGetWindowFromId( NULL, textEntryChatID );
	listboxPlayers = TheWindowManager->winGetWindowFromId( NULL, listboxPlayersID );
	listboxChatWindow = TheWindowManager->winGetWindowFromId( NULL, listboxChatWindowID );
	listboxGames = TheWindowManager->winGetWindowFromId( NULL, listboxGamesID );
	staticTextGameInfo = TheWindowManager->winGetWindowFromId( NULL, staticTextGameInfoID );
	listboxPlayers->winSetTooltipFunc(playerTooltip);
	// the chat is prose: its lines keep the font's height, not a list's 56 dp touch rows
	if (TouchUI_enabled() && listboxChatWindow)
		GadgetListBoxSetMinRowHeight( listboxChatWindow, 0 );
	// touch: the board spread over the safe area, the foot one row; before the picked game's window takes its place
	LobbySpreadBoard( TouchUI_enabled() );
	if (TouchUI_enabled())
	{
		LobbySpreadWindows( TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "LanLobbyMenu.wnd:GadgetParent" ) ) );
		placeLanTouchFoot();
	}
	initLanLook();
	makeMissionsKey();

	// Show Menu
	layout->hide( FALSE );

	// Init LAN API Singleton
	if (!TheLAN)
	{
		TheLAN = NEW LANAPI();	/// @todo clh delete TheLAN and 
		useFpsLimit = TheGlobalData->m_useFpsLimit;
	}
	else
	{
		TheWritableGlobalData->m_useFpsLimit = useFpsLimit;
		TheLAN->reset();
	}

	// Choose an IP address, then initialize the LAN singleton
	UnsignedInt IP = TheGlobalData->m_defaultIP;
	IPEnumeration IPs;

	if (!IP)
	{
		EnumeratedIP *IPlist = IPs.getAddresses();
		/*
		while (IPlist && IPlist->getNext())
		{
			IPlist = IPlist->getNext();
		}
		*/
		DEBUG_ASSERTCRASH(IPlist, ("No IP addresses found!"));
		if (!IPlist)
		{
			/// @todo: display error and exit lan lobby if no IPs are found
		}

		//UnicodeString str;
		//str.format(L"Local IP chosen: %hs", IPlist->getIPstring().str());
		//GadgetListBoxAddEntryText(listboxChatWindow, str, chatSystemColor, -1, 0);
		IP = IPlist->getIP();
	}
	else
	{
		/*
		UnicodeString str;
		str.format(L"Default local IP: %d.%d.%d.%d",
			(IP >> 24),
			(IP >> 16) & 0xFF,
			(IP >> 8) & 0xFF,
			IP & 0xFF);
		GadgetListBoxAddEntryText(listboxChatWindow, str, chatSystemColor, -1, 0);
		*/
	}

	// TheLAN->init() sets us to be in a LAN menu screen automatically.
	TheLAN->init();
	if (TheLAN->SetLocalIP(IP) == FALSE) {
		LANSocketErrorDetected = TRUE;
	}

	//Initialize the gadgets on the window
	//UnicodeString	txtInput;
	//txtInput.translate(IPs.getMachineName());
	LANPreferences prefs;
	/* -lanname beats the preferences file, because two copies on one machine share that file and a
		 host denies the second one as a duplicate name.  See parseLanName in CommandLine.cpp. */
	if (TheGlobalData->m_lanPlayerName.isNotEmpty())
		defaultName.translate( TheGlobalData->m_lanPlayerName );
	else
		defaultName = prefs.getUserName();
	// touch: a name past the protocol's 12 letters reads cut with the ellipsis, as the field and the players' list show it
	s_lanWholeName = defaultName;
	if (TouchUI_enabled())
		defaultName = LobbyCutName( defaultName, g_lanPlayerNameLength );
	while (defaultName.getLength() > g_lanPlayerNameLength)
		defaultName.removeLastChar();
	GadgetTextEntrySetText( textEntryPlayerName, defaultName);
	// Clear the text entry line
	GadgetTextEntrySetText(textEntryChat, UnicodeString::TheEmptyString);

	GadgetListBoxReset(listboxPlayers);
	GadgetListBoxReset(listboxGames);

	while (defaultName.getLength() > g_lanPlayerNameLength)
		defaultName.removeLastChar();
	TheLAN->RequestSetName(defaultName);
	TheLAN->RequestLocations();

	/*
	UnicodeString unicodeChat;

	unicodeChat = L"Local IP list:";
	GadgetListBoxAddEntryText(listboxChatWindow, unicodeChat, chatSystemColor, -1, 0);

	IPlist = IPs.getAddresses();
	while (IPlist)
	{
		unicodeChat.translate(IPlist->getIPstring());
		GadgetListBoxAddEntryText(listboxChatWindow, unicodeChat, chatSystemColor, -1, 0);
		IPlist = IPlist->getNext();
	}
	*/

	// Set Keyboard to Main Parent
	//TheWindowManager->winSetFocus( parentLanLobby );
	TheWindowManager->winSetFocus( textEntryChat );
	CreateLANGameInfoWindow(staticTextGameInfo);
	/* EA's placeholder only gives the picked game its rect.  Shown, it is a NOINPUT window over the right
		 column, and with nothing picked the players' list grows up under it, so a click there reached nobody. */
	if (staticTextGameInfo)
		staticTextGameInfo->winHide(TRUE);

	//TheShell->showShellMap(FALSE);
	//shellmapOn = FALSE;
	// coming out of a game, re-load the shell map
	TheShell->showShellMap(TRUE);
		
	// check for MOTD
	TheLAN->checkMOTD();
	layout->hide(FALSE);
	layout->bringForward();

	justEntered = TRUE;
	initialGadgetDelay = 2;
	GameWindow *win = TheWindowManager->winGetWindowFromId(NULL, TheNameKeyGenerator->nameToKey("LanLobbyMenu.wnd:GadgetParent"));
	if(win)
		win->winHide(TRUE);

	
	// animate controls
	//TheShell->registerWithAnimateManager(parentLanLobby, WIN_ANIMATION_SLIDE_TOP, TRUE);
//	TheShell->registerWithAnimateManager(buttonHost, WIN_ANIMATION_SLIDE_LEFT, TRUE, 600);
//	TheShell->registerWithAnimateManager(buttonJoin, WIN_ANIMATION_SLIDE_LEFT, TRUE, 400);
//	TheShell->registerWithAnimateManager(buttonDirectConnect, WIN_ANIMATION_SLIDE_LEFT, TRUE, 200);
//	//TheShell->registerWithAnimateManager(buttonOptions, WIN_ANIMATION_SLIDE_LEFT, TRUE, 1);
//	TheShell->registerWithAnimateManager(buttonBack, WIN_ANIMATION_SLIDE_RIGHT, TRUE, 1);

} // GameLobbyMenuInit

//-------------------------------------------------------------------------------------------------
/** This is called when a shutdown is complete for this menu */
//-------------------------------------------------------------------------------------------------
static void shutdownComplete( WindowLayout *layout )
{

	LANisShuttingDown = false;

	// hide the layout; the panel drew through the fade, so its words go only now
	layout->hide( TRUE );
	LobbyFreeText();
	if (s_nameWhole)
	{
		TheDisplayStringManager->freeDisplayString( s_nameWhole );
		s_nameWhole = NULL;
	}
	LobbySpreadBoard( FALSE );		// the next screen's lists stand on the board again

	// our shutdown is complete
	TheShell->shutdownComplete( layout, (LANnextScreen != NULL) );

	if (LANnextScreen != NULL)
	{
		TheShell->push(LANnextScreen);
	}

	LANnextScreen = NULL;

}  // end if

//-------------------------------------------------------------------------------------------------
/** Lan Lobby menu shutdown method */
//-------------------------------------------------------------------------------------------------
void LanLobbyMenuShutdown( WindowLayout *layout, void *userData )
{
	/* A name that came from -lanname is this copy's, not this machine's: writing it back would put
		 the second copy's name in the preferences both copies read. */
	if (TheGlobalData->m_lanPlayerName.isEmpty())
	{
		LANPreferences prefs;
		// touch: the field's cut name is kept whole, so the next visit still knows all of it
		UnicodeString name = GadgetTextEntryGetText( textEntryPlayerName );
		if (TouchUI_enabled() && name.compare( LobbyCutName( s_lanWholeName, g_lanPlayerNameLength ) ) == 0)
			name = s_lanWholeName;
		prefs["UserName"] = UnicodeStringToQuotedPrintable(name);
		prefs.write();
	}

	DestroyGameInfoWindow();
	// hide menu
	//layout->hide( TRUE );

	// the shell can be torn down during the exit animation, when Back has already deleted TheLAN
	if (TheLAN)
		TheLAN->RequestLobbyLeave( true );

	// Reset the LAN singleton
	//TheLAN->reset();

	// our shutdown is complete
	//TheShell->shutdownComplete( layout );
	TheWritableGlobalData->m_useFpsLimit = useFpsLimit;

	LANisShuttingDown = true;

	// if we are shutting down for an immediate pop, skip the animations
	Bool popImmediate = *(Bool *)userData;

	LANSocketErrorDetected = FALSE;

	if( popImmediate )
	{

		shutdownComplete( layout );
		return;

	}  //end if

	TheShell->reverseAnimatewindow();
	TheTransitionHandler->reverse("LanLobbyFade");
	//if(	shellmapOn)
//		TheShell->showShellMap(TRUE);
}  // LanLobbyMenuShutdown


//-------------------------------------------------------------------------------------------------
/** Lan Lobby menu update method */
//-------------------------------------------------------------------------------------------------
void LanLobbyMenuUpdate( WindowLayout * layout, void *userData)
{
	if (TheGameLogic->isInShellGame() && TheGameLogic->getFrame() == 1)
	{
		SignalUIInteraction(SHELL_SCRIPT_HOOK_LAN_ENTERED_FROM_GAME);
	}

	if(justEntered)
	{
		if(initialGadgetDelay == 1)
		{
			TheTransitionHandler->setGroup("LanLobbyFade");
			initialGadgetDelay = 2;
			justEntered = FALSE;
		}
		else
			initialGadgetDelay--;
	}

	if(LANisShuttingDown && TheShell->isAnimFinished() && TheTransitionHandler->isFinished())
		shutdownComplete(layout);

	if (TheShell->isAnimFinished() && !LANbuttonPushed && TheLAN)
		TheLAN->update();
	if (!LANbuttonPushed)
		syncLanPicked();

	if (LANSocketErrorDetected == TRUE) {
		LANSocketErrorDetected = FALSE;
		DEBUG_LOG(("SOCKET ERROR!  BAILING!\n"));
		// The socket opened, but the system put it on another adapter than the LAN IP chosen (issue 146).
		const UnsignedInt redirectedIP = TheLAN->GetRedirectedIP();
		if (redirectedIP)
		{
			const UnsignedInt askedIP = TheLAN->GetLocalIP();
			UnicodeString asked, bound, text;
			asked.format(u"%d.%d.%d.%d", askedIP >> 24, (askedIP >> 16) & 0xff, (askedIP >> 8) & 0xff, askedIP & 0xff);
			bound.format(u"%d.%d.%d.%d", redirectedIP >> 24, (redirectedIP >> 16) & 0xff, (redirectedIP >> 8) & 0xff, redirectedIP & 0xff);
			text.format(TheGameText->fetch("GUI:SocketRedirected").str(), asked.str(), bound.str());
			MessageBoxOk(TheGameText->fetch("GUI:NetworkError"), text, NULL);
		}
		else
			MessageBoxOk(TheGameText->fetch("GUI:NetworkError"), TheGameText->fetch("GUI:SocketError"), NULL);

		// we have a socket problem, back out to the main menu.
		TheWindowManager->winSendSystemMsg(buttonBack->winGetParent(), GBM_SELECTED,
																			 (WindowMsgData)buttonBack, buttonBackID);
	}

	
}// LanLobbyMenuUpdate

//-------------------------------------------------------------------------------------------------
/** Lan Lobby menu input callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType LanLobbyMenuInput( GameWindow *window, UnsignedInt msg,
																			 WindowMsgData mData1, WindowMsgData mData2 )
{
	switch( msg ) 
	{

		// --------------------------------------------------------------------------------------------
		case GWM_CHAR:
		{
			UnsignedByte key = mData1;
			UnsignedByte state = mData2;
			if (LANbuttonPushed)
				break;

			switch( key )
			{

				// ----------------------------------------------------------------------------------------
				case KEY_ESC:
				{
					
					//
					// send a simulated selected event to the parent window of the
					// back/exit button
					//
					if( BitTest( state, KEY_STATE_UP ) )
					{
						TheWindowManager->winSendSystemMsg( window, GBM_SELECTED, 
																							(WindowMsgData)buttonBack, buttonBackID );

					}  // end if

					// don't let key fall through anywhere else
					return MSG_HANDLED;

				}  // end escape

			}  // end switch( key )

		}  // end char

	}  // end switch( msg )

	return MSG_IGNORED;
}// LanLobbyMenuInput

//-------------------------------------------------------------------------------------------------
/** Lan Lobby menu window system callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType LanLobbyMenuSystem( GameWindow *window, UnsignedInt msg, 
														 WindowMsgData mData1, WindowMsgData mData2 )
{
	UnicodeString txtInput;

	switch( msg )
	{
		
		
		case GWM_CREATE:
			{
				SignalUIInteraction(SHELL_SCRIPT_HOOK_LAN_OPENED);
				break;
			} // case GWM_DESTROY:

		case GWM_DESTROY:
			{
				SignalUIInteraction(SHELL_SCRIPT_HOOK_LAN_CLOSED);
				break;
			} // case GWM_DESTROY:

		case GWM_INPUT_FOCUS:
			{	
				// if we're givin the opportunity to take the keyboard focus we must say we want it
				if( mData1 == TRUE )
					*(Bool *)mData2 = TRUE;

				return MSG_HANDLED;
			}//case GWM_INPUT_FOCUS:
		case GLM_DOUBLE_CLICKED:
			{
				if (LANbuttonPushed)
					break;
				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();
				if( controlID == listboxGamesID ) 
				{
					int rowSelected = mData2;
				
					if (rowSelected >= 0)
					{
						LANGameInfo * theGame = TheLAN->LookupGameByListOffset(rowSelected);
						if (theGame)
						{
							TheLAN->RequestGameJoin(theGame);
						}
					}
				}
				break;
			}
		case GLM_SELECTED:
			{
				if (LANbuttonPushed)
					break;
				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();
				if( controlID == listboxGamesID ) 
				{
					int rowSelected = mData2;
					if( rowSelected < 0 )
					{
						HideGameInfoWindow(TRUE);
						break;
					}
					LANGameInfo * theGame = TheLAN->LookupGameByListOffset(rowSelected);
					if (theGame)
						RefreshGameInfoWindow(theGame, theGame->getName());
					else
						HideGameInfoWindow(TRUE);

				}
				break;
			}
		case GBM_SELECTED:
			{
				if (LANbuttonPushed)
					break;
				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();

				if ( controlID == buttonBackID )
				{
					//shellmapOn = TRUE;
					LANbuttonPushed = true;
					DEBUG_LOG(("Back was hit - popping to main menu\n"));
					TheShell->pop();
					delete TheLAN;
					TheLAN = NULL;
					//TheTransitionHandler->reverse("LanLobbyFade");

				} //if ( controlID == buttonBack )
				else if ( controlID == buttonHostID )
				{
					// which of the three modes the room is for; the answer creates it (hostRoom)
					AskGameMode( hostRoom, FALSE );

				}//else if ( controlID == buttonHostID )
				else if ( buttonMissions && controlID == buttonMissions->winGetWindowId() )
				{
					OpenLanMissionPicker( hostCoopRoom );
				}
				else if ( controlID == buttonClearID )
				{
					GadgetTextEntrySetText(textEntryPlayerName, UnicodeString::TheEmptyString);
					TheWindowManager->winSendSystemMsg( window, 
																						GEM_UPDATE_TEXT,
																						(WindowMsgData)textEntryPlayerName, 
																						0 );

				}
				else if ( controlID == buttonJoinID )
				{

					//TheShell->push( AsciiString("Menus/LanGameOptionsMenu.wnd") );

					int rowSelected = -1;
					GadgetListBoxGetSelected( listboxGames, &rowSelected );

					if (rowSelected >= 0)
					{
						LANGameInfo * theGame = TheLAN->LookupGameByListOffset(rowSelected);
						if (theGame)
						{
							TheLAN->RequestGameJoin(theGame);
						}
					}
					else
					{
						GadgetListBoxAddEntryText(listboxChatWindow, TheGameText->fetch("LAN:ErrorNoGameSelected") , chatSystemColor, -1, 0);
					}

				} //else if ( controlID == buttonJoinID )
				else if ( controlID == buttonEmoteID )
				{
					// read the user's input
					txtInput.set(GadgetTextEntryGetText( textEntryChat ));
					// Clear the text entry line
					GadgetTextEntrySetText(textEntryChat, UnicodeString::TheEmptyString);
					// Clean up the text (remove leading/trailing chars, etc)
					txtInput.trim();
					// Echo the user's input to the chat window
					if (!txtInput.isEmpty()) {
//						TheLAN->RequestChat(txtInput, LANAPIInterface::LANCHAT_EMOTE);
						TheLAN->RequestChat(txtInput, LANAPIInterface::LANCHAT_NORMAL);
					}
				} //if ( controlID == buttonEmote )
				else if (controlID == buttonDirectConnectID)
				{
					TheLAN->RequestLobbyLeave( false );
					TheShell->push(AsciiString("Menus/NetworkDirectConnect.wnd"));
				}
				
				break;
			}// case GBM_SELECTED:
	
		case GEM_UPDATE_TEXT:
			{
				if (LANbuttonPushed)
					break;
				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();

				if ( controlID == textEntryPlayerNameID )
				{
					// grab the user's name
					txtInput.set(GadgetTextEntryGetText( textEntryPlayerName ));

					// Clean up the text (remove leading/trailing chars, etc)
					const WideChar *c = txtInput.str();
					while (c && (WideCharIsSpace(*c)))
						c++;

					if (c)
						txtInput = UnicodeString(c);
					else
						txtInput = UnicodeString::TheEmptyString;

					while (txtInput.getLength() > g_lanPlayerNameLength)
						txtInput.removeLastChar();
					
					if (!txtInput.isEmpty() && txtInput.getCharAt(txtInput.getLength()-1) == u',')
						txtInput.removeLastChar(); // we use , for strtok's so we can't allow them in names.  :(

					if (!txtInput.isEmpty() && txtInput.getCharAt(txtInput.getLength()-1) == u':')
						txtInput.removeLastChar(); // we use : for strtok's so we can't allow them in names.  :(

					if (!txtInput.isEmpty() && txtInput.getCharAt(txtInput.getLength()-1) == u';')
						txtInput.removeLastChar(); // we use ; for strtok's so we can't allow them in names.  :(

					// send it over the network
					if (!txtInput.isEmpty())
						TheLAN->RequestSetName(txtInput);
					else
						{
							TheLAN->RequestSetName(defaultName);
						}

					// Put the whitespace-free version in the box
					GadgetTextEntrySetText( textEntryPlayerName, txtInput );

				}// if ( controlID == textEntryPlayerNameID )
				break;
			}//case GEM_UPDATE_TEXT:
		case GEM_EDIT_DONE:
			{
				if (LANbuttonPushed)
					break;
				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();

				// Take the user's input and echo it into the chat window as well as
				// send it to the other clients on the lan
				if ( controlID == textEntryChatID )
				{
					
					// read the user's input
					txtInput.set(GadgetTextEntryGetText( textEntryChat ));
					// Clear the text entry line
					GadgetTextEntrySetText(textEntryChat, UnicodeString::TheEmptyString);
					// Clean up the text (remove leading/trailing chars, etc)
					while (!txtInput.isEmpty() && WideCharIsSpace(txtInput.getCharAt(0)))
						txtInput = UnicodeString(txtInput.str()+1);

					// Echo the user's input to the chat window
					if (!txtInput.isEmpty())
						TheLAN->RequestChat(txtInput, LANAPIInterface::LANCHAT_NORMAL);
					else if (s_joinLit && buttonJoin)
						// Enter on an empty line joins the picked game, as the foot's hint says
						TheWindowManager->winSendSystemMsg( window, GBM_SELECTED, (WindowMsgData)buttonJoin, buttonJoinID );

				}// if ( controlID == textEntryChatID )
				/*
				else if ( controlID == textEntryPlayerNameID )
				{
					// grab the user's name
					txtInput.set(GadgetTextEntryGetText( textEntryPlayerName ));

					// Clean up the text (remove leading/trailing chars, etc)
					txtInput.trim();

					// send it over the network
					if (!txtInput.isEmpty())
						TheLAN->RequestSetName(txtInput);

					// Put the whitespace-free version in the box
					GadgetTextEntrySetText( textEntryPlayerName, txtInput );

				}// if ( controlID == textEntryPlayerNameID )
				*/
				break;
			}
		default:
			return MSG_IGNORED;

	}//Switch

	return MSG_HANDLED;
}// LanLobbyMenuSystem

/* -control's lan verbs (LanGameOptionsMenu.cpp, LanControl_command), the lobby's half: the screen's own
	 controls pressed the way a click presses them, so the lobby keeps every rule it has. */
Bool LanLobby_isUp( void )
{
	WindowLayout *top = TheShell ? TheShell->top() : NULL;
	if (top == NULL || TheLAN == NULL || LANbuttonPushed || LANisShuttingDown || parentLanLobby == NULL)
		return FALSE;
	AsciiString name = top->getFilename();
	name.toLower();
	return strstr( name.str(), "lanlobbymenu.wnd" ) != NULL && TheLAN->GetMyGame() == NULL;
}

/// Create Game answered Classic: the mode question's answer goes straight to the call it makes
void LanLobby_host( void )
{
	hostRoom( HOST_MODE_CLASSIC );
}

/// the name box typed into and left, which sends the cleaned name out (GEM_UPDATE_TEXT above)
void LanLobby_setName( const UnicodeString &name )
{
	GadgetTextEntrySetText( textEntryPlayerName, name );
	TheWindowManager->winSendSystemMsg( textEntryPlayerName->winGetOwner(), GEM_UPDATE_TEXT,
																			(WindowMsgData)textEntryPlayerName, 0 );
}

/// Back: to the main menu
void LanLobby_back( void )
{
	TheWindowManager->winSendSystemMsg( buttonBack->winGetOwner(), GBM_SELECTED, (WindowMsgData)buttonBack, buttonBackID );
}

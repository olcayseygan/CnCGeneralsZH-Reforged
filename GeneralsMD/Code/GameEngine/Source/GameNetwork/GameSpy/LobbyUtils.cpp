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
// FILE: LobbyUtils.cpp
// Author: Matthew D. Campbell, Sept 2002
// Description: GameSpy lobby utils
///////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include <algorithm>

#include "Common/CommandLine.h"
#include "Common/GameEngine.h"
#include "Common/GameState.h"
#include "Common/MultiplayerSettings.h"
#include "Lib/WideCharFns.h"
#include "Common/PlayerTemplate.h"
#include "Common/version.h"
#include "GameClient/AnimateWindowManager.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/TouchBox.h"
#include "GameClient/UIStyle.h"
#include "GameClient/WindowLayout.h"
#include "GameClient/Gadget.h"
#include "GameClient/Image.h"
#include "GameClient/Shell.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GadgetComboBox.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GameText.h"
#include "GameClient/MapUtil.h"
#include "GameClient/MessageBox.h"
#include "GameClient/Mouse.h"
#include "GameNetwork/GameSpyOverlay.h"
#include "GameNetwork/GameInfo.h"

#include "GameClient/LanguageFilter.h"
#include "GameNetwork/GameSpy/BuddyDefs.h"
#include "GameNetwork/GameSpy/LobbyUtils.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/GameSpy/PeerThread.h"
#include "GameNetwork/GameSpy/PersistentStorageDefs.h"
#include "GameNetwork/GameSpy/GSConfig.h"
#include "GameNetwork/Online/OnlineQueues.h"
#include "GameNetwork/GUIUtil.h"
#include "GameNetwork/LANAPI.h"
#include "GameNetwork/LANAPICallbacks.h"	// TheLAN, for a LAN seat's platform

#include "Common/STLTypedefs.h"

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif

// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////
static const Real CELL_PAD = 10.0f;

/// A modded online room's mods as its host's game names them ("Rise of the Reds 1.86, ShockWave 1.201"), empty for a stock room
static UnicodeString modNamesText( const AsciiString &set, const AsciiString &names )
{
	if (set.isEmpty())
		return UnicodeString::TheEmptyString;
	WideChar wide[512];
	WideCharFromUtf8( (names.isNotEmpty() ? names : set).str(), wide, ARRAY_SIZE( wide ) );
	return UnicodeString( wide );
}

UnicodeString LobbyRoomMods( const GameSpyStagingRoom *room )
{
	return modNamesText( room->getModSet(), room->getModNames() );
}

UnicodeString LobbyModsRefusal( const AsciiString &set, const AsciiString &names )
{
	if (set == CommandLine_modSet())
		return UnicodeString::TheEmptyString;
	UnicodeString words;
	if (set.isEmpty())
		words = TheGameText->fetch( "GUI:LobbyRoomNoMods" );
	else
		words.format( TheGameText->fetch( "GUI:LobbyRoomNeedsMods" ), modNamesText( set, names ).str() );
	return words;
}

UnicodeString LobbyRoomModsRefusal( const GameSpyStagingRoom *room )
{
	return room == NULL ? UnicodeString::TheEmptyString : LobbyModsRefusal( room->getModSet(), room->getModNames() );
}

/// A listed room's map as the list names it: the mode for a Direct Strike lane map, which nobody picked
/// and nobody has before he builds it from its name at load, the cache's name for a map this machine
/// has, else the file's.
static UnicodeString roomMapName( const AsciiString &map )
{
	UnicodeString mapName;
	const MapMetaData *md = TheMapCache->findMap(map);
	// the list's path is GameSpy's portable one, '/' for '\' (GameSpyInfo::setGameOptions): its leaf names the map
	const char *leaf = strrchr(map.str(), '/');
	if (IsDirectStrikeMap(leaf ? AsciiString(leaf + 1) : map))
		mapName = ModeNameWithVersion("GUI:DirectStrikeLower", "GUI:DirectStrikeVersion");
	else if (IsApocalypseMap(map))
		mapName = ModeNameWithVersion("GUI:ApocalypseLower", "GUI:ApocalypseVersion");
	else if (IsAodMap(map))
		mapName = ModeNameWithVersion("GUI:RandomMapAod", "GUI:AodVersion");
	else if (IsKothMap(map))
		mapName = ModeNameWithVersion("GUI:RandomMapKoth", "GUI:KothVersion");
	else if (md)
		mapName = md->m_displayName;
	else
	{
		const char *start = map.reverseFind('\\');
		const AsciiString file( start ? start + 1 : map.str() );
		if (file.startsWithNoCase( "rmg_" ))
			mapName = TheGameText->fetch( "GUI:Random" );		// generated, and this machine has not built it
		else
			mapName.translate( file );
	}
	return mapName;
}

//-------------------------------------------------------------------------------------------------
// The lists drawn in the online pages' look
//-------------------------------------------------------------------------------------------------
static const Real LIGHT_SIZE = 16.0f;		///< a ping light or a lock in a row, at 1080

static Int s_joiningGame = 0;

/* The lists' words: one DisplayString a slot, kept between frames, so a word that does not change is not
	 rendered again.  0 to 15 are the screens', 16 to 63 the picked game's, 64 to 255 the rows', 8 a row, and
	 LOBBY_TEXT_BOX on a box's over the screen, which draws in the same frame. */
enum { LOBBY_TEXTS = LOBBY_TEXT_BOX + 32, LOBBY_TEXT_PICKED = 16, LOBBY_TEXT_ROWS = 64, LOBBY_ROW_TEXTS = 8 };
static DisplayString *s_lobbyText[ LOBBY_TEXTS ];
static UnicodeString s_lobbySource[ LOBBY_TEXTS ];	///< drawFitted's words before the cut
static Int s_lobbyWidest[ LOBBY_TEXTS ];

static DisplayString *lobbyWords( Int slot, const UnicodeString &text, GameFont *font )
{
	slot = ( slot % LOBBY_TEXTS + LOBBY_TEXTS ) % LOBBY_TEXTS;
	DisplayString *&s = s_lobbyText[ slot ];
	if (s == NULL)
		s = TheDisplayStringManager->newDisplayString();
	if (s->getFont() != font)
		s->setFont( font );
	if (s->getText().compare( text ) != 0)
	{
		s->setText( text );
		s_lobbySource[ slot ].clear();
	}
	return s;
}

void LobbyDrawWords( Int slot, const UnicodeString &text, Int px1080, Bool bold, Int x, Int middle, Color color, Bool right )
{
	if (text.isEmpty())
		return;
	DisplayString *s = lobbyWords( slot, text, UIStyle::menuFont( px1080, bold ) );
	Int w, h;
	s->getSize( &w, &h );
	s->draw( right ? x - w : x, middle - h / 2, color, UIStyle::withAlpha( GameMakeColor( 0, 0, 0, 255 ), 160 ) );
}

/// words cut to a width with an ellipsis (a name never shortens otherwise), at a board point
static void drawFitted( Int slot, const UnicodeString &text, GameFont *font, Int x, Int middle, Int widest, Color color )
{
	if (text.isEmpty())
		return;
	slot =( slot % LOBBY_TEXTS + LOBBY_TEXTS ) % LOBBY_TEXTS;
	DisplayString *s = s_lobbyText[ slot ];
	// measuring the cut is the dear part: done again only when the words, the width or the face change
	if (s == NULL || s->getFont() != font || s_lobbyWidest[ slot ] != widest || s_lobbySource[ slot ].compare( text ) != 0)
	{
		s = lobbyWords( slot, UIStyle::fitName( text, font, max( widest, 1 ) ), font );
		s_lobbySource[ slot ] = text;
		s_lobbyWidest[ slot ] = widest;
	}
	Int w, h;
	s->getSize( &w, &h );
	s->draw( x, middle - h / 2, color, UIStyle::withAlpha( GameMakeColor( 0, 0, 0, 255 ), 160 ) );
}

static void drawFitted( Int slot, const UnicodeString &text, Int px1080, Bool bold, Int x, Int middle, Int widest, Color color )
{
	if (text.isEmpty())
		return;
	drawFitted( slot, text, UIStyle::menuFont( px1080, bold ), x, middle, widest, color );
}

void LobbyFreeText( void )
{
	for (Int i = 0; i < LOBBY_TEXTS; ++i)
	{
		if (s_lobbyText[ i ])
			TheDisplayStringManager->freeDisplayString( s_lobbyText[ i ] );
		s_lobbyText[ i ] = NULL;
		s_lobbySource[ i ].clear();
	}
}

void LobbySetJoiningGame( Int gameID )
{
	s_joiningGame = gameID;
}

Int LobbyJoiningGame( void )
{
	return s_joiningGame;
}

Bool LobbyGameFull( const GameSpyStagingRoom *game )
{
	const Int seats = game->getReportedMaxPlayers();
	return seats > 0 && game->getReportedNumPlayers() + game->getReportedNumObservers() >= seats;
}

UnicodeString LobbyServerLabel( void )
{
	// the name the server gives itself in its welcome, which the site may write in UTF-8
	AsciiString name, city;
	Int pingMs;
	if (OnlineGetServerInfo( name, city, pingMs ) && name.isNotEmpty())
	{
		WideChar text[ 64 ];
		WideCharFromUtf8( name.str(), text, sizeof( text ) / sizeof( text[ 0 ] ) );
		return UnicodeString( text );
	}

	// else a host name by its first label in capitals, an address whole
	const AsciiString host = TheGlobalData->m_onlineHost;
	Bool named = FALSE;
	for (const char *c = host.str(); *c; ++c)
		named = named || isalpha( (unsigned char)*c );
	AsciiString label = host;
	if (named && strchr( host.str(), '.' ))
	{
		AsciiString rest = host, first;
		rest.nextToken( &first, "." );
		label.clear();
		for (const char *c = first.str(); *c; ++c)
			label.concat( (char)toupper( (unsigned char)*c ) );
	}
	UnicodeString wide;
	wide.translate( label );
	return wide;
}

/// the picked row: an EDGE wash and a lit 1 px EDGE_LIT edge round it
static void drawSelection( GameWindow *list, Int left, Int top, Int right, Int bottom )
{
	(void)list;
	TheDisplay->drawFillRect( left, top, right - left, bottom - top, UIStyle::withAlpha( UIStyle::EDGE, 70 ) );
	IRegion2D edge;
	edge.lo.x = left;
	edge.lo.y = top;
	edge.hi.x = right - 1;
	edge.hi.y = bottom - 1;
	UIStyle::litEdge( edge, UIStyle::EDGE_LIT );
}

void LobbyDrawRows( GameWindow *list, LobbyRowDraw draw, Int litRow )
{
	ListboxData *data = list ? (ListboxData *)list->winGetUserData() : NULL;
	/* touch: the thin bar is a mark of where the rows stand, so a list with nothing to scroll (no games, one
		 player) draws none; drawn before the slider, its child, so it goes the same frame */
	if (TouchUI_enabled() && data && data->slider)
	{
		const Bool idle = data->totalHeight <= data->displayHeight - TOTAL_OUTLINE_HEIGHT;
		if ((data->slider->winIsHidden() != FALSE) != idle)
			data->slider->winHide( idle );
	}
	if (!data || !data->listData || !draw)
		return;
	Int x, y, width, height;
	list->winGetScreenPosition( &x, &y );
	list->winGetSize( &width, &height );
	if (data->slider && !data->slider->winIsHidden())
	{
		Int sliderWidth, sliderHeight;
		data->slider->winGetSize( &sliderWidth, &sliderHeight );
		width -= sliderWidth + 3;
	}
	IRegion2D clip;
	clip.lo.x = x + 1;
	clip.lo.y = y + 1;
	clip.hi.x = x + width - 1;
	clip.hi.y = y + height - 1;

	/* rows where W3DListBox puts them: four pixels in, scrolled by displayPos, a pixel between two.  Only
		 whole rows are drawn: the words, bars and fills a row draws ignore the display's clip, so a row half
		 out of the box stood its words over the column heads above it (the slider scrolls by the pixel).  The
		 slider's furthest stop leaves the last row a pixel over the box's foot, which still counts as whole. */
	Int top = y + 4 - data->displayPos;
	for (Int row = 0; row < data->endPos && top < clip.hi.y; ++row)
	{
		IRegion2D rect;
		rect.lo.x = x;
		rect.lo.y = top;
		rect.hi.x = x + width;
		rect.hi.y = top + data->listData[row].height + 1;
		top = rect.hi.y;
		if (rect.lo.y < clip.lo.y)
			continue;
		if (rect.hi.y > y + height + 1)
			break;

		Bool selected = FALSE;
		if (data->multiSelect)
		{
			for (Int i = 0; data->selections && i < data->listLength && data->selections[i] >= 0 && !selected; ++i)
				selected = data->selections[i] == row;
		}
		else
			selected = data->selectPos == row;

		TheDisplay->setClipRegion( &clip );
		// the list's states: the local player's own row gold, the picked one lit, the one under the pointer lifted
		const MouseIO *mouse = TheMouse ? TheMouse->getMouseStatus() : NULL;
		const Bool hovered = mouse && mouse->pos.x >= clip.lo.x && mouse->pos.x < clip.hi.x
			&& mouse->pos.y >= max( rect.lo.y, clip.lo.y ) && mouse->pos.y < min( rect.hi.y, clip.hi.y );
		if (row == litRow)
			UIStyle::menuRow( rect, UIStyle::ROW_LOCAL );
		else if (selected)
			drawSelection( list, rect.lo.x + 1, rect.lo.y, rect.hi.x, rect.hi.y );
		if (hovered && row != litRow)
			UIStyle::menuRow( rect, UIStyle::ROW_HOVER );
		draw( list, row, rect, clip );
	}
	TheDisplay->enableClipping( FALSE );
}

void LobbyColumnSpan( GameWindow *list, Int x, Int column, Int &left, Int &width )
{
	ListboxData *data = list ? (ListboxData *)list->winGetUserData() : NULL;
	left = x;
	width = 0;
	if (!data || !data->columnWidth || column < 0 || column >= data->columns)
		return;
	for (Int each = 0; each < column; ++each)
		left += data->columnWidth[each];
	width = data->columnWidth[column];
}

/// the text of a cell and its colour, NULL for an image or an empty cell
static DisplayString *cellText( GameWindow *list, Int row, Int column, Color *color )
{
	ListboxData *data = list ? (ListboxData *)list->winGetUserData() : NULL;
	if (!data || row < 0 || row >= data->endPos || column < 0 || column >= data->columns || !data->listData[row].cell)
		return NULL;
	const ListEntryCell &cell = data->listData[row].cell[column];
	if (cell.cellType != LISTBOX_TEXT || cell.data == NULL)
		return NULL;
	if (color)
		*color = cell.color;
	return (DisplayString *)cell.data;
}

void LobbyDrawCell( GameWindow *list, Int row, Int column, const IRegion2D &rect, const IRegion2D &clip, LobbyAlign align )
{
	ListboxData *data = list ? (ListboxData *)list->winGetUserData() : NULL;
	if (!data || row < 0 || row >= data->endPos || column < 0 || column >= data->columns || !data->listData[row].cell)
		return;
	const ListEntryCell &cell = data->listData[row].cell[column];
	Int left, width;
	LobbyColumnSpan( list, rect.lo.x, column, left, width );
	if (width <= 0 || cell.data == NULL)
		return;

	// the column, inside the list
	IRegion2D box;
	box.lo.x = max( left, clip.lo.x );
	box.hi.x = min( left + width, clip.hi.x );
	box.lo.y = max( rect.lo.y, clip.lo.y );
	box.hi.y = min( rect.hi.y, clip.hi.y );
	if (box.hi.x <= box.lo.x || box.hi.y <= box.lo.y)
		return;

	// text keeps a pad from its column's edge; a light or a lock sits on the edge
	const Bool text = cell.cellType == LISTBOX_TEXT;
	const Int pad = text ? UIStyle::tallPx( CELL_PAD ) : 0;
	const Int rowHeight = rect.hi.y - rect.lo.y;
	Int w, h;
	if (text)
	{
		DisplayString *words = (DisplayString *)cell.data;
		if (words->getFont() != list->winGetFont())
			words->setFont( list->winGetFont() );
		words->getSize( &w, &h );
	}
	else
	{
		const Image *image = (const Image *)cell.data;
		h = min( UIStyle::tallPx( LIGHT_SIZE ), rowHeight );
		w = image->getImageHeight() > 0 ? h * image->getImageWidth() / image->getImageHeight() : h;
	}
	Int at = left + pad;
	if (align == LOBBY_ALIGN_CENTER)
		at = left + ( width - w ) / 2;
	else if (align == LOBBY_ALIGN_RIGHT)
		at = left + width - pad - w;
	const Int top = rect.lo.y + ( rowHeight - h ) / 2;

	if (text)
	{
		DisplayString *words = (DisplayString *)cell.data;
		words->setClipRegion( &box );
		words->draw( at, top, cell.color, UIStyle::SHADOW );
	}
	else
	{
		TheDisplay->setClipRegion( &box );
		TheWindowManager->winDrawImage( (const Image *)cell.data, at, top, at + w, top + h );
		IRegion2D inside = clip;
		TheDisplay->setClipRegion( &inside );
	}
}

void LobbySetColumns( GameWindow *list, Int columns, const Int *percent )
{
	ListboxData *data = list ? (ListboxData *)list->winGetUserData() : NULL;
	if (!data || columns < 2 || !percent)
		return;
	if (columns != data->columns)
	{
		// a row's cells are as many as the columns it was made under
		GadgetListBoxReset( list );
		delete[] data->columnWidth;
		delete[] data->columnWidthPercentage;
		data->columns = columns;
		data->columnWidth = NEW Int[ columns ];
		data->columnWidthPercentage = NEW Int[ columns ];
	}
	for (Int each = 0; each < columns; ++each)
		data->columnWidthPercentage[ each ] = percent[ each ];
	// the listbox works its widths out from the percentages whenever it is sized
	Int width, height;
	list->winGetSize( &width, &height );
	list->winSetSize( width, height );
}

//-------------------------------------------------------------------------------------------------
// The game lists in the menu language (MENU-REDESIGN.md package 10): every number at 1080 on the board
//-------------------------------------------------------------------------------------------------
namespace
{
	/// README-game-lists.md "Columns": GAME, MODE, MAP, PLAYERS, STATE
	const Int GAME_COLUMN_EDGES[ LOBBY_COL_COUNT ][ 2 ] =
	{
		{ 94, 440 }, { 452, 620 }, { 632, 850 }, { 862, 1012 }, { 1160, 1286 }
	};
	Int bx( Int x1080 ) { return LobbyBoardX( (Real)x1080 ); }
	Int by( Int y1080 ) { return LobbyBoardY( (Real)y1080 ); }
	/// words centred on a screen point
	void drawCentredWords( Int slot, const UnicodeString &text, Int px1080, Bool bold, Int x, Int middle, Color color )
	{
		if (text.isEmpty())
			return;
		DisplayString *s = lobbyWords( slot, text, UIStyle::menuFont( px1080, bold ) );
		Int w, h;
		s->getSize( &w, &h );
		s->draw( x - w / 2, middle - h / 2, color, GameMakeColor( 0, 0, 0, 160 ) );
	}
	const char *const HEAD_KEYS[ LOBBY_COL_COUNT ] = { "GUI:OnlineLobbyColGame", "GUI:OnlineHeadMode", "GUI:OnlineMapLabel",
		"GUI:OnlineLobbyColPlayers", "GUI:DisconnectState" };
}

void LobbyGameColumnSpan( LobbyGameColumn column, Int &left, Int &right )
{
	left = GAME_COLUMN_EDGES[ column ][ 0 ];
	right = GAME_COLUMN_EDGES[ column ][ 1 ];
}

LobbyGameState LobbyGameStateOf( Bool joining, Bool playing, Bool otherBuild, Bool full )
{
	if (joining)
		return LOBBY_STATE_JOINING;
	if (playing)
		return LOBBY_STATE_PLAYING;
	if (otherBuild)
		return LOBBY_STATE_OTHER_BUILD;
	return full ? LOBBY_STATE_FULL : LOBBY_STATE_OPEN;
}

const char *LobbyStateKey( LobbyGameState state )
{
	switch (state)
	{
		case LOBBY_STATE_FULL:				return "GUI:OnlineLobbyFull";
		case LOBBY_STATE_PLAYING:			return "GUI:OnlineLobbyPlaying";
		case LOBBY_STATE_JOINING:			return "GUI:OnlineLobbyJoining";
		case LOBBY_STATE_OTHER_BUILD:	return "GUI:LobbyOtherBuild";
		default:											return "GUI:Open";
	}
}

Int LobbyMapMode( const AsciiString &map )
{
	// the online list's path is GameSpy's portable one, '/' for '\': its leaf names a Direct Strike island
	const char *leaf = strrchr( map.str(), '/' );
	if (IsDirectStrikeMap( leaf ? AsciiString( leaf + 1 ) : map ))
		return HOST_MODE_DIRECT_STRIKE;
	if (IsApocalypseMap( map ))
		return HOST_MODE_APOCALYPSE;
	if (IsAodMap( map ))
		return HOST_MODE_AOD;
	if (IsKothMap( map ))
		return HOST_MODE_KOTH;
	return HOST_MODE_CLASSIC;
}

UnicodeString LobbyModeName( Int mode )
{
	if (mode == HOST_MODE_DIRECT_STRIKE)
		return ModeNameWithVersion( "GUI:DirectStrikeLower", "GUI:DirectStrikeVersion" );
	if (mode == HOST_MODE_APOCALYPSE)
		return ModeNameWithVersion( "GUI:ApocalypseLower", "GUI:ApocalypseVersion" );
	if (mode == HOST_MODE_AOD)
		return ModeNameWithVersion( "GUI:RandomMapAod", "GUI:AodVersion" );
	if (mode == HOST_MODE_KOTH)
		return ModeNameWithVersion( "GUI:RandomMapKoth", "GUI:KothVersion" );
	if (mode == HOST_MODE_DEATHMATCH)
		return ModeNameWithVersion( "GUI:DeathmatchLower", "GUI:DeathmatchVersion" );
	if (mode == HOST_MODE_COOP)
		return TheGameText->fetch( "GUI:LobbyModeCoop" );
	if (mode == HOST_MODE_ONE_FLAG)
		return TheGameText->fetch( "GUI:Captain" );
	if (mode == HOST_MODE_NOMAD)
		return TheGameText->fetch( "GUI:SmallMap" );
	return TheGameText->fetch( "GUI:LobbyModeClassic" );
}

UnicodeString LobbyKindName( const AsciiString &kind )
{
	static const struct { const char *kind, *key; } NAMES[] = { { "quick", "GUI:OnlineQuickMatchLabel" }, { "ai", "GUI:OnlineHubVsAITitle" },
		{ "teamai", "GUI:OnlineHubVsAITitle" }, { "coop", "GUI:LobbyModeCoop" }, { "classic", "GUI:LobbyModeClassic" },
		{ "directstrike", "GUI:DirectStrikeLower" }, { "apocalypse", "GUI:ApocalypseLower" }, { "aod", "GUI:RandomMapAod" },
		{ "koth", "GUI:RandomMapKoth" }, { "deathmatch", "GUI:DeathmatchLower" }, { "oneflag", "GUI:Captain" }, { "nomad", "GUI:SmallMap" } };
	for (size_t i = 0; i < ARRAY_SIZE( NAMES ); ++i)
		if (kind == NAMES[ i ].kind)
			return TheGameText->fetch( NAMES[ i ].key );
	return UnicodeString::TheEmptyString;
}

UnicodeString LobbyMapName( const AsciiString &map )
{
	const Int mode = LobbyMapMode( map );
	if (mode == HOST_MODE_DIRECT_STRIKE)
		return TheGameText->fetch( "GUI:LobbyGeneratedIsland" );
	if (mode == HOST_MODE_APOCALYPSE)
		return TheGameText->fetch( "GUI:LobbyGeneratedBasin" );
	if (mode == HOST_MODE_AOD)
		return TheGameText->fetch( "GUI:LobbyGeneratedLanes" );
	return roomMapName( map );
}

void LobbyDrawGameRow( Int row, const LobbyGameRow &game, const IRegion2D &rect )
{
	const Int slot = LOBBY_TEXT_ROWS + ( row % ( ( LOBBY_TEXT_BOX - LOBBY_TEXT_ROWS ) / LOBBY_ROW_TEXTS ) ) * LOBBY_ROW_TEXTS;
	const Int mid = ( rect.lo.y + rect.hi.y ) / 2;
	const Bool dim = game.state == LOBBY_STATE_PLAYING || game.state == LOBBY_STATE_OTHER_BUILD;
	const Color ink = dim ? UIStyle::MUTED : UIStyle::INK;
	Int left, right;

	LobbyGameColumnSpan( LOBBY_COL_GAME, left, right );
	drawFitted( slot, game.name, UIStyle::MENU_TEXT_BODY, FALSE, bx( left ), mid, bx( right ) - bx( left ), ink );
	LobbyGameColumnSpan( LOBBY_COL_MODE, left, right );
	drawFitted( slot + 1, LobbyModeName( game.mode ), UIStyle::MENU_TEXT_HINT, FALSE, bx( left ), mid, bx( right ) - bx( left ),
		game.mode != HOST_MODE_CLASSIC && !dim ? UIStyle::INK : UIStyle::MUTED );
	LobbyGameColumnSpan( LOBBY_COL_MAP, left, right );
	drawFitted( slot + 2, game.map, UIStyle::MENU_TEXT_HINT, FALSE, bx( left ), mid, bx( right ) - bx( left ), UIStyle::MUTED );

	// the seats: the taken figure, the row's key figure, then "/ m" and a quiet bar
	UnicodeString figure;
	figure.format( u"%d", game.seated );
	LobbyDrawWords( slot + 3, figure, UIStyle::MENU_TEXT_ROW_FIGURE, FALSE, bx( 896 ), mid, ink, TRUE );
	figure.format( u"/ %d", game.seats );
	LobbyDrawWords( slot + 4, figure, UIStyle::MENU_TEXT_HINT, FALSE, bx( 900 ), mid + UIStyle::px( 2.0f ), UIStyle::MUTED );
	UIStyle::track( bx( 942 ), mid, bx( 1008 ) - bx( 942 ), max( 1, UIStyle::px( 2.0f ) ),
		game.seats > 0 ? (Real)game.seated / game.seats : 0.0f, game.state == LOBBY_STATE_OPEN ? UIStyle::ACTIVE : UIStyle::MUTED );

	const Bool open = game.state == LOBBY_STATE_OPEN;
	LobbyGameColumnSpan( LOBBY_COL_STATE, left, right );
	drawFitted( slot + 5, TheGameText->fetch( LobbyStateKey( game.state ) ), UIStyle::MENU_TEXT_HINT, open, bx( left ), mid, bx( right ) - bx( left ),
		open ? UIStyle::ACTIVE : UIStyle::MUTED );
}

void LobbyDrawSection( const UnicodeString &words, const UnicodeString &count, Int left, Int top, Int right, Int slot )
{
	GameFont *font = UIStyle::menuFont( UIStyle::MENU_TEXT_LABEL + 2, TRUE );
	const Int middle = by( top + 13 );
	UIStyle::drawTracked( UIStyle::capitals( words ), font, bx( left ), middle - font->height / 2, UIStyle::ACTIVE,
		UIStyle::MENU_LABEL_TRACKING );
	LobbyDrawWords( slot, count, UIStyle::MENU_TEXT_BODY, FALSE, bx( right ), middle, UIStyle::MUTED, TRUE );
}

void LobbyDrawGameHead( Int top1080, const UnicodeString &count )
{
	LobbyDrawSection( TheGameText->fetch( "GUI:Games" ), count, UIStyle::ONLINE_LEFT, top1080, 1310, 0 );
	const Int middle = by( top1080 + 46 );
	GameFont *font = UIStyle::menuFont( UIStyle::MENU_TEXT_LABEL, TRUE );
	enum { FIRST_SLOT = 1 };		// after the section's count
	for (Int column = 0; column < LOBBY_COL_COUNT; ++column)
	{
		Int left, right;
		LobbyGameColumnSpan( (LobbyGameColumn)column, left, right );
		DisplayString *words = lobbyWords( FIRST_SLOT + column, UIStyle::capitals( TheGameText->fetch( HEAD_KEYS[ column ] ) ), font );
		UIStyle::columnHeadAt( words, bx( left ), middle, UIStyle::MUTED );
	}
	UIStyle::litLine( bx( UIStyle::ONLINE_LEFT ), by( top1080 + 61 ), bx( 1286 ) - bx( UIStyle::ONLINE_LEFT ), 1, UIStyle::FRAME );
}

void LobbyDrawGameFoot( GameWindow *list, const UnicodeString &empty )
{
	if (list == NULL)
		return;
	Int x, y, width, height;
	list->winGetScreenPosition( &x, &y );
	list->winGetSize( &width, &height );
	if (GadgetListBoxGetNumEntries( list ) == 0 && !empty.isEmpty())
		drawCentredWords( 8, empty, UIStyle::MENU_TEXT_BODY, FALSE, x + width / 2, y + UIStyle::px( 40.0f ), UIStyle::MUTED );
}

/// the map's preview fitted in its box keeping its shape, edged; a mode game's mode in words on dark glass
static void drawPicture( const LobbyPicked &game, const IRegion2D &box )
{
	TheDisplay->drawFillRect( box.lo.x, box.lo.y, box.hi.x - box.lo.x, box.hi.y - box.lo.y, GameMakeColor( 0, 0, 0, 150 ) );
	const Int w = box.hi.x - box.lo.x, h = box.hi.y - box.lo.y;
	if (game.preview && game.preview->getImageWidth() > 0 && game.preview->getImageHeight() > 0)
	{
		const Real iw = (Real)game.preview->getImageWidth(), ih = (Real)game.preview->getImageHeight();
		const Real fit = min( w / iw, h / ih );
		const Int dw = REAL_TO_INT( iw * fit ), dh = REAL_TO_INT( ih * fit );
		const Int x = box.lo.x + ( w - dw ) / 2, y = box.lo.y + ( h - dh ) / 2;
		TheWindowManager->winDrawImage( game.preview, x, y, x + dw, y + dh );
	}
	else
		drawCentredWords( LOBBY_TEXT_PICKED, LobbyModeName( game.mode ), UIStyle::MENU_TEXT_BODY, TRUE, box.lo.x + w / 2,
			box.lo.y + h / 2, UIStyle::MUTED );
	TheDisplay->drawOpenRect( box.lo.x, box.lo.y, w, h, 1.0f, UIStyle::FRAME );
}

void LobbyDrawPicked( const LobbyPicked &game, Int left, Int top, Int right, Int bottom )
{
	UnicodeString count;
	count.format( u"%d / %d", game.seated, game.seats );
	LobbyDrawSection( TheGameText->fetch( "GUI:LobbyPickedGame" ), count, left, top, right, 10 );
	Int slot = LOBBY_TEXT_PICKED + 1;

	drawPicture( game, LobbyBoardRect( left + 6, top + 38, right - 6, top + 302 ) );
	const Int nameY = top + 327, seatsTop = top + 404, wordsWidth = bx( right ) - bx( left );
	drawFitted( slot++, game.name, UIStyle::MENU_TEXT_ROW_FIGURE, FALSE, bx( left ), by( nameY ), wordsWidth, UIStyle::INK );
	drawFitted( slot++, game.map, UIStyle::MENU_TEXT_BODY, FALSE, bx( left ), by( nameY + 28 ), wordsWidth, UIStyle::INK );
	drawFitted( slot++, game.line, UIStyle::MENU_TEXT_HINT, FALSE, bx( left ), by( nameY + 52 ), wordsWidth, UIStyle::MUTED );

	// the seats down to bottom, 28 a row or tighter to fit, and the line under them
	const Int lineHeight = 26;
	const Int room = max( 0, bottom - seatsTop - lineHeight );
	Int shown = min( game.seatCount, room / 18 );
	const Int pitch = shown > 0 ? min( 28, room / shown ) : 28;
	for (Int i = 0; i < shown; ++i)
	{
		const LobbySeat &seat = game.seat[ i ];
		const Int top1080 = seatsTop + i * pitch;
		const IRegion2D r = LobbyBoardRect( left, top1080, right, top1080 + pitch );
		const Int middle = ( r.lo.y + r.hi.y ) / 2;
		if (i % 2)
			TheDisplay->drawFillRect( r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, GameMakeColor( 255, 255, 255, 7 ) );
		const Int bar = UIStyle::px( pitch - 8.0f );
		TheDisplay->drawFillRect( bx( left + 4 ), middle - bar / 2, max( 2, UIStyle::px( 3.0f ) ), bar,
			seat.known ? seat.color : UIStyle::MUTED );
		if (seat.portrait)
		{
			const Int side = UIStyle::px( 22.0f );
			UIStyle::coverImage( seat.portrait, bx( left + 14 ), middle - side / 2, side, side );
		}
		// the platform's mark before the name, as tall as its letters; the name gives way to it
		const Int mark = UIStyle::drawPlatform( seat.platform, bx( left + 52 ), middle, UIStyle::px( 18.0f ), UIStyle::INK );
		drawFitted( slot++, seat.name, UIStyle::MENU_TEXT_BODY, FALSE, bx( left + 52 ) + mark, middle, bx( left + 250 ) - bx( left + 52 ) - mark,
			seat.known ? UIStyle::readable( seat.color ) : UIStyle::INK );
		drawFitted( slot++, seat.army, UIStyle::MENU_TEXT_HINT, FALSE, bx( left + 258 ), middle, bx( right - 70 ) - bx( left + 258 ),
			UIStyle::MUTED );
		LobbyDrawWords( slot++, seat.record, UIStyle::MENU_TEXT_HINT, FALSE, bx( right - 8 ), middle, UIStyle::INK, TRUE );
	}
	const Int lineMiddle = by( seatsTop + shown * pitch + lineHeight / 2 );
	const Int open = game.seats - game.seated;
	if (open > 0)
	{
		UnicodeString words;
		words.format( TheGameText->fetch( "GUI:LobbyOpenSeats" ), open );
		LobbyDrawWords( LOBBY_TEXT_PICKED + 46, words, UIStyle::MENU_TEXT_HINT, FALSE, bx( left + 52 ), lineMiddle, UIStyle::ACTIVE );
	}
}

void LobbyPlaceOnBoard( GameWindow *window, Int left, Int top, Int right, Int bottom )
{
	LobbyPlaceOnScreen( window, LobbyBoardRect( left, top, right, bottom ) );
}

//-------------------------------------------------------------------------------------------------
// touch: a lobby page's board spread over the safe area
//-------------------------------------------------------------------------------------------------
static Bool s_boardSpread = FALSE;

void LobbySpreadBoard( Bool on )
{
	s_boardSpread = on;
}

Bool LobbyBoardSpread( void )
{
	return s_boardSpread && TouchUI_enabled();
}

Int LobbyBoardX( Real x1080 )
{
	if (!LobbyBoardSpread())
		return UIStyle::boardX( x1080 );
	const IRegion2D s = TouchBox::safe();
	return LobbySpreadOn( x1080, UIStyle::MENU_PANEL_LEFT, UIStyle::MENU_PANEL_RIGHT, s.lo.x, s.hi.x );
}

Int LobbyBoardY( Real y1080 )
{
	if (!LobbyBoardSpread())
		return UIStyle::boardY( y1080 );
	const IRegion2D s = TouchBox::safe();
	return LobbySpreadOn( y1080, UIStyle::MENU_PANEL_TOP, UIStyle::MENU_PANEL_BOTTOM, s.lo.y, s.hi.y );
}

IRegion2D LobbyBoardRect( Int left, Int top, Int right, Int bottom )
{
	if (!LobbyBoardSpread())
		return UIStyle::boardRect( left, top, right, bottom );
	return MenuBox::region( LobbyBoardX( (Real)left ), LobbyBoardY( (Real)top ), LobbyBoardX( (Real)right ), LobbyBoardY( (Real)bottom ) );
}

/// a window from where the loader fitted it on the board to the spread, then, under a plain window, its children
/// (a gadget's own parts follow its size); oldX, oldY its parent's screen corner before the move
static void spreadWindow( GameWindow *window, Int oldX, Int oldY, const UIStyle::BoardFit &fit )
{
	Int x, y, width, height;
	window->winGetPosition( &x, &y );
	window->winGetSize( &width, &height );
	x += oldX;
	y += oldY;
	const Real scale = fit.scale > 0.0f ? fit.scale : 1.0f;
	LobbyPlaceOnScreen( window, MenuBox::region( LobbyBoardX( ( x - fit.x ) / scale ), LobbyBoardY( ( y - fit.y ) / scale ),
		LobbyBoardX( ( x + width - fit.x ) / scale ), LobbyBoardY( ( y + height - fit.y ) / scale ) ) );
	if (!BitTest( window->winGetStyle(), GWS_USER_WINDOW ))
		return;
	for (GameWindow *child = window->winGetChild(); child; child = child->winGetNext())
		spreadWindow( child, x, y, fit );
}

void LobbySpreadWindows( GameWindow *panel )
{
	if (panel == NULL || !LobbyBoardSpread())
		return;
	const IRegion2D now = MenuBox::windowRect( panel );
	const IRegion2D spread = LobbyBoardRect( UIStyle::MENU_PANEL_LEFT, UIStyle::MENU_PANEL_TOP, UIStyle::MENU_PANEL_RIGHT,
		UIStyle::MENU_PANEL_BOTTOM );
	if (now.lo.x == spread.lo.x && now.lo.y == spread.lo.y && now.hi.x == spread.hi.x && now.hi.y == spread.hi.y)
		return;
	Int x = 0, y = 0;
	if (GameWindow *above = panel->winGetParent())
		above->winGetScreenPosition( &x, &y );
	spreadWindow( panel, x, y, UIStyle::boardFit( TheDisplay->getWidth(), TheDisplay->getHeight() ) );
}

void LobbyPlaceOnScreen( GameWindow *window, const IRegion2D &r )
{
	if (window == NULL)
		return;
	Int x = 0, y = 0;
	if (GameWindow *above = window->winGetParent())
		above->winGetScreenPosition( &x, &y );
	window->winSetPosition( r.lo.x - x, r.lo.y - y );
	const Int width = r.hi.x - r.lo.x, height = r.hi.y - r.lo.y;
	window->winSetSize( width, height );
	// a combo's parts keep their own sizes: the field takes the width less the caret block, a square
	if (BitTest( window->winGetStyle(), GWS_COMBO_BOX ))
	{
		if (GameWindow *button = GadgetComboBoxGetDropDownButton( window ))
		{
			button->winSetSize( height, height );
			button->winSetPosition( width - height, 0 );
		}
		if (GameWindow *edit = GadgetComboBoxGetEditBox( window ))
		{
			edit->winSetSize( width - height, height );
			edit->winSetPosition( 0, 0 );
		}
		if (GameWindow *list = GadgetComboBoxGetListBox( window ))
		{
			Int listWidth, listHeight;
			list->winGetSize( &listWidth, &listHeight );
			list->winSetSize( width, listHeight );
		}
	}
}

void LobbyDrawBoxHead( const IRegion2D &box, const UnicodeString &title, const UnicodeString &question, const UnicodeString &hint )
{
	if (TouchUI_enabled())
	{
		// touch: TouchBox's shell (24 dp title in its 64 dp head, the lit rule under it, the foot rule over
		// its 96 dp key band); the question at 16 dp after the title, cut to the box; the hint in the foot
		DisplayString *words = lobbyWords( LOBBY_TEXT_BOX, UIStyle::capitals( title ), TouchUI_font( TOUCH_TEXT_TITLE_DP, TRUE ) );
		TouchBox::shell( box, words, FALSE, TRUE );
		Int w, h;
		words->getSize( &w, &h );
		const Int x = box.lo.x + TouchBox::pad() + w + TouchBox::dp( 16.0f );
		drawFitted( LOBBY_TEXT_BOX + 1, question, TouchBox::body(), x, box.lo.y + TouchBox::head() / 2,
			box.hi.x - TouchBox::pad() - x, UIStyle::INK );
		drawFitted( LOBBY_TEXT_BOX + 2, hint, TouchBox::body(), box.lo.x + TouchBox::pad(), box.hi.y - TouchBox::foot() / 2,
			box.hi.x - box.lo.x - 2 * TouchBox::pad(), UIStyle::MUTED );
		return;
	}
	DisplayString *words = lobbyWords( LOBBY_TEXT_BOX, UIStyle::capitals( title ), UIStyle::menuFont( UIStyle::MENU_TEXT_BOX_TITLE, TRUE ) );
	UIStyle::boxShell( box, words, FALSE );
	Int w, h;
	words->getSize( &w, &h );
	LobbyDrawWords( LOBBY_TEXT_BOX + 1, question, UIStyle::MENU_TEXT_BODY, FALSE, box.lo.x + UIStyle::px( UIStyle::BOX_PAD ) + w
		+ UIStyle::px( 18.0f ), box.lo.y + UIStyle::px( 46.0f ), UIStyle::INK );
	UIStyle::boxFootRule( box );
	LobbyDrawWords( LOBBY_TEXT_BOX + 2, hint, UIStyle::MENU_TEXT_HINT, FALSE, box.lo.x + UIStyle::px( UIStyle::BOX_PAD ),
		box.hi.y - UIStyle::px( 44.0f ), UIStyle::MUTED );
}

void LobbyDrawSheet( const TouchBox::Sheet &s, const UnicodeString &title, const UnicodeString &question, Bool backDown )
{
	// the title is fitted again only when its words or the bar's room change
	GameFont *font = TouchUI_font( TOUCH_TEXT_TITLE_DP, TRUE );
	const UnicodeString caps = UIStyle::capitals( title );
	const Int widest = s.title.hi.x - s.title.lo.x;
	if (s_lobbyText[ LOBBY_TEXT_BOX ] == NULL || s_lobbyWidest[ LOBBY_TEXT_BOX ] != widest
		|| s_lobbySource[ LOBBY_TEXT_BOX ].compare( caps ) != 0)
	{
		lobbyWords( LOBBY_TEXT_BOX, UIStyle::fitText( caps, font, widest ), font );
		s_lobbySource[ LOBBY_TEXT_BOX ] = caps;
		s_lobbyWidest[ LOBBY_TEXT_BOX ] = widest;
	}
	TouchBox::drawSheet( s, s_lobbyText[ LOBBY_TEXT_BOX ], backDown ? UIStyle::KEY_PRESSED : UIStyle::KEY_NORMAL, FALSE );
	drawFitted( LOBBY_TEXT_BOX + 1, question, TouchBox::body(), s.body.lo.x, s.body.lo.y + TouchBox::line() / 2,
		s.body.hi.x - s.body.lo.x, UIStyle::MUTED );
}

Bool LobbySheetBack( const TouchBox::Sheet &s, UnsignedInt msg, UnsignedIntPtr mData1, Bool &down )
{
	const Bool on = TouchBox::holds( s.back, (Int)LOLONGTOSHORT( mData1 ), (Int)HILONGTOSHORT( mData1 ) );
	if (msg == GWM_LEFT_DOWN)
		down = on;
	else if (msg == GWM_LEFT_UP)
	{
		const Bool pressed = down && on;
		down = FALSE;
		return pressed;
	}
	return FALSE;
}

IRegion2D LobbySheetRow( const TouchBox::Sheet &s, Real topDp, Real heightDp, Real widestDp )
{
	const Int top = s.body.lo.y + TouchBox::dp( topDp );
	const Int right = min( s.body.hi.x, s.body.lo.x + TouchBox::dp( widestDp ) );
	return MenuBox::region( s.body.lo.x, top, right, top + TouchBox::dp( heightDp ) );
}

void LobbyDrawBoxLabel( const UnicodeString &words, Int x, Int middle )
{
	GameFont *font = UIStyle::menuFont( UIStyle::MENU_TEXT_LABEL, TRUE );
	UIStyle::drawTracked( UIStyle::capitals( words ), font, x, middle - font->height / 2, UIStyle::INK, UIStyle::MENU_LABEL_TRACKING );
}

void LobbyMenuKey( GameWindow *key, Bool primary )
{
	if (key == NULL)
		return;
	UIStyle::setMenuKey( key, primary );
	const UnicodeString words = UIStyle::capitals( key->winGetText() );
	if (words.compare( key->winGetText() ) != 0)
		GadgetButtonSetText( key, words );
}

void LobbyMenuEntry( GameWindow *entry, Int px1080, Color text )
{
	if (entry == NULL)
		return;
	entry->winClearStatus( WIN_STATUS_IMAGE );
	entry->winSetDrawFunc( TheWindowManager->getTextEntryDrawFunc() );
	const Color well = GameMakeColor( 0, 0, 0, 140 );
	GadgetTextEntrySetEnabledColor( entry, well );
	GadgetTextEntrySetEnabledBorderColor( entry, UIStyle::FRAME );
	GadgetTextEntrySetHiliteColor( entry, well );
	GadgetTextEntrySetHiliteBorderColor( entry, UIStyle::EDGE_LIT );
	GadgetTextEntrySetDisabledColor( entry, GameMakeColor( 0, 0, 0, 100 ) );
	GadgetTextEntrySetDisabledBorderColor( entry, UIStyle::withAlpha( UIStyle::FRAME, 140 ) );
	GadgetTextEntrySetFont( entry, UIStyle::menuFont( px1080 ) );
	GadgetTextEntrySetTextColor( entry, text );
}

void LobbyMenuChat( GameWindow *list, Int px1080 )
{
	if (list == NULL)
		return;
	const Color lift = GameMakeColor( 255, 255, 255, 6 );
	const Color none = GameMakeColor( 0, 0, 0, 0 );
	GadgetListBoxSetColors( list,
		lift, none, lift, none,
		lift, none, lift, none,
		lift, none, lift, none );
	list->winClearStatus( WIN_STATUS_IMAGE );
	list->winSetDrawFunc( TheWindowManager->getListBoxDrawFunc() );
	GadgetListBoxSetFont( list, UIStyle::menuFont( px1080 ) );
}

/* The chat logs that draw badges, each with the draw it had before (LobbyMenuChat's W3D listbox draw).
	 A window freed and another made at its address takes the slot over when it is set up. */
enum { CHAT_BADGE_LISTS = 8 };
static GameWindow *s_badgeList[ CHAT_BADGE_LISTS ];
static GameWinDrawFunc s_badgeListDraw[ CHAT_BADGE_LISTS ];
static Int s_badgeListNext = 0;

/// the badges' square in a chat line: a row's words high at most, 18 at 1080.  GameSpyInfo::addChat sizes
/// the line's room by the same rule
static Int chatBadgeSize( GameFont *font )
{
	return font ? min( UIStyle::tallPx( 18.0f ), font->height ) : 0;
}

/// TRUE when text holds words from at
static Bool chatTextAt( const UnicodeString &text, Int at, const UnicodeString &words )
{
	const Int length = words.getLength();
	if (length == 0 || at + length > text.getLength())
		return FALSE;
	for (Int i = 0; i < length; ++i)
	{
		if (text.getCharAt( at + i ) != words.getCharAt( i ))
			return FALSE;
	}
	return TRUE;
}

/** Who said a chat line, start being its first character past the badges' room.  addChat writes "[Nick] words",
	 or "Nick words" for an emote, and keeps the sender's profile ID as the row's data: the player of that ID
	 when the line starts with his nick, else the nick read off the line itself (a player who has left the
	 room since, or a staging room's), up to the first "] " (a clan tag's brackets stay in the nick) or, for
	 an emote, the first space. */
static AsciiString chatLineNick( GameWindow *list, Int row, const UnicodeString &text, Int start )
{
	const Int length = text.getLength();
	const Bool bracket = start < length && text.getCharAt( start ) == (WideChar)'[';
	const Int id = (Int)(intptr_t)GadgetListBoxGetItemData( list, row );
	PlayerInfoMap *players = TheGameSpyInfo && id > 0 ? TheGameSpyInfo->getPlayerInfoMap() : NULL;
	if (players)
	{
		for (PlayerInfoMap::iterator it = players->begin(); it != players->end(); ++it)
		{
			if (it->second.m_profileID != id)
				continue;
			const UnicodeString name = OnlineNickText( it->second.m_name );
			UnicodeString said;
			if (bracket)
				said.format( u"[%ls]", name.str() );
			else
				said = name;
			if (chatTextAt( text, start, said ))
				return it->second.m_name;
			break;
		}
	}

	UnicodeString nick;
	if (bracket)
	{
		Int end = start + 1;
		if (end < length && text.getCharAt( end ) == (WideChar)'[')		// his clan's own bracket: the name ends at the next
			while (end < length && text.getCharAt( end ) != (WideChar)' ')
				++end;
		while (end + 1 < length && !( text.getCharAt( end ) == (WideChar)']' && text.getCharAt( end + 1 ) == (WideChar)' ' ))
			++end;
		if (end + 1 < length)
		{
			for (Int i = start + 1; i < end; ++i)
				nick.concat( text.getCharAt( i ) );
		}
	}
	if (nick.isEmpty())
	{
		for (Int i = start; i < length && text.getCharAt( i ) != (WideChar)' '; ++i)
			nick.concat( text.getCharAt( i ) );
	}
	return OnlineNickBytes( nick );
}

/* The list's own draw, then the badges.  Rows where W3DListBox's drawListBoxText puts them: four pixels under
	 the box's top (under the title's line when the list has a title), scrolled by displayPos, a pixel between
	 two rows, the words TEXT_X_OFFSET in from the left edge, the box's inside as the clip.  A line has badges
	 only when it starts with a space, the room addChat left; they are drawn only when they fit that room (a
	 sender whose card gained a badge after his line keeps it plain).
	 That room is whole spaces, so it ends up to a space wider than the icons and their gap.  A badge line's
	 words are therefore kept from the list's draw (its cell passes for an empty image) and drawn here, moved
	 left by what the spaces overshot, so every line's words start the same gap after its last icon.  A line
	 that wraps moves at most to the box's edge and its icons take the rest of the overshoot. */
static void drawChatBadges( GameWindow *list, WinInstanceData *instData )
{
	GameWinDrawFunc own = NULL;
	for (Int each = 0; each < CHAT_BADGE_LISTS; ++each)
	{
		if (s_badgeList[ each ] == list)
			own = s_badgeListDraw[ each ];
	}
	if (own == NULL)
		own = TheWindowManager->getListBoxDrawFunc();

	ListboxData *data = list ? (ListboxData *)list->winGetUserData() : NULL;
	GameFont *font = list ? list->winGetFont() : NULL;
	const Int size = chatBadgeSize( font );
	if (!data || !data->listData || size <= 0)
	{
		if (own)
			own( list, instData );
		return;
	}

	Int x, y, width, height;
	list->winGetScreenPosition( &x, &y );
	list->winGetSize( &width, &height );
	DisplayString *title = instData ? instData->getTextDisplayString() : NULL;
	if (title && title->getTextLength())
	{
		const Int titleHeight = TheWindowManager->winFontHeight( instData->getFont() ) + 1;
		y += titleHeight;
		height -= titleHeight;
	}
	if (data->slider && !data->slider->winIsHidden())
	{
		Int sliderWidth, sliderHeight;
		data->slider->winGetSize( &sliderWidth, &sliderHeight );
		width -= sliderWidth + 3;
	}
	y += 4;
	height -= 4;
	IRegion2D clip;
	clip.lo.x = x + 1;
	clip.lo.y = y - 3;
	clip.hi.x = x + width - 1;
	clip.hi.y = y + height - 1;

	enum { MOST_ROWS = 64 };
	struct BadgeRow
	{
		ListEntryCell *cell;
		DisplayString *words;
		AsciiString nick;
		Int top, bottom, icons, shift;
	};
	BadgeRow rows[ MOST_ROWS ];
	Int count = 0;
	// addChat's gap after the icons
	const Int gap = max( 2, size / 3 );
	Int drawY = y - data->displayPos;
	for (Int row = 0; row < data->endPos && count < MOST_ROWS; ++row)
	{
		if (row > 0 && data->listData[ row - 1 ].listHeight > data->displayPos + data->displayHeight)
			break;
		const Int lineHeight = data->listData[ row ].height + 1;
		const Int top = drawY;
		drawY += lineHeight;
		if (data->listData[ row ].listHeight < data->displayPos || !data->listData[ row ].cell)
			continue;
		ListEntryCell &cell = data->listData[ row ].cell[ 0 ];
		if (cell.cellType != LISTBOX_TEXT || cell.data == NULL)
			continue;
		DisplayString *words = (DisplayString *)cell.data;
		const UnicodeString text = words->getText();
		Int spaces = 0;
		while (spaces < text.getLength() && text.getCharAt( spaces ) == (WideChar)' ')
			++spaces;
		if (spaces == 0 || spaces == text.getLength())
			continue;
		if (words->getFont() != font)
			words->setFont( font );
		const AsciiString nick = chatLineNick( list, row, text, spaces );
		const Int badges = UIStyle::badgesWidth( nick, size );
		const Int over = words->getWidth( spaces ) - badges - gap;
		if (badges <= 0 || over < 0)
			continue;
		Int wide, high;
		words->getSize( &wide, &high );
		const Int shift = high > font->height * 3 / 2 ? min( over, TEXT_X_OFFSET - 1 ) : over;
		BadgeRow &each = rows[ count++ ];
		each.cell = &cell;
		each.words = words;
		each.nick = nick;
		each.top = top;
		each.bottom = top + data->listData[ row ].height;
		each.icons = x + TEXT_X_OFFSET + over - shift;
		each.shift = shift;
		cell.cellType = LISTBOX_IMAGE;
		cell.data = NULL;
	}

	if (own)
		own( list, instData );

	for (Int each = 0; each < count; ++each)
	{
		BadgeRow &line = rows[ each ];
		line.cell->cellType = LISTBOX_TEXT;
		line.cell->data = line.words;
		IRegion2D lineClip = clip;
		lineClip.lo.y = max( clip.lo.y, line.top );
		lineClip.hi.y = min( clip.hi.y, line.bottom );
		line.words->setClipRegion( &lineClip );
		line.words->draw( x + TEXT_X_OFFSET - line.shift, line.top, line.cell->color, GameMakeColor( 0, 0, 0, 255 ) );
		TheDisplay->setClipRegion( &clip );
		UIStyle::drawBadges( line.nick, line.icons, line.top + font->height / 2, size );
	}
	TheDisplay->enableClipping( FALSE );
}

char LobbySlotPlatform( const GameSlot *slot )
{
	if (slot == NULL || !slot->isHuman())
		return 0;
	if (TheLAN != NULL)
		return TheLAN->getPlatform( slot->getIP() );
	return OnlinePlatformOf( OnlineNickBytes( slot->getName() ) );
}

void LobbyChatBadges( GameWindow *list )
{
	if (list == NULL)
		return;
	GameWinDrawFunc own = list->winGetDrawFunc();
	if (own == drawChatBadges)
		return;
	Int slot = -1;
	for (Int each = 0; each < CHAT_BADGE_LISTS && slot < 0; ++each)
	{
		if (s_badgeList[ each ] == list)
			slot = each;
	}
	if (slot < 0)
	{
		slot = s_badgeListNext;
		s_badgeListNext = ( s_badgeListNext + 1 ) % CHAT_BADGE_LISTS;
	}
	s_badgeList[ slot ] = list;
	s_badgeListDraw[ slot ] = own;
	list->winSetDrawFunc( drawChatBadges );
}

//-------------------------------------------------------------------------------------------------
// The online service's listed rooms
//-------------------------------------------------------------------------------------------------

Int LobbyRoomPing( GameSpyStagingRoom *room )
{
	if (!OnlineIsEnabled())
		return room->getPingAsInt();
	const GameSlot *host = room->getConstSlot( 0 );
	AsciiString hostNick;
	if (host && host->isHuman())
		hostNick = OnlineNickBytes( host->getName() );
	OnlinePlayerInfo card;
	return hostNick.isNotEmpty() && OnlineGetPlayerInfo( hostNick, card ) ? card.ping : -1;
}

/// a room's seats as the message lists them, a computer's seat by its name
static void takeSeats( const PeerResponse &resp, GameSpyStagingRoom &room )
{
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		GameSpyGameSlot *slot = room.getGameSpySlot( i );
		if (slot == NULL)
			continue;
		slot->setWins( resp.stagingRoom.wins[ i ] );
		slot->setLosses( resp.stagingRoom.losses[ i ] );
		slot->setProfileID( resp.stagingRoom.profileID[ i ] );
		slot->setPlayerTemplate( resp.stagingRoom.faction[ i ] );
		slot->setColor( resp.stagingRoom.color[ i ] );
		// Every AI seat the ladder has, asked in one place: an advertised seat this list did not
		// recognise used to show up in the browser as an empty one.
		const SlotState listed = ListedSeatState( resp.stagingRoomPlayerNames[ i ].c_str(), resp.stagingRoom.profileID[ i ] );
		if (listed == SLOT_PLAYER)
			slot->setState( SLOT_PLAYER, OnlineNickText( resp.stagingRoomPlayerNames[ i ].c_str() ) );
		else
			slot->setState( IsAISlotState( listed ) ? listed : SLOT_OPEN );
	}
}

void LobbyTakeRoom( const PeerResponse &resp )
{
	if (resp.stagingRoom.action == PEER_CLEAR)
	{
		TheGameSpyInfo->clearStagingRoomList();
		return;
	}
	if (resp.stagingRoom.action != PEER_ADD && resp.stagingRoom.action != PEER_UPDATE && resp.stagingRoom.action != PEER_REMOVE)
		return;
	const Bool gone = resp.stagingRoom.action == PEER_REMOVE;
	if (!gone && resp.stagingRoom.percentComplete == 100)
		TheGameSpyInfo->sawFullGameList();
	GameSpyStagingRoom room;
	room.setID( resp.stagingRoom.id );
	// a room without a map has not said what it is yet, and one I host is a ghost of a room I left
	const Bool mine = OnlineIsSameNick( TheGameSpyInfo->getLocalName(), resp.stagingRoomPlayerNames[ 0 ].c_str() );
	if (gone || resp.stagingRoomMapName.empty() || mine)
	{
		TheGameSpyInfo->removeStagingRoom( room );
		return;
	}
	room.setGameName( UnicodeString( resp.stagingServerName.c_str() ) );
	room.setHasPassword( resp.stagingRoom.requiresPassword );
	room.setVersion( resp.stagingRoom.version );
	room.setExeCRC( resp.stagingRoom.exeCRC );
	room.setIniCRC( resp.stagingRoom.iniCRC );
	room.setAllowObservers( resp.stagingRoom.allowObservers );
	room.setUseStats( resp.stagingRoom.useStats );
	room.setPingString( resp.stagingServerPingString.c_str() );
	room.setMods( resp.stagingRoomMods.c_str(), resp.stagingRoomModNames.c_str() );
	room.setKind( resp.stagingRoomKind.c_str() );
	room.setLadderIP( resp.stagingServerLadderIP.c_str() );
	room.setLadderPort( resp.stagingRoom.ladderPort );
	room.setReportedNumPlayers( resp.stagingRoom.numPlayers );
	room.setReportedMaxPlayers( resp.stagingRoom.maxPlayers );
	room.setReportedNumObservers( resp.stagingRoom.numObservers );
	// a started game stays listed, as Playing, which no Join can take
	room.setGameInProgress( !resp.stagingRoom.isStaging );
	std::string map = resp.stagingRoomMapName;
	std::replace( map.begin(), map.end(), '/', '\\' );
	room.setMap( TheGameState->portableMapPathToRealMapPath( map.c_str() ) );
	takeSeats( resp, room );
	TheGameSpyInfo->updateStagingRoom( room );
}

void LobbyListRooms( std::vector<LobbyRoom> &out )
{
	out.clear();
	if (TheGameSpyInfo == NULL)		// signed off, and the home still draws while it fades
		return;
	const StagingRoomMap &listed = *TheGameSpyInfo->getStagingRoomList();
	for (StagingRoomMap::const_iterator it = listed.begin(); it != listed.end(); ++it)
	{
		GameSpyStagingRoom &room = *it->second;
		LobbyRoom row;
		row.id = room.getID();
		row.kind = room.getKind();
		row.seated = room.getReportedNumPlayers();
		row.ping = LobbyRoomPing( &room );
		row.waiting = !room.isGameInProgress();
		row.full = LobbyGameFull( &room );
		row.locked = room.getHasPassword();
		row.ours = room.getExeCRC() == TheGlobalData->m_exeCRC && room.getIniCRC() == TheGlobalData->m_iniCRC
			&& LobbyRoomModsRefusal( &room ).isEmpty();
		out.push_back( row );
	}
}

LobbyKindCount LobbyCountKind( const std::vector<LobbyRoom> &rooms, const AsciiString &kind )
{
	LobbyKindCount count = { 0, 0, -1 };
	for (size_t i = 0; i < rooms.size(); ++i)
	{
		const LobbyRoom &room = rooms[ i ];
		if (room.kind != kind)
			continue;
		count.players += room.seated;
		if (!room.waiting || room.full || !room.ours)
			continue;
		++count.open;
		if (room.ping >= 0 && ( count.ping < 0 || room.ping < count.ping ))
			count.ping = room.ping;
	}
	return count;
}

Int LobbyRoomToJoin( const std::vector<LobbyRoom> &rooms, const AsciiString &kind )
{
	const LobbyRoom *best = NULL;
	for (size_t i = 0; i < rooms.size(); ++i)
	{
		const LobbyRoom &room = rooms[ i ];
		if (room.kind != kind || !room.waiting || room.full || room.locked || !room.ours || room.ping >= LOBBY_PING_SLOW_MS)
			continue;
		if (best == NULL || room.seated > best->seated || ( room.seated == best->seated && room.ping < best->ping ))
			best = &room;
	}
	return best ? best->id : 0;
}

// for use by GameWindow::winSetTooltipFunc
// displays the Army Tooltip for the player templates
void playerTemplateComboBoxTooltip(GameWindow *wndComboBox, WinInstanceData *instData, UnsignedInt mouse)
{
	Int index = 0;
	GadgetComboBoxGetSelectedPos(wndComboBox, &index);
	Int templateNum = (Int)(intptr_t)GadgetComboBoxGetItemData(wndComboBox, index);
	UnicodeString ustringTooltip;
	if (IsRandomPlayerTemplate(templateNum))
	{
			// the "Random" template is always first
			ustringTooltip = TheGameText->fetch("TOOLTIP:BioStrategyLong_Random");
	}
	else
	{
		const PlayerTemplate *playerTemplate = ThePlayerTemplateStore->getNthPlayerTemplate(templateNum);
		if (playerTemplate)
		{
			ustringTooltip = TheGameText->fetch(playerTemplate->getTooltip());
		}
	}
	TheMouse->setCursorTooltip(ustringTooltip);
}

// -----------------------------------------------------------------------------

// for use by GameWindow::winSetTooltipFunc
// displays the Army Tooltip for the player templates
void playerTemplateListBoxTooltip(GameWindow *wndListBox, WinInstanceData *instData, UnsignedInt mouse)
{
	Int x, y, row, col;
	x = LOLONGTOSHORT(mouse);
	y = HILONGTOSHORT(mouse);
	GadgetListBoxGetEntryBasedOnXY(wndListBox, x, y, row, col);
	if (row == -1 || col == -1)
		return;

	Int templateNum = (Int)(intptr_t)GadgetListBoxGetItemData(wndListBox, row, col);
	UnicodeString ustringTooltip;
	if (IsRandomPlayerTemplate(templateNum))
	{
			// the "Random" template is always first
			ustringTooltip = TheGameText->fetch("TOOLTIP:BioStrategyLong_Random");
	}
	else
	{
		const PlayerTemplate *playerTemplate = ThePlayerTemplateStore->getNthPlayerTemplate(templateNum);
		if (playerTemplate)
		{
			ustringTooltip = TheGameText->fetch(playerTemplate->getTooltip());
		}
	}

	// use no tooltip delay here
	TheMouse->setCursorTooltip(ustringTooltip, 0);
}

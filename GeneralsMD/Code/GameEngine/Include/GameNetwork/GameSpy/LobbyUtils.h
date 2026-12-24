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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: LobbyUtils.h //////////////////////////////////////////////////////
// Generals lobby utils
// Author: Matthew D. Campbell, Sept 2002

#pragma once

#ifndef __LOBBYUTILS_H__
#define __LOBBYUTILS_H__

#include <vector>

#include "Common/AsciiString.h"
#include "GameClient/Color.h"

class GameWindow;
class DisplayString;
class Image;
class GameSpyStagingRoom;
class PeerResponse;
class PlayerInfo;

/// the player an answer about one (a join, a change) names
void fillPlayerInfo( const PeerResponse *resp, PlayerInfo *info );

/* The online service's custom games: games.watch sends the rooms (PEERRESPONSE_STAGINGROOM: a clear first, then
	 a room a message and each change), and the home and the Custom games page count and list what
	 TheGameSpyInfo then holds. */
enum { LOBBY_PING_SLOW_MS = 160 };		///< a round trip from here on lags: Play joins no such room by itself
void LobbyTakeRoom( const PeerResponse &resp );
/* A listed room's round trip in ms, -1 unknown.  -online: every route runs through the relay, so the pinger's
	 figure means nothing (it reads 1000 for everyone); the host's own round trip to the server, as the server
	 last reported it, is the part of the lag a game list can tell, and a host whose card the lobby has not heard
	 is unknown. */
Int LobbyRoomPing( GameSpyStagingRoom *room );
/// a listed room as the counts and a kind's Play read it
struct LobbyRoom
{
	Int id;
	AsciiString kind;			///< the server's word for what it plays (GameModeCard::kind)
	Int seated;
	Int ping;							///< LobbyRoomPing's
	Bool waiting;					///< for players: the match has not started
	Bool full;
	Bool locked;
	Bool ours;						///< our build, our data and our mods: a join can work
};
void LobbyListRooms( std::vector<LobbyRoom> &out );
struct LobbyKindCount
{
	Int open;							///< rooms of our version with a free seat, the locked ones too
	Int players;					///< in every room of the kind, a started one's too
	Int ping;							///< the best among the open ones, -1 with none known
};
LobbyKindCount LobbyCountKind( const std::vector<LobbyRoom> &rooms, const AsciiString &kind );
/// the room Play on a kind joins: open, unlocked, not slow, the most players in it and then the nearest host; 0 for
/// none.  A host nobody has heard the round trip of counts as near
Int LobbyRoomToJoin( const std::vector<LobbyRoom> &rooms, const AsciiString &kind );

void playerTemplateComboBoxTooltip(GameWindow *wndComboBox, WinInstanceData *instData, UnsignedInt mouse);
void playerTemplateListBoxTooltip(GameWindow *wndListBox, WinInstanceData *instData, UnsignedInt mouse);

/* The LAN lobby's lists in the online pages' look (ONLINE-UI-REDESIGN.md, "Custom games").  A
	 page draws a list's rows itself from its cells: LobbyDrawRows walks the rows the listbox would show,
	 draws the selection in the list's own hilite art and hands each row's screen rectangle to draw, with
	 the display clipped to clip (the list's inside), so the listbox's clicks, scrolling and tooltips
	 land on what is drawn.  litRow is drawn in the selection's art without being selected, which a
	 list whose selection means something (the players list's whisper targets) needs. */
typedef void (*LobbyRowDraw)( GameWindow *list, Int row, const IRegion2D &rect, const IRegion2D &clip );
void LobbyDrawRows( GameWindow *list, LobbyRowDraw draw, Int litRow = -1 );
enum LobbyAlign { LOBBY_ALIGN_LEFT, LOBBY_ALIGN_CENTER, LOBBY_ALIGN_RIGHT };
/// a cell of a row inside its column: its text in its colour and the list's font, or its image at the
/// height of a ping light, centred on the row
void LobbyDrawCell( GameWindow *list, Int row, Int column, const IRegion2D &rect, const IRegion2D &clip, LobbyAlign align );
/// the left edge and width of a column, from the list's left edge x
void LobbyColumnSpan( GameWindow *list, Int x, Int column, Int &left, Int &width );
/// gives an empty list this many columns at these percentages of its width
void LobbySetColumns( GameWindow *list, Int columns, const Int *percent );
/// the server's name from its welcome ("EU1"), else the -online host short: "eu1.example.org" is EU1;
/// empty without -online
UnicodeString LobbyServerLabel( void );
/// the game a join is out for, whose row reads Joining; 0 for none
void LobbySetJoiningGame( Int gameID );
Int LobbyJoiningGame( void );
/** Every seat the host offers is taken, by the numbers the listing reports (the host's np, no and mp, which
	 the count column prints), not by counting the listed seats against the map: a build before the game
	 list's names and profile IDs were packed together (GameSpyInfo::setGameOptions) listed an open seat
	 as a computer. */
Bool LobbyGameFull( const GameSpyStagingRoom *game );
/// the line a Join refused for mods shows: the room's mods when ours differ, "played without mods" for a stock
/// room while we have some; empty when the two sets agree (docs/plans/MOD-DISTRIBUTION.md)
UnicodeString LobbyRoomModsRefusal( const GameSpyStagingRoom *room );
/// the same line for a set and its names, as the server's refusal (code mods) carries them
UnicodeString LobbyModsRefusal( const AsciiString &set, const AsciiString &names );
/// a modded online room's mods as its host's game names them, empty for a stock room
UnicodeString LobbyRoomMods( const GameSpyStagingRoom *room );

/* The game list in the menu language (MENU-REDESIGN.md package 10, screens/game-lists/README-game-lists.md):
	 the LAN lobby draws its list, the picked game and the heads with these, every number at 1080 on the board. */
enum LobbyGameColumn { LOBBY_COL_GAME, LOBBY_COL_MODE, LOBBY_COL_MAP, LOBBY_COL_PLAYERS, LOBBY_COL_STATE, LOBBY_COL_COUNT };
/// a column's left and right edge at 1080
void LobbyGameColumnSpan( LobbyGameColumn column, Int &left, Int &right );
enum LobbyGameState { LOBBY_STATE_OPEN, LOBBY_STATE_FULL, LOBBY_STATE_PLAYING, LOBBY_STATE_JOINING, LOBBY_STATE_OTHER_BUILD };
/// how a room reads: a join under way first, then a started game, another build, a full one; and that word's label
LobbyGameState LobbyGameStateOf( Bool joining, Bool playing, Bool otherBuild, Bool full );
const char *LobbyStateKey( LobbyGameState state );
/// a HostGameMode from a listed map's path: Direct Strike's generated islands, Apocalypse's basins, else Classic
Int LobbyMapMode( const AsciiString &map );
/// a mode's name for a row ("Classic", "Direct Strike v1.0") and a mode game's map ("Generated island")
UnicodeString LobbyModeName( Int mode );
UnicodeString LobbyMapName( const AsciiString &map );
/// what an online match or room plays, from the server's word for it, empty for one this build does not know
UnicodeString LobbyKindName( const AsciiString &kind );

/// a listed game as its row shows it
struct LobbyGameRow
{
	UnicodeString name;
	UnicodeString map;
	Int mode;
	Int seated;
	Int seats;
	LobbyGameState state;
};
/// a row of the list on its screen rectangle (LobbyDrawRows' rect); row is its index, for the text cache
void LobbyDrawGameRow( Int row, const LobbyGameRow &game, const IRegion2D &rect );
/** The list's head over its window, top at the board y of the head: GAMES, the count at the column's right
	 end, the column words, the lit rule under them.  In an empty list, empty's line centred in two rows. */
void LobbyDrawGameHead( Int top1080, const UnicodeString &count );
void LobbyDrawGameFoot( GameWindow *list, const UnicodeString &empty );

/** The platform letter (NetPlatform.h) a network seat's player plays on: in a LAN game what his last LAN
	 message said, online what the server relayed on his card.  0 for a computer, an empty seat, an older
	 build or server.  Client drawing only. */
class GameSlot;
char LobbySlotPlatform( const GameSlot *slot );

/// a seat of the picked game
struct LobbySeat
{
	char platform;					///< NetPlatform.h's letter, drawn before the name; 0 for none
	UnicodeString name;
	UnicodeString army;			///< empty where the listing does not say
	UnicodeString record;		///< "88-41", empty for none
	Color color;
	const Image *portrait;
	Bool known;							///< the seat's colour and army are known (LAN); online lists names only
};
/// the picked game as the right column shows it
struct LobbyPicked
{
	UnicodeString name;
	UnicodeString map;
	UnicodeString line;			///< the mode's name
	Int seated;
	Int seats;
	Int mode;
	const Image *preview;		///< the map's, NULL for a mode game
	Int seatCount;
	enum { SEATS = 32 };		///< MAX_SLOTS, which NetworkDefs.h holds
	LobbySeat seat[ SEATS ];
};
/// the picked game between left and right from top (board): its head, the map, its words and the seats down to bottom
void LobbyDrawPicked( const LobbyPicked &game, Int left, Int top, Int right, Int bottom );
/// a section head at the board's left, top: words in 16 px bold tracked capitals, ACTIVE, and count at right in MUTED
void LobbyDrawSection( const UnicodeString &words, const UnicodeString &count, Int left, Int top, Int right, Int slot );
/// UIStyle::setMenuKey, the key's word in capitals as the designs letter them (EA's labels are not)
void LobbyMenuKey( GameWindow *key, Bool primary );
/// a text entry in the language: black under a 1 px FRAME line, cyan under the mouse, Arial at px1080
void LobbyMenuEntry( GameWindow *entry, Int px1080, Color text );
/// a chat log on a faint lift, no edge, its lines at px1080
void LobbyMenuChat( GameWindow *list, Int px1080 );
/** An online chat log that draws its rows as it did, then each visible line's sender's zerohour.gg badges
	 in the room GameSpyInfo::addChat leaves at the line's start (leading spaces, only for a sender who has
	 badges).  Call after the list's colours, font and draw are set (LobbyMenuChat).  Client drawing only. */
void LobbyChatBadges( GameWindow *list );
/// the text cache's 32 slots for a box drawn over a list screen (Host Game, Join Game, Direct Connect)
enum { LOBBY_TEXT_BOX = 256 };
/** A box of the message box's pattern on its screen rectangle: UIStyle::boxShell with title, the question after
	 the title on its line, the foot rule and the hint at the foot's left.  Uses LOBBY_TEXT_BOX to + 2.  In touch
	 mode TouchBox::shell's head and foot at dp sizes, the question cut to the box. */
void LobbyDrawBoxHead( const IRegion2D &box, const UnicodeString &title, const UnicodeString &question, const UnicodeString &hint );
/// a box's field label, 14 px bold tracked capitals, from x centred on middle (screen)
void LobbyDrawBoxLabel( const UnicodeString &words, Int x, Int middle );
/// a screen rectangle for a board rectangle, set on a window inside its parent
void LobbyPlaceOnBoard( GameWindow *window, Int left, Int top, Int right, Int bottom );
/// a screen rectangle set on a window inside its parent; a combo's field, caret block and list follow its size
void LobbyPlaceOnScreen( GameWindow *window, const IRegion2D &r );

/** Touch: a lobby page's board spread over the safe area (the LAN lobby; the owner's rule that a touch screen fills
	 the safe area).  While it is on, frame A's panel (UIStyle::MENU_PANEL_*, 32,28 to 1888,1052 at 1080) lands on the
	 safe area, each axis on its own, and the words keep the board's size: LobbyBoardX, LobbyBoardY, LobbyBoardRect,
	 LobbyPlaceOnBoard and every list, head and picked game drawn here follow it.  Off (and on a desktop) they are
	 UIStyle::boardX, boardY and boardRect.  The page turns it on in its init and off in its shutdown. */
void LobbySpreadBoard( Bool on );
Bool LobbyBoardSpread( void );
Int LobbyBoardX( Real x1080 );
Int LobbyBoardY( Real y1080 );
IRegion2D LobbyBoardRect( Int left, Int top, Int right, Int bottom );
/// the spread of one axis: a board length between boardLo and boardHi onto screenLo to screenHi; pure, for tests
inline Int LobbySpreadOn( Real at1080, Int boardLo, Int boardHi, Int screenLo, Int screenHi )
{
	const Real along = ( at1080 - boardLo ) * ( screenHi - screenLo ) / (Real)( boardHi - boardLo );
	return screenLo + (Int)( along >= 0.0f ? along + 0.5f : along - 0.5f );
}
/** The panel and the windows under it, where the window loader fitted them to the board, moved onto the spread
	 board (a gadget's own parts follow its size).  Once a layout: a panel already on the spread is left alone, as
	 the shell inits a screen again when it comes back to it. */
void LobbySpreadWindows( GameWindow *panel );
/// words at a screen point from the lists' text cache (slot 0 to 15 is the screen's, LOBBY_TEXT_BOX on the
/// box's); right aligns their end there
void LobbyDrawWords( Int slot, const UnicodeString &text, Int px1080, Bool bold, Int x, Int middle, Color color, Bool right = FALSE );
/// frees the lists' text cache, from a screen's shutdown
void LobbyFreeText( void );

namespace TouchBox { struct Sheet; }
/** Touch: a popup on the full-screen sheet (TouchBox::drawSheet under the menu's veil): the title in capitals
	 fitted to the bar, question the body's first line in MUTED, cut with an ellipsis.  Uses LOBBY_TEXT_BOX and
	 + 1, as LobbyDrawBoxHead. */
void LobbyDrawSheet( const TouchBox::Sheet &s, const UnicodeString &title, const UnicodeString &question, Bool backDown );
/// touch: a sheet's BACK, from its window's input: a press in s.back is kept in down, TRUE on its release there
Bool LobbySheetBack( const TouchBox::Sheet &s, UnsignedInt msg, UnsignedIntPtr mData1, Bool &down );
/// touch: a row of the sheet's body topDp under its top, heightDp high, at most widestDp wide, on the screen
IRegion2D LobbySheetRow( const TouchBox::Sheet &s, Real topDp, Real heightDp, Real widestDp );

/// name as it can be sent when only most letters go: whole, or cut to most with an ellipsis as its last
inline UnicodeString LobbyCutName( const UnicodeString &name, Int most )
{
	if( most < 1 || name.getLength() <= most )
		return name;
	UnicodeString cut = name;
	while( cut.getLength() > most - 1 )
		cut.removeLastChar();
	cut.concat( (WideChar)0x2026 );
	return cut;
}

#endif // __LOBBYUTILS_H__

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

// FILE: OnlineHome.h /////////////////////////////////////////////////////////////////////////////
//
// The online home's board and what its panes are drawn with (OnlineHome.cpp), for WOLWelcomeMenu.cpp and
// the panes themselves.  The home is the one online page over a live scene, so its board is not the
// menu board: it is scaled by the height alone, the left column stands at the screen's left, the right
// column at its right, and the stage between them takes the difference.  On 16:9 the two are the same.
//
// A pane is a plain window of the master with a draw callback.  It draws its words as it goes, each
// string kept while it is drawn, and lays a cell over every part that can be pressed.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _ONLINE_HOME_H_
#define _ONLINE_HOME_H_

#include <vector>

#include "Lib/BaseType.h"
#include "GameClient/Color.h"
#include "GameClient/GameWindow.h"
#include "GameClient/UIStyle.h"
#include "Common/UnicodeString.h"
#include "GameNetwork/Online/OnlineQueues.h"

class GameFont;
class Image;
struct GameModeCard;
struct LobbyKindCount;

/// a length at 1080 inside a pane, never under 1 (a phone's panes draw larger), and pixels back to that
Int homePx( Real at1080 );
Real homeUnits( Int pixels );
/// a rectangle at 1080 on the screen: an edge up to HOME_LEFT_ANCHORED is measured from the screen's left, one
/// past it from the right
enum { HOME_LEFT_ANCHORED = 1300 };
IRegion2D homeRect( Int left, Int top, Int right, Int bottom );
/// the calls that follow measure on the menu board (UIStyle::boardFit), for what stands among a page's own windows
/// there; every call puts the home's board back with FALSE
void homeStandOn( Bool menuBoard );
/// a window's rectangle on the screen
IRegion2D homeWindowBox( GameWindow *window );
/// the stage is too narrow for the unit's figures beside its name (4:3): they stand under it
Bool homeNarrow( void );
/// the room for the unit, from the header to the line its feet are on, between the two columns
IRegion2D homeStage( void );
GameFont *homeFont( Int px1080, Bool bold = FALSE );

enum HomeAlign { HOME_LEFT, HOME_RIGHT, HOME_CENTRE };
/// words from x (their left edge, right edge or centre), centred on middle, shortened to widest when it is
/// given: a label by its language's rule, a player's own name with an ellipsis.  Their width
Int homeWords( const UnicodeString &words, GameFont *font, Int x, Int middle, Color color, HomeAlign align = HOME_LEFT,
	Int widest = 0, Bool name = FALSE );
Int homeWidth( const UnicodeString &words, GameFont *font );
/// a section's name: 14 px bold capitals, letter spaced
Int homeCapitals( const UnicodeString &words, Int x, Int middle, Color color, HomeAlign align = HOME_LEFT, Int widest = 0 );
/// a paragraph broken to widest, at most mostLines; the lines, good until the next pass
const std::vector<UnicodeString> &homeLines( const UnicodeString &words, GameFont *font, Int widest, Int mostLines );

/// black, or that color, over a rectangle in bands, its alpha going from first to last, sideways or down
void homeFade( const IRegion2D &r, Int first, Int last, Bool sideways, Color color = GameMakeColor( 0, 0, 0, 255 ) );
void homeFill( const IRegion2D &r, Color color );
void homeEdge( const IRegion2D &r, Color color );
/// a card: glass over the live scene in a 1 px edge
void homeBox( const IRegion2D &box );
/// a "?" where a rank portrait would stand
void homeWell( const IRegion2D &box );
void homePortrait( const Image *portrait, const IRegion2D &box );
/// the local player's rank portrait, in the uniform of the side he picked
const Image *homeMyPortrait( UIStyle::RatingTier tier );
/// a player's, the local one's too.  NULL, a "?" well, until the server said what he is: he is asked about once a
/// visit, as he comes into sight, a few players a second
const Image *homePlayerPortrait( Int id, const AsciiString &nick );
/// a presence or unread lamp
void homeDot( Int left, Int middle, Color color );
/// a small line drawing in the middle of a rectangle
enum HomeMark { HOME_MARK_YES, HOME_MARK_NO, HOME_MARK_CLOSED, HOME_MARK_OPEN };		///< a tick, a cross, a chevron right and down
void homeMark( const IRegion2D &box, HomeMark mark, Color color, Real larger = 1.0f );
/// a round trip as four bars, 22 wide from left, none lit for an unknown one (-1)
void homePingBars( Int left, Int middle, Int ms );
/// a room's lock, 15 square from left
void homeLock( Int left, Int middle );

/// a pane's part that answers a click (press) and a right click or a long press (menu), with its index
typedef void (*HomePress)( Int index );
void homeCell( GameWindow *pane, const IRegion2D &at, HomePress press, Int index = 0, HomePress menu = NULL );
/// the pointer over that part of the pane, with nothing on top of the pane there
Bool homeHovered( GameWindow *pane, const IRegion2D &at );
/// a key drawn in a pane, with its cell; a disabled one has none
void homeKey( GameWindow *pane, const IRegion2D &at, const UnicodeString &words, HomePress press, Int index = 0,
	Bool enabled = TRUE, Int text1080 = 14 );
/// the same with a second line under the words, as PLAY has, and the lit look
void homeMainKey( GameWindow *pane, const IRegion2D &at, const UnicodeString &words, const UnicodeString &line, HomePress press,
	Bool enabled, Bool primary, Int text1080 );
/// a tab drawn in a pane, with its cell
void homeTab( GameWindow *pane, const IRegion2D &at, const UnicodeString &words, Bool open, HomePress press, Int index );
/// a map's shown name: the map cache's, "Random" for a generated one, else its file's stem
UnicodeString homeMapName( const AsciiString &path );
/// beside a list, how much of its lines is in sight: first to end of all.  With a pane and toLine it answers a click
/// and a drag there with the line that goes first
void homeScrollBar( const IRegion2D &track, Int first, Int end, Int all, GameWindow *pane = NULL, HomePress toLine = NULL );
/// today's game, one kind a day, and its card in a pane: the painting, its name and fact, who plays it and how many
/// rooms are open, and PLAY, which hands play the kind's HostGameMode
GameModeCard homeToday( void );
void homeTodayCard( GameWindow *pane, const IRegion2D &at, const LobbyKindCount &count, HomePress play, Bool enabled );
/// the server's notice on a card that wide in pixels: its height at 1080, 0 while the server has none, and the card's
/// words, on the ground its page gave it
Int homeNoticeTall( Int width );
void homeNoticeCard( const IRegion2D &at );
/// a master's push button drawn at the home's sizes: the words, and a second line under them for PLAY
void homeButton( GameWindow *button, Bool primary, Int text1080, const UnicodeString &line = UnicodeString::TheEmptyString );
/// a master's text field stood at a rectangle of the screen, with a muted hint while nothing is typed; mostCharacters of text
void homeEntry( GameWindow *entry, const IRegion2D &at, const UnicodeString &hint, Int mostCharacters );

/// the pane draws with draw, answers its cells, and hands the wheel, or a finger's drag, to wheel (+1 down)
void homePane( GameWindow *pane, GameWinDrawFunc draw, HomePress wheel = NULL );
/// a pane made in code, under a page's window or over everything (NULL); a pixel large until it is placed
GameWindow *homeMakePane( GameWindow *parent, const char *name, GameWinSystemFunc system, GameWinDrawFunc draw, HomePress wheel = NULL );
/// what opens over a page stands on a darker card, for muted words over snow at noon, a phone's over the page's other
/// panes; a click on it reaches nothing under it
void homePanelGround( GameWindow *pane, const IRegion2D &box );
/// a pane's own draw starts here: its rectangle on the screen, its cells gone
IRegion2D homePaneBegin( GameWindow *pane );
/// a rectangle inside a pane, at 1080 from its top left
IRegion2D homeIn( const IRegion2D &pane, Real left, Real top, Real right, Real bottom );

/// the docked friends list's lines: a head for every group that has somebody, over its friends
enum HomeFriendGroup { HOME_REQUESTS, HOME_IN_MATCH, HOME_IN_ROOM, HOME_ONLINE, HOME_OFFLINE, HOME_FRIEND_GROUPS };
struct HomeFriendLine
{
	HomeFriendGroup group;
	Int count;						///< on a head, how many the group has; 0 on a friend
	OnlineFriend row;
};
/// a request either way is one of the first group's, a blocked player nobody's; the offline ones' names only when open
void homeFriendLines( const std::vector<OnlineFriend> &rows, Bool offlineOpen, std::vector<HomeFriendLine> &lines );

/// every window of the panel from the menu board, where the master was fitted, to the home's
void homePlace( GameWindow *panel );
/// the page's own draw, before its panes: the dark under the columns and the figures, frame A, the title,
/// the server
void homeHead( Bool stage );
void homeTick( void );			///< once a pass of the home: strings not drawn lately go
void homeShutdown( void );	///< every string and cell

#endif // _ONLINE_HOME_H_

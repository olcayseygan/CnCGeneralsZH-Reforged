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

// FILE: OnlinePlay.h /////////////////////////////////////////////////////////////////////////////
//
// PLAY at the foot of every online page, with everything that stands around it (OnlinePlay.cpp): the side bar
// that picks a game, the search line, the opponent found and the match he starts, and RECONNECT while the server
// holds a seat in a match he dropped out of.  Its state is the player's and not a page's, so a search goes on from
// tab to tab.
//
// A page attaches to it with five calls:
//   init       onlinePlayAttach( page ), last, once the page's own windows stand
//   update     onlinePlayTick() on every pass the page is the shell's top and showing; and either the page reads
//              the peer queue itself through onlinePlayNext, which keeps the room's own from it, and hands
//              onlinePlayTake every response it has no case of its own for, or it calls onlinePlayPump() and reads
//              none of it
//   GWM_CHAR   Escape first goes to onlinePlayEscape(), which says whether it closed something
//   shutdown   onlinePlayDetach(), before the page's windows go
// The module makes its windows under the page's parent, so nothing of it is in a master (Tools/online_layout.py);
// a page keeps the room of PLAY free, and its right column ends at onlinePlayColumnFoot().  The chat line stands with
// it, at the place the page gives (OnlinePlayPage::chatAt); OnlineChat.h says how it gets another channel.
//
// A page's own key in PLAY's place (SIGN IN) is onlinePlaySetKey.  A key that starts or joins a game does it through
// onlinePlayStart, which asks first where that gives up the held seat or the room he sits in (OnlineRoom.h: it goes
// from tab to tab with him too, and PLAY reads ROOM meanwhile).  A page that loses something when it is left (a
// setup not saved) asks with onlinePlayAsk before it goes.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _ONLINE_PLAY_H_
#define _ONLINE_PLAY_H_

#include "Lib/BaseType.h"
#include "Common/UnicodeString.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/UIStyle.h"

class GameWindow;
class PeerResponse;
struct OnlineHeadRow;

struct OnlinePlayPage
{
	GameWindow *parent;												///< the page's own first window
	UIStyle::OnlineTab tab;
	Bool menuBoard;														///< the page still stands on the menu board, and PLAY's row with it (homeStandOn)
	void (*leave)( UIStyle::OnlineTab to );		///< the page's way to another tab, as its own tabs take it
	Bool (*busy)( void );											///< the page waits for an answer of its own: PLAY waits with it.  NULL for never
	Bool (*escape)( void );										///< one of SoloShell.h's: closes the innermost thing open over it, FALSE when nothing was
	void (*emptyLine)( void );								///< Enter on the chat line with nothing typed, or NULL
	Bool (*headRow)( OnlineHeadRow &row );		///< fills the row under the tabs (OnlineHead.h), FALSE to leave it to the tab.  NULL for never
	IRegion2D chat;														///< the chat line's place at 1080 (OnlineChat.h), empty for a page without it
	IRegion2D leaveKey;												///< LEAVE MATCH's place at 1080 left of RECONNECT, empty for over it.  The page hides
																						///< its own key there while OnlineGetRejoinable has a match

	OnlinePlayPage() : parent( NULL ), tab( UIStyle::ONLINE_TAB_NONE ), menuBoard( FALSE ), leave( NULL ), busy( NULL ), escape( NULL ), emptyLine( NULL ),
		headRow( NULL )
	{
		chatAt( 0, 0, 0, 0 );
		leaveKeyAt( 0, 0, 0, 0 );
	}
	void chatAt( Int left, Int top, Int right, Int bottom )
	{
		put( chat, left, top, right, bottom );
	}
	void leaveKeyAt( Int left, Int top, Int right, Int bottom )
	{
		put( leaveKey, left, top, right, bottom );
	}

private:
	static void put( IRegion2D &place, Int left, Int top, Int right, Int bottom )
	{
		place.lo.x = left;
		place.lo.y = top;
		place.hi.x = right;
		place.hi.y = bottom;
	}
};
void onlinePlayAttach( const OnlinePlayPage &page );
void onlinePlayTick( void );
Bool onlinePlayNext( PeerResponse &resp );		///< the next response that is not the room's.  FALSE: none, or a match loads
Bool onlinePlayTake( const PeerResponse &resp );		///< TRUE: it was the module's, and the page reads no more this pass
void onlinePlayTakeDisconnect( const PeerResponse &resp );		///< the connection's end: its box, and off to the home
void onlinePlayPump( Bool (*pageTakes)( const PeerResponse &resp ) = NULL );		///< the page first gets what is not the room's, and says whether it was its own
Bool onlinePlayEscape( void );
void onlinePlayDetach( void );

/// the bar's rows, top to bottom
enum OnlinePlayMode { ONLINE_PLAY_CUSTOM, ONLINE_PLAY_MISSIONS, ONLINE_PLAY_COMPUTER, ONLINE_PLAY_RANKED, ONLINE_PLAY_MODES };
/// the bar opens on that game at the page's next pass, or the one after it; start presses PLAY as well
void onlinePlayOpen( OnlinePlayMode mode, Bool start );

/// a key of the page's in PLAY's place, with a second line under its words
struct OnlinePlayKey
{
	UnicodeString words, line;
	Bool live;
	HomePress press;
};
void onlinePlaySetKey( const OnlinePlayKey *key );		///< NULL gives PLAY back; attaching does too

/// a question in the middle of the screen over everything: the red key goes through with it, the lit one stays.
/// Escape, or a click beside the box, is neither
struct OnlinePlayQuestion
{
	UnicodeString title, text, aside;		///< the aside stands grey under the text, or is empty
	UnicodeString go, stay;
	HomePress pressGo, pressStay;				///< the box is down before either runs; NULL does nothing more
	Int index;													///< what they are pressed with

	OnlinePlayQuestion() : pressGo( NULL ), pressStay( NULL ), index( 0 ) {}
};
void onlinePlayAsk( const OnlinePlayQuestion &question );
/// go at once, or when the player gave up the seat held for him or his room
void onlinePlayStart( HomePress go, Int index );
/// the same for what only his room stands in the way of
void onlinePlayLeaveRoom( HomePress go, Int index );
/// the seconds he may still stay away before a ranked match is the opponent's (ConnectionManager's FORFEIT_FRAMES),
/// -1 where nobody counts them
enum { ONLINE_SEAT_HELD_SECONDS = 5 * 60 };
Int onlinePlaySeatLeft( const OnlineRejoinable &seat );
UnicodeString onlinePlaySeatKind( const OnlineRejoinable &seat );		///< Quick Match, Co-op Mission or Custom game
UnicodeString onlinePlaySeatMap( const OnlineRejoinable &seat );		///< its map's or mission's name, empty where the server names none

/// where a page's right column ends at 1080: over PLAY, or over the search line while one runs
Int onlinePlayColumnFoot( void );

/// the running search in one line, empty without one
UnicodeString onlinePlaySearch( void );
/// a room or a party takes the player: whatever he searched for is over
void onlinePlayEndSearch( void );

/// a match is asked for or about to load: nothing else on the page may start
Bool onlinePlayWaiting( void );
/// that, or the page itself waits for an answer (OnlinePlayPage::busy)
Bool onlinePlayBusy( void );
/// the room's match loads, or did not after all
void onlinePlayLaunching( Bool launching );
/// the army picked for Quick Match and the computer: a player template, or PLAYERTEMPLATE_RANDOM
Int onlinePlayArmy( void );
/// Play vs AI asked for as its key asks, for the scripts
void onlinePlayComputer( void );
/// the connection went: whatever was asked for or searched is over
void onlinePlayCutOff( void );
/// while a match plays, the queue read for a lost connection alone.  The home's update calls it, which is under
/// whatever page the match began on
void onlinePlayWatchMatch( void );

#endif // _ONLINE_PLAY_H_

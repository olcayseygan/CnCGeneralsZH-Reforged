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
// that picks a game, the search line, the opponent found and the match he starts.  Its state is the player's and
// not a page's, so a search goes on from tab to tab.
//
// A page attaches to it with five calls:
//   init       onlinePlayAttach( page ), last, once the page's own windows stand
//   update     onlinePlayTick() on every pass the page is the shell's top and showing; and either the page reads
//              the peer queue itself and hands onlinePlayTake every response it has no case of its own for, or it
//              calls onlinePlayPump() and reads none of it
//   GWM_CHAR   Escape first goes to onlinePlayEscape(), which says whether it closed something
//   shutdown   onlinePlayDetach(), before the page's windows go
// The module makes its windows under the page's parent, so nothing of it is in a master (Tools/online_layout.py);
// a page keeps the room of PLAY free, and its right column ends at onlinePlayColumnFoot().
//
// A page's own key in PLAY's place (SIGN IN, READY, START) is onlinePlaySetKey.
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

struct OnlinePlayPage
{
	GameWindow *parent;												///< the page's own first window
	UIStyle::OnlineTab tab;
	Bool menuBoard;														///< the page still stands on the menu board, and PLAY's row with it (homeStandOn)
	void (*leave)( UIStyle::OnlineTab to );		///< the page's way to another tab, as its own tabs take it
	Bool (*busy)( void );											///< the page waits for an answer of its own: PLAY waits with it.  NULL for never

	OnlinePlayPage() : parent( NULL ), tab( UIStyle::ONLINE_TAB_NONE ), menuBoard( FALSE ), leave( NULL ), busy( NULL ) {}
};
void onlinePlayAttach( const OnlinePlayPage &page );
void onlinePlayTick( void );
Bool onlinePlayTake( const PeerResponse &resp );		///< TRUE: it was the module's, and the page reads no more this pass
void onlinePlayPump( void );
Bool onlinePlayEscape( void );
void onlinePlayDetach( void );

/// the bar's rows, top to bottom
enum OnlinePlayMode { ONLINE_PLAY_CUSTOM, ONLINE_PLAY_MISSIONS, ONLINE_PLAY_COMPUTER, ONLINE_PLAY_RANKED, ONLINE_PLAY_MODES };
/// the bar opens on that game at the page's next pass, or the one after it; start presses PLAY as well
void onlinePlayOpen( OnlinePlayMode mode, Bool start );
/// the missions' row was pressed: the home, which has the picker, opens it.  Asking clears it
Bool onlinePlayMissionsAsked( void );

/// a key of the page's in PLAY's place, with a second line under its words
struct OnlinePlayKey
{
	UnicodeString words, line;
	Bool live;
	HomePress press;
};
void onlinePlaySetKey( const OnlinePlayKey *key );		///< NULL gives PLAY back; attaching does too

/// where a page's right column ends at 1080: over PLAY, or over the search line while one runs
Int onlinePlayColumnFoot( void );

/// the running search in one line, empty without one
UnicodeString onlinePlaySearch( void );

/// a match is asked for or about to load: nothing else on the page may start
Bool onlinePlayWaiting( void );
/// the army picked for Quick Match and the computer: a player template, or PLAYERTEMPLATE_RANDOM
Int onlinePlayArmy( void );
/// Play vs AI asked for as its key asks, for the scripts
void onlinePlayComputer( void );
/// the connection went: whatever was asked for or searched is over
void onlinePlayCutOff( void );
/// while a Quick Match plays, the queue read for a lost connection alone.  The home's update calls it, which is
/// under whatever page the match began on
void onlinePlayWatchMatch( void );

#endif // _ONLINE_PLAY_H_

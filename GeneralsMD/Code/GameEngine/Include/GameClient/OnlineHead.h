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

// FILE: OnlineHead.h /////////////////////////////////////////////////////////////////////////////
//
// The bar over every online page and every page of the offline game (OnlineHead.cpp): the settings, the way back and
// forward, the emblem, the tabs, the account and the power menu, and under them a row with the open tab's own pages.
// It lies on the home's board whatever board its page is on, so it is as wide as the screen, and it stands over a side
// bar too, so all of it is always in reach.  OnlinePlay.cpp attaches, ticks and detaches it with the page's PLAY,
// SoloShell.cpp on the offline game's own; the masters' own tabs stay as hidden windows, whose enabled state says
// which tab may be pressed.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _ONLINE_HEAD_H_
#define _ONLINE_HEAD_H_

#include <vector>

#include "Lib/BaseType.h"
#include "Common/UnicodeString.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/UIStyle.h"

struct OnlinePlayPage;

/// words in the row under the tabs that answer a press
struct OnlineHeadLink
{
	UnicodeString words;
	HomePress press;
	Int index;
	Bool isOpen;

	OnlineHeadLink() : press( NULL ), index( 0 ), isOpen( FALSE ) {}
	OnlineHeadLink( const UnicodeString &say, HomePress pressed, Int pressedIndex, Bool open )
		: words( say ), press( pressed ), index( pressedIndex ), isOpen( open ) {}
};
/// what a page puts in that row in place of its tab's pages (OnlinePlayPage::headRow)
struct OnlineHeadRow
{
	std::vector<OnlineHeadLink> links;
	OnlineHeadLink before, after;			///< at the row's two ends, what stands before and after the thing shown; empty words for none
};

/** The pages he was on, for the back and forward keys.  The one before or after the page he is on is a step to it
	* however he took it, any other page ends what lay ahead, and the other game's pages start a trail of their own. */
class HeadTrail
{
public:
	HeadTrail() : m_at( 0 ) {}
	void visit( UIStyle::OnlineTab tab );
	UIStyle::OnlineTab getBefore( void ) const;		///< ONLINE_TAB_NONE without one
	UIStyle::OnlineTab getAfter( void ) const;

private:
	std::vector<UIStyle::OnlineTab> m_visited;
	size_t m_at;
};

void onlineHeadAttach( const OnlinePlayPage &page );
void onlineHeadTick( Bool isOverBar );
void onlineHeadDetach( void );
Bool onlineHeadEscape( void );									///< closes the power menu; FALSE when it was not open
/// a tab pressed from a page's own part, one with no place in the row too: nothing while a match is asked for.  FALSE
/// where no page is up
Bool onlineHeadPress( UIStyle::OnlineTab tab );
/// signed out: every tab but the home's asks for the sign-in, until the next page
void onlineHeadSignIn( HomePress press );

#endif // _ONLINE_HEAD_H_

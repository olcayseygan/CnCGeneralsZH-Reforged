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

// FILE: SoloShell.cpp ////////////////////////////////////////////////////////////////////////////
//
// What the offline game's six pages share.  See SoloShell.h.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/NameKeyGenerator.h"
#include "GameClient/Display.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/NameBox.h"
#include "GameClient/OnlineHead.h"
#include "GameClient/OnlinePlay.h"
#include "GameClient/Shell.h"
#include "GameClient/SoloShell.h"
#include "GameClient/WindowLayout.h"

static SoloPage s_solo;
static GameWindow *s_parent = NULL, *s_pane = NULL;
static const char *s_nextScreen = NULL;

/// the page stands among the online ones, with PLAY and the chat line on it
static Bool isOnline( void )
{
	return s_solo.tab < UIStyle::SOLO_TAB_HOME;
}

static void leaveTo( UIStyle::OnlineTab tab )
{
	const char *screen = UIStyle::onlineTabScreen( tab );
	if (s_solo.tab == UIStyle::SOLO_TAB_HOME)
	{
		TheShell->push( screen );
		return;
	}
	s_nextScreen = screen;
	TheShell->pop();
}

static Bool escapeNothing( void )
{
	return FALSE;
}

GameWindow *soloOpen( WindowLayout *layout, const SoloPage &page )
{
	s_solo = page;
	if (s_solo.escape == NULL)
		s_solo.escape = escapeNothing;
	s_nextScreen = NULL;
	TheShell->showShellMap( TRUE );

	AsciiString name;
	name.format( "%s:%s", page.master, page.parent );
	s_parent = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( name ) );
	UIStyle::onlinePageInit( s_parent, page.master, page.tab );
	name.format( "%s:Page", page.master );
	s_pane = homeMakePane( s_parent, name.str(), page.system, page.draw, page.wheel );
	s_pane->winSetPosition( 0, 0 );
	s_pane->winSetSize( TheDisplay->getWidth(), TheDisplay->getHeight() );

	OnlinePlayPage head;
	head.parent = s_parent;
	head.tab = page.tab;
	head.menuBoard = page.tab != UIStyle::SOLO_TAB_HOME;
	head.leave = leaveTo;
	head.busy = page.busy;
	head.escape = s_solo.escape;
	head.headRow = page.headRow;
	if (isOnline())
	{
		head.chatAt( 440, 980, 1410, 1028 );
		onlinePlayAttach( head );
	}
	else
		onlineHeadAttach( head );

	layout->hide( FALSE );
	TheWindowManager->winSetFocus( s_parent );
	return s_pane;
}

Bool soloTick( WindowLayout *layout, Bool isOverBar )
{
	if (TheShell->top() != layout || layout->isHidden() || s_parent == NULL)
		return FALSE;
	if (isOnline())
	{
		onlinePlayTick();
		if (TheShell->isAnimFinished())
			onlinePlayPump();
		return s_parent != NULL;		// a lost connection took the page down
	}
	onlineHeadTick( isOverBar );
	homeTick();
	return TRUE;
}

void soloClose( WindowLayout *layout )
{
	nameBoxClose();
	if (isOnline())
		onlinePlayDetach();
	else
		onlineHeadDetach();
	UIStyle::onlinePageShutdown( s_parent );
	homeShutdown();
	TheWindowManager->winDestroy( s_pane );		// the home's layout outlives a page over it, and any a match
	s_parent = s_pane = NULL;
	layout->hide( TRUE );

	// the next tab goes over the home this uncovers
	const char *next = s_nextScreen;
	s_nextScreen = NULL;
	TheShell->shutdownComplete( layout, next != NULL );
	if (next)
		TheShell->push( next );
}

void soloGo( UIStyle::OnlineTab tab )
{
	onlineHeadPress( tab );
}

GameWindow *soloParent( void )
{
	return s_parent;
}

WindowMsgHandledType SoloPageInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	if (msg != GWM_CHAR || mData1 != KEY_ESC)
		return MSG_IGNORED;
	if (BitTest( mData2, KEY_STATE_UP ) && !( isOnline() ? onlinePlayEscape() : onlineHeadEscape() ) && !s_solo.escape())
		soloGo( isOnline() ? UIStyle::ONLINE_TAB_HOME : UIStyle::SOLO_TAB_HOME );		// on the home that is its own tab, and nothing
	return MSG_HANDLED;
}

WindowMsgHandledType SoloPageSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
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

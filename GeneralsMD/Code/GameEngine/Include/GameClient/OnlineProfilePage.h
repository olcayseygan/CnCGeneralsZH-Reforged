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

// FILE: OnlineProfilePage.h //////////////////////////////////////////////////////////////////////
//
// A player's page in its sections (OnlineProfilePage.cpp), drawn for WOLProfileScreen.cpp, which has the page's window,
// its tabs, the unit on its stage and the box that changes a name.  Every length is one of the 1920x1080 drawing's.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _ONLINE_PROFILE_PAGE_H_
#define _ONLINE_PROFILE_PAGE_H_

#include "Lib/BaseType.h"
#include "GameClient/OnlineHome.h"
#include "GameNetwork/Online/OnlineProfile.h"

class ThingTemplate;

/// the words with figures in them, and the sizes, of the pages drawn on an OnlineBoard
namespace OnlineWords
{
	enum { TEXT_NAME = 26, TEXT_FIGURE = UIStyle::MENU_TEXT_ROW_FIGURE, TEXT_KEY = UIStyle::MENU_TEXT_KEY, TEXT_BODY = UIStyle::MENU_TEXT_BODY,
		TEXT_HINT = UIStyle::MENU_TEXT_HINT, TEXT_LABEL = UIStyle::MENU_TEXT_LABEL, TEXT_TITLE = UIStyle::MENU_TEXT_TITLE };
	const Color BLACK = GameMakeColor( 0, 0, 0, 255 );

	UnicodeString say( const char *label );											///< a literal's words; on a phone its "<label>_Phone", where one is written
	UnicodeString sayNumber( const char *label, Int number );
	UnicodeString sayCount( const char *label, Int count );		///< "<label>One" for one
	UnicodeString sayPair( const char *label, Int first, Int second );
	UnicodeString number( Int value );
	UnicodeString gain( Int value );													///< "+10"
}

/// where a page's drawing goes on the screen, and the pieces its blocks are made of
struct OnlineBoard
{
	GameWindow *pane;
	IRegion2D zero;			///< its top left is the drawing's 0, 0
	IRegion2D sight;		///< a phone shows a part of the page: a block that is not whole in it is not drawn

	IRegion2D at( Real left, Real top, Real right, Real bottom ) const { return homeIn( zero, left, top, right, bottom ); }
	Bool shows( Real left, Real top, Real right, Real bottom ) const;
	/// a card, FALSE for one out of sight
	Bool block( Real left, Real top, Real right, Real bottom ) const;
	/// these answer how wide the words stand; room shortens them, 0 for all there is
	Real words( Real x, Real middle, const UnicodeString &text, Int size, Color color = UIStyle::INK, Bool bold = FALSE,
		HomeAlign align = HOME_LEFT, Real room = 0.0f ) const;
	Real name( Real x, Real middle, const AsciiString &nick, Int size, Bool bold, HomeAlign align, Real room, Int smallest = 0,
		UnicodeString *lostTag = NULL ) const;
	/// a name of one's own in the largest size it fits, cut with an ellipsis when none does
	void title( Real x, Real middle, const UnicodeString &text, Real room, Int largest = UIStyle::MENU_TEXT_TITLE, Color color = UIStyle::INK ) const;
	Real capitals( Real x, Real middle, const UnicodeString &text, Color color = UIStyle::MUTED, HomeAlign align = HOME_LEFT, Real room = 0.0f ) const;
	Real head( Real x, Real middle, const char *label, Real room = 0.0f ) const;		///< a block's name
	void across( Real left, Real top, Real right, Color color = UIStyle::FRAME ) const;		///< a hairline
	void down( Real x, Real top, Real bottom ) const;
	/// light under 1 for one he does not have
	void picture( const Image *image, Real left, Real top, Real right, Real bottom, Real light = 1.0f, Color edge = UIStyle::FRAME,
		Bool isThick = FALSE ) const;
	void bar( Real left, Real right, Real top, Int part, Int whole, Real tall = 6.0f ) const;
	void chevron( Real right, Real middle ) const;		///< the block opens a page of its own
	void tick( Real right, Real top ) const;
	void medal( const AsciiString &name, Real centre, Real top, Real size, Bool isHeld ) const;
};

enum OnlineProfileSection
{
	PROFILE_SECTION_PROFILE,
	PROFILE_SECTION_STATS,
	PROFILE_SECTION_MATES,
	PROFILE_SECTION_TROPHIES,
	PROFILE_SECTION_CLAN,					///< OnlineClanPage.h's, last: an older server has no clans
	PROFILE_SECTIONS
};

struct OnlineProfileView
{
	OnlineBoard board;
	Real foot;																///< where the open section ends
	Int id;
	AsciiString nick;
	Bool isMine;
	OnlineAsk asked;
	OnlineProfile page;												///< the last answer, empty before the first
	OnlinePlayerInfo card;
	std::vector<OnlineProfileUnit> units;			///< his most built
	Int unit;																	///< the one of them on the stage, -1 for none
	Int first;																///< how far a phone's page or a list stands turned
	OnlineHistoryMode table;									///< what the statistics' tables count
	Bool historyAsked[ ONLINE_HISTORY_AI + 1 ];
};

/// one section between x 60 and 1240 from y 176 on, and how far it can be turned
void onlineProfileDraw( OnlineProfileView &view, OnlineProfileSection section );
Int onlineProfileMostTurned( const OnlineProfileView &view, OnlineProfileSection section );
/// under the unit: its name and figures, the three he builds most, and what may be done from here
void onlineProfileUnit( OnlineProfileView &view );
/// whose page it is, over a section without his card
void onlineProfileWhose( const OnlineProfileView &view, const OnlineBoard &board, Real left, Real top );

/// WOLProfileScreen.cpp's, for what a section has pressed
void onlineProfileOpenSection( Int section );
void onlineProfileRename( Int );
void onlineProfileShowUnit( Int index );
void onlineProfileChangeUnit( Int );
/// "China", for a unit any of its armies builds
UnicodeString onlineUnitArmyName( const ThingTemplate *thing );
/// what he calls that one of his units, empty without a name: the server never hears it
UnicodeString onlineProfileUnitName( const AsciiString &unit );
/// the name may be changed now: in no room, search or match
Bool onlineProfileMayRename( void );

#endif // _ONLINE_PROFILE_PAGE_H_

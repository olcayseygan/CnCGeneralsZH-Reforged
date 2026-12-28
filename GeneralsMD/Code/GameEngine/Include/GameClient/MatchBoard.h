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
// FILE: MatchBoard.h /////////////////////////////////////////////////////////////////////////////
//
// The board a match loads behind: the map on its table or the mode's picture, two doors that shut on it with a team
// each (a slab a team from three on), VS, and everyone's load on his own card until all are ready.  Where things stand
// and when is MatchBoardLayout.h's; LoadScreen.cpp gathers the match and keeps the percentages, MatchOpening.cpp takes
// the finished board and opens its doors on the match.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _MATCH_BOARD_H_
#define _MATCH_BOARD_H_

#include <vector>

#include "Common/AsciiString.h"
#include "Common/UnicodeString.h"
#include "GameClient/BoardPaint.h"
#include "GameClient/MatchBoardLayout.h"
#include "GameClient/UIStyle.h"

class Image;

struct MatchBoardPlayer
{
	UnicodeString name;
	UnicodeString army;
	UnicodeString level;							///< a computer's, in the place of a load bar
	AsciiString general;							///< the game's own army, whose general stands for him; empty for a mod's and for one kept hidden
	UIStyle::ArmyPicture picture;			///< a mod army's own
	Color color;
	Int team;
	Int percent;											///< of his load; a computer's is 100 from the start
	Bool isLocal, isComputer;
	Bool hasStart;										///< his start spot may be shown
	Coord2D start;										///< on the map, 0 to 1 from its left and from its top
};

struct MatchBoardFigure
{
	UnicodeString value, label;
	Bool isDanger;
};

struct MatchBoardMatch
{
	std::vector< MatchBoardPlayer > players;
	std::vector< UnicodeString > teamWords;		///< "TEAM 1"
	std::vector< Color > teamColors;
	Bool isFreeForAll;
	MatchBoardKind kind;
	AsciiString mode;									///< of its pictures, "Koth"; empty for a classic match
	UnicodeString modeFact;
	std::vector< MatchBoardFigure > figures;	///< what decides the mode
	UnicodeString title;							///< the map's name; the mode's on a map without one
	UnicodeString subtitle;
	const Image *map;									///< NULL for a map nobody may see yet
	Real mapAspect;										///< its width over its height
	Bool hasStage;										///< the favourite units' 3D stage can take over from a long wait
};

class MatchBoard
{
public:
	explicit MatchBoard( const MatchBoardMatch &match );

	void setPercent( Int player, Int percent );
	/// the foot's words and how full its bar stands, 0 to 1
	void setFoot( const UnicodeString &tip, const UnicodeString &label, Real share );
	void everyoneIsReady( void );
	/// a picture is drawn, seconds after the last one
	void advance( Real seconds );

	Bool isSettled( void ) const { return m_clock >= MATCH_BOARD_SETTLED; }
	/// everyone has been ready for as long as the board shows it: the match may start
	Bool isDone( void ) const;
	/// the 3D stage is to be drawn before the board is
	Bool isStageSeen( void ) const { return m_stageAt >= 0.0f && gap() > 0.0f; }
	/// the board over what is behind it
	void draw( void );
	/// its doors that far apart and nothing else of it, over the match
	void drawDoors( Real gap );

	const MatchBoardMatch &match( void ) const { return m_match; }

private:
	struct Card;

	Real gap( void ) const;
	Real everyoneReadyAt( void ) const;
	void cues( Real before );
	void drawTeams( void );
	void drawTeamsBetween( Real gap, Bool isSteel );
	void drawSky( void );
	void drawShade( Real strength, Real from );
	void drawBust( Int spot );
	void drawPlate( Int spot );
	void drawFlagPeople( Int spot );
	void drawCard( Int spot, Real turn );
	void cardPicture( const Card &card );
	void cardLayer( const Card &card, const Image *image, const BoardShape &shape, Display::DrawImageMode mode = Display::DRAW_IMAGE_ALPHA );
	void drawVersus( void );
	void drawLetters( Real u, Real y, Real apart, Real size, Real at, Real later );
	void drawModeHeading( void );
	void drawHeads( void );
	void drawReadyCount( Real x, Real baseline, Int size, const std::vector< Int > &players, HomeAlign align );
	void drawChip( void );
	void drawTable( void );
	void drawStartSpot( Int player, const Coord2D &foot, Real since );
	void drawCover( void );
	void drawFoot( void );
	void drawSparks( Real x, Real y, Real since, Int count, Real reach );
	Real turnOf( Int spot ) const;
	Color sideColor( const MatchBoardSpot &spot ) const;
	BoardShape half( Int side ) const;
	Bool isMany( void ) const { return m_teams.size() > 2; }

	MatchBoardMatch m_match;
	std::vector< MatchBoardSpot > m_spots;
	std::vector< std::vector< Int > > m_teams;	///< each block's players, left to right
	std::vector< Real > m_doneAt;								///< when each player's load ended, negative before
	BoardPaint m_paint;
	Bool m_hasCards;
	Real m_clock;
	Real m_stageAt;							///< the doors began to open on the 3D stage; negative while they have not
	Real m_readyAt;							///< everyone was ready; negative before
	Real m_gapAtReady;
	UnicodeString m_tip, m_label;
	Real m_share;
};

/// the picture of that name in the game's language, in every language's own else
const Image *MatchBoard_wordPicture( const char *name, Bool isFlash );

#endif // _MATCH_BOARD_H_

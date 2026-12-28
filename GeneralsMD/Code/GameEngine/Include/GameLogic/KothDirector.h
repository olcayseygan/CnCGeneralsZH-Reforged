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

// FILE: KothDirector.h ///////////////////////////////////////////////////////////////////////////
//
// King of the Hill (the owner, 2026-12-07): a classic match on a map the random map generator's koth
// style wrote ("-randommap <seed> <players> [size] koth"), a round field with one hill in the middle and a
// tech building on its top.  The director switches itself on when the map carries the Koth_Centre waypoint
// and the KothHill building; every other game never sees it.
//
// The building is captured the usual way (any infantry with the capture ability) and cannot be destroyed or
// shot at.  Whoever owns it scores a point every second of the match clock, to his team: a team is the
// players allied with each other, a player alone a team of one.  The first team to the room's target wins
// and every other seat is put out.  With a time limit, at time out the team ahead wins; a tie plays on, and
// the first point that breaks it ends the match.  Every other rule is the classic game's, base and economy
// alike.  The skirmish AI is sent: every KOTH_PUSH_SECONDS its idle army goes for the hill, or guards it
// while its team holds it (the capture itself is AIPlayer::doCapture's, which this mode points at the hill).
//
// The hilltop lies open to every player from the first frame, no fog on it whoever holds it (the owner,
// 2026-12-22), and the KothFlag objects at the top of the ways up fly the holder's colour, plain while
// nobody holds it.
//
// Pure logic state, fed only by the map, the room's options every machine agreed on and the frame.  Nothing
// here reads the client.
//
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __KOTHDIRECTOR_H_
#define __KOTHDIRECTOR_H_

#include "Common/GameCommon.h"
#include "Common/GameType.h"
#include "Common/Snapshot.h"

class Object;
class Player;
class GameInfo;

enum
{
	KOTH_TARGET_ROOM = 1000,		///< points a room opens on (KS= in the options string, written only off it)
	KOTH_MINUTES_ROOM = 0,			///< and its time limit in minutes, 0 none (KM=)
	KOTH_CHOICES = 4,						///< the room's picks of each
	KOTH_PUSH_SECONDS = 15,			///< match-clock seconds between two looks at a computer seat's idle army
	KOTH_PUSH_LEAST = 4,				///< idle army units a computer seat sends at once at the least
	KOTH_LOG_SECONDS = 30,			///< between two HEADLESS KOTH status lines
	KOTH_BOARD_TOP = 3,					///< teams a scoreboard always shows; the viewer's own makes a fourth below them
	KOTH_OPEN_RADIUS = 300,			///< world units round the tower no player has fog on: the widest crown and the brow of the ways up
};

/// the room's picks: points to win, and the time limit in minutes (0 for none)
extern const Int Koth_targets[ KOTH_CHOICES ];
extern const Int Koth_minutes[ KOTH_CHOICES ];
/// a value off the lists reads as the room's default
extern Int Koth_clampTarget( Int points );
extern Int Koth_clampMinutes( Int minutes );
/// the index of a value in its list, the default's for one off it
extern Int Koth_targetIndex( Int points );
extern Int Koth_minutesIndex( Int minutes );
/** The team that wins at time out among `count` team scores: the one alone at the top, or -1 when two or
	* more share it (the match plays on; the next point breaks the tie). */
extern Int Koth_leaderAtTimeOut( const Int scores[], Int count );
/** A mode scoreboard's lines (King of the Hill's and Deathmatch's): the indices of the KOTH_BOARD_TOP best of
	* `count` team scores, highest first and a tie in the order given, then `own` (the viewer's team, -1 for none)
	* when it is not among them, so the board is the top three or those and the viewer's line.  How many. */
extern Int Koth_boardRows( const Int scores[], Int count, Int own, Int rows[] );
/// a team's place on the board: one more than the teams ahead of it, so a tie shares a place
extern Int Koth_boardPlace( const Int scores[], Int count, Int team );
/** The score modes' teams (King of the Hill's and Deathmatch's): a seat is a playable side that is not watching, and
	* a seat's team is the lowest index among the seats allied with it both ways, itself included; -1 for no seat. */
extern Bool Koth_isSeat( const Player *player );
extern Int Koth_teamOf( Int playerIndex );
/** What a game plays: its KS and KM on a King of the Hill map (IsKothMap, by name), the defaults on any other.
	* The options string writes them through these and the director reads them through these. */
extern Int Koth_targetOfGame( const GameInfo *game );
extern Int Koth_minutesOfGame( const GameInfo *game );

class KothDirector : public Snapshot
{
public:
	KothDirector( void );

	void reset( void );
	/// Called once the map's objects are in: on when the map carries Koth_Centre and its KothHill building.
	void newMap( Bool loadingSaveGame );
	Bool isActive( void ) const { return m_active; }
	void update( void );

	/// the hill's building, NULL off the mode or once it is gone
	Object *getHill( void ) const;
	Int getTarget( void ) const { return m_target; }
	Int getMinutes( void ) const { return m_minutes; }
	Bool isOver( void ) const { return m_winner >= 0; }
	/// the player index that holds the hill, -1 for nobody
	Int getHolder( void ) const { return m_holder; }
	/// the team that won: its first player's index; -1 while the match runs
	Int getWinner( void ) const { return m_winner; }
	/// the frame the time runs out, 0 without a limit
	UnsignedInt getEndFrame( void ) const { return m_minutes > 0 ? (UnsignedInt)m_minutes * 60u * LOGICFRAMES_PER_SECOND : 0; }

	/// a player's team: the lowest index among the seats allied with him both ways, himself included; -1 for no seat
	Int teamOf( Int playerIndex ) const;
	/// the points a player scored while he held the hill
	Int playerScore( Int playerIndex ) const { return m_score[ playerIndex ]; }
	/// the points a team has, every member's summed (teamOf's index)
	Int teamScore( Int team ) const;
	/// the teams playing, in player order, their indices into `teams`; how many
	Int teams( Int teams[ MAX_PLAYER_COUNT ] ) const;

protected:
	virtual void crc( Xfer *xfer );
	virtual void xfer( Xfer *xfer );
	virtual void loadPostProcess( void ) { }

private:
	void finish( Int team, UnsignedInt now, const char *why );
	void pushComputers( UnsignedInt now );
	void paintFlags( const Player *holder ) const;

	// from the map, on every newMap; not saved
	Bool m_active;

	// saved
	ObjectID m_hillID;
	Int m_target;
	Int m_minutes;
	Int m_holder;
	Int m_winner;
	Int m_score[ MAX_PLAYER_COUNT ];		///< the points each player scored while he held it
	Int m_captures;
};

extern KothDirector *TheKothDirector;

#endif // __KOTHDIRECTOR_H_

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

// FILE: DeathmatchDirector.h /////////////////////////////////////////////////////////////////////
//
// Deathmatch (the owner, 2026-12-07): a classic match on any map, classic or generated, where every enemy
// infantry, vehicle or aircraft killed is a point to the killer's team.  Buildings score nothing, nor does a
// kill of one's own or an ally's.  A team is the seats allied both ways (Koth_teamOf), a lone seat a team of
// one.  The first team to the room's target wins and every other seat is put out; with a time limit, at time
// out the team alone at the top wins and a tie plays on to the next kill.  Normal elimination still ends the
// match.  Unlike King of the Hill the room turns it on, not the map: DM=<target> in the options string, absent
// for every other game, and DL=<minutes> beside it.
//
// Pure logic state, fed only by the options every machine agreed on, the kills and the frame.  Nothing here
// reads the client.
//
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __DEATHMATCHDIRECTOR_H_
#define __DEATHMATCHDIRECTOR_H_

#include "Common/GameCommon.h"
#include "Common/GameType.h"
#include "Common/Snapshot.h"

class Object;
class GameInfo;

enum
{
	DEATHMATCH_TARGET_ROOM = 500,		///< kills a Deathmatch room opens on
	DEATHMATCH_MINUTES_ROOM = 0,		///< and its time limit in minutes, 0 none
	DEATHMATCH_CHOICES = 4,					///< the room's picks of each
	DEATHMATCH_LOG_SECONDS = 30,		///< between two HEADLESS DEATHMATCH status lines
};

/// the room's picks: kills to win, and the time limit in minutes (0 for none)
extern const Int Deathmatch_targets[ DEATHMATCH_CHOICES ];
extern const Int Deathmatch_minutes[ DEATHMATCH_CHOICES ];
/// a value off the lists reads as the room's default
extern Int Deathmatch_clampTarget( Int kills );
extern Int Deathmatch_clampMinutes( Int minutes );
/// the index of a value in its list, the default's for one off it
extern Int Deathmatch_targetIndex( Int kills );
extern Int Deathmatch_minutesIndex( Int minutes );
/// what a game plays: its target, 0 for a game that is not a Deathmatch, and its time limit
extern Int Deathmatch_targetOfGame( const GameInfo *game );
extern Int Deathmatch_minutesOfGame( const GameInfo *game );
/// a kill that scores: the victim an enemy's infantry, vehicle or aircraft, never a building
extern Bool Deathmatch_scores( const Object *killer, const Object *victim );

class DeathmatchDirector : public Snapshot
{
public:
	DeathmatchDirector( void );

	void reset( void );
	/// Called once the map's objects are in: on when the game's options carry a Deathmatch target.
	void newMap( Bool loadingSaveGame );
	Bool isActive( void ) const { return m_active; }
	void update( void );
	/// Object::scoreTheKill's word that `killer` killed `victim`, an enemy
	void onKill( const Object *killer, const Object *victim );

	Int getTarget( void ) const { return m_target; }
	Bool isOver( void ) const { return m_winner >= 0; }
	/// the frame the time runs out, 0 without a limit
	UnsignedInt getEndFrame( void ) const { return m_minutes > 0 ? (UnsignedInt)m_minutes * 60u * LOGICFRAMES_PER_SECOND : 0; }
	/// the kills a team has, every member's summed (Koth_teamOf's index)
	Int teamScore( Int team ) const;
	/// the teams playing, in player order, their indices into `teams`; how many
	Int teams( Int teams[ MAX_PLAYER_COUNT ] ) const;

protected:
	virtual void crc( Xfer *xfer );
	virtual void xfer( Xfer *xfer );
	virtual void loadPostProcess( void ) { }

private:
	void finish( Int team, UnsignedInt now, const char *why );
	/// the team alone at the top once the time is out wins
	void checkTimeOut( UnsignedInt now );

	// saved
	Bool m_active;
	Int m_target;
	Int m_minutes;
	Int m_winner;
	Int m_score[ MAX_PLAYER_COUNT ];		///< the scoring kills each player made
};

extern DeathmatchDirector *TheDeathmatchDirector;

#endif // __DEATHMATCHDIRECTOR_H_

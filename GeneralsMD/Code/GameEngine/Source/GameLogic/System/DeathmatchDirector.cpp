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

// FILE: DeathmatchDirector.cpp ///////////////////////////////////////////////////////////////////
// Deathmatch: a point a kill of an enemy unit (DeathmatchDirector.h).
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Xfer.h"
#include "GameLogic/ApocalypseDirector.h"
#include "GameLogic/AodDirector.h"
#include "GameLogic/DeathmatchDirector.h"
#include "GameLogic/DirectStrikeDirector.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/KothDirector.h"
#include "GameLogic/Object.h"
#include "GameNetwork/GameInfo.h"

static DeathmatchDirector theDeathmatchDirector;
DeathmatchDirector *TheDeathmatchDirector = &theDeathmatchDirector;

const Int Deathmatch_targets[ DEATHMATCH_CHOICES ] = { 200, 500, 1000, 2000 };
const Int Deathmatch_minutes[ DEATHMATCH_CHOICES ] = { 0, 30, 60, 90 };

Int Deathmatch_targetIndex( Int kills )
{
	for( Int i = 0; i < DEATHMATCH_CHOICES; ++i )
		if( Deathmatch_targets[ i ] == kills )
			return i;
	return Deathmatch_targetIndex( DEATHMATCH_TARGET_ROOM );
}

Int Deathmatch_minutesIndex( Int minutes )
{
	for( Int i = 0; i < DEATHMATCH_CHOICES; ++i )
		if( Deathmatch_minutes[ i ] == minutes )
			return i;
	return Deathmatch_minutesIndex( DEATHMATCH_MINUTES_ROOM );
}

Int Deathmatch_clampTarget( Int kills )
{
	return Deathmatch_targets[ Deathmatch_targetIndex( kills ) ];
}

Int Deathmatch_clampMinutes( Int minutes )
{
	return Deathmatch_minutes[ Deathmatch_minutesIndex( minutes ) ];
}

Int Deathmatch_targetOfGame( const GameInfo *game )
{
	return game != NULL && game->getDeathmatchTarget() > 0 ? Deathmatch_clampTarget( game->getDeathmatchTarget() ) : 0;
}

Int Deathmatch_minutesOfGame( const GameInfo *game )
{
	return Deathmatch_targetOfGame( game ) > 0 ? Deathmatch_clampMinutes( game->getDeathmatchMinutes() ) : (Int)DEATHMATCH_MINUTES_ROOM;
}

Bool Deathmatch_scores( const Object *killer, const Object *victim )
{
	if( killer == NULL || victim == NULL || victim->isKindOf( KINDOF_STRUCTURE ) )
		return FALSE;
	if( !victim->isKindOf( KINDOF_INFANTRY ) && !victim->isKindOf( KINDOF_VEHICLE ) && !victim->isKindOf( KINDOF_AIRCRAFT ) )
		return FALSE;
	const Player *by = killer->getControllingPlayer(), *of = victim->getControllingPlayer();
	if( !Koth_isSeat( by ) || !Koth_isSeat( of ) || by == of )
		return FALSE;
	const Int byTeam = Koth_teamOf( by->getPlayerIndex() );
	return byTeam >= 0 && byTeam != Koth_teamOf( of->getPlayerIndex() ) && killer->getRelationship( victim ) == ENEMIES;
}

//-------------------------------------------------------------------------------------------------
DeathmatchDirector::DeathmatchDirector( void )
{
	reset();
}

//-------------------------------------------------------------------------------------------------
void DeathmatchDirector::reset( void )
{
	m_active = FALSE;
	m_target = DEATHMATCH_TARGET_ROOM;
	m_minutes = DEATHMATCH_MINUTES_ROOM;
	m_winner = -1;
	for( Int i = 0; i < MAX_PLAYER_COUNT; ++i )
		m_score[ i ] = 0;
}

//-------------------------------------------------------------------------------------------------
void DeathmatchDirector::newMap( Bool loadingSaveGame )
{
	reset();
	// a mode map plays its own rules; the room never offers one, so this only guards a hand-made string
	if( Deathmatch_targetOfGame( TheGameInfo ) <= 0 || TheKothDirector->isActive() || TheApocalypseDirector->isActive()
			|| TheAodDirector->isActive() || TheDirectStrikeDirector->isActive() )
		return;
	m_active = TRUE;
	if( loadingSaveGame )
		return;		// the room's rules and the kills come back from the save (xfer)
	m_target = Deathmatch_targetOfGame( TheGameInfo );
	m_minutes = Deathmatch_minutesOfGame( TheGameInfo );
	Int teamList[ MAX_PLAYER_COUNT ];
	DEBUG_LOG(( "HEADLESS DEATHMATCH: on; %d teams, target %d kills, time limit %d minutes\n", teams( teamList ), m_target, m_minutes ));
}

//-------------------------------------------------------------------------------------------------
Int DeathmatchDirector::teamScore( Int team ) const
{
	Int kills = 0;
	for( Int i = 0; i < ThePlayerList->getPlayerCount() && i < MAX_PLAYER_COUNT; ++i )
		if( team >= 0 && Koth_teamOf( i ) == team )
			kills += m_score[ i ];
	return kills;
}

//-------------------------------------------------------------------------------------------------
Int DeathmatchDirector::teams( Int teamList[ MAX_PLAYER_COUNT ] ) const
{
	Int count = 0;
	for( Int i = 0; i < ThePlayerList->getPlayerCount() && i < MAX_PLAYER_COUNT; ++i )
		if( Koth_teamOf( i ) == i )
			teamList[ count++ ] = i;
	return count;
}

//-------------------------------------------------------------------------------------------------
void DeathmatchDirector::finish( Int team, UnsignedInt now, const char *why )
{
	m_winner = team;
	Player *leader = ThePlayerList->getNthPlayer( team );
	DEBUG_LOG(( "HEADLESS DEATHMATCH WIN: frame %u team of player %d (%s) wins on %s with %d of %d kills\n", now, team,
							leader ? WideCharAsUtf8( leader->getPlayerDisplayName().str() ).str() : "?", why, teamScore( team ), m_target ));
	Int teamList[ MAX_PLAYER_COUNT ];
	const Int count = teams( teamList );
	for( Int t = 0; t < count; ++t )
		DEBUG_LOG(( "HEADLESS DEATHMATCH SCORE: team of player %d %d kills\n", teamList[ t ], teamScore( teamList[ t ] ) ));
	// every other seat is out; VictoryConditions sees them go and ends the match on the team left
	for( Int i = 0; i < ThePlayerList->getPlayerCount(); ++i )
	{
		Player *player = ThePlayerList->getNthPlayer( i );
		if( Koth_isSeat( player ) && Koth_teamOf( i ) != team )
			player->killPlayer();
	}
}

//-------------------------------------------------------------------------------------------------
void DeathmatchDirector::checkTimeOut( UnsignedInt now )
{
	const UnsignedInt end = getEndFrame();
	if( end == 0 || now < end )
		return;
	Int teamList[ MAX_PLAYER_COUNT ], scores[ MAX_PLAYER_COUNT ];
	const Int count = teams( teamList );
	for( Int t = 0; t < count; ++t )
		scores[ t ] = teamScore( teamList[ t ] );
	const Int leader = Koth_leaderAtTimeOut( scores, count );
	if( leader >= 0 )
		finish( teamList[ leader ], now, "time" );
	else if( now == end )
		DEBUG_LOG(( "HEADLESS DEATHMATCH: frame %u time is up on a tie, the next kill decides\n", now ));
}

//-------------------------------------------------------------------------------------------------
void DeathmatchDirector::onKill( const Object *killer, const Object *victim )
{
	if( !m_active || m_winner >= 0 || !Deathmatch_scores( killer, victim ) )
		return;
	const Int by = killer->getControllingPlayer()->getPlayerIndex();
	if( by < 0 || by >= MAX_PLAYER_COUNT )
		return;
	++m_score[ by ];
	const UnsignedInt now = TheGameLogic->getFrame();
	const Int team = Koth_teamOf( by );
	if( teamScore( team ) >= m_target )
		finish( team, now, "kills" );
	else
		checkTimeOut( now );
}

//-------------------------------------------------------------------------------------------------
void DeathmatchDirector::update( void )
{
	if( !m_active || m_winner >= 0 )
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt second = LOGICFRAMES_PER_SECOND;
	if( now == 0 || now % second != 0 )
		return;
	checkTimeOut( now );
	if( m_winner < 0 && now % ( DEATHMATCH_LOG_SECONDS * second ) == 0 )
	{
		Int teamList[ MAX_PLAYER_COUNT ];
		const Int count = teams( teamList );
		AsciiString line, one;
		for( Int t = 0; t < count; ++t )
		{
			one.format( " %d:%d", teamList[ t ], teamScore( teamList[ t ] ) );
			line.concat( one );
		}
		DEBUG_LOG(( "HEADLESS DEATHMATCH: frame %u team kills%s\n", now, line.str() ));
	}
}

//-------------------------------------------------------------------------------------------------
void DeathmatchDirector::crc( Xfer *xfer )
{
	xfer->xferInt( &m_winner );
	xfer->xferUser( m_score, sizeof( m_score ) );
}

//-------------------------------------------------------------------------------------------------
/** Version 1: whether it is on (a load cannot count on the options being back before the map), the room's target
	* and time limit, the winner and every player's scoring kills. */
void DeathmatchDirector::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	xfer->xferBool( &m_active );
	xfer->xferInt( &m_target );
	xfer->xferInt( &m_minutes );
	xfer->xferInt( &m_winner );
	xfer->xferUser( m_score, sizeof( m_score ) );
}

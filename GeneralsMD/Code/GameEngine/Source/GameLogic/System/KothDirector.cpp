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

// FILE: KothDirector.cpp /////////////////////////////////////////////////////////////////////////
// King of the Hill: points for holding the hill's building (KothDirector.h).
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/GlobalData.h"
#include "Common/LogicThread.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/InGameUI.h"
#include "GameClient/ModeAnnouncer.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/KothDirector.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/GUIUtil.h"

static KothDirector theKothDirector;
KothDirector *TheKothDirector = &theKothDirector;

const Int Koth_targets[ KOTH_CHOICES ] = { 300, 600, 1000, 2000 };
const Int Koth_minutes[ KOTH_CHOICES ] = { 0, 30, 60, 90 };

Int Koth_targetIndex( Int points )
{
	for( Int i = 0; i < KOTH_CHOICES; ++i )
		if( Koth_targets[ i ] == points )
			return i;
	return Koth_targetIndex( KOTH_TARGET_ROOM );
}

Int Koth_minutesIndex( Int minutes )
{
	for( Int i = 0; i < KOTH_CHOICES; ++i )
		if( Koth_minutes[ i ] == minutes )
			return i;
	return 0;
}

Int Koth_clampTarget( Int points )
{
	return Koth_targets[ Koth_targetIndex( points ) ];
}

Int Koth_clampMinutes( Int minutes )
{
	return Koth_minutes[ Koth_minutesIndex( minutes ) ];
}

Int Koth_leaderAtTimeOut( const Int scores[], Int count )
{
	Int best = -1;
	Bool shared = FALSE;
	for( Int i = 0; i < count; ++i )
	{
		if( best < 0 || scores[ i ] > scores[ best ] )
		{
			best = i;
			shared = FALSE;
		}
		else if( scores[ i ] == scores[ best ] )
			shared = TRUE;
	}
	return shared ? -1 : best;
}

Int Koth_boardPlace( const Int scores[], Int count, Int team )
{
	Int ahead = 0;
	for( Int i = 0; i < count; ++i )
		ahead += scores[ i ] > scores[ team ] ? 1 : 0;
	return ahead + 1;
}

Int Koth_boardRows( const Int scores[], Int count, Int own, Int rows[] )
{
	Int shown = 0;
	Bool ownShown = FALSE;
	Bool taken[ MAX_PLAYER_COUNT ] = { FALSE };
	while( shown < KOTH_BOARD_TOP && shown < count )
	{
		Int best = -1;
		for( Int i = 0; i < count; ++i )
			if( !taken[ i ] && ( best < 0 || scores[ i ] > scores[ best ] ) )
				best = i;
		taken[ best ] = TRUE;
		ownShown = ownShown || best == own;
		rows[ shown++ ] = best;
	}
	if( own >= 0 && own < count && !ownShown )
		rows[ shown++ ] = own;
	return shown;
}

Int Koth_targetOfGame( const GameInfo *game )
{
	return game != NULL && IsKothMap( game->getMap() ) ? Koth_clampTarget( game->getKothTarget() ) : (Int)KOTH_TARGET_ROOM;
}

Int Koth_minutesOfGame( const GameInfo *game )
{
	return game != NULL && IsKothMap( game->getMap() ) ? Koth_clampMinutes( game->getKothMinutes() ) : (Int)KOTH_MINUTES_ROOM;
}

/// a seat: a playable side that is not watching
static Bool isSeat( const Player *player )
{
	return player != NULL && player->isPlayableSide() && !player->isPlayerObserver();
}

//-------------------------------------------------------------------------------------------------
KothDirector::KothDirector( void )
{
	reset();
}

//-------------------------------------------------------------------------------------------------
void KothDirector::reset( void )
{
	m_active = FALSE;
	m_hillID = INVALID_ID;
	m_target = KOTH_TARGET_ROOM;
	m_minutes = KOTH_MINUTES_ROOM;
	m_holder = -1;
	m_winner = -1;
	for( Int i = 0; i < MAX_PLAYER_COUNT; ++i )
		m_score[ i ] = 0;
	m_captures = 0;
}

//-------------------------------------------------------------------------------------------------
void KothDirector::newMap( Bool loadingSaveGame )
{
	reset();
	if( TheTerrainLogic->getWaypointByName( "Koth_Centre" ) == NULL )
		return;
	Object *hill = NULL;
	for( Object *obj = TheGameLogic->getFirstObject(); obj != NULL && hill == NULL; obj = obj->getNextObject() )
		if( obj->getName() == "KothHill" )
			hill = obj;
	if( hill == NULL && !loadingSaveGame )
	{
		DEBUG_LOG(( "HEADLESS KOTH: the map has Koth_Centre but no KothHill building, so the mode stays off\n" ));
		return;
	}
	m_active = TRUE;
	if( loadingSaveGame )
		return;		// the hill, the room's rules and the points come back from the save (xfer)

	m_hillID = hill->getID();
	// nothing may knock it down or shoot at it: it changes hands by capture alone
	hill->setStatus( MAKE_OBJECT_STATUS_MASK2( OBJECT_STATUS_NO_ATTACK, OBJECT_STATUS_UNATTACKABLE ) );
	if( hill->getBodyModule() != NULL )
		hill->getBodyModule()->setIndestructible( TRUE );
	// lookers on the hilltop's cells for good; the cells are in the save, so a load keeps them without this
	ThePartitionManager->doShroudReveal( hill->getPosition()->x, hill->getPosition()->y, KOTH_OPEN_RADIUS, PLAYERMASK_ALL );
	// the room's rules, from the options every machine agreed on (a replay's from its header)
	m_target = Koth_targetOfGame( TheGameInfo );
	m_minutes = Koth_minutesOfGame( TheGameInfo );
	Int seats = 0;
	for( Int i = 0; i < ThePlayerList->getPlayerCount(); ++i )
		if( isSeat( ThePlayerList->getNthPlayer( i ) ) )
			++seats;
	Int teamList[ MAX_PLAYER_COUNT ];
	DEBUG_LOG(( "HEADLESS KOTH: on; %d seats in %d teams, hill '%s' %d at (%.0f,%.0f), target %d points, time limit %d minutes\n",
							seats, teams( teamList ), hill->getTemplate()->getName().str(), (Int)hill->getID(), hill->getPosition()->x,
							hill->getPosition()->y, m_target, m_minutes ));
}

//-------------------------------------------------------------------------------------------------
Object *KothDirector::getHill( void ) const
{
	if( !m_active )
		return NULL;
	Object *hill = TheGameLogic->findObjectByID( m_hillID );
	return hill != NULL && !hill->isEffectivelyDead() ? hill : NULL;
}

//-------------------------------------------------------------------------------------------------
/// The flags at the ways up in the holder's colour; NULL gives them back their own, the neutral player's.
void KothDirector::paintFlags( const Player *holder ) const
{
	Int flags = 0;
	for( Object *obj = TheGameLogic->getFirstObject(); obj != NULL; obj = obj->getNextObject() )
	{
		if( obj->getTemplate()->getName() != "KothFlag" )
			continue;
		++flags;
		if( holder != NULL )
			obj->setCustomIndicatorColor( holder->getPlayerColor() );
		else
			obj->removeCustomIndicatorColor();
	}
	DEBUG_LOG(( "HEADLESS KOTH FLAGS: frame %u %d flags in player %d's colour\n", TheGameLogic->getFrame(), flags,
							holder != NULL ? holder->getPlayerIndex() : -1 ));
}

//-------------------------------------------------------------------------------------------------
Int Koth_teamOf( Int playerIndex )
{
	Player *player = ThePlayerList->getNthPlayer( playerIndex );
	if( !isSeat( player ) )
		return -1;
	for( Int i = 0; i < playerIndex; ++i )
	{
		Player *other = ThePlayerList->getNthPlayer( i );
		if( isSeat( other ) && player->getRelationship( other->getDefaultTeam() ) == ALLIES
				&& other->getRelationship( player->getDefaultTeam() ) == ALLIES )
			return Koth_teamOf( i );
	}
	return playerIndex;
}

Bool Koth_isSeat( const Player *player )
{
	return isSeat( player );
}

Int KothDirector::teamOf( Int playerIndex ) const
{
	return Koth_teamOf( playerIndex );
}

//-------------------------------------------------------------------------------------------------
Int KothDirector::teamScore( Int team ) const
{
	Int points = 0;
	for( Int i = 0; i < ThePlayerList->getPlayerCount() && i < MAX_PLAYER_COUNT; ++i )
		if( team >= 0 && teamOf( i ) == team )
			points += m_score[ i ];
	return points;
}

//-------------------------------------------------------------------------------------------------
Int KothDirector::teams( Int teamList[ MAX_PLAYER_COUNT ] ) const
{
	Int count = 0;
	for( Int i = 0; i < ThePlayerList->getPlayerCount() && i < MAX_PLAYER_COUNT; ++i )
		if( teamOf( i ) == i )
			teamList[ count++ ] = i;
	return count;
}

//-------------------------------------------------------------------------------------------------
void KothDirector::finish( Int team, UnsignedInt now, const char *why )
{
	m_winner = team;
	Player *leader = ThePlayerList->getNthPlayer( team );
	DEBUG_LOG(( "HEADLESS KOTH WIN: frame %u team of player %d (%s) wins on %s with %d of %d points, %d captures\n", now, team,
							leader ? WideCharAsUtf8( leader->getPlayerDisplayName().str() ).str() : "?", why, teamScore( team ), m_target, m_captures ));
	Int teamList[ MAX_PLAYER_COUNT ];
	const Int count = teams( teamList );
	for( Int t = 0; t < count; ++t )
		DEBUG_LOG(( "HEADLESS KOTH SCORE: team of player %d %d points\n", teamList[ t ], teamScore( teamList[ t ] ) ));
	// every other seat is out; VictoryConditions sees them go and ends the match on the team left
	for( Int i = 0; i < ThePlayerList->getPlayerCount(); ++i )
	{
		Player *player = ThePlayerList->getNthPlayer( i );
		if( isSeat( player ) && teamOf( i ) != team )
			player->killPlayer();
	}
}

//-------------------------------------------------------------------------------------------------
/* The skirmish AI knows nothing of the hill: every KOTH_PUSH_SECONDS a computer seat's idle army goes for it,
	 an attack move onto the top while another team holds it or nobody does, a guard on it while its own team
	 does.  Only units standing idle and free for the AI's own teams, and only once a few of them stand, so the
	 AI's attack waves and its capturer are its own and the hill does not draw its army out one tank at a time. */
struct KothArmy
{
	std::vector<Object *> units;
};

static void kothCollectIdle( Object *obj, void *userData )
{
	if( obj->isEffectivelyDead() || obj->isContained() || obj->isKindOf( KINDOF_STRUCTURE ) || obj->isKindOf( KINDOF_DOZER )
			|| obj->isKindOf( KINDOF_HARVESTER ) || obj->isKindOf( KINDOF_AIRCRAFT ) || obj->isKindOf( KINDOF_IMMOBILE ) )
		return;
	AIUpdateInterface *ai = obj->getAI();
	if( ai == NULL || !ai->isIdle() || !ai->isRecruitable() || !obj->isAbleToAttack() )
		return;
	( (KothArmy *)userData )->units.push_back( obj );
}

void KothDirector::pushComputers( UnsignedInt now )
{
	Object *hill = getHill();
	if( hill == NULL )
		return;
	const Coord3D *top = hill->getPosition();
	for( Int i = 0; i < ThePlayerList->getPlayerCount(); ++i )
	{
		Player *player = ThePlayerList->getNthPlayer( i );
		if( !isSeat( player ) || player->getPlayerType() != PLAYER_COMPUTER )
			continue;
		KothArmy army;
		player->iterateObjects( kothCollectIdle, &army );
		if( (Int)army.units.size() < KOTH_PUSH_LEAST )
			continue;
		const Bool ours = m_holder >= 0 && teamOf( m_holder ) == teamOf( i );
		for( size_t u = 0; u < army.units.size(); ++u )
		{
			AIUpdateInterface *ai = army.units[ u ]->getAI();
			if( ours )
				ai->aiGuardPosition( top, GUARDMODE_NORMAL, CMD_FROM_AI );
			else
				ai->aiAttackMoveToPosition( top, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI );
		}
		DEBUG_LOG(( "HEADLESS KOTH PUSH: frame %u player %d sends %d idle units to %s the hill\n", now, i, (Int)army.units.size(),
								ours ? "guard" : "take" ));
	}
}

//-------------------------------------------------------------------------------------------------
void KothDirector::update( void )
{
	if( !m_active || m_winner >= 0 )
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt second = LOGICFRAMES_PER_SECOND;

	// who holds it: a seat that owns the building, nobody while it stands neutral or a non-seat's
	Object *hill = getHill();
	Player *owner = hill != NULL ? hill->getControllingPlayer() : NULL;
	const Int holder = isSeat( owner ) && owner->getPlayerIndex() < MAX_PLAYER_COUNT ? owner->getPlayerIndex() : -1;
	if( holder != m_holder )
	{
		const Int was = m_holder;
		m_holder = holder;
		paintFlags( holder >= 0 ? owner : NULL );
		if( holder >= 0 )
		{
			++m_captures;
			DEBUG_LOG(( "HEADLESS KOTH TAKEN: frame %u player %d (team %d) takes the hill from player %d, team points %d\n", now, holder,
									teamOf( holder ), was, teamScore( teamOf( holder ) ) ));
			ModeAnnouncer_sayTo( holder, TRUE, "DirectStrikeAnnouncerMiddleHeld", "DirectStrikeAnnouncerMiddleLost", 5 );
			// the players read who took it; the client's, nothing comes back.  A copy, so no string is shared between threads
			UnicodeString name;
			name.set( owner->getPlayerDisplayName().str() );
			LogicThread::callAfterTick( [name]()
			{
				if( TheInGameUI != NULL && !TheGlobalData->m_headless )
					TheInGameUI->message( "GUI:KothTaken", name.str() );
			} );
		}
		else
			DEBUG_LOG(( "HEADLESS KOTH: frame %u the hill is nobody's, player %d lost it\n", now, was ));
	}

	// a point a second of the match clock to the holder
	if( now > 0 && now % second == 0 )
	{
		if( m_holder >= 0 )
		{
			++m_score[ m_holder ];
			const Int team = teamOf( m_holder );
			if( teamScore( team ) >= m_target )
			{
				finish( team, now, "points" );
				return;
			}
		}
		const UnsignedInt end = getEndFrame();
		if( end > 0 && now >= end )
		{
			Int teamList[ MAX_PLAYER_COUNT ], scores[ MAX_PLAYER_COUNT ];
			const Int count = teams( teamList );
			for( Int t = 0; t < count; ++t )
				scores[ t ] = teamScore( teamList[ t ] );
			const Int leader = Koth_leaderAtTimeOut( scores, count );
			if( leader >= 0 )
			{
				finish( teamList[ leader ], now, "time" );
				return;
			}
			if( now == end )
				DEBUG_LOG(( "HEADLESS KOTH: frame %u time is up on a tie, the next point decides\n", now ));
		}
		if( now % ( KOTH_LOG_SECONDS * second ) == 0 )
		{
			Int teamList[ MAX_PLAYER_COUNT ];
			const Int count = teams( teamList );
			AsciiString line, one;
			for( Int t = 0; t < count; ++t )
			{
				one.format( " %d:%d", teamList[ t ], teamScore( teamList[ t ] ) );
				line.concat( one );
			}
			DEBUG_LOG(( "HEADLESS KOTH: frame %u holder %d, team points%s\n", now, m_holder, line.str() ));
		}
		if( now % ( KOTH_PUSH_SECONDS * second ) == 0 )
			pushComputers( now );
	}
}

//-------------------------------------------------------------------------------------------------
void KothDirector::crc( Xfer *xfer )
{
	xfer->xferObjectID( &m_hillID );
	xfer->xferInt( &m_holder );
	xfer->xferInt( &m_winner );
	xfer->xferUser( m_score, sizeof( m_score ) );
}

//-------------------------------------------------------------------------------------------------
/** Version 1: the hill, the room's target and time limit, who holds it, the winner, every player's points and
	* the captures. */
void KothDirector::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	xfer->xferObjectID( &m_hillID );
	xfer->xferInt( &m_target );
	xfer->xferInt( &m_minutes );
	xfer->xferInt( &m_holder );
	xfer->xferInt( &m_winner );
	xfer->xferUser( m_score, sizeof( m_score ) );
	xfer->xferInt( &m_captures );
}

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

// FILE: RoomPicks.cpp ////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameNetwork/RoomPicks.h"

#include <set>

#include "Common/GlobalData.h"
#include "Common/PlayerTemplate.h"
#include "GameClient/DirectStrikeLayout.h"
#include "GameClient/GameText.h"
#include "GameClient/MapDownloads.h"
#include "GameClient/MapUtil.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/GUIUtil.h"
#include "GameNetwork/GameSpy/LobbyUtils.h"
#include "Lib/Clock.h"

/// a skirmish has nobody to send its options to, so no length to keep them under
static Bool isSkirmish( const GameInfo *game )
{
	return game == TheSkirmishGameInfo;
}

AsciiString RoomWish( const char *field, Int value )
{
	AsciiString wish;
	if (strcmp( field, "PlayerTemplate" ) == 0)
		wish.format( "%s=%s", field, PlayerTemplateSlotField( value ).str() );
	else
		wish.format( "%s=%d", field, value );
	return wish;
}

/// options past the budget come back empty and are never sent: nobody else would have the pick
static Bool optionsStillFit( const GameInfo *game )
{
	return isSkirmish( game ) || !GameInfoToAsciiString( game ).isEmpty();
}

Int RoomModeOf( const GameInfo *game )
{
	if (game->getCoopKind() > 0)
		return HOST_MODE_COOP;
	const Int made = LobbyMapMode( game->getMap() );
	return made != HOST_MODE_CLASSIC ? made : game->getDeathmatchTarget() > 0 ? HOST_MODE_DEATHMATCH
		: game->getCaptain() ? HOST_MODE_ONE_FLAG : game->getSmallMap() ? HOST_MODE_NOMAD : HOST_MODE_CLASSIC;
}

Bool RoomMayBeWatched( const GameInfo *game )
{
	return game->getAllowObservers() && game->getCoopKind() <= 0;
}

/// the first empty seat of the kind, -1 for none
static Int emptySeat( const GameInfo *game, Bool isWatching )
{
	for (Int seat = 0; seat < MAX_SLOTS; ++seat)
		if (game->getConstSlot( seat )->isOpen() && game->getConstSlot( seat )->isWatching() == isWatching)
			return seat;
	return -1;
}

Int RoomOpenSeat( const GameInfo *game )
{
	return emptySeat( game, FALSE );
}

Int RoomSeatForJoiner( const GameInfo *game )
{
	const Int seat = RoomOpenSeat( game );
	return seat >= 0 ? seat : emptySeat( game, TRUE );
}

void RoomKeepForObserver( GameSlot *slot )
{
	slot->setState( SLOT_OPEN );
	slot->setPlayerTemplate( PLAYERTEMPLATE_OBSERVER );
}

void RoomFreeSeat( GameSlot *slot )
{
	if (slot->isWatching())
	{
		RoomKeepForObserver( slot );
		return;
	}
	const Int team = slot->getTeamNumber();
	slot->setState( SLOT_OPEN );
	slot->setTeamNumber( team );
}

/// a seat that would stand closed stands open for an observer
static Bool openWatchSeats( GameInfo *game )
{
	if (!RoomMayBeWatched( game ))
		return FALSE;
	Bool isChanged = FALSE;
	for (Int seat = 0; seat < MAX_SLOTS; ++seat)
	{
		if (game->getConstSlot( seat )->getState() != SLOT_CLOSED)
			continue;
		RoomKeepForObserver( game->getSlot( seat ) );
		isChanged = TRUE;
	}
	return isChanged;
}

Bool RoomColorIsFree( const GameInfo *game, Int seat, Int color )
{
	for (Int other = 0; color >= 0 && other < MAX_SLOTS; ++other)
		if (other != seat && game->getConstSlot( other )->getColor() == color)
			return FALSE;
	return TRUE;
}

Bool RoomSpotIsFree( const GameInfo *game, Int seat, Int spot )
{
	for (Int other = 0; spot >= 0 && other < MAX_SLOTS; ++other)
		if (other != seat && game->getConstSlot( other )->getStartPos() == spot)
			return FALSE;
	return TRUE;
}

Bool RoomPickColor( GameInfo *game, Int seat, Int color )
{
	GameSlot *slot = game->getSlot( seat );
	if (color == slot->getColor() || !RoomColorIsFree( game, seat, color ))
		return FALSE;
	slot->setColor( color );
	if (game->amIHost())
		CaptainSyncTeam( game, seat );
	return TRUE;
}

Bool RoomPickTeam( GameInfo *game, Int seat, Int team )
{
	GameSlot *slot = game->getSlot( seat );
	if (team == slot->getTeamNumber())
		return FALSE;
	if (!game->amIHost())
	{
		slot->setTeamNumber( team );
		return TRUE;
	}
	RoomSeatToTeam( game, seat, team );
	CaptainSyncAllTeams( game );
	return TRUE;
}

void RoomKeepSeats( GameInfo *game, Int seats )
{
	const Int mode = RoomModeOf( game );
	if (mode == HOST_MODE_DIRECT_STRIKE || ( mode != HOST_MODE_CLASSIC && !RoomMayBeWatched( game ) ))
		return;
	if (RoomSeatCount( game ) < seats || RoomOpenSeat( game ) >= 0)		// no computer goes for it
		RoomSetSeats( game, seats, SLOT_OPEN );
}

void RoomFitPlayers( GameInfo *game )
{
	RoomSetSeats( game, RoomSeatCount( game ), SLOT_OPEN );		// which goes no higher than MAX_MATCH_PLAYERS
}

Bool RoomPickArmy( GameInfo *game, Int seat, Int playerTemplate )
{
	GameSlot *slot = game->getSlot( seat );
	const Int before = slot->getPlayerTemplate(), seats = RoomSeatCount( game );
	if (playerTemplate == before)
		return FALSE;
	const Bool takesSeat = before == PLAYERTEMPLATE_OBSERVER && RoomMayBeWatched( game );
	const Int empty = RoomOpenSeat( game );
	if (takesSeat && empty < 0)
		return FALSE;
	slot->setPlayerTemplate( playerTemplate );
	// only a pool takes more room than a number
	if (playerTemplate < PLAYERTEMPLATE_RANDOM_POOL && game->amIHost() && !optionsStillFit( game ))
	{
		slot->setPlayerTemplate( before );
		return FALSE;
	}
	if (before == PLAYERTEMPLATE_OBSERVER || playerTemplate == PLAYERTEMPLATE_OBSERVER)
	{
		RoomPickColor( game, seat, -1 );
		slot->setStartPos( -1 );
		if (takesSeat)		// a guest sees what his host will do with the wish
		{
			slot->setTeamNumber( game->getConstSlot( empty )->getTeamNumber() );
			RoomKeepForObserver( game->getSlot( empty ) );
		}
		else
		{
			RoomPickTeam( game, seat, -1 );
			if (game->amIHost())
			{
				RoomKeepSeats( game, seats );
				RoomFitPlayers( game );		// he plays again, and the computers had filled the room without him
			}
		}
	}
	if (game->amIHost())
		CaptainSyncTeam( game, seat );
	return TRUE;
}

Bool RoomPickStart( GameInfo *game, Int seat, Int spot )
{
	GameSlot *slot = game->getSlot( seat );
	if (spot == slot->getStartPos())
		return FALSE;
	// a Direct Strike seat, open or a computer's: the host takes it, a guest only asks
	const Bool lane = spot >= 0 && IsDirectStrikeMap( game->getMap() );
	if (lane ? game->amIHost() && !DirectStrikeTakeSeat( game, seat, spot ) : !RoomSpotIsFree( game, seat, spot ))
		return FALSE;
	if (!lane)
		slot->setStartPos( spot );
	if (game->amIHost())
		CaptainSyncTeam( game, seat );
	return TRUE;
}

Bool RoomPickHandicap( GameInfo *game, Int seat, Int percent )
{
	GameSlot *slot = game->getSlot( seat );
	if (percent == slot->getHandicap())
		return FALSE;
	if (!game->amIHost())
		return TRUE;
	if (isSkirmish( game ))
	{
		slot->setHandicap( percent );
		return TRUE;
	}
	if (!ApplyHandicapRequest( game, slot, percent ))
		return FALSE;
	CaptainSyncTeam( game, seat );
	return TRUE;
}

Bool RoomPickPersona( GameInfo *game, Int seat, Int persona )
{
	GameSlot *slot = game->getSlot( seat );
	const Int before = slot->getAIPersonality();
	if (persona == before)
		return FALSE;
	slot->setAIPersonality( persona );
	if (optionsStillFit( game ))
		return TRUE;
	slot->setAIPersonality( before );
	return FALSE;
}

Bool RoomPickOccupant( GameInfo *game, Int seat, Int pick )
{
	GameSlot *slot = game->getSlot( seat );
	if (!slot->isHuman() && SlotPickOf( slot ) == pick)
		return FALSE;
	if (pick == SLOT_OPEN)
	{
		RoomFreeSeat( slot );
		return TRUE;
	}
	if (slot->isWatching() && pick != SLOT_CLOSED)
		return FALSE;
	const Int team = slot->getTeamNumber();
	SlotApplyPick( slot, pick );
	slot->setTeamNumber( team );
	return TRUE;
}

Int RoomLaneOf( const GameInfo *game, Int seat )
{
	Int seatOf[ MAX_SLOTS ], slotAt[ DSLOBBY_SEATS ];
	DirectStrikeSeats( game, seatOf, slotAt );
	return seatOf[ seat ];
}

Bool RoomFitMode( GameInfo *game )
{
	const Bool alone = isSkirmish( game );
	Bool changed = FALSE;
	switch (RoomModeOf( game ))
	{
		case HOST_MODE_DIRECT_STRIKE:
			changed = FitDirectStrikeRoom( game );
			return FitRandomMapToRoom( game ) || changed;
		// a new map clears the start spots, which these two deal out again
		case HOST_MODE_APOCALYPSE:
		{
			const Int seats = alone ? APOCALYPSE_SKIRMISH_SEATS : APOCALYPSE_SEATS;
			changed = FitApocalypseRoom( game, seats );
			changed = FitRandomMapToRoom( game ) || changed;
			return FitApocalypseRoom( game, seats ) || changed;
		}
		case HOST_MODE_AOD:
		{
			const Int seats = alone ? AOD_SKIRMISH_SEATS : AOD_SEATS;
			changed = FitAodRoom( game, seats );
			changed = FitRandomMapToRoom( game ) || changed;
			return FitAodRoom( game, seats ) || changed;
		}
		case HOST_MODE_KOTH:
			changed = openWatchSeats( game );
			changed = FitKothRoom( game ) || changed;
			return FitRandomMapToRoom( game ) || changed;
		default:
			changed = openWatchSeats( game );
			changed = FitSmallMapRoom( game ) || changed;
			changed = FitDeathmatchRoom( game ) || changed;
			return FitRandomMapToRoom( game ) || changed;
	}
}

Bool RoomMapTravels( const GameInfo *game )
{
	const MapMetaData *map = TheMapCache->findMap( game->getMap() );
	return map ? !map->m_isOfficial : WouldMapTransfer( game->getMap() );
}

Bool RoomFetchMap( GameInfo *game )
{
	enum { AGAIN_AFTER_MS = 60 * 1000 };		// one that failed: its host sends it as the match starts
	static UnsignedInt s_askedAt = 0;
	const AsciiString path = game->getMap();
	const Int seat = game->getLocalSlotNum();
	if (seat < 0 || !isReforgedMapPath( path ))
		return FALSE;
	const MapCache::const_iterator map = TheMapCache->find( path );
	const Bool isHere = map != TheMapCache->end() && map->second.m_CRC == game->getMapCRC();
	if (seat == 0)
	{
		if (isHere || map == TheMapCache->end())
			return FALSE;
		game->setMapCRC( map->second.m_CRC );
		game->setMapSize( map->second.m_filesize );
		return TRUE;
	}
	if (isHere != game->getConstSlot( seat )->hasMap())
	{
		game->getSlot( seat )->setMapAvailability( isHere );
		return TRUE;
	}
	if (isHere)
		return FALSE;
	const MapDownload *listed = MapDownloadOf( path );
	if (listed == NULL || listed->state == MAP_HERE)		// the host may have it from a newer list
		MapDownloadsRefresh();
	else if (listed->state != MAP_COMING && ( listed->state != MAP_FAILED || Clock_Milliseconds() - s_askedAt >= AGAIN_AFTER_MS ))
	{
		s_askedAt = Clock_Milliseconds();
		MapDownloadWant( path );
	}
	return FALSE;
}

Int RoomMapPercent( const GameInfo *game )
{
	const Int seat = game->getLocalSlotNum();
	const MapDownload *listed = seat < 0 || game->getConstSlot( seat )->hasMap() ? NULL : MapDownloadOf( game->getMap() );
	return listed && listed->state == MAP_COMING ? listed->percent : -1;
}

Bool RoomMapIsOnSite( const GameInfo *game )
{
	const Int seat = game->getLocalSlotNum();
	const MapDownload *listed = seat < 0 || game->getConstSlot( seat )->hasMap() ? NULL : MapDownloadOf( game->getMap() );
	return listed && listed->state != MAP_FAILED && listed->state != MAP_HERE;
}

/// a mission plays by its own script: the rules of a game played alone, never those of the host's last Classic room
static void setMissionRules( GameInfo *game )
{
	game->setSuperweaponRestriction( 0 );
	game->setPeaceTime( 0 );
	game->setUnitLimit( 0 );
	game->setProRules( FALSE );
	game->setIncomeSharing( INCOME_SHARING_OFF );
	game->setTechRespawn( 0 );
	game->setSupplyPileLimit( 0 );
	game->setDayNight( FALSE );
	game->setSupplyRegrow( TRUE );
	game->setExtremeAI( FALSE );
	game->setAISurrender( TRUE );
	game->setFearlessAI( FALSE );
	game->setAutoTunneling( TRUE );
	game->setUnitRepeat( TRUE );
	game->setLateIncomeCap( FALSE );
	game->setCheats( FALSE );
}

void RoomSettle( GameInfo *game )
{
	for (Int seat = 1; seat < MAX_SLOTS; ++seat)
		game->getSlot( seat )->setState( SLOT_OPEN );
	if (const MapMetaData *map = TheMapCache->findMap( game->getMap() ))
	{
		game->getSlot( 0 )->setMapAvailability( TRUE );
		game->setMapCRC( map->m_CRC );
		game->setMapSize( map->m_filesize );
		game->adjustSlotsForMap();
	}
	switch (RoomModeOf( game ))
	{
		case HOST_MODE_DIRECT_STRIKE:
			FitDirectStrikeRoom( game );
			game->setGameSpeedPercent( RETAIL_GAME_SPEED_PERCENT );		// whatever the host's last Classic room played
			break;
		case HOST_MODE_APOCALYPSE:
			FitApocalypseRoom( game );
			break;
		case HOST_MODE_AOD:
			FitAodRoom( game );
			break;
		case HOST_MODE_KOTH:
			FitKothRoom( game );
			break;
		case HOST_MODE_COOP:		// two seats, whatever the mission's map has
			for (Int seat = 1; seat < MAX_SLOTS; ++seat)
				game->getSlot( seat )->setState( seat < COOP_SEATS ? SLOT_OPEN : SLOT_CLOSED );
			setMissionRules( game );
			break;
		default:
			break;
	}
	RoomFitPlayers( game );
	openWatchSeats( game );
	FitDeathmatchRoom( game );
}

UnicodeString RoomStartRefusal( const GameInfo *game, Int &sides )
{
	Int players = 0, humans = 0, alone = 0;
	std::set<Int> teams;
	for (Int seat = 0; seat < MAX_SLOTS; ++seat)
	{
		const GameSlot *slot = game->getConstSlot( seat );
		if (!slot->isOccupied() || slot->getPlayerTemplate() == PLAYERTEMPLATE_OBSERVER)
			continue;
		humans += slot->isHuman() ? 1 : 0;
		players += game->getCaptain() && game->isCaptainMate( seat ) ? 0 : 1;		// one flag's team takes one start
		if (slot->getTeamNumber() >= 0)
			teams.insert( slot->getTeamNumber() );
		else
			++alone;
	}
	sides = alone + (Int)teams.size();

	const char *refusal = game->getCaptain() ? game->captainStartRefusal() : NULL;
	if (refusal == NULL && game->getSmallMap())
		refusal = game->smallMapStartRefusal();
	if (refusal)
		return TheGameText->fetch( refusal );
	UnicodeString words;
	const MapMetaData *map = TheMapCache->findMap( game->getMap() );
	const Int starts = map ? map->m_numPlayers : 0, least = TheGlobalData->m_netMinPlayers;
	// a mission seats its two on its one country, however many starts its map has
	if (game->getCoopKind() <= 0 && starts < players)
		words.format( TheGameText->fetch( "LAN:TooManyPlayers" ), starts );
	else if (least && !humans)
		words = TheGameText->fetch( "GUI:NeedHumanPlayers" );
	else if (players < least)
		words.format( TheGameText->fetch( "LAN:NeedMorePlayers" ), players );
	// a lane with nobody at its other end is won on its first frame, so no sandbox there
	else if (sides < (IsDirectStrikeMap( game->getMap() ) ? (Int)SIDES_OF_A_FIGHT : least))
		words = TheGameText->fetch( "LAN:NeedMoreTeams" );
	return words;
}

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

// FILE: LanRoom.cpp //////////////////////////////////////////////////////////////////////////////
//
// The LAN room without a screen (LanRoom.h).  The host's options go to everybody whole after each change; a guest's
// "Field=value" goes to the host, who grants or refuses it (LANAPI::OnGameOptions).
//
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameNetwork/LanRoom.h"

#include "Common/MultiplayerSettings.h"
#include "Common/RandomMapGenerator.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/UserPreferences.h"
#include "GameClient/GameText.h"
#include "GameClient/MapUtil.h"
#include "GameLogic/AodDirector.h"
#include "GameLogic/DeathmatchDirector.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/FirewallHelper.h"
#include "GameNetwork/GUIUtil.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameNetwork/Online/OnlineUnits.h"
#include "GameNetwork/RoomPicks.h"

UnicodeString LanNameTyped( const UnicodeString &typed )
{
	UnicodeString name;
	for (Int i = 0; i < typed.getLength() && name.getLength() < g_lanPlayerNameLength; ++i)
	{
		const WideChar letter = typed.getCharAt( i );
		const Bool partsOptions = letter == u',' || letter == u':' || letter == u';';
		if (!partsOptions && !( name.isEmpty() && WideCharIsSpace( letter ) ))
			name.concat( letter );
	}
	return name;
}

Bool LanAddressTyped( const UnicodeString &typed, UnsignedInt &ip )
{
	enum { PARTS = 4, LARGEST = 255, PART_BITS = 8 };
	Int part[ PARTS ];
	ip = 0;
	if (WideCharScan( typed.str(), u"%d.%d.%d.%d", &part[ 0 ], &part[ 1 ], &part[ 2 ], &part[ 3 ] ) != PARTS)
		return FALSE;
	for (Int i = 0; i < PARTS; ++i)
	{
		if (part[ i ] < 0 || part[ i ] > LARGEST)
			return FALSE;
		ip = ip << PART_BITS | (UnsignedInt)part[ i ];
	}
	return ip != 0;
}

UnicodeString LanAddressWords( UnsignedInt ip )
{
	UnicodeString words;
	words.format( u"%d.%d.%d.%d", ip >> 24, ( ip >> 16 ) & 0xff, ( ip >> 8 ) & 0xff, ip & 0xff );
	return words;
}

/// the map the room opens on: the mode's own, the mission's, or the host's last
static AsciiString firstMap( LANGameInfo *game, Int mode, const AsciiString &preferred )
{
	Bool isMade = FALSE;
	switch (mode)
	{
		case HOST_MODE_DIRECT_STRIKE:
			isMade = SetDirectStrikeMap( game );
			break;
		case HOST_MODE_APOCALYPSE:
			isMade = SetApocalypseMap( game, TRUE );
			break;
		case HOST_MODE_AOD:
			isMade = SetAodMap( game, TRUE );
			break;
		case HOST_MODE_KOTH:
			isMade = SetKothMap( game, TRUE );
			break;
		case HOST_MODE_COOP:
		{
			const CoopPick &pick = TheCoopPick;
			if (pick.kind <= 0)
				break;
			const AsciiString mission = GameLogic_setUpCoopMission( pick.kind, pick.campaign, pick.mission, pick.difficulty, pick.general );
			game->setCoop( pick.kind, pick.campaign, pick.mission, pick.difficulty, pick.general );
			DEBUG_LOG(("LAN COOP host room map=%s campaign=%s mission=%d difficulty=%d general=%d\n", mission.str(), pick.campaign.str(), pick.mission,
				pick.difficulty, pick.general));
			if (mission.isNotEmpty())
				return mission;
			break;
		}
		default:
			break;
	}
	return isMade ? game->getMap() : preferred;
}

static void setLastRules( LANGameInfo *game, LANPreferences &pref )
{
	game->setStartingCash( pref.getStartingCash() );
	game->setSuperweaponRestriction( pref.getSuperweaponRestriction() );
	game->setUnitLimit( pref.getInt( "UnitLimit", 0 ) );
	game->setProRules( pref.getInt( "ProRules", 1 ) != 0 );
	game->setStartShrouded( FALSE );		// no room offers Hidden Map; an old StartShrouded line stays unread
	game->setDayNight( pref.getInt( "DayNight", 0 ) != 0 );
	game->setSupplyRegrow( pref.getInt( "SupplyRegrow", 1 ) != 0 );
	game->setExtremeAI( pref.getInt( "ExtremeAI", 0 ) != 0 );
	game->setAISurrender( pref.getInt( "AISurrender", 1 ) != 0 );
	game->setFearlessAI( pref.getInt( "FearlessAI", 0 ) != 0 );
	game->setAutoTunneling( pref.getInt( "AutoTunneling", 1 ) != 0 );
	game->setUnitRepeat( pref.getInt( "UnitRepeat", 1 ) != 0 );
	game->setLateIncomeCap( pref.getInt( "LateIncomeCap", 0 ) != 0 );
	game->setAodLevel( Aod_clampLevel( pref.getInt( "AodLevel", AOD_LEVEL_ROOM ) ) );		// written onto an Art of Defense map's string alone
	game->setIncomeSharing( pref.getInt( "IncomeSharing", INCOME_SHARING_OFF ) );
	game->setTechRespawn( pref.getInt( "TechRespawn", 0 ) );
	game->setSupplyPileLimit( pref.getInt( "SupplyPileLimit", 0 ) );
	game->setGameSpeedPercent( pref.getInt( "GameSpeed", game->getDefaultGameSpeedPercent() ) );
}

/// the template id of the unit I stand as while a match loads, 0 for none
static UnsignedShort localUnit( void )
{
	const ThingTemplate *unit = TheThingFactory->findTemplate( OnlineLocalUnit(), FALSE );
	return unit ? unit->getTemplateID() : 0;
}

void LanRoomHosted( void )
{
	LANGameInfo *game = TheLAN->GetMyGame();
	const Int mode = TheHostGameMode;
	TheHostGameMode = HOST_MODE_CLASSIC;		// a direct connect's room and the next one ask again
	TheMapCache->updateCache();

	game->setCaptain( mode == HOST_MODE_ONE_FLAG );
	game->setSmallMap( mode == HOST_MODE_NOMAD );
	game->setDeathmatchTarget( mode == HOST_MODE_DEATHMATCH ? (Int)DEATHMATCH_TARGET_ROOM : 0 );
	game->setDeathmatchMinutes( DEATHMATCH_MINUTES_ROOM );
	LANPreferences pref;
	LANGameSlot *mine = game->getLANSlot( 0 );
	mine->setColor( pref.getPreferredColor() );
	mine->setPlayerTemplate( pref.getPreferredFaction() );
	mine->setNATBehavior( FirewallHelperClass::FIREWALL_TYPE_SIMPLE );
	mine->setUnit( localUnit() );
	setLastRules( game, pref );
	game->setMap( firstMap( game, mode, pref.getPreferredMap() ) );
	RoomSettle( game );

	TheLAN->RequestGameOptions( GenerateGameOptionsString(), TRUE );
	TheLAN->RequestGameAnnounce();
}

void LanRoomJoined( void )
{
	LANGameInfo *game = TheLAN->GetMyGame();
	TheMapCache->updateCache();
	// setting them again looks whether the map is here
	game->setMapCRC( game->getMapCRC() );
	game->setMapSize( game->getMapSize() );
	TheLAN->RequestHasMap();
	if (const Int unit = localUnit())
		LanRoomAsk( "Unit", unit );
}

void LanRoomSend( Bool isAnew )
{
	if (isAnew)
		TheLAN->GetMyGame()->resetAccepted();
	TheLAN->RequestGameOptions( GenerateGameOptionsString(), TRUE );
	updateGameOptions();
	lanUpdateSlotList();
}

void LanRoomAsk( const char *field, Int value )
{
	TheLAN->RequestGameOptions( RoomWish( field, value ), TRUE );
}

Bool LanRoomFit( void )
{
	if (!TheLAN->AmIHost() || !RoomFitMode( TheLAN->GetMyGame() ))
		return FALSE;
	LanRoomSend();
	return TRUE;
}

void LanRoomTell( const UnicodeString &line )
{
	TheLAN->OnChat( UnicodeString( u"SYSTEM" ), TheLAN->GetLocalIP(), line, LANAPIInterface::LANCHAT_SYSTEM );
}

/// the match counts down on every machine; nobody comes into it any more
static void beginCountdown( LANGameInfo *game )
{
	enum { SECONDS_WITHOUT_A_SETTING = 5 };
	for (Int seat = 0; seat < MAX_SLOTS; ++seat)
		if (game->getSlot( seat )->isOpen())
			game->getSlot( seat )->setState( SLOT_CLOSED );
	LanRoomSend( FALSE );
	const Int seconds = TheMultiplayerSettings->getStartCountdownTimerSeconds();
	TheLAN->RequestGameStartTimer( seconds > 0 ? seconds : (Int)SECONDS_WITHOUT_A_SETTING );
	LANEnableStartButton( FALSE );
}

void LanRoomStart( void )
{
	// a seat changed since the last pass: everybody gets the new map first
	if (LanRoomFit())
		return;
	LANGameInfo *game = TheLAN->GetMyGame();
	game->getLANSlot( 0 )->setAccept();
	Int sides;
	const UnicodeString refusal = RoomStartRefusal( game, sides );
	if (!refusal.isEmpty())
	{
		LanRoomTell( refusal );
		return;
	}
	if (sides < SIDES_OF_A_FIGHT)
		LanRoomTell( TheGameText->fetch( "GUI:SandboxMode" ) );

	const Bool isGenerated = isGeneratedMapPath( game->getMap() ), travels = RoomMapTravels( game );
	const MapMetaData *map = TheMapCache->findMap( game->getMap() );
	UnicodeString mapName;
	mapName.translate( game->getMap() );
	Bool isReady = TRUE, mapsHere = TRUE;
	for (Int seat = 0; seat < MAX_SLOTS; ++seat)
	{
		const GameSlot *slot = game->getConstSlot( seat );
		if (!slot->isHuman())
			continue;
		// a generated map is never sent, and one that came out different on a seat splits the match at the first
		// check, accepted or not
		const Bool isMissing = !slot->hasMap() && ( isGenerated || ( !slot->isAccepted() && !travels ) );
		isReady = isReady && slot->isAccepted() && !isMissing;
		if (!isMissing)
			continue;
		mapsHere = FALSE;
		UnicodeString line;
		line.format( TheGameText->fetch( isGenerated ? "GUI:PlayerMapDiffers" : "GUI:PlayerNoMap" ), slot->getName().str(),
			map ? map->m_displayName.str() : mapName.str() );
		LanRoomTell( line );
	}
	if (isReady)
		beginCountdown( game );
	else if (mapsHere)
	{
		LanRoomTell( TheGameText->fetch( "GUI:NotifiedStartIntent" ) );
		TheLAN->RequestAccept();
	}
}

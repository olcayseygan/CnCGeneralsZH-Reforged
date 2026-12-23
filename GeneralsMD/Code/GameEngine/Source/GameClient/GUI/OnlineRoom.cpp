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

// FILE: OnlineRoom.cpp ///////////////////////////////////////////////////////////////////////////
//
// The custom game's room the player hosts or sits in (OnlineRoom.h).  The host keeps the room and sends it whole
// after every change (setGameOptions); a guest asks him for each of his own (REQ/) and shows what comes back.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include <iterator>
#include <set>
#include <vector>

#include "Lib/Clock.h"
#include "Lib/WideCharFns.h"
#include "Common/CustomMatchPreferences.h"
#include "Common/GlobalData.h"
#include "Common/MultiplayerSettings.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerTemplate.h"
#include "Common/RandomMapGenerator.h"
#include "Common/UserPreferences.h"
#include "GameClient/CampaignManager.h"
#include "GameClient/DirectStrikeLayout.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/MapUtil.h"
#include "GameClient/Mouse.h"
#include "GameClient/OnlineChat.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/OnlinePlay.h"
#include "GameClient/OnlineRoom.h"
#include "GameClient/RoomPanel.h"
#include "GameClient/Shell.h"
#include "GameClient/TankSkin.h"
#include "GameClient/TouchUI.h"
#include "GameClient/UIStyle.h"
#include "GameLogic/AodDirector.h"
#include "GameLogic/DeathmatchDirector.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/GameSpyOverlay.h"
#include "GameNetwork/GUIUtil.h"
#include "GameNetwork/Transport.h"
#include "GameNetwork/GameSpy/BuddyDefs.h"
#include "GameNetwork/GameSpy/LobbyUtils.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/GameSpy/PeerThread.h"
#include "GameNetwork/GameSpy/PersistentStorageDefs.h"
#include "GameNetwork/GameSpy/PersistentStorageThread.h"
#include "GameNetwork/GameSpy/ThreadUtils.h"
#include "GameNetwork/Online/OnlineQueues.h"

enum { SECOND = 1000 };

static GameWindow *s_parent = NULL;						///< the page the room opens over, NULL between two
static Bool s_live = FALSE;
static Bool s_coop = FALSE;										///< a mission's room: its own screen in the bar's place
static Bool s_seated = FALSE;									///< a guest: the host's list with him in it came
static UnsignedInt s_enteredAt = 0;
static Bool s_startHeld = FALSE;							///< START pressed under maintenance: waits on the server's word
static Int s_countdown = 0;										///< the host's seconds to the start, 0 with none running
static UnsignedInt s_countdownNext = 0;
static LobbyChangeLog s_changes;
static Int s_modeHeard = HOST_MODE_CLASSIC;		///< the mode a guest's log named last

static GameSpyStagingRoom *room( void )
{
	return TheGameSpyInfo->getCurrentStagingRoom();
}

static Bool hosting( void )
{
	return TheGameSpyInfo->amIHost();
}

static GameSlot *mySlot( void )
{
	const Int mine = room()->isInGame() ? room()->getLocalSlotNum() : -1;
	return mine >= 0 ? room()->getSlot( mine ) : NULL;
}

static AsciiString nickOf( const GameSlot &slot )
{
	AsciiString nick;
	nick.translate( slot.getName() );
	return nick;
}

static Int accountOf( const GameSlot &slot )
{
	const PlayerInfoMap *people = TheGameSpyInfo->getPlayerInfoMap();
	const PlayerInfoMap::const_iterator found = people->find( nickOf( slot ) );
	return found != people->end() ? found->second.m_profileID : 0;
}

static Int modeOf( const GameInfo *game )
{
	if (game->getCoopKind() > 0)
		return HOST_MODE_COOP;
	const Int made = LobbyMapMode( game->getMap() );
	return made != HOST_MODE_CLASSIC ? made : game->getDeathmatchTarget() > 0 ? HOST_MODE_DEATHMATCH
		: game->getCaptain() ? HOST_MODE_ONE_FLAG : game->getSmallMap() ? HOST_MODE_NOMAD : HOST_MODE_CLASSIC;
}

/// one who lacks the room's map gets it from the host as the match starts
static Bool mapTravels( void )
{
	const MapMetaData *map = TheMapCache->findMap( room()->getMap() );
	return map ? !map->m_isOfficial : WouldMapTransfer( room()->getMap() );
}

//-------------------------------------------------------------------------------------------------
// What is said: the grey lines of the room's chat, and the messages between the seats.
//-------------------------------------------------------------------------------------------------

static void tell( const UnicodeString &line )
{
	onlineChatHappened( ONLINE_CHAT_ROOM, line );
}

static void tell( const char *label )
{
	tell( TheGameText->fetch( label ) );
}

static void tellOf( const char *label, const AsciiString &nick )
{
	UnicodeString who, line;
	who.translate( nick );
	line.format( TheGameText->fetch( label ), who.str() );
	tell( line );
}

/// a seat has no copy of the map: NULL for this player's own.  A generated one is built from its name and never sent
static void tellMapMissing( const GameSlot *other )
{
	static const char *const HIS[] = { "GUI:PlayerMapDiffers", "GUI:PlayerNoMapWillTransfer", "GUI:PlayerNoMap" };
	static const char *const MINE[] = { "GUI:LocalPlayerMapDiffers", "GUI:LocalPlayerNoMapWillTransfer", "GUI:LocalPlayerNoMap" };
	const Int why = isGeneratedMapPath( room()->getMap() ) ? 0 : mapTravels() ? 1 : 2;
	const UnicodeString map = homeMapName( room()->getMap() );
	UnicodeString line;
	if (other)
		line.format( TheGameText->fetch( HIS[ why ] ), other->getName().str(), map.str() );
	else
		line.format( TheGameText->fetch( MINE[ why ] ), map.str() );
	tell( line );
}

static void sendTo( const AsciiString &nick, const char *command, const char *words )
{
	PeerRequest req;
	req.peerRequestType = PeerRequest::PEERREQUEST_UTMPLAYER;
	req.UTM.isStagingRoom = TRUE;
	req.id = command;
	req.nick = nick.str();
	req.options = words;
	TheGameSpyPeerMessageQueue->addRequest( req );
}

static void sendToRoom( const char *command, const char *words )
{
	PeerRequest req;
	req.peerRequestType = PeerRequest::PEERREQUEST_UTMROOM;
	req.UTM.isStagingRoom = TRUE;
	req.id = command;
	req.options = words;
	TheGameSpyPeerMessageQueue->addRequest( req );
}

/// a guest's wish, which the host grants with his next list or lets lie
static void askHost( const char *field, const char *value )
{
	AsciiString words;
	words.format( "%s=%s", field, value );
	sendTo( nickOf( *room()->getSlot( 0 ) ), "REQ/", words.str() );
}

static void askHost( const char *field, Int value )
{
	AsciiString words;
	words.format( "%d", value );
	askHost( field, words.str() );
}

/** A joiner that leaves on a check of its own used to vanish from the host's room with nothing said.  The room's
	* message goes out before the leave on the same line, so the host still has him in his room; an older host ignores
	* a command he does not know. */
void SendStagingLeaveReason( const char *reason, const AsciiString &detail )
{
	AsciiString words = reason;
	if (detail.isNotEmpty())
	{
		words.concat( ' ' );
		words.concat( detail );
	}
	sendToRoom( "LEFT/", words.str() );
}

void SendStatsToOtherPlayers( const GameInfo *game )
{
	const PSPlayerStats all = TheGameSpyPSMessageQueue->findPlayerStatsByID( TheGameSpyInfo->getLocalProfileID() );
	PSPlayerStats sent;
	sent.id = all.id;
	sent.wins = all.wins;
	sent.losses = all.losses;
	sent.discons = all.discons;
	sent.desyncs = all.desyncs;
	sent.games = all.games;
	sent.locale = all.locale;
	sent.gamesAsRandom = all.gamesAsRandom;
	GetAdditionalDisconnectsFromUserFile( &sent );
	AsciiString words;
	words.format( "%d %s", TheGameSpyInfo->getLocalProfileID(), TheGameSpyPSMessageQueue->formatPlayerKVPairs( sent ).c_str() );
	for (Int seat = 0; seat < MAX_SLOTS; ++seat)
	{
		const GameSlot *slot = game->getConstSlot( seat );
		if (!slot->isHuman() || seat == game->getLocalSlotNum())
			continue;
		DEBUG_LOG(("SendStatsToOtherPlayers() - sending to '%s', data of\n\t'%s'\n", nickOf( *slot ).str(), words.str()));
		sendTo( nickOf( *slot ), "STATS/", words.str() );
	}
}

//-------------------------------------------------------------------------------------------------
// The countdown.
//-------------------------------------------------------------------------------------------------

static void stopCountdown( void )
{
	s_countdown = 0;
	LobbyStartModalHide();
}

static Bool countingDown( void )
{
	return s_countdown > 0 || LobbyStartModalIsOpen();
}

/// anybody may call the start off
static void cancelStart( void )
{
	const Bool counting = countingDown();
	stopCountdown();
	if (!counting)
		return;
	sendToRoom( "STC/", "0" );
	tellOf( "GUI:LobbyStartCancelled", TheGameSpyInfo->getLocalName() );
}

static void showCountdown( void )
{
	s_countdownNext = Clock_Milliseconds() + SECOND;
	AsciiString seconds;
	seconds.format( "%d", s_countdown );
	sendToRoom( "STC/", seconds.str() );
	LobbyStartModalShow( s_countdown, cancelStart );
}

//-------------------------------------------------------------------------------------------------
// In and out.
//-------------------------------------------------------------------------------------------------

static void closeCoop( void );
static void openCoop( void );

/// what he plays with goes into his next room; a host's rules too, but a mode's own are not his next Classic room's
static void savePicks( void )
{
	const GameSpyStagingRoom *game = room();
	const GameSlot *slot = mySlot();
	if (slot == NULL)
		return;
	CustomMatchPreferences pref;
	pref.setPreferredColor( slot->getColor() );
	pref.setPreferredFaction( slot->getPlayerTemplate() );
	if (hosting() && modeOf( game ) == HOST_MODE_CLASSIC)
	{
		pref.setPreferredMap( game->getMap() );
		pref.setSuperweaponRestriction( game->getSuperweaponRestriction() );
		pref.setStartingCash( game->getStartingCash() );
		pref.setInt( "PeaceTime", game->getPeaceTime() );
		pref.setInt( "UnitLimit", game->getUnitLimit() );
		pref.setInt( "ProRules", game->getProRules() ? 1 : 0 );
		pref.setInt( "DayNight", game->getDayNight() ? 1 : 0 );
		pref.setInt( "SupplyRegrow", game->getSupplyRegrow() ? 1 : 0 );
		pref.setInt( "ExtremeAI", game->getExtremeAI() ? 1 : 0 );
		pref.setInt( "AISurrender", game->getAISurrender() ? 1 : 0 );
		pref.setInt( "FearlessAI", game->getFearlessAI() ? 1 : 0 );
		pref.setInt( "AodLevel", game->getAodLevel() );
		pref.setInt( "IncomeSharing", game->getIncomeSharing() );
		pref.setInt( "TechRespawn", game->getTechRespawn() );
		pref.setInt( "SupplyPileLimit", game->getSupplyPileLimit() );
		// a game for the record is locked to the native speed and leaves the host's pick for the next custom one
		if (!game->getUseStats())
			pref.setInt( "GameSpeed", game->getGameSpeedPercent() );
	}
	pref.write();
}

static void fold( void )
{
	roomPanelClose();
	onlineChatClose();
	onlineChatStand( ONLINE_CHAT_ON_PAGE );
	TheWindowManager->winSetFocus( s_parent );		// the map's search field may have gone with the keyboard
}

/// whoever ended it, the room is over for this player
static void endRoom( void )
{
	s_live = s_coop = s_startHeld = FALSE;
	stopCountdown();
	closeCoop();
	if (roomPanelIsOpen())
		fold();
	TheHostGameMode = HOST_MODE_CLASSIC;		// the next host is asked again
}

/// out of the room, and back into the chat room that hosting or joining gave up
static void leave( void )
{
	DEBUG_LOG(("ONLINE ROOM left host=%d\n", (Int)hosting()));
	room()->reset();
	TheGameSpyInfo->leaveStagingRoom();
	endRoom();
	if (onlineChatRoomToJoin())
		TheGameSpyInfo->joinBestGroupRoom();
}

static void leaveWith( const char *title, const char *words )
{
	leave();
	GSMessageBoxOk( TheGameText->fetch( title ), TheGameText->fetch( words ) );
}

void onlineRoomLeave( void )
{
	if (!s_live)
		return;
	savePicks();
	leave();
}

/// the match loads.  startGame leaves the staging room itself
static void launch( void )
{
	SendStatsToOtherPlayers( TheGameSpyGame );
	GameSpyCloseOverlay( GSOVERLAY_BUDDY );
	endRoom();
	onlinePlayLaunching( TRUE );
	TheGameSpyGame->startGame( 0 );
}

/// launchGame's word that the room's map never came: no match, and no room to go back to either
void PopBackToLobby( void )
{
	DEBUG_LOG(("PopBackToLobby()\n"));
	onlinePlayLaunching( FALSE );
	if (TheGameSpyInfo && TheGameSpyInfo->getCurrentStagingRoom())		// a disconnect during the transfer takes both
		leave();
}

/// -onlinemap: the map the -onlinehost host opens his room on, a cache path or a folder name under Maps
static AsciiString onlineScriptMap( const AsciiString &otherwise )
{
	if (TheGlobalData->m_onlineMap.isEmpty() || TheGlobalData->m_onlineHostGame.isEmpty())
		return otherwise;
	AsciiString name = TheGlobalData->m_onlineMap;
	if (!TheMapCache->findMap( name ))
		name.format( "maps\\%s\\%s.map", TheGlobalData->m_onlineMap.str(), TheGlobalData->m_onlineMap.str() );
	if (!TheMapCache->findMap( name ))
	{
		DEBUG_LOG(("ONLINE MAP missing name=%s\n", TheGlobalData->m_onlineMap.str()));
		return otherwise;
	}
	DEBUG_LOG(("ONLINE MAP name=%s\n", name.str()));
	return name;
}

/// the map the room opens on: the mode's own, the mission's, or a Classic host's last
static AsciiString firstMap( GameSpyStagingRoom *game, const AsciiString &preferred )
{
	const char *made = NULL;
	switch (TheHostGameMode)
	{
		// a Direct Strike host picks the island's seed now, before any options go out: it travels in the map's name
		case HOST_MODE_DIRECT_STRIKE:
			made = SetDirectStrikeMap( game ) ? "DIRECTSTRIKE" : NULL;
			break;
		case HOST_MODE_APOCALYPSE:
			made = SetApocalypseMap( game, TRUE ) ? "APOCALYPSE" : NULL;
			break;
		case HOST_MODE_AOD:
			made = SetAodMap( game, TRUE ) ? "AOD" : NULL;
			break;
		case HOST_MODE_KOTH:
			made = SetKothMap( game, TRUE ) ? "KOTH" : NULL;
			break;
		case HOST_MODE_COOP:
		{
			if (TheCoopPick.kind <= 0)
				break;
			const AsciiString mission = GameLogic_setUpCoopMission( TheCoopPick.kind, TheCoopPick.campaign, TheCoopPick.mission,
				TheCoopPick.difficulty, TheCoopPick.general );
			game->setCoop( TheCoopPick.kind, TheCoopPick.campaign, TheCoopPick.mission, TheCoopPick.difficulty, TheCoopPick.general );
			DEBUG_LOG(("ONLINE COOP host room map=%s campaign=%s mission=%d difficulty=%d general=%d\n", mission.str(),
				TheCoopPick.campaign.str(), TheCoopPick.mission, TheCoopPick.difficulty, TheCoopPick.general));
			// NEXT MISSION: the partner of the one just won asked in at once
			if (CoopContinueLive() && TheCoopContinue.host && !TheCoopContinue.invited)
			{
				TheCoopContinue.invited = TRUE;
				OnlineInviteCoopMate();
			}
			if (mission.isNotEmpty())
				return mission;
			break;
		}
		default:
			break;
	}
	if (made == NULL)
		return onlineScriptMap( preferred );
	DEBUG_LOG(("ONLINE %s host room map=%s\n", made, game->getMap().str()));
	return game->getMap();
}

/// the rules the host played by last; a game for the record keeps the service's
static void setFirstRules( GameSpyStagingRoom *game, CustomMatchPreferences &pref )
{
	const Bool record = game->getUseStats() != 0;
	game->setStartingCash( record ? TheMultiplayerSettings->getDefaultStartingMoney() : pref.getStartingCash() );
	game->setSuperweaponRestriction( record ? 0 : pref.getSuperweaponRestriction() );
	game->setPeaceTime( record ? 0 : pref.getInt( "PeaceTime", 0 ) );
	game->setUnitLimit( record ? 0 : pref.getInt( "UnitLimit", 0 ) );
	game->setProRules( record || pref.getInt( "ProRules", 1 ) != 0 );		// it plays the tournament list
	game->setStartShrouded( FALSE );		// no room offers Hidden Map; a guest takes whatever the host's options say
	game->setDayNight( !record && pref.getInt( "DayNight", 0 ) != 0 );
	game->setSupplyRegrow( record || pref.getInt( "SupplyRegrow", 1 ) != 0 );
	game->setExtremeAI( !record && pref.getInt( "ExtremeAI", 0 ) != 0 );
	game->setAISurrender( pref.getInt( "AISurrender", 1 ) != 0 );
	game->setFearlessAI( !record && pref.getInt( "FearlessAI", 0 ) != 0 );
	game->setAodLevel( Aod_clampLevel( pref.getInt( "AodLevel", AOD_LEVEL_ROOM ) ) );		// written onto an Art of Defense room's options alone
	game->setIncomeSharing( record ? INCOME_SHARING_OFF : pref.getInt( "IncomeSharing", INCOME_SHARING_OFF ) );
	game->setTechRespawn( record ? 0 : pref.getInt( "TechRespawn", 0 ) );
	game->setSupplyPileLimit( record ? 0 : pref.getInt( "SupplyPileLimit", 0 ) );
	game->setGameSpeedPercent( record ? game->getDefaultGameSpeedPercent() : pref.getInt( "GameSpeed", game->getDefaultGameSpeedPercent() ) );
	if (record)
		game->setOldFactionsOnly( FALSE );
}

static void openHosted( GameSpyStagingRoom *game )
{
	CustomMatchPreferences pref;
	game->setDeathmatchTarget( TheHostGameMode == HOST_MODE_DEATHMATCH ? (Int)DEATHMATCH_TARGET_ROOM : 0 );
	game->setDeathmatchMinutes( DEATHMATCH_MINUTES_ROOM );
	FitDeathmatchRoom( game );
	if (TheHostGameMode == HOST_MODE_ONE_FLAG)
		game->setCaptain( TRUE );
	if (TheHostGameMode == HOST_MODE_NOMAD)
		game->setSmallMap( TRUE );

	GameSpyGameSlot *mine = game->getGameSpySlot( 0 );
	mine->setColor( pref.getPreferredColor() );
	mine->setPlayerTemplate( pref.getPreferredFaction() );
	mine->setSkins( TankSkin_localLoadout() );
	mine->setNATBehavior( (FirewallHelperClass::FirewallBehaviorType)OptionPreferences().getFirewallBehavior() );
	mine->setPingString( TheGameSpyInfo->getPingString() );

	game->setMap( firstMap( game, pref.getPreferredMap() ) );
	setFirstRules( game, pref );
	const PlayerTemplate *army = ThePlayerTemplateStore->getNthPlayerTemplate( mine->getPlayerTemplate() );
	if (game->oldFactionsOnly() && army && !army->isOldFaction())
		mine->setPlayerTemplate( PLAYERTEMPLATE_RANDOM );

	for (Int seat = 1; seat < MAX_SLOTS; ++seat)
		game->getSlot( seat )->setState( SLOT_OPEN );
	if (const MapMetaData *map = TheMapCache->findMap( game->getMap() ))
	{
		mine->setMapAvailability( TRUE );
		game->setMapCRC( map->m_CRC );
		game->setMapSize( map->m_filesize );
		game->adjustSlotsForMap();
	}
	switch (modeOf( game ))
	{
		case HOST_MODE_DIRECT_STRIKE:
			FitDirectStrikeRoom( game );
			game->setGameSpeedPercent( RETAIL_GAME_SPEED_PERCENT );		// off the online default, so it goes out as SP=100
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
			break;
		default:
			break;
	}
	FitDeathmatchRoom( game );
}

/// a guest's first wishes, as he played last
static void askForSeat( GameSpyStagingRoom *game )
{
	CustomMatchPreferences pref;
	askHost( "PlayerTemplate", pref.getPreferredFaction() );
	askHost( "Color", pref.getPreferredColor() );
	askHost( "NAT", OptionPreferences().getFirewallBehavior() );
	if (TankSkin_localLoadout() != 0)
		askHost( "Skins", TankSkin_slotField( TankSkin_localLoadout() ).str() + 1 );		// the field without its leading comma
	askHost( "Ping", TheGameSpyInfo->getPingString().str() );
	// setting them again looks whether the map is here
	game->setMapCRC( game->getMapCRC() );
	game->setMapSize( game->getMapSize() );
}

/// what the room is now is nobody's news
static void startChanges( void )
{
	std::vector<UnicodeString> lines;
	s_changes.reset();
	s_changes.diffAndUpdate( room(), lines );
}

void onlineRoomEnter( Bool coop )
{
	GameSpyStagingRoom *game = room();
	TheGameSpyInfo->setCurrentGroupRoom( 0 );
	onlinePlayEndSearch();		// the service leaves a player who takes a room in its queue
	s_live = TRUE;
	s_coop = coop;
	s_seated = s_startHeld = FALSE;
	s_modeHeard = HOST_MODE_CLASSIC;
	s_enteredAt = Clock_Milliseconds();
	stopCountdown();

	TheMapCache->updateCache();
	game->getSlot( 0 )->setAccept();
	if (hosting())
		openHosted( game );
	else
		askForSeat( game );
	startChanges();
	TheGameSpyInfo->setGameOptions();
	DEBUG_LOG(("ONLINE ROOM entered host=%d coop=%d map=%s\n", (Int)hosting(), (Int)coop, game->getMap().str()));
	if (s_coop)
		openCoop();
	else
		onlineRoomShow();
}

Bool onlineRoomLive( void )
{
	return s_live;
}

Bool onlineRoomOpen( void )
{
	return roomPanelIsOpen();
}

UnicodeString onlineRoomLine( void )
{
	Int taken = 0, seats = 0;
	for (Int seat = 0; seat < MAX_SLOTS; ++seat)
	{
		const GameSlot *slot = room()->getConstSlot( seat );
		taken += slot->isOccupied() ? 1 : 0;
		seats += slot->getState() != SLOT_CLOSED ? 1 : 0;
	}
	UnicodeString line;
	line.format( u"%s \x00B7 %d / %d", room()->getGameName().str(), taken, seats );
	return line;
}

void onlineRoomPeople( std::vector<OnlinePartyMember> &people )
{
	for (Int seat = 0; s_live && seat < MAX_SLOTS; ++seat)
	{
		const GameSlot *slot = room()->getConstSlot( seat );
		if (!slot->isHuman())
			continue;
		OnlinePartyMember person;
		person.id = accountOf( *slot );
		person.nick = nickOf( *slot );
		people.push_back( person );
	}
}

//-------------------------------------------------------------------------------------------------
// The picks.  The host's go straight into the room; a guest's own show at once and wait for his word.
//-------------------------------------------------------------------------------------------------

/// the host's change: everybody has the room as it is, and is ready for it anew
static void sendChanged( void )
{
	room()->resetAccepted();
	TheGameSpyInfo->setGameOptions();
}

static Bool isColorFree( const GameInfo *game, Int seat, Int color )
{
	for (Int other = 0; color >= 0 && other < MAX_SLOTS; ++other)
		if (other != seat && game->getConstSlot( other )->getColor() == color)
			return FALSE;
	return TRUE;
}

static Bool isSpotFree( const GameInfo *game, Int seat, Int spot )
{
	for (Int other = 0; spot >= 0 && other < MAX_SLOTS; ++other)
		if (other != seat && game->getConstSlot( other )->getStartPos() == spot)
			return FALSE;
	return TRUE;
}

static void pickColor( Int seat, Int color )
{
	GameInfo *game = room();
	GameSlot *slot = game->getSlot( seat );
	if (color == slot->getColor() || !isColorFree( game, seat, color ))
		return;
	slot->setColor( color );
	if (!hosting())
	{
		askHost( "Color", color );
		return;
	}
	CaptainSyncTeam( game, seat );
	TheGameSpyInfo->setGameOptions();		// nobody has to be ready again for a colour
}

static void pickTeam( Int seat, Int team )
{
	GameInfo *game = room();
	if (team == game->getSlot( seat )->getTeamNumber())
		return;
	if (!hosting())
	{
		game->getSlot( seat )->setTeamNumber( team );
		askHost( "Team", team );
		return;
	}
	RoomSeatToTeam( game, seat, team );
	CaptainSyncAllTeams( game );
	sendChanged();
}

static void pickArmy( Int seat, Int playerTemplate )
{
	GameInfo *game = room();
	GameSlot *slot = game->getSlot( seat );
	const Int before = slot->getPlayerTemplate();
	if (playerTemplate == before)
		return;
	slot->setPlayerTemplate( playerTemplate );
	if (before == PLAYERTEMPLATE_OBSERVER || playerTemplate == PLAYERTEMPLATE_OBSERVER)
	{
		pickColor( seat, -1 );
		pickTeam( seat, -1 );
		slot->setStartPos( -1 );
	}
	if (!hosting())
	{
		askHost( "PlayerTemplate", playerTemplate );
		return;
	}
	CaptainSyncTeam( game, seat );
	sendChanged();
}

static void pickStart( Int seat, Int spot )
{
	GameInfo *game = room();
	GameSlot *slot = game->getSlot( seat );
	if (spot == slot->getStartPos())
		return;
	// a Direct Strike seat, open or a computer's: the host takes it, a guest only asks
	const Bool lane = spot >= 0 && IsDirectStrikeMap( game->getMap() );
	if (lane ? hosting() && !DirectStrikeTakeSeat( game, seat, spot ) : !isSpotFree( game, seat, spot ))
		return;
	if (!lane)
		slot->setStartPos( spot );
	if (!hosting())
	{
		askHost( "StartPos", spot );
		return;
	}
	CaptainSyncTeam( game, seat );
	sendChanged();
}

static void pickHandicap( Int seat, Int percent )
{
	GameInfo *game = room();
	if (percent == game->getSlot( seat )->getHandicap())
		return;
	if (!hosting())
	{
		askHost( "Handicap", percent );
		return;
	}
	if (!ApplyHandicapRequest( game, game->getSlot( seat ), percent ))
		return;
	CaptainSyncTeam( game, seat );
	sendChanged();
}

static void pickPersona( Int seat, Int persona )
{
	GameSlot *slot = room()->getSlot( seat );
	const Int before = slot->getAIPersonality();
	if (persona == before)
		return;
	slot->setAIPersonality( persona );
	// options past the budget come back empty and are never sent: nobody else would have the pick
	if (GameInfoToAsciiString( room() ).isEmpty())
	{
		slot->setAIPersonality( before );
		return;
	}
	sendChanged();
}

/// the seat as the host picks it.  An empty one stays in the team it was in, so a room's teams keep their sizes
static void pickOccupant( Int seat, Int pick )
{
	GameSlot *slot = room()->getSlot( seat );
	if (slot->isHuman())
		sendTo( nickOf( *slot ), "KICK/", "true" );
	else if (SlotPickOf( slot ) == pick)
		return;
	const Int team = slot->getTeamNumber();
	SlotApplyPick( slot, pick );
	slot->setTeamNumber( team );
	sendChanged();
}

static void sit( Int seat )
{
	const GameInfo *game = room();
	if (!IsDirectStrikeMap( game->getMap() ))
	{
		pickTeam( game->getLocalSlotNum(), game->getConstSlot( seat )->getTeamNumber() );
		return;
	}
	Int seatOf[ DSLOBBY_SEATS ], slotAt[ DSLOBBY_SEATS ];
	DirectStrikeSeats( game, seatOf, slotAt );
	if (seat < DSLOBBY_SEATS)
		pickStart( game->getLocalSlotNum(), seatOf[ seat ] );
}

/** The host's generated map made again for the seats taken, and those seats put under the mode's rules.  TRUE when
	* that changed the room, which everybody then has. */
static Bool fitRoom( void )
{
	GameSpyStagingRoom *game = room();
	if (!hosting())
		return FALSE;
	Bool changed = FALSE;
	switch (modeOf( game ))
	{
		case HOST_MODE_DIRECT_STRIKE:
			changed = FitDirectStrikeRoom( game );
			changed = FitRandomMapToRoom( game ) || changed;
			break;
		// a new map clears the start spots, which these two deal out again
		case HOST_MODE_APOCALYPSE:
			changed = FitApocalypseRoom( game );
			changed = FitRandomMapToRoom( game ) || changed;
			changed = FitApocalypseRoom( game ) || changed;
			break;
		case HOST_MODE_AOD:
			changed = FitAodRoom( game );
			changed = FitRandomMapToRoom( game ) || changed;
			changed = FitAodRoom( game ) || changed;
			break;
		case HOST_MODE_KOTH:
			changed = FitKothRoom( game );
			changed = FitRandomMapToRoom( game ) || changed;
			break;
		default:
			changed = FitSmallMapRoom( game );
			changed = FitDeathmatchRoom( game ) || changed;
			changed = FitRandomMapToRoom( game ) || changed;
			break;
	}
	if (changed)
		sendChanged();
	return changed;
}

//-------------------------------------------------------------------------------------------------
// START and READY.
//-------------------------------------------------------------------------------------------------

/// why the room as it stands cannot start, empty when it can; sides: how many would play against each other
static UnicodeString startRefusal( Int &sides )
{
	const GameSpyStagingRoom *game = room();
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
	else if (sides < least)
		words = TheGameText->fetch( "LAN:NeedMoreTeams" );
	return words;
}

static void pressStart( void )
{
	// a seat changed since the last pass: everybody gets the new map first
	if (fitRoom())
		return;
	const GameSpyStagingRoom *game = room();
	const Bool generated = isGeneratedMapPath( game->getMap() );
	Bool ready = TRUE, mapsHere = TRUE;
	for (Int seat = 0; seat < MAX_SLOTS; ++seat)
	{
		const GameSlot *slot = game->getConstSlot( seat );
		if (!slot->isHuman())
			continue;
		// a generated map that came out different on a seat splits the match at the first check, accepted or not
		const Bool missing = !slot->hasMap() && ( generated || ( !slot->isAccepted() && !mapTravels() ) );
		ready = ready && slot->isAccepted() && !( missing && generated );
		if (!missing)
			continue;
		tellMapMissing( slot );
		mapsHere = FALSE;
	}
	Int sides;
	const UnicodeString refusal = startRefusal( sides );
	if (!refusal.isEmpty())
	{
		tell( refusal );
		return;
	}
	if (sides < 2)
		tell( "GUI:SandboxMode" );
	if (ready)
	{
		enum { SECONDS_WITHOUT_A_SETTING = 5 };
		const Int seconds = TheMultiplayerSettings->getStartCountdownTimerSeconds();
		s_countdown = seconds > 0 ? seconds : (Int)SECONDS_WITHOUT_A_SETTING;
		showCountdown();
	}
	else if (mapsHere)
	{
		tell( "GUI:NotifiedStartIntent" );
		sendToRoom( "HWS/", "true" );
	}
}

static void launchHosted( void )
{
	PeerRequest req;
	req.peerRequestType = PeerRequest::PEERREQUEST_STARTGAME;
	TheGameSpyPeerMessageQueue->addRequest( req );
	// under maintenance the server may refuse the match: the host then launches on its game.start, as a guest does
	if (OnlineIsHostStartWaiting())
		s_startHeld = TRUE;
	else
		launch();
}

static void countDown( void )
{
	if (s_countdown <= 0 || Clock_Milliseconds() < s_countdownNext)
		return;
	if (--s_countdown > 0)
	{
		showCountdown();
		return;
	}
	stopCountdown();
	launchHosted();
}

/// a START held on the server's answer and refused: the room stays as it was, and the box says why
static void takeStartRefusal( void )
{
	AsciiString code, until;
	if (!s_startHeld || OnlineIsHostStartWaiting() || !OnlineTakeStartRefusal( code, until ))
		return;
	s_startHeld = FALSE;
	DEBUG_LOG(("ONLINE START refused code=%s\n", code.str()));
	if (code == "maintenance")
	{
		GSMessageBoxOk( TheGameText->fetch( "GUI:OnlineMaintenanceTitle" ), OnlineMaintenanceText( until ) );
		return;
	}
	UnicodeString word, why;
	word.translate( code );
	why.format( TheGameText->fetch( "GUI:OnlineStartRefused" ), word.str() );
	GSMessageBoxOk( TheGameText->fetch( "GUI:Error" ), why );
}

/// the local seat may still be changed: a guest's from the host's first list until he is ready, on a map he has or gets
static Bool seatOpen( void )
{
	const GameSlot *slot = mySlot();
	return hosting() || ( s_seated && slot && !slot->isAccepted() && ( slot->hasMap() || mapTravels() ) );
}

static void pressGo( void )
{
	savePicks();
	if (hosting())
	{
		if (!s_startHeld)
			pressStart();
		return;
	}
	if (!seatOpen())
		return;
	mySlot()->setAccept();
	sendTo( nickOf( *room()->getSlot( 0 ) ), "accept", "true" );
}

//-------------------------------------------------------------------------------------------------
// The bar.
//-------------------------------------------------------------------------------------------------

static void pressInvite( void )
{
	GameSpyToggleOverlay( GSOVERLAY_BUDDY );
}

static void lookAtSeat( Int seat )
{
	const GameSlot *slot = room()->getConstSlot( seat );
	SetLookAtPlayer( accountOf( *slot ), nickOf( *slot ) );
	GameSpyToggleOverlay( GSOVERLAY_PLAYERINFO );
}

/// a friend is written to in the friends' box; another player reads the room
static void writeToSeat( Int seat )
{
	const Int account = accountOf( *room()->getConstSlot( seat ) );
	std::vector<OnlineFriend> friends;
	OnlineGetFriends( friends );
	for (size_t i = 0; i < friends.size(); ++i)
		if (friends[ i ].id == account && friends[ i ].status == ONLINE_FRIEND_ACCEPTED)
		{
			FriendsOpenBox( account );
			return;
		}
	roomPanelEscape();		// a phone's card covers the line
	onlineChatStand( ONLINE_CHAT_BY_ROOM );
	onlineChatShow( ONLINE_CHAT_ROOM );
}

static void befriendSeat( Int seat )
{
	OnlineAddFriend( nickOf( *room()->getConstSlot( seat ) ) );
}

static const RoomPanelActions ACTIONS = { sendChanged, pickArmy, pickColor, pickTeam, pickStart, pickHandicap, pickPersona, pickOccupant, sit,
	pressGo, onlineRoomLeave, fold, pressInvite, lookAtSeat, writeToSeat, befriendSeat };

static void showBar( void )
{
	GameSpyStagingRoom *game = room();
	RoomPanelFacts facts;
	facts.game = game;
	facts.name = game->getGameName();
	facts.hostMode = modeOf( game );
	facts.mode = LobbyModeName( facts.hostMode );
	AsciiString name, city;
	OnlineGetServerInfo( name, city, facts.serverPing );
	WideChar place[ 128 ];
	WideCharFromUtf8( city.str(), place, ARRAY_SIZE( place ) );
	facts.server = city.isNotEmpty() ? UnicodeString( place ) : LobbyServerLabel();
	// the seats' round trips to the server, from their cards: every match goes through it
	for (Int seat = 0; seat < MAX_SLOTS; ++seat)
	{
		OnlinePlayerInfo card;
		if (game->getConstSlot( seat )->isHuman() && OnlineGetPlayerInfo( nickOf( *game->getConstSlot( seat ) ), card ))
			facts.seatPing[ seat ] = card.ping;
	}
	facts.locked = game->getHasPassword();
	facts.hosting = hosting();
	facts.mayWatch = game->getAllowObservers();
	facts.rulesFixed = game->getUseStats() != 0;
	facts.seatOpen = seatOpen();
	facts.keyLive = facts.seatOpen && !s_startHeld;
	roomPanelTick( facts );
	onlineChatStand( TouchUI_enabled() && roomPanelBusy() ? ONLINE_CHAT_AWAY : ONLINE_CHAT_BY_ROOM );
}

void onlineRoomShow( void )
{
	if (!s_live || s_coop || s_parent == NULL || roomPanelIsOpen())
		return;
	roomPanelOpen( s_parent, &ACTIONS );
	showBar();
	TheWindowManager->winSetFocus( s_parent );		// a phone's chat stays shut, and Back is still the bar's
	if (!TouchUI_enabled())
		onlineChatShow( ONLINE_CHAT_ROOM );
}

Bool onlineRoomEscape( void )
{
	if (!roomPanelIsOpen())
		return FALSE;
	if (!roomPanelEscape())
		fold();
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
// A co-op mission's room (COOP-MISSIONS.md).  The owner, 2026-12-05: it does not use the custom game's.  A box over
// everything draws the mission, the two seats and the keys START (the host's, live once the partner has accepted) or
// ACCEPT, INVITE (the friends box, whose INVITE asks into this room) and BACK.
//-------------------------------------------------------------------------------------------------
enum CoopKey { COOP_KEY_GO, COOP_KEY_INVITE, COOP_KEY_LEAVE, COOP_KEY_COUNT };
enum { COOP_TEXT_TITLE, COOP_TEXT_SEATS, COOP_TEXT_KEYS = COOP_TEXT_SEATS + COOP_SEATS, COOP_TEXT_COUNT = COOP_TEXT_KEYS + COOP_KEY_COUNT };
enum { COOP_BOX_H = 520, COOP_MAP = 320, COOP_SEAT_H = 96, COOP_GAP = 16 };
static GameWindow *s_coopWindow = NULL;
static DisplayString *s_coopTexts[ COOP_TEXT_COUNT ];
static Bool s_coopPressed = FALSE;

static DisplayString *coopText( Int slot, const UnicodeString &words, GameFont *font )
{
	DisplayString *&s = s_coopTexts[ slot ];
	if (s == NULL)
		s = TheDisplayStringManager->newDisplayString();
	if (font && s->getFont() != font)
		s->setFont( font );
	if (s->getText().compare( words ) != 0)
		s->setText( words );
	return s;
}

static IRegion2D coopBox1080( void )
{
	return UIStyle::boxRect1080( UIStyle::BOX_LIST, COOP_BOX_H, FALSE );
}

static IRegion2D coopMap1080( const IRegion2D &box )
{
	const Int left = box.lo.x + UIStyle::BOX_PAD, top = box.lo.y + UIStyle::BOX_HEAD + COOP_GAP;
	return { { left, top }, { left + COOP_MAP, top + COOP_MAP } };
}

static IRegion2D coopSeat1080( const IRegion2D &box, Int seat )
{
	const IRegion2D map = coopMap1080( box );
	const Int top = map.lo.y + seat * ( COOP_SEAT_H + COOP_GAP );
	return { { map.hi.x + UIStyle::BOX_PAD, top }, { box.hi.x - UIStyle::BOX_PAD, top + COOP_SEAT_H } };
}

static IRegion2D coopScreen( const IRegion2D &at )
{
	return UIStyle::boardRect( at.lo.x, at.lo.y, at.hi.x, at.hi.y );
}

/// START waits for the partner's accept
static Bool coopKeyEnabled( Int key )
{
	if (key != COOP_KEY_GO)
		return TRUE;
	const GameSlot *partner = room()->getConstSlot( 1 );
	return hosting() ? !s_startHeld && partner->isHuman() && partner->isAccepted() : seatOpen();
}

static void coopPress( Int key )
{
	if (!coopKeyEnabled( key ))
		return;
	DEBUG_LOG(("ONLINE COOP room key=%d host=%d\n", key, (Int)hosting()));
	if (key == COOP_KEY_INVITE)
		pressInvite();
	else if (key == COOP_KEY_GO)
		pressGo();
	else
		onlineRoomLeave();
}

static void drawCoopSeat( const IRegion2D &at, Int seat )
{
	enum { INDENT = 20, BADGE_GAP = 8, MARK = 24 };
	const GameSlot *slot = room()->getConstSlot( seat );
	const Bool mine = seat == room()->getLocalSlotNum();
	TheDisplay->drawFillRect( at.lo.x, at.lo.y, at.hi.x - at.lo.x, at.hi.y - at.lo.y, GameMakeColor( 0, 0, 0, slot->isHuman() ? 150 : 90 ) );
	if (mine)
		UIStyle::litEdge( at, UIStyle::GOLD );
	else
		TheDisplay->drawOpenRect( at.lo.x, at.lo.y, at.hi.x - at.lo.x, at.hi.y - at.lo.y, 1.0f, UIStyle::FRAME );
	if (!slot->isHuman())
		return;
	const Int middle = ( at.lo.y + at.hi.y ) / 2, inset = UIStyle::px( (Real)INDENT );
	DisplayString *name = coopText( COOP_TEXT_SEATS + seat, slot->getName(), UIStyle::menuFont( UIStyle::MENU_TEXT_KEY, TRUE ) );
	Int wide, tall;
	name->getSize( &wide, &tall );
	name->draw( at.lo.x + inset, middle - tall / 2, mine ? UIStyle::GOLD : UIStyle::INK, UIStyle::SHADOW );
	UIStyle::drawBadges( nickOf( *slot ), at.lo.x + inset + wide + UIStyle::px( (Real)BADGE_GAP ), middle, tall );
	const Int mark = UIStyle::px( (Real)MARK );
	const IRegion2D tick = { { at.hi.x - inset - mark, middle - mark / 2 }, { at.hi.x - inset, middle + mark / 2 } };
	if (!slot->isAccepted())
	{
		TheDisplay->drawOpenRect( tick.lo.x, tick.lo.y, mark, mark, 1.0f, UIStyle::FRAME );
		return;
	}
	TheDisplay->drawFillRect( tick.lo.x, tick.lo.y, mark, mark, UIStyle::withAlpha( UIStyle::ACTIVE, 60 ) );
	UIStyle::litEdge( tick, UIStyle::ACTIVE );
}

static void drawCoop( GameWindow *window, WinInstanceData *instData )
{
	const GameSpyStagingRoom *game = room();
	UIStyle::shell();
	if (game->getCoopKind() <= 0)
		return;		// a joiner before the host's options: the backdrop alone
	const IRegion2D board = coopBox1080();
	const IRegion2D box = coopScreen( board );
	UIStyle::boxShell( box, coopText( COOP_TEXT_TITLE, CoopMissionLabel( game->getCoopKind(), game->getCoopCampaign(),
		game->getCoopMission(), game->getCoopDifficulty(), game->getCoopGeneral() ), NULL ), FALSE );
	UIStyle::boxFootRule( box );

	// the side's mission picture, as its load screen shows: never the map, a mission is not picked by its map
	const IRegion2D map = coopScreen( coopMap1080( board ) );
	TheDisplay->drawFillRect( map.lo.x, map.lo.y, map.hi.x - map.lo.x, map.hi.y - map.lo.y, GameMakeColor( 0, 0, 0, 150 ) );
	const Campaign *campaign = TheCampaignManager->findCampaign( game->getCoopCampaign() );
	AsciiString picture;
	picture.format( "MissionLoad_%s", campaign ? campaign->getSide().str() : "" );
	UIStyle::coverImage( TheMappedImageCollection->findImageByName( picture ), map.lo.x, map.lo.y, map.hi.x - map.lo.x, map.hi.y - map.lo.y );
	TheDisplay->drawOpenRect( map.lo.x, map.lo.y, map.hi.x - map.lo.x, map.hi.y - map.lo.y, 1.0f, UIStyle::FRAME );
	for (Int seat = 0; seat < COOP_SEATS; ++seat)
		drawCoopSeat( coopScreen( coopSeat1080( board, seat ) ), seat );

	const ICoord2D mouse = TheMouse->getMouseStatus()->pos;
	const char *const words[ COOP_KEY_COUNT ] = { hosting() ? "GUI:Start" : "GUI:Accept", "GUI:FriendInvite", "GUI:Back" };
	for (Int key = 0; key < COOP_KEY_COUNT; ++key)
	{
		const IRegion2D at = coopScreen( UIStyle::boxKeyRect1080( board, key ) );
		const Bool hovered = mouse.x >= at.lo.x && mouse.x < at.hi.x && mouse.y >= at.lo.y && mouse.y < at.hi.y;
		const Bool pressed = hovered && TheMouse->getMouseStatus()->leftState == MBS_Down;
		UIStyle::menuKey( at, coopText( COOP_TEXT_KEYS + key, UIStyle::capitals( TheGameText->fetch( words[ key ] ) ), NULL ),
			!coopKeyEnabled( key ) ? UIStyle::KEY_DISABLED : pressed ? UIStyle::KEY_PRESSED : hovered ? UIStyle::KEY_HOVER
			: UIStyle::KEY_NORMAL, key == COOP_KEY_GO );
	}
}

/// nothing of the page under it sees the mouse or the keys
static WindowMsgHandledType coopInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	if (msg == GWM_CHAR && BitTest( mData2, KEY_STATE_UP ))
	{
		if (mData1 == KEY_ESC)
			coopPress( COOP_KEY_LEAVE );
		else if (mData1 == KEY_ENTER || mData1 == KEY_KPENTER)
			coopPress( COOP_KEY_GO );
	}
	else if (msg == GWM_LEFT_DOWN)
		s_coopPressed = TRUE;
	else if (msg == GWM_LEFT_UP)
	{
		const Int x = (Int)( mData1 & 0xFFFF ), y = (Int)( ( mData1 >> 16 ) & 0xFFFF );
		const Bool pressed = s_coopPressed;
		s_coopPressed = FALSE;
		for (Int key = 0; pressed && key < COOP_KEY_COUNT; ++key)
		{
			const IRegion2D at = coopScreen( UIStyle::boxKeyRect1080( coopBox1080(), key ) );
			if (x < at.lo.x || x >= at.hi.x || y < at.lo.y || y >= at.hi.y)
				continue;
			coopPress( key );
			break;
		}
	}
	return MSG_HANDLED;
}

static WindowMsgHandledType coopSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	if (msg != GWM_INPUT_FOCUS)
		return GameWinDefaultSystem( window, msg, mData1, mData2 );
	if (mData1 == TRUE)
		*(Bool *)mData2 = TRUE;
	return MSG_HANDLED;
}

static void openCoop( void )
{
	if (s_coopWindow || s_parent == NULL)
		return;
	s_coopPressed = FALSE;
	fold();
	s_coopWindow = TheWindowManager->winCreate( NULL, WIN_STATUS_ENABLED, 0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), coopSystem );
	static const char *const NAME = "OnlineRoom.wnd:Coop";
	s_coopWindow->winGetInstanceData()->m_decoratedNameString = NAME;
	s_coopWindow->winSetWindowId( NAMEKEY( AsciiString( NAME ) ) );
	s_coopWindow->winSetDrawFunc( drawCoop );
	s_coopWindow->winSetInputFunc( coopInput );
	TheWindowManager->winSetFocus( s_coopWindow );
	DEBUG_LOG(("ONLINE COOP room screen open host=%d\n", (Int)hosting()));
}

static void closeCoop( void )
{
	if (s_coopWindow == NULL)
		return;
	TheWindowManager->winDestroy( s_coopWindow );
	s_coopWindow = NULL;
	for (Int i = 0; i < COOP_TEXT_COUNT; ++i)
	{
		if (s_coopTexts[ i ])
			TheDisplayStringManager->freeDisplayString( s_coopTexts[ i ] );
		s_coopTexts[ i ] = NULL;
	}
	if (s_parent)
		TheWindowManager->winSetFocus( s_parent );
}

/** NEXT MISSION in the co-op room the hub made for it (TheCoopContinue): the partner accepts once seated, the host
	* starts once the partner has, each once; then the sequel is over and the room is an ordinary one. */
static void continueCoop( void )
{
	if (!CoopContinueLive())
		return;
	const GameSlot *partner = room()->getConstSlot( 1 );
	if (hosting() ? !partner->isHuman() || !partner->isAccepted() : !seatOpen())
		return;
	if (hosting())
		DEBUG_LOG(("ONLINE COOP next: host starts\n"));
	else
		DEBUG_LOG(("ONLINE COOP next: partner accepts slot=%d\n", room()->getLocalSlotNum()));
	TheCoopContinue.until = 0;
	pressGo();
}

//-------------------------------------------------------------------------------------------------
// -online scripting.
//-------------------------------------------------------------------------------------------------

static void setByScript( const char *name, RoomRule rule, Int value )
{
	const Bool live = RoomRuleMayChange( room(), rule ) && !room()->getUseStats();
	if (live)
	{
		RoomRuleSet( room(), rule, value );
		sendChanged();
	}
	DEBUG_LOG(("ONLINE OPTION %s live=%d on=%d\n", name, (Int)live, RoomRuleValue( room(), rule )));
}

/// -onlineoptions, a comma between the words, on a room its second player has just sat down in
static void setOptionsByScript( const char *wanted )
{
	GameSpyStagingRoom *game = room();
	// One Flag and Nomad are modes and no rules: on as the pick at Create Game would have them
	if (strstr( wanted, "captain" ))
	{
		game->setCaptain( TRUE );
		CaptainSyncAllTeams( game );
		sendChanged();
		DEBUG_LOG(("ONLINE OPTION captain live=1 on=%d\n", (Int)game->getCaptain()));
	}
	if (strstr( wanted, "smallmap" ))
	{
		game->setSmallMap( TRUE );
		sendChanged();
		DEBUG_LOG(("ONLINE OPTION smallmap live=1 on=%d\n", (Int)game->getSmallMap()));
	}
	if (strstr( wanted, "prorules" ))
		setByScript( "prorules", ROOM_RULE_PRO, !game->getProRules() );
	if (strstr( wanted, "daynight" ))
		setByScript( "daynight", ROOM_RULE_DAY_NIGHT, !game->getDayNight() );
	if (const char *limit = strstr( wanted, "unitlimit" ))
	{
		const Int most = atoi( limit + strlen( "unitlimit" ) );
		setByScript( "unitlimit", ROOM_RULE_UNITS, most > 0 ? most : (Int)UNIT_LIMIT_AUTO );
	}
	if (const char *speed = strstr( wanted, "speed" ))
		setByScript( "speed", ROOM_RULE_SPEED, atoi( speed + strlen( "speed" ) ) );
	if (strstr( wanted, "randommap" ))
	{
		const RoomRandomPick pick = RoomRandomPickRemembered();
		const Bool live = !game->getUseStats() && SetRoomRandomMap( game, pick.size, pick.kind );
		if (live)
			sendChanged();
		DEBUG_LOG(("ONLINE OPTION randommap live=%d map=%s\n", (Int)live, game->getMap().str()));
	}
}

/** -onlinesay says its line once a second player is seated, so somebody reads it.  -onlineoptions team<n>, any seat:
	* its team once, before it accepts.  A -onlinejoin joiner accepts whenever READY is live.  The -onlinehost host sets
	* the other options with the second player there, and with -onlinestart N presses START once N players sit in the
	* room and all of them have accepted.  One step a pass, each once a run. */
static void runScript( void )
{
	static Bool s_said = FALSE, s_teamPicked = FALSE, s_optionsSet = FALSE, s_started = FALSE;
	GameSpyStagingRoom *game = room();
	Int seated = 0, accepted = 0;
	for (Int seat = 0; seat < MAX_SLOTS; ++seat)
	{
		const GameSlot *slot = game->getConstSlot( seat );
		seated += slot->isHuman() ? 1 : 0;
		accepted += slot->isHuman() && slot->isAccepted() ? 1 : 0;
	}
	const char *wanted = TheGlobalData->m_onlineOptions.str(), *team = strstr( wanted, "team" );
	if (!s_said && seated >= 2 && TheGlobalData->m_onlineSay.isNotEmpty())
	{
		s_said = TRUE;
		TheGameSpyInfo->sendChat( UnicodeString( MultiByteToWideCharSingleLine( TheGlobalData->m_onlineSay.str() ).c_str() ), FALSE, NULL );
		DEBUG_LOG(("ONLINE SAY where=staging text=%s\n", TheGlobalData->m_onlineSay.str()));
	}
	if (!s_teamPicked && team && seatOpen())
	{
		s_teamPicked = TRUE;
		pickTeam( game->getLocalSlotNum(), atoi( team + strlen( "team" ) ) );
		DEBUG_LOG(("ONLINE OPTION team slot=%d team=%d\n", game->getLocalSlotNum(), mySlot()->getTeamNumber()));
	}
	else if (!hosting())
	{
		if (TheGlobalData->m_onlineJoinGame.isEmpty() || !seatOpen())
			return;
		DEBUG_LOG(("ONLINE ACCEPT slot=%d\n", game->getLocalSlotNum()));
		pressGo();
	}
	else if (!s_optionsSet && TheGlobalData->m_onlineOptions.isNotEmpty())
	{
		if (seated < 2)
			return;
		s_optionsSet = TRUE;
		setOptionsByScript( wanted );
	}
	else if (!s_started && TheGlobalData->m_onlineHostGame.isNotEmpty() && TheGlobalData->m_onlineStart >= 2
		&& seated >= TheGlobalData->m_onlineStart && accepted == seated)
	{
		s_started = TRUE;
		DEBUG_LOG(("ONLINE START players=%d\n", seated));
		pressStart();
	}
}

//-------------------------------------------------------------------------------------------------
// What comes in.
//-------------------------------------------------------------------------------------------------

/// a joiner learns the mode with the host's options, which can come after his room opened
static void logMode( const GameSpyStagingRoom *game )
{
	const Int mode = modeOf( game );
	if (mode == s_modeHeard)
		return;
	s_modeHeard = mode;
	const char *map = game->getMap().str();
	if (mode == HOST_MODE_COOP)
		DEBUG_LOG(("ONLINE COOP joiner room map=%s campaign=%s mission=%d\n", map, game->getCoopCampaign().str(), game->getCoopMission()));
	else if (mode == HOST_MODE_KOTH)
		DEBUG_LOG(("ONLINE KOTH joiner room map=%s target=%d minutes=%d\n", map, game->getKothTarget(), game->getKothMinutes()));
	else if (LobbyMapMode( game->getMap() ) != HOST_MODE_CLASSIC)
		DEBUG_LOG(("ONLINE %s joiner room map=%s\n", mode == HOST_MODE_DIRECT_STRIKE ? "DIRECTSTRIKE" : mode == HOST_MODE_APOCALYPSE ? "APOCALYPSE" : "AOD", map));
}

/// the room as its host has it
static void takeSlotList( const PeerResponse &resp )
{
	GameSpyStagingRoom *game = room();
	if (hosting() || !game->getSlot( 0 )->isPlayer( resp.nick.c_str() ))
		return;
	const Bool wasIn = mySlot() != NULL;
	const UnsignedInt mapBefore = game->getMapCRC();
	AsciiString options = resp.commandOptions.c_str();
	options.trim();
	if (!ParseAsciiStringToGameInfo( game, options ))
	{
		DEBUG_LOG(("Options are bad!  bailing!\n"));
		return;
	}
	const GameSlot *mine = mySlot();
	if (mine == NULL)
	{
		if (!s_seated)
			return;		// his seat comes with the next one
		DEBUG_LOG(("Can't see ourselves in slotlist %s\n", options.str()));
		SendStagingLeaveReason( "DROPPED", AsciiString::TheEmptyString );
		leaveWith( "GUI:GSErrorTitle", "GUI:GSKicked" );
		return;
	}
	logMode( game );
	if (mapBefore != game->getMapCRC() || !wasIn)
	{
		sendTo( nickOf( *game->getSlot( 0 ) ), "MAP", mine->hasMap() ? "1" : "0" );
		if (!mine->hasMap())
			tellMapMissing( NULL );
	}
	if (s_seated)
		return;
	s_seated = TRUE;
	startChanges();
}

/// a guest's wish, granted by the host as far as the room allows
static void takeWish( Int seat, const PeerResponse &resp )
{
	GameSpyStagingRoom *game = room();
	GameSpyGameSlot *slot = game->getGameSpySlot( seat );
	AsciiString options = resp.commandOptions.c_str(), key;
	options.trim();
	options.nextToken( &key, "=" );
	const char *words = options.isNotEmpty() ? options.str() + 1 : "";
	const Int value = atoi( words );
	const Bool plays = slot->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER;
	DEBUG_LOG(("GameOpt request: key=%s, val=%s from player %d\n", key.str(), words, seat));

	Bool granted = FALSE, anew = TRUE;		// anew: everybody has to be ready again
	if (key == "Color")
	{
		anew = FALSE;
		granted = value >= -1 && value < TheMultiplayerSettings->getNumColors() && value != slot->getColor() && plays;
		if (granted && isColorFree( game, seat, value ))
			slot->setColor( value );
	}
	else if (key == "PlayerTemplate")
	{
		granted = IsValidPlayerTemplatePick( value ) && value != slot->getPlayerTemplate();
		if (granted)
		{
			const PlayerTemplate *army = ThePlayerTemplateStore->getNthPlayerTemplate( value );
			slot->setPlayerTemplate( game->oldFactionsOnly() && army && !army->isOldFaction() ? (Int)PLAYERTEMPLATE_RANDOM : value );
			if (value == PLAYERTEMPLATE_OBSERVER)
			{
				slot->setColor( -1 );
				slot->setStartPos( -1 );
				slot->setTeamNumber( -1 );
			}
		}
	}
	else if (key == "StartPos")
	{
		// a Direct Strike seat is its start: a player moves to an open seat or swaps with a computer
		if (IsDirectStrikeMap( game->getMap() ))
			granted = DirectStrikeTakeSeat( game, seat, value );
		else
		{
			granted = value >= -1 && value < MAX_SLOTS && value != slot->getStartPos() && plays;
			if (granted && isSpotFree( game, seat, value ))
				slot->setStartPos( value );
		}
	}
	else if (key == "Team")
	{
		granted = value >= -1 && value < MAX_SLOTS / 2 && value != slot->getTeamNumber() && plays;
		if (granted)
			RoomSeatToTeam( game, seat, value );
	}
	else if (key == "Handicap")
		granted = ApplyHandicapRequest( game, slot, value );
	else if (key == "IP")
	{
		granted = (UnsignedInt)value != slot->getIP();
		if (granted)
			slot->setIP( (UnsignedInt)value );
	}
	else if (key == "Skins")
	{
		anew = FALSE;		// drawing only
		granted = ApplySkinRequest( game, slot, TankSkin_fromSlotField( words ) );
	}
	else if (key == "NAT")
	{
		anew = FALSE;
		granted = value >= FirewallHelperClass::FIREWALL_MIN && value <= FirewallHelperClass::FIREWALL_MAX;
		if (granted)
			slot->setNATBehavior( (FirewallHelperClass::FirewallBehaviorType)value );
	}
	else if (key == "Ping")
	{
		anew = FALSE;
		granted = TRUE;
		slot->setPingString( words );
	}
	if (!granted)
	{
		DEBUG_LOG(("Rejecting %s=%s of slot %d\n", key.str(), words, seat));
		return;
	}
	// one flag: a seat's pick goes to its teammates, and one that changed team takes its new team's
	if (key == "Team")
		CaptainSyncAllTeams( game );
	else if (key == "Color" || key == "PlayerTemplate" || key == "StartPos" || key == "Handicap")
		CaptainSyncTeam( game, seat );
	if (anew)
		game->resetAccepted();
	TheGameSpyInfo->setGameOptions();
	DEBUG_LOG(("Slot list updated to %s\n", GameInfoToAsciiString( game ).str()));
}

static void takePlayerMessage( const PeerResponse &resp )
{
	const std::string &command = resp.command;
	if (command == "STATS")
	{
		const PSPlayerStats stats = TheGameSpyPSMessageQueue->parsePlayerKVPairs( resp.commandOptions.c_str() );
		if (stats.id && TheGameSpyPSMessageQueue->findPlayerStatsByID( stats.id ).id == 0)
			TheGameSpyPSMessageQueue->trackPlayerStats( stats );
		return;
	}
	GameSpyStagingRoom *game = room();
	const Int seat = game->getSlotNum( resp.nick.c_str() );
	AsciiString words = resp.commandOptions.c_str();
	words.trim();
	if (seat == 0 && !hosting() && command == "KICK")
	{
		DEBUG_LOG(("We were kicked: reason was '%s'\n", words.str()));
		leaveWith( "GUI:GSErrorTitle", words == "GameStarted" ? "GUI:GSKickedGameStarted" : words == "GameFull" ? "GUI:GSKickedGameFull" : "GUI:GSKicked" );
		return;
	}
	if (seat <= 0 || !hosting())
		return;
	if (command == "accept")
	{
		game->getSlot( seat )->setAccept();
		TheGameSpyInfo->setGameOptions();
	}
	else if (command == "MAP")
	{
		const Bool here = atoi( words.str() ) != 0;
		game->getSlot( seat )->setMapAvailability( here );
		if (!here)
			tellMapMissing( game->getSlot( seat ) );
	}
	else if (command == "REQ")
		takeWish( seat, resp );
}

static void takeRoomMessage( const PeerResponse &resp )
{
	const std::string &command = resp.command;
	GameSpyStagingRoom *game = room();
	const Bool fromHost = game->getSlot( 0 )->isPlayer( resp.nick.c_str() );
	if (command == "SL")
		takeSlotList( resp );
	else if (command == "LEFT")
	{
		// a joiner gave up on a check of its own; the host is the one who can act on why
		AsciiString detail = resp.commandOptions.c_str(), reason;
		detail.nextToken( &reason, " " );
		detail.trim();
		DEBUG_LOG(("Staging: %s left on its own check: %s '%s'\n", resp.nick.c_str(), reason.str(), detail.str()));
		const char *label = reason == "NOHOST" ? "GUI:JoinerLeftNoHost" : reason == "NOSLOTLIST" ? "GUI:JoinerLeftNoSlotList"
			: reason == "DROPPED" ? "GUI:JoinerLeftDropped" : NULL;
		if (label == NULL || !hosting())
			return;
		UnicodeString line;
		line.format( TheGameText->fetch( label ), resp.nick.c_str(), detail.str() );
		tell( line );
	}
	else if (command == "STC")
	{
		const Int seconds = atoi( resp.commandOptions.c_str() );
		if (seconds > 0)
		{
			if (fromHost && !hosting())
				LobbyStartModalShow( seconds, cancelStart );
		}
		else if (TheGameSpyInfo->getLocalName().compareNoCase( resp.nick.c_str() ) != 0 && countingDown())
		{
			stopCountdown();
			tellOf( "GUI:LobbyStartCancelled", resp.nick.c_str() );
		}
	}
	else if (command == "HWS")
	{
		const GameSlot *mine = mySlot();
		if (fromHost && mine && !mine->isAccepted())
			tell( "GUI:HostWantsToStart" );
	}
	else if (strcasecmp( command.c_str(), "Pings" ) == 0 && !hosting())
	{
		AsciiString pings = resp.commandOptions.c_str();
		for (Int seat = 0; seat < MAX_SLOTS; ++seat)
		{
			AsciiString ping;
			pings.nextToken( &ping, "," );
			ping.trim();
			game->getGameSpySlot( seat )->setPingString( ping );
		}
	}
}

/// somebody came: the host gives him the first open seat, which stays in the team it was in
static void takeJoin( const PeerResponse &resp )
{
	PlayerInfo who;
	fillPlayerInfo( &resp, &who );
	TheGameSpyInfo->updatePlayerInfo( who );
	if (who.m_profileID && TheGameSpyPSMessageQueue->findPlayerStatsByID( who.m_profileID ).id == 0)
	{
		PSRequest req;
		req.requestType = PSRequest::PSREQUEST_READPLAYERSTATS;
		req.player.id = who.m_profileID;
		TheGameSpyPSMessageQueue->addRequest( req );
	}
	if (s_seated || ( hosting() && who.m_name.compareNoCase( TheGameSpyInfo->getLocalName() ) != 0 ))
		tellOf( "GUI:ChatRoomJoined", who.m_name );
	if (!hosting())
		return;
	GameSpyStagingRoom *game = room();
	Int open = 0;
	while (open < MAX_SLOTS && !game->getConstSlot( open )->isOpen())
		++open;
	if (open == MAX_SLOTS)
		sendTo( who.m_name, "KICK/", "GameFull" );
	else
	{
		UnicodeString name;
		name.translate( who.m_name );
		GameSlot seat;
		seat.setState( SLOT_PLAYER, name );
		seat.setIP( ntohl( resp.player.IP ) );
		seat.setTeamNumber( game->getConstSlot( open )->getTeamNumber() );
		game->setSlot( open, seat );
		game->resetAccepted();
	}
	TheGameSpyInfo->setGameOptions();
}

static void takeLeave( const PeerResponse &resp )
{
	if (hosting() && countingDown())
		cancelStart();
	TheGameSpyInfo->playerLeftGroupRoom( resp.nick.c_str() );
	GameSpyStagingRoom *game = room();
	const Int seat = game->getSlotNum( resp.nick.c_str() );
	if (seat == 0 && !hosting())
	{
		leaveWith( "GUI:HostLeftTitle", "GUI:RoomLeaveHost" );
		return;
	}
	if (seat < 0)
		return;
	tellOf( "GUI:ChatRoomLeft", resp.nick.c_str() );
	if (!hosting())
		return;
	GameSlot *slot = game->getSlot( seat );
	const Int team = slot->getTeamNumber();
	slot->setState( SLOT_OPEN );
	slot->setTeamNumber( team );
	sendChanged();
}

Bool onlineRoomTake( const PeerResponse &resp )
{
	if (!s_live)
		return FALSE;
	switch (resp.peerResponseType)
	{
		case PeerResponse::PEERRESPONSE_FAILEDTOHOST:
			tell( "GUI:GSFailedToHost" );
			return TRUE;
		case PeerResponse::PEERRESPONSE_GAMESTART:
			if (room()->isInGame())
				launch();
			return TRUE;
		case PeerResponse::PEERRESPONSE_PLAYERCHANGEDFLAGS:
		case PeerResponse::PEERRESPONSE_PLAYERINFO:
		{
			PlayerInfo who;
			fillPlayerInfo( &resp, &who );
			TheGameSpyInfo->updatePlayerInfo( who );
			if (resp.peerResponseType == PeerResponse::PEERRESPONSE_PLAYERINFO)
				TheGameSpyInfo->setGameOptions();		// his record goes out with the room
			return TRUE;
		}
		case PeerResponse::PEERRESPONSE_PLAYERJOIN:
			if (resp.player.roomType != StagingRoom)
				return FALSE;
			takeJoin( resp );
			return TRUE;
		case PeerResponse::PEERRESPONSE_PLAYERLEFT:
			takeLeave( resp );
			return TRUE;
		case PeerResponse::PEERRESPONSE_MESSAGE:
		{
			PlayerInfo who;
			who.m_name = resp.nick.c_str();
			who.m_profileID = resp.message.profileID;
			DEBUG_LOG(("ONLINE CHAT where=staging from=%s text=%s\n", resp.nick.c_str(), WideCharAsUtf8( resp.text.c_str() ).str()));
			onlineChatSaid( ONLINE_CHAT_ROOM, who, UnicodeString( resp.text.c_str() ) );
			return TRUE;
		}
		case PeerResponse::PEERRESPONSE_ROOMUTM:
			takeRoomMessage( resp );
			return TRUE;
		case PeerResponse::PEERRESPONSE_PLAYERUTM:
			takePlayerMessage( resp );
			return TRUE;
		default:
			return FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
// The PLAY module's calls.
//-------------------------------------------------------------------------------------------------

/// the first list comes over a player-to-player connection when a route is set, and at 300 ms of ping that can still be
/// coming up after ten seconds
static Bool hostIsSilent( void )
{
	enum { WAIT = 10 * SECOND, WAIT_WITH_ROUTE = 30 * SECOND };
	return !hosting() && !s_seated && TheGameSpyPeerMessageQueue->isConnected()
		&& Clock_Milliseconds() - s_enteredAt > (UnsignedInt)( TheTransportRoute ? WAIT_WITH_ROUTE : WAIT );
}

static void tellChanges( void )
{
	std::vector<UnicodeString> lines;
	s_changes.diffAndUpdate( room(), lines );
	for (size_t i = 0; i < lines.size() && !s_coop; ++i)		// a co-op room's seats and rules are the mission's
		tell( lines[ i ] );
}

void onlineRoomAttach( GameWindow *parent )
{
	s_parent = parent;
}

void onlineRoomTick( void )
{
	if (!s_live || s_parent == NULL || !TheShell->isAnimFinished())
		return;
	if (hostIsSilent())
	{
		DEBUG_LOG(("Haven't seen ourselves in slotlist\n"));
		SendStagingLeaveReason( "NOSLOTLIST", AsciiString::TheEmptyString );
		leaveWith( "GUI:HostLeftTitle", "GUI:RoomLeaveHost" );
		return;
	}
	if (TheGameSpyInfo->getCurrentGroupRoom() != 0)		// a chat room's answer that crossed the room's: the join gave it up
		TheGameSpyInfo->setCurrentGroupRoom( 0 );
	fitRoom();
	tellChanges();
	countDown();
	if (!s_live)
		return;
	takeStartRefusal();
	runScript();
	s_coop = s_coop || room()->getCoopKind() > 0;
	if (s_coop)
	{
		openCoop();
		continueCoop();
	}
	else if (roomPanelIsOpen())
		showBar();
}

void onlineRoomCutOff( void )
{
	if (s_live)
		endRoom();
}

void onlineRoomDetach( void )
{
	s_parent = NULL;
	roomPanelClose();
	closeCoop();
}

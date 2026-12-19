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
// Modified 2025-2026 by Olcay Seygan for Zero Hour Reforged; see the git history.
// Modified 2026 by İlyas Akın for the macOS/Linux port; see NOTICE.md and the git history.

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

///////////////////////////////////////////////////////////////////////////////////////
// FILE: WOLGameSetupMenu.cpp
// Author: Matt Campbell, December 2001
// Description: WOL Game Options Menu
///////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine
#include "Lib/Clock.h"

#include "Lib/WideCharFns.h"

#include "Common/GameEngine.h"
#include "Common/GameState.h"
#include "GameClient/GameText.h"
#include "Common/MultiplayerSettings.h"
#include "Common/Player.h"
#include "Common/PlayerTemplate.h"
#include "Common/RandomMapGenerator.h"
#include "Common/CustomMatchPreferences.h"
#include "GameClient/AnimateWindowManager.h"
#include "GameClient/InGameUI.h"
#include "GameClient/TankSkin.h"
#include "GameClient/WindowLayout.h"
#include "GameClient/Mouse.h"
#include "GameClient/Gadget.h"
#include "GameClient/Shell.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GadgetComboBox.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GadgetCheckBox.h"
#include "GameClient/GadgetRadioButton.h"
#include "GameClient/MapUtil.h"
#include "GameClient/EstablishConnectionsMenu.h"
#include "GameClient/GameWindowTransitions.h"
#include "GameNetwork/GameSpy/LobbyUtils.h"

#include "GameNetwork/GameSpy/BuddyDefs.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/GameSpy/PeerThread.h"
#include "GameNetwork/GameSpy/ThreadUtils.h"
#include "GameNetwork/GameSpy/PersistentStorageDefs.h"
#include "GameNetwork/GameSpy/PersistentStorageThread.h"
#include "GameNetwork/GameSpyOverlay.h"
#include "GameNetwork/Online/OnlineQueues.h"
#include "GameClient/UIStyle.h"
#include "GameClient/Display.h"
#include "GameClient/CampaignManager.h"
#include "GameClient/Image.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "Lib/WideCharFns.h"
#include "GameNetwork/NAT.h"
#include "GameNetwork/GUIUtil.h"
#include "GameLogic/AodDirector.h"
#include "GameLogic/DeathmatchDirector.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/GameSpy/GSConfig.h"
#include "GameNetwork/Transport.h"

void WOLDisplaySlotList( void );

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif

extern std::list<PeerResponse> TheLobbyQueuedUTMs;
extern void MapSelectorTooltip(GameWindow *window, WinInstanceData *instData,	UnsignedInt mouse);


#if defined(_DEBUG) || defined(_INTERNAL)
extern Bool g_debugSlots;
void slotListDebugLog(const char *fmt, ...)
{
	static char buf[1024];
	va_list va;
	va_start( va, fmt );
	vsnprintf(buf, 1024, fmt, va );
	va_end( va );
	buf[1023] = 0;

	DEBUG_LOG(("%s", buf));
	if (g_debugSlots)
	{
		UnicodeString msg;
		msg.translate(buf);
		TheGameSpyInfo->addText(msg, GameSpyColor[GSCOLOR_DEFAULT], NULL);
	}
}
#define SLOTLIST_DEBUG_LOG(x) slotListDebugLog x
#else
#define SLOTLIST_DEBUG_LOG(x) DEBUG_LOG(x)
#endif

/* A joiner that leaves on a check of its own used to vanish from the host's room with nothing said.  The
	 room UTM goes out before the leave on the same line, so the host still has it in his room; an older
	 host ignores a command he does not know. */
void SendStagingLeaveReason(const char *reason, const AsciiString& detail)
{
	PeerRequest req;
	req.peerRequestType = PeerRequest::PEERREQUEST_UTMROOM;
	req.UTM.isStagingRoom = TRUE;
	req.id = "LEFT/";
	AsciiString options = reason;
	if (!detail.isEmpty())
	{
		options.concat(' ');
		options.concat(detail);
	}
	req.options = options.str();
	TheGameSpyPeerMessageQueue->addRequest(req);
}

void SendStatsToOtherPlayers(const GameInfo *game)
{
	PeerRequest req;
	req.peerRequestType = PeerRequest::PEERREQUEST_UTMPLAYER;
	req.UTM.isStagingRoom = TRUE;
	req.id = "STATS/";
	AsciiString fullStr;
	PSPlayerStats fullStats = TheGameSpyPSMessageQueue->findPlayerStatsByID(TheGameSpyInfo->getLocalProfileID());
	PSPlayerStats subStats;
	subStats.id = fullStats.id;
	subStats.wins = fullStats.wins;
	subStats.losses = fullStats.losses;
	subStats.discons = fullStats.discons;
	subStats.desyncs = fullStats.desyncs;
	subStats.games = fullStats.games;
	subStats.locale = fullStats.locale;
	subStats.gamesAsRandom = fullStats.gamesAsRandom;
	GetAdditionalDisconnectsFromUserFile(&subStats);
	fullStr.format("%d %s", TheGameSpyInfo->getLocalProfileID(), TheGameSpyPSMessageQueue->formatPlayerKVPairs( subStats ).c_str());	// defect 13: was the std::string itself
	req.options = fullStr.str();

	Int localIndex = game->getLocalSlotNum();
	for (Int i=0; i<MAX_SLOTS; ++i)
	{
		const GameSlot *slot = game->getConstSlot(i);
		if (slot->isHuman() && i != localIndex)
		{
			AsciiString hostName;
			hostName.translate(slot->getName());
			req.nick = hostName.str();
			DEBUG_LOG(("SendStatsToOtherPlayers() - sending to '%s', data of\n\t'%s'\n", hostName.str(), req.options.c_str()));
			TheGameSpyPeerMessageQueue->addRequest(req);
		}
	}
}

// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////
static Bool isShuttingDown = false;
static Bool buttonPushed = false;
static char *nextScreen = NULL;
static Bool raiseMessageBoxes = false;
static Bool launchGameNext = FALSE;

// window ids ------------------------------------------------------------------------------
static NameKeyType parentWOLGameSetupID = NAMEKEY_INVALID;

static NameKeyType comboBoxPlayerID[MAX_SLOTS] = { NAMEKEY_INVALID,NAMEKEY_INVALID,
																											NAMEKEY_INVALID,NAMEKEY_INVALID,
																											NAMEKEY_INVALID,NAMEKEY_INVALID,
																											NAMEKEY_INVALID,NAMEKEY_INVALID };

static NameKeyType staticTextPlayerID[MAX_SLOTS] = { NAMEKEY_INVALID,NAMEKEY_INVALID,
																											NAMEKEY_INVALID,NAMEKEY_INVALID,
																											NAMEKEY_INVALID,NAMEKEY_INVALID,
																											NAMEKEY_INVALID,NAMEKEY_INVALID };

static NameKeyType buttonAcceptID[MAX_SLOTS] = { NAMEKEY_INVALID,NAMEKEY_INVALID,
																									NAMEKEY_INVALID,NAMEKEY_INVALID,
																									NAMEKEY_INVALID,NAMEKEY_INVALID,
																									NAMEKEY_INVALID,NAMEKEY_INVALID };

static NameKeyType comboBoxColorID[MAX_SLOTS] = { NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID };

static NameKeyType comboBoxPlayerTemplateID[MAX_SLOTS] = { NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID };

static NameKeyType comboBoxTeamID[MAX_SLOTS] = { NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID };
//static NameKeyType buttonStartPositionID[MAX_SLOTS] = { NAMEKEY_INVALID,NAMEKEY_INVALID,
//																										NAMEKEY_INVALID,NAMEKEY_INVALID,
//																										NAMEKEY_INVALID,NAMEKEY_INVALID,
//																										NAMEKEY_INVALID,NAMEKEY_INVALID };

static NameKeyType buttonMapStartPositionID[MAX_SLOTS] = { NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID };
static NameKeyType genericPingWindowID[MAX_SLOTS] = { NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID };

static NameKeyType textEntryChatID = NAMEKEY_INVALID;
static NameKeyType textEntryMapDisplayID = NAMEKEY_INVALID;
static NameKeyType buttonBackID = NAMEKEY_INVALID;
static NameKeyType buttonStartID = NAMEKEY_INVALID;
static NameKeyType buttonEmoteID = NAMEKEY_INVALID;
static NameKeyType buttonSelectMapID = NAMEKEY_INVALID;
static NameKeyType windowMapID = NAMEKEY_INVALID;

static NameKeyType windowMapSelectMapID = NAMEKEY_INVALID;
static NameKeyType checkBoxUseStatsID = NAMEKEY_INVALID;
static NameKeyType comboBoxSuperweaponsID = NAMEKEY_INVALID;
static NameKeyType comboBoxStartingCashID = NAMEKEY_INVALID;
static NameKeyType comboBoxPeaceTimeID = NAMEKEY_INVALID;
static NameKeyType checkBoxLimitArmiesID = NAMEKEY_INVALID;
static NameKeyType comboBoxUnitLimitID = NAMEKEY_INVALID;
static NameKeyType checkBoxProRulesID = NAMEKEY_INVALID;
static NameKeyType checkBoxDayNightID = NAMEKEY_INVALID;
static NameKeyType checkBoxSupplyRegrowID = NAMEKEY_INVALID;
static NameKeyType checkBoxExtremeAIID = NAMEKEY_INVALID;
static NameKeyType checkBoxAISurrenderID = NAMEKEY_INVALID;
static NameKeyType checkBoxFearlessAIID = NAMEKEY_INVALID;
static NameKeyType comboBoxIncomeSharingID = NAMEKEY_INVALID;
static NameKeyType comboBoxTechRespawnID = NAMEKEY_INVALID;
static NameKeyType comboBoxSupplyPileLimitID = NAMEKEY_INVALID;
static NameKeyType comboBoxGameSpeedID = NAMEKEY_INVALID;

// Window Pointers ------------------------------------------------------------------------
static GameWindow *parentWOLGameSetup = NULL;
static GameWindow *buttonBack = NULL;
static GameWindow *buttonStart = NULL;
extern GameWindow *listboxGameSetupChat;
static Bool initDone = false;
static Bool s_startHeld = FALSE;		///< Start pressed under maintenance: waits on the server's game.start or its refusal
static LobbyChangeLog s_wolChangeLog;
static Int s_wolStartCountdownSec = 0;
static UnsignedInt s_wolStartCountdownNextMs = 0;

static void wolEmitChangeLog( const GameInfo *game )
{
	if (!game || !TheGameSpyInfo || !listboxGameSetupChat)
		return;
	std::vector<UnicodeString> lines;
	s_wolChangeLog.diffAndUpdate( game, lines );
	if (game->getCoopKind() > 0)
		return;		// a co-op room's seats and rules are the mission's; a joiner read 30 "Slot N changed to Closed"
	for (size_t i = 0; i < lines.size(); ++i)
		TheGameSpyInfo->addText( lines[i], GameSpyColor[GSCOLOR_DEFAULT], listboxGameSetupChat );
}

static void wolBroadcastStartTimer( Int seconds )
{
	if (!TheGameSpyPeerMessageQueue)
		return;
	PeerRequest req;
	req.peerRequestType = PeerRequest::PEERREQUEST_UTMROOM;
	req.UTM.isStagingRoom = TRUE;
	req.id = "STC/";
	char buf[16];
	snprintf( buf, sizeof(buf), "%d", seconds );
	req.options = buf;
	TheGameSpyPeerMessageQueue->addRequest( req );
}

static void wolCancelStartCountdown( void )
{
	const Bool wasActive = (s_wolStartCountdownSec > 0) || LobbyStartModalIsOpen();
	s_wolStartCountdownSec = 0;
	s_wolStartCountdownNextMs = 0;
	LobbyStartModalHide();
	if (!wasActive)
		return;
	wolBroadcastStartTimer( 0 );
	if (TheGameSpyInfo && TheGameText)
	{
		UnicodeString who;
		who.translate( TheGameSpyInfo->getLocalName() );
		UnicodeString msg;
		if (!who.isEmpty())
			msg.format( TheGameText->fetch( "GUI:LobbyStartCancelled" ), who.str() );
		else
			msg = TheGameText->fetch( "GUI:LobbyStartCancelledGeneric" );
		TheGameSpyInfo->addText( msg, GameSpyColor[GSCOLOR_DEFAULT], listboxGameSetupChat );
	}
}
static GameWindow *buttonSelectMap = NULL;
static GameWindow *buttonEmote = NULL;
static GameWindow *textEntryChat = NULL;
static GameWindow *textEntryMapDisplay = NULL;
static GameWindow *windowMap = NULL;
static GameWindow *checkBoxUseStats = NULL;
static GameWindow *comboBoxSuperweapons = NULL;
static GameWindow *comboBoxStartingCash = NULL;
static GameWindow *comboBoxPeaceTime = NULL;
static GameWindow *checkBoxLimitArmies = NULL;
static GameWindow *comboBoxUnitLimit = NULL;
static GameWindow *checkBoxProRules = NULL;
static GameWindow *checkBoxDayNight = NULL;
static GameWindow *checkBoxSupplyRegrow = NULL;
static GameWindow *checkBoxExtremeAI = NULL;
static GameWindow *checkBoxAISurrender = NULL;
static GameWindow *checkBoxFearlessAI = NULL;
static GameWindow *comboBoxIncomeSharing = NULL;
static GameWindow *comboBoxTechRespawn = NULL;
static GameWindow *comboBoxSupplyPileLimit = NULL;
static GameWindow *comboBoxGameSpeed = NULL;

static GameWindow *comboBoxPlayer[MAX_SLOTS] = {NULL,NULL,NULL,NULL,
																									 NULL,NULL,NULL,NULL };
static GameWindow *staticTextPlayer[MAX_SLOTS] = {NULL,NULL,NULL,NULL,
																									 NULL,NULL,NULL,NULL };
static GameWindow *buttonAccept[MAX_SLOTS] = {NULL,NULL,NULL,NULL,
																								NULL,NULL,NULL,NULL };

static GameWindow *comboBoxColor[MAX_SLOTS] = {NULL,NULL,NULL,NULL,
																								NULL,NULL,NULL,NULL };

static GameWindow *comboBoxPlayerTemplate[MAX_SLOTS] = {NULL,NULL,NULL,NULL,
																								NULL,NULL,NULL,NULL };

static GameWindow *comboBoxTeam[MAX_SLOTS] = {NULL,NULL,NULL,NULL,
																								NULL,NULL,NULL,NULL };

static GameWindow *comboBoxAIPersona[MAX_SLOTS] = {NULL,NULL,NULL,NULL,
																								NULL,NULL,NULL,NULL };
static NameKeyType comboBoxAIPersonaID[MAX_SLOTS] = { NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID };

static GameWindow *comboBoxHandicap[MAX_SLOTS] = {NULL,NULL,NULL,NULL,
																								NULL,NULL,NULL,NULL };
static NameKeyType comboBoxHandicapID[MAX_SLOTS] = { NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID };

//static GameWindow *buttonStartPosition[MAX_SLOTS] = {NULL,NULL,NULL,NULL,
//																								NULL,NULL,NULL,NULL };
//
static GameWindow *buttonMapStartPosition[MAX_SLOTS] = {NULL,NULL,NULL,NULL,
																								NULL,NULL,NULL,NULL };

static GameWindow *genericPingWindow[MAX_SLOTS] = {NULL,NULL,NULL,NULL,
																								NULL,NULL,NULL,NULL };

static const Image *pingImages[3] = { NULL, NULL, NULL };

WindowLayout *WOLMapSelectLayout = NULL;

void PopBackToLobby( void )
{
	// delete TheNAT, its no good for us anymore.
	delete TheNAT;
	TheNAT = NULL;

	if (TheGameSpyInfo) // this can be blown away by a disconnect on the map transfer screen
	{
		TheGameSpyInfo->getCurrentStagingRoom()->reset();
		TheGameSpyInfo->leaveStagingRoom();
		//TheGameSpyInfo->joinBestGroupRoom();
	}

	DEBUG_LOG(("PopBackToLobby() - parentWOLGameSetup is %X\n", parentWOLGameSetup));
	if (parentWOLGameSetup)
	{
		nextScreen = "Menus/WOLCustomLobby.wnd";
		TheShell->pop();
	}
}

void updateMapStartSpots( GameInfo *myGame, GameWindow *buttonMapStartPositions[], Bool onLoadScreen = FALSE );
void positionStartSpots( GameInfo *myGame, GameWindow *buttonMapStartPositions[], GameWindow *mapWindow);
void positionStartSpots(AsciiString mapName, GameWindow *buttonMapStartPositions[], GameWindow *mapWindow);
void WOLPositionStartSpots( void )
{
	GameWindow *win = windowMap;
	if (WOLMapSelectLayout != NULL) {
		win = TheWindowManager->winGetWindowFromId(NULL, windowMapSelectMapID);

		// get the controls.
		NameKeyType listboxMapID = TheNameKeyGenerator->nameToKey( AsciiString("WOLMapSelectMenu.wnd:ListboxMap") );
		GameWindow *listboxMap = TheWindowManager->winGetWindowFromId( NULL, listboxMapID );

		if (listboxMap != NULL) {
			Int selected;
			UnicodeString map;
			
			// get the selected index
			GadgetListBoxGetSelected( listboxMap, &selected );

			if( selected != -1 )
			{

				// get text of the map to load
				map = GadgetListBoxGetText( listboxMap, selected, 0 );
				
				
				// set the map name in the global data map name
				AsciiString asciiMap;
				const char *mapFname = (const char *)GadgetListBoxGetItemData( listboxMap, selected );
				DEBUG_ASSERTCRASH(mapFname, ("No map item data"));
				if (mapFname) {
					asciiMap = mapFname;
				} else {
					asciiMap.translate( map );
				}

				positionStartSpots(asciiMap, buttonMapStartPosition, win);
			}			
		}

	} else {
		DEBUG_ASSERTCRASH(win != NULL, ("no map preview window"));
		positionStartSpots( TheGameSpyInfo->getCurrentStagingRoom(), buttonMapStartPosition, win);
	}
}
static void savePlayerInfo( void )
{
	if (TheGameSpyGame)
	{
		Int slotNum = TheGameSpyGame->getLocalSlotNum();
		if (slotNum >= 0)
		{
			GameSpyGameSlot *slot = TheGameSpyGame->getGameSpySlot(slotNum);
			if (slot)
			{
				// save off some prefs
				CustomMatchPreferences pref;
				pref.setPreferredColor(slot->getColor());
				pref.setPreferredFaction(slot->getPlayerTemplate());
				// a Direct Strike room's island and its switched-off rules are not the host's next Classic room
				if (TheGameSpyGame->amIHost() && !IsDirectStrikeMap(TheGameSpyGame->getMap()) && !IsApocalypseMap(TheGameSpyGame->getMap()) && !IsAodMap(TheGameSpyGame->getMap()) && !IsKothMap(TheGameSpyGame->getMap()))
				{
					pref.setPreferredMap(TheGameSpyGame->getMap());
          pref.setSuperweaponRestriction( TheGameSpyGame->getSuperweaponRestriction() );
          pref.setStartingCash( TheGameSpyGame->getStartingCash() );
          pref.setInt( "PeaceTime", TheGameSpyGame->getPeaceTime() );
          pref.setInt( "UnitLimit", TheGameSpyGame->getUnitLimit() );
          pref.setInt( "ProRules", TheGameSpyGame->getProRules() ? 1 : 0 );
          pref.setInt( "DayNight", TheGameSpyGame->getDayNight() ? 1 : 0 );
          pref.setInt( "SupplyRegrow", TheGameSpyGame->getSupplyRegrow() ? 1 : 0 );
          pref.setInt( "ExtremeAI", TheGameSpyGame->getExtremeAI() ? 1 : 0 );
          pref.setInt( "AISurrender", TheGameSpyGame->getAISurrender() ? 1 : 0 );
          pref.setInt( "FearlessAI", TheGameSpyGame->getFearlessAI() ? 1 : 0 );
          pref.setInt( "AodLevel", TheGameSpyGame->getAodLevel() );
          pref.setInt( "IncomeSharing", TheGameSpyGame->getIncomeSharing() );
          pref.setInt( "TechRespawn", TheGameSpyGame->getTechRespawn() );
          pref.setInt( "SupplyPileLimit", TheGameSpyGame->getSupplyPileLimit() );
          // a stats game is locked to the native speed and leaves the host's pick for the next custom one
          if ( !TheGameSpyGame->getUseStats() )
            pref.setInt( "GameSpeed", TheGameSpyGame->getGameSpeedPercent() );
        }
				pref.write();
			}
		}
	}
}

// Tooltips -------------------------------------------------------------------------------

static void playerTooltip(GameWindow *window,
													WinInstanceData *instData,
													UnsignedInt mouse)
{
	Int slotIdx = -1;
	for (Int i=0; i<MAX_SLOTS; ++i)
	{
		if (window == comboBoxPlayer[i] || window == staticTextPlayer[i])
		{
			slotIdx = i;
			break;
		}
	}
	if (slotIdx < 0)
	{
		TheMouse->setCursorTooltip( UnicodeString::TheEmptyString, -1, NULL, 1.5f );
		return;
	}

	GameSpyStagingRoom *game = TheGameSpyInfo->getCurrentStagingRoom();
	if (!game)
	{
		TheMouse->setCursorTooltip( UnicodeString::TheEmptyString, -1, NULL, 1.5f );
		return;
	}

	GameSpyGameSlot *slot = game->getGameSpySlot(slotIdx);
	if (!slot || !slot->isHuman())
	{
		TheMouse->setCursorTooltip( UnicodeString::TheEmptyString, -1, NULL, 1.5f );
		return;
	}

	// for tooltip, we want:
	// * player name
	// * ping
	// * locale
	// * win/loss history
	// * discons/desyncs as one var
	// * favorite army
	// in that order.  got it?  good.

	UnicodeString uName = slot->getName();

	AsciiString aName;
	aName.translate(uName);
	PlayerInfoMap::iterator pmIt = TheGameSpyInfo->getPlayerInfoMap()->find(aName);
	if (pmIt == TheGameSpyInfo->getPlayerInfoMap()->end())
	{
		TheMouse->setCursorTooltip( uName, -1, NULL, 1.5f );
		return;
	}
	Int profileID = pmIt->second.m_profileID;

	PSPlayerStats stats = TheGameSpyPSMessageQueue->findPlayerStatsByID(profileID);
	if (stats.id == 0)
	{
		TheMouse->setCursorTooltip( uName, -1, NULL, 1.5f );
		return;
	}

	Bool isLocalPlayer = slot == game->getGameSpySlot(game->getLocalSlotNum());

	AsciiString localeIdentifier;
	localeIdentifier.format("WOL:Locale%2.2d", stats.locale);
	UnicodeString	playerInfo;
	Int totalWins = 0, totalLosses = 0, totalDiscons = 0;
	PerGeneralMap::iterator it;

	for (it = stats.wins.begin(); it != stats.wins.end(); ++it)
	{
		totalWins += it->second;
	}
	for (it = stats.losses.begin(); it != stats.losses.end(); ++it)
	{
		totalLosses += it->second;
	}
	for (it = stats.discons.begin(); it != stats.discons.end(); ++it)
	{
		totalDiscons += it->second;
	}
	for (it = stats.desyncs.begin(); it != stats.desyncs.end(); ++it)
	{
		totalDiscons += it->second;
	}
	UnicodeString favoriteSide;
	Int numGames = 0;
	Int favorite = 0;
	for(it = stats.games.begin(); it != stats.games.end(); ++it)
	{
		if(it->second >= numGames)
		{
			numGames = it->second;
			favorite = it->first;
		}
	}
	if(numGames == 0)
		favoriteSide = TheGameText->fetch("GUI:None");
	else if( stats.gamesAsRandom >= numGames )
		favoriteSide = TheGameText->fetch("GUI:Random");
	else
	{		
		const PlayerTemplate *fac = ThePlayerTemplateStore->getNthPlayerTemplate(favorite);
		if (fac)
		{
			AsciiString side;
			side.format("SIDE:%s", fac->getSide().str());

			favoriteSide = TheGameText->fetch(side);
		}
	}

	if (OnlineIsEnabled())		// no locale on this service: EA's "Region: Unknown" goes
		playerInfo.format(TheGameText->fetch("TOOLTIP:OnlineStagingPlayerInfo"),
			slot->getPingAsInt(),
			totalWins, totalLosses, totalDiscons,
			favoriteSide.str());
	else
		playerInfo.format(TheGameText->fetch("TOOLTIP:StagingPlayerInfo"),
			TheGameText->fetch(localeIdentifier).str(),
			slot->getPingAsInt(),
			totalWins, totalLosses, totalDiscons,
			favoriteSide.str());

	UnicodeString tooltip = UnicodeString::TheEmptyString;
	if (isLocalPlayer)
	{
		tooltip.format(TheGameText->fetch("TOOLTIP:LocalPlayer"), uName.str());
	}
	else
	{
		// not us
		if (TheGameSpyInfo->getBuddyMap()->find(profileID) != TheGameSpyInfo->getBuddyMap()->end())
		{
			// buddy
			tooltip.format(TheGameText->fetch("TOOLTIP:BuddyPlayer"), uName.str());
		}
		else
		{
			if (profileID)
			{
				// non-buddy profiled player
				tooltip.format(TheGameText->fetch("TOOLTIP:ProfiledPlayer"), uName.str());
			}
			else
			{
				// non-profiled player
				tooltip.format(TheGameText->fetch("TOOLTIP:GenericPlayer"), uName.str());
			}
		}
	}

	tooltip.concat(playerInfo);

	TheMouse->setCursorTooltip( tooltip, -1, NULL, 1.5f ); // the text and width are the only params used.  the others are the default values.
}

void gameAcceptTooltip(GameWindow *window, WinInstanceData *instData, UnsignedInt mouse)
{
	Int x, y;
	x = LOLONGTOSHORT(mouse);
	y = HILONGTOSHORT(mouse);

	Int winPosX, winPosY, winWidth, winHeight;

	window->winGetScreenPosition(&winPosX, &winPosY);

	window->winGetSize(&winWidth, &winHeight);

	if ((x > winPosX && x < (winPosX + winWidth)) && (y > winPosY && y < (winPosY + winHeight)))
	{
		TheMouse->setCursorTooltip(TheGameText->fetch("TOOLTIP:GameAcceptance"), -1, NULL);
	}
}

void pingTooltip(GameWindow *window, WinInstanceData *instData, UnsignedInt mouse)
{
	Int x, y;
	x = LOLONGTOSHORT(mouse);
	y = HILONGTOSHORT(mouse);

	
	Int winPosX, winPosY, winWidth, winHeight;

	window->winGetScreenPosition(&winPosX, &winPosY);

	window->winGetSize(&winWidth, &winHeight);

	if ((x > winPosX && x < (winPosX + winWidth)) && (y > winPosY && y < (winPosY + winHeight)))
	{
		TheMouse->setCursorTooltip(TheGameText->fetch("TOOLTIP:ConnectionSpeed"), -1, NULL);
	}
}

//external declarations of the Gadgets the callbacks can use
GameWindow *listboxGameSetupChat = NULL;
NameKeyType listboxGameSetupChatID = NAMEKEY_INVALID;

static void handleColorSelection(int index)
{
	GameWindow *combo = comboBoxColor[index];
	if (!combo)
		return;	// a seat the layout has no row for: nothing was picked
	Int color, selIndex;
	GadgetComboBoxGetSelectedPos(combo, &selIndex);
	color = (Int)(intptr_t)GadgetComboBoxGetItemData(combo, selIndex);

	GameInfo *myGame = TheGameSpyInfo->getCurrentStagingRoom();

	if (myGame)
	{
		GameSlot * slot = myGame->getSlot(index);
		if (color == slot->getColor())
			return;

		if (color >= -1 && color < TheMultiplayerSettings->getNumColors())
		{
			Bool colorAvailable = TRUE;
			if(color != -1 )
			{
				for(Int i=0; i <MAX_SLOTS; i++)
				{
					GameSlot *checkSlot = myGame->getSlot(i);
					if(color == checkSlot->getColor() && slot != checkSlot)
					{
						colorAvailable = FALSE;
						break;
					}
				}
			}
			if(!colorAvailable)
				return;
		}

		slot->setColor(color);

		if (TheGameSpyInfo->amIHost())
		{
			CaptainSyncTeam(myGame, index);
			// send around a new slotlist
			TheGameSpyInfo->setGameOptions();
			WOLDisplaySlotList();
		}
		else
		{
			// request the color from the host
			if (!slot->isPlayer(TheGameSpyInfo->getLocalName()))
				return;

			AsciiString options;
			options.format("Color=%d", color);
			AsciiString hostName;
			hostName.translate(myGame->getSlot(0)->getName());
			PeerRequest req;
			req.peerRequestType = PeerRequest::PEERREQUEST_UTMPLAYER;
			req.UTM.isStagingRoom = TRUE;
			req.id = "REQ/";
			req.nick = hostName.str();
			req.options = options.str();
			TheGameSpyPeerMessageQueue->addRequest(req);
		}
	}
}

static void handlePlayerTemplateSelection(int index)
{
	GameWindow *combo = comboBoxPlayerTemplate[index];
	if (!combo)
		return;	// a seat the layout has no row for: nothing was picked
	Int playerTemplate, selIndex;
	GadgetComboBoxGetSelectedPos(combo, &selIndex);
	playerTemplate = (Int)(intptr_t)GadgetComboBoxGetItemData(combo, selIndex);
	GameInfo *myGame = TheGameSpyInfo->getCurrentStagingRoom();

	if (myGame)
	{
		GameSlot * slot = myGame->getSlot(index);
		if (playerTemplate == slot->getPlayerTemplate())
			return;

		Int oldTemplate = slot->getPlayerTemplate();
		slot->setPlayerTemplate(playerTemplate);

		if (oldTemplate == PLAYERTEMPLATE_OBSERVER)
		{
			// was observer, so populate color & team with all, and enable
			GadgetComboBoxSetSelectedPos(comboBoxColor[index], 0);
			GadgetComboBoxSetSelectedPos(comboBoxTeam[index], 0);
			slot->setStartPos(-1);
		}
		else if (playerTemplate == PLAYERTEMPLATE_OBSERVER)
		{
			// is becoming observer, so populate color & team with random only, and disable
			GadgetComboBoxSetSelectedPos(comboBoxColor[index], 0);
			GadgetComboBoxSetSelectedPos(comboBoxTeam[index], 0);
			slot->setStartPos(-1);
		}


		if (TheGameSpyInfo->amIHost())
		{
			CaptainSyncTeam(myGame, index);
			// send around a new slotlist
			myGame->resetAccepted();
			TheGameSpyInfo->setGameOptions();
			WOLDisplaySlotList();
		}
		else
		{
			// request the playerTemplate from the host
			AsciiString options;
			options.format("PlayerTemplate=%d", playerTemplate);
			AsciiString hostName;
			hostName.translate(myGame->getSlot(0)->getName());
			PeerRequest req;
			req.peerRequestType = PeerRequest::PEERREQUEST_UTMPLAYER;
			req.UTM.isStagingRoom = TRUE;
			req.id = "REQ/";
			req.nick = hostName.str();
			req.options = options.str();
			TheGameSpyPeerMessageQueue->addRequest(req);
		}
	}
}


static void handleStartPositionSelection(Int player, int startPos)
{
	GameSpyStagingRoom *myGame = TheGameSpyInfo->getCurrentStagingRoom();
	
	if (myGame)
	{
		GameSpyGameSlot * slot = myGame->getGameSpySlot(player);
		if (!slot)
			return;

		if (startPos == slot->getStartPos())
			return;
		Bool skip = FALSE;
		if (startPos < 0)
		{
			skip = TRUE;
		}

		// a Direct Strike seat, open or a computer's: the host takes it (DirectStrikeTakeSeat), a joiner only asks
		const Bool directStrike = !skip && IsDirectStrikeMap(myGame->getMap());
		if (directStrike && myGame->amIHost() && !DirectStrikeTakeSeat(myGame, player, startPos))
			return;

		if(!skip && !directStrike)
		{
			Bool isAvailable = TRUE;
			for(Int i = 0; i < MAX_SLOTS; ++i)
			{
				if(i != player && myGame->getSlot(i)->getStartPos() == startPos)
				{
					isAvailable = FALSE;
					break;
				}
			}
			if( !isAvailable )
				return;
		}
		if (!directStrike)
			slot->setStartPos(startPos);

		if (myGame->amIHost())
		{
			CaptainSyncTeam(myGame, player);
			// send around a new slotlist
			myGame->resetAccepted();
			TheGameSpyInfo->setGameOptions();
			WOLDisplaySlotList();
		}
		else
		{
			// request the color from the host
			if (AreSlotListUpdatesEnabled())
			{
				// request the playerTemplate from the host
				AsciiString options;
				options.format("StartPos=%d", startPos);
				AsciiString hostName;
				hostName.translate(myGame->getSlot(0)->getName());
				PeerRequest req;
				req.peerRequestType = PeerRequest::PEERREQUEST_UTMPLAYER;
				req.UTM.isStagingRoom = TRUE;
				req.id = "REQ/";
				req.nick = hostName.str();
				req.options = options.str();
				TheGameSpyPeerMessageQueue->addRequest(req);

			}
		}
	}
}



static void handleTeamSelection(int index)
{
	GameWindow *combo = comboBoxTeam[index];
	if (!combo)
		return;	// a seat the layout has no row for: nothing was picked
	Int team, selIndex;
	GadgetComboBoxGetSelectedPos(combo, &selIndex);
	team = (Int)(intptr_t)GadgetComboBoxGetItemData(combo, selIndex);
	GameInfo *myGame = TheGameSpyInfo->getCurrentStagingRoom();

	if (myGame)
	{
		GameSlot * slot = myGame->getSlot(index);
		if (team == slot->getTeamNumber())
			return;

		slot->setTeamNumber(team);

		if (TheGameSpyInfo->amIHost())
		{
			CaptainSyncAllTeams(myGame);
			// send around a new slotlist
			myGame->resetAccepted();
			TheGameSpyInfo->setGameOptions();
			WOLDisplaySlotList();
		}
		else
		{
			// request the team from the host
			AsciiString options;
			options.format("Team=%d", team);
			AsciiString hostName;
			hostName.translate(myGame->getSlot(0)->getName());
			PeerRequest req;
			req.peerRequestType = PeerRequest::PEERREQUEST_UTMPLAYER;
			req.UTM.isStagingRoom = TRUE;
			req.id = "REQ/";
			req.nick = hostName.str();
			req.options = options.str();
			TheGameSpyPeerMessageQueue->addRequest(req);
		}
	}
}

// HandleHandicapSelection has set the host's slot; the same round as a team pick from here
static void handleHandicapSelection(Int handicap)
{
	GameInfo *myGame = TheGameSpyInfo->getCurrentStagingRoom();

	if (TheGameSpyInfo->amIHost())
	{
		// send around a new slotlist
		myGame->resetAccepted();
		TheGameSpyInfo->setGameOptions();
		WOLDisplaySlotList();
	}
	else
	{
		// request the handicap from the host
		AsciiString options;
		options.format("Handicap=%d", handicap);
		AsciiString hostName;
		hostName.translate(myGame->getSlot(0)->getName());
		PeerRequest req;
		req.peerRequestType = PeerRequest::PEERREQUEST_UTMPLAYER;
		req.UTM.isStagingRoom = TRUE;
		req.id = "REQ/";
		req.nick = hostName.str();
		req.options = options.str();
		TheGameSpyPeerMessageQueue->addRequest(req);
	}
}

static void handleStartingCashSelection()
{
  GameInfo *myGame = TheGameSpyInfo->getCurrentStagingRoom();
  
  if (myGame)
  {
    Int selIndex;
    GadgetComboBoxGetSelectedPos(comboBoxStartingCash, &selIndex);
    
    Money startingCash;
    startingCash.deposit( (UnsignedInt)(uintptr_t)GadgetComboBoxGetItemData( comboBoxStartingCash, selIndex ), FALSE );
    myGame->setStartingCash( startingCash );
    myGame->resetAccepted();
    
    if (myGame->amIHost())
    {
      // send around the new data
      TheGameSpyInfo->setGameOptions();
      WOLDisplaySlotList();// Update the accepted button UI
    }
  }
}

/* Who is allowed to touch the peace time box here.  Being the host is one condition; a ranked game
	 is the other, and it is the same rule the starting cash and the superweapon limit already follow
	 - a game that counts towards your record plays the standard rules.  The third reason the box can
	 be dead, a computer player in the room, is inside UpdatePeaceTimeComboBox because it applies to
	 every lobby. */
static Bool peaceTimeIsTheHostsToPick( void )
{
  return TheGameSpyGame && TheGameSpyGame->amIHost() && !TheGameSpyGame->getUseStats();
}

// A recorded stats game is played on EA's rules, so the superweapon rule is off in one and the
// host does not get to touch it either.
static Bool superweaponIsTheHostsToPick( void )
{
  return TheGameSpyGame && TheGameSpyGame->amIHost() && !TheGameSpyGame->getUseStats();
}

static void handleIncomeSharingSelection()
{
  GameInfo *myGame = TheGameSpyInfo->getCurrentStagingRoom();

  // the same guard as the unit limit box below
  if (myGame == NULL || comboBoxIncomeSharing == NULL || myGame->getIncomeSharing() == IncomeSharingFromComboBox( comboBoxIncomeSharing ))
    return;

  myGame->setIncomeSharing( IncomeSharingFromComboBox( comboBoxIncomeSharing ) );
  myGame->resetAccepted();

  if (myGame->amIHost())
  {
    TheGameSpyInfo->setGameOptions();
    WOLDisplaySlotList();// Update the accepted button UI
  }
}

static void handleTechRespawnSelection()
{
  GameInfo *myGame = TheGameSpyInfo->getCurrentStagingRoom();

  // the same guard as the unit limit box below
  if (myGame == NULL || comboBoxTechRespawn == NULL || myGame->getTechRespawn() == TechRespawnFromComboBox( comboBoxTechRespawn ))
    return;

  myGame->setTechRespawn( TechRespawnFromComboBox( comboBoxTechRespawn ) );
  myGame->resetAccepted();

  if (myGame->amIHost())
  {
    TheGameSpyInfo->setGameOptions();
    WOLDisplaySlotList();// Update the accepted button UI
  }
}

static void handleSupplyPileLimitSelection()
{
  GameInfo *myGame = TheGameSpyInfo->getCurrentStagingRoom();

  // the same guard as the unit limit box below
  if (myGame == NULL || comboBoxSupplyPileLimit == NULL || myGame->getSupplyPileLimit() == SupplyPileLimitFromComboBox( comboBoxSupplyPileLimit ))
    return;

  myGame->setSupplyPileLimit( SupplyPileLimitFromComboBox( comboBoxSupplyPileLimit ) );
  myGame->resetAccepted();

  if (myGame->amIHost())
  {
    TheGameSpyInfo->setGameOptions();
    WOLDisplaySlotList();// Update the accepted button UI
  }
}

static void handleGameSpeedSelection()
{
  GameInfo *myGame = TheGameSpyInfo->getCurrentStagingRoom();

  // the same guard as the unit limit box below
  if (myGame == NULL || comboBoxGameSpeed == NULL || myGame->getGameSpeedPercent() == GameSpeedFromComboBox( comboBoxGameSpeed, myGame ))
    return;

  myGame->setGameSpeedPercent( GameSpeedFromComboBox( comboBoxGameSpeed, myGame ) );
  myGame->resetAccepted();

  if (myGame->amIHost())
  {
    TheGameSpyInfo->setGameOptions();
    WOLDisplaySlotList();// Update the accepted button UI
  }
}

static void handleProRulesSelection()
{
  GameInfo *myGame = TheGameSpyInfo->getCurrentStagingRoom();

  // the same guard as the unit limit box below
  if (myGame == NULL || checkBoxProRules == NULL || myGame->getProRules() == GadgetCheckBoxIsChecked( checkBoxProRules ))
    return;

  myGame->setProRules( GadgetCheckBoxIsChecked( checkBoxProRules ) );
  myGame->resetAccepted();

  if (myGame->amIHost())
  {
    TheGameSpyInfo->setGameOptions();
    WOLDisplaySlotList();// Update the accepted button UI
  }
}

static void handleDayNightSelection()
{
  GameInfo *myGame = TheGameSpyInfo->getCurrentStagingRoom();

  if (myGame == NULL || checkBoxDayNight == NULL || myGame->getDayNight() == GadgetCheckBoxIsChecked( checkBoxDayNight ))
    return;

  myGame->setDayNight( GadgetCheckBoxIsChecked( checkBoxDayNight ) );
  myGame->resetAccepted();

  if (myGame->amIHost())
  {
    TheGameSpyInfo->setGameOptions();
    WOLDisplaySlotList();// Update the accepted button UI
  }
}

static void handleSupplyRegrowSelection()
{
  GameInfo *myGame = TheGameSpyInfo->getCurrentStagingRoom();

  if (myGame == NULL || checkBoxSupplyRegrow == NULL || myGame->getSupplyRegrow() == GadgetCheckBoxIsChecked( checkBoxSupplyRegrow ))
    return;

  myGame->setSupplyRegrow( GadgetCheckBoxIsChecked( checkBoxSupplyRegrow ) );
  myGame->resetAccepted();

  if (myGame->amIHost())
  {
    TheGameSpyInfo->setGameOptions();
    WOLDisplaySlotList();// Update the accepted button UI
  }
}

static void handleExtremeAISelection()
{
  GameInfo *myGame = TheGameSpyInfo->getCurrentStagingRoom();

  if (myGame == NULL || checkBoxExtremeAI == NULL || myGame->getExtremeAI() == GadgetCheckBoxIsChecked( checkBoxExtremeAI ))
    return;

  myGame->setExtremeAI( GadgetCheckBoxIsChecked( checkBoxExtremeAI ) );
  myGame->resetAccepted();

  if (myGame->amIHost())
  {
    TheGameSpyInfo->setGameOptions();
    WOLDisplaySlotList();// Update the accepted button UI
  }
}

static void handleAISurrenderSelection()
{
  GameInfo *myGame = TheGameSpyInfo->getCurrentStagingRoom();

  if (myGame == NULL || checkBoxAISurrender == NULL || myGame->getAISurrender() == GadgetCheckBoxIsChecked( checkBoxAISurrender ))
    return;

  myGame->setAISurrender( GadgetCheckBoxIsChecked( checkBoxAISurrender ) );
  myGame->resetAccepted();

  if (myGame->amIHost())
  {
    TheGameSpyInfo->setGameOptions();
    WOLDisplaySlotList();// Update the accepted button UI
  }
}

static void handleFearlessAISelection()
{
  GameInfo *myGame = TheGameSpyInfo->getCurrentStagingRoom();

  if (myGame == NULL || checkBoxFearlessAI == NULL || myGame->getFearlessAI() == GadgetCheckBoxIsChecked( checkBoxFearlessAI ))
    return;

  myGame->setFearlessAI( GadgetCheckBoxIsChecked( checkBoxFearlessAI ) );
  myGame->resetAccepted();

  if (myGame->amIHost())
  {
    TheGameSpyInfo->setGameOptions();
    WOLDisplaySlotList();// Update the accepted button UI
  }
}

/// One Flag on for a room already up: `-onlineoptions captain`, standing in for the Create Game pick.  There
/// is no box in the room; a host who picked the mode has it set at the room's init
static void setOneFlag(Bool oneFlag)
{
  GameInfo *myGame = TheGameSpyInfo->getCurrentStagingRoom();

  if (myGame == NULL || myGame->getCaptain() == oneFlag)
    return;

  // on, every team takes its first seat's army, colour and start
  myGame->setCaptain( oneFlag );
  CaptainSyncAllTeams( myGame );
  myGame->resetAccepted();

  if (myGame->amIHost())
  {
    TheGameSpyInfo->setGameOptions();
    WOLDisplaySlotList();// Update the accepted button UI
  }
}

/// Nomad on: the -onlineoptions harness standing in for the Create Game pick; there is no box in the room
static void setNomad(Bool nomad)
{
  GameInfo *myGame = TheGameSpyInfo->getCurrentStagingRoom();

  if (myGame == NULL || myGame->getSmallMap() == nomad)
    return;

  // on, the room's next update stages a Tiny map for the seats (FitSmallMapRoom) and sends it
  myGame->setSmallMap( nomad );
  myGame->resetAccepted();

  if (myGame->amIHost())
  {
    TheGameSpyInfo->setGameOptions();
    WOLDisplaySlotList();// Update the accepted button UI
  }
}

static void handleUnitLimitSelection()
{
  GameInfo *myGame = TheGameSpyInfo->getCurrentStagingRoom();

  if (myGame == NULL || comboBoxUnitLimit == NULL)
    return;
  const Int limit = UnitLimitFromComboBox( comboBoxUnitLimit );
  if (myGame->getUnitLimit() == limit)
    return;

  myGame->setUnitLimit( limit );
  myGame->resetAccepted();

  if (myGame->amIHost())
  {
    TheGameSpyInfo->setGameOptions();
    WOLDisplaySlotList();// Update the accepted button UI
  }
}

static void handlePeaceTimeSelection()
{
  GameInfo *myGame = TheGameSpyInfo->getCurrentStagingRoom();

  if (myGame && comboBoxPeaceTime)
  {
    myGame->setPeaceTime( PeaceTimeFromComboBox( comboBoxPeaceTime ) );
    myGame->resetAccepted();

    if (myGame->amIHost())
    {
      TheGameSpyInfo->setGameOptions();
      WOLDisplaySlotList();// Update the accepted button UI
    }
  }
}

static void handleSuperweaponSelection()
{
  GameInfo *myGame = TheGameSpyInfo->getCurrentStagingRoom();

  if (myGame && comboBoxSuperweapons)
  {
    myGame->setSuperweaponRestriction( SuperweaponRestrictionFromComboBox( comboBoxSuperweapons ) );
    myGame->resetAccepted();
    
    if (myGame->amIHost())
    {
      // send around a new slotlist
      TheGameSpyInfo->setGameOptions();
      WOLDisplaySlotList();// Update the accepted button UI
    }
  }
}


/* This room is a Direct Strike one: the host's Host button said so (TheHostGameMode), a joiner
	 reads it off the host's lane map, which can arrive after his room opened (WOLDisplaySlotList). */
static Bool s_directStrike = FALSE;
/* And an Apocalypse one, the same way (TheHostGameMode, IsApocalypseMap): the classic room on a generated
	 Apocalypse map, no map choice, four seats on starts 1..n (FitApocalypseRoom). */
static Bool s_apocalypse = FALSE;
/* And an Art of Defense one (IsAodMap): the classic room on a generated AOD map, no map choice, six seats,
	 humans only (FitAodRoom), the map made again for the humans seated. */
static Bool s_aod = FALSE;
/* And a King of the Hill one (IsKothMap): the classic room on a generated hill map, no map choice, any seats,
	 the map made again for the seats taken (FitKothRoom).  Deathmatch has no flag: the room's DM= target says it. */
static Bool s_koth = FALSE;
/* And a co-op mission's (COOP-MISSIONS.md): the host's pick (TheHostGameMode, TheCoopPick), which a joiner reads
	 off the host's options (GameInfo::getCoopKind); two seats on the mission's map, no rules, no armies. */
static Bool s_coop = FALSE;

/// The room's name over it, and the mode after it in a Direct Strike or Apocalypse room, the mission in a co-op one.
static void setRoomTitle( void )
{
	GameWindow *title = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, NAMEKEY("GameSpyGameOptionsMenu.wnd:StaticTextGameName") );
	if (title == NULL || TheGameSpyGame == NULL)
		return;
	UnicodeString text = TheGameSpyGame->getGameName();
	GameSpyStagingRoom *room = TheGameSpyInfo ? TheGameSpyInfo->getCurrentStagingRoom() : NULL;
	if (s_coop && room)		// the room's name is the mission's label already
		text = CoopMissionLabel(room->getCoopKind(), room->getCoopCampaign(), room->getCoopMission(),
			room->getCoopDifficulty(), room->getCoopGeneral());
	else if (s_directStrike || s_apocalypse || s_aod || s_koth || TheGameSpyGame->getDeathmatchTarget() > 0)
	{
		text.concat(u" - ");
		text.concat(s_directStrike ? ModeNameWithVersion("GUI:DirectStrikeLower", "GUI:DirectStrikeVersion")
			: s_apocalypse ? ModeNameWithVersion("GUI:ApocalypseLower", "GUI:ApocalypseVersion")
			: s_aod ? ModeNameWithVersion("GUI:RandomMapAod", "GUI:AodVersion")
			: s_koth ? ModeNameWithVersion("GUI:RandomMapKoth", "GUI:KothVersion")
			: ModeNameWithVersion("GUI:GameModeDeathmatch", "GUI:DeathmatchVersion"));
	}
	GadgetStaticTextSetText(title, text);
}

/// The army box as the room's mode offers it: Direct Strike leaves the observer out.
static void populateArmyBox( Int i, GameInfo *game, Bool allowObservers )
{
	PopulatePlayerTemplateComboBox(i, comboBoxPlayerTemplate, game, allowObservers && !s_directStrike);
}

/// The host's generated map made again for the seats taken, sent the way the map picker's Accept sends one.
/// A Direct Strike room keeps its island's seed, puts the seats under the mode's rules and lays a plot for
/// each seat taken.
static Bool fitRandomMapToRoom(GameSpyStagingRoom *game)
{
	if (!game->amIHost())
		return FALSE;
	Bool changed = FALSE;
	if (s_directStrike)
	{
		changed = FitDirectStrikeRoom(game);
		changed = FitRandomMapToRoom(game) || changed;
	}
	else if (s_apocalypse)
	{
		// seats closed past four, the map made again for the seats left, and those seats on starts 1..n,
		// which a new map cleared
		changed = FitApocalypseRoom(game);
		changed = FitRandomMapToRoom(game) || changed;
		changed = FitApocalypseRoom(game) || changed;
	}
	else if (s_aod)
	{
		changed = FitAodRoom(game);
		changed = FitRandomMapToRoom(game) || changed;
		changed = FitAodRoom(game) || changed;		// a new map cleared the start spots; lane n is start n's
	}
	else if (s_koth)
	{
		changed = FitKothRoom(game);
		changed = FitRandomMapToRoom(game) || changed;
	}
	else
	{
		changed = FitSmallMapRoom(game);
		changed = FitDeathmatchRoom(game) || changed;
		changed = FitRandomMapToRoom(game) || changed;
	}
	if (!changed)
		return FALSE;
	game->resetAccepted();
	TheGameSpyInfo->setGameOptions();
	WOLDisplaySlotList();
	WOLDisplayGameOptions();
	WOLPositionStartSpots();
	return TRUE;
}

// The seat rows ------------------------------------------------------------------------------
/* The layout has sixteen rows and the room seats MAX_SLOTS (lobbyroom_layout.py).  The room look orders the
	seats and says which its window shows; s_wolRows points the seat arrays at the rows that show them
	(LobbySeatRows), so every handler goes by seat.  A row that changes seat is filled for its new one. */
static LobbySeatRows s_wolRows;
static Bool s_wolBinding = FALSE;	///< the rows are being filled for their seats: their selections are not picks
static void wolShowPings( GameSpyStagingRoom *game );
static void showWolPresetsKey( void );

/// one seat's boxes on the row that shows it, filled as InitWOLGameGadgets fills them
static void wolFillSeat( GameSpyStagingRoom *game, Int seat )
{
	if ( comboBoxPlayer[ seat ] == NULL )
		return;
	const GameSlot *slot = game->getConstSlot( seat );
	const Bool host = TheGameSpyInfo->amIHost();
	GadgetComboBoxReset( comboBoxPlayer[ seat ] );
	if ( seat == 0 && host )
	{
		UnicodeString name;
		name.translate( TheGameSpyInfo->getLocalName() );
		GadgetComboBoxAddEntry( comboBoxPlayer[ seat ], name, GameSpyColor[ GSCOLOR_PLAYER_OWNER ] );
		GadgetComboBoxSetSelectedPos( comboBoxPlayer[ seat ], 0 );
	}
	else
		PopulatePlayerSlotComboBox( comboBoxPlayer[ seat ], GameSpyColor[ GSCOLOR_PLAYER_NORMAL ], FALSE, !s_apocalypse && !s_aod );
	comboBoxPlayer[ seat ]->winEnable( host );
	PopulateColorComboBox( seat, comboBoxColor, game, slot->getPlayerTemplate() == PLAYERTEMPLATE_OBSERVER );
	populateArmyBox( seat, game, !slot->isAI() && game->getAllowObservers() );
	PopulateTeamComboBox( seat, comboBoxTeam, game );
	// the slot list gives the player's own boxes and the host's computers back (EnableAcceptControls)
	if ( seat != game->getLocalSlotNum() )
	{
		GameWindow *boxes[] = { comboBoxColor[ seat ], comboBoxPlayerTemplate[ seat ], comboBoxTeam[ seat ] };
		for ( Int b = 0; b < (Int)ARRAY_SIZE( boxes ); ++b )
			if ( boxes[ b ] )
				boxes[ b ]->winEnable( FALSE );
	}
	if ( buttonAccept[ seat ] && seat != 0 )
		buttonAccept[ seat ]->winHide( TRUE );
}

/// every seat a row shows filled again and the slot list painted over them, no box's selection a pick
static void wolFillShownSeats( GameSpyStagingRoom *game )
{
	s_wolBinding = TRUE;
	for ( Int row = 0; row < s_wolRows.rowCount(); ++row )
		if ( s_wolRows.seatOf( row ) >= 0 )
			wolFillSeat( game, s_wolRows.seatOf( row ) );
	UpdateSlotList( game, comboBoxPlayer, comboBoxColor, comboBoxPlayerTemplate, comboBoxTeam, buttonAccept, buttonStart,
		buttonMapStartPosition );
	UpdateAIPersonaComboBoxes( game, comboBoxAIPersona );
	UpdateHandicapComboBoxes( game, comboBoxHandicap, comboBoxTeam );
	wolShowPings( game );
	s_wolBinding = FALSE;
}

/// the room look's binder (SetLobbyRowBinder)
static void bindWolSeats( const Int seats[], Int count )
{
	GameSpyStagingRoom *game = TheGameSpyInfo ? TheGameSpyInfo->getCurrentStagingRoom() : NULL;
	if ( game != NULL && s_wolRows.bind( seats, count ) )
		wolFillShownSeats( game );
}

// The presets --------------------------------------------------------------------------------
/* The skirmish room's big games (LobbyApplyPreset), the host's alone and in a classic room alone: the humans
	keep their seats on the first places, computers take the rest and the seats past the preset close, and the
	host's options carry it to everyone.  The skirmish room's custom slots stay its own. */
static GameWindow *presetVeil = NULL;
static GameWindow *presetPopover = NULL;
static GameWindow *presetList = NULL;
static GameWindow *buttonPresets = NULL;
static NameKeyType buttonPresetsID = NAMEKEY_INVALID;
static NameKeyType buttonPresetsCloseID = NAMEKEY_INVALID;

/// the room takes a preset: the host's, in a room no mode fixes the seats of (computers or humans only)
static Bool wolPresetsAllowed( void )
{
	GameSpyStagingRoom *game = TheGameSpyInfo ? TheGameSpyInfo->getCurrentStagingRoom() : NULL;
	return game != NULL && TheGameSpyInfo->amIHost() && presetPopover != NULL && !s_directStrike && !s_apocalypse && !s_aod
		&& !s_koth && !s_coop && game->getCoopKind() <= 0 && game->getDeathmatchTarget() <= 0 && !game->getCaptain()
		&& !game->getSmallMap();
}

static void showWolPresets( Bool show )
{
	if ( presetPopover == NULL )
		return;
	if ( show )
	{
		GameSpyStagingRoom *game = TheGameSpyInfo->getCurrentStagingRoom();
		Int humans = 0;
		for ( Int i = 0; i < MAX_SLOTS; ++i )
			humans += game->getConstSlot( i ) && game->getConstSlot( i )->isHuman() ? 1 : 0;
		GadgetListBoxReset( presetList );
		// a list box drops the rows past its length: every preset and a heading a group
		GadgetListBoxSetListLength( presetList, 2 * LobbyPresetCount() );
		LobbyAddPresetRows( presetList, humans );
		GadgetListBoxSetSelected( presetList, -1 );
		presetVeil->winBringToTop();
		presetPopover->winBringToTop();
	}
	presetVeil->winHide( !show );
	presetPopover->winHide( !show );
}

/// the presets key shows for the host of a room that takes them
static void showWolPresetsKey( void )
{
	if ( buttonPresets && buttonPresets->winIsHidden() == wolPresetsAllowed() )
		buttonPresets->winHide( !wolPresetsAllowed() );
}

// the open presets are modal: a click never reaches the room under them, keys still go up so Escape closes them
static WindowMsgHandledType wolPresetPopoverInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	return msg == GWM_CHAR ? MSG_IGNORED : MSG_HANDLED;
}

static WindowMsgHandledType wolPresetVeilInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	if ( msg == GWM_CHAR )
		return MSG_IGNORED;
	if ( msg == GWM_LEFT_UP )
		showWolPresets( FALSE );
	return MSG_HANDLED;
}

/** The preset on the room, its map fitted to the seats as the skirmish room's is, and out to everyone with the
	host's options.  FALSE when the room cannot take it. */
static Bool wolApplyPreset( Int preset )
{
	GameSpyStagingRoom *game = TheGameSpyInfo ? TheGameSpyInfo->getCurrentStagingRoom() : NULL;
	if ( !wolPresetsAllowed() || preset < 0 || preset >= LobbyPresetCount() || !LobbyApplyPreset( game, LobbyPresetAt( preset ) ) )
		return FALSE;
	showWolPresets( FALSE );
	GenerateMapForCrowdedRoom( game, TRUE );
	wolFillShownSeats( game );
	DEBUG_LOG(( "ONLINE PRESET %s: %d seats, map %s\n", LobbyPresetAt( preset ).label, LobbyPresetSeats( LobbyPresetAt( preset ) ),
		game->getMap().str() ));
	if ( !fitRandomMapToRoom( game ) )
	{
		game->resetAccepted();
		TheGameSpyInfo->setGameOptions();
		WOLDisplaySlotList();
		WOLDisplayGameOptions();
		WOLPositionStartSpots();
	}
	return TRUE;
}

static void wolLaunchNow( GameSpyStagingRoom *myGame )
{
	if (!myGame)
		return;
	PeerRequest req;
	req.peerRequestType = PeerRequest::PEERREQUEST_STARTGAME;
	TheGameSpyPeerMessageQueue->addRequest(req);

	// under maintenance the server may refuse the match: the host launches on its game.start, which comes
	// back as PEERRESPONSE_GAMESTART as a guest's does, and not on the click
	if (OnlineIsHostStartWaiting())
	{
		s_startHeld = TRUE;
		if (buttonStart)
			buttonStart->winEnable(FALSE);
		return;
	}

	SendStatsToOtherPlayers(myGame);

	// we've started, there's no going back
	// i.e. disable the back button.
	if (buttonBack)
		buttonBack->winEnable(FALSE);
	GameWindow *buttonBuddy = TheWindowManager->winGetWindowFromId(NULL, NAMEKEY("GameSpyGameOptionsMenu.wnd:ButtonCommunicator"));
	if (buttonBuddy)
		buttonBuddy->winEnable(FALSE);
	GameSpyCloseOverlay(GSOVERLAY_BUDDY);

	*TheGameSpyGame = *myGame;
	TheGameSpyGame->startGame(0);
}

static void StartPressed(void)
{
	Bool isReady = TRUE;
	Bool allHaveMap = TRUE;
	Int playerCount = 0;
	Int humanCount = 0;
	GameSpyStagingRoom *myGame = TheGameSpyInfo->getCurrentStagingRoom();
	if (!myGame)
		return;
	// a seat changed since the last frame: everyone accepts the new map first
	if (fitRandomMapToRoom(myGame))
		return;

	// see if everyone's accepted and count the number of players in the game
	UnicodeString mapDisplayName;
	const MapMetaData *mapData = TheMapCache->findMap( myGame->getMap() );
	const Bool isGenerated = isGeneratedMapPath( myGame->getMap() );
	Bool willTransfer = TRUE;
	if (mapData)
	{
		mapDisplayName.format(u"%ls", mapData->m_displayName.str());
		willTransfer = !mapData->m_isOfficial;
	}
	else
	{
		mapDisplayName.format(u"%hs", myGame->getMap().str());
		willTransfer = WouldMapTransfer(myGame->getMap());
	}
	for( int i = 0; i < MAX_SLOTS; i++ )
	{
		if ((myGame->getSlot(i)->isAccepted() == FALSE) && (myGame->getSlot(i)->isHuman() == TRUE))
		{
			isReady = FALSE;
			if (!myGame->getSlot(i)->hasMap() && !willTransfer && !isGenerated)
			{
				UnicodeString msg;
				msg.format(TheGameText->fetch("GUI:PlayerNoMap"), myGame->getSlot(i)->getName().str(), mapDisplayName.str());
				TheGameSpyInfo->addText(msg, GameSpyColor[GSCOLOR_DEFAULT], listboxGameSetupChat);
				allHaveMap = FALSE;
			}
		}
		// A generated map is never usefully sent: every seat builds it from its name, and the file system
		// serves that build over any copy that arrives, so one that came out different plays itself and
		// splits the match at the first CRC check. A seat that accepted counts too.
		if (isGenerated && myGame->getSlot(i)->isHuman() && !myGame->getSlot(i)->hasMap())
		{
			UnicodeString msg;
			msg.format(TheGameText->fetch("GUI:PlayerMapDiffers"), myGame->getSlot(i)->getName().str(), mapDisplayName.str());
			TheGameSpyInfo->addText(msg, GameSpyColor[GSCOLOR_DEFAULT], listboxGameSetupChat);
			isReady = FALSE;
			allHaveMap = FALSE;
		}
		if(myGame->getSlot(i)->isOccupied() && myGame->getSlot(i)->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER)
		{
			if (myGame->getSlot(i)->isHuman())
				humanCount++;
			// a Captain team takes one start on the map, its first seat's
			if (!myGame->getCaptain() || !myGame->isCaptainMate(i))
				playerCount++;
		}
	}

	// Captain mode: humans only, every one on a team of two or more, two teams at least
	const char *captainRefusal = myGame->getCaptain() ? myGame->captainStartRefusal() : NULL;
	if (captainRefusal != NULL)
	{
		if (myGame->amIHost())
			TheGameSpyInfo->addText(TheGameText->fetch(captainRefusal), GameSpyColor[GSCOLOR_DEFAULT], listboxGameSetupChat);
		return;
	}
	// Small Map: humans only, the stock computer cannot play it
	const char *smallMapRefusal = myGame->getSmallMap() ? myGame->smallMapStartRefusal() : NULL;
	if (smallMapRefusal != NULL)
	{
		if (myGame->amIHost())
			TheGameSpyInfo->addText(TheGameText->fetch(smallMapRefusal), GameSpyColor[GSCOLOR_DEFAULT], listboxGameSetupChat);
		return;
	}

	// Check for too many players
	// a co-op mission seats its two commanders on its one country, however many starts its map has
	const MapMetaData *md = TheMapCache->findMap( myGame->getMap() );
	if (!s_coop && (!md || md->m_numPlayers < playerCount))
	{
		if (myGame->amIHost())
		{
			UnicodeString text;
			text.format(TheGameText->fetch("LAN:TooManyPlayers"), (md)?md->m_numPlayers:0);
			TheGameSpyInfo->addText(text, GameSpyColor[GSCOLOR_DEFAULT], listboxGameSetupChat);
		}
		return;
	}

	// Check for observer + AI players
	if (TheGlobalData->m_netMinPlayers && !humanCount)
	{
		if (myGame->amIHost())
		{
			UnicodeString text = TheGameText->fetch("GUI:NeedHumanPlayers");
			TheGameSpyInfo->addText(text, GameSpyColor[GSCOLOR_DEFAULT], listboxGameSetupChat);
		}
		return;
	}

	// Check for too few players
	if (playerCount < TheGlobalData->m_netMinPlayers)
	{
		if (myGame->amIHost())
		{
			UnicodeString text;
			text.format(TheGameText->fetch("LAN:NeedMorePlayers"),playerCount);
			TheGameSpyInfo->addText(text, GameSpyColor[GSCOLOR_DEFAULT], listboxGameSetupChat);
		}
		return;
	}

	// Check for too few teams
	int numRandom = 0;
	std::set<Int> teams; 
	// i is used after the loop; VC6 for-scope let it escape.
	Int i;
	for (i =0; i<MAX_SLOTS; ++i)
	{
		GameSlot *slot = myGame->getSlot(i);
		if (slot && slot->isOccupied() && slot->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER)
		{
			if (slot->getTeamNumber() >= 0)
			{
				teams.insert(slot->getTeamNumber());
			}
			else
			{
				++numRandom;
			}
		}
	}
	if (numRandom + teams.size() < TheGlobalData->m_netMinPlayers)
	{
		if (myGame->amIHost())
		{
			UnicodeString text;
			text.format(TheGameText->fetch("LAN:NeedMoreTeams"));
			TheGameSpyInfo->addText(text, GameSpyColor[GSCOLOR_DEFAULT], listboxGameSetupChat);
		}
		return;
	}

	if (numRandom + teams.size() < 2)
	{
		UnicodeString text;
		text.format(TheGameText->fetch("GUI:SandboxMode"));
		TheGameSpyInfo->addText(text, GameSpyColor[GSCOLOR_DEFAULT], listboxGameSetupChat);
	}

	if(isReady)
	{
		Int seconds = TheMultiplayerSettings ? TheMultiplayerSettings->getStartCountdownTimerSeconds() : 5;
		if (seconds <= 0)
			seconds = 5;
		s_wolStartCountdownSec = seconds;
		s_wolStartCountdownNextMs = Clock_Milliseconds() + 1000;
		wolBroadcastStartTimer( seconds );
		LobbyStartModalShow( seconds, wolCancelStartCountdown );
	}
	else if (allHaveMap)
	{
		TheGameSpyInfo->addText(TheGameText->fetch("GUI:NotifiedStartIntent"), GameSpyColor[GSCOLOR_DEFAULT], listboxGameSetupChat);
		PeerRequest req;
		req.peerRequestType = PeerRequest::PEERREQUEST_UTMROOM;
		req.UTM.isStagingRoom = TRUE;
		req.id = "HWS/";
		req.options = "true";
		TheGameSpyPeerMessageQueue->addRequest(req);
	}

}//void StartPressed(void)

//-------------------------------------------------------------------------------------------------
/** Update options on screen */
//-------------------------------------------------------------------------------------------------
void WOLDisplayGameOptions( void )
{
	GameSpyStagingRoom *theGame = TheGameSpyInfo->getCurrentStagingRoom();
	if (!parentWOLGameSetup || !theGame)
		return;

	const GameSlot *localSlot = NULL;
	if (theGame->getLocalSlotNum() >= 0)
		localSlot = theGame->getConstSlot(theGame->getLocalSlotNum());

	const MapMetaData *md = TheMapCache->findMap(TheGameSpyInfo->getCurrentStagingRoom()->getMap());
	if (IsDirectStrikeMap(theGame->getMap()))
	{
		// a joiner has no cache entry for an island he builds from its name at load
		GadgetStaticTextSetText(textEntryMapDisplay, TheGameText->fetch("GUI:DirectStrikeMap"));
	}
	else if (IsApocalypseMap(theGame->getMap()))
	{
		// nor for an Apocalypse map; the mode is its name
		GadgetStaticTextSetText(textEntryMapDisplay, ModeNameWithVersion("GUI:ApocalypseLower", "GUI:ApocalypseVersion"));
	}
	else if (IsAodMap(theGame->getMap()))
	{
		// nor for an Art of Defense one
		GadgetStaticTextSetText(textEntryMapDisplay, ModeNameWithVersion("GUI:RandomMapAod", "GUI:AodVersion"));
	}
	else if (IsKothMap(theGame->getMap()))
		GadgetStaticTextSetText(textEntryMapDisplay, ModeNameWithVersion("GUI:RandomMapKoth", "GUI:KothVersion"));
	else if (md && localSlot && localSlot->hasMap())
	{
		GadgetStaticTextSetText(textEntryMapDisplay, md->m_displayName);
	}
	else
	{
		AsciiString s = TheGameSpyInfo->getCurrentStagingRoom()->getMap();
		if (s.reverseFind('\\'))
		{
			s = s.reverseFind('\\') + 1;
		}
		UnicodeString mapDisplay;
		mapDisplay.translate(s);
		GadgetStaticTextSetText(textEntryMapDisplay, mapDisplay);
	}
	WOLPositionStartSpots();
	updateMapStartSpots(TheGameSpyInfo->getCurrentStagingRoom(), buttonMapStartPosition);

  //If our display does not match the current state of game settings, update the checkbox.
  Bool isUsingStats = TheGameSpyInfo->getCurrentStagingRoom()->getUseStats() ? TRUE : FALSE;
  if (GadgetCheckBoxIsChecked(checkBoxUseStats) != isUsingStats)
  {
  	GadgetCheckBoxSetChecked(checkBoxUseStats, isUsingStats);
    checkBoxUseStats->winSetTooltip( TheGameText->fetch( isUsingStats ? "TOOLTIP:UseStatsOn" : "TOOLTIP:UseStatsOff" ) );
  }

  Bool oldFactionsOnly = theGame->oldFactionsOnly();
  if (GadgetCheckBoxIsChecked(checkBoxLimitArmies) != oldFactionsOnly)
  {
    GadgetCheckBoxSetChecked(checkBoxLimitArmies, oldFactionsOnly);
    // Repopulate the lists of available armies, since the old list is now wrong
    for (Int i = 0; i < MAX_SLOTS; i++)
    {
      PopulatePlayerTemplateComboBox(i, comboBoxPlayerTemplate, theGame, theGame->getAllowObservers() && !s_directStrike );

      // Make sure selections are up to date on all machines
      handlePlayerTemplateSelection(i) ;
    }
  }

  // UpdateSuperweaponComboBox only writes when the selection is wrong, which is what keeps this
  // out of the recursion the checkbox above had to be guarded against
  if ( comboBoxSuperweapons )
    UpdateSuperweaponComboBox( comboBoxSuperweapons, theGame, superweaponIsTheHostsToPick() );


  Int itemCount = GadgetComboBoxGetLength(comboBoxStartingCash);
  Int index;
  for ( index = 0; index < itemCount; index++ )
  {
    Int value  = (Int)(intptr_t)GadgetComboBoxGetItemData(comboBoxStartingCash, index);
    if ( value == theGame->getStartingCash().countMoney() )
    {
      // Note: must check if combobox is already correct to avoid infinite recursion
      Int selectedIndex;
      GadgetComboBoxGetSelectedPos( comboBoxStartingCash, &selectedIndex );
      if ( index != selectedIndex )
        GadgetComboBoxSetSelectedPos(comboBoxStartingCash, index, TRUE);

      break;
    }
  }
  
  // see LanGameOptionsMenu: an amount from the player's INI that the list does not carry
  if ( index == itemCount )
    PopulateStartingCashComboBox( comboBoxStartingCash, theGame );

  // UpdatePeaceTimeComboBox only writes when the selection actually changes, which is what keeps
  // this out of the same recursion the two above are guarding against
  if ( comboBoxPeaceTime )
    UpdatePeaceTimeComboBox( comboBoxPeaceTime, theGame, peaceTimeIsTheHostsToPick() );
  if ( comboBoxUnitLimit )
    UpdateUnitLimitComboBox( comboBoxUnitLimit, theGame, superweaponIsTheHostsToPick() );
  if ( checkBoxProRules )
    UpdateProRulesCheckBox( checkBoxProRules, theGame, superweaponIsTheHostsToPick() );
  if ( checkBoxDayNight )
    UpdateDayNightCheckBox( checkBoxDayNight, theGame, superweaponIsTheHostsToPick() );
  if ( checkBoxSupplyRegrow )
    UpdateSupplyRegrowCheckBox( checkBoxSupplyRegrow, theGame, superweaponIsTheHostsToPick() );
  if ( checkBoxExtremeAI )
    UpdateExtremeAICheckBox( checkBoxExtremeAI, theGame, superweaponIsTheHostsToPick() );
  if ( checkBoxAISurrender )
    UpdateAISurrenderCheckBox( checkBoxAISurrender, theGame, superweaponIsTheHostsToPick() );
  if ( checkBoxFearlessAI )
    UpdateFearlessAICheckBox( checkBoxFearlessAI, theGame, superweaponIsTheHostsToPick() );
  if ( comboBoxIncomeSharing )
    UpdateIncomeSharingComboBox( comboBoxIncomeSharing, theGame, superweaponIsTheHostsToPick() );
  if ( comboBoxTechRespawn )
    UpdateTechRespawnComboBox( comboBoxTechRespawn, theGame, superweaponIsTheHostsToPick() );
  if ( comboBoxSupplyPileLimit )
    UpdateSupplyPileLimitComboBox( comboBoxSupplyPileLimit, theGame, superweaponIsTheHostsToPick() );
  if ( comboBoxGameSpeed )
    UpdateGameSpeedComboBox( comboBoxGameSpeed, theGame, superweaponIsTheHostsToPick() );
  if (initDone)
    wolEmitChangeLog( theGame );
}


//  -----------------------------------------------------------------------------------------
// The Bad munkee slot list displaying function
//-------------------------------------------------------------------------------------------------
void WOLDisplaySlotList( void )
{
	if (!parentWOLGameSetup || !TheGameSpyInfo->getCurrentStagingRoom())
		return;

	GameSpyStagingRoom *game = TheGameSpyInfo->getCurrentStagingRoom();
	if (!game->isInGame())
		return;

	DEBUG_ASSERTCRASH(!game->getConstSlot(0)->isOpen(), ("Open host!"));

	// a joiner learns the mode with the host's options, which can come after his room opened
	if (!s_directStrike && !game->amIHost() && IsDirectStrikeMap(game->getMap()))
	{
		s_directStrike = TRUE;
		for (Int i = 0; i < MAX_SLOTS; ++i)
			populateArmyBox(i, game, game->getAllowObservers());
		setRoomTitle();
		DEBUG_LOG(("ONLINE DIRECTSTRIKE joiner room map=%s\n", game->getMap().str()));
	}
	if (!s_apocalypse && !game->amIHost() && IsApocalypseMap(game->getMap()))
	{
		s_apocalypse = TRUE;
		setRoomTitle();
		DEBUG_LOG(("ONLINE APOCALYPSE joiner room map=%s\n", game->getMap().str()));
	}
	if (!s_aod && !game->amIHost() && IsAodMap(game->getMap()))
	{
		s_aod = TRUE;
		setRoomTitle();
		DEBUG_LOG(("ONLINE AOD joiner room map=%s\n", game->getMap().str()));
	}
	if (!s_koth && !game->amIHost() && IsKothMap(game->getMap()))
	{
		s_koth = TRUE;
		setRoomTitle();
		DEBUG_LOG(("ONLINE KOTH joiner room map=%s target=%d minutes=%d\n", game->getMap().str(), game->getKothTarget(), game->getKothMinutes()));
	}
	if (!s_coop && !game->amIHost() && game->getCoopKind() > 0)
	{
		s_coop = TRUE;
		setRoomTitle();
		DEBUG_LOG(("ONLINE COOP joiner room map=%s campaign=%s mission=%d\n", game->getMap().str(),
			game->getCoopCampaign().str(), game->getCoopMission()));
	}

	UpdateSlotList( game, comboBoxPlayer, comboBoxColor,
		comboBoxPlayerTemplate, comboBoxTeam, buttonAccept, buttonStart, buttonMapStartPosition );
	UpdateAIPersonaComboBoxes( game, comboBoxAIPersona );
	UpdateHandicapComboBoxes( game, comboBoxHandicap, comboBoxTeam );
	UpdateLobbySeatVisuals( game );
	// the four seats and no more
	if (s_apocalypse)
		HideLobbySeatRowsFrom(parentWOLGameSetup, "GameSpyGameOptionsMenu.wnd", APOCALYPSE_SEATS);
	if (s_aod)
		HideLobbySeatRowsFrom(parentWOLGameSetup, "GameSpyGameOptionsMenu.wnd", AOD_SEATS);

	WOLDisplayGameOptions();
	wolShowPings( game );
	showWolPresetsKey();
}

/// each seat's ping light on the row that shows it
static void wolShowPings( GameSpyStagingRoom *game )
{
	for (Int i=0; i<MAX_SLOTS; ++i)
	{
		GameSpyGameSlot *slot = game->getGameSpySlot(i);
		if (slot && slot->isHuman())
		{
			if (i == game->getLocalSlotNum())
			{
				// set up my own ping...
				slot->setPingString(TheGameSpyInfo->getPingString());
			}

			if (genericPingWindow[i] && OnlineIsEnabled())
			{
				// -online routes every game through the relay, so the pinger's figure reads 1000 for
				// everyone; the seat's light is the player's own round trip to the server, from his card,
				// and no light while the lobby has not heard one
				AsciiString nick;
				nick.translate(slot->getName());
				OnlinePlayerInfo card;
				const Image *light = OnlineGetPlayerInfo(nick, card) ? UIStyle::pingImage(card.ping) : NULL;
				genericPingWindow[i]->winHide(light == NULL);
				if (light)
					genericPingWindow[i]->winSetEnabledImage(0, light);
			}
			else if (genericPingWindow[i])
			{
				genericPingWindow[i]->winHide(FALSE);
				Int ping = slot->getPingAsInt();
				if (ping < TheGameSpyConfig->getPingCutoffGood())
				{
					genericPingWindow[i]->winSetEnabledImage(0, pingImages[0]);
				}
				else if (ping < TheGameSpyConfig->getPingCutoffBad())
				{
					genericPingWindow[i]->winSetEnabledImage(0, pingImages[1]);
				}
				else
				{
					genericPingWindow[i]->winSetEnabledImage(0, pingImages[2]);
				}
			}
		}
		else
		{
			if (genericPingWindow[i])
				genericPingWindow[i]->winHide(TRUE);
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** Initialize the Gadgets Options Menu */
//-------------------------------------------------------------------------------------------------
void InitWOLGameGadgets( void )
{
	GameSpyStagingRoom *theGameInfo = TheGameSpyInfo->getCurrentStagingRoom();
	pingImages[0] = TheMappedImageCollection->findImageByName("Ping03");
	pingImages[1] = TheMappedImageCollection->findImageByName("Ping02");
	pingImages[2] = TheMappedImageCollection->findImageByName("Ping01");
	DEBUG_ASSERTCRASH(pingImages[0], ("Can't find ping image!"));
	DEBUG_ASSERTCRASH(pingImages[1], ("Can't find ping image!"));
	DEBUG_ASSERTCRASH(pingImages[2], ("Can't find ping image!"));

	//Initialize the gadget IDs
	parentWOLGameSetupID = TheNameKeyGenerator->nameToKey( AsciiString( "GameSpyGameOptionsMenu.wnd:GameSpyGameOptionsMenuParent" ) );
	buttonBackID = TheNameKeyGenerator->nameToKey( AsciiString( "GameSpyGameOptionsMenu.wnd:ButtonBack" ) );
	buttonStartID = TheNameKeyGenerator->nameToKey( AsciiString( "GameSpyGameOptionsMenu.wnd:ButtonStart" ) );
	textEntryChatID = TheNameKeyGenerator->nameToKey( AsciiString( "GameSpyGameOptionsMenu.wnd:TextEntryChat" ) );
	textEntryMapDisplayID = TheNameKeyGenerator->nameToKey( AsciiString( "GameSpyGameOptionsMenu.wnd:TextEntryMapDisplay" ) );
	listboxGameSetupChatID = TheNameKeyGenerator->nameToKey( AsciiString( "GameSpyGameOptionsMenu.wnd:ListboxChatWindowGameSpyGameSetup" ) );
	buttonEmoteID = TheNameKeyGenerator->nameToKey( AsciiString( "GameSpyGameOptionsMenu.wnd:ButtonEmote" ) );
	buttonSelectMapID = TheNameKeyGenerator->nameToKey( AsciiString( "GameSpyGameOptionsMenu.wnd:ButtonSelectMap" ) );
	checkBoxUseStatsID = TheNameKeyGenerator->nameToKey( AsciiString( "GameSpyGameOptionsMenu.wnd:CheckBoxUseStats" ) );
	windowMapID = TheNameKeyGenerator->nameToKey( AsciiString( "GameSpyGameOptionsMenu.wnd:MapWindow" ) );
  comboBoxSuperweaponsID = TheNameKeyGenerator->nameToKey(AsciiString("GameSpyGameOptionsMenu.wnd:ComboBoxSuperweapons"));
  comboBoxStartingCashID = TheNameKeyGenerator->nameToKey(AsciiString("GameSpyGameOptionsMenu.wnd:ComboBoxStartingCash"));
  comboBoxPeaceTimeID = TheNameKeyGenerator->nameToKey(AsciiString("GameSpyGameOptionsMenu.wnd:ComboBoxPeaceTime"));
  checkBoxLimitArmiesID = TheNameKeyGenerator->nameToKey(AsciiString("GameSpyGameOptionsMenu.wnd:CheckBoxLimitArmies"));
  comboBoxUnitLimitID = TheNameKeyGenerator->nameToKey(AsciiString("GameSpyGameOptionsMenu.wnd:ComboBoxUnitLimit"));
  checkBoxProRulesID = TheNameKeyGenerator->nameToKey(AsciiString("GameSpyGameOptionsMenu.wnd:CheckBoxProRules"));
  checkBoxDayNightID = TheNameKeyGenerator->nameToKey(AsciiString("GameSpyGameOptionsMenu.wnd:CheckBoxDayNight"));
  checkBoxSupplyRegrowID = TheNameKeyGenerator->nameToKey(AsciiString("GameSpyGameOptionsMenu.wnd:CheckBoxSupplyRegrow"));
  checkBoxExtremeAIID = TheNameKeyGenerator->nameToKey(AsciiString("GameSpyGameOptionsMenu.wnd:CheckBoxExtremeAI"));
  checkBoxAISurrenderID = TheNameKeyGenerator->nameToKey(AsciiString("GameSpyGameOptionsMenu.wnd:CheckBoxAISurrender"));
  checkBoxFearlessAIID = TheNameKeyGenerator->nameToKey(AsciiString("GameSpyGameOptionsMenu.wnd:CheckBoxFearlessAI"));
  comboBoxIncomeSharingID = TheNameKeyGenerator->nameToKey(AsciiString("GameSpyGameOptionsMenu.wnd:ComboBoxIncomeSharing"));
  comboBoxTechRespawnID = TheNameKeyGenerator->nameToKey(AsciiString("GameSpyGameOptionsMenu.wnd:ComboBoxTechRespawn"));
  comboBoxSupplyPileLimitID = TheNameKeyGenerator->nameToKey(AsciiString("GameSpyGameOptionsMenu.wnd:ComboBoxSupplyPileLimit"));
  comboBoxGameSpeedID = TheNameKeyGenerator->nameToKey(AsciiString("GameSpyGameOptionsMenu.wnd:ComboBoxGameSpeed"));
	windowMapSelectMapID = TheNameKeyGenerator->nameToKey(AsciiString("WOLMapSelectMenu.wnd:WinMapPreview"));

	// Initialize the pointers to our gadgets
	parentWOLGameSetup = TheWindowManager->winGetWindowFromId( NULL, parentWOLGameSetupID );
	buttonEmote = TheWindowManager->winGetWindowFromId( parentWOLGameSetup,buttonEmoteID  );
	buttonSelectMap = TheWindowManager->winGetWindowFromId( parentWOLGameSetup,buttonSelectMapID  );
	checkBoxUseStats = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, checkBoxUseStatsID );
	buttonStart = TheWindowManager->winGetWindowFromId( parentWOLGameSetup,buttonStartID  );
	buttonBack = TheWindowManager->winGetWindowFromId( parentWOLGameSetup,  buttonBackID);
	listboxGameSetupChat = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, listboxGameSetupChatID );
	// online, each line of the room's chat carries its speaker's zerohour.gg badges before his name
	if (OnlineIsEnabled() && listboxGameSetupChat)
		LobbyChatBadges( listboxGameSetupChat );
	textEntryChat = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, textEntryChatID );
	textEntryMapDisplay = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, textEntryMapDisplayID );
	windowMap = TheWindowManager->winGetWindowFromId( parentWOLGameSetup,windowMapID  );
  DEBUG_ASSERTCRASH(windowMap, ("Could not find the parentWOLGameSetup.wnd:MapWindow" ));

  comboBoxSuperweapons = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, comboBoxSuperweaponsID );
  DEBUG_ASSERTCRASH(comboBoxSuperweapons, ("Could not find the GameSpyGameOptionsMenu.wnd:ComboBoxSuperweapons" ));
  if ( comboBoxSuperweapons )
    PopulateSuperweaponComboBox( comboBoxSuperweapons, TheGameSpyGame, superweaponIsTheHostsToPick() );
  comboBoxStartingCash = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, comboBoxStartingCashID );
  DEBUG_ASSERTCRASH(windowMap, ("Could not find the GameSpyGameOptionsMenu.wnd:ComboBoxStartingCash" ));
  PopulateStartingCashComboBox( comboBoxStartingCash, TheGameSpyGame );
  // the fork's own control; a stale Run/Window has EA's layout, which does not carry it
  comboBoxPeaceTime = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, comboBoxPeaceTimeID );
  DEBUG_ASSERTCRASH(comboBoxPeaceTime, ("Could not find the GameSpyGameOptionsMenu.wnd:ComboBoxPeaceTime" ));
  if ( comboBoxPeaceTime )
    PopulatePeaceTimeComboBox( comboBoxPeaceTime, TheGameSpyGame, peaceTimeIsTheHostsToPick() );
  // the fork's own control, on the same terms as the superweapon rule: the host's, and never in a stats game
  comboBoxUnitLimit = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, comboBoxUnitLimitID );
  DEBUG_ASSERTCRASH(comboBoxUnitLimit, ("Could not find the GameSpyGameOptionsMenu.wnd:ComboBoxUnitLimit" ));
  if ( comboBoxUnitLimit )
    PopulateUnitLimitComboBox( comboBoxUnitLimit, TheGameSpyGame, superweaponIsTheHostsToPick() );
  checkBoxProRules = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, checkBoxProRulesID );
  DEBUG_ASSERTCRASH(checkBoxProRules, ("Could not find the GameSpyGameOptionsMenu.wnd:CheckBoxProRules" ));
  if ( checkBoxProRules )
    UpdateProRulesCheckBox( checkBoxProRules, TheGameSpyGame, superweaponIsTheHostsToPick() );
  checkBoxDayNight = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, checkBoxDayNightID );
  DEBUG_ASSERTCRASH(checkBoxDayNight, ("Could not find the GameSpyGameOptionsMenu.wnd:CheckBoxDayNight" ));
  if ( checkBoxDayNight )
    UpdateDayNightCheckBox( checkBoxDayNight, TheGameSpyGame, superweaponIsTheHostsToPick() );
  checkBoxSupplyRegrow = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, checkBoxSupplyRegrowID );
  DEBUG_ASSERTCRASH(checkBoxSupplyRegrow, ("Could not find the GameSpyGameOptionsMenu.wnd:CheckBoxSupplyRegrow" ));
  if ( checkBoxSupplyRegrow )
    UpdateSupplyRegrowCheckBox( checkBoxSupplyRegrow, TheGameSpyGame, superweaponIsTheHostsToPick() );
  checkBoxExtremeAI = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, checkBoxExtremeAIID );
  DEBUG_ASSERTCRASH(checkBoxExtremeAI, ("Could not find the GameSpyGameOptionsMenu.wnd:CheckBoxExtremeAI" ));
  if ( checkBoxExtremeAI )
    UpdateExtremeAICheckBox( checkBoxExtremeAI, TheGameSpyGame, superweaponIsTheHostsToPick() );
  checkBoxAISurrender = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, checkBoxAISurrenderID );
  DEBUG_ASSERTCRASH(checkBoxAISurrender, ("Could not find the GameSpyGameOptionsMenu.wnd:CheckBoxAISurrender" ));
  if ( checkBoxAISurrender )
    UpdateAISurrenderCheckBox( checkBoxAISurrender, TheGameSpyGame, superweaponIsTheHostsToPick() );
  checkBoxFearlessAI = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, checkBoxFearlessAIID );
  DEBUG_ASSERTCRASH(checkBoxFearlessAI, ("Could not find the GameSpyGameOptionsMenu.wnd:CheckBoxFearlessAI" ));
  if ( checkBoxFearlessAI )
    UpdateFearlessAICheckBox( checkBoxFearlessAI, TheGameSpyGame, superweaponIsTheHostsToPick() );
  comboBoxIncomeSharing = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, comboBoxIncomeSharingID );
  DEBUG_ASSERTCRASH(comboBoxIncomeSharing, ("Could not find the GameSpyGameOptionsMenu.wnd:ComboBoxIncomeSharing" ));
  if ( comboBoxIncomeSharing )
    PopulateIncomeSharingComboBox( comboBoxIncomeSharing, TheGameSpyGame, superweaponIsTheHostsToPick() );
  comboBoxTechRespawn = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, comboBoxTechRespawnID );
  DEBUG_ASSERTCRASH(comboBoxTechRespawn, ("Could not find the GameSpyGameOptionsMenu.wnd:ComboBoxTechRespawn" ));
  if ( comboBoxTechRespawn )
    PopulateTechRespawnComboBox( comboBoxTechRespawn, TheGameSpyGame, superweaponIsTheHostsToPick() );
  comboBoxSupplyPileLimit = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, comboBoxSupplyPileLimitID );
  DEBUG_ASSERTCRASH(comboBoxSupplyPileLimit, ("Could not find the GameSpyGameOptionsMenu.wnd:ComboBoxSupplyPileLimit" ));
  if ( comboBoxSupplyPileLimit )
    PopulateSupplyPileLimitComboBox( comboBoxSupplyPileLimit, TheGameSpyGame, superweaponIsTheHostsToPick() );
  comboBoxGameSpeed = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, comboBoxGameSpeedID );
  DEBUG_ASSERTCRASH(comboBoxGameSpeed, ("Could not find the GameSpyGameOptionsMenu.wnd:ComboBoxGameSpeed" ));
  if ( comboBoxGameSpeed )
    PopulateGameSpeedComboBox( comboBoxGameSpeed, TheGameSpyGame, superweaponIsTheHostsToPick() );
  checkBoxLimitArmies = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, checkBoxLimitArmiesID );
  DEBUG_ASSERTCRASH(windowMap, ("Could not find the GameSpyGameOptionsMenu.wnd:CheckBoxLimitArmies" ));

  // Limit Armies can ONLY be set in the Host Game window (PopupHostGame.wnd)
  checkBoxLimitArmies->winEnable( false );
  // Ditto use stats
  checkBoxUseStats->winEnable( false );
	Int isUsingStats = TheGameSpyGame->getUseStats();
  GadgetCheckBoxSetChecked(checkBoxUseStats, isUsingStats );
  checkBoxUseStats->winSetTooltip( TheGameText->fetch( isUsingStats ? "TOOLTIP:UseStatsOn" : "TOOLTIP:UseStatsOff" ) );

  if ( !TheGameSpyGame->amIHost() )
  {
    comboBoxStartingCash->winEnable( false );
		NameKeyType labelID = TheNameKeyGenerator->nameToKey(AsciiString("GameSpyGameOptionsMenu.wnd:StartingCashLabel"));
		TheWindowManager->winGetWindowFromId(parentWOLGameSetup, labelID)->winEnable( FALSE );
  }

	if (isUsingStats)
	{
		// Recorded stats games can never limit superweapons, limit armies, or have inflated starting cash.
		// This should probably be enforced at the gamespy level as well, to prevent expoits.
		comboBoxStartingCash->winEnable( FALSE );
		checkBoxLimitArmies->winEnable( FALSE );
		NameKeyType labelID = TheNameKeyGenerator->nameToKey(AsciiString("GameSpyGameOptionsMenu.wnd:StartingCashLabel"));
		TheWindowManager->winGetWindowFromId(parentWOLGameSetup, labelID)->winEnable( FALSE );
	}

	//Added By Sadullah Nader
	//Tooltip Function set 
	windowMap->winSetTooltipFunc(MapSelectorTooltip);
	//
	
	setRoomTitle();

	if (!theGameInfo)
	{
		DEBUG_CRASH(("No staging room!"));
		return;
	}

	for (Int i = 0; i < MAX_SLOTS; i++)
	{
		AsciiString tmpString;
		tmpString.format("GameSpyGameOptionsMenu.wnd:ComboBoxPlayer%d", i);
		comboBoxPlayerID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		comboBoxPlayer[i] = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, comboBoxPlayerID[i] );
		GadgetComboBoxReset(comboBoxPlayer[i]);
		// seats past the layout's rows have no controls: ids are still named, nothing is drawn
		const Bool hasRow = comboBoxPlayer[i] != NULL;
		if (hasRow)
			comboBoxPlayer[i]->winSetTooltipFunc(playerTooltip);

		tmpString.format("GameSpyGameOptionsMenu.wnd:StaticTextPlayer%d", i);
		staticTextPlayerID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		staticTextPlayer[i] = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, staticTextPlayerID[i] );
		if (staticTextPlayer[i])
		{
			staticTextPlayer[i]->winSetTooltipFunc(playerTooltip);
			if (TheGameSpyInfo->amIHost())
				staticTextPlayer[i]->winHide(TRUE);
		}

		if(i==0 && TheGameSpyInfo->amIHost())
		{
			UnicodeString uName;
			uName.translate(TheGameSpyInfo->getLocalName());
			GadgetComboBoxAddEntry(comboBoxPlayer[i],uName,GameSpyColor[GSCOLOR_PLAYER_OWNER]);
			GadgetComboBoxSetSelectedPos(comboBoxPlayer[0],0);
		}
		else
		{
			PopulatePlayerSlotComboBox(comboBoxPlayer[i], GameSpyColor[GSCOLOR_PLAYER_NORMAL], FALSE, !s_apocalypse && !s_aod);	// Apocalypse, Art of Defense: no computer seats
		}

		tmpString.format("GameSpyGameOptionsMenu.wnd:ComboBoxColor%d", i);
		comboBoxColorID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		comboBoxColor[i] = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, comboBoxColorID[i] );
		DEBUG_ASSERTCRASH(comboBoxColor[i] || !hasRow, ("Could not find the comboBoxColor[%d]",i ));
		PopulateColorComboBox(i, comboBoxColor, theGameInfo);
		GadgetComboBoxSetSelectedPos(comboBoxColor[i], 0);

		tmpString.format("GameSpyGameOptionsMenu.wnd:ComboBoxPlayerTemplate%d", i);
		comboBoxPlayerTemplateID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		comboBoxPlayerTemplate[i] = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, comboBoxPlayerTemplateID[i] );
		DEBUG_ASSERTCRASH(comboBoxPlayerTemplate[i] || !hasRow, ("Could not find the comboBoxPlayerTemplate[%d]",i ));
		PopulatePlayerTemplateComboBox(i, comboBoxPlayerTemplate, theGameInfo, theGameInfo->getAllowObservers() && !s_directStrike );

		// add tooltips to the player template combobox and listbox
		if (comboBoxPlayerTemplate[i])
		{
			comboBoxPlayerTemplate[i]->winSetTooltipFunc(playerTemplateComboBoxTooltip);
			GadgetComboBoxGetListBox(comboBoxPlayerTemplate[i])->winSetTooltipFunc(playerTemplateListBoxTooltip);
		}

		tmpString.format("GameSpyGameOptionsMenu.wnd:ComboBoxTeam%d", i);
		comboBoxTeamID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		comboBoxTeam[i] = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, comboBoxTeamID[i] );
		DEBUG_ASSERTCRASH(comboBoxTeam[i] || !hasRow, ("Could not find the comboBoxTeam[%d]",i ));
		PopulateTeamComboBox(i, comboBoxTeam, theGameInfo);	// a Direct Strike seat is its team; the layout hides the box

		tmpString.format("GameSpyGameOptionsMenu.wnd:ButtonAccept%d", i);
		buttonAcceptID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		buttonAccept[i] = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, buttonAcceptID[i] );
		DEBUG_ASSERTCRASH(buttonAccept[i] || !hasRow, ("Could not find the buttonAccept[%d]",i ));
		if (buttonAccept[i])
			buttonAccept[i]->winSetTooltipFunc(gameAcceptTooltip);

		tmpString.format("GameSpyGameOptionsMenu.wnd:GenericPing%d", i);
		genericPingWindowID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		genericPingWindow[i] = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, genericPingWindowID[i] );
		DEBUG_ASSERTCRASH(genericPingWindow[i] || !hasRow, ("Could not find the genericPingWindow[%d]",i ));
		if (genericPingWindow[i])
			genericPingWindow[i]->winSetTooltipFunc(pingTooltip);

//		tmpString.format("GameSpyGameOptionsMenu.wnd:ButtonStartPosition%d", i);
//		buttonStartPositionID[i] = TheNameKeyGenerator->nameToKey( tmpString );
//		buttonStartPosition[i] = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, buttonStartPositionID[i] );
//		DEBUG_ASSERTCRASH(buttonStartPosition[i], ("Could not find the ButtonStartPosition[%d]",i ));

		tmpString.format("GameSpyGameOptionsMenu.wnd:ButtonMapStartPosition%d", i);
		buttonMapStartPositionID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		buttonMapStartPosition[i] = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, buttonMapStartPositionID[i] );
		// the map window has a start spot for each of a shipped map's eight starts; the rows past them have none
		DEBUG_ASSERTCRASH(buttonMapStartPosition[i] || i >= SHIPPED_MAP_MAX_PLAYERS, ("Could not find the ButtonMapStartPosition[%d]",i ));

//		if (buttonStartPosition[i])
//			buttonStartPosition[i]->winHide(TRUE);

		if(i !=0 && buttonAccept[i])
			buttonAccept[i]->winHide(TRUE);
	}

	if( buttonAccept[0] )
		buttonAccept[0]->winEnable(TRUE);

	if (buttonBack != NULL)
	{
		buttonBack->winEnable(TRUE);
	}
		//GadgetButtonSetEnabledColor(buttonAccept[0], GameSpyColor[GSCOLOR_ACCEPT_TRUE]);

	InitAIPersonaComboBoxes( parentWOLGameSetup, "GameSpyGameOptionsMenu.wnd", comboBoxAIPersona, comboBoxAIPersonaID );
	InitHandicapComboBoxes( parentWOLGameSetup, "GameSpyGameOptionsMenu.wnd", comboBoxHandicap, comboBoxHandicapID );
	InitLobbySeatVisuals( parentWOLGameSetup, "GameSpyGameOptionsMenu.wnd" );
	SnapLobbyRulesLists( parentWOLGameSetup, "GameSpyGameOptionsMenu.wnd" );

	// the layout's rows, each on its own seat until the room look binds them over the 32 (the colour box first:
	// every row has one, as the room look counts them)
	s_wolRows.reset();
	s_wolRows.add( comboBoxColor, comboBoxColorID );
	s_wolRows.add( comboBoxPlayer, comboBoxPlayerID );
	s_wolRows.add( staticTextPlayer, staticTextPlayerID );
	s_wolRows.add( comboBoxPlayerTemplate, comboBoxPlayerTemplateID );
	s_wolRows.add( comboBoxTeam, comboBoxTeamID );
	s_wolRows.add( comboBoxAIPersona, comboBoxAIPersonaID );
	s_wolRows.add( comboBoxHandicap, comboBoxHandicapID );
	s_wolRows.add( buttonAccept, buttonAcceptID );
	s_wolRows.add( genericPingWindow, genericPingWindowID );
	s_wolRows.capture();
	SetLobbyRowBinder( bindWolSeats );

	// the presets, a key in the foot opening a list over the room; a layout from before them has none
	buttonPresetsID = NAMEKEY( "GameSpyGameOptionsMenu.wnd:ButtonPresets" );
	buttonPresetsCloseID = NAMEKEY( "GameSpyGameOptionsMenu.wnd:ButtonPresetsClose" );
	buttonPresets = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, buttonPresetsID );
	presetVeil = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, NAMEKEY( "GameSpyGameOptionsMenu.wnd:PresetVeil" ) );
	presetPopover = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, NAMEKEY( "GameSpyGameOptionsMenu.wnd:PresetPopover" ) );
	presetList = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, NAMEKEY( "GameSpyGameOptionsMenu.wnd:ListboxPresets" ) );
	if ( presetVeil && presetPopover && presetList )
	{
		presetPopover->winSetInputFunc( wolPresetPopoverInput );
		presetPopover->winSetSystemFunc( PassMessagesToParentSystem );	// the list's pick and Close go up to the room
		presetVeil->winSetInputFunc( wolPresetVeilInput );
		showWolPresets( FALSE );
	}
	else
		presetPopover = NULL;
	if ( buttonPresets )
		buttonPresets->winHide( TRUE );		// the slot list shows it to a host whose room takes presets

	// the settings page and the chat log share one rectangle; this opens on the chat log
	InitLobbyTabs( parentWOLGameSetup, "GameSpyGameOptionsMenu.wnd", "TabChat", "ListboxChatWindowGameSpyGameSetup" );
}

void DeinitWOLGameGadgets( void )
{
	ShutdownLobbyTabs();
	ShutdownLobbySeatVisuals();
	s_wolRows.reset();
	presetVeil = presetPopover = presetList = buttonPresets = NULL;
	parentWOLGameSetup = NULL;
	buttonEmote = NULL;
	buttonSelectMap = NULL;
	buttonStart = NULL;
	buttonBack = NULL;
	listboxGameSetupChat = NULL;
	textEntryChat = NULL;
	textEntryMapDisplay = NULL;
	windowMap = NULL;
	checkBoxUseStats = NULL;
  comboBoxSuperweapons = NULL;
  comboBoxStartingCash = NULL;
  comboBoxPeaceTime = NULL;
  comboBoxUnitLimit = NULL;
  checkBoxProRules = NULL;
  checkBoxDayNight = NULL;
  checkBoxSupplyRegrow = NULL;
  checkBoxExtremeAI = NULL;
  checkBoxAISurrender = NULL;
  checkBoxFearlessAI = NULL;
  comboBoxIncomeSharing = NULL;
  comboBoxTechRespawn = NULL;
  comboBoxSupplyPileLimit = NULL;
  comboBoxGameSpeed = NULL;

//	GameWindow *staticTextTitle = NULL;
	for (Int i = 0; i < MAX_SLOTS; i++)
	{
		comboBoxPlayer[i] = NULL;
		staticTextPlayer[i] = NULL;
		comboBoxColor[i] = NULL;
		comboBoxPlayerTemplate[i] = NULL;
		comboBoxTeam[i] = NULL;
		comboBoxHandicap[i] = NULL;
		buttonAccept[i] = NULL;
//		buttonStartPosition[i] = NULL;
		buttonMapStartPosition[i] = NULL;
		genericPingWindow[i] = NULL;
	}
}

UnsignedInt lastSlotlistTime = 0;
UnsignedInt enterTime = 0;
Bool initialAcceptEnable = FALSE;

/// -onlinemap: the map the -onlinehost host opens its room on, a cache path or a folder name under Maps
static AsciiString onlineScriptMap( const AsciiString &otherwise )
{
	if (!OnlineIsEnabled() || TheGlobalData->m_onlineMap.isEmpty() || TheGlobalData->m_onlineHostGame.isEmpty())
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

/* NEXT MISSION in the co-op room the hub made for it (TheCoopContinue): the partner accepts once seated, the
	 host starts once the partner has, each once; then the sequel is over and the room is an ordinary one. */
static void continueCoopRoom( void )
{
	if (!s_coop || !CoopContinueLive())
		return;
	GameSpyStagingRoom *game = TheGameSpyInfo->getCurrentStagingRoom();
	if (!game || !game->isInGame() || game->isGameInProgress())
		return;
	if (!TheGameSpyInfo->amIHost())
	{
		const Int local = game->getLocalSlotNum();
		GameSlot *slot = local >= 0 ? game->getSlot( local ) : NULL;
		if (slot && !slot->isAccepted() && buttonStart && buttonStart->winGetEnabled())
		{
			DEBUG_LOG(("ONLINE COOP next: partner accepts slot=%d\n", local));
			TheCoopContinue.until = 0;
			TheWindowManager->winSendSystemMsg( parentWOLGameSetup, GBM_SELECTED, (WindowMsgData)buttonStart, buttonStartID );
		}
		return;
	}
	const GameSlot *partner = game->getConstSlot( 1 );
	if (partner == NULL || !partner->isHuman() || !partner->isAccepted())
		return;
	DEBUG_LOG(("ONLINE COOP next: host starts\n"));
	TheCoopContinue.until = 0;
	StartPressed();
}

//-------------------------------------------------------------------------------------------------
/* The co-op room's own screen.  The owner, 2026-12-05: a co-op mission does not use the custom map room.
	 The staging room still runs under it (its seats, the host's options, accept, start, the launch); this
	 box covers it whole in the menu language and draws the mission, its map, the two seats and the keys
	 START (the host's, live once the partner has accepted) or ACCEPT, INVITE (the friends box, whose
	 INVITE asks into this room) and BACK, each pressing the staging room's own key. */
//-------------------------------------------------------------------------------------------------
enum CoopKey { COOP_KEY_GO, COOP_KEY_INVITE, COOP_KEY_LEAVE, COOP_KEY_COUNT };
enum { COOP_TEXT_TITLE, COOP_TEXT_SEATS, COOP_TEXT_KEYS = COOP_TEXT_SEATS + COOP_SEATS,
	COOP_TEXT_COUNT = COOP_TEXT_KEYS + COOP_KEY_COUNT };
enum { COOP_BOX_H = 520, COOP_MAP = 320, COOP_SEAT_H = 96, COOP_GAP = 16 };
static GameWindow *s_coopWindow = NULL;
static Bool s_coopComing = FALSE;		///< TheCoopRoomComing, taken at init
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
	IRegion2D r;
	r.lo.x = box.lo.x + UIStyle::BOX_PAD;
	r.lo.y = box.lo.y + UIStyle::BOX_HEAD + COOP_GAP;
	r.hi.x = r.lo.x + COOP_MAP;
	r.hi.y = r.lo.y + COOP_MAP;
	return r;
}

static IRegion2D coopSeat1080( const IRegion2D &box, Int seat )
{
	const IRegion2D map = coopMap1080( box );
	IRegion2D r;
	r.lo.x = map.hi.x + UIStyle::BOX_PAD;
	r.lo.y = map.lo.y + seat * ( COOP_SEAT_H + COOP_GAP );
	r.hi.x = box.hi.x - UIStyle::BOX_PAD;
	r.hi.y = r.lo.y + COOP_SEAT_H;
	return r;
}

static IRegion2D coopScreen( const IRegion2D &at )
{
	return UIStyle::boardRect( at.lo.x, at.lo.y, at.hi.x, at.hi.y );
}

/// START waits for the partner's accept; ACCEPT is live while the staging room's own Accept is and ours is not given
static Bool coopKeyEnabled( Int key, GameSpyStagingRoom *game )
{
	if (key != COOP_KEY_GO)
		return TRUE;
	if (buttonStart == NULL || !buttonStart->winGetEnabled())
		return FALSE;
	if (TheGameSpyInfo->amIHost())
	{
		const GameSlot *partner = game->getConstSlot( 1 );
		return partner && partner->isHuman() && partner->isAccepted();
	}
	const Int local = game->getLocalSlotNum();
	const GameSlot *mine = local >= 0 ? game->getConstSlot( local ) : NULL;
	return mine && !mine->isAccepted();
}

static void coopPress( Int key )
{
	GameSpyStagingRoom *game = TheGameSpyInfo ? TheGameSpyInfo->getCurrentStagingRoom() : NULL;
	if (game == NULL || parentWOLGameSetup == NULL || !coopKeyEnabled( key, game ))
		return;
	DEBUG_LOG(("ONLINE COOP room key=%d host=%d\n", key, (Int)TheGameSpyInfo->amIHost()));
	if (key == COOP_KEY_INVITE)
		GameSpyToggleOverlay( GSOVERLAY_BUDDY );
	else if (key == COOP_KEY_GO)
		TheWindowManager->winSendSystemMsg( parentWOLGameSetup, GBM_SELECTED, (WindowMsgData)buttonStart, buttonStartID );
	else if (buttonBack)
		TheWindowManager->winSendSystemMsg( parentWOLGameSetup, GBM_SELECTED, (WindowMsgData)buttonBack, buttonBackID );
}

static void drawCoopLobby( GameWindow *window, WinInstanceData *instData )
{
	GameSpyStagingRoom *game = TheGameSpyInfo ? TheGameSpyInfo->getCurrentStagingRoom() : NULL;
	if (game == NULL)
		return;
	UIStyle::shell();		// opaque: nothing of the staging room under it shows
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

	// the two seats: name and badges, a lit square once accepted; an empty seat is a dimmed card
	GameFont *nameFont = UIStyle::menuFont( UIStyle::MENU_TEXT_KEY, TRUE );
	const Int local = game->getLocalSlotNum();
	for (Int seat = 0; seat < COOP_SEATS; ++seat)
	{
		const IRegion2D r = coopScreen( coopSeat1080( board, seat ) );
		const GameSlot *slot = game->getConstSlot( seat );
		const Bool seated = slot && slot->isHuman();
		TheDisplay->drawFillRect( r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, GameMakeColor( 0, 0, 0, seated ? 150 : 90 ) );
		if (seat == local)
			UIStyle::litEdge( r, UIStyle::GOLD );
		else
			TheDisplay->drawOpenRect( r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, 1.0f, UIStyle::FRAME );
		if (!seated)
			continue;
		const Int middle = ( r.lo.y + r.hi.y ) / 2;
		const Int inset = UIStyle::px( 20.0f );
		DisplayString *name = coopText( COOP_TEXT_SEATS + seat, slot->getName(), nameFont );
		Int w, h;
		name->getSize( &w, &h );
		name->draw( r.lo.x + inset, middle - h / 2, seat == local ? UIStyle::GOLD : UIStyle::INK, UIStyle::SHADOW );
		AsciiString nick;
		nick.translate( slot->getName() );
		UIStyle::drawBadges( nick, r.lo.x + inset + w + UIStyle::px( 8.0f ), middle, h );
		const Int mark = UIStyle::px( 24.0f );
		IRegion2D tick;
		tick.lo.x = r.hi.x - inset - mark;
		tick.lo.y = middle - mark / 2;
		tick.hi.x = r.hi.x - inset;
		tick.hi.y = middle + mark / 2;
		if (slot->isAccepted())
		{
			TheDisplay->drawFillRect( tick.lo.x, tick.lo.y, mark, mark, UIStyle::withAlpha( UIStyle::ACTIVE, 60 ) );
			UIStyle::litEdge( tick, UIStyle::ACTIVE );
		}
		else
			TheDisplay->drawOpenRect( tick.lo.x, tick.lo.y, mark, mark, 1.0f, UIStyle::FRAME );
	}

	// the keys: START or ACCEPT (Enter's), INVITE, BACK
	const ICoord2D mouse = TheMouse->getMouseStatus()->pos;
	const char *const words[ COOP_KEY_COUNT ] = { TheGameSpyInfo->amIHost() ? "GUI:Start" : "GUI:Accept", "GUI:FriendInvite", "GUI:Back" };
	for (Int key = 0; key < COOP_KEY_COUNT; ++key)
	{
		const IRegion2D r = coopScreen( UIStyle::boxKeyRect1080( board, key ) );
		const Bool hovered = mouse.x >= r.lo.x && mouse.x < r.hi.x && mouse.y >= r.lo.y && mouse.y < r.hi.y;
		const Bool pressed = hovered && TheMouse->getMouseStatus()->leftState == MBS_Down;
		UIStyle::menuKey( r, coopText( COOP_TEXT_KEYS + key, UIStyle::capitals( TheGameText->fetch( words[ key ] ) ), NULL ),
			!coopKeyEnabled( key, game ) ? UIStyle::KEY_DISABLED : pressed ? UIStyle::KEY_PRESSED : hovered ? UIStyle::KEY_HOVER
			: UIStyle::KEY_NORMAL, key == COOP_KEY_GO );
	}
}

static WindowMsgHandledType coopLobbyInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	const Int x = (Int)( mData1 & 0xFFFF ), y = (Int)( ( mData1 >> 16 ) & 0xFFFF );
	switch (msg)
	{
		case GWM_CHAR:
			if (BitTest( mData2, KEY_STATE_UP ))
			{
				if (mData1 == KEY_ESC)
					coopPress( COOP_KEY_LEAVE );
				else if (mData1 == KEY_ENTER || mData1 == KEY_KPENTER)
					coopPress( COOP_KEY_GO );
			}
			break;
		case GWM_LEFT_DOWN:
			s_coopPressed = TRUE;
			break;
		case GWM_LEFT_UP:
			if (s_coopPressed)
			{
				const IRegion2D board = coopBox1080();
				for (Int key = 0; key < COOP_KEY_COUNT; ++key)
				{
					const IRegion2D r = coopScreen( UIStyle::boxKeyRect1080( board, key ) );
					if (x >= r.lo.x && x < r.hi.x && y >= r.lo.y && y < r.hi.y)
						coopPress( key );
				}
			}
			s_coopPressed = FALSE;
			break;
	}
	return MSG_HANDLED;		// nothing of the staging room under it sees the mouse or the keys
}

static WindowMsgHandledType coopLobbySystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	if (msg == GWM_INPUT_FOCUS)
	{
		if (mData1 == TRUE)
			*(Bool *)mData2 = TRUE;
		return MSG_HANDLED;
	}
	return GameWinDefaultSystem( window, msg, mData1, mData2 );
}

/// the screen over a co-op room, made once the room knows it is one (the host at init, a joiner at the host's options)
static void openCoopLobby( void )
{
	if (s_coopWindow || ( !s_coop && !s_coopComing ) || parentWOLGameSetup == NULL)
		return;
	s_coopPressed = FALSE;
	s_coopWindow = TheWindowManager->winCreate( parentWOLGameSetup, WIN_STATUS_ENABLED, 0, 0,
		TheDisplay->getWidth(), TheDisplay->getHeight(), coopLobbySystem );
	static const char *const NAME = "GameSpyGameOptionsMenu.wnd:CoopLobby";
	s_coopWindow->winGetInstanceData()->m_decoratedNameString = NAME;
	s_coopWindow->winSetWindowId( NAMEKEY( AsciiString( NAME ) ) );
	s_coopWindow->winSetDrawFunc( drawCoopLobby );
	s_coopWindow->winSetInputFunc( coopLobbyInput );
	s_coopWindow->winBringToTop();
	TheWindowManager->winSetFocus( s_coopWindow );
	DEBUG_LOG(("ONLINE COOP room screen open host=%d\n", (Int)TheGameSpyInfo->amIHost()));
}

/// the layout's own windows go with it; the strings are ours
static void closeCoopLobby( void )
{
	s_coopWindow = NULL;
	s_coopComing = FALSE;
	s_coopPressed = FALSE;
	for (Int k = 0; k < COOP_TEXT_COUNT; ++k)
	{
		if (s_coopTexts[ k ])
			TheDisplayStringManager->freeDisplayString( s_coopTexts[ k ] );
		s_coopTexts[ k ] = NULL;
	}
}

/* -online scripting in the staging room: -onlinesay says its line once; a -onlinejoin joiner accepts
	 whenever the Accept button is live and it has not; the -onlinehost host with -onlinestart N presses
	 Start once N players sit in the room and every one of them has accepted. */
static void onlineStagingScript( void )
{
	if (!OnlineIsEnabled() || !parentWOLGameSetup)
		return;
	GameSpyStagingRoom *game = TheGameSpyInfo->getCurrentStagingRoom();
	if (!game || !game->isInGame() || game->isGameInProgress())
		return;

	// said once a second player is seated, so somebody reads it
	static Bool s_said = FALSE;
	Int seated = 0;
	for (Int i = 0; i < MAX_SLOTS; ++i)
		if (game->getSlot( i ) && game->getSlot( i )->isHuman())
			++seated;
	if (!s_said && seated >= 2 && TheGlobalData->m_onlineSay.isNotEmpty())
	{
		s_said = TRUE;
		UnicodeString line( MultiByteToWideCharSingleLine( TheGlobalData->m_onlineSay.str() ).c_str() );
		PeerRequest req;
		req.peerRequestType = PeerRequest::PEERREQUEST_MESSAGEROOM;
		req.text = line.str();
		req.message.isAction = FALSE;
		TheGameSpyPeerMessageQueue->addRequest( req );
		DEBUG_LOG(("ONLINE SAY where=staging text=%s\n", TheGlobalData->m_onlineSay.str()));
	}

	/* -onlineoptions team<n>, any seat: picks its own team once through its row's team box, before it accepts,
		 so a Captain room's start check finds every seat teamed */
	static Bool s_teamPicked = FALSE;
	const char *teamWanted = strstr( TheGlobalData->m_onlineOptions.str(), "team" );
	const Int local = game->getLocalSlotNum();
	if (!s_teamPicked && teamWanted != NULL && local >= 0 && comboBoxTeam[ local ] != NULL)
	{
		s_teamPicked = TRUE;
		const Int team = atoi( teamWanted + 4 );
		for (Int i = 0; i < GadgetComboBoxGetLength( comboBoxTeam[ local ] ); ++i)
			if ((Int)(intptr_t)GadgetComboBoxGetItemData( comboBoxTeam[ local ], i ) == team)
			{
				GadgetComboBoxSetSelectedPos( comboBoxTeam[ local ], i, TRUE );
				handleTeamSelection( local );
			}
		DEBUG_LOG(("ONLINE OPTION team slot=%d team=%d\n", local, game->getSlot( local )->getTeamNumber()));
		return;
	}

	if (!TheGameSpyInfo->amIHost())
	{
		GameSlot *slot = local >= 0 ? game->getSlot( local ) : NULL;
		if (TheGlobalData->m_onlineJoinGame.isNotEmpty() && slot && !slot->isAccepted()
			&& buttonStart && buttonStart->winGetEnabled())
		{
			DEBUG_LOG(("ONLINE ACCEPT slot=%d\n", local));
			TheWindowManager->winSendSystemMsg( parentWOLGameSetup, GBM_SELECTED, (WindowMsgData)buttonStart, buttonStartID );
		}
		return;
	}

	/* -onlineoptions prorules,unitlimit,randommap: once a second seat is taken the host flips each named
		 check box and picks a random map through the room's own controls, as clicks would, logging whether each
		 control was live; Start waits until that is done.  A stats room left them all dead for the host. */
	static Int s_optionStep = 0;
	const char *wanted = TheGlobalData->m_onlineOptions.str();
	if (TheGlobalData->m_onlineOptions.isNotEmpty() && s_optionStep >= 0)
	{
		if (seated < 2)
			return;
		if (s_optionStep == 0)
		{
			const struct { const char *name; GameWindow *box; } boxes[] = {
				{ "prorules", checkBoxProRules },
				{ "daynight", checkBoxDayNight } };
			// One Flag and Nomad are modes, not boxes: the host's harness turns them on as a Create Game pick would have
			if (strstr( wanted, "captain" ))
			{
				setOneFlag( TRUE );
				DEBUG_LOG(("ONLINE OPTION captain live=1 on=%d\n", (Int)game->getCaptain()));
			}
			if (strstr( wanted, "smallmap" ))
			{
				setNomad( TRUE );
				DEBUG_LOG(("ONLINE OPTION smallmap live=1 on=%d\n", (Int)game->getSmallMap()));
			}
			for (Int i = 0; i < (Int)ARRAY_SIZE(boxes); ++i)
			{
				GameWindow *box = boxes[i].box;
				if (!strstr( wanted, boxes[i].name ) || !box)
					continue;
				const Bool live = box->winGetEnabled() && !box->winIsHidden();
				if (live)
				{
					GadgetCheckBoxSetChecked( box, !GadgetCheckBoxIsChecked( box ) );
					TheWindowManager->winSendSystemMsg( parentWOLGameSetup, GBM_SELECTED, (WindowMsgData)box, box->winGetWindowId() );
				}
				DEBUG_LOG(("ONLINE OPTION %s live=%d on=%d\n", boxes[i].name, (Int)live, (Int)GadgetCheckBoxIsChecked( box )));
			}
			if (const char *ul = strstr( wanted, "unitlimit" ))
			{
				const Int parsed = atoi( ul + 9 );
				const Int target = parsed > 0 ? parsed : UNIT_LIMIT_AUTO;
				const Bool live = comboBoxUnitLimit && comboBoxUnitLimit->winGetEnabled() && !comboBoxUnitLimit->winIsHidden();
				for (Int i = 0; live && i < GadgetComboBoxGetLength( comboBoxUnitLimit ); ++i)
					if ((Int)(intptr_t)GadgetComboBoxGetItemData( comboBoxUnitLimit, i ) == target)
					{
						GadgetComboBoxSetSelectedPos( comboBoxUnitLimit, i, TRUE );
						handleUnitLimitSelection();
					}
				DEBUG_LOG(("ONLINE OPTION unitlimit live=%d on=%d\n", (Int)live, game->getUnitLimit()));
			}
			// speed<percent>, speed200 say: the game speed box's entry for that percent, as a pick would
			if (const char *speed = strstr( wanted, "speed" ))
			{
				const Int percent = atoi( speed + 5 );
				const Bool live = comboBoxGameSpeed && comboBoxGameSpeed->winGetEnabled() && !comboBoxGameSpeed->winIsHidden();
				for (Int i = 0; live && i < GadgetComboBoxGetLength( comboBoxGameSpeed ); ++i)
					if ((Int)(intptr_t)GadgetComboBoxGetItemData( comboBoxGameSpeed, i ) == percent)
					{
						GadgetComboBoxSetSelectedPos( comboBoxGameSpeed, i, TRUE );
						handleGameSpeedSelection();
					}
				DEBUG_LOG(("ONLINE OPTION speed live=%d percent=%d\n", (Int)live, game->getGameSpeedPercent()));
			}
			s_optionStep = strstr( wanted, "randommap" ) ? 1 : -1;
			return;
		}
		if (s_optionStep == 1)
		{
			const Bool live = buttonSelectMap && buttonSelectMap->winGetEnabled() && !buttonSelectMap->winIsHidden();
			s_optionStep = live ? 2 : -1;
			if (live)
				TheWindowManager->winSendSystemMsg( parentWOLGameSetup, GBM_SELECTED, (WindowMsgData)buttonSelectMap, buttonSelectMapID );
			else
				DEBUG_LOG(("ONLINE OPTION randommap live=0 (Select Map)\n"));
			return;
		}
		GameWindow *tab = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "WOLMapSelectMenu.wnd:RadioButtonRandomMaps" ) );
		GameWindow *ok = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "WOLMapSelectMenu.wnd:ButtonOK" ) );
		if (!tab || !ok)
			return;		// the map list is still opening
		const Bool live = tab->winGetEnabled() && !tab->winIsHidden();
		if (live)
		{
			GadgetRadioSetSelection( tab, FALSE );
			TheWindowManager->winSendSystemMsg( tab->winGetOwner(), GBM_SELECTED, (WindowMsgData)tab, tab->winGetWindowId() );
			TheWindowManager->winSendSystemMsg( ok->winGetOwner(), GBM_SELECTED, (WindowMsgData)ok, ok->winGetWindowId() );
		}
		DEBUG_LOG(("ONLINE OPTION randommap live=%d map=%s\n", (Int)live, game->getMap().str()));
		s_optionStep = -1;
		return;
	}

	static Bool s_started = FALSE;
	if (s_started || TheGlobalData->m_onlineStart < 2 || TheGlobalData->m_onlineHostGame.isEmpty())
		return;
	Int humans = 0;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		GameSlot *slot = game->getSlot( i );
		if (!slot || !slot->isHuman())
			continue;
		if (!slot->isAccepted())
			return;
		++humans;
	}
	if (humans < TheGlobalData->m_onlineStart)
		return;
	s_started = TRUE;
	DEBUG_LOG(("ONLINE START players=%d\n", humans));
	StartPressed();
}

//-------------------------------------------------------------------------------------------------
/** Initialize the Lan Game Options Menu */
//-------------------------------------------------------------------------------------------------
void WOLGameSetupMenuInit( WindowLayout *layout, void *userData )
{
	s_startHeld = FALSE;
	s_wolChangeLog.reset();
	s_wolStartCountdownSec = 0;
	s_wolStartCountdownNextMs = 0;
	LobbyStartModalHide();
	if (TheGameSpyGame && TheGameSpyGame->isGameInProgress())
	{
		TheGameSpyGame->setGameInProgress(FALSE);

		// check if we were disconnected
		Int disconReason;
		if (TheGameSpyInfo->isDisconnectedAfterGameStart(&disconReason))
		{
			AsciiString disconMunkee;
			disconMunkee.format("GUI:GSDisconReason%d", disconReason);
			UnicodeString title, body;
			title = TheGameText->fetch( "GUI:GSErrorTitle" );
			body = TheGameText->fetch( disconMunkee );
			GameSpyCloseAllOverlays();
			GSMessageBoxOk( title, body );
			TheGameSpyInfo->reset();
			DEBUG_LOG(("WOLGameSetupMenuInit() - game was in progress, and we were disconnected, so pop immediate back to main menu\n"));
			TheShell->popImmediate();
			return;
		}

		// If we init while the game is in progress, we are really returning to the menu
		// after the game.  So, we pop the menu and go back to the lobby.  Whee!
		DEBUG_LOG(("WOLGameSetupMenuInit() - game was in progress, so pop immediate back to lobby\n"));
		TheShell->popImmediate();
		// a co-op room's way back is the hub under it, which takes NEXT MISSION from there
		if (!s_coop && TheGameSpyPeerMessageQueue && TheGameSpyPeerMessageQueue->isConnected())
		{
			DEBUG_LOG(("We're still connected, so pushing back on the lobby\n"));
			TheShell->push("Menus/WOLCustomLobby.wnd", TRUE);
		}
		return;
	}
	TheGameSpyInfo->setCurrentGroupRoom(0);

	if (TheNAT != NULL) {
		delete TheNAT;
		TheNAT = NULL;
	}

	nextScreen = NULL;
	buttonPushed = false;
	isShuttingDown = false;
	launchGameNext = FALSE;

	// before the gadgets, which fill the army and team boxes by the mode
	s_directStrike = TheGameSpyInfo->amIHost() ? TheHostGameMode == HOST_MODE_DIRECT_STRIKE
		: IsDirectStrikeMap( TheGameSpyInfo->getCurrentStagingRoom()->getMap() );
	s_apocalypse = TheGameSpyInfo->amIHost() ? TheHostGameMode == HOST_MODE_APOCALYPSE
		: IsApocalypseMap( TheGameSpyInfo->getCurrentStagingRoom()->getMap() );
	s_aod = TheGameSpyInfo->amIHost() ? TheHostGameMode == HOST_MODE_AOD
		: IsAodMap( TheGameSpyInfo->getCurrentStagingRoom()->getMap() );
	s_koth = TheGameSpyInfo->amIHost() ? TheHostGameMode == HOST_MODE_KOTH
		: IsKothMap( TheGameSpyInfo->getCurrentStagingRoom()->getMap() );
	// Deathmatch is the room's kill target, set here as the LAN room does; it travels in DM= to the joiners
	if (TheGameSpyInfo->amIHost())
	{
		GameSpyStagingRoom *room = TheGameSpyInfo->getCurrentStagingRoom();
		room->setDeathmatchTarget( TheHostGameMode == HOST_MODE_DEATHMATCH ? (Int)DEATHMATCH_TARGET_ROOM : 0 );
		room->setDeathmatchMinutes( DEATHMATCH_MINUTES_ROOM );
		FitDeathmatchRoom( room );
	}
	s_coop = TheGameSpyInfo->amIHost() ? TheHostGameMode == HOST_MODE_COOP && TheCoopPick.kind > 0
		: TheGameSpyInfo->getCurrentStagingRoom()->getCoopKind() > 0;
	// One Flag is picked at Create Game and stays the room's: no box in the room turns it off; the options
	// the room sends from here on carry it (CP=1), and the server hears a classic room
	if (TheGameSpyInfo->amIHost() && TheHostGameMode == HOST_MODE_ONE_FLAG)
		TheGameSpyInfo->getCurrentStagingRoom()->setCaptain( TRUE );
	if (TheGameSpyInfo->amIHost() && TheHostGameMode == HOST_MODE_NOMAD)
		TheGameSpyInfo->getCurrentStagingRoom()->setSmallMap( TRUE );
	if (s_directStrike && !TheGameSpyInfo->amIHost())
		DEBUG_LOG(("ONLINE DIRECTSTRIKE joiner room map=%s\n", TheGameSpyInfo->getCurrentStagingRoom()->getMap().str()));
	if (s_apocalypse && !TheGameSpyInfo->amIHost())
		DEBUG_LOG(("ONLINE APOCALYPSE joiner room map=%s\n", TheGameSpyInfo->getCurrentStagingRoom()->getMap().str()));

	//initialize the gadgets
	EnableSlotListUpdates(FALSE);
	InitWOLGameGadgets();
	EnableSlotListUpdates(TRUE);
	TheGameSpyInfo->registerTextWindow(listboxGameSetupChat);

	//The dialog needs to react differently depending on whether it's the host or not.
	TheMapCache->updateCache();
	GameSpyStagingRoom *game = TheGameSpyInfo->getCurrentStagingRoom();
	GameSpyGameSlot *hostSlot = game->getGameSpySlot(0);
	hostSlot->setAccept();
	if (TheGameSpyInfo->amIHost())
	{
		OptionPreferences natPref;
		CustomMatchPreferences customPref;
		hostSlot->setColor( customPref.getPreferredColor() );
		hostSlot->setPlayerTemplate( customPref.getPreferredFaction() );
		hostSlot->setSkins( TankSkin_localLoadout() );
		hostSlot->setNATBehavior((FirewallHelperClass::FirewallBehaviorType)natPref.getFirewallBehavior());
		hostSlot->setPingString(TheGameSpyInfo->getPingString());
		// a Direct Strike host picks the island's seed now, before any options go out, and the seed goes to
		// the seats in the map's name; a Classic one opens on its last map
		AsciiString hostMap = onlineScriptMap( customPref.getPreferredMap() );
		if (s_directStrike && SetDirectStrikeMap(game))
		{
			hostMap = game->getMap();
			DEBUG_LOG(("ONLINE DIRECTSTRIKE host room map=%s\n", hostMap.str()));
		}
		if (s_apocalypse && SetApocalypseMap(game, TRUE))
		{
			hostMap = game->getMap();
			DEBUG_LOG(("ONLINE APOCALYPSE host room map=%s\n", hostMap.str()));
		}
		if (s_aod && SetAodMap(game, TRUE))
		{
			hostMap = game->getMap();
			DEBUG_LOG(("ONLINE AOD host room map=%s\n", hostMap.str()));
		}
		if (s_koth && SetKothMap(game, TRUE))
		{
			hostMap = game->getMap();
			DEBUG_LOG(("ONLINE KOTH host room map=%s\n", hostMap.str()));
		}
		// a co-op room stands on the mission's map, and its options carry the mission to every seat
		if (s_coop)
		{
			const AsciiString missionMap = GameLogic_setUpCoopMission( TheCoopPick.kind, TheCoopPick.campaign, TheCoopPick.mission,
				TheCoopPick.difficulty, TheCoopPick.general );
			if (missionMap.isNotEmpty())
				hostMap = missionMap;
			game->setCoop( TheCoopPick.kind, TheCoopPick.campaign, TheCoopPick.mission, TheCoopPick.difficulty, TheCoopPick.general );
			DEBUG_LOG(("ONLINE COOP host room map=%s campaign=%s mission=%d difficulty=%d general=%d\n", hostMap.str(),
				TheCoopPick.campaign.str(), TheCoopPick.mission, TheCoopPick.difficulty, TheCoopPick.general));
			// NEXT MISSION: the partner of the one just won asked in at once
			if (CoopContinueLive() && TheCoopContinue.host && !TheCoopContinue.invited)
			{
				TheCoopContinue.invited = TRUE;
				OnlineInviteCoopMate();
			}
		}
		game->setMap(hostMap);

		// Recorded stats games can never limit superweapons, limit armies, or have inflated starting cash.
		// This should probably be enforced at the gamespy level as well, to prevent expoits.
		Int isUsingStats = TheGameSpyGame->getUseStats();
		game->setStartingCash( isUsingStats? TheMultiplayerSettings->getDefaultStartingMoney() : customPref.getStartingCash() );
		game->setSuperweaponRestriction( isUsingStats? 0 : customPref.getSuperweaponRestriction() );
		game->setPeaceTime( isUsingStats? 0 : customPref.getInt( "PeaceTime", 0 ) );
		game->setUnitLimit( isUsingStats ? 0 : customPref.getInt( "UnitLimit", 0 ) );
		// a recorded stats game is the ranked one, so it plays the tournament list
		game->setProRules( isUsingStats || customPref.getInt( "ProRules", 1 ) != 0 );
		/* No room offers Hidden Map since 2026-11-25.  The host forces it off here, where the room is built, because
			 the game info may still hold the TRUE a ranked Quick Match set (WOLQuickMatchMenu), and an old preference's
			 StartShrouded line stays unread; joiners take whatever the host's options string says. */
		game->setStartShrouded( FALSE );
		game->setDayNight( !isUsingStats && customPref.getInt( "DayNight", 0 ) != 0 );
		game->setSupplyRegrow( isUsingStats || customPref.getInt( "SupplyRegrow", 1 ) != 0 );
		game->setExtremeAI( !isUsingStats && customPref.getInt( "ExtremeAI", 0 ) != 0 );
		game->setAISurrender( customPref.getInt( "AISurrender", 1 ) != 0 );
		game->setFearlessAI( !isUsingStats && customPref.getInt( "FearlessAI", 0 ) != 0 );
		game->setAodLevel( Aod_clampLevel( customPref.getInt( "AodLevel", AOD_LEVEL_ROOM ) ) );	// written onto an AOD map's string alone
		game->setIncomeSharing( isUsingStats ? INCOME_SHARING_OFF : customPref.getInt( "IncomeSharing", INCOME_SHARING_OFF ) );
		game->setTechRespawn( isUsingStats ? 0 : customPref.getInt( "TechRespawn", 0 ) );
		game->setSupplyPileLimit( isUsingStats ? 0 : customPref.getInt( "SupplyPileLimit", 0 ) );
		game->setGameSpeedPercent( isUsingStats ? game->getDefaultGameSpeedPercent() : customPref.getInt( "GameSpeed", game->getDefaultGameSpeedPercent() ) );
		if (isUsingStats)
			game->setOldFactionsOnly( 0 );

		//game->setOldFactionsOnly( customPref.getFactionsLimited() );
    if ( game->oldFactionsOnly() )
    {
      // Make sure host follows the old factions only restrictions!
      const PlayerTemplate *fac = ThePlayerTemplateStore->getNthPlayerTemplate(hostSlot->getPlayerTemplate());

      if ( fac != NULL && !fac->isOldFaction() )
      {
        hostSlot->setPlayerTemplate( PLAYERTEMPLATE_RANDOM );
      }
    }

		for (Int i=1; i<MAX_SLOTS; ++i)
		{
			GameSpyGameSlot *slot = game->getGameSpySlot(i);
			slot->setState( SLOT_OPEN );
		}

		AsciiString lowerMap = hostMap;
		lowerMap.toLower();
		std::map<AsciiString, MapMetaData>::iterator it = TheMapCache->find(lowerMap);
		if (it != TheMapCache->end())
		{
			hostSlot->setMapAvailability(TRUE);
			game->setMapCRC( it->second.m_CRC );
			game->setMapSize( it->second.m_filesize );

			game->adjustSlotsForMap(); // BGC- adjust the slots for the new map.
		}

		if (s_directStrike)
		{
			FitDirectStrikeRoom(game);
			// a Direct Strike room opens at 1.0x, off the online default, so it goes out as SP=100; the lobby's chip changes it
			game->setGameSpeedPercent(RETAIL_GAME_SPEED_PERCENT);
		}
		if (s_apocalypse)
		{
			FitApocalypseRoom(game);
			if (buttonSelectMap)
				buttonSelectMap->winEnable( FALSE );	// the map is the mode's, made again for the seats on Start
		}
		if (s_aod)
		{
			FitAodRoom(game);
			if (buttonSelectMap)
				buttonSelectMap->winEnable( FALSE );
		}
		if (s_koth)
		{
			FitKothRoom(game);
			if (buttonSelectMap)
				buttonSelectMap->winEnable( FALSE );
		}
		FitDeathmatchRoom(game);
		if (s_coop)
		{
			// two seats whatever the mission map's starts said (adjustSlotsForMap above), the rest closed
			for (Int i = 1; i < MAX_SLOTS; ++i)
				game->getGameSpySlot(i)->setState( i < COOP_SEATS ? SLOT_OPEN : SLOT_CLOSED );
			if (buttonSelectMap)
				buttonSelectMap->winEnable( FALSE );
			setRoomTitle();
		}

		WOLDisplaySlotList();
		WOLDisplayGameOptions();
	}
	else
	{
		OptionPreferences natPref;
		CustomMatchPreferences customPref;
		AsciiString options;
		PeerRequest req;
		UnicodeString uName = hostSlot->getName();
		AsciiString aName;
		aName.translate(uName);
		req.peerRequestType = PeerRequest::PEERREQUEST_UTMPLAYER;
		req.UTM.isStagingRoom = TRUE;
		req.id = "REQ/";
		req.nick = aName.str();
		options.format("PlayerTemplate=%d", customPref.getPreferredFaction());
		req.options = options.str();
		TheGameSpyPeerMessageQueue->addRequest(req);
		options.format("Color=%d", customPref.getPreferredColor());
		req.options = options.str();
		TheGameSpyPeerMessageQueue->addRequest(req);
		options.format("NAT=%d", natPref.getFirewallBehavior());
		req.options = options.str();
		TheGameSpyPeerMessageQueue->addRequest(req);
		if (TankSkin_localLoadout() != 0)
		{
			// the field without its leading comma: "Skins=K1.2.3"
			options.format("Skins=%s", TankSkin_slotField(TankSkin_localLoadout()).str() + 1);
			req.options = options.str();
			TheGameSpyPeerMessageQueue->addRequest(req);
		}
		options.format("Ping=%s", TheGameSpyInfo->getPingString().str());
		req.options = options.str();
		TheGameSpyPeerMessageQueue->addRequest(req);
   
		game->setMapCRC( game->getMapCRC() );		// force a recheck
		game->setMapSize( game->getMapSize() ); // of if we have the map

		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			//I'm a client, disable the controls I can't touch.
			if (!comboBoxPlayer[i])
				continue;
			comboBoxPlayer[i]->winEnable(FALSE);

			comboBoxColor[i]->winEnable(FALSE);
			comboBoxPlayerTemplate[i]->winEnable(FALSE);
			comboBoxTeam[i]->winEnable(FALSE);
//			buttonStartPosition[i]->winEnable(FALSE);
			// the map's start spots are its own, eight of them, past the layout's sixteen rows' first eight
			if (buttonMapStartPosition[i])
				buttonMapStartPosition[i]->winEnable(FALSE);

		}
		buttonStart->winSetText(TheGameText->fetch("GUI:Accept"));
		buttonStart->winEnable( FALSE );
		buttonSelectMap->winEnable( FALSE );
    comboBoxStartingCash->winEnable( FALSE );      // Can look but only host can touch
    // the superweapon box is UpdateSuperweaponComboBox's to enable; see superweaponIsTheHostsToPick
    // the peace time box is UpdatePeaceTimeComboBox's to enable; see peaceTimeIsTheHostsToPick
		initialAcceptEnable = FALSE;
	}

	// Show the Menu
	layout->hide( FALSE );
	
	// Make sure the text fields are clear
	GadgetListBoxReset( listboxGameSetupChat );
	GadgetTextEntrySetText(textEntryChat, UnicodeString::TheEmptyString);	

	initDone = true;
	if (TheGameSpyInfo && TheGameSpyInfo->getCurrentStagingRoom())
	{
		std::vector<UnicodeString> initialSeed;
		s_wolChangeLog.diffAndUpdate( TheGameSpyInfo->getCurrentStagingRoom(), initialSeed );
	}
	TheGameSpyInfo->setGameOptions();
	//TheShell->registerWithAnimateManager(parentWOLGameSetup, WIN_ANIMATION_SLIDE_TOP, TRUE);
	WOLPositionStartSpots();

	lastSlotlistTime = 0;
	enterTime = Clock_Milliseconds();

	// Set Keyboard to chat entry
	TheWindowManager->winSetFocus( textEntryChat );
	raiseMessageBoxes = true;
	TheTransitionHandler->setGroup("GameSpyGameOptionsMenuFade");

	// a co-op room's screen before the staging room draws even once
	s_coopComing = TheCoopRoomComing;
	TheCoopRoomComing = FALSE;
	openCoopLobby();
}// void WOLGameSetupMenuInit( WindowLayout *layout, void *userData )

//-------------------------------------------------------------------------------------------------
/** This is called when a shutdown is complete for this menu */
//-------------------------------------------------------------------------------------------------
static void shutdownComplete( WindowLayout *layout )
{

	isShuttingDown = false;

	// hide the layout
	layout->hide( TRUE );

	// a co-op room came from the hub, out of the custom lobby, and every way out of it goes back there
	if (s_coop)
		nextScreen = NULL;

	// our shutdown is complete
	TheShell->shutdownComplete( layout, (nextScreen != NULL) );

	if (nextScreen != NULL)
	{
		if (!TheGameSpyPeerMessageQueue || !TheGameSpyPeerMessageQueue->isConnected())
		{
			DEBUG_LOG(("GameSetup shutdownComplete() - skipping push because we're disconnected\n"));
		}
		else
		{
			TheShell->push(nextScreen);
		}
	}

	/*
	if (launchGameNext)
	{
		TheGameSpyGame->launchGame();
		TheGameSpyInfo->leaveStagingRoom();
	}
	*/

	nextScreen = NULL;

}  // end if

//-------------------------------------------------------------------------------------------------
/** GameSpy Game Options menu shutdown method */
//-------------------------------------------------------------------------------------------------
void WOLGameSetupMenuShutdown( WindowLayout *layout, void *userData )
{
	s_wolChangeLog.reset();
	s_wolStartCountdownSec = 0;
	s_wolStartCountdownNextMs = 0;
	LobbyStartModalHide();
	closeCoopLobby();
	TheGameSpyInfo->unregisterTextWindow(listboxGameSetupChat);
	// the room's mode ends with the room, by leaving it, a disconnect or a match; the next host is asked again
	TheHostGameMode = HOST_MODE_CLASSIC;

	if( WOLMapSelectLayout )
	{
		WOLMapSelectLayout->destroyWindows();
		WOLMapSelectLayout->deleteInstance();
		WOLMapSelectLayout = NULL;
	}
	parentWOLGameSetup = NULL;
	EnableSlotListUpdates(FALSE);
	DeinitWOLGameGadgets();
	if (TheEstablishConnectionsMenu != NULL)
	{
		TheEstablishConnectionsMenu->endMenu();
	}
	initDone = false;

	isShuttingDown = true;

	// if we are shutting down for an immediate pop, skip the animations
	Bool popImmediate = *(Bool *)userData;
	if( popImmediate )
	{

		shutdownComplete( layout );
		return;

	}  //end if

	TheShell->reverseAnimatewindow();

	RaiseGSMessageBox();
	TheTransitionHandler->reverse("GameSpyGameOptionsMenuFade");
}  // void WOLGameSetupMenuShutdown( WindowLayout *layout, void *userData )

static void fillPlayerInfo(const PeerResponse *resp, PlayerInfo *info)
{
	info->m_name			= resp->nick.c_str();
	info->m_profileID	= resp->player.profileID;
	info->m_flags			= resp->player.flags;
	info->m_wins			= resp->player.wins;
	info->m_losses		= resp->player.losses;
	info->m_locale		= resp->locale.c_str();
	info->m_rankPoints= resp->player.rankPoints;
	info->m_side			= resp->player.side;
	info->m_preorder	= resp->player.preorder;
}

//-------------------------------------------------------------------------------------------------
/** Lan Game Options menu update method */
//-------------------------------------------------------------------------------------------------
void WOLGameSetupMenuUpdate( WindowLayout * layout, void *userData)
{
	// We'll only be successful if we've requested to 
	if(isShuttingDown && TheShell->isAnimFinished() && TheTransitionHandler->isFinished())
	{
		shutdownComplete(layout);
		return;
	}

	if (raiseMessageBoxes)
	{
		RaiseGSMessageBox();
		raiseMessageBoxes = false;
	}

	GameSpyStagingRoom *room = TheGameSpyInfo->getCurrentStagingRoom();
	// the shutdown clears the gadgets before its exit animation plays, and this runs through that animation
	if (parentWOLGameSetup && room && !room->isGameInProgress())
	{
		fitRandomMapToRoom(room);
		// a team change held while its list was open lands now
		LobbyRoomUpdate();
		if (room->amIHost() && s_wolStartCountdownSec > 0 && Clock_Milliseconds() >= s_wolStartCountdownNextMs)
		{
			--s_wolStartCountdownSec;
			if (s_wolStartCountdownSec > 0)
			{
				s_wolStartCountdownNextMs = Clock_Milliseconds() + 1000;
				wolBroadcastStartTimer( s_wolStartCountdownSec );
				LobbyStartModalShow( s_wolStartCountdownSec, wolCancelStartCountdown );
			}
			else
			{
				s_wolStartCountdownNextMs = 0;
				LobbyStartModalHide();
				wolLaunchNow( room );
			}
		}
	}

	if (TheShell->isAnimFinished() && !buttonPushed && TheGameSpyPeerMessageQueue)
	{
		HandleBuddyResponses();
		HandlePersistentStorageResponses();

		// a Start held on the server's answer: refused (maintenance for a room made before it, nothost,
		// throttled...), the room stays as it was, Start is live again and the box says why; a game.start
		// launches through PEERRESPONSE_GAMESTART and lets the hold go
		if (s_startHeld && !OnlineIsHostStartWaiting())
		{
			AsciiString code, until;
			if (OnlineTakeStartRefusal( code, until ))
			{
				s_startHeld = FALSE;
				if (buttonStart)
					buttonStart->winEnable( TRUE );
				UnicodeString why;
				if (code == "maintenance")
					why = OnlineMaintenanceText( until );
				else
				{
					UnicodeString word;
					word.translate( code );
					why.format( TheGameText->fetch( "GUI:OnlineStartRefused" ), word.str() );
				}
				DEBUG_LOG(("ONLINE START refused code=%s\n", code.str()));
				GSMessageBoxOk( TheGameText->fetch( code == "maintenance" ? "GUI:OnlineMaintenanceTitle" : "GUI:Error" ), why );
			}
			else if (TheGameSpyGame && TheGameSpyGame->isGameInProgress())
				s_startHeld = FALSE;
		}

		if (TheGameSpyGame && TheGameSpyGame->isGameInProgress())
		{
			if (TheGameSpyInfo->isDisconnectedAfterGameStart(NULL))
			{
				return; // already been disconnected, so don't worry.
			}

			Int allowedMessages = TheGameSpyInfo->getMaxMessagesPerUpdate();
			Bool sawImportantMessage = FALSE;
			PeerResponse resp;
			while (allowedMessages-- && !sawImportantMessage && TheGameSpyPeerMessageQueue->getResponse( resp ))
			{
				switch (resp.peerResponseType)
				{
				case PeerResponse::PEERRESPONSE_DISCONNECT:
					{
						sawImportantMessage = TRUE;
						AsciiString disconMunkee;
						disconMunkee.format("GUI:GSDisconReason%d", resp.discon.reason);

						// check for scorescreen
						NameKeyType listboxChatWindowScoreScreenID = NAMEKEY("ScoreScreen.wnd:ListboxChatWindowScoreScreen");
						GameWindow *listboxChatWindowScoreScreen = TheWindowManager->winGetWindowFromId( NULL, listboxChatWindowScoreScreenID );
						if (listboxChatWindowScoreScreen)
						{
							GadgetListBoxAddEntryText(listboxChatWindowScoreScreen, TheGameText->fetch(disconMunkee),
								GameSpyColor[GSCOLOR_DEFAULT], -1);
						}
						else
						{
							// still ingame
							TheInGameUI->message(disconMunkee);
						}
						TheGameSpyInfo->markAsDisconnectedAfterGameStart(resp.discon.reason);
					}
				}
			}

			return; // if we're in game, all we care about is if we've been disconnected from the chat server
		}

		Bool isHosting = TheGameSpyInfo->amIHost(); // only while in game setup screen
		isHosting = isHosting || (TheGameSpyGame && TheGameSpyGame->isInGame() && TheGameSpyGame->amIHost()); // while in game
		// the first slot list comes over a player-to-player connection when a route is set, and at 300 ms of
		// ping that connection can still be coming up after ten seconds
		if (!isHosting && !lastSlotlistTime && Clock_Milliseconds() > enterTime + (TheTransportRoute ? 30000 : 10000))
		{
			// don't do this if we're disconnected
			if (TheGameSpyPeerMessageQueue->isConnected())
			{
				// haven't seen ourselves
				buttonPushed = true;
				DEBUG_LOG(("Haven't seen ourselves in slotlist\n"));
				SendStagingLeaveReason("NOSLOTLIST", AsciiString::TheEmptyString);
				if (TheGameSpyGame)
					TheGameSpyGame->reset();
				TheGameSpyInfo->leaveStagingRoom();
				//TheGameSpyInfo->joinBestGroupRoom();
				GSMessageBoxOk(TheGameText->fetch("GUI:HostLeftTitle"), TheGameText->fetch("GUI:HostLeft"));
				nextScreen = "Menus/WOLCustomLobby.wnd";
				TheShell->pop();
			}
			return;
		}

		if (TheNAT != NULL) {
			NATStateType NATState = TheNAT->update();
			if (NATState == NATSTATE_DONE)
			{
				//launchGameNext = TRUE;
				//TheShell->pop();
				TheGameSpyGame->launchGame();
				if (TheGameSpyInfo) // this can be blown away by a disconnect on the map transfer screen
					TheGameSpyInfo->leaveStagingRoom();
				return;
			}
			else if (NATState == NATSTATE_FAILED)
			{
				// Just back out.  This cleans up some slot list problems
				buttonPushed = true;

				// delete TheNAT, its no good for us anymore.
				delete TheNAT;
				TheNAT = NULL;

				TheGameSpyInfo->getCurrentStagingRoom()->reset();
				TheGameSpyInfo->leaveStagingRoom();
				//TheGameSpyInfo->joinBestGroupRoom();
				GSMessageBoxOk(TheGameText->fetch("GUI:Error"), TheGameText->fetch("GUI:NATNegotiationFailed"));
				nextScreen = "Menus/WOLCustomLobby.wnd";
				TheShell->pop();
				return;
			}
		}

		onlineStagingScript();
		openCoopLobby();
		continueCoopRoom();

		PeerResponse resp;

		Int allowedMessages = TheGameSpyInfo->getMaxMessagesPerUpdate();
		Bool sawImportantMessage = FALSE;
		while (allowedMessages-- && !sawImportantMessage)
		{

		if (!TheLobbyQueuedUTMs.empty())
		{
			DEBUG_LOG(("Got response from queued lobby UTM list\n"));
			resp = TheLobbyQueuedUTMs.front();
			TheLobbyQueuedUTMs.pop_front();
		}
		else if (TheGameSpyPeerMessageQueue->getResponse( resp ))
		{
			DEBUG_LOG(("Got response from message queue\n"));
		}
			else
		{
				break;
			}
			switch (resp.peerResponseType)
			{
			case PeerResponse::PEERRESPONSE_FAILEDTOHOST:
				{
					// oops - we've not heard from the qr server.  bail.
					TheGameSpyInfo->addText(TheGameText->fetch("GUI:GSFailedToHost"), GameSpyColor[GSCOLOR_DEFAULT], NULL);
				}
				break;
			case PeerResponse::PEERRESPONSE_GAMESTART:
				{
					s_wolStartCountdownSec = 0;
					s_wolStartCountdownNextMs = 0;
					LobbyStartModalHide();
					sawImportantMessage = TRUE;
					GameSpyStagingRoom *myGame = TheGameSpyInfo->getCurrentStagingRoom();
					if (!myGame || !myGame->isInGame())
						break;

					if (!TheGameSpyGame)
						break;

					SendStatsToOtherPlayers(TheGameSpyGame);

					// we've started, there's no going back
					// i.e. disable the back button.
					buttonBack->winEnable(FALSE);
					GameWindow *buttonBuddy = TheWindowManager->winGetWindowFromId(NULL, NAMEKEY("GameSpyGameOptionsMenu.wnd:ButtonCommunicator"));
					if (buttonBuddy)
						buttonBuddy->winEnable(FALSE);
					GameSpyCloseOverlay(GSOVERLAY_BUDDY);

					*TheGameSpyGame = *myGame;
					TheGameSpyGame->startGame(0);
				}
				break;
			case PeerResponse::PEERRESPONSE_PLAYERCHANGEDFLAGS:
				{
					PlayerInfo p;
					fillPlayerInfo(&resp, &p);
					TheGameSpyInfo->updatePlayerInfo(p);
					WOLDisplaySlotList();
				}
				break;
			case PeerResponse::PEERRESPONSE_PLAYERINFO:
				{
					PlayerInfo p;
					fillPlayerInfo(&resp, &p);
					TheGameSpyInfo->updatePlayerInfo(p);
					WOLDisplaySlotList();
					// send out new slotlist if I'm host
					TheGameSpyInfo->setGameOptions();
				}
				break;
			case PeerResponse::PEERRESPONSE_PLAYERJOIN:
				{
					if (resp.player.roomType != StagingRoom)
					{
						break;
					}
					sawImportantMessage = TRUE;
					PlayerInfo p;
					fillPlayerInfo(&resp, &p);
					TheGameSpyInfo->updatePlayerInfo(p);

					if (p.m_profileID)
					{
						if (TheGameSpyPSMessageQueue->findPlayerStatsByID(p.m_profileID).id == 0)
						{
							PSRequest req;
							req.requestType = PSRequest::PSREQUEST_READPLAYERSTATS;
							req.player.id = p.m_profileID;
							TheGameSpyPSMessageQueue->addRequest(req);
						}
					}

					// check if we have room for the dude
					GameInfo *game = TheGameSpyInfo->getCurrentStagingRoom();
					if (TheGameSpyInfo->amIHost() && game)
					{
						if (TheNAT)
						{
							// ditch him
							PeerRequest req;
							req.peerRequestType = PeerRequest::PEERREQUEST_UTMPLAYER;
							req.UTM.isStagingRoom = TRUE;
							req.id = "KICK/";
							req.nick = p.m_name.str();
							req.options = "GameStarted";
							TheGameSpyPeerMessageQueue->addRequest(req);
						}
						else
						{
							// look for room for him
							// See if there's room
							// First get the number of players currently in the room.
							Int numPlayers = 0;
							for (Int player = 0; player < MAX_SLOTS; ++player)
							{
								if (game->getSlot(player)->isOccupied() &&
									game->getSlot(player)->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER)
								{
									++numPlayers;
								}
							}

							// now get the number of starting spots on the map.
							Int numStartingSpots = MAX_SLOTS;
							const MapMetaData *md = TheMapCache->findMap(game->getMap());
							if (md != NULL)
							{
								numStartingSpots = md->m_numPlayers;
							}

							Int openSlotIndex = -1;
							for (Int i=0; i<MAX_SLOTS; ++i)
							{
								const GameSlot *slot = game->getConstSlot(i);
								if (slot && slot->isOpen())
								{
									openSlotIndex = i;
									break;
								}
							}

							if (openSlotIndex >= 0)
							{
								// add him
								GameSlot newSlot;
								UnicodeString uName;
								uName.translate(p.m_name);
								newSlot.setState(SLOT_PLAYER, uName);
								newSlot.setIP(ntohl(resp.player.IP));
								game->setSlot( openSlotIndex, newSlot );
								game->resetAccepted(); // BGC - need to unaccept everyone if someone joins the game.
							}
							else
							{
								// ditch him
								PeerRequest req;
								req.peerRequestType = PeerRequest::PEERREQUEST_UTMPLAYER;
								req.UTM.isStagingRoom = TRUE;
								req.id = "KICK/";
								req.nick = p.m_name.str();
								req.options = "GameFull";
								TheGameSpyPeerMessageQueue->addRequest(req);
							}

							// send out new slotlist if I'm host
							TheGameSpyInfo->setGameOptions();
						}
					}
					WOLDisplaySlotList();
				}
				break;

			case PeerResponse::PEERRESPONSE_PLAYERLEFT:
				{
					if ((s_wolStartCountdownSec > 0 || LobbyStartModalIsOpen()) && TheGameSpyInfo && TheGameSpyInfo->amIHost())
						wolCancelStartCountdown();
					sawImportantMessage = TRUE;
					PlayerInfo p;
					fillPlayerInfo(&resp, &p);
					TheGameSpyInfo->playerLeftGroupRoom(resp.nick.c_str());

					if (TheGameSpyGame && TheGameSpyGame->isGameInProgress())
					{
						break;
					}

					if (TheNAT == NULL) // don't update slot list if we're trying to start a game
					{

						GameInfo *game = TheGameSpyInfo->getCurrentStagingRoom();
						if (game && TheGameSpyInfo->amIHost())
						{
							Int idx = game->getSlotNum(resp.nick.c_str());
							if (idx >= 0)
							{
								game->getSlot(idx)->setState(SLOT_OPEN);
								game->resetAccepted(); // BGC - need to unaccept everyone if someone leaves the game.
							}
						}

						// send out new slotlist if I'm host
						TheGameSpyInfo->setGameOptions();
						WOLDisplaySlotList();
						
						if (game && !TheGameSpyInfo->amIHost())
						{
							Int idx = game->getSlotNum(resp.nick.c_str());
							if (idx == 0)
							{
								// host left
								buttonPushed = true;
								TheGameSpyInfo->getCurrentStagingRoom()->reset();
								TheGameSpyInfo->leaveStagingRoom();
								//TheGameSpyInfo->joinBestGroupRoom();
								GSMessageBoxOk(TheGameText->fetch("GUI:HostLeftTitle"), TheGameText->fetch("GUI:HostLeft"));
								nextScreen = "Menus/WOLCustomLobby.wnd";
								TheShell->pop();
							}
						}

					}
				}
				break;

			case PeerResponse::PEERRESPONSE_MESSAGE:
				{
					if (OnlineIsEnabled())
						DEBUG_LOG(("ONLINE CHAT where=staging from=%s text=%s\n", resp.nick.c_str(), WideCharAsUtf8( resp.text.c_str() ).str()));
					TheGameSpyInfo->addChat(resp.nick.c_str(), resp.message.profileID,
						UnicodeString(resp.text.c_str()), !resp.message.isPrivate, resp.message.isAction, listboxGameSetupChat);
				}
				break;

			case PeerResponse::PEERRESPONSE_DISCONNECT:
				{
					sawImportantMessage = TRUE;
					UnicodeString title, body;
					AsciiString disconMunkee;
					disconMunkee.format("GUI:GSDisconReason%d", resp.discon.reason);
					title = TheGameText->fetch( "GUI:GSErrorTitle" );
					body = TheGameText->fetch( disconMunkee );
					GameSpyCloseAllOverlays();
					GSMessageBoxOk( title, body );
					TheGameSpyInfo->reset();
					TheShell->pop();
				}

			case PeerResponse::PEERRESPONSE_ROOMUTM:
				{
					sawImportantMessage = TRUE;
#if defined(_DEBUG) || defined(_INTERNAL)
					if (g_debugSlots)
					{
						DEBUG_LOG(("About to process a room UTM.  Command is '%s', command options is '%s'\n",
							resp.command.c_str(), resp.commandOptions.c_str()));
					}
#endif
					if (!strcmp(resp.command.c_str(), "SL"))
					{
						// slotlist
						GameSpyStagingRoom *game = TheGameSpyInfo->getCurrentStagingRoom();
						Bool isValidSlotList = game && game->getSlot(0) && game->getSlot(0)->isPlayer( resp.nick.c_str() ) && !TheGameSpyInfo->amIHost();
						if (!isValidSlotList)
						{
							SLOTLIST_DEBUG_LOG(("Not a valid slotlist\n"));
							if (!game)
							{
								SLOTLIST_DEBUG_LOG(("No game!\n"));
							}
							else
							{
								if (!game->getSlot(0))
								{
									SLOTLIST_DEBUG_LOG(("No slot 0!\n"));
								}
								else
								{
									if (TheGameSpyInfo->amIHost())
									{
										SLOTLIST_DEBUG_LOG(("I'm the host!\n"));
									}
									else
									{
										SLOTLIST_DEBUG_LOG(("Not from the host!  isHuman:%d, name:'%s', sender:'%s'\n",
											game->getSlot(0)->isHuman(), WideCharAsUtf8( game->getSlot(0)->getName().str() ).str(),
											resp.nick.c_str()));
									}
								}
							}
						}
						else // isValidSlotList
						{
							Int oldLocalSlotNum = (game->isInGame()) ? game->getLocalSlotNum() : -1;
							Bool wasInGame = oldLocalSlotNum >= 0;
							AsciiString oldMap = game->getMap();
							UnsignedInt oldMapCRC, newMapCRC;
							oldMapCRC = game->getMapCRC();

							AsciiString options = resp.commandOptions.c_str();
							options.trim();
							UnsignedShort ports[MAX_SLOTS];
							UnsignedInt ips[MAX_SLOTS];
							Int i;
							for (i=0; i<MAX_SLOTS; ++i)
							{
								if (game && game->getConstSlot(i))
								{
									ips[i] = game->getConstSlot(i)->getIP();
									ports[i] = game->getConstSlot(i)->getPort();
								}
								else
								{
									ips[i] = 0;
									ports[i] = 0;
								}
							}
							Bool optionsOK = ParseAsciiStringToGameInfo(game, options.str());
							if (TheNAT)
							{
								for (i=0; i<MAX_SLOTS; ++i)
								{
									if (game && game->getSlot(i))
									{
#ifdef DEBUG_LOGGING
										UnsignedShort newPort = game->getConstSlot(i)->getPort();
										UnsignedInt newIP = game->getConstSlot(i)->getIP();
										DEBUG_ASSERTLOG(newIP == ips[i], ("IP was different for player %d (%X --> %X)\n",
											i, ips[i], newIP));
										DEBUG_ASSERTLOG(newPort == ports[i], ("Port was different for player %d (%d --> %d)\n",
											i, ports[i], newPort));
#endif
										game->getSlot(i)->setPort(ports[i]);
										game->getSlot(i)->setIP(ips[i]);
									}
								}
							}
							Int newLocalSlotNum = (game->isInGame()) ? game->getLocalSlotNum() : -1;
							Bool isInGame = newLocalSlotNum >= 0;
							if (!optionsOK)
							{
								SLOTLIST_DEBUG_LOG(("Options are bad!  bailing!\n"));
								break;
							}
							else
							{
								SLOTLIST_DEBUG_LOG(("Options are good, local slot is %d\n", newLocalSlotNum));
								if (!isInGame)
								{
									SLOTLIST_DEBUG_LOG(("Not in game; players are:\n"));
									for (Int i=0; i<MAX_SLOTS; ++i)
									{
										const GameSpyGameSlot *slot = game->getGameSpySlot(i);
										if (slot && slot->isHuman())
										{
											UnicodeString munkee;
											munkee.format(u"\t%d: %ls", i, slot->getName().str());
											SLOTLIST_DEBUG_LOG(("%s\n", WideCharAsUtf8( munkee.str() ).str()));
										}
									}
								}
							}
							WOLDisplaySlotList();

							// if I changed map availability, send it across
							newMapCRC = game->getMapCRC();
							if (isInGame)
							{
								lastSlotlistTime = Clock_Milliseconds();
								if ( (oldMapCRC ^ newMapCRC) || (!wasInGame && isInGame) )
								{
									// it changed.  send it
									UnicodeString hostName = TheGameSpyInfo->getCurrentStagingRoom()->getSlot(0)->getName();
									AsciiString asciiName;
									asciiName.translate(hostName);
									PeerRequest req;
									req.peerRequestType = PeerRequest::PEERREQUEST_UTMPLAYER;
									req.UTM.isStagingRoom = TRUE;
									req.id = "MAP";
									req.nick = asciiName.str();
									req.options = (game->getSlot(newLocalSlotNum)->hasMap())?"1":"0";
									TheGameSpyPeerMessageQueue->addRequest(req);
									if (!game->getSlot(newLocalSlotNum)->hasMap())
									{
										UnicodeString text;
										UnicodeString mapDisplayName;
										const MapMetaData *mapData = TheMapCache->findMap( game->getMap() );
										Bool willTransfer = TRUE;
										if (mapData)
										{
											mapDisplayName.format(u"%ls", mapData->m_displayName.str());
											willTransfer = !mapData->m_isOfficial;
										}
										else
										{
											mapDisplayName.format(u"%hs", TheGameState->getMapLeafName(game->getMap()).str());
											willTransfer = WouldMapTransfer(game->getMap());
										}
										// a generated map is built on every seat from its name and never sent
										if (isGeneratedMapPath(game->getMap()))
											text.format(TheGameText->fetch("GUI:LocalPlayerMapDiffers"), mapDisplayName.str());
										else if (willTransfer)
											text.format(TheGameText->fetch("GUI:LocalPlayerNoMapWillTransfer"), mapDisplayName.str());
										else
											text.format(TheGameText->fetch("GUI:LocalPlayerNoMap"), mapDisplayName.str());
										TheGameSpyInfo->addText(text, GameSpyColor[GSCOLOR_DEFAULT], listboxGameSetupChat);
									}
								}
								if (!initialAcceptEnable)
								{
									buttonStart->winEnable( TRUE );
									initialAcceptEnable = TRUE;
								}
							}
							else
							{
								if (lastSlotlistTime)
								{
									// can't see ourselves
									buttonPushed = true;
									DEBUG_LOG(("Can't see ourselves in slotlist %s\n", options.str()));
									SendStagingLeaveReason("DROPPED", AsciiString::TheEmptyString);
									TheGameSpyInfo->getCurrentStagingRoom()->reset();
									TheGameSpyInfo->leaveStagingRoom();
									//TheGameSpyInfo->joinBestGroupRoom();
									GSMessageBoxOk(TheGameText->fetch("GUI:GSErrorTitle"), TheGameText->fetch("GUI:GSKicked"));
									nextScreen = "Menus/WOLCustomLobby.wnd";
									TheShell->pop();
								}
							}
						}
					}
					else if (!strcmp(resp.command.c_str(), "LEFT"))
					{
						// a joiner gave up on a check of its own; the host is the one who can act on why
						AsciiString options = resp.commandOptions.c_str();
						AsciiString reason;
						options.nextToken(&reason, " ");
						options.trim();
						DEBUG_LOG(("Staging: %s left on its own check: %s '%s'\n", resp.nick.c_str(), reason.str(), options.str()));
						const char *label = NULL;
						if (reason == "NOHOST")
							label = "GUI:JoinerLeftNoHost";
						else if (reason == "NOSLOTLIST")
							label = "GUI:JoinerLeftNoSlotList";
						else if (reason == "DROPPED")
							label = "GUI:JoinerLeftDropped";
						if (label && TheGameSpyInfo->amIHost())
						{
							UnicodeString text;
							text.format(TheGameText->fetch(label), resp.nick.c_str(), options.str());
							TheGameSpyInfo->addText(text, GameSpyColor[GSCOLOR_DEFAULT], listboxGameSetupChat);
						}
					}
					else if (!strcmp(resp.command.c_str(), "STC"))
					{
						GameInfo *game = TheGameSpyInfo->getCurrentStagingRoom();
						if (game && game->isInGame())
						{
							const Int sec = atoi( resp.commandOptions.c_str() );
							if (sec > 0)
							{
								if (game->getSlot(0) && game->getSlot(0)->isPlayer( resp.nick.c_str() ) && !game->amIHost())
									LobbyStartModalShow( sec, wolCancelStartCountdown );
							}
							else
							{
								if (TheGameSpyInfo->getLocalName().compareNoCase( resp.nick.c_str() ) != 0)
								{
									const Bool wasActive = (s_wolStartCountdownSec > 0) || LobbyStartModalIsOpen();
									s_wolStartCountdownSec = 0;
									s_wolStartCountdownNextMs = 0;
									LobbyStartModalHide();
									if (wasActive && TheGameText)
									{
										UnicodeString who;
										who.translate( resp.nick.c_str() );
										UnicodeString text;
										if (!who.isEmpty())
											text.format( TheGameText->fetch( "GUI:LobbyStartCancelled" ), who.str() );
										else
											text = TheGameText->fetch( "GUI:LobbyStartCancelledGeneric" );
										TheGameSpyInfo->addText( text, GameSpyColor[GSCOLOR_DEFAULT], listboxGameSetupChat );
									}
								}
							}
						}
					}
					else if (!strcmp(resp.command.c_str(), "HWS"))
					{
						// host wants to start
						GameInfo *game = TheGameSpyInfo->getCurrentStagingRoom();
						if (game && game->isInGame() && game->getSlot(0) && game->getSlot(0)->isPlayer( resp.nick.c_str() ))
						{
							Int slotNum = game->getLocalSlotNum();
							GameSlot *slot = game->getSlot(slotNum);
							if (slot && (slot->isAccepted() == false))
							{
								TheGameSpyInfo->addText(TheGameText->fetch("GUI:HostWantsToStart"), GameSpyColor[GSCOLOR_DEFAULT], listboxGameSetupChat);
							}
						}
					}
					else if (!strcasecmp(resp.command.c_str(), "NAT"))
					{
						if (TheNAT != NULL) {
							TheNAT->processGlobalMessage(-1, resp.commandOptions.c_str());
						}
					}
					else if (!strcasecmp(resp.command.c_str(), "Pings"))
					{
						if (!TheGameSpyInfo->amIHost())
						{
							AsciiString pings = resp.commandOptions.c_str();
							AsciiString token;
							for (Int i=0; i<MAX_SLOTS; ++i)
							{
								GameSpyGameSlot *slot = TheGameSpyInfo->getCurrentStagingRoom()->getGameSpySlot(i);
								if (pings.nextToken(&token, ","))
								{
									token.trim();
									slot->setPingString(token);
								}
								else
								{
									slot->setPingString("");
								}
							}
						}
					}
				}
				break;

			case PeerResponse::PEERRESPONSE_PLAYERUTM:
				{
					sawImportantMessage = TRUE;
					if (!strcmp(resp.command.c_str(), "STATS"))
					{
						PSPlayerStats stats = TheGameSpyPSMessageQueue->parsePlayerKVPairs(resp.commandOptions.c_str());
						if (stats.id && (TheGameSpyPSMessageQueue->findPlayerStatsByID(stats.id).id == 0))
							TheGameSpyPSMessageQueue->trackPlayerStats(stats);
						break;
					}
					GameSpyStagingRoom *game = TheGameSpyInfo->getCurrentStagingRoom();
					if (game)
					{
						Int slotNum = game->getSlotNum(resp.nick.c_str());
						if ((slotNum >= 0) && (slotNum < MAX_SLOTS) && (!strcasecmp(resp.command.c_str(), "NAT"))) {
							// this is a command for NAT negotiations, pass if off to TheNAT
							if (TheNAT != NULL) {
								TheNAT->processGlobalMessage(slotNum, resp.commandOptions.c_str());
							}
						}
						if (slotNum == 0 && !TheGameSpyInfo->amIHost())
						{
							if (!strcmp(resp.command.c_str(), "KICK"))
							{
								// oops - we've been kicked.  bail.
								buttonPushed = true;
								TheGameSpyInfo->getCurrentStagingRoom()->reset();
								TheGameSpyInfo->leaveStagingRoom();
								//TheGameSpyInfo->joinBestGroupRoom();
								UnicodeString message = TheGameText->fetch("GUI:GSKicked");
								AsciiString commandMessage = resp.commandOptions.c_str();
								commandMessage.trim();
								DEBUG_LOG(("We were kicked: reason was '%s'\n", resp.commandOptions.c_str()));
								if (commandMessage == "GameStarted")
								{
									message = TheGameText->fetch("GUI:GSKickedGameStarted");
								}
								else if (commandMessage == "GameFull")
								{
									message = TheGameText->fetch("GUI:GSKickedGameFull");
								}
								GSMessageBoxOk(TheGameText->fetch("GUI:GSErrorTitle"), message);
								nextScreen = "Menus/WOLCustomLobby.wnd";
								TheShell->pop();
							}
						}
						else if (slotNum > 0 && TheGameSpyInfo->amIHost())
						{
							if (!strcmp(resp.command.c_str(), "accept"))
							{
								game->getSlot(slotNum)->setAccept();
								TheGameSpyInfo->setGameOptions();
								WOLDisplaySlotList();
							}
							else if (!strcmp(resp.command.c_str(), "MAP"))
							{
								Bool hasMap = atoi(resp.commandOptions.c_str());
								game->getSlot(slotNum)->setMapAvailability(hasMap);
								if (!hasMap)
								{
									// tell the host the user doesn't have the map
									UnicodeString mapDisplayName;
									const MapMetaData *mapData = TheMapCache->findMap( game->getMap() );
									Bool willTransfer = TRUE;
									if (mapData)
									{
										mapDisplayName.format(u"%ls", mapData->m_displayName.str());
										willTransfer = !mapData->m_isOfficial;
									}
									else
									{
										mapDisplayName.format(u"%hs", game->getMap().str());
										willTransfer = WouldMapTransfer(game->getMap());
									}
									UnicodeString text;
									// a generated map is built on every seat from its name and never sent
									if (isGeneratedMapPath(game->getMap()))
										text.format(TheGameText->fetch("GUI:PlayerMapDiffers"), game->getSlot(slotNum)->getName().str(), mapDisplayName.str());
									else if (willTransfer)
										text.format(TheGameText->fetch("GUI:PlayerNoMapWillTransfer"), game->getSlot(slotNum)->getName().str(), mapDisplayName.str());
									else
										text.format(TheGameText->fetch("GUI:PlayerNoMap"), game->getSlot(slotNum)->getName().str(), mapDisplayName.str());
									TheGameSpyInfo->addText(text, GameSpyColor[GSCOLOR_DEFAULT], listboxGameSetupChat);
								}
								WOLDisplaySlotList();
							}
							else if (!strcmp(resp.command.c_str(), "REQ"))
							{
								AsciiString options = resp.commandOptions.c_str();
								options.trim();

								Bool change = false;
								Bool shouldUnaccept = false;
								AsciiString key;
								options.nextToken(&key, "=");
								Int val = atoi(options.str()+1);
								UnsignedInt uVal = atoi(options.str()+1);
								DEBUG_LOG(("GameOpt request: key=%s, val=%s from player %d\n", key.str(), options.str()+1, slotNum));

								GameSpyGameSlot *slot = game->getGameSpySlot(slotNum);
								if (!slot)
									break;

								if (key == "Color")
								{
									if (val >= -1 && val < TheMultiplayerSettings->getNumColors() && val != slot->getColor() && slot->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER)
									{
										Bool colorAvailable = TRUE;
										if(val != -1 )
										{
											for(Int i=0; i <MAX_SLOTS; i++)
											{
												GameSlot *checkSlot = game->getSlot(i);
												if(val == checkSlot->getColor() && slot != checkSlot)
												{
													colorAvailable = FALSE;
													break;
												}
											}
										}
										if(colorAvailable)
											slot->setColor(val);
										change = true;
									}
									else
									{
										DEBUG_LOG(("Rejecting invalid color %d\n", val));
									}
								}
								else if (key == "PlayerTemplate")
								{
									if (IsValidPlayerTemplatePick(val) && val != slot->getPlayerTemplate())
									{
                    // Validate for LimitArmies checkbox
                    if ( game->oldFactionsOnly() )
                    {
                      const PlayerTemplate *fac = ThePlayerTemplateStore->getNthPlayerTemplate(val);
                      if ( fac != NULL && !fac->isOldFaction())
                      {
                        val = PLAYERTEMPLATE_RANDOM;
                      }
                    }

										slot->setPlayerTemplate(val);
										if (val == PLAYERTEMPLATE_OBSERVER)
										{
											slot->setColor(-1);
											slot->setStartPos(-1);
											slot->setTeamNumber(-1);
										}
										change = true;
										shouldUnaccept = true;
									}
									else
									{
										DEBUG_LOG(("Rejecting invalid PlayerTemplate %d\n", val));
									}
								}
								else if (key == "StartPos")
								{
									// a Direct Strike seat is its start: a player moves to an open seat or swaps with a computer
									if (IsDirectStrikeMap(game->getMap()))
									{
										if (DirectStrikeTakeSeat(game, slotNum, val))
										{
											change = true;
											shouldUnaccept = true;
										}
										else
										{
											DEBUG_LOG(("Rejecting Direct Strike seat %d for slot %d\n", val, slotNum));
										}
									}
									else if (val >= -1 && val < MAX_SLOTS && val != slot->getStartPos() && slot->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER)
									{
										Bool startPosAvailable = TRUE;
										if(val != -1)
										{
											for(Int i=0; i <MAX_SLOTS; i++)
											{
												GameSlot *checkSlot = game->getSlot(i);
												if(val == checkSlot->getStartPos() && slot != checkSlot)
												{
													startPosAvailable = FALSE;
													break;
												}
											}
										}
										if(startPosAvailable)
											slot->setStartPos(val);
										change = true;
										shouldUnaccept = true;
									}
									else
									{
										DEBUG_LOG(("Rejecting invalid startPos %d\n", val));
									}
								}
								else if (key == "Team")
								{
									if (val >= -1 && val < MAX_SLOTS/2 && val != slot->getTeamNumber() && slot->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER)
									{
										slot->setTeamNumber(val);
										change = true;
										shouldUnaccept = true;
									}
									else
									{
										DEBUG_LOG(("Rejecting invalid team %d\n", val));
									}
								}
								else if (key == "Handicap")
								{
									if (ApplyHandicapRequest(game, slot, val))
									{
										change = true;
										shouldUnaccept = true;
									}
								}
								else if (key == "IP")
								{
									if (uVal != slot->getIP())
									{
										DEBUG_LOG(("setting IP of player %s from 0x%08x to be 0x%08x", WideCharAsUtf8( slot->getName().str() ).str(), slot->getIP(), uVal));
										slot->setIP(uVal);
										change = true;
										shouldUnaccept = true;
									}
									else
									{
										DEBUG_LOG(("Rejecting invalid IP %d\n", uVal));
									}
								}
								else if (key == "Skins")
								{
									change = ApplySkinRequest(game, slot, TankSkin_fromSlotField(options.str()+1));	// drawing only, nobody has to accept again
								}
								else if (key == "NAT")
								{
									if ((val >= FirewallHelperClass::FIREWALL_MIN) &&
											(val <= FirewallHelperClass::FIREWALL_MAX))
									{
										slot->setNATBehavior((FirewallHelperClass::FirewallBehaviorType)val);
										DEBUG_LOG(("Setting NAT behavior to %d for player %d\n", val, slotNum));
										change = true;
									}
									else
									{
										DEBUG_LOG(("Rejecting invalid NAT behavior %d from player %d\n", val, slotNum));
									}
								}
								else if (key == "Ping")
								{
									slot->setPingString(options.str()+1);
									TheGameSpyInfo->setGameOptions();
									DEBUG_LOG(("Setting ping string to %s for player %d\n", options.str()+1, slotNum));
								}

								if (change)
								{
									// Captain mode: one country a team, so the seat's pick goes to its teammates, and a
									// seat that changed team takes its new team's
									if (key == "Team")
										CaptainSyncAllTeams(game);
									else if (key == "Color" || key == "PlayerTemplate" || key == "StartPos" || key == "Handicap")
										CaptainSyncTeam(game, slotNum);
									if (shouldUnaccept)
										game->resetAccepted();

									TheGameSpyInfo->setGameOptions();

									WOLDisplaySlotList();
									DEBUG_LOG(("Slot value is color=%d, PlayerTemplate=%d, startPos=%d, team=%d, IP=0x%8.8X\n",
										slot->getColor(), slot->getPlayerTemplate(), slot->getStartPos(), slot->getTeamNumber(), slot->getIP()));
									DEBUG_LOG(("Slot list updated to %s\n", GameInfoToAsciiString(game).str()));
								}
							}
						}
					}
				}
				break;

			}
		}


	}
}// void WOLGameSetupMenuUpdate( WindowLayout * layout, void *userData)

//-------------------------------------------------------------------------------------------------
/** Lan Game Options menu input callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType WOLGameSetupMenuInput( GameWindow *window, UnsignedInt msg,
																			 WindowMsgData mData1, WindowMsgData mData2 )
{
	// the wheel over the seats, a click on their strips or track, the track's thumb dragged
	if ( ( msg == GWM_WHEEL_UP || msg == GWM_WHEEL_DOWN || msg == GWM_LEFT_DOWN || msg == GWM_LEFT_DRAG || msg == GWM_LEFT_UP )
		&& LobbyRoomInput( msg, mData1 ) )
		return MSG_HANDLED;
	// a touch room's open seat sheet closes on Escape (the phone's Back) before anything else hears it
	if ( msg == GWM_CHAR && mData1 == KEY_ESC && LobbySeatSheetEscape( BitTest( mData2, KEY_STATE_UP ) ) )
		return MSG_HANDLED;
	/*
	switch( msg )
	{

		//-------------------------------------------------------------------------------------------------
		case GWM_RIGHT_UP:
		{
			if (buttonPushed)
				break;

			GameWindow *control = (GameWindow *)mData1;
			NameKeyType controlID = (NameKeyType)control->winGetWindowId();
			DEBUG_LOG(("GWM_RIGHT_UP for control %d(%s)\n", controlID, TheNameKeyGenerator->keyToName(controlID).str()));
			break;
		}

		// --------------------------------------------------------------------------------------------
		case GWM_CHAR:
		{
			UnsignedByte key = mData1;
			UnsignedByte state = mData2;
			if (buttonPushed)
				break;

			switch( key )
			{
				// ----------------------------------------------------------------------------------------
				case KEY_ESC:
				{
					if ( presetPopover && !presetPopover->winIsHidden() )
					{
						if ( BitTest( state, KEY_STATE_UP ) )
							showWolPresets( FALSE );
						return MSG_HANDLED;
					}
					if ( LobbyRulesModalIsOpen() )
					{
						if ( BitTest( state, KEY_STATE_UP ) )
							LobbyRulesModalClose();
						return MSG_HANDLED;
					}
					//
					// send a simulated selected event to the parent window of the
					// back/exit button
					//
					if( BitTest( state, KEY_STATE_UP ) )
					{
						TheWindowManager->winSendSystemMsg( window, GBM_SELECTED, 
																							(WindowMsgData)buttonBack, buttonBackID );
					}  // end if
					// don't let key fall through anywhere else
					return MSG_HANDLED;
				}  // end escape
			}  // end switch( key )
		}  // end char
	}  // end switch( msg )
	*/
	return MSG_IGNORED;
}//WindowMsgHandledType WOLGameSetupMenuInput( GameWindow *window, UnsignedInt msg,


// Slash commands -------------------------------------------------------------------------
extern "C" {
int getQR2HostingStatus(void);
}
extern int isThreadHosting;

Bool handleGameSetupSlashCommands(UnicodeString uText)
{
	AsciiString message;
	message.translate(uText);

	if (message.getCharAt(0) != '/')
	{
		return FALSE; // not a slash command
	}

	AsciiString remainder = message.str() + 1;
	AsciiString token;
	remainder.nextToken(&token);
	token.toLower();

	if (token == "host")
	{
		UnicodeString s;
		s.format(u"Hosting qr2:%d thread:%d", getQR2HostingStatus(), isThreadHosting);
		TheGameSpyInfo->addText(s, GameSpyColor[GSCOLOR_DEFAULT], NULL);
		return TRUE; // was a slash command
	}
	else if (token == "me" && uText.getLength()>4)
	{
		TheGameSpyInfo->sendChat(UnicodeString(uText.str()+4), TRUE, NULL);
		return TRUE; // was a slash command
	}
#if defined(_DEBUG) || defined(_INTERNAL)
	else if (token == "slots")
	{
		g_debugSlots = !g_debugSlots;
		TheGameSpyInfo->addText(UnicodeString(u"Toggled SlotList debug"), GameSpyColor[GSCOLOR_DEFAULT], NULL);
		return TRUE; // was a slash command
	}
	else if (token == "discon")
	{
		PeerRequest req;
		req.peerRequestType = PeerRequest::PEERREQUEST_LOGOUT;
		TheGameSpyPeerMessageQueue->addRequest( req );
		return TRUE;
	}
#endif // defined(_DEBUG) || defined(_INTERNAL)

	return FALSE; // not a slash command
}

static Int getNextSelectablePlayer(Int start)
{
	GameSpyStagingRoom *game = TheGameSpyInfo->getCurrentStagingRoom();
	if (!game->amIHost())
		return -1;
	for (Int j=start; j<MAX_SLOTS; ++j)
	{
		GameSpyGameSlot *slot = game->getGameSpySlot(j);
		if (slot && slot->getStartPos() == -1 &&
			( (j==game->getLocalSlotNum() && game->getConstSlot(j)->getPlayerTemplate()!=PLAYERTEMPLATE_OBSERVER)
			|| slot->isAI()))
		{
			return j;
		}
	}
	return -1;
}

static Int getFirstSelectablePlayer(const GameInfo *game)
{
	const GameSlot *slot = game->getConstSlot(game->getLocalSlotNum());
	if (!game->amIHost() || slot && slot->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER)
		return game->getLocalSlotNum();

	for (Int i=0; i<MAX_SLOTS; ++i)
	{
		slot = game->getConstSlot(i);
		if (slot && slot->isAI())
			return i;
	}

	return game->getLocalSlotNum();
}

//-------------------------------------------------------------------------------------------------
/** WOL Game Options menu window system callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType WOLGameSetupMenuSystem( GameWindow *window, UnsignedInt msg, 
														 WindowMsgData mData1, WindowMsgData mData2 )
{
	UnicodeString txtInput;
	static NameKeyType buttonCommunicatorID = NAMEKEY_INVALID;
	switch( msg )
	{
		//-------------------------------------------------------------------------------------------------	
		case GWM_CREATE:
			{
				buttonCommunicatorID = NAMEKEY("GameSpyGameOptionsMenu.wnd:ButtonCommunicator");
				break;
			} // case GWM_DESTROY:
		//-------------------------------------------------------------------------------------------------
		case GWM_DESTROY:
			{
				break;
			} // case GWM_DESTROY:
		//-------------------------------------------------------------------------------------------------
		case GWM_INPUT_FOCUS:
			{	
				// if we're givin the opportunity to take the keyboard focus we must say we want it
				if( mData1 == TRUE )
					*(Bool *)mData2 = TRUE;

				return MSG_HANDLED;
			}//case GWM_INPUT_FOCUS:
		//-------------------------------------------------------------------------------------------------
		case GCM_SELECTED:
			{
				if (!initDone)
					break;
				// a row being filled for the seat it now shows selects its own entries; none of that is a pick
				if (buttonPushed || s_wolBinding)
					break;
				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();
        if ( controlID == comboBoxStartingCashID )
        {
          handleStartingCashSelection();
        }
        else if ( controlID == comboBoxPeaceTimeID )
        {
          handlePeaceTimeSelection();
        }
        else if ( controlID == comboBoxSuperweaponsID )
        {
          handleSuperweaponSelection();
        }
        else if ( controlID == comboBoxIncomeSharingID )
        {
          handleIncomeSharingSelection();
        }
        else if ( controlID == comboBoxTechRespawnID )
        {
          handleTechRespawnSelection();
        }
        else if ( controlID == comboBoxSupplyPileLimitID )
        {
          handleSupplyPileLimitSelection();
        }
        else if ( controlID == comboBoxUnitLimitID )
        {
          handleUnitLimitSelection();
        }
        else if ( controlID == comboBoxGameSpeedID )
        {
          handleGameSpeedSelection();
        }
        else if ( HandleAIPersonaSelection( TheGameSpyInfo->getCurrentStagingRoom(), comboBoxAIPersona, comboBoxAIPersonaID, (NameKeyType)controlID ) )
        {
          TheGameSpyInfo->getCurrentStagingRoom()->resetAccepted();
          TheGameSpyInfo->setGameOptions();
          WOLDisplaySlotList();
        }
        else if ( Int handicap = HandleHandicapSelection( TheGameSpyInfo->getCurrentStagingRoom(), comboBoxHandicap, comboBoxHandicapID, (NameKeyType)controlID ) )
        {
          handleHandicapSelection( handicap );
        }
        else
        {
				  GameSpyStagingRoom *myGame = TheGameSpyInfo->getCurrentStagingRoom();
				  for (Int i = 0; i < MAX_SLOTS; i++)
				  {
					  if (controlID == comboBoxColorID[i])
					  {
						  handleColorSelection(i);
					  }
					  else if (controlID == comboBoxPlayerTemplateID[i])
					  {
						  handlePlayerTemplateSelection(i);
					  }
					  else if (controlID == comboBoxTeamID[i])
					  {
						  handleTeamSelection(i);
					  }
					  else if( controlID == comboBoxPlayerID[i] && TheGameSpyInfo->amIHost() )
					  {
						  // We don't have anything that'll happen if we click on ourselves
						  if(i == myGame->getLocalSlotNum())
						   break;
						  // Get
						  Int pos = -1;
						  GadgetComboBoxGetSelectedPos(comboBoxPlayer[i], &pos);
						  Int pick = (pos >= 0) ? (Int)(intptr_t)GadgetComboBoxGetItemData(comboBoxPlayer[i], pos) : SLOT_OPEN;
						  if( pos >= 0 )
						  {
							  if( myGame->getSlot(i)->getState() == SLOT_PLAYER )
							  {
								  PeerRequest req;
								  req.peerRequestType = PeerRequest::PEERREQUEST_UTMPLAYER;
								  req.UTM.isStagingRoom = TRUE;
								  AsciiString aName;
								  aName.translate(myGame->getSlot(i)->getName());
								  req.nick = aName.str();
								  req.id = "KICK/";
								  req.options = "true";
								  TheGameSpyPeerMessageQueue->addRequest(req);

								  UnicodeString name = myGame->getSlot(i)->getName();
								  SlotApplyPick(myGame->getSlot(i), pick);
								  myGame->resetAccepted();
								  TheGameSpyInfo->setGameOptions();
								  WOLDisplaySlotList();
								  //TheLAN->OnPlayerLeave(name);
							  }
							  else if( SlotPickOf(myGame->getSlot(i)) != pick )
							  {
								  Bool wasAI = (myGame->getSlot(i)->isAI());
								  SlotApplyPick(myGame->getSlot(i), pick);
								  Bool isAI = (myGame->getSlot(i)->isAI());
								  myGame->resetAccepted();
								  if (wasAI ^ isAI)
									  PopulatePlayerTemplateComboBox(i, comboBoxPlayerTemplate, myGame, wasAI && myGame->getAllowObservers() && !s_directStrike);
								  TheGameSpyInfo->setGameOptions();
								  WOLDisplaySlotList();
							  }
						  }
						  break;
					  }
				  }
        }
        break;
			}// case GCM_SELECTED:
		//-------------------------------------------------------------------------------------------------
		case GBM_SELECTED:
			{
				if (buttonPushed)
					break;

				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();
				static NameKeyType buttonCommunicatorID = NAMEKEY("GameSpyGameOptionsMenu.wnd:ButtonCommunicator");

				if ( controlID == checkBoxProRulesID )
				{
					handleProRulesSelection();
					break;
				}

				if ( controlID == checkBoxDayNightID )
				{
					handleDayNightSelection();
					break;
				}

				if ( controlID == checkBoxSupplyRegrowID )
				{
					handleSupplyRegrowSelection();
					break;
				}

				if ( controlID == checkBoxExtremeAIID )
				{
					handleExtremeAISelection();
					break;
				}

				if ( controlID == checkBoxAISurrenderID )
				{
					handleAISurrenderSelection();
					break;
				}

				if ( controlID == checkBoxFearlessAIID )
				{
					handleFearlessAISelection();
					break;
				}
				if ( LobbyTabClicked( (NameKeyType)controlID ) )
					break;
				if ( LobbyRulesModalHandleButton( (NameKeyType)controlID ) )
					break;

				if ( presetPopover && ( controlID == buttonPresetsID || controlID == buttonPresetsCloseID ) )
				{
					showWolPresets( controlID == buttonPresetsID && presetPopover->winIsHidden() && wolPresetsAllowed() );
					break;
				}

				if ( controlID == buttonBackID )
				{
					savePlayerInfo();
					if( WOLMapSelectLayout )
					{
						WOLMapSelectLayout->destroyWindows();
						WOLMapSelectLayout->deleteInstance();
						WOLMapSelectLayout = NULL;
					}

					TheGameSpyInfo->getCurrentStagingRoom()->reset();
					//peerLeaveRoom(TheGameSpyChat->getPeer(), StagingRoom, NULL);
					TheGameSpyInfo->leaveStagingRoom();
					buttonPushed = true;
					nextScreen = "Menus/WOLCustomLobby.wnd";
					TheShell->pop();

				} //if ( controlID == buttonBack )
				else if ( controlID == buttonCommunicatorID )
				{
					GameSpyToggleOverlay( GSOVERLAY_BUDDY );

				}
				else if ( controlID == buttonEmoteID )
				{
					// read the user's input
					txtInput.set(GadgetTextEntryGetText( textEntryChat ));
					// Clear the text entry line
					GadgetTextEntrySetText(textEntryChat, UnicodeString::TheEmptyString);
					// Clean up the text (remove leading/trailing chars, etc)
					txtInput.trim();
					// Echo the user's input to the chat window
					if (!txtInput.isEmpty())
						TheGameSpyInfo->sendChat(txtInput, FALSE, NULL); // 'emote' button is now carriage-return
				} //if ( controlID == buttonEmote )
				else if ( controlID == buttonSelectMapID )
				{
					WOLMapSelectLayout = TheWindowManager->winCreateLayout( "Menus/WOLMapSelectMenu.wnd" );
					WOLMapSelectLayout->runInit();
					WOLMapSelectLayout->hide( FALSE );
					WOLMapSelectLayout->bringForward();
				}
				else if ( controlID == buttonStartID )
				{
					savePlayerInfo();
					if (TheGameSpyInfo->amIHost())
					{
						StartPressed();
					}
					else
					{
						//I'm the Client... send an accept message to the host.
						GameSlot *localSlot = TheGameSpyInfo->getCurrentStagingRoom()->getSlot(TheGameSpyInfo->getCurrentStagingRoom()->getLocalSlotNum());
						if (localSlot)
						{
							localSlot->setAccept();
						}
						UnicodeString hostName = TheGameSpyInfo->getCurrentStagingRoom()->getSlot(0)->getName();
						AsciiString asciiName;
						asciiName.translate(hostName);
						PeerRequest req;
						req.peerRequestType = PeerRequest::PEERREQUEST_UTMPLAYER;
						req.UTM.isStagingRoom = TRUE;
						req.id = "accept";
						req.nick = asciiName.str();
						req.options = "true";
						TheGameSpyPeerMessageQueue->addRequest(req);
						//peerSetReady( PEER, PEERTrue );
						WOLDisplaySlotList();
					}
				}
				else
				{
					for (Int i = 0; i < MAX_SLOTS; i++)
					{
						if (controlID == buttonMapStartPositionID[i])
						{
							GameSpyStagingRoom *game = TheGameSpyInfo->getCurrentStagingRoom();
							if (game && IsDirectStrikeMap(game->getMap()))
							{
								// a Direct Strike seat: this spot, an open seat's row or a team's head (GUIUtil.cpp's dsMoveTo)
								handleStartPositionSelection(game->getLocalSlotNum(), i);
								break;
							}
							Int playerIdxInPos = -1;
							for (Int j=0; j<MAX_SLOTS; ++j)
							{
								GameSpyGameSlot *slot = game->getGameSpySlot(j);
								if (slot && slot->getStartPos() == i)
								{
									playerIdxInPos = j;
									break;
								}
							}
							if (playerIdxInPos >= 0)
							{
								GameSpyGameSlot *slot = game->getGameSpySlot(playerIdxInPos);
								if (playerIdxInPos == game->getLocalSlotNum() || (game->amIHost() && slot && slot->isAI()))
								{
									// it's one of my type.  Try to change it.
									Int nextPlayer = getNextSelectablePlayer(playerIdxInPos+1);
									handleStartPositionSelection(playerIdxInPos, -1);
									if (nextPlayer >= 0)
									{
										handleStartPositionSelection(nextPlayer, i);
									}
								}
							}
							else
							{
								// nobody in the slot - put us in
								Int nextPlayer = getNextSelectablePlayer(0);
								if (nextPlayer < 0)
									nextPlayer = getFirstSelectablePlayer(game);
								handleStartPositionSelection(nextPlayer, i);
							}
						}
					}
				}


				break;
			}// case GBM_SELECTED:
		//-------------------------------------------------------------------------------------------------
		case GBM_SELECTED_RIGHT:
   		{
   			if (buttonPushed)
   				break;
   
   			GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();
				for (Int i = 0; i < MAX_SLOTS; i++)
				{
					if (controlID == buttonMapStartPositionID[i])
					{
						GameSpyStagingRoom *game = TheGameSpyInfo->getCurrentStagingRoom();
						Int playerIdxInPos = -1;
						for (Int j=0; j<MAX_SLOTS; ++j)
						{
							GameSpyGameSlot *slot = game->getGameSpySlot(j);
							if (slot && slot->getStartPos() == i)
							{
								playerIdxInPos = j;
								break;
							}
						}
						if (playerIdxInPos >= 0)
						{
							GameSpyGameSlot *slot = game->getGameSpySlot(playerIdxInPos);
							if (playerIdxInPos == game->getLocalSlotNum() || (game->amIHost() && slot && slot->isAI()))
							{
								// it's one of my type.  Remove it.
								handleStartPositionSelection(playerIdxInPos, -1);
							}
						}
					}
				}
				break;
			}

		//-------------------------------------------------------------------------------------------------
		case GLM_SELECTED:
		{
			// a heading or a preset too big for the humans seated is item -1
			if ( presetPopover && (GameWindow *)mData1 == presetList && (Int)mData2 >= 0 )
				wolApplyPreset( (Int)(intptr_t)GadgetListBoxGetItemData( presetList, (Int)mData2 ) );
			break;
		}
		//-------------------------------------------------------------------------------------------------
		case GEM_EDIT_DONE:
			{
				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();
				// Take the user's input and echo it into the chat window as well as
				// send it to the other clients on the lan
				if ( controlID == textEntryChatID )
				{
					
					// read the user's input
					txtInput.set(GadgetTextEntryGetText( textEntryChat ));
					// Clear the text entry line
					GadgetTextEntrySetText(textEntryChat, UnicodeString::TheEmptyString);
					// Clean up the text (remove leading/trailing chars, etc)
					txtInput.trim();
					// Echo the user's input to the chat window
					if (!txtInput.isEmpty())
					{
						if (!handleGameSetupSlashCommands(txtInput))
						{
							TheGameSpyInfo->sendChat(txtInput, false, NULL);
						}
					}

				}// if ( controlID == textEntryChatID )
				break;
			}
		//-------------------------------------------------------------------------------------------------
		default:
			return MSG_IGNORED;
	}//Switch
	return MSG_HANDLED;
}//WindowMsgHandledType WOLGameSetupMenuSystem( GameWindow *window, UnsignedInt msg, 



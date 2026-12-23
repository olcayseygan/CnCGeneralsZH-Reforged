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
// FILE: LanGameOptionsMenu.cpp
// Author: Chris Huybregts, October 2001
// Description: Lan Game Options Menu
///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine


#include "Common/ControlServer.h"
#include "Common/PlayerTemplate.h"
#include "Common/RandomMapGenerator.h"
#include "Common/GameEngine.h"
#include "Common/UserPreferences.h"
#include "Common/QuotedPrintable.h"
#include "GameClient/AnimateWindowManager.h"
#include "GameClient/WindowLayout.h"
#include "GameClient/Gadget.h"
#include "GameClient/Shell.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/GadgetCheckBox.h"
#include "GameClient/GadgetComboBox.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetCheckBox.h"
#include "GameClient/MapUtil.h"
#include "GameClient/Mouse.h"
#include "GameClient/GameWindowTransitions.h"
#include "GameClient/ChallengeGenerals.h"
#include "GameNetwork/GameSpy/LobbyUtils.h"
#include "GameNetwork/GameSpy/ThreadUtils.h"

#include "GameNetwork/FirewallHelper.h"
#include "GameNetwork/LANAPI.h"
#include "GameNetwork/IPEnumeration.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "Common/MultiplayerSettings.h"
#include "GameClient/GameText.h"
#include "GameLogic/AodDirector.h"
#include "GameLogic/DeathmatchDirector.h"
#include "GameLogic/GameLogic.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameNetwork/GUIUtil.h"
#include "GameNetwork/NetworkInterface.h"

#include <string>

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif

extern char *LANnextScreen;
extern Bool LANisShuttingDown;
extern Bool LANbuttonPushed;
extern void MapSelectorTooltip(GameWindow *window, WinInstanceData *instData,	UnsignedInt mouse);

static void gameAcceptTooltip(GameWindow *window, WinInstanceData *instData, UnsignedInt mouse)
{
	Int left, top, width, height;
	window->winGetScreenPosition(&left, &top);
	window->winGetSize(&width, &height);
	const Int x = LOLONGTOSHORT(mouse), y = HILONGTOSHORT(mouse);
	if (x > left && x < left + width && y > top && y < top + height)
		TheMouse->setCursorTooltip(TheGameText->fetch("TOOLTIP:GameAcceptance"), -1, NULL);
}

Color white = GameMakeColor( 255, 255, 255, 255 );
static bool s_isIniting = FALSE;

// Create Game's answer (LanLobbyMenu.cpp, TheHostGameMode), spent by the room it opens.  A joiner's room
// is a Direct Strike one when the host's map is a lane map (IsDirectStrikeMap), an Apocalypse one when
// it is a generated Apocalypse map (IsApocalypseMap); s_directStrike and s_apocalypse are what this room is.
static Bool s_directStrike = FALSE;
static Bool s_apocalypse = FALSE;
static Bool s_aod = FALSE;		///< an Art of Defense room (IsAodMap): six seats, humans only, no map choice
static Bool s_koth = FALSE;		///< a King of the Hill room (IsKothMap): any seats, no map choice
// window ids ------------------------------------------------------------------------------
static NameKeyType parentLanGameOptionsID = NAMEKEY_INVALID;

static NameKeyType comboBoxPlayerID[MAX_SLOTS] = { NAMEKEY_INVALID,NAMEKEY_INVALID,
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

static NameKeyType textEntryChatID = NAMEKEY_INVALID;
static NameKeyType textEntryMapDisplayID = NAMEKEY_INVALID;
static NameKeyType buttonBackID = NAMEKEY_INVALID;
static NameKeyType buttonStartID = NAMEKEY_INVALID;
static NameKeyType buttonEmoteID = NAMEKEY_INVALID;
static NameKeyType buttonSelectMapID = NAMEKEY_INVALID;
static NameKeyType comboBoxSuperweaponsID = NAMEKEY_INVALID;
static NameKeyType comboBoxStartingCashID = NAMEKEY_INVALID;
static NameKeyType comboBoxPeaceTimeID = NAMEKEY_INVALID;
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
static NameKeyType windowMapID = NAMEKEY_INVALID;
// Window Pointers ------------------------------------------------------------------------
static GameWindow *parentLanGameOptions = NULL;
static GameWindow *buttonBack = NULL;
static GameWindow *buttonStart = NULL;
static GameWindow *buttonSelectMap = NULL;
static GameWindow *buttonEmote = NULL;
static GameWindow *textEntryChat = NULL;
static GameWindow *textEntryMapDisplay = NULL;
static GameWindow *comboBoxSuperweapons = NULL;
static GameWindow *comboBoxStartingCash = NULL;
static GameWindow *comboBoxPeaceTime = NULL;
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
static GameWindow *windowMap = NULL;

static GameWindow *comboBoxPlayer[MAX_SLOTS] = {NULL,NULL,NULL,NULL,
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

//external declarations of the Gadgets the callbacks can use
GameWindow *listboxChatWindowLanGame = NULL;
NameKeyType listboxChatWindowLanGameID = NAMEKEY_INVALID;
WindowLayout *mapSelectLayout = NULL;

// The seat rows ------------------------------------------------------------------------------
/* The layout has sixteen rows and the room seats MAX_SLOTS (lobbyroom_layout.py).  The room look orders the
	seats and says which its window shows; s_lanRows points the seat arrays above at the rows that show them
	(LobbySeatRows), so every handler below still goes by seat.  A row that changes seat is filled for its new
	one: its player list, colours, armies and teams, the boxes the player may not touch greyed. */
static LobbySeatRows s_lanRows;
static Bool s_lanBinding = FALSE;	///< the rows are being filled for their seats: their selections are not picks

/// one seat's boxes on the row that shows it, filled as the room's init fills them
static void lanFillSeat( LANGameInfo *game, Int seat )
{
	if ( comboBoxPlayer[ seat ] == NULL )
		return;
	const GameSlot *slot = game->getConstSlot( seat );
	const Int local = game->getLocalSlotNum();
	GadgetComboBoxReset( comboBoxPlayer[ seat ] );
	if ( seat == local )
		GadgetComboBoxAddEntry( comboBoxPlayer[ seat ], TheLAN->GetMyName(), white );
	else
		PopulatePlayerSlotComboBox( comboBoxPlayer[ seat ], white, FALSE, !s_apocalypse && !s_aod );	// Apocalypse, Art of Defense: no computer seats
	comboBoxPlayer[ seat ]->winEnable( game->amIHost() );
	PopulateColorComboBox( seat, comboBoxColor, game, slot->getPlayerTemplate() == PLAYERTEMPLATE_OBSERVER );
	PopulatePlayerTemplateComboBox( seat, comboBoxPlayerTemplate, game, !slot->isAI() && !s_directStrike );
	PopulateTeamComboBox( seat, comboBoxTeam, game );
	// the slot list gives the player's own boxes and the host's computers back (EnableAcceptControls)
	if ( seat != local )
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
static void lanFillShownSeats( LANGameInfo *game )
{
	s_lanBinding = TRUE;
	for ( Int row = 0; row < s_lanRows.rowCount(); ++row )
		if ( s_lanRows.seatOf( row ) >= 0 )
			lanFillSeat( game, s_lanRows.seatOf( row ) );
	UpdateSlotList( game, comboBoxPlayer, comboBoxColor, comboBoxPlayerTemplate, comboBoxTeam, buttonAccept, buttonStart,
		buttonMapStartPosition );
	UpdateAIPersonaComboBoxes( game, comboBoxAIPersona );
	UpdateHandicapComboBoxes( game, comboBoxHandicap, comboBoxTeam );
	s_lanBinding = FALSE;
}

/// the room look's binder (SetLobbyRowBinder)
static void bindLanSeats( const Int seats[], Int count )
{
	LANGameInfo *game = TheLAN ? TheLAN->GetMyGame() : NULL;
	if ( game != NULL && s_lanRows.bind( seats, count ) )
		lanFillShownSeats( game );
}

// The presets --------------------------------------------------------------------------------
/* The skirmish room's big games (LobbyApplyPreset), the host's alone and in a classic room alone: the humans
	keep their seats on the first places, computers take the rest and the seats past the preset close, and the
	host's options carry it to everyone.  The skirmish room's four custom slots stay its own: one loads a whole
	room, humans' seats included. */
static GameWindow *presetVeil = NULL;
static GameWindow *presetPopover = NULL;
static GameWindow *presetList = NULL;
static GameWindow *buttonPresets = NULL;
static NameKeyType buttonPresetsID = NAMEKEY_INVALID;
static NameKeyType buttonPresetsCloseID = NAMEKEY_INVALID;

/// the room takes a preset: the host's, in a room no mode fixes the seats of (computers or humans only)
static Bool lanPresetsAllowed( void )
{
	LANGameInfo *game = TheLAN ? TheLAN->GetMyGame() : NULL;
	return game != NULL && game->amIHost() && presetPopover != NULL && !s_directStrike && !s_apocalypse && !s_aod && !s_koth
		&& game->getCoopKind() <= 0 && game->getDeathmatchTarget() <= 0 && !game->getCaptain() && !game->getSmallMap();
}

static void showLanPresets( Bool show )
{
	if ( presetPopover == NULL )
		return;
	if ( show )
	{
		LANGameInfo *game = TheLAN->GetMyGame();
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
static void showLanPresetsKey( void )
{
	if ( buttonPresets && buttonPresets->winIsHidden() == lanPresetsAllowed() )
		buttonPresets->winHide( !lanPresetsAllowed() );
}

// the open presets are modal: a click never reaches the room under them, keys still go up so Escape closes them
static WindowMsgHandledType lanPresetPopoverInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	return msg == GWM_CHAR ? MSG_IGNORED : MSG_HANDLED;
}

static WindowMsgHandledType lanPresetVeilInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	if ( msg == GWM_CHAR )
		return MSG_IGNORED;
	if ( msg == GWM_LEFT_UP )
		showLanPresets( FALSE );
	return MSG_HANDLED;
}

/** The preset on the room, its map fitted to the seats as the skirmish room's is (a map with a start for each
	stays, one with too few takes a generated map), and out to everyone with the host's options.  FALSE when the
	room cannot take it. */
static Bool lanApplyPreset( Int preset )
{
	LANGameInfo *game = TheLAN ? TheLAN->GetMyGame() : NULL;
	if ( !lanPresetsAllowed() || preset < 0 || preset >= LobbyPresetCount() || !LobbyApplyPreset( game, LobbyPresetAt( preset ) ) )
		return FALSE;
	showLanPresets( FALSE );
	if ( !GenerateMapForCrowdedRoom( game, TRUE ) )
		FitRandomMapToRoom( game );
	// a seat that became a computer offers no Observer, one that stopped being one does again
	lanFillShownSeats( game );
	DEBUG_LOG(( "LAN PRESET %s: %d seats, map %s\n", LobbyPresetAt( preset ).label, LobbyPresetSeats( LobbyPresetAt( preset ) ),
		game->getMap().str() ));
	PostToLanGameOptions( SEND_GAME_OPTS );
	return TRUE;
}

static Int getNextSelectablePlayer(Int start)
{
	LANGameInfo *game = TheLAN->GetMyGame();
	if (!game->amIHost())
		return -1;
	for (Int j=start; j<MAX_SLOTS; ++j)
	{
		LANGameSlot *slot = game->getLANSlot(j);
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

void updateMapStartSpots( GameInfo *myGame, GameWindow *buttonMapStartPositions[], Bool onLoadScreen = FALSE );
void positionStartSpots( GameInfo *myGame, GameWindow *buttonMapStartPositions[], GameWindow *mapWindow);
void LanPositionStartSpots( void )
{
	
	positionStartSpots( TheLAN->GetMyGame(), buttonMapStartPosition, windowMap);
}
static void playerTooltip(GameWindow *window,
													WinInstanceData *instData,
													UnsignedInt mouse)
{
	Int idx = -1;
	// i is used after the loop; VC6 for-scope let it escape.
	Int i;
	for (i =0; i<MAX_SLOTS; ++i)
	{
		if (window && window == GadgetComboBoxGetEditBox(comboBoxPlayer[i]))
		{
			idx = i;
			break;
		}
	}
	if (idx == -1)
		return;

	// The host leaving drops the game at once, and the menu stays on screen while the shell pops it
	// back to the lobby: a pointer resting on a slot then has no game to name a player from.
	LANGameInfo *myGame = TheLAN->GetMyGame();
	if (!myGame)
	{
		TheMouse->setCursorTooltip( UnicodeString::TheEmptyString );
		return;
	}

	LANPlayer *player = myGame->getLANSlot(idx)->getUser();
	if (!player)
	{
		DEBUG_ASSERTCRASH(myGame->getIP(idx) == 0, ("No player info in listbox!"));
		TheMouse->setCursorTooltip( UnicodeString::TheEmptyString );
		return;
	}
	UnicodeString tooltip;
	tooltip.format(TheGameText->fetch("TOOLTIP:LANPlayer"), player->getName().str(), player->getLogin().str(), player->getHost().str());
	TheMouse->setCursorTooltip( tooltip );
}

void StartPressed(void)
{
	LANGameInfo *myGame = TheLAN->GetMyGame();

	Bool isReady = true;
	Bool allHaveMap = true;
	Int playerCount = 0;
	if (!myGame)
	{
		return;
	}
	// a seat changed since the last frame: the new map goes out and everyone accepts it again
	if (TheLAN->AmIHost() && ((s_apocalypse && FitApocalypseRoom(myGame)) || (s_aod && FitAodRoom(myGame)) || (s_koth && FitKothRoom(myGame)) || FitSmallMapRoom(myGame) || FitRandomMapToRoom(myGame)))
	{
		PostToLanGameOptions(SEND_GAME_OPTS);
		return;
	}
	myGame->getLANSlot(0)->setAccept(); // cause we are, of course!

	int i;

	int numUsers = 0;
	int numHumans = 0;
	for (i=0; i<MAX_SLOTS; ++i)
	{
		GameSlot *slot = myGame->getSlot(i);
		if (slot && slot->isOccupied() && slot->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER)
		{
			if (slot && slot->isHuman())
				numHumans++;
			// a Captain team takes one start on the map, its first seat's
			if (!myGame->getCaptain() || !myGame->isCaptainMate(i))
				numUsers++;
		}
	}

	// Captain mode: humans only, every one on a team of two or more, two teams at least
	const char *captainRefusal = myGame->getCaptain() ? myGame->captainStartRefusal() : NULL;
	if (captainRefusal != NULL)
	{
		if (TheLAN->AmIHost())
			TheLAN->OnChat(UnicodeString(u"SYSTEM"), TheLAN->GetLocalIP(), TheGameText->fetch(captainRefusal), LANAPI::LANCHAT_SYSTEM);
		return;
	}
	// Small Map: humans only, the stock computer cannot play it
	const char *smallMapRefusal = myGame->getSmallMap() ? myGame->smallMapStartRefusal() : NULL;
	if (smallMapRefusal != NULL)
	{
		if (TheLAN->AmIHost())
			TheLAN->OnChat(UnicodeString(u"SYSTEM"), TheLAN->GetLocalIP(), TheGameText->fetch(smallMapRefusal), LANAPI::LANCHAT_SYSTEM);
		return;
	}

	// Check for too many players
	// a co-op mission seats its two commanders on its one country, however many starts its map has
	const MapMetaData *md = TheMapCache->findMap( myGame->getMap() );
	if (myGame->getCoopKind() <= 0 && (!md || md->m_numPlayers < numUsers))
	{
		if (TheLAN->AmIHost())
		{
			UnicodeString text;
			text.format(TheGameText->fetch("LAN:TooManyPlayers"), (md)?md->m_numPlayers:0);
			TheLAN->OnChat(UnicodeString(u"SYSTEM"), TheLAN->GetLocalIP(), text, LANAPI::LANCHAT_SYSTEM);
		}
		return;
	}

	// Check for observer + AI players
	if (TheGlobalData->m_netMinPlayers && !numHumans)
	{
		if (TheLAN->AmIHost())
		{
			UnicodeString text = TheGameText->fetch("GUI:NeedHumanPlayers");
			TheLAN->OnChat(UnicodeString(u"SYSTEM"), TheLAN->GetLocalIP(), text, LANAPI::LANCHAT_SYSTEM);
		}
		return;
	}

	// Check for too few players
	if (numUsers < TheGlobalData->m_netMinPlayers)
	{
		if (TheLAN->AmIHost())
		{
			UnicodeString text;
			text.format(TheGameText->fetch("LAN:NeedMorePlayers"),numUsers);
			TheLAN->OnChat(UnicodeString(u"SYSTEM"), TheLAN->GetLocalIP(), text, LANAPI::LANCHAT_SYSTEM);
		}
		return;
	}

	// Check for too few teams
	int numRandom = 0;
	std::set<Int> teams; 
	for (i=0; i<MAX_SLOTS; ++i)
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
		if (TheLAN->AmIHost())
		{
			UnicodeString text;
			text.format(TheGameText->fetch("LAN:NeedMoreTeams"));
			TheLAN->OnChat(UnicodeString(u"SYSTEM"), TheLAN->GetLocalIP(), text, LANAPI::LANCHAT_SYSTEM);
		}
		return;
	}

	if (numRandom + teams.size() < 2)
	{
		UnicodeString text;
		text.format(TheGameText->fetch("GUI:SandboxMode"));
			TheLAN->OnChat(UnicodeString(u"SYSTEM"), TheLAN->GetLocalIP(), text, LANAPI::LANCHAT_SYSTEM);
	}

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
	for( i = 0; i < MAX_SLOTS; i++ )
	{
		LANGameSlot *slot = myGame->getLANSlot(i);
		if( slot->isHuman() && !slot->isAccepted())
		{
			isReady = false;
			if (!willTransfer && !isGenerated)
			{
				if (!slot->hasMap())
				{
					UnicodeString msg;
					msg.format(TheGameText->fetch("GUI:PlayerNoMap"), slot->getName().str(), mapDisplayName.str());
					GadgetListBoxAddEntryText(listboxChatWindowLanGame, msg , chatSystemColor, -1, 0);
					allHaveMap = false;
				}
			}
		}
		// A generated map is never sent: every seat builds it from its name, and a copy that came out
		// different plays itself and splits the match at the first CRC check. A seat that accepted
		// counts too, since accepting does not wait for the map.
		if( isGenerated && slot->isHuman() && !slot->hasMap() )
		{
			UnicodeString msg;
			msg.format(TheGameText->fetch("GUI:PlayerMapDiffers"), slot->getName().str(), mapDisplayName.str());
			GadgetListBoxAddEntryText(listboxChatWindowLanGame, msg , chatSystemColor, -1, 0);
			isReady = false;
			allHaveMap = false;
		}
		if( slot->isHuman() && slot->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER )
			playerCount++;
	}

	if(isReady)
	{
		for( i = 0; i < MAX_SLOTS; i++ )
		{
			LANGameSlot *slot = myGame->getLANSlot(i);
			if (slot && slot->isOpen())
			{
				slot->setState( SLOT_CLOSED );
				GadgetComboBoxSetSelectedPos(comboBoxPlayer[i], SLOT_CLOSED);
			}
		}
		Int seconds = TheMultiplayerSettings->getStartCountdownTimerSeconds();
		if (seconds <= 0)
			seconds = 5;
		TheLAN->RequestGameStartTimer(seconds);
		LANEnableStartButton(false);
	}
	else
	{
		// Does everyone have the map?
		if (allHaveMap)
		{
			GadgetListBoxAddEntryText(listboxChatWindowLanGame, TheGameText->fetch("GUI:NotifiedStartIntent") , chatSystemColor, -1, 0);
			TheLAN->RequestAccept();
		}
	}

}//void StartPressed(void)

void LANEnableStartButton(Bool enabled)
{
	buttonStart->winEnable(enabled);
	buttonSelectMap->winEnable(enabled && !s_apocalypse);	// an Apocalypse room's map is the mode's
}

// The countdown's last second: shutting the menu down clears every gadget pointer below, and a
// click that lands after that dereferences one of them.
void LANDisableButtons()
{
	buttonStart->winEnable(false);
	buttonBack->winEnable(false);
	buttonSelectMap->winEnable(false);
	comboBoxStartingCash->winEnable(false);

	GameWindow *optionalGadgets[] = { comboBoxSuperweapons, comboBoxPeaceTime, comboBoxUnitLimit,
		checkBoxProRules, checkBoxDayNight, checkBoxSupplyRegrow, checkBoxExtremeAI, checkBoxAISurrender, checkBoxFearlessAI, comboBoxIncomeSharing, comboBoxTechRespawn,
		comboBoxSupplyPileLimit, comboBoxGameSpeed };
	for (Int i = 0; i < (Int)ARRAY_SIZE(optionalGadgets); ++i)
	{
		if (optionalGadgets[i])
			optionalGadgets[i]->winEnable(false);
	}

	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		// the map's start spots are its own, eight of them; a seat's row is wherever the room shows it
		if (buttonMapStartPosition[i])
			buttonMapStartPosition[i]->winEnable(false);
		if (!comboBoxPlayer[i])
			continue;
		comboBoxPlayer[i]->winEnable(false);
		comboBoxColor[i]->winEnable(false);
		comboBoxPlayerTemplate[i]->winEnable(false);
		comboBoxTeam[i]->winEnable(false);
		if (comboBoxHandicap[i])
			comboBoxHandicap[i]->winEnable(false);
		buttonAccept[i]->winEnable(false);
	}
}

static void handleColorSelection(int index)
{
	GameWindow *combo = comboBoxColor[index];
	Int color, selIndex;
	GadgetComboBoxGetSelectedPos(combo, &selIndex);
	color = (Int)(intptr_t)GadgetComboBoxGetItemData(combo, selIndex);

	LANGameInfo *myGame = TheLAN->GetMyGame();

	if (myGame)
	{
		LANGameSlot * slot = myGame->getLANSlot(index);
		if (color == slot->getColor())
			return;

		if (color >= -1 && color < TheMultiplayerSettings->getNumColors())
		{
			Bool colorAvailable = TRUE;
			if(color != -1 )
			{
				for(Int i=0; i <MAX_SLOTS; i++)
				{
					LANGameSlot *checkSlot = myGame->getLANSlot(i);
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

		if (myGame->amIHost())
		{
			CaptainSyncTeam(myGame, index);
			if (!s_isIniting)
			{
				// send around a new slotlist
				TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
				lanUpdateSlotList();
			}
		}
		else
		{
			// request the color from the host
			if (!slot->isLocalPlayer() || !AreSlotListUpdatesEnabled())
				return;

			AsciiString options;
			options.format("Color=%d", color);
			TheLAN->RequestGameOptions(options, true);
		}
	}
}

static void handlePlayerTemplateSelection(int index)
{
	GameWindow *combo = comboBoxPlayerTemplate[index];
	Int playerTemplate, selIndex;
	GadgetComboBoxGetSelectedPos(combo, &selIndex);
	playerTemplate = (Int)(intptr_t)GadgetComboBoxGetItemData(combo, selIndex);
	LANGameInfo *myGame = TheLAN->GetMyGame();

	if (myGame)
	{
		LANGameSlot * slot = myGame->getLANSlot(index);
		if (playerTemplate == slot->getPlayerTemplate())
			return;

		Int oldTemplate = slot->getPlayerTemplate();
		slot->setPlayerTemplate(playerTemplate);
		// the host's own pick, or his AI's, gets the budget check a request gets in LANAPI::OnGameOptions
		if (myGame->amIHost() && GameInfoToAsciiString(myGame).isEmpty())
		{
			playerTemplate = PLAYERTEMPLATE_RANDOM;
			slot->setPlayerTemplate(playerTemplate);
		}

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

		myGame->resetAccepted();

		if (myGame->amIHost())
		{
			CaptainSyncTeam(myGame, index);
			if (!s_isIniting)
			{
				// send around a new slotlist
				TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
				lanUpdateSlotList();
			}
		}
		else
		{
			// request the playerTemplate from the host
			if (AreSlotListUpdatesEnabled())
			{
				AsciiString options;
				options.format("PlayerTemplate=%d", playerTemplate);
				TheLAN->RequestGameOptions(options, true);
			}
		}
	}
}

static void handleStartPositionSelection(Int player, int startPos)
{
	LANGameInfo *myGame = TheLAN->GetMyGame();
	
	if (myGame)
	{
		LANGameSlot * slot = myGame->getLANSlot(player);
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
		if (directStrike && !myGame->amIHost())
		{
			if (AreSlotListUpdatesEnabled())
			{
				AsciiString options;
				options.format("StartPos=%d", startPos);
				TheLAN->RequestGameOptions(options, true);
			}
			return;
		}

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
		slot->setStartPos(startPos);

		if (myGame->amIHost())
		{
			CaptainSyncTeam(myGame, player);
			if (!s_isIniting)
			{
				// send around a new slotlist
				myGame->resetAccepted();
				TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
				lanUpdateSlotList();
			}
		}
		else
		{
			// request the color from the host
			if (AreSlotListUpdatesEnabled())
			{
				AsciiString options;
				options.format("StartPos=%d", slot->getStartPos());
				TheLAN->RequestGameOptions(options, true);
			}
		}
	}
}



static void handleTeamSelection(int index)
{
	GameWindow *combo = comboBoxTeam[index];
	Int team, selIndex;
	GadgetComboBoxGetSelectedPos(combo, &selIndex);
	team = (Int)(intptr_t)GadgetComboBoxGetItemData(combo, selIndex);
	LANGameInfo *myGame = TheLAN->GetMyGame();

	if (myGame)
	{
		LANGameSlot * slot = myGame->getLANSlot(index);
		if (team == slot->getTeamNumber())
			return;

		slot->setTeamNumber(team);
		myGame->resetAccepted();

		if (myGame->amIHost())
		{
			CaptainSyncAllTeams(myGame);
			if (!s_isIniting)
			{
				// send around a new slotlist
				myGame->resetAccepted();
				TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
				lanUpdateSlotList();
			}
		}
		else
		{
			// request the team from the host
			if (AreSlotListUpdatesEnabled())
			{
				AsciiString options;
				options.format("Team=%d", team);
				TheLAN->RequestGameOptions(options, true);
			}
		}
	}
}

// HandleHandicapSelection has set the host's slot; the same round as a team pick from here
static void handleHandicapSelection(Int handicap)
{
	LANGameInfo *myGame = TheLAN->GetMyGame();
	myGame->resetAccepted();

	if (myGame->amIHost())
	{
		if (!s_isIniting)
		{
			TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
			lanUpdateSlotList();
		}
	}
	else if (AreSlotListUpdatesEnabled())
	{
		AsciiString options;
		options.format("Handicap=%d", handicap);
		TheLAN->RequestGameOptions(options, true);
	}
}

static void handleStartingCashSelection()
{
  LANGameInfo *myGame = TheLAN->GetMyGame();
  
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
      if (!s_isIniting)
      {
        // send around the new data
        TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
        lanUpdateSlotList(); // Update the accepted button UI
      }
    }
  }
}

static void handlePeaceTimeSelection()
{
  LANGameInfo *myGame = TheLAN->GetMyGame();

  if (myGame && comboBoxPeaceTime)
  {
    myGame->setPeaceTime( PeaceTimeFromComboBox( comboBoxPeaceTime ) );
    myGame->resetAccepted();

    if (myGame->amIHost() && !s_isIniting)
    {
      TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
      lanUpdateSlotList(); // Update the accepted button UI
    }
  }
}

static void handleIncomeSharingSelection()
{
  LANGameInfo *myGame = TheLAN->GetMyGame();

  // setting the box from the host's options selects it too; only a real change is worth a new options string
  if (myGame == NULL || comboBoxIncomeSharing == NULL || myGame->getIncomeSharing() == IncomeSharingFromComboBox( comboBoxIncomeSharing ))
    return;

  myGame->setIncomeSharing( IncomeSharingFromComboBox( comboBoxIncomeSharing ) );
  myGame->resetAccepted();

  if (myGame->amIHost() && !s_isIniting)
  {
    TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
    lanUpdateSlotList(); // Update the accepted button UI
  }
}

static void handleTechRespawnSelection()
{
  LANGameInfo *myGame = TheLAN->GetMyGame();

  // the same guard as income sharing above
  if (myGame == NULL || comboBoxTechRespawn == NULL || myGame->getTechRespawn() == TechRespawnFromComboBox( comboBoxTechRespawn ))
    return;

  myGame->setTechRespawn( TechRespawnFromComboBox( comboBoxTechRespawn ) );
  myGame->resetAccepted();

  if (myGame->amIHost() && !s_isIniting)
  {
    TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
    lanUpdateSlotList(); // Update the accepted button UI
  }
}

static void handleSupplyPileLimitSelection()
{
  LANGameInfo *myGame = TheLAN->GetMyGame();

  // the same guard as income sharing above
  if (myGame == NULL || comboBoxSupplyPileLimit == NULL || myGame->getSupplyPileLimit() == SupplyPileLimitFromComboBox( comboBoxSupplyPileLimit ))
    return;

  myGame->setSupplyPileLimit( SupplyPileLimitFromComboBox( comboBoxSupplyPileLimit ) );
  myGame->resetAccepted();

  if (myGame->amIHost() && !s_isIniting)
  {
    TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
    lanUpdateSlotList(); // Update the accepted button UI
  }
}

static void handleGameSpeedSelection()
{
  LANGameInfo *myGame = TheLAN->GetMyGame();

  // the same guard as income sharing above
  if (myGame == NULL || comboBoxGameSpeed == NULL || myGame->getGameSpeedPercent() == GameSpeedFromComboBox( comboBoxGameSpeed, myGame ))
    return;

  myGame->setGameSpeedPercent( GameSpeedFromComboBox( comboBoxGameSpeed, myGame ) );
  myGame->resetAccepted();

  if (myGame->amIHost() && !s_isIniting)
  {
    TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
    lanUpdateSlotList(); // Update the accepted button UI
  }
}

static void handleProRulesSelection()
{
  LANGameInfo *myGame = TheLAN->GetMyGame();

  // the same guard as the unit limit box below
  if (myGame == NULL || checkBoxProRules == NULL || myGame->getProRules() == GadgetCheckBoxIsChecked( checkBoxProRules ))
    return;

  myGame->setProRules( GadgetCheckBoxIsChecked( checkBoxProRules ) );
  myGame->resetAccepted();

  if (myGame->amIHost() && !s_isIniting)
  {
    TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
    lanUpdateSlotList(); // Update the accepted button UI
  }
}

static void handleDayNightSelection()
{
  LANGameInfo *myGame = TheLAN->GetMyGame();

  if (myGame == NULL || checkBoxDayNight == NULL || myGame->getDayNight() == GadgetCheckBoxIsChecked( checkBoxDayNight ))
    return;

  myGame->setDayNight( GadgetCheckBoxIsChecked( checkBoxDayNight ) );
  myGame->resetAccepted();

  if (myGame->amIHost() && !s_isIniting)
  {
    TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
    lanUpdateSlotList(); // Update the accepted button UI
  }
}

static void handleSupplyRegrowSelection()
{
  LANGameInfo *myGame = TheLAN->GetMyGame();

  if (myGame == NULL || checkBoxSupplyRegrow == NULL || myGame->getSupplyRegrow() == GadgetCheckBoxIsChecked( checkBoxSupplyRegrow ))
    return;

  myGame->setSupplyRegrow( GadgetCheckBoxIsChecked( checkBoxSupplyRegrow ) );
  myGame->resetAccepted();

  if (myGame->amIHost() && !s_isIniting)
  {
    TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
    lanUpdateSlotList(); // Update the accepted button UI
  }
}

static void handleExtremeAISelection()
{
  LANGameInfo *myGame = TheLAN->GetMyGame();

  if (myGame == NULL || checkBoxExtremeAI == NULL || myGame->getExtremeAI() == GadgetCheckBoxIsChecked( checkBoxExtremeAI ))
    return;

  myGame->setExtremeAI( GadgetCheckBoxIsChecked( checkBoxExtremeAI ) );
  myGame->resetAccepted();

  if (myGame->amIHost() && !s_isIniting)
  {
    TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
    lanUpdateSlotList(); // Update the accepted button UI
  }
}

static void handleAISurrenderSelection()
{
  LANGameInfo *myGame = TheLAN->GetMyGame();

  if (myGame == NULL || checkBoxAISurrender == NULL || myGame->getAISurrender() == GadgetCheckBoxIsChecked( checkBoxAISurrender ))
    return;

  myGame->setAISurrender( GadgetCheckBoxIsChecked( checkBoxAISurrender ) );
  myGame->resetAccepted();

  if (myGame->amIHost() && !s_isIniting)
  {
    TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
    lanUpdateSlotList(); // Update the accepted button UI
  }
}

static void handleFearlessAISelection()
{
  LANGameInfo *myGame = TheLAN->GetMyGame();

  if (myGame == NULL || checkBoxFearlessAI == NULL || myGame->getFearlessAI() == GadgetCheckBoxIsChecked( checkBoxFearlessAI ))
    return;

  myGame->setFearlessAI( GadgetCheckBoxIsChecked( checkBoxFearlessAI ) );
  myGame->resetAccepted();

  if (myGame->amIHost() && !s_isIniting)
  {
    TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
    lanUpdateSlotList(); // Update the accepted button UI
  }
}

/// One Flag on or off: the Create Game question's mode at the host's room init, or the control socket's
/// `lan option captain`; there is no box in the room
static void setOneFlag(Bool oneFlag)
{
  LANGameInfo *myGame = TheLAN->GetMyGame();

  if (myGame == NULL || myGame->getCaptain() == oneFlag)
    return;

  // on, every team takes its first seat's army, colour and start
  myGame->setCaptain( oneFlag );
  CaptainSyncAllTeams( myGame );
  myGame->resetAccepted();

  if (myGame->amIHost() && !s_isIniting)
  {
    TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
    lanUpdateSlotList(); // Update the accepted button UI
  }
}

/// Nomad on or off: the Create Game question's mode at the host's room init, or the control socket's
/// `lan option smallmap`; there is no box in the room
static void setNomad(Bool nomad)
{
  LANGameInfo *myGame = TheLAN->GetMyGame();

  if (myGame == NULL || myGame->getSmallMap() == nomad)
    return;

  // on, the room's next update stages a Tiny map for the seats (FitSmallMapRoom) and sends it
  myGame->setSmallMap( nomad );
  myGame->resetAccepted();

  if (myGame->amIHost() && !s_isIniting)
  {
    TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
    lanUpdateSlotList(); // Update the accepted button UI
  }
}

static void handleUnitLimitSelection()
{
  LANGameInfo *myGame = TheLAN->GetMyGame();

  if (myGame == NULL || comboBoxUnitLimit == NULL)
    return;
  const Int limit = UnitLimitFromComboBox( comboBoxUnitLimit );
  if (myGame->getUnitLimit() == limit)
    return;

  myGame->setUnitLimit( limit );
  myGame->resetAccepted();

  if (myGame->amIHost() && !s_isIniting)
  {
    TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
    lanUpdateSlotList(); // Update the accepted button UI
  }
}

static void handleSuperweaponSelection()
{
  LANGameInfo *myGame = TheLAN->GetMyGame();

  if (myGame && comboBoxSuperweapons)
  {
    myGame->setSuperweaponRestriction( SuperweaponRestrictionFromComboBox( comboBoxSuperweapons ) );
    myGame->resetAccepted();

    if (myGame->amIHost())
    {
      if (!s_isIniting)
      {
        // send around a new slotlist
        TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
        lanUpdateSlotList(); // Update the accepted button UI
      }
    }
  }
}

/// the room's title names the mode in an Apocalypse room, the classic room's own words otherwise
static void setLanRoomTitle( void )
{
	GameWindow *title = TheWindowManager->winGetWindowFromId( parentLanGameOptions, NAMEKEY( "LanGameOptionsMenu.wnd:StaticTextTitle" ) );
	if ( title )
		GadgetStaticTextSetText( title, s_apocalypse ? ModeNameWithVersion( "GUI:Apocalypse", "GUI:ApocalypseVersion" )
			: s_aod ? ModeNameWithVersion( "GUI:RandomMapAod", "GUI:AodVersion" )
			: s_koth ? ModeNameWithVersion( "GUI:RandomMapKoth", "GUI:KothVersion" )
			: TheLAN->GetMyGame() != NULL && TheLAN->GetMyGame()->getDeathmatchTarget() > 0 ? ModeNameWithVersion( "GUI:GameModeDeathmatch", "GUI:DeathmatchVersion" )
			: TheGameText->fetch( "GUI:RoomLanGame" ) );
}

static LobbyChangeLog s_lanChangeLog;

static void lanEmitChangeLog( const GameInfo *game )
{
	if (!game || !listboxChatWindowLanGame)
		return;
	std::vector<UnicodeString> lines;
	s_lanChangeLog.diffAndUpdate( game, lines );
	for (size_t i = 0; i < lines.size(); ++i)
		GadgetListBoxAddEntryText( listboxChatWindowLanGame, lines[i], chatSystemColor, -1, 0 );
}

void lanUpdateSlotList( void )
{
	if(!AreSlotListUpdatesEnabled() || s_isIniting)
		return;
	UpdateSlotList( TheLAN->GetMyGame(), comboBoxPlayer, comboBoxColor,
		comboBoxPlayerTemplate, comboBoxTeam, buttonAccept, buttonStart, buttonMapStartPosition);
	UpdateAIPersonaComboBoxes( TheLAN->GetMyGame(), comboBoxAIPersona );
	UpdateHandicapComboBoxes( TheLAN->GetMyGame(), comboBoxHandicap, comboBoxTeam );
	UpdateLobbySeatVisuals( TheLAN->GetMyGame() );

	updateMapStartSpots(TheLAN->GetMyGame(), buttonMapStartPosition);
	// a joiner learns the mode with the host's options, which can come after his room opened
	if (!TheLAN->AmIHost() && IsDirectStrikeMap(TheLAN->GetMyGame()->getMap()))
		s_directStrike = TRUE;
	if (!s_apocalypse && !TheLAN->AmIHost() && IsApocalypseMap(TheLAN->GetMyGame()->getMap()))
	{
		s_apocalypse = TRUE;
		setLanRoomTitle();
	}
	// the four seats and no more
	if (s_apocalypse)
		HideLobbySeatRowsFrom(parentLanGameOptions, "LanGameOptionsMenu.wnd", APOCALYPSE_SEATS);
	if (!s_aod && !TheLAN->AmIHost() && IsAodMap(TheLAN->GetMyGame()->getMap()))
	{
		s_aod = TRUE;
		setLanRoomTitle();
	}
	if (s_aod)
		HideLobbySeatRowsFrom(parentLanGameOptions, "LanGameOptionsMenu.wnd", AOD_SEATS);
	if (!s_koth && !TheLAN->AmIHost() && IsKothMap(TheLAN->GetMyGame()->getMap()))
	{
		s_koth = TRUE;
		setLanRoomTitle();
	}
	showLanPresetsKey();
	lanEmitChangeLog( TheLAN->GetMyGame() );
}

//-------------------------------------------------------------------------------------------------
/** Initialize the Gadgets Options Menu */
//-------------------------------------------------------------------------------------------------
void InitLanGameGadgets( void )
{
	//Initialize the gadget IDs
	parentLanGameOptionsID = TheNameKeyGenerator->nameToKey( AsciiString( "LanGameOptionsMenu.wnd:LanGameOptionsMenuParent" ) );
	buttonBackID = TheNameKeyGenerator->nameToKey( AsciiString( "LanGameOptionsMenu.wnd:ButtonBack" ) );
	buttonStartID = TheNameKeyGenerator->nameToKey( AsciiString( "LanGameOptionsMenu.wnd:ButtonStart" ) );
	textEntryChatID = TheNameKeyGenerator->nameToKey( AsciiString( "LanGameOptionsMenu.wnd:TextEntryChat" ) );
	textEntryMapDisplayID = TheNameKeyGenerator->nameToKey( AsciiString( "LanGameOptionsMenu.wnd:TextEntryMapDisplay" ) );
	listboxChatWindowLanGameID = TheNameKeyGenerator->nameToKey( AsciiString( "LanGameOptionsMenu.wnd:ListboxChatWindowLanGame" ) );
	buttonEmoteID = TheNameKeyGenerator->nameToKey( AsciiString( "LanGameOptionsMenu.wnd:ButtonEmote" ) );
	buttonSelectMapID = TheNameKeyGenerator->nameToKey( AsciiString( "LanGameOptionsMenu.wnd:ButtonSelectMap" ) );
  comboBoxSuperweaponsID = TheNameKeyGenerator->nameToKey( AsciiString( "LanGameOptionsMenu.wnd:ComboBoxSuperweapons" ) );
  comboBoxStartingCashID = TheNameKeyGenerator->nameToKey( AsciiString( "LanGameOptionsMenu.wnd:ComboBoxStartingCash" ) );
  comboBoxPeaceTimeID = TheNameKeyGenerator->nameToKey( AsciiString( "LanGameOptionsMenu.wnd:ComboBoxPeaceTime" ) );
  comboBoxUnitLimitID = TheNameKeyGenerator->nameToKey( AsciiString( "LanGameOptionsMenu.wnd:ComboBoxUnitLimit" ) );
  checkBoxProRulesID = TheNameKeyGenerator->nameToKey( AsciiString( "LanGameOptionsMenu.wnd:CheckBoxProRules" ) );
  checkBoxDayNightID = TheNameKeyGenerator->nameToKey( AsciiString( "LanGameOptionsMenu.wnd:CheckBoxDayNight" ) );
  checkBoxSupplyRegrowID = TheNameKeyGenerator->nameToKey( AsciiString( "LanGameOptionsMenu.wnd:CheckBoxSupplyRegrow" ) );
  checkBoxExtremeAIID = TheNameKeyGenerator->nameToKey( AsciiString( "LanGameOptionsMenu.wnd:CheckBoxExtremeAI" ) );
  checkBoxAISurrenderID = TheNameKeyGenerator->nameToKey( AsciiString( "LanGameOptionsMenu.wnd:CheckBoxAISurrender" ) );
  checkBoxFearlessAIID = TheNameKeyGenerator->nameToKey( AsciiString( "LanGameOptionsMenu.wnd:CheckBoxFearlessAI" ) );
  comboBoxIncomeSharingID = TheNameKeyGenerator->nameToKey( AsciiString( "LanGameOptionsMenu.wnd:ComboBoxIncomeSharing" ) );
  comboBoxTechRespawnID = TheNameKeyGenerator->nameToKey( AsciiString( "LanGameOptionsMenu.wnd:ComboBoxTechRespawn" ) );
  comboBoxSupplyPileLimitID = TheNameKeyGenerator->nameToKey( AsciiString( "LanGameOptionsMenu.wnd:ComboBoxSupplyPileLimit" ) );
  comboBoxGameSpeedID = TheNameKeyGenerator->nameToKey( AsciiString( "LanGameOptionsMenu.wnd:ComboBoxGameSpeed" ) );
	windowMapID = TheNameKeyGenerator->nameToKey( AsciiString( "LanGameOptionsMenu.wnd:MapWindow" ) );

	// Initialize the pointers to our gadgets
	parentLanGameOptions = TheWindowManager->winGetWindowFromId( NULL, parentLanGameOptionsID );
	DEBUG_ASSERTCRASH(parentLanGameOptions, ("Could not find the parentLanGameOptions"));
	buttonEmote = TheWindowManager->winGetWindowFromId( parentLanGameOptions,buttonEmoteID  );
	DEBUG_ASSERTCRASH(buttonEmote, ("Could not find the buttonEmote"));
	buttonSelectMap = TheWindowManager->winGetWindowFromId( parentLanGameOptions,buttonSelectMapID  );
	DEBUG_ASSERTCRASH(buttonSelectMap, ("Could not find the buttonSelectMap"));
	buttonStart = TheWindowManager->winGetWindowFromId( parentLanGameOptions,buttonStartID  );
	DEBUG_ASSERTCRASH(buttonStart, ("Could not find the buttonStart"));
	buttonBack = TheWindowManager->winGetWindowFromId( parentLanGameOptions,  buttonBackID);
	DEBUG_ASSERTCRASH(buttonBack, ("Could not find the buttonBack"));
	listboxChatWindowLanGame = TheWindowManager->winGetWindowFromId( parentLanGameOptions, listboxChatWindowLanGameID );
	DEBUG_ASSERTCRASH(listboxChatWindowLanGame, ("Could not find the listboxChatWindowLanGame"));
	textEntryChat = TheWindowManager->winGetWindowFromId( parentLanGameOptions, textEntryChatID );
	DEBUG_ASSERTCRASH(textEntryChat, ("Could not find the textEntryChat"));
	textEntryMapDisplay = TheWindowManager->winGetWindowFromId( parentLanGameOptions, textEntryMapDisplayID );
	DEBUG_ASSERTCRASH(textEntryMapDisplay, ("Could not find the textEntryMapDisplay"));
  comboBoxSuperweapons = TheWindowManager->winGetWindowFromId( parentLanGameOptions, comboBoxSuperweaponsID );
  DEBUG_ASSERTCRASH(comboBoxSuperweapons, ("Could not find the comboBoxSuperweapons"));
	if (comboBoxSuperweapons)
		PopulateSuperweaponComboBox(comboBoxSuperweapons, TheLAN->GetMyGame(), TheLAN->AmIHost());
  comboBoxStartingCash = TheWindowManager->winGetWindowFromId( parentLanGameOptions, comboBoxStartingCashID );
  DEBUG_ASSERTCRASH(comboBoxStartingCash, ("Could not find the comboBoxStartingCash"));
	PopulateStartingCashComboBox(comboBoxStartingCash, TheLAN->GetMyGame());
	// this one is the fork's own control, and it lives in the fork's copy of the layout under
	// Run/Window - a stale Run/ has EA's file, which does not carry it.  Missing is survivable
	// (peace time then reads as off), a null dereference in Release is not.
  comboBoxPeaceTime = TheWindowManager->winGetWindowFromId( parentLanGameOptions, comboBoxPeaceTimeID );
  DEBUG_ASSERTCRASH(comboBoxPeaceTime, ("Could not find the comboBoxPeaceTime"));
	if (comboBoxPeaceTime)
		PopulatePeaceTimeComboBox(comboBoxPeaceTime, TheLAN->GetMyGame(), TheLAN->AmIHost());
	// the fork's own control too, and missing is survivable the same way
  comboBoxUnitLimit = TheWindowManager->winGetWindowFromId( parentLanGameOptions, comboBoxUnitLimitID );
  DEBUG_ASSERTCRASH(comboBoxUnitLimit, ("Could not find the comboBoxUnitLimit"));
	if (comboBoxUnitLimit)
		PopulateUnitLimitComboBox(comboBoxUnitLimit, TheLAN->GetMyGame(), TheLAN->AmIHost());
  checkBoxProRules = TheWindowManager->winGetWindowFromId( parentLanGameOptions, checkBoxProRulesID );
  DEBUG_ASSERTCRASH(checkBoxProRules, ("Could not find the checkBoxProRules"));
	if (checkBoxProRules)
		UpdateProRulesCheckBox(checkBoxProRules, TheLAN->GetMyGame(), TheLAN->AmIHost());
  checkBoxDayNight = TheWindowManager->winGetWindowFromId( parentLanGameOptions, checkBoxDayNightID );
  DEBUG_ASSERTCRASH(checkBoxDayNight, ("Could not find the checkBoxDayNight"));
	if (checkBoxDayNight)
		UpdateDayNightCheckBox(checkBoxDayNight, TheLAN->GetMyGame(), TheLAN->AmIHost());
  checkBoxSupplyRegrow = TheWindowManager->winGetWindowFromId( parentLanGameOptions, checkBoxSupplyRegrowID );
  DEBUG_ASSERTCRASH(checkBoxSupplyRegrow, ("Could not find the checkBoxSupplyRegrow"));
	if (checkBoxSupplyRegrow)
		UpdateSupplyRegrowCheckBox(checkBoxSupplyRegrow, TheLAN->GetMyGame(), TheLAN->AmIHost());
  checkBoxExtremeAI = TheWindowManager->winGetWindowFromId( parentLanGameOptions, checkBoxExtremeAIID );
  DEBUG_ASSERTCRASH(checkBoxExtremeAI, ("Could not find the checkBoxExtremeAI"));
	if (checkBoxExtremeAI)
		UpdateExtremeAICheckBox(checkBoxExtremeAI, TheLAN->GetMyGame(), TheLAN->AmIHost());
  checkBoxAISurrender = TheWindowManager->winGetWindowFromId( parentLanGameOptions, checkBoxAISurrenderID );
  DEBUG_ASSERTCRASH(checkBoxAISurrender, ("Could not find the checkBoxAISurrender"));
	if (checkBoxAISurrender)
		UpdateAISurrenderCheckBox(checkBoxAISurrender, TheLAN->GetMyGame(), TheLAN->AmIHost());
  checkBoxFearlessAI = TheWindowManager->winGetWindowFromId( parentLanGameOptions, checkBoxFearlessAIID );
  DEBUG_ASSERTCRASH(checkBoxFearlessAI, ("Could not find the checkBoxFearlessAI"));
	if (checkBoxFearlessAI)
		UpdateFearlessAICheckBox(checkBoxFearlessAI, TheLAN->GetMyGame(), TheLAN->AmIHost());
  comboBoxIncomeSharing =TheWindowManager->winGetWindowFromId( parentLanGameOptions, comboBoxIncomeSharingID );
  DEBUG_ASSERTCRASH(comboBoxIncomeSharing, ("Could not find the comboBoxIncomeSharing"));
	if (comboBoxIncomeSharing)
		PopulateIncomeSharingComboBox(comboBoxIncomeSharing, TheLAN->GetMyGame(), TheLAN->AmIHost());
  comboBoxTechRespawn = TheWindowManager->winGetWindowFromId( parentLanGameOptions, comboBoxTechRespawnID );
  DEBUG_ASSERTCRASH(comboBoxTechRespawn, ("Could not find the comboBoxTechRespawn"));
	if (comboBoxTechRespawn)
		PopulateTechRespawnComboBox(comboBoxTechRespawn, TheLAN->GetMyGame(), TheLAN->AmIHost());
  comboBoxSupplyPileLimit = TheWindowManager->winGetWindowFromId( parentLanGameOptions, comboBoxSupplyPileLimitID );
  DEBUG_ASSERTCRASH(comboBoxSupplyPileLimit, ("Could not find the comboBoxSupplyPileLimit"));
	if (comboBoxSupplyPileLimit)
		PopulateSupplyPileLimitComboBox(comboBoxSupplyPileLimit, TheLAN->GetMyGame(), TheLAN->AmIHost());
  comboBoxGameSpeed = TheWindowManager->winGetWindowFromId( parentLanGameOptions, comboBoxGameSpeedID );
  DEBUG_ASSERTCRASH(comboBoxGameSpeed, ("Could not find the comboBoxGameSpeed"));
	if (comboBoxGameSpeed)
		PopulateGameSpeedComboBox(comboBoxGameSpeed, TheLAN->GetMyGame(), TheLAN->AmIHost());

	windowMap = TheWindowManager->winGetWindowFromId( parentLanGameOptions,windowMapID  );
	DEBUG_ASSERTCRASH(windowMap, ("Could not find the LanGameOptionsMenu.wnd:MapWindow" ));

	Int localSlotNum = TheLAN->GetMyGame()->getLocalSlotNum();
	DEBUG_ASSERTCRASH(localSlotNum >= 0, ("Bad slot number!"));

	//Added By Sadullah Nader
	//Tooltip function is being set for techBuildings, and supplyDocks

	windowMap->winSetTooltipFunc(MapSelectorTooltip);
	//End Add

	for (Int i = 0; i < MAX_SLOTS; i++)
	{
		AsciiString tmpString;
		tmpString.format("LanGameOptionsMenu.wnd:ComboBoxPlayer%d", i);
		comboBoxPlayerID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		comboBoxPlayer[i] = TheWindowManager->winGetWindowFromId( parentLanGameOptions, comboBoxPlayerID[i] );
		GadgetComboBoxReset(comboBoxPlayer[i]);
		// seats past the layout's rows have no controls: ids are still made, windows stay NULL
		if (comboBoxPlayer[i])
			GadgetComboBoxGetEditBox(comboBoxPlayer[i])->winSetTooltipFunc(playerTooltip);

		if(localSlotNum == i)
		{
			GadgetComboBoxAddEntry(comboBoxPlayer[i],TheLAN->GetMyName(),white);
		}
		else
		{
			PopulatePlayerSlotComboBox(comboBoxPlayer[i], white, FALSE, !s_apocalypse && !s_aod);	// Apocalypse, Art of Defense: no computer seats
		}
		/*
		if(i != 0)
		{
			TheLAN->GetMyGame()->getLANSlot(i)->setState(SLOT_OPEN);
		}
		*/

		tmpString.format("LanGameOptionsMenu.wnd:ComboBoxColor%d", i);
		comboBoxColorID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		comboBoxColor[i] = TheWindowManager->winGetWindowFromId( parentLanGameOptions, comboBoxColorID[i] );
		DEBUG_ASSERTCRASH(comboBoxColor[i] || !comboBoxPlayer[i], ("Could not find the comboBoxColor[%d]",i ));
		PopulateColorComboBox(i, comboBoxColor, TheLAN->GetMyGame());
		GadgetComboBoxSetSelectedPos(comboBoxColor[i], 0);
		
		tmpString.format("LanGameOptionsMenu.wnd:ComboBoxPlayerTemplate%d", i);
		comboBoxPlayerTemplateID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		comboBoxPlayerTemplate[i] = TheWindowManager->winGetWindowFromId( parentLanGameOptions, comboBoxPlayerTemplateID[i] );
		DEBUG_ASSERTCRASH(comboBoxPlayerTemplate[i] || !comboBoxPlayer[i], ("Could not find the comboBoxPlayerTemplate[%d]",i ));
		PopulatePlayerTemplateComboBox(i, comboBoxPlayerTemplate, TheLAN->GetMyGame(), !s_directStrike);

		// add tooltips to the player template combobox and listbox
		if (comboBoxPlayerTemplate[i])
		{
			comboBoxPlayerTemplate[i]->winSetTooltipFunc(playerTemplateComboBoxTooltip);
			GadgetComboBoxGetListBox(comboBoxPlayerTemplate[i])->winSetTooltipFunc(playerTemplateListBoxTooltip);
		}

		tmpString.format("LanGameOptionsMenu.wnd:ComboBoxTeam%d", i);
		comboBoxTeamID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		comboBoxTeam[i] = TheWindowManager->winGetWindowFromId( parentLanGameOptions, comboBoxTeamID[i] );
		DEBUG_ASSERTCRASH(comboBoxTeam[i] || !comboBoxPlayer[i], ("Could not find the comboBoxTeam[%d]",i ));
		PopulateTeamComboBox(i, comboBoxTeam, TheLAN->GetMyGame());

		tmpString.clear();
		tmpString.format("LanGameOptionsMenu.wnd:ButtonAccept%d", i); 
		buttonAcceptID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		buttonAccept[i] = TheWindowManager->winGetWindowFromId( parentLanGameOptions, buttonAcceptID[i] );
		DEBUG_ASSERTCRASH(buttonAccept[i] || !comboBoxPlayer[i], ("Could not find the buttonAccept[%d]",i ));
		//Added by Saad for the tooltips on the MultiPlayer icons
		if (buttonAccept[i])
			buttonAccept[i]->winSetTooltipFunc(gameAcceptTooltip);
//		
//		tmpString.format("LanGameOptionsMenu.wnd:ButtonStartPosition%d", i);
//		buttonStartPositionID[i] = TheNameKeyGenerator->nameToKey( tmpString );
//		buttonStartPosition[i] = TheWindowManager->winGetWindowFromId( parentLanGameOptions, buttonStartPositionID[i] );
//		DEBUG_ASSERTCRASH(buttonStartPosition[i], ("Could not find the ButtonStartPosition[%d]",i ));

		tmpString.format("LanGameOptionsMenu.wnd:ButtonMapStartPosition%d", i);
		buttonMapStartPositionID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		buttonMapStartPosition[i] = TheWindowManager->winGetWindowFromId( parentLanGameOptions, buttonMapStartPositionID[i] );
		// the map window has a start spot for each of a shipped map's eight starts; the rows past them have none
		DEBUG_ASSERTCRASH(buttonMapStartPosition[i] || i >= SHIPPED_MAP_MAX_PLAYERS, ("Could not find the ButtonMapStartPosition[%d]",i ));

		if(i !=0 && buttonAccept[i])
			buttonAccept[i]->winHide(TRUE);
	}
	if( buttonAccept[0] )
		GadgetButtonSetEnabledColor(buttonAccept[0], acceptTrueColor );

	InitAIPersonaComboBoxes( parentLanGameOptions, "LanGameOptionsMenu.wnd", comboBoxAIPersona, comboBoxAIPersonaID );
	InitHandicapComboBoxes( parentLanGameOptions, "LanGameOptionsMenu.wnd", comboBoxHandicap, comboBoxHandicapID );
	InitLobbySeatVisuals( parentLanGameOptions, "LanGameOptionsMenu.wnd" );
	SnapLobbyRulesLists( parentLanGameOptions, "LanGameOptionsMenu.wnd" );

	// the layout's rows, each on its own seat until the room look binds them over the 32 (the colour box first:
	// every row has one, as the room look counts them)
	s_lanRows.reset();
	s_lanRows.add( comboBoxColor, comboBoxColorID );
	s_lanRows.add( comboBoxPlayer, comboBoxPlayerID );
	s_lanRows.add( comboBoxPlayerTemplate, comboBoxPlayerTemplateID );
	s_lanRows.add( comboBoxTeam, comboBoxTeamID );
	s_lanRows.add( comboBoxAIPersona, comboBoxAIPersonaID );
	s_lanRows.add( comboBoxHandicap, comboBoxHandicapID );
	s_lanRows.add( buttonAccept, buttonAcceptID );
	s_lanRows.capture();
	SetLobbyRowBinder( bindLanSeats );

	// the presets, a key in the foot opening a list over the room; a layout from before them has none
	buttonPresetsID = NAMEKEY( "LanGameOptionsMenu.wnd:ButtonPresets" );
	buttonPresetsCloseID = NAMEKEY( "LanGameOptionsMenu.wnd:ButtonPresetsClose" );
	buttonPresets = TheWindowManager->winGetWindowFromId( parentLanGameOptions, buttonPresetsID );
	presetVeil = TheWindowManager->winGetWindowFromId( parentLanGameOptions, NAMEKEY( "LanGameOptionsMenu.wnd:PresetVeil" ) );
	presetPopover = TheWindowManager->winGetWindowFromId( parentLanGameOptions, NAMEKEY( "LanGameOptionsMenu.wnd:PresetPopover" ) );
	presetList = TheWindowManager->winGetWindowFromId( parentLanGameOptions, NAMEKEY( "LanGameOptionsMenu.wnd:ListboxPresets" ) );
	if ( presetVeil && presetPopover && presetList )
	{
		presetPopover->winSetInputFunc( lanPresetPopoverInput );
		presetPopover->winSetSystemFunc( PassMessagesToParentSystem );	// the list's pick and Close go up to the room
		presetVeil->winSetInputFunc( lanPresetVeilInput );
		showLanPresets( FALSE );
	}
	else
		presetPopover = NULL;
	if ( buttonPresets )
		buttonPresets->winHide( TRUE );		// the init's end shows it to a host whose room takes presets

	// the settings page and the chat log share one rectangle; this opens on the chat log
	InitLobbyTabs( parentLanGameOptions, "LanGameOptionsMenu.wnd", "TabChat", "ListboxChatWindowLanGame" );
}

void DeinitLanGameGadgets( void )
{
	ShutdownLobbyTabs();
	ShutdownLobbySeatVisuals();
	s_lanRows.reset();
	presetVeil = presetPopover = presetList = buttonPresets = NULL;
	parentLanGameOptions = NULL;
	buttonEmote = NULL;
	buttonSelectMap = NULL;
	buttonStart = NULL;
	buttonBack = NULL;
	listboxChatWindowLanGame = NULL;
	textEntryChat = NULL;
	textEntryMapDisplay = NULL;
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
	windowMap = NULL;
	for (Int i = 0; i < MAX_SLOTS; i++)
	{
		comboBoxPlayer[i] = NULL;
		comboBoxColor[i] = NULL;
		comboBoxPlayerTemplate[i] = NULL;
		comboBoxTeam[i] = NULL;
		comboBoxHandicap[i] = NULL;
		buttonAccept[i] = NULL;
//		buttonStartPosition[i] = NULL;
		buttonMapStartPosition[i] = NULL;
	}
}

//-------------------------------------------------------------------------------------------------
/** Initialize the Lan Game Options Menu */
//-------------------------------------------------------------------------------------------------
void LanGameOptionsMenuInit( WindowLayout *layout, void *userData )
{
	// A player who left the match from the quit menu has left the LAN game too, and the score
	// screen's pop lands here with no game at all: the room was built on nothing and crashed
	// (v4.2.0, one report).  Back to the lobby either way.
	if (TheLAN->GetMyGame() == NULL || TheLAN->GetMyGame()->isGameInProgress())
	{
		// If we init while the game is in progress, we are really returning to the menu
		// after the game.  So, we pop the menu and go back to the lobby.  Whee!
		DEBUG_LOG(("Popping to lobby after a game%s!\n", TheLAN->GetMyGame() == NULL ? " we had left" : ""));
		TheShell->popImmediate();
		return;
	}
	s_isIniting = TRUE;
	s_lanChangeLog.reset();
	LobbyStartModalHide();

	s_directStrike = TheLAN->AmIHost() ? TheHostGameMode == HOST_MODE_DIRECT_STRIKE
		: ( TheLAN->GetMyGame() != NULL && IsDirectStrikeMap( TheLAN->GetMyGame()->getMap() ) );
	s_apocalypse = TheLAN->AmIHost() ? TheHostGameMode == HOST_MODE_APOCALYPSE
		: ( TheLAN->GetMyGame() != NULL && IsApocalypseMap( TheLAN->GetMyGame()->getMap() ) );
	s_aod = TheLAN->AmIHost() ? TheHostGameMode == HOST_MODE_AOD
		: ( TheLAN->GetMyGame() != NULL && IsAodMap( TheLAN->GetMyGame()->getMap() ) );
	s_koth = TheLAN->AmIHost() ? TheHostGameMode == HOST_MODE_KOTH
		: ( TheLAN->GetMyGame() != NULL && IsKothMap( TheLAN->GetMyGame()->getMap() ) );
	// One Flag is picked at Create Game and stays the room's: no box in the room turns it off.  Set on the game
	// alone: the gadgets setOneFlag's round touches are not up yet, and the new room seats its host alone
	if (TheLAN->AmIHost() && TheHostGameMode == HOST_MODE_ONE_FLAG && TheLAN->GetMyGame() != NULL)
		TheLAN->GetMyGame()->setCaptain( TRUE );
	if (TheLAN->AmIHost() && TheHostGameMode == HOST_MODE_NOMAD && TheLAN->GetMyGame() != NULL)
		TheLAN->GetMyGame()->setSmallMap( TRUE );
	// the lobby's Missions picker answered CO-OP: the room stands on TheCoopPick's mission (below)
	const Bool coopHost = TheLAN->AmIHost() && TheHostGameMode == HOST_MODE_COOP && TheCoopPick.kind > 0;
	// Deathmatch is the room's kill target: set here, it stays the room's and travels in DM= to the joiners
	if (TheLAN->AmIHost() && TheLAN->GetMyGame() != NULL)
	{
		TheLAN->GetMyGame()->setDeathmatchTarget( TheHostGameMode == HOST_MODE_DEATHMATCH ? (Int)DEATHMATCH_TARGET_ROOM : 0 );
		TheLAN->GetMyGame()->setDeathmatchMinutes( DEATHMATCH_MINUTES_ROOM );
		FitDeathmatchRoom( TheLAN->GetMyGame() );
	}
	TheHostGameMode = HOST_MODE_CLASSIC;	// Direct Connect's room and the next Create Game ask again

	LANbuttonPushed = false;
	LANisShuttingDown = false;

	//initialize the gadgets
	EnableSlotListUpdates(FALSE);
	InitLanGameGadgets();
	EnableSlotListUpdates(TRUE);
	setLanRoomTitle();
	Int start = 0;

	// Make sure the text fields are clear
	GadgetListBoxReset( listboxChatWindowLanGame );
	GadgetTextEntrySetText(textEntryChat, UnicodeString::TheEmptyString);	

	//The dialog needs to react differently depending on whether it's the host or not.
	TheMapCache->updateCache();
	if (TheLAN->AmIHost())
	{
		// read in some prefs
		LANGameInfo *game = TheLAN->GetMyGame();
		LANGameSlot *slot = game->getLANSlot(0);
		LANPreferences pref;
		slot->setColor( pref.getPreferredColor() );
		slot->setPlayerTemplate( pref.getPreferredFaction() );
		slot->setNATBehavior(FirewallHelperClass::FIREWALL_TYPE_SIMPLE);
		game->setMap( pref.getPreferredMap() );
    game->setStartingCash( pref.getStartingCash() );
    game->setSuperweaponRestriction( pref.getSuperweaponRestriction() );
    game->setUnitLimit( pref.getInt( "UnitLimit", 0 ) );
    game->setProRules( pref.getInt( "ProRules", 1 ) != 0 );
    game->setStartShrouded( FALSE );	// no room offers Hidden Map; an old StartShrouded line stays unread
    game->setDayNight( pref.getInt( "DayNight", 0 ) != 0 );
    game->setSupplyRegrow( pref.getInt( "SupplyRegrow", 1 ) != 0 );
    game->setExtremeAI( pref.getInt( "ExtremeAI", 0 ) != 0 );
    game->setAISurrender( pref.getInt( "AISurrender", 1 ) != 0 );
    game->setFearlessAI( pref.getInt( "FearlessAI", 0 ) != 0 );
    game->setAodLevel( Aod_clampLevel( pref.getInt( "AodLevel", AOD_LEVEL_ROOM ) ) );	// written onto an AOD map's string alone
    game->setIncomeSharing( pref.getInt( "IncomeSharing", INCOME_SHARING_OFF ) );
    game->setTechRespawn( pref.getInt( "TechRespawn", 0 ) );
    game->setSupplyPileLimit( pref.getInt( "SupplyPileLimit", 0 ) );
    game->setGameSpeedPercent( pref.getInt( "GameSpeed", game->getDefaultGameSpeedPercent() ) );
		AsciiString lowerMap = pref.getPreferredMap();
		lowerMap.toLower();
		std::map<AsciiString, MapMetaData>::iterator it = TheMapCache->find(lowerMap);
		if (it != TheMapCache->end())
		{
			TheLAN->GetMyGame()->getSlot(0)->setMapAvailability(true);
			TheLAN->GetMyGame()->setMapCRC( it->second.m_CRC );
			TheLAN->GetMyGame()->setMapSize( it->second.m_filesize );

			TheLAN->GetMyGame()->adjustSlotsForMap(); // BGC- adjust the slots for the selected map.
		}

		// the host picks the island's seed now, and it goes out with the options in the map's name
		if (s_directStrike && SetDirectStrikeMap(game))
			FitDirectStrikeRoom(game);
		// a Direct Strike room opens at 1.0x whatever the classic room last played; the lobby's chip changes it
		if (s_directStrike)
			game->setGameSpeedPercent(RETAIL_GAME_SPEED_PERCENT);
		// an Apocalypse map with four starts, so the room opens four seats; Start makes it for the seats taken
		if (s_apocalypse && SetApocalypseMap(game, TRUE))
		{
			game->adjustSlotsForMap();
			FitApocalypseRoom(game);
			buttonSelectMap->winEnable( FALSE );
		}
		// an Art of Defense map with six starts opens six seats; the room makes it again for the humans seated
		if (s_aod && SetAodMap(game, TRUE))
		{
			game->adjustSlotsForMap();
			FitAodRoom(game);
			buttonSelectMap->winEnable( FALSE );
		}
		// a hill with eight starts opens eight seats; the room makes it again for the seats taken
		if (s_koth && SetKothMap(game, TRUE))
		{
			game->adjustSlotsForMap();
			FitKothRoom(game);
			buttonSelectMap->winEnable( FALSE );
		}
		// a co-op room: the mission's map, its keys in the options for every seat, two seats and the rest closed
		if (coopHost)
		{
			const AsciiString missionMap = GameLogic_setUpCoopMission( TheCoopPick.kind, TheCoopPick.campaign, TheCoopPick.mission,
				TheCoopPick.difficulty, TheCoopPick.general );
			if (missionMap.isNotEmpty())
			{
				game->setMap( missionMap );
				AsciiString lowerMission = missionMap;
				lowerMission.toLower();
				std::map<AsciiString, MapMetaData>::iterator mission = TheMapCache->find( lowerMission );
				if (mission != TheMapCache->end())
				{
					game->setMapCRC( mission->second.m_CRC );
					game->setMapSize( mission->second.m_filesize );
				}
			}
			game->setCoop( TheCoopPick.kind, TheCoopPick.campaign, TheCoopPick.mission, TheCoopPick.difficulty, TheCoopPick.general );
			for (Int i = 1; i < MAX_SLOTS; ++i)
				game->getSlot( i )->setState( i < COOP_SEATS ? SLOT_OPEN : SLOT_CLOSED );
			buttonSelectMap->winEnable( FALSE );
			DEBUG_LOG(("LAN COOP host room map=%s campaign=%s mission=%d difficulty=%d general=%d\n", game->getMap().str(),
				TheCoopPick.campaign.str(), TheCoopPick.mission, TheCoopPick.difficulty, TheCoopPick.general));
		}

		//GadgetTextEntrySetText(comboBoxPlayer[0], TheLAN->GetMyName());
		lanUpdateSlotList();
		updateGameOptions();
		start = 1; // leave my combo boxes usable
	}
	else
	{

		//DEBUG_LOG(("LanGameOptionsMenuInit(): map is %s\n", TheLAN->GetMyGame()->getMap().str()));
		buttonStart->winSetText(TheGameText->fetch("GUI:Accept"));
		buttonSelectMap->winEnable( FALSE );
    comboBoxStartingCash->winEnable( FALSE );      // Can look but only host can touch
    // the superweapon box is left to UpdateSuperweaponComboBox, for the same reason as peace time
    // the peace time box is left to UpdatePeaceTimeComboBox: being a client is only one of the two
    // reasons it can be dead, and one place deciding beats two disagreeing
		TheLAN->GetMyGame()->setMapCRC( TheLAN->GetMyGame()->getMapCRC() );		// force a recheck
		TheLAN->GetMyGame()->setMapSize( TheLAN->GetMyGame()->getMapSize() ); // of if we have the map
		TheLAN->RequestHasMap();
		lanUpdateSlotList();
		updateGameOptions();
	}
	for (Int i = start; i < MAX_SLOTS; ++i)
	{
		if (!comboBoxPlayer[i])
			continue;
		//I'm a client, disable the controls I can't touch.
		if (!TheLAN->AmIHost())
			comboBoxPlayer[i]->winEnable(FALSE);

		comboBoxColor[i]->winEnable(FALSE);
		comboBoxPlayerTemplate[i]->winEnable(FALSE);
		comboBoxTeam[i]->winEnable(FALSE);
//		buttonStartPosition[i]->winEnable(FALSE);
	}

//	for (i = 0; i < MAX_SLOTS; ++i)
//	{
//		if (buttonStartPosition[i])
//			buttonStartPosition[i]->winHide(TRUE); // not picking start spots this way any more
//	}
//
	// Show the Menu
	layout->hide( FALSE );
	
	// Set Keyboard to Main Parent
	TheWindowManager->winSetFocus( parentLanGameOptions );

	s_isIniting = FALSE;
	showLanPresetsKey();

	if (TheLAN->AmIHost())
	{
		TheLAN->RequestGameOptions(GenerateGameOptionsString(),true);
		TheLAN->RequestGameAnnounce();
	}
	lanUpdateSlotList();
	LanPositionStartSpots();
	TheTransitionHandler->setGroup("LanGameOptionsFade");

	// animate controls
	//TheShell->registerWithAnimateManager(buttonBack, WIN_ANIMATION_SLIDE_RIGHT, TRUE, 1);
	
}// void LanGameOptionsMenuInit( WindowLayout *layout, void *userData )

//-------------------------------------------------------------------------------------------------
/** Update options on screen */
//-------------------------------------------------------------------------------------------------
void updateGameOptions( void )
{
	LANGameInfo *theGame = TheLAN->GetMyGame();
	UnicodeString mapDisplayName;
	if (theGame && AreSlotListUpdatesEnabled())
	{
		const GameSlot *localSlot = theGame->getConstSlot(theGame->getLocalSlotNum());
		const MapMetaData *mapData = TheMapCache->findMap( TheLAN->GetMyGame()->getMap() );
		if (IsDirectStrikeMap(TheLAN->GetMyGame()->getMap()))
		{
			// a joiner has no cache entry for an island he builds from its name at load
			mapDisplayName = TheGameText->fetch("GUI:DirectStrikeMap");
		}
		else if (IsApocalypseMap(TheLAN->GetMyGame()->getMap()))
		{
			// nor for an Apocalypse map; the mode is its name
			mapDisplayName = ModeNameWithVersion("GUI:ApocalypseLower", "GUI:ApocalypseVersion");
		}
		else if (IsAodMap(TheLAN->GetMyGame()->getMap()))
		{
			// nor for an Art of Defense one
			mapDisplayName = ModeNameWithVersion("GUI:RandomMapAod", "GUI:AodVersion");
		}
		else if (IsKothMap(TheLAN->GetMyGame()->getMap()))
			mapDisplayName = ModeNameWithVersion("GUI:RandomMapKoth", "GUI:KothVersion");
		else if (mapData && localSlot && localSlot->hasMap())
		{
			mapDisplayName.format(u"%ls", mapData->m_displayName.str());
		}
		else
		{
			AsciiString s = TheLAN->GetMyGame()->getMap();
			if (s.reverseFind('\\'))
			{
				s = s.reverseFind('\\') + 1;
			}
			mapDisplayName.format(u"%hs", s.str());
		}
		UnicodeString old = GadgetStaticTextGetText(textEntryMapDisplay);
		if(old.compare(mapDisplayName) != 0)
			LanPositionStartSpots();
		GadgetStaticTextSetText(textEntryMapDisplay, mapDisplayName);

		if (comboBoxSuperweapons)
			UpdateSuperweaponComboBox( comboBoxSuperweapons, theGame, TheLAN->AmIHost() );
		Int itemCount = GadgetComboBoxGetLength(comboBoxStartingCash);
    Int index;
    for ( index = 0; index < itemCount; index++ )
    {
      Int value  = (Int)(intptr_t)GadgetComboBoxGetItemData(comboBoxStartingCash, index);
      if ( value == theGame->getStartingCash().countMoney() )
      {
        GadgetComboBoxSetSelectedPos(comboBoxStartingCash, index, TRUE);
        break;
      }
    }

    // the preferences set the cash after the box was filled, so an amount the list does not carry
    // (StartingCash in the player's INI) was in force but never shown
    if ( index == itemCount )
      PopulateStartingCashComboBox( comboBoxStartingCash, theGame );

		if (comboBoxPeaceTime)
			UpdatePeaceTimeComboBox( comboBoxPeaceTime, theGame, TheLAN->AmIHost() );
		if (comboBoxUnitLimit)
			UpdateUnitLimitComboBox( comboBoxUnitLimit, theGame, TheLAN->AmIHost() );
		if (checkBoxProRules)
			UpdateProRulesCheckBox( checkBoxProRules, theGame, TheLAN->AmIHost() );
		if (checkBoxDayNight)
			UpdateDayNightCheckBox( checkBoxDayNight, theGame, TheLAN->AmIHost() );
		if (checkBoxSupplyRegrow)
			UpdateSupplyRegrowCheckBox( checkBoxSupplyRegrow, theGame, TheLAN->AmIHost() );
		if (checkBoxExtremeAI)
			UpdateExtremeAICheckBox( checkBoxExtremeAI, theGame, TheLAN->AmIHost() );
		if (checkBoxAISurrender)
			UpdateAISurrenderCheckBox( checkBoxAISurrender, theGame, TheLAN->AmIHost() );
		if (checkBoxFearlessAI)
			UpdateFearlessAICheckBox( checkBoxFearlessAI, theGame, TheLAN->AmIHost() );
		if (comboBoxIncomeSharing)
			UpdateIncomeSharingComboBox( comboBoxIncomeSharing, theGame, TheLAN->AmIHost() );
		if (comboBoxTechRespawn)
			UpdateTechRespawnComboBox( comboBoxTechRespawn, theGame, TheLAN->AmIHost() );
		if (comboBoxSupplyPileLimit)
			UpdateSupplyPileLimitComboBox( comboBoxSupplyPileLimit, theGame, TheLAN->AmIHost() );
		if (comboBoxGameSpeed)
			UpdateGameSpeedComboBox( comboBoxGameSpeed, theGame, TheLAN->AmIHost() );
	}
}



//-------------------------------------------------------------------------------------------------
/** This is called when a shutdown is complete for this menu */
//-------------------------------------------------------------------------------------------------
static void shutdownComplete( WindowLayout *layout )
{
	DeinitLanGameGadgets();
	textEntryMapDisplay = NULL;
	LANisShuttingDown = false;

	// hide the layout
	layout->hide( TRUE );

	// our shutdown is complete
	TheShell->shutdownComplete( layout, (LANnextScreen != NULL) );

	if (LANnextScreen != NULL)
	{
		TheShell->push(LANnextScreen);
	}

	LANnextScreen = NULL;

}  // end if

//-------------------------------------------------------------------------------------------------
/** Lan Game Options menu shutdown method */
//-------------------------------------------------------------------------------------------------
void LanGameOptionsMenuShutdown( WindowLayout *layout, void *userData )
{
	TheMouse->setCursor(Mouse::ARROW);
	TheMouse->setMouseText(UnicodeString::TheEmptyString,NULL,NULL);
	EnableSlotListUpdates(FALSE);
	LANisShuttingDown = true;
	s_lanChangeLog.reset();
	LobbyStartModalHide();

	// if we are shutting down for an immediate pop, skip the animations
	Bool popImmediate = *(Bool *)userData;
	if( popImmediate )
	{

		shutdownComplete( layout );
		return;

	}  //end if

	TheShell->reverseAnimatewindow();
	TheTransitionHandler->reverse("LanGameOptionsFade");
	if (TheLAN)
		TheLAN->ResetGameStartTimer();

	/*
	// hide menu
	layout->hide( TRUE );

	// Reset the LAN singleton
//	TheLAN->reset();

	// our shutdown is complete
	TheShell->shutdownComplete( layout );
	*/
}  // void LanGameOptionsMenuShutdown( WindowLayout *layout, void *userData )

//-------------------------------------------------------------------------------------------------
/** Lan Game Options menu update method */
//-------------------------------------------------------------------------------------------------
void LanGameOptionsMenuUpdate( WindowLayout * layout, void *userData)
{
	if(LANisShuttingDown && TheShell->isAnimFinished() && TheTransitionHandler->isFinished())
		shutdownComplete(layout);
	// hideShell leaves this layout on the stack with its gadgets gone, and the shell goes on updating it
	// under the match it launched until showShell runs its init again.  There is no room to fit a map to.
	// an Apocalypse room: seats past four closed before the map is made for the seats, and on starts 1..n after
	else if (parentLanGameOptions && !LANisShuttingDown && s_apocalypse && TheLAN->AmIHost() && FitApocalypseRoom(TheLAN->GetMyGame()))
		PostToLanGameOptions(SEND_GAME_OPTS);
	// an Art of Defense room: seats past six closed, a computer seat opened
	else if (parentLanGameOptions && !LANisShuttingDown && s_aod && TheLAN->AmIHost() && FitAodRoom(TheLAN->GetMyGame()))
		PostToLanGameOptions(SEND_GAME_OPTS);
	else if (parentLanGameOptions && !LANisShuttingDown && s_koth && TheLAN->AmIHost() && FitKothRoom(TheLAN->GetMyGame()))
		PostToLanGameOptions(SEND_GAME_OPTS);
	else if (parentLanGameOptions && !LANisShuttingDown && TheLAN->AmIHost() && FitDeathmatchRoom(TheLAN->GetMyGame()))
		PostToLanGameOptions(SEND_GAME_OPTS);
	// a Small Map room: a generated Tiny map for the seats, whatever was picked
	else if (parentLanGameOptions && !LANisShuttingDown && TheLAN->AmIHost() && FitSmallMapRoom(TheLAN->GetMyGame()))
		PostToLanGameOptions(SEND_GAME_OPTS);
	else if (parentLanGameOptions && !LANisShuttingDown && TheLAN->AmIHost() && FitRandomMapToRoom(TheLAN->GetMyGame()))
		PostToLanGameOptions(SEND_GAME_OPTS);
	// a seat that joined, left or changed team: the Direct Strike rules again, and out to everyone
	else if (parentLanGameOptions && !LANisShuttingDown && s_directStrike && TheLAN->AmIHost() && FitDirectStrikeRoom(TheLAN->GetMyGame()))
		PostToLanGameOptions(SEND_GAME_OPTS);
	// a team change held while its list was open lands now
	if (parentLanGameOptions && !LANisShuttingDown)
		LobbyRoomUpdate();
	//TheLAN->update(); // this is handled in the lobby
}// void LanGameOptionsMenuUpdate( WindowLayout * layout, void *userData)

//-------------------------------------------------------------------------------------------------
/** Lan Game Options menu input callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType LanGameOptionsMenuInput( GameWindow *window, UnsignedInt msg,
																			 WindowMsgData mData1, WindowMsgData mData2 )
{
	switch( msg ) 
	{

		// --------------------------------------------------------------------------------------------
		case GWM_CHAR:
		{
			UnsignedByte key = mData1;
			UnsignedByte state = mData2;
			if (LANbuttonPushed)
				break;

			switch( key )
			{
				// ----------------------------------------------------------------------------------------
				case KEY_ESC:
				{
					if ( presetPopover && !presetPopover->winIsHidden() )
					{
						if ( BitTest( state, KEY_STATE_UP ) )
							showLanPresets( FALSE );
						return MSG_HANDLED;
					}
					if ( LobbyRulesModalIsOpen() )
					{
						if ( BitTest( state, KEY_STATE_UP ) )
							LobbyRulesModalClose();
						return MSG_HANDLED;
					}
					// a touch room's open seat sheet closes first (the phone's Back is Escape)
					if( LobbySeatSheetEscape( BitTest( state, KEY_STATE_UP ) ) )
						return MSG_HANDLED;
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
		break;

		// the wheel over the seats, a click on their strips or track, the track's thumb dragged
		case GWM_WHEEL_UP:
		case GWM_WHEEL_DOWN:
		case GWM_LEFT_DOWN:
		case GWM_LEFT_DRAG:
		case GWM_LEFT_UP:
			if ( LobbyRoomInput( msg, mData1 ) )
				return MSG_HANDLED;
			break;
	}  // end switch( msg )
	return MSG_IGNORED;
}//WindowMsgHandledType LanGameOptionsMenuInput( GameWindow *window, UnsignedInt msg,


//-------------------------------------------------------------------------------------------------
/** Lan Game Options menu window system callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType LanGameOptionsMenuSystem( GameWindow *window, UnsignedInt msg, 
														 WindowMsgData mData1, WindowMsgData mData2 )
{
	UnicodeString txtInput;
	switch( msg )
	{
		//-------------------------------------------------------------------------------------------------	
		case GWM_CREATE:
			{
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
				// a row being filled for the seat it now shows selects its own entries; none of that is a pick
				if (LANbuttonPushed || s_lanBinding)
					break;
				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();
				LANGameInfo *myGame = TheLAN->GetMyGame();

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
        else if ( HandleAIPersonaSelection( myGame, comboBoxAIPersona, comboBoxAIPersonaID, (NameKeyType)controlID ) )
        {
          if (!s_isIniting)
          {
            myGame->resetAccepted();
            TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
            lanUpdateSlotList();
          }
        }
        else if ( Int handicap = HandleHandicapSelection( myGame, comboBoxHandicap, comboBoxHandicapID, (NameKeyType)controlID ) )
        {
          handleHandicapSelection( handicap );
        }
        else
        {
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
					  else if( controlID == comboBoxPlayerID[i] && myGame->amIHost() )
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
							  if( myGame->getLANSlot(i)->getState() == SLOT_PLAYER )
							  {
								  UnicodeString name = myGame->getPlayerName(i);
								  SlotApplyPick(myGame->getLANSlot(i), pick);
								  myGame->resetAccepted();
								  TheLAN->OnPlayerLeave(name);
							  }
							  else if( SlotPickOf(myGame->getLANSlot(i)) != pick )
							  {
								  Bool wasAI = (myGame->getLANSlot(i)->isAI());
								  SlotApplyPick(myGame->getLANSlot(i), pick);
								  Bool isAI = (myGame->getLANSlot(i)->isAI());
								  if (wasAI || isAI)
									  myGame->resetAccepted();
								  if (wasAI ^ isAI)
									  PopulatePlayerTemplateComboBox(i, comboBoxPlayerTemplate, myGame, wasAI && !s_directStrike);
								  if (!s_isIniting)
								  {
									  TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
									  lanUpdateSlotList();
								  }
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
				if (LANbuttonPushed)
					break;
				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();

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
					showLanPresets( controlID == buttonPresetsID && presetPopover->winIsHidden() && lanPresetsAllowed() );
					break;
				}

				if ( controlID == buttonBackID )
				{
					if( mapSelectLayout )
						{
							mapSelectLayout->destroyWindows();
							mapSelectLayout->deleteInstance();
							mapSelectLayout = NULL;
						}
					TheLAN->RequestGameLeave();
					//TheShell->pop();

				} //if ( controlID == buttonBack )				
				else if ( controlID == buttonEmoteID )
				{
					// read the user's input
					txtInput.set(GadgetTextEntryGetText( textEntryChat ));
					// Clear the text entry line
					GadgetTextEntrySetText(textEntryChat, UnicodeString::TheEmptyString);
					// Clean up the text (remove leading/trailing chars, etc)
					txtInput.trim();
					// Echo the user's input to the chat window
					// the button is SEND beside the line now, so it sends what Enter would, as online's does
					if (!txtInput.isEmpty())
						TheLAN->RequestChat(txtInput, LANAPIInterface::LANCHAT_NORMAL);
				} //if ( controlID == buttonEmote )
				else if ( controlID == buttonSelectMapID )
				{
					//buttonBack->winEnable( false );
				
					mapSelectLayout = TheWindowManager->winCreateLayout( AsciiString( "Menus/LanMapSelectMenu.wnd" ) );
					mapSelectLayout->runInit();
					mapSelectLayout->hide( FALSE );
					mapSelectLayout->bringForward();

				}
				else if ( controlID == buttonStartID )
				{
					if (TheLAN->AmIHost())
					{
						StartPressed();
						//TheLAN->RequestGameStart();
					}
					else
					{
						//I'm the Client... send an accept message to the host.
						TheLAN->RequestAccept();

						// Disable the accept button.  The host may have closed the game with this screen still fading out
						if (TheLAN->GetMyGame() != NULL)
							EnableAcceptControls(TRUE, TheLAN->GetMyGame(), comboBoxPlayer, comboBoxColor, comboBoxPlayerTemplate,
								comboBoxTeam, buttonAccept, buttonStart, buttonMapStartPosition);

					}
				}
				else
				{
					for (Int i = 0; i < MAX_SLOTS; i++)
					{
						if (controlID == buttonMapStartPositionID[i])
						{
							LANGameInfo *game = TheLAN->GetMyGame();
							if (!game)
								break;	// the room is already gone: a click that landed as it closed
							if (IsDirectStrikeMap(game->getMap()))
							{
								// a Direct Strike seat: this spot, an open seat's row or a team's head (GUIUtil.cpp's dsMoveTo)
								handleStartPositionSelection(game->getLocalSlotNum(), i);
								break;
							}
							Int playerIdxInPos = -1;
							for (Int j=0; j<MAX_SLOTS; ++j)
							{
								LANGameSlot *slot = game->getLANSlot(j);
								if (slot && slot->getStartPos() == i)
								{
									playerIdxInPos = j;
									break;
								}
							}
							if (playerIdxInPos >= 0)
							{
								LANGameSlot *slot = game->getLANSlot(playerIdxInPos);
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
			if (LANbuttonPushed)
				break;

			GameWindow *control = (GameWindow *)mData1;
			Int controlID = control->winGetWindowId();
			for (Int i = 0; i < MAX_SLOTS; i++)
			{
				if (controlID == buttonMapStartPositionID[i])
				{
					LANGameInfo *game = TheLAN->GetMyGame();
					if (!game)
						break;	// the room is already gone
					Int playerIdxInPos = -1;
					for (Int j=0; j<MAX_SLOTS; ++j)
					{
						LANGameSlot *slot = game->getLANSlot(j);
						if (slot && slot->getStartPos() == i)
						{
							playerIdxInPos = j;
							break;
						}
					}
					if (playerIdxInPos >= 0)
					{
						LANGameSlot *slot = game->getLANSlot(playerIdxInPos);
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
				lanApplyPreset( (Int)(intptr_t)GadgetListBoxGetItemData( presetList, (Int)mData2 ) );
			break;
		}
		//-------------------------------------------------------------------------------------------------
		case GEM_EDIT_DONE:
			{
				if (LANbuttonPushed)
					break;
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
						TheLAN->RequestChat(txtInput, LANAPIInterface::LANCHAT_NORMAL);

				}// if ( controlID == textEntryChatID )
				break;
			}
		//-------------------------------------------------------------------------------------------------
		default:
			return MSG_IGNORED;
	}//Switch
	return MSG_HANDLED;
}//WindowMsgHandledType LanGameOptionsMenuSystem( GameWindow *window, UnsignedInt msg, 

//-------------------------------------------------------------------------------------------------
/** Utility FUnction used as a bridge from other windows to this one */
//-------------------------------------------------------------------------------------------------
void PostToLanGameOptions( PostToLanGameType post )
{
	if (post >= POST_TO_LAN_GAME_TYPE_COUNT)
		return;
	LanPositionStartSpots();
	switch (post)
	{
			//-------------------------------------------------------------------------------------------------
		case SEND_GAME_OPTS:
		{
			LANGameInfo *game = TheLAN->GetMyGame();
			game->resetAccepted();			
			updateGameOptions();		
			lanUpdateSlotList();
			
			//buttonBack->winEnable( true );
			
			// a Direct Strike seat is its start, so the starts stay: clearing them here put every player who
			// had changed seats back on his own slot's seat the moment the room sent the move out
			if (!s_directStrike)
			{
				for(Int i = 0; i < MAX_SLOTS; ++i)
				{
					game->getSlot(i)->setStartPos(-1);
				}
			}
			// an Apocalypse room's seats stand on starts 1..n; without this the host's room put them back
			// every frame and sent the options again each time; a Direct Strike room's seats go under the
			// mode's rules (FitDirectStrikeRoom) before the string goes out too
			if (s_apocalypse)
				FitApocalypseRoom(game);
			else if (s_directStrike)
				FitDirectStrikeRoom(game);
			else if (s_aod)
				FitAodRoom(game);		// the same: lane n is start n's
			else if (s_koth)
				FitKothRoom(game);

			TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
			break;
		}		//-------------------------------------------------------------------------------------------------
		case MAP_BACK:
		{
				//buttonBack->winEnable( true );
		}
		default:
			return;
	}
}

//-------------------------------------------------------------------------------------------------
/* -control's lan verbs: the LAN lobby and this room worked from the socket (ControlServer.cpp hands the
	 line over).  Every action is one of the screens' own controls pressed the way a click presses it (a
	 combo box's selection, a check box, a button's GBM_SELECTED to its owner) or the very call a control's
	 handler makes, so the room keeps every rule it has: a greyed control is refused, a joiner's pick is a
	 request the host may turn down, the map goes out with its transfer, and Start makes its own checks. */
//-------------------------------------------------------------------------------------------------
extern Bool LanLobby_isUp( void );
extern void LanLobby_host( void );
extern void LanLobby_setName( const UnicodeString &name );
extern void LanLobby_back( void );
extern UnicodeString TheLanJoinRefusal;

static AsciiString s_controlHostMap;	///< lan host's map, put on the room once it is up (LanControl_update)
static const Int LAN_CONTROL_CHAT_LINES = 6;	///< the room's last chat lines in a status, where Start says why not

static void lanJson( std::string &out, const char *text )
{
	out += '"';
	for (const unsigned char *at = (const unsigned char *)text; *at; ++at)
	{
		if (*at == '"' || *at == '\\')
		{
			out += '\\';
			out += (char)*at;
		}
		else if (*at < 0x20 || *at >= 0x7f)
		{
			char escaped[ 8 ];
			sprintf( escaped, "\\u%04x", (UnsignedInt)*at );
			out += escaped;
		}
		else
			out += (char)*at;
	}
	out += '"';
}

static void lanJson( std::string &out, const UnicodeString &text )
{
	out += '"';
	for (const WideChar *at = text.str(); at && *at; ++at)
	{
		const UnsignedInt c = (UnsignedInt)*at;
		if (c == '"' || c == '\\')
		{
			out += '\\';
			out += (char)c;
		}
		else if (c < 0x20 || c >= 0x7f)
		{
			char escaped[ 8 ];
			sprintf( escaped, "\\u%04x", c & 0xffff );
			out += escaped;
		}
		else
			out += (char)c;
	}
	out += '"';
}

static void lanMember( std::string &out, const char *name, Int value )
{
	char piece[ 64 ];
	sprintf( piece, ",\"%s\":%d", name, value );
	out += piece;
}

/// the fourth argument only parts this from the number above, which a Bool would otherwise convert to
static void lanMember( std::string &out, const char *name, Bool value, Bool )
{
	out += ",\"";
	out += name;
	out += value ? "\":true" : "\":false";
}

static Bool lanRefuse( std::string *out, const AsciiString &why )
{
	*out = "\"error\":";
	lanJson( *out, why.str() );
	return FALSE;
}

static Bool lanRoomIsUp( void )
{
	return parentLanGameOptions != NULL && !LANisShuttingDown && !LANbuttonPushed && TheLAN != NULL
		&& TheLAN->GetMyGame() != NULL && !TheLAN->GetMyGame()->isGameInProgress();
}

static Bool lanMatchIsUp( void )
{
	return TheGameLogic != NULL && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame();
}

/// a button pressed: its owner hears GBM_SELECTED, as from the mouse
static void lanClick( GameWindow *button )
{
	TheWindowManager->winSendSystemMsg( button->winGetOwner(), GBM_SELECTED, (WindowMsgData)button, button->winGetWindowId() );
}

static Bool lanControlLive( GameWindow *control, const char *what, AsciiString *why )
{
	if (control == NULL || control->winIsHidden())
	{
		why->format( "this room has no %s control", what );
		return FALSE;
	}
	if (!control->winGetEnabled())
	{
		why->format( "the %s control is greyed for this seat", what );
		return FALSE;
	}
	return TRUE;
}

/// the entry of a combo box whose item is that value, picked as a click picks it (GCM_SELECTED to the room)
static Bool lanPick( GameWindow *combo, Int value, const char *what, AsciiString *why )
{
	if (!lanControlLive( combo, what, why ))
		return FALSE;
	const Int count = GadgetComboBoxGetLength( combo );
	for (Int i = 0; i < count; ++i)
	{
		if ((Int)(intptr_t)GadgetComboBoxGetItemData( combo, i ) == value)
		{
			GadgetComboBoxSetSelectedPos( combo, i );
			return TRUE;
		}
	}
	why->format( "the %s list does not offer %d here (taken by another seat, or not in this room)", what, value );
	return FALSE;
}

/// random, observer, a template's name with or without its Faction, or its index
Bool ControlServer_readArmy( const AsciiString &word, Int *index )
{
	if (word.compareNoCase( "random" ) == 0)
	{
		*index = PLAYERTEMPLATE_RANDOM;
		return TRUE;
	}
	if (word.compareNoCase( "observer" ) == 0)
	{
		*index = PLAYERTEMPLATE_OBSERVER;
		return TRUE;
	}
	if (!word.isEmpty() && strspn( word.str(), "0123456789" ) == (size_t)word.getLength())
	{
		*index = atoi( word.str() );
		return TRUE;
	}
	for (Int i = 0; i < ThePlayerTemplateStore->getPlayerTemplateCount(); ++i)
	{
		const PlayerTemplate *pt = ThePlayerTemplateStore->getNthPlayerTemplate( i );
		if (pt == NULL)
			continue;
		const AsciiString name = pt->getName();
		if (name.compareNoCase( word ) == 0 || (name.startsWithNoCase( "Faction" ) && word.compareNoCase( name.str() + 7 ) == 0))
		{
			*index = i;
			return TRUE;
		}
	}
	return FALSE;
}

static AsciiString lanSideName( Int index )
{
	if (index == PLAYERTEMPLATE_RANDOM)
		return AsciiString( "random" );
	if (index == PLAYERTEMPLATE_OBSERVER)
		return AsciiString( "observer" );
	const PlayerTemplate *pt = index >= 0 ? ThePlayerTemplateStore->getNthPlayerTemplate( index ) : NULL;
	return pt ? pt->getName() : AsciiString( "unknown" );
}

/// a number, or the word that stands for -1 in that list
Bool ControlServer_readNumber( const AsciiString &word, const char *minusOne, Int *value )
{
	if (word.compareNoCase( minusOne ) == 0)
	{
		*value = -1;
		return TRUE;
	}
	const char *at = word.str();
	if (*at == '-')
		++at;
	if (*at == 0 || strspn( at, "0123456789" ) != strlen( at ))
		return FALSE;
	*value = atoi( word.str() );
	return TRUE;
}

/// a multiplayer map in the cache: its path ("Maps\Golden Oasis\Golden Oasis.map"), its folder's name or its display name
Bool ControlServer_findMap( const AsciiString &asked, AsciiString *key, AsciiString *why )
{
	TheMapCache->updateCache();
	AsciiString lower = asked;
	lower.toLower();
	AsciiString folder;
	folder.format( "\\%s\\%s.map", lower.str(), lower.str() );
	UnicodeString display;
	display.translate( asked );
	for (MapCache::iterator it = TheMapCache->begin(); it != TheMapCache->end(); ++it)
	{
		if (it->first != lower && !it->first.endsWithNoCase( folder.str() ) && it->second.m_displayName.compareNoCase( display ) != 0)
			continue;
		if (!it->second.m_isMultiplayer)
		{
			why->format( "%s is not a multiplayer map", asked.str() );
			return FALSE;
		}
		*key = it->first;
		return TRUE;
	}
	why->format( "no map %s in the map list (a path, a folder name or the map's own name)", asked.str() );
	return FALSE;
}

/// Select Map's OK for that map (LanMapSelectMenu.cpp), the host's alone
static Bool lanSetMap( const AsciiString &asked, AsciiString *why )
{
	LANGameInfo *game = TheLAN->GetMyGame();
	if (!game->amIHost())
	{
		why->set( "only the host picks the map" );
		return FALSE;
	}
	if (!lanControlLive( buttonSelectMap, "Select Map", why ))
		return FALSE;
	if (mapSelectLayout != NULL)
	{
		why->set( "the map list is open on the screen" );
		return FALSE;
	}
	AsciiString key;
	if (!ControlServer_findMap( asked, &key, why ))
		return FALSE;
	game->setMap( key );
	std::map<AsciiString, MapMetaData>::iterator it = TheMapCache->find( key );
	if (it != TheMapCache->end())
	{
		game->getSlot( 0 )->setMapAvailability( true );
		game->setMapCRC( it->second.m_CRC );
		game->setMapSize( it->second.m_filesize );
		game->resetStartSpots();
		game->adjustSlotsForMap();
	}
	PostToLanGameOptions( SEND_GAME_OPTS );
	DEBUG_LOG(("CONTROL: lan map %s\n", key.str()));
	return TRUE;
}

/// a room's map, options and seats, as lan status and online status (OnlineControl.cpp) both answer
void LanControl_appendRoom( std::string &out, GameInfo *game )
{
	lanMember( out, "localSlot", game->getLocalSlotNum() );
	out += ",\"map\":";
	lanJson( out, game->getMap().str() );
	const MapMetaData *md = TheMapCache->findMap( game->getMap() );
	lanMember( out, "mapPlayers", md ? md->m_numPlayers : 0 );
	lanMember( out, "speed", game->getGameSpeedPercent() );
	lanMember( out, "cash", (Int)game->getStartingCash().countMoney() );
	lanMember( out, "unitlimit", game->getUnitLimit() );
	lanMember( out, "prorules", game->getProRules(), TRUE );
	lanMember( out, "daynight", game->getDayNight(), TRUE );
	lanMember( out, "regrow", game->getSupplyRegrow(), TRUE );
	lanMember( out, "extremeai", game->getExtremeAI(), TRUE );
	lanMember( out, "fearlessai", game->getFearlessAI(), TRUE );
	lanMember( out, "captain", game->getCaptain(), TRUE );
	lanMember( out, "smallmap", game->getSmallMap(), TRUE );
	out += ",\"options\":";
	lanJson( out, GameInfoToAsciiString( game ).str() );
	out += ",\"slots\":[";
	Bool first = TRUE;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		// every seat of the 32, shown in the room's window or not
		const GameSlot *slot = game->getConstSlot( i );
		if (slot == NULL)
			continue;
		const char *state = "closed";
		switch (slot->getState())
		{
			case SLOT_OPEN: state = "open"; break;
			case SLOT_CLOSED: state = "closed"; break;
			case SLOT_EASY_AI: state = "easyAI"; break;
			case SLOT_MED_AI: state = "mediumAI"; break;
			case SLOT_BRUTAL_AI: state = "hardAI"; break;
			case SLOT_PLAYER: state = "player"; break;
			case SLOT_TAKEOVER: state = "takeover"; break;
		}
		char piece[ 64 ];
		sprintf( piece, "%s{\"slot\":%d,\"state\":\"%s\",\"name\":", first ? "" : ",", i, state );
		out += piece;
		lanJson( out, slot->getName() );
		out += ",\"side\":";
		lanJson( out, lanSideName( slot->getPlayerTemplate() ).str() );
		lanMember( out, "color", slot->getColor() );
		lanMember( out, "team", slot->getTeamNumber() );
		lanMember( out, "spot", slot->getStartPos() );
		lanMember( out, "ready", slot->isAccepted(), TRUE );
		lanMember( out, "hasMap", slot->hasMap(), TRUE );
		lanMember( out, "local", i == game->getLocalSlotNum(), TRUE );
		out += "}";
		first = FALSE;
	}
	out += "]";
}

static void lanRoomStatus( std::string &out )
{
	LANGameInfo *game = TheLAN->GetMyGame();
	out += ",\"room\":{\"name\":";
	lanJson( out, game->getName() );
	lanMember( out, "host", game->amIHost(), TRUE );
	LanControl_appendRoom( out, game );
	lanMember( out, "startEnabled", buttonStart != NULL && buttonStart->winGetEnabled(), TRUE );
	out += ",\"chat\":[";
	const Int lines = listboxChatWindowLanGame ? GadgetListBoxGetNumEntries( listboxChatWindowLanGame ) : 0;
	const Int firstLine = lines > LAN_CONTROL_CHAT_LINES ? lines - LAN_CONTROL_CHAT_LINES : 0;
	for (Int row = firstLine; row < lines; ++row)
	{
		if (row > firstLine)
			out += ",";
		lanJson( out, GadgetListBoxGetText( listboxChatWindowLanGame, row, 0 ) );
	}
	out += "]}";
}

static void lanStatus( std::string &out )
{
	const char *screen = "shell";
	if (lanMatchIsUp())
		screen = "game";
	else if (lanRoomIsUp())
		screen = "room";
	else if (LanLobby_isUp())
		screen = "lobby";
	out += "\"screen\":\"";
	out += screen;
	out += "\"";
	if (TheLAN != NULL)
	{
		out += ",\"name\":";
		lanJson( out, TheLAN->GetMyName() );
		const UnsignedInt ip = TheLAN->GetLocalIP();
		char piece[ 64 ];
		sprintf( piece, ",\"ip\":\"%u.%u.%u.%u\"", ip >> 24, (ip >> 16) & 0xff, (ip >> 8) & 0xff, ip & 0xff );
		out += piece;
	}
	if (!TheLanJoinRefusal.isEmpty())
	{
		out += ",\"joinRefused\":";
		lanJson( out, TheLanJoinRefusal );
	}
	if (lanMatchIsUp())
	{
		const Player *local = ThePlayerList ? ThePlayerList->getLocalPlayer() : NULL;
		lanMember( out, "frame", (Int)TheGameLogic->getFrame() );
		lanMember( out, "lanMatch", TheGameLogic->isInLanGame(), TRUE );
		lanMember( out, "localSlot", local ? ThePlayerList->getSlotIndex( local->getPlayerIndex() ) : -1 );
	}
	else if (lanRoomIsUp())
		lanRoomStatus( out );
}

static void lanList( std::string &out )
{
	out += "\"games\":[";
	Bool first = TRUE;
	for (LANGameInfo *game = TheLAN->LookupGameByListOffset( 0 ); game; game = game->getNext())
	{
		if (!first)
			out += ",";
		out += "{\"name\":";
		lanJson( out, game->getName() );
		out += ",\"hostName\":";
		lanJson( out, game->getPlayerName( 0 ) );
		const UnsignedInt ip = game->getIP( 0 );
		char piece[ 64 ];
		sprintf( piece, ",\"host\":\"%u.%u.%u.%u\"", ip >> 24, (ip >> 16) & 0xff, (ip >> 8) & 0xff, ip & 0xff );
		out += piece;
		out += ",\"map\":";
		lanJson( out, game->getMap().str() );
		lanMember( out, "players", game->getNumPlayers() );
		lanMember( out, "inProgress", game->isGameInProgress(), TRUE );
		out += "}";
		first = FALSE;
	}
	out += "]";
}

/** lan <verb> ...: TRUE with the reply's members in out, FALSE with "error" there. */
Bool LanControl_command( const char *args, std::string *out )
{
	AsciiString rest( args );
	rest.trim();
	AsciiString verb;
	rest.nextToken( &verb, " " );
	rest.trim();
	AsciiString why;
	out->clear();

	if (verb.isEmpty() || verb == "status")
	{
		lanStatus( *out );
		return TRUE;
	}
	if (lanMatchIsUp())
		return lanRefuse( out, AsciiString( "a match is running: the lobby is shut until it ends (leave quits it)" ) );

	if (verb == "say")
	{
		if (!LanLobby_isUp() && !lanRoomIsUp())
			return lanRefuse( out, AsciiString( "not in the LAN lobby or a room" ) );
		if (rest.isEmpty())
			return lanRefuse( out, AsciiString( "lan say <words>" ) );
		TheLAN->RequestChat( UnicodeString( MultiByteToWideCharSingleLine( rest.str() ).c_str() ), LANAPIInterface::LANCHAT_NORMAL );
		*out = "\"sent\":true";
		return TRUE;
	}

	if (verb == "lobby")
	{
		WindowLayout *top = TheShell ? TheShell->top() : NULL;
		AsciiString name = top ? top->getFilename() : AsciiString::TheEmptyString;
		name.toLower();
		if (LanLobby_isUp() || lanRoomIsUp())
			return lanRefuse( out, AsciiString( "the LAN screens are already up" ) );
		if (strstr( name.str(), "mainmenu.wnd" ) == NULL)
			return lanRefuse( out, AsciiString( "the LAN lobby opens from the main menu" ) );
		TheShell->push( AsciiString( "Menus/LanLobbyMenu.wnd" ) );
		*out = "\"opening\":true";
		return TRUE;
	}

	if (verb == "name" || verb == "host" || verb == "join" || verb == "list")
	{
		if (!LanLobby_isUp())
			return lanRefuse( out, AsciiString( "not in the LAN lobby (lan lobby opens it from the main menu)" ) );
		if (verb == "list")
		{
			lanList( *out );
			return TRUE;
		}
		AsciiString word;
		if (verb == "join")
			word = rest;
		else
		{
			rest.nextToken( &word, " " );
			rest.trim();
		}
		if (verb == "join")
		{
			// a room's own name is an id; the list shows it by its host, so either finds it
			UnicodeString wanted;
			wanted.translate( word );
			LANGameInfo *game = NULL;
			for (LANGameInfo *listed = TheLAN->LookupGameByListOffset( 0 ); listed && !word.isEmpty() && game == NULL; listed = listed->getNext())
			{
				if (listed->getName().compareNoCase( wanted ) == 0 || listed->getPlayerName( 0 ).compareNoCase( wanted ) == 0)
					game = listed;
			}
			if (game == NULL)
			{
				why.format( "no game named '%s' on the network (lan list names them)", word.str() );
				return lanRefuse( out, why );
			}
			if (game->isGameInProgress())
				return lanRefuse( out, AsciiString( "that game is already playing" ) );
			TheLanJoinRefusal.clear();
			TheLAN->RequestGameJoin( game );
			DEBUG_LOG(("CONTROL: lan join %s\n", word.str()));
			*out = "\"joining\":true";
			return TRUE;
		}
		if (!word.isEmpty())
		{
			UnicodeString name;
			name.translate( word );
			LanLobby_setName( name );
		}
		if (verb == "name")
		{
			if (word.isEmpty())
				return lanRefuse( out, AsciiString( "lan name <name>" ) );
			*out = "\"name\":";
			lanJson( *out, TheLAN->GetMyName() );
			return TRUE;
		}
		AsciiString mapKey;
		if (!rest.isEmpty() && !ControlServer_findMap( rest, &mapKey, &why ))
			return lanRefuse( out, why );
		s_controlHostMap = mapKey;
		LanLobby_host();
		AsciiString hostName;
		hostName.translate( TheLAN->GetMyName() );
		DEBUG_LOG(("CONTROL: lan host as %s%s%s\n", hostName.str(), mapKey.isEmpty() ? "" : " on ", mapKey.str()));
		*out = "\"hosting\":true,\"name\":";
		lanJson( *out, TheLAN->GetMyName() );
		return TRUE;
	}

	if (verb == "leave")
	{
		if (lanRoomIsUp())
		{
			if (!lanControlLive( buttonBack, "Back", &why ))
				return lanRefuse( out, why );
			s_controlHostMap.clear();
			lanClick( buttonBack );
			*out = "\"left\":\"room\"";
			return TRUE;
		}
		if (LanLobby_isUp())
		{
			LanLobby_back();
			*out = "\"left\":\"lobby\"";
			return TRUE;
		}
		return lanRefuse( out, AsciiString( "neither in the LAN lobby nor in a room" ) );
	}

	if (!lanRoomIsUp())
		return lanRefuse( out, AsciiString( "not in a LAN room (lan host or lan join first)" ) );
	LANGameInfo *game = TheLAN->GetMyGame();
	const Int local = game->getLocalSlotNum();
	if (local < 0)
		return lanRefuse( out, AsciiString( "this player has no seat in the room" ) );

	if (verb == "side" || verb == "color" || verb == "team" || verb == "spot")
	{
		Int value = 0;
		Bool parsed = FALSE;
		if (verb == "side")
			parsed = ControlServer_readArmy( rest, &value );
		else
			parsed = ControlServer_readNumber( rest, verb == "team" ? "none" : "random", &value );
		if (!parsed)
		{
			why.format( "lan %s does not know '%s'", verb.str(), rest.str() );
			return lanRefuse( out, why );
		}
		Bool done = FALSE;
		if (verb == "side")
			done = lanPick( comboBoxPlayerTemplate[ local ], value, "side", &why );
		else if (verb == "color")
			done = lanPick( comboBoxColor[ local ], value, "color", &why );
		else if (verb == "team")
			done = lanPick( comboBoxTeam[ local ], value, "team", &why );
		else
		{
			const MapMetaData *md = TheMapCache->findMap( game->getMap() );
			if (value < -1 || value >= (md ? md->m_numPlayers : 0) || value >= MAX_SLOTS)
				why.format( "the map has no start spot %d", value );
			else if (value >= 0 && !lanControlLive( buttonMapStartPosition[ value ], "start spot", &why ))
				;
			else if (!lanControlLive( comboBoxPlayerTemplate[ local ], "seat", &why ))
				;
			else
			{
				handleStartPositionSelection( local, value );
				done = TRUE;
			}
		}
		if (!done)
			return lanRefuse( out, why );
		DEBUG_LOG(("CONTROL: lan %s %d for slot %d\n", verb.str(), value, local));
		// the host's own pick is in the room now; a joiner's is a request the host answers in the next options
		*out = game->amIHost() ? "\"set\":true" : "\"requested\":true";
		lanMember( *out, "value", value );
		return TRUE;
	}

	if (verb == "ready")
	{
		if (game->amIHost())
			return lanRefuse( out, AsciiString( "the host is ready by starting: lan start" ) );
		if (!lanControlLive( buttonStart, "Accept", &why ))
			return lanRefuse( out, why );
		lanClick( buttonStart );
		DEBUG_LOG(("CONTROL: lan ready, slot %d\n", local));
		*out = "\"ready\":true";
		return TRUE;
	}

	if (verb == "map")
	{
		if (!lanSetMap( rest, &why ))
			return lanRefuse( out, why );
		*out = "\"map\":";
		lanJson( *out, game->getMap().str() );
		return TRUE;
	}

	if (verb == "option")
	{
		if (!game->amIHost())
			return lanRefuse( out, AsciiString( "only the host sets the room's options" ) );
		AsciiString key;
		rest.nextToken( &key, " " );
		rest.trim();
		Int value = 0;
		if (rest.compareNoCase( "on" ) == 0 || rest.compareNoCase( "yes" ) == 0 || rest.compareNoCase( "auto" ) == 0)
			value = UNIT_LIMIT_AUTO;
		else if (rest.compareNoCase( "off" ) == 0 || rest.compareNoCase( "no" ) == 0)
			value = UNIT_LIMIT_OFF;
		else if (!ControlServer_readNumber( rest, "none", &value ))
		{
			why.format( "lan option %s wants a number or on/off, not '%s'", key.str(), rest.str() );
			return lanRefuse( out, why );
		}
		GameWindow *box = NULL;
		if (key == "prorules")
			box = checkBoxProRules;
		else if (key == "daynight")
			box = checkBoxDayNight;
		else if (key == "regrow")
			box = checkBoxSupplyRegrow;
		else if (key == "extremeai")
			box = checkBoxExtremeAI;
		else if (key == "fearlessai")
			box = checkBoxFearlessAI;
		Bool done = FALSE;
		if (box != NULL)
		{
			done = lanControlLive( box, key.str(), &why );
			if (done && GadgetCheckBoxIsChecked( box ) != (value != 0))
				GadgetCheckBoxSetChecked( box, value != 0 );
		}
		else if (key == "captain")
		{
			// One Flag is the room's mode, picked at Create Game; the host's socket stands in for that pick
			done = game->amIHost();
			if (done)
				setOneFlag( value != 0 );
			else
				why = "only the host picks One Flag";
		}
		else if (key == "smallmap")
		{
			// Nomad is the room's mode too, picked at Create Game
			done = game->amIHost();
			if (done)
				setNomad( value != 0 );
			else
				why = "only the host picks Nomad";
		}
		else if (key == "unitlimit")
			done = lanPick( comboBoxUnitLimit, value, "unit limit", &why );
		else if (key == "speed")
			done = lanPick( comboBoxGameSpeed, value, "game speed", &why );
		else if (key == "cash")
			done = lanPick( comboBoxStartingCash, value, "starting cash", &why );
		else
			why.format( "lan option knows speed, cash, unitlimit, prorules, daynight, regrow, extremeai, fearlessai, captain and smallmap, not '%s'", key.str() );
		if (!done)
			return lanRefuse( out, why );
		DEBUG_LOG(("CONTROL: lan option %s %d\n", key.str(), value));
		*out = "\"set\":true,\"options\":";
		lanJson( *out, GameInfoToAsciiString( game ).str() );
		return TRUE;
	}

	if (verb == "preset")
	{
		// the Presets list's pick: its label's tail (LastStand, 16v16, FFA32) or its place in the list
		Int preset = -1;
		for (Int i = 0; i < LobbyPresetCount() && preset < 0 && !rest.isEmpty(); ++i)
		{
			AsciiString label( LobbyPresetAt( i ).label );
			label.toLower();
			AsciiString wanted( "gui:skirmishpreset" );
			wanted.concat( rest );
			wanted.toLower();
			if (label == wanted)
				preset = i;
		}
		if (preset < 0 && !ControlServer_readNumber( rest, "none", &preset ))
			preset = -1;
		if (preset < 0 || preset >= LobbyPresetCount())
		{
			why.format( "lan preset knows a preset's name (LastStand, 16v16, FFA32) or its place 0 to %d, not '%s'",
				LobbyPresetCount() - 1, rest.str() );
			return lanRefuse( out, why );
		}
		if (!lanPresetsAllowed())
			return lanRefuse( out, AsciiString( "only the host of a room no mode fixes the seats of takes a preset" ) );
		if (!lanApplyPreset( preset ))
			return lanRefuse( out, AsciiString( "the preset has fewer places than players in the room" ) );
		DEBUG_LOG(("CONTROL: lan preset %s\n", LobbyPresetAt( preset ).label));
		*out = "\"set\":true,\"options\":";
		lanJson( *out, GameInfoToAsciiString( game ).str() );
		return TRUE;
	}

	if (verb == "start")
	{
		if (!game->amIHost())
			return lanRefuse( out, AsciiString( "only the host starts the game (lan ready accepts)" ) );
		if (!lanControlLive( buttonStart, "Start", &why ))
			return lanRefuse( out, why );
		lanClick( buttonStart );
		// a start under way has greyed the button (LANEnableStartButton) or begun the match (OnGameStart)
		const Bool started = TheNetwork != NULL || !lanRoomIsUp() || (buttonStart != NULL && !buttonStart->winGetEnabled());
		DEBUG_LOG(("CONTROL: lan start %s\n", started ? "under way" : "refused by the room"));
		if (!started)
		{
			// the room said why in its chat (too many players, not everyone accepted, a map missing)
			*out = "\"error\":\"the room did not start; its chat says why\"";
			if (lanRoomIsUp())
				lanRoomStatus( *out );
			return FALSE;
		}
		*out = "\"starting\":true";
		return TRUE;
	}

	why.format( "lan knows status, list, lobby, say, name, host, join, side, color, team, spot, ready, map, option, preset, start and leave, not '%s'", verb.str() );
	return lanRefuse( out, why );
}

/** Once a pass from ControlServer_poll: lan host's map goes on the room it asked for once that is up. */
void LanControl_update( void )
{
	if (s_controlHostMap.isEmpty() || !lanRoomIsUp() || !TheLAN->AmIHost())
		return;
	const AsciiString map = s_controlHostMap;
	s_controlHostMap.clear();
	AsciiString why;
	if (!lanSetMap( map, &why ))
		DEBUG_LOG(("CONTROL: lan host's map %s refused: %s\n", map.str(), why.str()));
}

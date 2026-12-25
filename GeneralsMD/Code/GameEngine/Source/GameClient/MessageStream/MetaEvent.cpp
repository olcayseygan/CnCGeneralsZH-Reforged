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

// FILE: MetaEvent.cpp ////////////////////////////////////////////////////////////////////////////
// Created:    Colin Day, September 2001
// Desc:       Translating keystrokes into event command messages
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/INI.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"

#include "GameClient/Drawable.h"
#include "GameClient/Mouse.h"
#include "GameClient/GameClient.h"
#include "GameClient/InGameUI.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/ParticleSys.h"	// for ParticleSystemDebugDisplay
#include "GameClient/Shell.h"
#include "GameClient/WindowLayout.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/DebugDisplay.h"	// for AudioDebugDisplay
#include "GameClient/GameText.h"
#include "GameClient/HotKey.h"
#include "GameClient/HotkeyScheme.h"
#include "GameClient/MetaEvent.h"
#include "GameClient/DirectStrikeHud.h"
#include "Lib/Clock.h"

#include "GameLogic/GameLogic.h" // for TheGameLogic->getFrame()


#define dont_DUMP_ALL_KEYS_TO_LOG


#ifdef DUMP_ALL_KEYS_TO_LOG
#include "GameClient/Keyboard.h"
#endif

MetaMap *TheMetaMap = NULL;

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif


// DEFINES ////////////////////////////////////////////////////////////////////

// PRIVATE TYPES //////////////////////////////////////////////////////////////////////////////////

// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////

static const LookupListRec GameMessageMetaTypeNames[] = 
{
	{ "SAVE_VIEW1",																GameMessage::MSG_META_SAVE_VIEW1 },
	{ "SAVE_VIEW2",																GameMessage::MSG_META_SAVE_VIEW2 },
	{ "SAVE_VIEW3",																GameMessage::MSG_META_SAVE_VIEW3 },
	{ "SAVE_VIEW4",																GameMessage::MSG_META_SAVE_VIEW4 },
	{ "SAVE_VIEW5",																GameMessage::MSG_META_SAVE_VIEW5 },
	{ "SAVE_VIEW6",																GameMessage::MSG_META_SAVE_VIEW6 },
	{ "SAVE_VIEW7",																GameMessage::MSG_META_SAVE_VIEW7 },
	{ "SAVE_VIEW8",																GameMessage::MSG_META_SAVE_VIEW8 },
	{ "VIEW_VIEW1",																GameMessage::MSG_META_VIEW_VIEW1 },
	{ "VIEW_VIEW2",																GameMessage::MSG_META_VIEW_VIEW2 },
	{ "VIEW_VIEW3",																GameMessage::MSG_META_VIEW_VIEW3 },
	{ "VIEW_VIEW4",																GameMessage::MSG_META_VIEW_VIEW4 },
	{ "VIEW_VIEW5",																GameMessage::MSG_META_VIEW_VIEW5 },
	{ "VIEW_VIEW6",																GameMessage::MSG_META_VIEW_VIEW6 },
	{ "VIEW_VIEW7",																GameMessage::MSG_META_VIEW_VIEW7 },
	{ "VIEW_VIEW8",																GameMessage::MSG_META_VIEW_VIEW8 },
	{ "CREATE_TEAM0",															GameMessage::MSG_META_CREATE_TEAM0 },
	{ "CREATE_TEAM1",															GameMessage::MSG_META_CREATE_TEAM1 },
	{ "CREATE_TEAM2",															GameMessage::MSG_META_CREATE_TEAM2 },
	{ "CREATE_TEAM3",															GameMessage::MSG_META_CREATE_TEAM3 },
	{ "CREATE_TEAM4",															GameMessage::MSG_META_CREATE_TEAM4 },
	{ "CREATE_TEAM5",															GameMessage::MSG_META_CREATE_TEAM5 },
	{ "CREATE_TEAM6",															GameMessage::MSG_META_CREATE_TEAM6 },
	{ "CREATE_TEAM7",															GameMessage::MSG_META_CREATE_TEAM7 },
	{ "CREATE_TEAM8",															GameMessage::MSG_META_CREATE_TEAM8 },
	{ "CREATE_TEAM9",															GameMessage::MSG_META_CREATE_TEAM9 },
	{ "SELECT_TEAM0",															GameMessage::MSG_META_SELECT_TEAM0 },
	{ "SELECT_TEAM1",															GameMessage::MSG_META_SELECT_TEAM1 },
	{ "SELECT_TEAM2",															GameMessage::MSG_META_SELECT_TEAM2 },
	{ "SELECT_TEAM3",															GameMessage::MSG_META_SELECT_TEAM3 },
	{ "SELECT_TEAM4",															GameMessage::MSG_META_SELECT_TEAM4 },
	{ "SELECT_TEAM5",															GameMessage::MSG_META_SELECT_TEAM5 },
	{ "SELECT_TEAM6",															GameMessage::MSG_META_SELECT_TEAM6 },
	{ "SELECT_TEAM7",															GameMessage::MSG_META_SELECT_TEAM7 },
	{ "SELECT_TEAM8",															GameMessage::MSG_META_SELECT_TEAM8 },
	{ "SELECT_TEAM9",															GameMessage::MSG_META_SELECT_TEAM9 },
	{ "ADD_TEAM0",																GameMessage::MSG_META_ADD_TEAM0 },
	{ "ADD_TEAM1",																GameMessage::MSG_META_ADD_TEAM1 },
	{ "ADD_TEAM2",																GameMessage::MSG_META_ADD_TEAM2 },
	{ "ADD_TEAM3",																GameMessage::MSG_META_ADD_TEAM3 },
	{ "ADD_TEAM4",																GameMessage::MSG_META_ADD_TEAM4 },
	{ "ADD_TEAM5",																GameMessage::MSG_META_ADD_TEAM5 },
	{ "ADD_TEAM6",																GameMessage::MSG_META_ADD_TEAM6 },
	{ "ADD_TEAM7",																GameMessage::MSG_META_ADD_TEAM7 },
	{ "ADD_TEAM8",																GameMessage::MSG_META_ADD_TEAM8 },
	{ "ADD_TEAM9",																GameMessage::MSG_META_ADD_TEAM9 },
	{ "VIEW_TEAM0",																GameMessage::MSG_META_VIEW_TEAM0 },
	{ "VIEW_TEAM1",																GameMessage::MSG_META_VIEW_TEAM1 },
	{ "VIEW_TEAM2",																GameMessage::MSG_META_VIEW_TEAM2 },
	{ "VIEW_TEAM3",																GameMessage::MSG_META_VIEW_TEAM3 },
	{ "VIEW_TEAM4",																GameMessage::MSG_META_VIEW_TEAM4 },
	{ "VIEW_TEAM5",																GameMessage::MSG_META_VIEW_TEAM5 },
	{ "VIEW_TEAM6",																GameMessage::MSG_META_VIEW_TEAM6 },
	{ "VIEW_TEAM7",																GameMessage::MSG_META_VIEW_TEAM7 },
	{ "VIEW_TEAM8",																GameMessage::MSG_META_VIEW_TEAM8 },
	{ "VIEW_TEAM9",																GameMessage::MSG_META_VIEW_TEAM9 },
	{ "SELECT_MATCHING_UNITS",										GameMessage::MSG_META_SELECT_MATCHING_UNITS },
	{ "SELECT_NEXT_UNIT",													GameMessage::MSG_META_SELECT_NEXT_UNIT },
	{ "SELECT_PREV_UNIT",													GameMessage::MSG_META_SELECT_PREV_UNIT },
	{ "SELECT_NEXT_WORKER",												GameMessage::MSG_META_SELECT_NEXT_WORKER },
	{ "SELECT_PREV_WORKER",												GameMessage::MSG_META_SELECT_PREV_WORKER },
	{ "SELECT_NEXT_IDLE_WORKER",							GameMessage::MSG_META_SELECT_NEXT_IDLE_WORKER },
	{ "SELECT_NEXT_IDLE_UNIT",								GameMessage::MSG_META_SELECT_NEXT_IDLE_UNIT },
	{ "SELECT_NEXT_IDLE_AIRCRAFT",						GameMessage::MSG_META_SELECT_NEXT_IDLE_AIRCRAFT },
	{ "SELECT_NEXT_IDLE_VEHICLE",							GameMessage::MSG_META_SELECT_NEXT_IDLE_VEHICLE },
	{ "SELECT_NEXT_IDLE_INFANTRY",						GameMessage::MSG_META_SELECT_NEXT_IDLE_INFANTRY },
	{ "COMMAND_SLOT01",											GameMessage::MSG_META_COMMAND_SLOT01 },
	{ "COMMAND_SLOT02",											GameMessage::MSG_META_COMMAND_SLOT02 },
	{ "COMMAND_SLOT03",											GameMessage::MSG_META_COMMAND_SLOT03 },
	{ "COMMAND_SLOT04",											GameMessage::MSG_META_COMMAND_SLOT04 },
	{ "COMMAND_SLOT05",											GameMessage::MSG_META_COMMAND_SLOT05 },
	{ "COMMAND_SLOT06",											GameMessage::MSG_META_COMMAND_SLOT06 },
	{ "COMMAND_SLOT07",											GameMessage::MSG_META_COMMAND_SLOT07 },
	{ "COMMAND_SLOT08",											GameMessage::MSG_META_COMMAND_SLOT08 },
	{ "COMMAND_SLOT09",											GameMessage::MSG_META_COMMAND_SLOT09 },
	{ "COMMAND_SLOT10",											GameMessage::MSG_META_COMMAND_SLOT10 },
	{ "COMMAND_SLOT11",											GameMessage::MSG_META_COMMAND_SLOT11 },
	{ "COMMAND_SLOT12",											GameMessage::MSG_META_COMMAND_SLOT12 },
	{ "COMMAND_SLOT13",											GameMessage::MSG_META_COMMAND_SLOT13 },
	{ "COMMAND_SLOT14",											GameMessage::MSG_META_COMMAND_SLOT14 },
	{ "COMMAND_SLOT15",											GameMessage::MSG_META_COMMAND_SLOT15 },
	{ "COMMAND_SLOT16",											GameMessage::MSG_META_COMMAND_SLOT16 },
	{ "COMMAND_SLOT17",											GameMessage::MSG_META_COMMAND_SLOT17 },
	{ "COMMAND_SLOT18",											GameMessage::MSG_META_COMMAND_SLOT18 },
	{ "SHORTCUT_SLOT01",										GameMessage::MSG_META_SHORTCUT_SLOT01 },
	{ "SHORTCUT_SLOT02",										GameMessage::MSG_META_SHORTCUT_SLOT02 },
	{ "SHORTCUT_SLOT03",										GameMessage::MSG_META_SHORTCUT_SLOT03 },
	{ "SHORTCUT_SLOT04",										GameMessage::MSG_META_SHORTCUT_SLOT04 },
	{ "SHORTCUT_SLOT05",										GameMessage::MSG_META_SHORTCUT_SLOT05 },
	{ "SHORTCUT_SLOT06",										GameMessage::MSG_META_SHORTCUT_SLOT06 },
	{ "SHORTCUT_SLOT07",										GameMessage::MSG_META_SHORTCUT_SLOT07 },
	{ "SHORTCUT_SLOT08",										GameMessage::MSG_META_SHORTCUT_SLOT08 },
	{ "SHORTCUT_SLOT09",										GameMessage::MSG_META_SHORTCUT_SLOT09 },
	{ "SHORTCUT_SLOT10",										GameMessage::MSG_META_SHORTCUT_SLOT10 },
	{ "SHORTCUT_SLOT11",										GameMessage::MSG_META_SHORTCUT_SLOT11 },
	{ "SELECT_HERO",												      GameMessage::MSG_META_SELECT_HERO },
	{ "SELECT_ALL",																GameMessage::MSG_META_SELECT_ALL },
	{ "SELECT_ALL_AIRCRAFT",											GameMessage::MSG_META_SELECT_ALL_AIRCRAFT },
	{ "SELECT_ALL_MILITARY",           GameMessage::MSG_META_SELECT_ALL_MILITARY },
	{ "SELECT_ALL_VEHICLES",           GameMessage::MSG_META_SELECT_ALL_VEHICLES },
	{ "SELECT_ALL_BARRACKS",           GameMessage::MSG_META_SELECT_ALL_BARRACKS },
	{ "SELECT_ALL_WARFACTORIES",       GameMessage::MSG_META_SELECT_ALL_WARFACTORIES },
	{ "SELECT_ALL_AIRFIELDS",          GameMessage::MSG_META_SELECT_ALL_AIRFIELDS },
	{ "SELECT_ALL_IDLE_UNITS",         GameMessage::MSG_META_SELECT_ALL_IDLE_UNITS },
	{ "SELECT_ALL_IDLE_AIRCRAFT",      GameMessage::MSG_META_SELECT_ALL_IDLE_AIRCRAFT },
	{ "SELECT_ALL_IDLE_VEHICLES",      GameMessage::MSG_META_SELECT_ALL_IDLE_VEHICLES },
	{ "VIEW_COMMAND_CENTER",											GameMessage::MSG_META_VIEW_COMMAND_CENTER },
	{ "VIEW_LAST_RADAR_EVENT",										GameMessage::MSG_META_VIEW_LAST_RADAR_EVENT },
	{ "SCATTER",																	GameMessage::MSG_META_SCATTER },
	{ "STOP",																			GameMessage::MSG_META_STOP },
	{ "TOGGLE_ATTACKMOVE",											GameMessage::MSG_META_TOGGLE_ATTACKMOVE },
	{ "TOGGLE_FORCEATTACK",											GameMessage::MSG_META_TOGGLE_FORCEATTACK },
	{ "TOGGLE_PURCHASE_SCIENCE",								GameMessage::MSG_META_TOGGLE_PURCHASE_SCIENCE },
	{ "HOLD_POSITION",													GameMessage::MSG_META_HOLD_POSITION },
	{ "AUTO_GARRISON",													GameMessage::MSG_META_AUTO_GARRISON },
	{ "AUTO_REPAIR",														GameMessage::MSG_META_AUTO_REPAIR },
	{ "TOGGLE_GUARD",														GameMessage::MSG_META_TOGGLE_GUARD },
	{ "TOGGLE_MOVE",														GameMessage::MSG_META_TOGGLE_MOVE },
	{ "TOGGLE_PAUSE",														GameMessage::MSG_META_TOGGLE_PAUSE },
	{ "TOGGLE_RADAR_COLORS",										GameMessage::MSG_META_TOGGLE_RADAR_COLORS },
	{ "TOGGLE_COMMAND_TAB_BUILDINGS",						GameMessage::MSG_META_TOGGLE_COMMAND_TAB_BUILDINGS },
	{ "TOGGLE_COMMAND_TAB_GROUND",							GameMessage::MSG_META_TOGGLE_COMMAND_TAB_GROUND },
	{ "TOGGLE_COMMAND_TAB_AIRCRAFT",						GameMessage::MSG_META_TOGGLE_COMMAND_TAB_AIRCRAFT },
	{ "TOGGLE_COMMAND_TAB_DEFENSE",							GameMessage::MSG_META_TOGGLE_COMMAND_TAB_DEFENSE },
	{ "DEPLOY",																		GameMessage::MSG_META_DEPLOY },
	{ "CREATE_FORMATION",													GameMessage::MSG_META_CREATE_FORMATION },
	{ "FOLLOW",																		GameMessage::MSG_META_FOLLOW },
	{ "CHAT_PLAYERS",															GameMessage::MSG_META_CHAT_PLAYERS },
	{ "CHAT_ALLIES",															GameMessage::MSG_META_CHAT_ALLIES },
	{ "CHAT_EVERYONE",														GameMessage::MSG_META_CHAT_EVERYONE },
	{ "DIPLOMACY",																GameMessage::MSG_META_DIPLOMACY },
	{ "PLACE_BEACON",															GameMessage::MSG_META_PLACE_BEACON },
	{ "DELETE_BEACON",														GameMessage::MSG_META_REMOVE_BEACON },
	{ "SIGNAL_ATTACK",														GameMessage::MSG_META_SIGNAL_ATTACK },
	{ "SIGNAL_DEFEND",														GameMessage::MSG_META_SIGNAL_DEFEND },
	{ "SIGNAL_ATTENTION",													GameMessage::MSG_META_SIGNAL_ATTENTION },
	{ "TOGGLE_KEY_GRID_TRAY",											GameMessage::MSG_META_TOGGLE_KEY_GRID_TRAY },
	{ "REQUEST_MONEY",														GameMessage::MSG_META_REQUEST_MONEY },
	{ "SELL_MODE",																GameMessage::MSG_META_SELL_MODE },
	{ "REPAIR_MODE",															GameMessage::MSG_META_REPAIR_MODE },
	{ "BEGIN_WAYPOINTS_KEY",											GameMessage::MSG_META_BEGIN_WAYPOINTS_KEY },
	{ "END_WAYPOINTS_KEY",												GameMessage::MSG_META_END_WAYPOINTS_KEY },
	{ "OBSERVER_CAMERA_FREE",											GameMessage::MSG_META_OBSERVER_CAMERA_FREE },
	{ "OBSERVER_CAMERA_FOLLOW",										GameMessage::MSG_META_OBSERVER_CAMERA_FOLLOW },
	{ "OBSERVER_CAMERA_DIRECTOR",									GameMessage::MSG_META_OBSERVER_CAMERA_DIRECTOR },
	{ "OBSERVER_VISION_ALL",											GameMessage::MSG_META_OBSERVER_VISION_ALL },
	{ "OBSERVER_VISION_TEAM",											GameMessage::MSG_META_OBSERVER_VISION_TEAM },
	{ "OBSERVER_VISION_PLAYER",										GameMessage::MSG_META_OBSERVER_VISION_PLAYER },
	{ "OBSERVER_TOGGLE_RADAR",										GameMessage::MSG_META_OBSERVER_TOGGLE_RADAR },
	{ "OBSERVER_TOGGLE_BOARD",										GameMessage::MSG_META_OBSERVER_TOGGLE_BOARD },
	{ "OBSERVER_TOGGLE_DOSSIER",									GameMessage::MSG_META_OBSERVER_TOGGLE_DOSSIER },
	{ "OBSERVER_TOGGLE_HUD",											GameMessage::MSG_META_OBSERVER_TOGGLE_HUD },
	{ "OBSERVER_NEXT_SEAT",												GameMessage::MSG_META_OBSERVER_NEXT_SEAT },
	{ "OBSERVER_PREV_SEAT",												GameMessage::MSG_META_OBSERVER_PREV_SEAT },
	{ "OBSERVER_NEXT_STAT",												GameMessage::MSG_META_OBSERVER_NEXT_STAT },
	{ "OBSERVER_PREV_STAT",												GameMessage::MSG_META_OBSERVER_PREV_STAT },
	{ "OBSERVER_TOGGLE_STANDINGS",								GameMessage::MSG_META_OBSERVER_TOGGLE_STANDINGS },
	{ "OBSERVER_VISION_CYCLE",										GameMessage::MSG_META_OBSERVER_VISION_CYCLE },
	{ "OPTIONS",																	GameMessage::MSG_META_OPTIONS },
	{ "TOGGLE_LOWER_DETAILS",											GameMessage::MSG_META_TOGGLE_LOWER_DETAILS },
	{ "TOGGLE_CONTROL_BAR",												GameMessage::MSG_META_TOGGLE_CONTROL_BAR },
	{ "BEGIN_PATH_BUILD",													GameMessage::MSG_META_BEGIN_PATH_BUILD },
	{ "END_PATH_BUILD",														GameMessage::MSG_META_END_PATH_BUILD },
	{ "BEGIN_FORCEATTACK",												GameMessage::MSG_META_BEGIN_FORCEATTACK },
	{ "END_FORCEATTACK",													GameMessage::MSG_META_END_FORCEATTACK },
	{ "BEGIN_FORCEMOVE",													GameMessage::MSG_META_BEGIN_FORCEMOVE },
	{ "END_FORCEMOVE",														GameMessage::MSG_META_END_FORCEMOVE },
	{ "BEGIN_WAYPOINTS",													GameMessage::MSG_META_BEGIN_WAYPOINTS },
	{ "END_WAYPOINTS",														GameMessage::MSG_META_END_WAYPOINTS },
	{ "BEGIN_PREFER_SELECTION",										GameMessage::MSG_META_BEGIN_PREFER_SELECTION },
	{ "END_PREFER_SELECTION",											GameMessage::MSG_META_END_PREFER_SELECTION },

	{ "TAKE_SCREENSHOT",													GameMessage::MSG_META_TAKE_SCREENSHOT },
	{ "ALL_CHEER",																GameMessage::MSG_META_ALL_CHEER },

	{ "BEGIN_CAMERA_ROTATE_LEFT",									GameMessage::MSG_META_BEGIN_CAMERA_ROTATE_LEFT },
	{ "END_CAMERA_ROTATE_LEFT",										GameMessage::MSG_META_END_CAMERA_ROTATE_LEFT },
	{ "BEGIN_CAMERA_ROTATE_RIGHT",								GameMessage::MSG_META_BEGIN_CAMERA_ROTATE_RIGHT },
	{ "END_CAMERA_ROTATE_RIGHT",									GameMessage::MSG_META_END_CAMERA_ROTATE_RIGHT },
	{ "BEGIN_CAMERA_ZOOM_IN",											GameMessage::MSG_META_BEGIN_CAMERA_ZOOM_IN },
	{ "END_CAMERA_ZOOM_IN",												GameMessage::MSG_META_END_CAMERA_ZOOM_IN },
	{ "BEGIN_CAMERA_ZOOM_OUT",										GameMessage::MSG_META_BEGIN_CAMERA_ZOOM_OUT },
	{ "END_CAMERA_ZOOM_OUT",											GameMessage::MSG_META_END_CAMERA_ZOOM_OUT },
	{ "CAMERA_RESET",															GameMessage::MSG_META_CAMERA_RESET },
	{ "TOGGLE_CAMERA_TRACKING_DRAWABLE",					GameMessage::MSG_META_TOGGLE_CAMERA_TRACKING_DRAWABLE },
	{ "TOGGLE_FAST_FORWARD_REPLAY",              GameMessage::MSG_META_TOGGLE_FAST_FORWARD_REPLAY },
  	{ "DEMO_INSTANT_QUIT",												GameMessage::MSG_META_DEMO_INSTANT_QUIT },
	{ "SWITCH_CONTROL",														GameMessage::MSG_META_SWITCH_CONTROL },

#if defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)//may be defined in GameCommon.h
	{ "CHEAT_RUNSCRIPT1",								        	GameMessage::MSG_CHEAT_RUNSCRIPT1 },																	
	{ "CHEAT_RUNSCRIPT2",								        	GameMessage::MSG_CHEAT_RUNSCRIPT2 },																	
	{ "CHEAT_RUNSCRIPT3",								        	GameMessage::MSG_CHEAT_RUNSCRIPT3 },																	
	{ "CHEAT_RUNSCRIPT4",								        	GameMessage::MSG_CHEAT_RUNSCRIPT4 },																	
	{ "CHEAT_RUNSCRIPT5",								        	GameMessage::MSG_CHEAT_RUNSCRIPT5 },																	
	{ "CHEAT_RUNSCRIPT6",								        	GameMessage::MSG_CHEAT_RUNSCRIPT6 },																	
	{ "CHEAT_RUNSCRIPT7",								        	GameMessage::MSG_CHEAT_RUNSCRIPT7 },																	
	{ "CHEAT_RUNSCRIPT8",								        	GameMessage::MSG_CHEAT_RUNSCRIPT8 },																	
	{ "CHEAT_RUNSCRIPT9",								        	GameMessage::MSG_CHEAT_RUNSCRIPT9 },																	
	{ "CHEAT_TOGGLE_SPECIAL_POWER_DELAYS",	      GameMessage::MSG_CHEAT_TOGGLE_SPECIAL_POWER_DELAYS },	
  { "CHEAT_SWITCH_TEAMS",							        	GameMessage::MSG_CHEAT_SWITCH_TEAMS },															
	{ "CHEAT_KILL_SELECTION",						        	GameMessage::MSG_CHEAT_KILL_SELECTION },													
	{ "CHEAT_TOGGLE_HAND_OF_GOD_MODE",		        GameMessage::MSG_CHEAT_TOGGLE_HAND_OF_GOD_MODE },					
	{ "CHEAT_INSTANT_BUILD",							        GameMessage::MSG_CHEAT_INSTANT_BUILD },															
	{ "CHEAT_DESHROUD",									          GameMessage::MSG_CHEAT_DESHROUD },																			
	{ "CHEAT_ADD_CASH",									          GameMessage::MSG_CHEAT_ADD_CASH },																			
	{ "CHEAT_GIVE_ALL_SCIENCES",					        GameMessage::MSG_CHEAT_GIVE_ALL_SCIENCES },											
  { "CHEAT_GIVE_SCIENCEPURCHASEPOINTS",        	GameMessage::MSG_CHEAT_GIVE_SCIENCEPURCHASEPOINTS },
  { "CHEAT_SHOW_HEALTH",                        GameMessage::MSG_CHEAT_SHOW_HEALTH },
  { "CHEAT_TOGGLE_MESSAGE_TEXT",                GameMessage::MSG_CHEAT_TOGGLE_MESSAGE_TEXT },

#endif

#if defined(_DEBUG) || defined(_INTERNAL)
	{ "HELP",																			GameMessage::MSG_META_HELP },

	{ "DEMO_TOGGLE_BEHIND_BUILDINGS",							GameMessage::MSG_META_DEMO_TOGGLE_BEHIND_BUILDINGS },
	{ "DEMO_LOD_DECREASE",												GameMessage::MSG_META_DEMO_LOD_DECREASE },
	{ "DEMO_LOD_INCREASE",												GameMessage::MSG_META_DEMO_LOD_INCREASE },
	{ "DEMO_TOGGLE_LETTERBOX",										GameMessage::MSG_META_DEMO_TOGGLE_LETTERBOX },
	{ "DEMO_TOGGLE_MESSAGE_TEXT",									GameMessage::MSG_META_DEMO_TOGGLE_MESSAGE_TEXT },

	{ "DEMO_GIVE_ALL_SCIENCES",										GameMessage::MSG_META_DEMO_GIVE_ALL_SCIENCES },
	{ "DEMO_GIVE_RANKLEVEL",											GameMessage::MSG_META_DEMO_GIVE_RANKLEVEL },
	{ "DEMO_TAKE_RANKLEVEL",											GameMessage::MSG_META_DEMO_TAKE_RANKLEVEL },
	{ "DEMO_GIVE_SCIENCEPURCHASEPOINTS",					GameMessage::MSG_META_DEMO_GIVE_SCIENCEPURCHASEPOINTS },
	{ "DEMO_SWITCH_TEAMS",												GameMessage::MSG_META_DEMO_SWITCH_TEAMS },
	{ "DEMO_SWITCH_TEAMS_CHINA_USA",							GameMessage::MSG_META_DEMO_SWITCH_TEAMS_BETWEEN_CHINA_USA },
	{ "DEMO_TOGGLE_CASHMAPDEBUG",									GameMessage::MSG_META_DEMO_TOGGLE_CASHMAPDEBUG },
	{ "DEMO_TOGGLE_GRAPHICALFRAMERATEBAR",				GameMessage::MSG_META_DEMO_TOGGLE_GRAPHICALFRAMERATEBAR },
	{ "DEMO_TOGGLE_PARTICLEDEBUG",								GameMessage::MSG_META_DEMO_TOGGLE_PARTICLEDEBUG },
	{ "DEMO_TOGGLE_THREATDEBUG",									GameMessage::MSG_META_DEMO_TOGGLE_THREATDEBUG },
	{ "DEMO_TOGGLE_VISIONDEBUG",									GameMessage::MSG_META_DEMO_TOGGLE_VISIONDEBUG },
	{ "DEMO_TOGGLE_PROJECTILEDEBUG",							GameMessage::MSG_META_DEMO_TOGGLE_PROJECTILEDEBUG },
	{ "DEMO_LOD_DECREASE",												GameMessage::MSG_META_DEMO_LOD_DECREASE },
	{ "DEMO_LOD_INCREASE",												GameMessage::MSG_META_DEMO_LOD_INCREASE },
	{ "DEMO_TOGGLE_SHADOW_VOLUMES",								GameMessage::MSG_META_DEMO_TOGGLE_SHADOW_VOLUMES },
	{ "DEMO_TOGGLE_FOGOFWAR",											GameMessage::MSG_META_DEMO_TOGGLE_FOGOFWAR },
	{ "DEMO_KILL_ALL_ENEMIES",										GameMessage::MSG_META_DEMO_KILL_ALL_ENEMIES },
	{ "DEMO_KILL_SELECTION",											GameMessage::MSG_META_DEMO_KILL_SELECTION },
	{ "DEMO_TOGGLE_HURT_ME_MODE",									GameMessage::MSG_META_DEMO_TOGGLE_HURT_ME_MODE },
	{ "DEMO_TOGGLE_HAND_OF_GOD_MODE",							GameMessage::MSG_META_DEMO_TOGGLE_HAND_OF_GOD_MODE },
	{ "DEMO_DEBUG_SELECTION",											GameMessage::MSG_META_DEMO_DEBUG_SELECTION },
	{ "DEMO_LOCK_CAMERA_TO_SELECTION",						GameMessage::MSG_META_DEMO_LOCK_CAMERA_TO_SELECTION },
	{ "DEMO_TOGGLE_SOUND",												GameMessage::MSG_META_DEMO_TOGGLE_SOUND },
	{ "DEMO_TOGGLE_TRACKMARKS",										GameMessage::MSG_META_DEMO_TOGGLE_TRACKMARKS },
	{ "DEMO_TOGGLE_WATERPLANE",										GameMessage::MSG_META_DEMO_TOGGLE_WATERPLANE },
	{ "DEMO_TIME_OF_DAY",													GameMessage::MSG_META_DEMO_TIME_OF_DAY },
	{ "DEMO_TOGGLE_MILITARY_SUBTITLES",						GameMessage::MSG_META_DEMO_TOGGLE_MILITARY_SUBTITLES },
	{ "DEMO_TOGGLE_MUSIC",												GameMessage::MSG_META_DEMO_TOGGLE_MUSIC },
	{ "DEMO_MUSIC_NEXT_TRACK",										GameMessage::MSG_META_DEMO_MUSIC_NEXT_TRACK },
	{ "DEMO_MUSIC_PREV_TRACK",										GameMessage::MSG_META_DEMO_MUSIC_PREV_TRACK },
	{ "DEMO_NEXT_OBJECTIVE_MOVIE",								GameMessage::MSG_META_DEMO_NEXT_OBJECTIVE_MOVIE },
	{ "DEMO_PLAY_OBJECTIVE_MOVIE1",								GameMessage::MSG_META_DEMO_PLAY_OBJECTIVE_MOVIE1 },
	{ "DEMO_PLAY_OBJECTIVE_MOVIE2",								GameMessage::MSG_META_DEMO_PLAY_OBJECTIVE_MOVIE2 },
	{ "DEMO_PLAY_OBJECTIVE_MOVIE3",								GameMessage::MSG_META_DEMO_PLAY_OBJECTIVE_MOVIE3 },
	{ "DEMO_PLAY_OBJECTIVE_MOVIE4",								GameMessage::MSG_META_DEMO_PLAY_OBJECTIVE_MOVIE4 },
	{ "DEMO_PLAY_OBJECTIVE_MOVIE5",								GameMessage::MSG_META_DEMO_PLAY_OBJECTIVE_MOVIE5 },
	{ "DEMO_PLAY_OBJECTIVE_MOVIE6",								GameMessage::MSG_META_DEMO_PLAY_OBJECTIVE_MOVIE6 },
	{ "DEMO_BEGIN_ADJUST_PITCH",									GameMessage::MSG_META_DEMO_BEGIN_ADJUST_PITCH },
	{ "DEMO_END_ADJUST_PITCH",										GameMessage::MSG_META_DEMO_END_ADJUST_PITCH },
	{ "DEMO_BEGIN_ADJUST_FOV",										GameMessage::MSG_META_DEMO_BEGIN_ADJUST_FOV },
	{ "DEMO_END_ADJUST_FOV",											GameMessage::MSG_META_DEMO_END_ADJUST_FOV },
	{ "DEMO_LOCK_CAMERA_TO_PLANES",								GameMessage::MSG_META_DEMO_LOCK_CAMERA_TO_PLANES },
	{ "DEMO_REMOVE_PREREQ",												GameMessage::MSG_META_DEMO_REMOVE_PREREQ },
	{ "DEMO_RUNSCRIPT1",													GameMessage::MSG_META_DEMO_RUNSCRIPT1 },
	{ "DEMO_RUNSCRIPT2",													GameMessage::MSG_META_DEMO_RUNSCRIPT2 },
	{ "DEMO_RUNSCRIPT3",													GameMessage::MSG_META_DEMO_RUNSCRIPT3 },
	{ "DEMO_RUNSCRIPT4",													GameMessage::MSG_META_DEMO_RUNSCRIPT4 },
	{ "DEMO_RUNSCRIPT5",													GameMessage::MSG_META_DEMO_RUNSCRIPT5 },
	{ "DEMO_RUNSCRIPT6",													GameMessage::MSG_META_DEMO_RUNSCRIPT6 },
	{ "DEMO_RUNSCRIPT7",													GameMessage::MSG_META_DEMO_RUNSCRIPT7 },
	{ "DEMO_RUNSCRIPT8",													GameMessage::MSG_META_DEMO_RUNSCRIPT8 },
	{ "DEMO_RUNSCRIPT9",													GameMessage::MSG_META_DEMO_RUNSCRIPT9 },
	{ "DEMO_ADDCASH",															GameMessage::MSG_META_DEMO_ADD_CASH },
	{ "DEMO_TOGGLE_RENDER",												GameMessage::MSG_META_DEMO_TOGGLE_RENDER },
	{ "DEMO_TOGGLE_BW_VIEW",											GameMessage::MSG_META_DEMO_TOGGLE_BW_VIEW },
	{ "DEMO_TOGGLE_RED_VIEW",											GameMessage::MSG_META_DEMO_TOGGLE_RED_VIEW },
	{ "DEMO_TOGGLE_GREEN_VIEW",										GameMessage::MSG_META_DEMO_TOGGLE_GREEN_VIEW },
	{ "DEMO_TOGGLE_MOTION_BLUR_ZOOM",							GameMessage::MSG_META_DEMO_TOGGLE_MOTION_BLUR_ZOOM },
	{ "DEMO_SHOW_EXTENTS",												GameMessage::MSG_META_DEBUG_SHOW_EXTENTS },
  { "DEMO_SHOW_AUDIO_LOCATIONS",								GameMessage::MSG_META_DEBUG_SHOW_AUDIO_LOCATIONS },
  { "DEMO_SHOW_HEALTH",													GameMessage::MSG_META_DEBUG_SHOW_HEALTH },
	{ "DEMO_GIVE_VETERANCY",											GameMessage::MSG_META_DEBUG_GIVE_VETERANCY },
	{ "DEMO_TAKE_VETERANCY",											GameMessage::MSG_META_DEBUG_TAKE_VETERANCY },
	{ "DEMO_BATTLE_CRY",													GameMessage::MSG_META_DEMO_BATTLE_CRY },
#ifdef ALLOW_SURRENDER
	{ "DEMO_TEST_SURRENDER",											GameMessage::MSG_META_DEMO_TEST_SURRENDER },
#endif
	{ "DEMO_TOGGLE_AVI",													GameMessage::MSG_META_DEMO_TOGGLE_AVI },
	{ "DEMO_PLAY_CAMEO_MOVIE",										GameMessage::MSG_META_DEMO_PLAY_CAMEO_MOVIE },
	{ "DEMO_TOGGLE_ZOOM_LOCK",										GameMessage::MSG_META_DEMO_TOGGLE_ZOOM_LOCK },
	{ "DEMO_TOGGLE_SPECIAL_POWER_DELAYS",					GameMessage::MSG_META_DEMO_TOGGLE_SPECIAL_POWER_DELAYS },

	{ "DEMO_TOGGLE_METRICS",											GameMessage::MSG_META_DEMO_TOGGLE_METRICS},
	{ "DEMO_DESHROUD",														GameMessage::MSG_META_DEMO_DESHROUD },
	{ "DEMO_ENSHROUD",														GameMessage::MSG_META_DEMO_ENSHROUD },
	{ "DEMO_TOGGLE_AI_DEBUG",											GameMessage::MSG_META_DEMO_TOGGLE_AI_DEBUG },
	{ "DEMO_TOGGLE_SUPPLY_CENTER_PLACEMENT",			GameMessage::MSG_META_DEMO_TOGGLE_SUPPLY_CENTER_PLACEMENT },
	{ "DEMO_TOGGLE_NO_DRAW",											GameMessage::MSG_NO_DRAW },
	{ "DEMO_CYCLE_LOD_LEVEL",											GameMessage::MSG_META_DEMO_CYCLE_LOD_LEVEL },
	{ "DEMO_DUMP_ASSETS",													GameMessage::MSG_META_DEBUG_DUMP_ASSETS},
																								
	{ "DEMO_INSTANT_BUILD",												GameMessage::MSG_META_DEMO_INSTANT_BUILD },
	{ "DEMO_TOGGLE_CAMERA_DEBUG",									GameMessage::MSG_META_DEMO_TOGGLE_CAMERA_DEBUG },
																								
	/// Begin VTUNE																
	{ "DEMO_VTUNE_ON",														GameMessage::MSG_META_DEBUG_VTUNE_ON },
	{ "DEMO_VTUNE_OFF",														GameMessage::MSG_META_DEBUG_VTUNE_OFF },
	/// End VTUNE	
																	
																								
	//lorenzen's feather water										
	{ "DEMO_TOGGLE_FEATHER_WATER",								GameMessage::MSG_META_DEBUG_TOGGLE_FEATHER_WATER },
																								
	{ "DEMO_INCR_ANIM_SKATE_SPEED",								GameMessage::MSG_META_DEBUG_INCR_ANIM_SKATE_SPEED },
	{ "DEMO_DECR_ANIM_SKATE_SPEED",								GameMessage::MSG_META_DEBUG_DECR_ANIM_SKATE_SPEED },
	{ "DEMO_CYCLE_EXTENT_TYPE",										GameMessage::MSG_META_DEBUG_CYCLE_EXTENT_TYPE },
	{ "DEMO_INCR_EXTENT_MAJOR",										GameMessage::MSG_META_DEBUG_INCREASE_EXTENT_MAJOR },
	{ "DEMO_DECR_EXTENT_MAJOR",										GameMessage::MSG_META_DEBUG_DECREASE_EXTENT_MAJOR },
	{ "DEMO_INCR_EXTENT_MAJOR_LARGE",							GameMessage::MSG_META_DEBUG_INCREASE_EXTENT_MAJOR_BIG },
	{ "DEMO_DECR_EXTENT_MAJOR_LARGE",							GameMessage::MSG_META_DEBUG_DECREASE_EXTENT_MAJOR_BIG },
	{ "DEMO_INCR_EXTENT_MINOR",										GameMessage::MSG_META_DEBUG_INCREASE_EXTENT_MINOR },
	{ "DEMO_DECR_EXTENT_MINOR",										GameMessage::MSG_META_DEBUG_DECREASE_EXTENT_MINOR },
	{ "DEMO_INCR_EXTENT_MINOR_LARGE",							GameMessage::MSG_META_DEBUG_INCREASE_EXTENT_MINOR_BIG },
	{ "DEMO_DECR_EXTENT_MINOR_LARGE",							GameMessage::MSG_META_DEBUG_DECREASE_EXTENT_MINOR_BIG },
	{ "DEMO_INCR_EXTENT_HEIGHT",									GameMessage::MSG_META_DEBUG_INCREASE_EXTENT_HEIGHT },
	{ "DEMO_DECR_EXTENT_HEIGHT",									GameMessage::MSG_META_DEBUG_DECREASE_EXTENT_HEIGHT },
	{ "DEMO_INCR_EXTENT_HEIGHT_LARGE",						GameMessage::MSG_META_DEBUG_INCREASE_EXTENT_HEIGHT_BIG },
	{ "DEMO_DECR_EXTENT_HEIGHT_LARGE",						GameMessage::MSG_META_DEBUG_DECREASE_EXTENT_HEIGHT_BIG },
	{ "DEMO_TOGGLE_NETWORK",											GameMessage::MSG_META_DEBUG_TOGGLE_NETWORK },
	{ "DEBUG_DUMP_PLAYER_OBJECTS",								GameMessage::MSG_META_DEBUG_DUMP_PLAYER_OBJECTS },
	{ "DEBUG_DUMP_ALL_PLAYER_OBJECTS",						GameMessage::MSG_META_DEBUG_DUMP_ALL_PLAYER_OBJECTS },
	{ "DEMO_WIN",																	GameMessage::MSG_META_DEBUG_WIN },
	{ "DEMO_TOGGLE_DEBUG_STATS",									GameMessage::MSG_META_DEMO_TOGGLE_DEBUG_STATS },
	{ "DEBUG_OBJECT_ID_PERFORMANCE",							GameMessage::MSG_META_DEBUG_OBJECT_ID_PERFORMANCE },
	{ "DEBUG_DRAWABLE_ID_PERFORMANCE",						GameMessage::MSG_META_DEBUG_DRAWABLE_ID_PERFORMANCE },
	{ "DEBUG_SLEEPY_UPDATE_PERFORMANCE",					GameMessage::MSG_META_DEBUG_SLEEPY_UPDATE_PERFORMANCE },
#endif // defined(_DEBUG) || defined(_INTERNAL)


#if defined(_INTERNAL) || defined(_DEBUG) 
	{ "DEMO_TOGGLE_AUDIODEBUG",										GameMessage::MSG_META_DEMO_TOGGLE_AUDIODEBUG },
#endif//defined(_INTERNAL) || defined(_DEBUG)
#ifdef DUMP_PERF_STATS
	{ "DEMO_PERFORM_STATISTICAL_DUMP",						GameMessage::MSG_META_DEMO_PERFORM_STATISTICAL_DUMP },
#endif//DUMP_PERF_STATS


	{ NULL, 0	}// keep this last!
};


///////////////////////////////////////////////////////////////////////////////////////////////////
// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
static const FieldParse TheMetaMapFieldParseTable[] = 
{

	{ "Key",								INI::parseLookupList,						KeyNames, offsetof( MetaMapRec, m_key ) },	
	{ "Transition",					INI::parseLookupList,						TransitionNames, offsetof( MetaMapRec, m_transition ) },		
	{ "Modifiers",					INI::parseLookupList,						ModifierNames, offsetof( MetaMapRec, m_modState ) },		
	{ "UseableIn",					INI::parseBitString32,					TheCommandUsableInNames, offsetof( MetaMapRec, m_usableIn ) },		
	{ "Category",						INI::parseLookupList,						CategoryListName, offsetof( MetaMapRec, m_category ) },		
	{ "Description",				INI::parseAndTranslateLabel,		0, offsetof( MetaMapRec, m_description ) },		
	{ "DisplayName",				INI::parseAndTranslateLabel,		0, offsetof( MetaMapRec, m_displayName ) },		
	
	{ NULL,									NULL,														0, 0 }  // keep this last

};

// PRIVATE FUNCTIONS //////////////////////////////////////////////////////////////////////////////

// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
MetaEventTranslator::MetaEventTranslator() : 
	m_lastKeyDown(MK_NONE),
	m_lastModState(0)
{
	for (Int i = 0; i < NUM_MOUSE_BUTTONS; ++i) {
		m_nextUpShouldCreateDoubleClick[i] = FALSE;
	}


}

//-------------------------------------------------------------------------------------------------
MetaEventTranslator::~MetaEventTranslator()
{
}

//-------------------------------------------------------------------------------------------------
static const char * findGameMessageNameByType(GameMessage::Type type)
{
	for (const LookupListRec* metaNames = GameMessageMetaTypeNames; metaNames->name; metaNames++)
		if (metaNames->value == (Int)type)
			return metaNames->name;

	DEBUG_CRASH(("MetaTypeName %d not found -- did you remember to add it to GameMessageMetaTypeNames[] ?\n"));
	return "???";
}

//-------------------------------------------------------------------------------------------------
/** The command bar slot keys have to behave exactly like a click on the cell they press, and a
	* shift-click on a build button queues a whole batch instead of one unit. Holding shift must
	* therefore not stop the slot from matching. Every other modifier still has to match exactly,
	* and a slot the player deliberately bound to shift is compared as-is.  The Force Attack hold is
	* the same: shift on top of it queues the circle, so pressing shift must neither end the hold nor
	* stop it from starting.  So are the camera's rotate keys: shift held over them flips the 45 degree
	* steps (InGameUI::update), and a key let go with shift down still has to end the turn.  The
	* second waypoint key is a hold like Force Attack's: shift queues the points. */
//-------------------------------------------------------------------------------------------------
static Bool metaIgnoresShift(const MetaMapRec *map)
{
	const Bool slot = map->m_meta >= GameMessage::MSG_META_COMMAND_SLOT01 &&
										map->m_meta <= GameMessage::MSG_META_COMMAND_SLOT18;
	const Bool forceAttackHold = map->m_meta == GameMessage::MSG_META_BEGIN_FORCEATTACK ||
															 map->m_meta == GameMessage::MSG_META_END_FORCEATTACK;
	const Bool cameraRotate = map->m_meta >= GameMessage::MSG_META_BEGIN_CAMERA_ROTATE_LEFT &&
														map->m_meta <= GameMessage::MSG_META_END_CAMERA_ROTATE_RIGHT;
	const Bool waypointKey = map->m_meta == GameMessage::MSG_META_BEGIN_WAYPOINTS_KEY ||
													 map->m_meta == GameMessage::MSG_META_END_WAYPOINTS_KEY;
	return ( slot || forceAttackHold || cameraRotate || waypointKey ) && (map->m_modState & SHIFT) == 0;
}

static Bool isCameraRotateMeta( GameMessage::Type meta )
{
	return meta >= GameMessage::MSG_META_BEGIN_CAMERA_ROTATE_LEFT && meta <= GameMessage::MSG_META_END_CAMERA_ROTATE_RIGHT;
}

//-------------------------------------------------------------------------------------------------
/** The modifiers a record does not care about.  Shift as above, and Ctrl for the camera's rotate
	* keys: Ctrl held snaps the turn to 45 degrees (GitHub #292), so Ctrl must
	* neither stop the key from starting the turn nor, let go of or pressed late, from ending it.  A
	* player who bound something else to Ctrl and the same key keeps it: then the rotate record wants
	* Ctrl as it is written. */
//-------------------------------------------------------------------------------------------------
static Int metaIgnoredMods( const MetaMapRec *map )
{
	Int ignored = metaIgnoresShift( map ) ? SHIFT : 0;
	if( isCameraRotateMeta( map->m_meta ) && ( map->m_modState & CTRL ) == 0 )
	{
		ignored |= CTRL;
		for( const MetaMapRec *other = TheMetaMap->getFirstMetaMapRec(); other; other = other->m_next )
		{
			if( other->m_key == map->m_key && ( other->m_modState & CTRL ) && !isCameraRotateMeta( other->m_meta ) )
			{
				ignored &= ~CTRL;
				break;
			}
		}
	}
	return ignored;
}

//-------------------------------------------------------------------------------------------------
/** The waypoint key's release ends the mode whatever modifiers are down by then: Z held, then Ctrl
	* pressed for a force-fire click, still has to let go of waypoint mode when Z comes up. */
//-------------------------------------------------------------------------------------------------
static Bool metaUpIgnoresModifiers( const MetaMapRec *map )
{
	return map->m_meta == GameMessage::MSG_META_END_WAYPOINTS_KEY && map->m_transition == UP;
}

//-------------------------------------------------------------------------------------------------
/** The observer HUD's commands keep their own keys: a watcher's chord never takes a player's, and
	* they only answer while the local player watches (Hotkeys_canClash says the same for the page). */
//-------------------------------------------------------------------------------------------------
static Bool isObserverMeta( GameMessage::Type meta )
{
	return meta >= GameMessage::MSG_META_OBSERVER_CAMERA_FREE && meta <= GameMessage::MSG_META_OBSERVER_VISION_CYCLE;
}

/// the select commands whose second press widens to the whole map (CommandXlat)
static Bool widensOnSecondTap( GameMessage::Type meta )
{
	return meta == GameMessage::MSG_META_SELECT_MATCHING_UNITS ||
		( meta >= GameMessage::MSG_META_SELECT_ALL && meta <= GameMessage::MSG_META_SELECT_ALL_IDLE_VEHICLES );
}

/// an observer, or knocked out and stayed (InGameUI's localPlayerWatching)
static Bool localPlayerWatches( void )
{
	const Player *local = ThePlayerList ? ThePlayerList->getLocalPlayer() : NULL;
	return local != NULL && !local->isPlayerActive();
}

//-------------------------------------------------------------------------------------------------
GameMessageDisposition MetaEventTranslator::translateGameMessage(const GameMessage *msg)
{
	GameMessageDisposition disp = KEEP_MESSAGE;
	GameMessage::Type t = msg->getType();

	if (t == GameMessage::MSG_RAW_KEY_DOWN || t == GameMessage::MSG_RAW_KEY_UP)
	{
		MappableKeyType key = (MappableKeyType)msg->getArgument(0)->integer;
		Int keyState = msg->getArgument(1)->integer;

		if( TheInGameUI && TheInGameUI->pickSpectatorStatKey( key, keyState ) )
			return DESTROY_MESSAGE;

		// for our purposes here, we don't care to distinguish between right and left keys,
		// so just fudge a little to simplify things.
		Int newModState = 0;

		if( keyState & KEY_STATE_CONTROL )
		{
			newModState |= CTRL;
		}

		if( keyState & KEY_STATE_SHIFT )
		{
			newModState |= SHIFT;
		}

		if( keyState & KEY_STATE_ALT )
		{
			newModState |= ALT;
		}

		//
		// A command bound to a key plus a modifier, with an UP transition, used to fire only when
		// the key came up while the modifier was still held.  Letting go of Ctrl first meant the
		// key's own release carried no Ctrl, the record no longer matched, and whatever the DOWN
		// had switched on stayed on.  Every key remembers the combinations it was pressed with, so
		// a modifier release can finish them off in whatever order the player let go.
		//
		const Bool isModifierKey = ( key == KEY_LCTRL || key == KEY_RCTRL ||
																 key == KEY_LSHIFT || key == KEY_RSHIFT ||
																 key == KEY_LALT || key == KEY_RALT );

		// one keystroke does one thing (HotKeyManager::strokeDown): a letter a showing button holds,
		// as the press found the bar, is the button's on its release, and no command fires on it
		Bool barKey = FALSE;
		if( !isModifierKey )
		{
			if( t == GameMessage::MSG_RAW_KEY_DOWN && ( keyState & KEY_STATE_DOWN ) && !( keyState & KEY_STATE_AUTOREPEAT ) )
				HotKeyManager::strokeDown( key, HotKeyManager::barHoldsKey( key, newModState ), Clock_Milliseconds() );
			barKey = HotKeyManager::strokeToBar( key );
		}

		const Bool watching = localPlayerWatches();

		if( isModifierKey && ( keyState & KEY_STATE_UP ) )
		{
			for( Int keyIndex = 0; keyIndex < NUM_MAPPABLE_KEYS; ++keyIndex )
			{
				KeyDownInfo &keyDownInfo = m_keyDownInfos[ keyIndex ];
				if( !keyDownInfo.isKeyDown() )
					continue;

				for( Int modIndex = 0; modIndex < KeyDownInfo::MOD_STATE_COUNT; ++modIndex )
				{
					if( !keyDownInfo.hasModStateAtIndex( modIndex ) )
						continue;

					const Int heldModState = KeyDownInfo::modStateAtIndex( modIndex );
					if( ( newModState & heldModState ) == heldModState )
						continue;	// every modifier of that combination is still down

					keyDownInfo.clearModStateAtIndex( modIndex );

					for( const MetaMapRec *map = TheMetaMap->getFirstMetaMapRec(); map; map = map->m_next )
					{
						if( map->m_key != keyIndex || map->m_transition != UP || ( isObserverMeta( map->m_meta ) && !watching ) )
							continue;

						const Int ignored = metaIgnoredMods( map );
						const Int wantedModState = heldModState & ~ignored;
						if( map->m_modState != wantedModState )
							continue;

						// letting go of shift (or a rotate key's Ctrl) alone does not end what never needed it
						if( ignored != 0 && ( ( newModState | ignored ) & heldModState ) == heldModState )
							continue;

						TheMessageStream->appendMessage( map->m_meta );
					}
				}
			}
		}

		// P pauses and resumes a replay ahead of every record: a player may give P to select all, and
		// nobody selects anything in a replay
		const Bool replayPause = !isModifierKey && key == MK_P && newModState == NONE &&
			TheGameLogic->isInReplayGame() && ( keyState & KEY_STATE_DOWN ) && !( keyState & KEY_STATE_AUTOREPEAT );
		if( replayPause )
		{
			TheMessageStream->appendMessage( GameMessage::MSG_META_TOGGLE_PAUSE );
			disp = DESTROY_MESSAGE;
		}

		// Direct Strike: Tab held lays the other seats' incomes and plots out, and is Tab's only job there (the
		// HUD has its own diplomacy key, and the window would cover it)
		const Bool laneTab = !isModifierKey && key == MK_TAB && newModState == NONE && DirectStrikeHud_isShowing();
		if( laneTab )
		{
			if( !( keyState & KEY_STATE_AUTOREPEAT ) )
				DirectStrikeHud_holdScoreboard( ( keyState & KEY_STATE_DOWN ) != 0 );
			disp = DESTROY_MESSAGE;
		}

		// a watcher's records go first, so his chord beats a player's command on the same key wherever
		// Hotkeys.ini left either record in the list; a player never sees them
		Bool keyTaken = FALSE;
		for( Int pass = watching ? 0 : 1; pass < 2 && !keyTaken; ++pass )
    for (const MetaMapRec *map = TheMetaMap->getFirstMetaMapRec(); map && !replayPause && !laneTab && !keyTaken; map = map->m_next)
		{
			DEBUG_ASSERTCRASH(map->m_meta > GameMessage::MSG_BEGIN_META_MESSAGES &&
				map->m_meta < GameMessage::MSG_END_META_MESSAGES, ("hmm, expected only meta-msgs here"));

			if( isObserverMeta( map->m_meta ) != ( pass == 0 ) )
				continue;

			//
			// if this command is *only* usable in the game, we will ignore it if the game client
			// has not yet incremented to frame 1 (keeps us from doing in-game commands during
			// a map load, which throws the input system into wack because there isn't a
			// client frame for the input event, and in the case of a command that pauses the
			// game, like the quit menu, the client frame will never get beyond 0 and we
			// lose the ability to process any input
			//
			if( map->m_usableIn == COMMANDUSABLE_GAME && TheGameClient->getFrame() < 1 )
				continue;

			// if the shell is active, and this command is not usable in shell, continue
			if (TheShell && TheShell->isShellActive() && !(map->m_usableIn & COMMANDUSABLE_SHELL) )
				continue;

			// if the shell is not active and this command is not usable in the game, continue			
			if (TheShell && !TheShell->isShellActive() && !(map->m_usableIn & COMMANDUSABLE_GAME) )
				continue;





			// check for the special case of mods-only-changed.  A record that ignores shift sees the
			// modifiers without it, so shift going down or up under Ctrl is no change at all to it.
			const Int modMask = ~metaIgnoredMods(map);
			const Int lastMods = m_lastModState & modMask;
			const Int newMods = newModState & modMask;
			if (
						map->m_key == MK_NONE &&
						newMods != lastMods &&
						(
							(map->m_transition == UP && map->m_modState == lastMods) ||
							(map->m_transition == DOWN && map->m_modState == newMods)
						)
					)
			{
				//DEBUG_LOG(("Frame %d: MetaEventTranslator::translateGameMessage() Mods-only change: %s\n", TheGameLogic->getFrame(), findGameMessageNameByType(map->m_meta)));
				/*GameMessage *metaMsg =*/ TheMessageStream->appendMessage(map->m_meta);
				disp = DESTROY_MESSAGE;
				// every record on this modifier fires, not the first one found: shift is both "add to
				// the selection" on the left button and "queue the order" on the right, and the two
				// are separate records that have to come on and go off together.
				continue;
			}

			// ok, now check for "normal" key transitions.
			Int cmpModState = newModState & ~metaIgnoredMods(map);
			if (
						!barKey &&
						map->m_key == key &&
						( map->m_modState == cmpModState || ( metaUpIgnoresModifiers( map ) && ( keyState & KEY_STATE_UP ) ) ) &&
						(
							(map->m_transition == UP && (keyState & KEY_STATE_UP)) ||
							(map->m_transition == DOWN && (keyState & KEY_STATE_DOWN)) //||
							//(map->m_transition == DOUBLEDOWN && (keyState & KEY_STATE_DOWN) && m_lastKeyDown == key)
						)
					)			
			{

				if( keyState & KEY_STATE_AUTOREPEAT )
				{
					// if it's an autorepeat of a "known" key, don't generate the meta-event, 
					// but DO eat the keystroke so no one else can mess with it
					//DEBUG_LOG(("Frame %d: MetaEventTranslator::translateGameMessage() auto-repeat: %s\n", TheGameLogic->getFrame(), findGameMessageNameByType(map->m_meta)));
				}
				else
				{

          // THIS IS A GREASY HACK... MESSAGE SHOULD BE HANDLED IN A TRANSLATOR, BUT DURING CINEMATICS THE TRANSLATOR IS DISABLED
          if( map->m_meta ==  GameMessage::MSG_META_TOGGLE_FAST_FORWARD_REPLAY)
		      {
				#if defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)//may be defined in GameCommon.h
			      if( TheGlobalData )
				#else
				  if( TheGlobalData && TheGameLogic->isInReplayGame())
				#endif
			      {
	            if ( TheWritableGlobalData )
                TheWritableGlobalData->m_TiVOFastMode = 1 - TheGlobalData->m_TiVOFastMode;

              if ( TheInGameUI )
  				      TheInGameUI->message( TheGlobalData->m_TiVOFastMode ? TheGameText->fetch("GUI:FF_ON") : TheGameText->fetch("GUI:FF_OFF") );
			      }  
			      disp = KEEP_MESSAGE; // cause for goodness sake, this key gets used a lot by non-replay hotkeys
			      keyTaken = TRUE;
			      break;
		      }  


					/*GameMessage *metaMsg =*/ TheMessageStream->appendMessage(map->m_meta);
					//DEBUG_LOG(("Frame %d: MetaEventTranslator::translateGameMessage() normal: %s\n", TheGameLogic->getFrame(), findGameMessageNameByType(map->m_meta)));
				}
				// the press is the command's: its release presses no button, and a select command's
				// second tap is its own too, whatever button its first put on the letter (todo 930)
				if( keyState & KEY_STATE_DOWN )
					HotKeyManager::strokeToCommand( key, widensOnSecondTap( map->m_meta ), Clock_Milliseconds() );
				disp = DESTROY_MESSAGE;
				keyTaken = TRUE;
				break;
			}
		}

		// Home puts the camera back as well as CAMERA_RESET's own key (Numpad 5 in the shipped
		// CommandMap.ini, which keyboards without a numpad lack), unless the player gave Home to
		// something else.
		if( disp == KEEP_MESSAGE && key == MK_HOME && newModState == NONE &&
				( keyState & KEY_STATE_DOWN ) && !( keyState & KEY_STATE_AUTOREPEAT ) &&
				TheGameClient->getFrame() >= 1 && !( TheShell && TheShell->isShellActive() ) )
		{
			// on a Direct Strike map Home is the way back to the player's own plot
			TheMessageStream->appendMessage( DirectStrikeHud_isShowing() ? GameMessage::MSG_META_VIEW_COMMAND_CENTER
																													: GameMessage::MSG_META_CAMERA_RESET );
			disp = DESTROY_MESSAGE;
		}

		// The rest of a replay's strip on the keyboard, unless CommandMap.ini gave the key to something
		// else: minus and plus step through the speed buttons (P is above the records).  Nobody gives
		// orders in a replay, so the keys are free there.
		if( disp == KEEP_MESSAGE && newModState == NONE && TheGameLogic->isInReplayGame() &&
				( keyState & KEY_STATE_DOWN ) && !( keyState & KEY_STATE_AUTOREPEAT ) )
		{
			if( key == MK_MINUS || key == MK_KPMINUS )
			{
				ReplayControlStepSpeed( -1 );
				disp = DESTROY_MESSAGE;
			}
			else if( key == MK_EQUAL || key == MK_KPPLUS )
			{
				ReplayControlStepSpeed( 1 );
				disp = DESTROY_MESSAGE;
			}
		}

		// remember, or forget, that this key is held with these modifiers
		if( !isModifierKey && newModState != NONE && key >= 0 && key < NUM_MAPPABLE_KEYS )
		{
			if( keyState & KEY_STATE_DOWN )
				m_keyDownInfos[ key ].setModState( newModState );
			else
				m_keyDownInfos[ key ].clearModState( newModState );
		}

		if (t == GameMessage::MSG_RAW_KEY_DOWN)
    {
			m_lastKeyDown = key;


#ifdef DUMP_ALL_KEYS_TO_LOG

		          WideChar Wkey = TheKeyboard->getPrintableKey(key, 0);
		          UnicodeString uKey;
		          uKey.set(&Wkey);
		          AsciiString aKey;
		          aKey.translate(uKey);
  	          DEBUG_LOG(("^%s ", aKey.str()));
#endif

    }



    m_lastModState = newModState;
	}


	if (t > GameMessage::MSG_RAW_MOUSE_BEGIN && t < GameMessage::MSG_RAW_MOUSE_END )
	{
		Int index = 0;
		switch (t)
		{
			case GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_DOWN:
			case GameMessage::MSG_RAW_MOUSE_MIDDLE_BUTTON_DOWN:
			case GameMessage::MSG_RAW_MOUSE_RIGHT_BUTTON_DOWN:
			{
				// Fill out which the current mouse down position
				if (t == GameMessage::MSG_RAW_MOUSE_MIDDLE_BUTTON_DOWN)
					index = 1;
				else if (t == GameMessage::MSG_RAW_MOUSE_RIGHT_BUTTON_DOWN)
					index = 2;
				// else index == 0
				m_mouseDownPosition[index] = msg->getArgument(0)->pixel;
				m_nextUpShouldCreateDoubleClick[index] = FALSE;
				
				break;
			}

			case GameMessage::MSG_RAW_MOUSE_LEFT_DOUBLE_CLICK:
			case GameMessage::MSG_RAW_MOUSE_MIDDLE_DOUBLE_CLICK:
			case GameMessage::MSG_RAW_MOUSE_RIGHT_DOUBLE_CLICK:
			{
				if (t == GameMessage::MSG_RAW_MOUSE_MIDDLE_DOUBLE_CLICK)
					index = 1;
				else if (t == GameMessage::MSG_RAW_MOUSE_RIGHT_DOUBLE_CLICK)
					index = 2;
				// else index == 0

				m_nextUpShouldCreateDoubleClick[index] = TRUE;
				break;
			}

			case GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_UP:
			case GameMessage::MSG_RAW_MOUSE_MIDDLE_BUTTON_UP:
			case GameMessage::MSG_RAW_MOUSE_RIGHT_BUTTON_UP:
			{
				ICoord2D location = msg->getArgument(0)->pixel;

				// Fill out which the current mouse down position
				if (t == GameMessage::MSG_RAW_MOUSE_MIDDLE_BUTTON_UP)
					index = 1;
				else if (t == GameMessage::MSG_RAW_MOUSE_RIGHT_BUTTON_UP)
					index = 2;
				// else index == 0

				GameMessage *newMessage = NULL;
				if (t == GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_UP) 
				{
					if (m_nextUpShouldCreateDoubleClick[index])
						newMessage = TheMessageStream->insertMessage(GameMessage::MSG_MOUSE_LEFT_DOUBLE_CLICK, const_cast<GameMessage*>(msg));
					else
						newMessage = TheMessageStream->insertMessage(GameMessage::MSG_MOUSE_LEFT_CLICK, const_cast<GameMessage*>(msg));
					m_nextUpShouldCreateDoubleClick[index] = FALSE;
				} 
				else if (t == GameMessage::MSG_RAW_MOUSE_MIDDLE_BUTTON_UP)
				{
					if (m_nextUpShouldCreateDoubleClick[index])
						newMessage = TheMessageStream->insertMessage(GameMessage::MSG_MOUSE_MIDDLE_DOUBLE_CLICK, const_cast<GameMessage*>(msg));
					else
						newMessage = TheMessageStream->insertMessage(GameMessage::MSG_MOUSE_MIDDLE_CLICK, const_cast<GameMessage*>(msg));
					m_nextUpShouldCreateDoubleClick[index] = FALSE;
				}
				else if (t == GameMessage::MSG_RAW_MOUSE_RIGHT_BUTTON_UP) 
				{
					if (m_nextUpShouldCreateDoubleClick[index])
						newMessage = TheMessageStream->insertMessage(GameMessage::MSG_MOUSE_RIGHT_DOUBLE_CLICK, const_cast<GameMessage*>(msg));
					else
						newMessage = TheMessageStream->insertMessage(GameMessage::MSG_MOUSE_RIGHT_CLICK, const_cast<GameMessage*>(msg));
					m_nextUpShouldCreateDoubleClick[index] = FALSE;
				}

				IRegion2D pixelRegion;
				buildRegion( &m_mouseDownPosition[index], &location, &pixelRegion );
				if (abs(pixelRegion.hi.x - pixelRegion.lo.x) < TheMouse->m_dragTolerance &&
						abs(pixelRegion.hi.y - pixelRegion.lo.y) < TheMouse->m_dragTolerance)
				{
					pixelRegion.hi.x = pixelRegion.lo.x;
					pixelRegion.hi.y = pixelRegion.lo.y;
				}

				newMessage->appendPixelRegionArgument( pixelRegion );
				
				// append the modifier keys to the message.
				newMessage->appendIntegerArgument( msg->getArgument(1)->integer );
				break;
			}
		
		}

	}

	return disp;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
MetaMap::MetaMap() :
	m_metaMaps(NULL)
{
}

//-------------------------------------------------------------------------------------------------
MetaMap::~MetaMap()
{
	clear();
}

//-------------------------------------------------------------------------------------------------
void MetaMap::clear()
{
	while (m_metaMaps)
	{
		MetaMapRec *next = m_metaMaps->m_next;
		m_metaMaps->deleteInstance();
		m_metaMaps = next;
	}
}

//-------------------------------------------------------------------------------------------------
GameMessage::Type MetaMap::findGameMessageMetaType(const char* name)
{
	for (const LookupListRec* metaNames = GameMessageMetaTypeNames; metaNames->name; metaNames++)
		if (strcasecmp(metaNames->name, name) == 0)
			return (GameMessage::Type)metaNames->value;

	return GameMessage::MSG_INVALID;
}

//-------------------------------------------------------------------------------------------------
MetaMapRec *MetaMap::getMetaMapRec(GameMessage::Type t)
{
	for (MetaMapRec *map = m_metaMaps; map; map = map->m_next)
	{
		if (map->m_meta == t)
			return map;
	}

	// not found.. create a new one.
	MetaMapRec *m = newInstance(MetaMapRec);
	m->m_meta = t;
	m->m_key = MK_NONE;
	m->m_transition = DOWN;
	m->m_modState = NONE;
	m->m_usableIn = COMMANDUSABLE_NONE;
	m->m_category = CATEGORY_MISC;
	m->m_description.clear();
	m->m_displayName.clear();
	m->m_next = m_metaMaps;
	m_metaMaps = m;

	return m;
}

// The fork's own commands no language's CommandMap.ini knows, on a key the shipped files leave free.
static const struct DefaultChord { GameMessage::Type meta; MappableKeyType key; MappableKeyModState mods; } DEFAULTS[] =
{
	{ GameMessage::MSG_META_TOGGLE_RADAR_COLORS, MK_F11, NONE },
	// Key Grid's deck between the commands and the chosen squad's build tray, in every scheme so the
	// Grid Keys box clear still has it; Ctrl+Tab, which no shipped file binds (Tab is diplomacy)
	{ GameMessage::MSG_META_TOGGLE_KEY_GRID_TRAY, MK_TAB, CTRL },
	// the smoke signals on Alt with Z, X and C, which Hotkeys_commandRows shows as the game's own:
	// without these a game run with no launcher-written file had the signals on no key at all
	{ GameMessage::MSG_META_SIGNAL_ATTACK, MK_Z, ALT },
	{ GameMessage::MSG_META_SIGNAL_DEFEND, MK_X, ALT },
	{ GameMessage::MSG_META_SIGNAL_ATTENTION, MK_C, ALT },
	// the bar's three command tabs, Q W E being the grid's top row and free under Ctrl
	{ GameMessage::MSG_META_TOGGLE_COMMAND_TAB_BUILDINGS, MK_Q, CTRL },
	{ GameMessage::MSG_META_TOGGLE_COMMAND_TAB_GROUND, MK_W, CTRL },
	{ GameMessage::MSG_META_TOGGLE_COMMAND_TAB_AIRCRAFT, MK_E, CTRL },
	// Ctrl+V gets the men in, V (Evacuate) lets them out
	{ GameMessage::MSG_META_AUTO_GARRISON, MK_V, CTRL },
	// the observer HUD on Alt, in their own space: a player's command on the same chord takes nothing
	{ GameMessage::MSG_META_OBSERVER_CAMERA_FREE, MK_F, ALT },
	{ GameMessage::MSG_META_OBSERVER_CAMERA_FOLLOW, MK_G, ALT },
	{ GameMessage::MSG_META_OBSERVER_CAMERA_DIRECTOR, MK_D, ALT },
	{ GameMessage::MSG_META_OBSERVER_VISION_ALL, MK_A, ALT },
	{ GameMessage::MSG_META_OBSERVER_VISION_TEAM, MK_T, ALT },
	{ GameMessage::MSG_META_OBSERVER_VISION_PLAYER, MK_P, ALT },
	{ GameMessage::MSG_META_OBSERVER_TOGGLE_RADAR, MK_1, ALT },
	{ GameMessage::MSG_META_OBSERVER_TOGGLE_BOARD, MK_2, ALT },
	{ GameMessage::MSG_META_OBSERVER_TOGGLE_DOSSIER, MK_3, ALT },
	{ GameMessage::MSG_META_OBSERVER_TOGGLE_HUD, MK_0, ALT },
	{ GameMessage::MSG_META_OBSERVER_NEXT_SEAT, MK_RIGHT, ALT },
	{ GameMessage::MSG_META_OBSERVER_PREV_SEAT, MK_LEFT, ALT },
	{ GameMessage::MSG_META_OBSERVER_NEXT_STAT, MK_DOWN, ALT },
	{ GameMessage::MSG_META_OBSERVER_PREV_STAT, MK_UP, ALT },
	{ GameMessage::MSG_META_OBSERVER_TOGGLE_STANDINGS, MK_S, ALT },
	{ GameMessage::MSG_META_OBSERVER_VISION_CYCLE, MK_V, ALT },
};

/// Another command of the same space, the players' or the watchers', sits on this default's chord.
static Bool isChordTaken( const MetaMapRec *records, const DefaultChord &wanted )
{
	const Bool observer = isObserverMeta( wanted.meta );
	for( const MetaMapRec *map = records; map; map = map->m_next )
		if( map->m_meta != wanted.meta && isObserverMeta( map->m_meta ) == observer &&
				map->m_key == wanted.key && map->m_modState == wanted.mods && map->m_usableIn != COMMANDUSABLE_NONE )
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void MetaMap::keepArrowsForCamera()
{
	for( MetaMapRec *map = m_metaMaps; map; map = map->m_next )
	{
		const Bool arrow = map->m_key == MK_UP || map->m_key == MK_DOWN || map->m_key == MK_LEFT || map->m_key == MK_RIGHT;
		if( arrow && map->m_modState == NONE )
		{
			DEBUG_LOG(( "HOTKEYS: %s on a bare arrow, moved to Ctrl so the arrow scrolls\n", findGameMessageNameByType( map->m_meta ) ));
			map->m_modState = CTRL;
		}
	}

	// The defaults go on unless the language file already binds the command or gives its key to
	// something else.  Hotkeys.ini is read after this, so a player's own key for either stands.
	for( size_t each = 0; each < sizeof( DEFAULTS ) / sizeof( DEFAULTS[ 0 ] ); ++each )
	{
		Bool taken = isChordTaken( m_metaMaps, DEFAULTS[ each ] );
		for( const MetaMapRec *map = m_metaMaps; map && !taken; map = map->m_next )
			taken = map->m_meta == DEFAULTS[ each ].meta;
		if( taken )
			continue;
		MetaMapRec *rec = getMetaMapRec( DEFAULTS[ each ].meta );
		rec->m_key = DEFAULTS[ each ].key;
		rec->m_modState = DEFAULTS[ each ].mods;
		rec->m_usableIn = COMMANDUSABLE_GAME;
		rec->m_category = CATEGORY_INTERFACE;
	}
}

//-------------------------------------------------------------------------------------------------
void MetaMap::yieldDefaultsToPlayer()
{
	for( size_t each = 0; each < sizeof( DEFAULTS ) / sizeof( DEFAULTS[ 0 ] ); ++each )
	{
		const DefaultChord &chord = DEFAULTS[ each ];
		if( !isChordTaken( m_metaMaps, chord ) )
			continue;
		for( MetaMapRec *map = m_metaMaps; map; map = map->m_next )
		{
			if( map->m_meta != chord.meta || map->m_key != chord.key || map->m_modState != chord.mods )
				continue;
			DEBUG_LOG(( "HOTKEYS: %s gives its key to the player's own command\n", findGameMessageNameByType( map->m_meta ) ));
			map->m_key = MK_NONE;
			map->m_usableIn = COMMANDUSABLE_NONE;
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** A name's value in a lookup table, or -1. */
static Int schemeLookup( const LookupListRec *list, const char *name )
{
	for( ; list->name != NULL; ++list )
		if( strcasecmp( list->name, name ) == 0 )
			return list->value;
	return -1;
}

//-------------------------------------------------------------------------------------------------
void MetaMap::applyScheme( Int scheme )
{
	Int count = 0;
	const HotkeySchemeKey *keys = HotkeyScheme_keys( scheme, &count );
	if( keys == NULL || count <= 0 )
		return;

	// every row's chord on its command, a BEGIN_ row's END_ on the same key's release; a row with no
	// key takes the command off the keyboard
	std::vector< const MetaMapRec * > placed;
	for( Int each = 0; each < count; ++each )
	{
		const HotkeySchemeKey &row = keys[ each ];
		const Bool unbind = row.key[ 0 ] == '\0';
		const Int key = unbind ? (Int)MK_NONE : schemeLookup( KeyNames, row.key );
		const Int mods = schemeLookup( ModifierNames, row.modifiers );
		GameMessage::Type metas[ 2 ] = { findGameMessageMetaType( row.command ), GameMessage::MSG_INVALID };
		if( key < 0 || mods < 0 || metas[ 0 ] == GameMessage::MSG_INVALID )
		{
			DEBUG_CRASH(( "HOTKEYS: scheme %d row %s has a key or modifier no table knows\n", scheme, row.command ));
			continue;
		}
		if( strncmp( row.command, "BEGIN_", 6 ) == 0 )
		{
			AsciiString end( "END_" );
			end.concat( row.command + 6 );
			metas[ 1 ] = findGameMessageMetaType( end.str() );
		}
		for( Int half = 0; half < 2; ++half )
		{
			if( metas[ half ] == GameMessage::MSG_INVALID )
				continue;
			MetaMapRec *rec = getMetaMapRec( metas[ half ] );
			rec->m_key = (MappableKeyType)key;
			rec->m_modState = (MappableKeyModState)mods;
			rec->m_transition = half == 0 ? DOWN : UP;
			rec->m_usableIn = unbind ? COMMANDUSABLE_NONE : (CommandUsableInType)( rec->m_usableIn | COMMANDUSABLE_GAME );
			placed.push_back( rec );
		}
	}

	// then whatever else sat on one of those chords comes off it, or one key would do two things
	for( MetaMapRec *map = m_metaMaps; map; map = map->m_next )
	{
		// the scheme hands out players' chords, which a watcher's command shares without a clash
		if( map->m_key == MK_NONE || isObserverMeta( map->m_meta ) )
			continue;
		Bool mine = FALSE, clash = FALSE;
		for( size_t at = 0; at < placed.size(); ++at )
		{
			const MetaMapRec *p = placed[ at ];
			mine = mine || p == map;
			clash = clash || ( p->m_usableIn != COMMANDUSABLE_NONE && p->m_key == map->m_key &&
				p->m_modState == map->m_modState && p->m_transition == map->m_transition );
		}
		if( mine || !clash )
			continue;
		DEBUG_LOG(( "HOTKEYS: %s gives its key to scheme %d\n", findGameMessageNameByType( map->m_meta ), scheme ));
		map->m_key = MK_NONE;
		map->m_usableIn = COMMANDUSABLE_NONE;
	}
}

//-------------------------------------------------------------------------------------------------
UnicodeString MetaMap_formatChord( MappableKeyType key, MappableKeyModState mods, CommandUsableInType usable )
{
	if( usable == COMMANDUSABLE_NONE )
		return UnicodeString::TheEmptyString;

	UnicodeString text;
	if( ( mods & CTRL ) != 0 )
		text.concat( UnicodeString( u"Ctrl" ) );
	if( ( mods & ALT ) != 0 )
	{
		if( !text.isEmpty() )
			text.concat( UnicodeString( u" + " ) );
		text.concat( UnicodeString( u"Alt" ) );
	}
	if( ( mods & SHIFT ) != 0 )
	{
		if( !text.isEmpty() )
			text.concat( UnicodeString( u" + " ) );
		text.concat( UnicodeString( u"Shift" ) );
	}
	if( key != MK_NONE )
	{
		const char *token = NULL;
		for( const LookupListRec *rec = KeyNames; rec->name != NULL; ++rec )
		{
			if( rec->value == (Int)key )
			{
				token = rec->name;
				break;
			}
		}
		UnicodeString keyText;
		if( token != NULL && strncmp( token, "KEY_", 4 ) == 0 )
		{
			const char *rest = token + 4;
			if( strcmp( rest, "ESC" ) == 0 )
				keyText = UnicodeString( u"Esc" );
			else if( strcmp( rest, "SPACE" ) == 0 )
				keyText = UnicodeString( u"Space" );
			else if( strcmp( rest, "ENTER" ) == 0 )
				keyText = UnicodeString( u"Enter" );
			else if( strcmp( rest, "BACKSPACE" ) == 0 )
				keyText = UnicodeString( u"Backspace" );
			else if( strcmp( rest, "TAB" ) == 0 )
				keyText = UnicodeString( u"Tab" );
			else if( strcmp( rest, "PGUP" ) == 0 )
				keyText = UnicodeString( u"Page Up" );
			else if( strcmp( rest, "PGDN" ) == 0 )
				keyText = UnicodeString( u"Page Down" );
			else
				keyText.translate( AsciiString( rest ) );
		}
		else
			keyText = UnicodeString( u"Key" );
		if( !text.isEmpty() )
			text.concat( UnicodeString( u" + " ) );
		text.concat( keyText );
	}
	return text;
}

//-------------------------------------------------------------------------------------------------
UnicodeString MetaMap_chordLabel( GameMessage::Type meta )
{
	if( TheMetaMap == NULL )
		return UnicodeString( u"Ctrl" );
	for( const MetaMapRec *rec = TheMetaMap->getFirstMetaMapRec(); rec; rec = rec->m_next )
	{
		if( rec->m_meta == meta )
			return MetaMap_formatChord( rec->m_key, rec->m_modState, rec->m_usableIn );
	}
	return UnicodeString( u"Ctrl" );
}

//-------------------------------------------------------------------------------------------------
/*static */ void MetaMap::parseMetaMap(INI* ini)
{
	// read and ignore the meta-map name
	const char *c = ini->getNextToken();

	GameMessage::Type t = TheMetaMap->findGameMessageMetaType(c);
	if (t == GameMessage::MSG_INVALID)
	{
		// a hotkey file written for another build names a command this one lacks: read its lines into
		// nothing and go on, where retail refused to start
		DEBUG_LOG(("HOTKEY FILE '%s' line %u: no command is called '%s', its key is left out\n",
			ini->getFilename().str(), ini->getLineNum(), c));
		MetaMapRec *leftOut = newInstance(MetaMapRec);
		ini->initFromINI(leftOut, TheMetaMapFieldParseTable);
		leftOut->deleteInstance();
		return;
	}

	MetaMapRec *map = TheMetaMap->getMetaMapRec(t);
	if (map == NULL)
		throw INI_INVALID_DATA;

	ini->initFromINI(map, TheMetaMapFieldParseTable);
}

//-------------------------------------------------------------------------------------------------
/*static*/ void INI::parseMetaMapDefinition( INI* ini )
{
	MetaMap::parseMetaMap(ini);
}


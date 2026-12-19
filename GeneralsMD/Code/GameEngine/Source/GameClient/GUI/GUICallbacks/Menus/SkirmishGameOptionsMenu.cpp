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
// FILE: SkirmishGameOptionsMenu.cpp
// Author: Chris Brue, August 2002
// Description: Lan Game Options Menu
///////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine
#include "Lib/Clock.h"


#include "Common/BattleHonors.h"
#include "Common/FileSystem.h"
#include "Common/GameEngine.h"
#include "Common/PlayerTemplate.h"
#include "Common/QuotedPrintable.h"
#include "Common/RandomValue.h"
#include "Common/RandomMapGenerator.h"
#include "Common/SkirmishBattleHonors.h"
#include "Common/SkirmishPreferences.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/AodDirector.h"
#include "GameLogic/KothDirector.h"
#include "GameLogic/DeathmatchDirector.h"
#include "GameClient/AnimateWindowManager.h"
#include "GameClient/CampaignManager.h"
#include "GameClient/WindowLayout.h"
#include "GameClient/Gadget.h"
#include "GameClient/Shell.h"
#include "GameClient/ShellHooks.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/GadgetCheckBox.h"
#include "GameClient/GadgetComboBox.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetSlider.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/UIStyle.h"
#include "GameClient/MapUtil.h"
#include "GameClient/Mouse.h"
#include "GameClient/GameWindowTransitions.h"
#include "GameNetwork/GameSpy/LobbyUtils.h"

#include "Common/MultiplayerSettings.h"
#include "GameClient/GameText.h"
#include "GameClient/CDCheck.h"
#include "GameClient/ExtendedMessageBox.h"
#include "GameClient/MessageBox.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/GUIUtil.h"
#include "GameClient/Display.h"
#include "GameClient/Image.h"
#include "GameClient/GameFont.h"
#include "GameNetwork/IPEnumeration.h"
#include "WWDownload/Registry.h"

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif

SkirmishGameInfo *TheSkirmishGameInfo = NULL;

// The main menu's Direct Strike button opens this room in that mode, its Skirmish button in the
// classic one (MainMenu.cpp).  The match is GAME_SKIRMISH either way; the lane map makes the mode.
Bool skirmishDirectStrike = FALSE;
// Its Apocalypse button opens the classic room on a generated Apocalypse map, which makes that mode
// (ApocalypseDirector): no map choice, four seats at most, a fresh map for every match.
Bool skirmishApocalypse = FALSE;
// And its Art of Defense card the same way (AodDirector, the owner 2026-11-28): the player alone, no map
// choice, a fresh generated map for every match.
Bool skirmishAod = FALSE;
// And its King of the Hill card (KothDirector): any seats, no map choice, a fresh generated map for every match.
Bool skirmishKoth = FALSE;
// And its Deathmatch card (DeathmatchDirector): a classic room, any map, with the kill target and time limit.
Bool skirmishDeathmatch = FALSE;

// window ids ------------------------------------------------------------------------------
static NameKeyType parentSkirmishGameOptionsID = NAMEKEY_INVALID;
static NameKeyType textEntryPlayerNameID = NAMEKEY_INVALID;
static NameKeyType comboBoxPlayerID[MAX_SLOTS] = { NAMEKEY_INVALID,NAMEKEY_INVALID,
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

static NameKeyType textEntryMapDisplayID = NAMEKEY_INVALID;
static NameKeyType buttonExitID = NAMEKEY_INVALID;
static NameKeyType buttonStartID = NAMEKEY_INVALID;
static NameKeyType buttonSelectMapID = NAMEKEY_INVALID;
static NameKeyType buttonResetID = NAMEKEY_INVALID;
static NameKeyType windowMapID = NAMEKEY_INVALID;
static NameKeyType comboBoxGameSpeedID = NAMEKEY_INVALID;
static NameKeyType comboBoxSuperweaponsID = NAMEKEY_INVALID;
static NameKeyType comboBoxStartingCashID = NAMEKEY_INVALID;
static NameKeyType comboBoxUnitLimitID = NAMEKEY_INVALID;
static NameKeyType checkBoxDayNightID = NAMEKEY_INVALID;
static NameKeyType checkBoxSupplyRegrowID = NAMEKEY_INVALID;
static NameKeyType checkBoxExtremeAIID = NAMEKEY_INVALID;
static NameKeyType checkBoxAISurrenderID = NAMEKEY_INVALID;
static NameKeyType checkBoxFearlessAIID = NAMEKEY_INVALID;
static NameKeyType comboBoxIncomeSharingID = NAMEKEY_INVALID;
static NameKeyType comboBoxTechRespawnID = NAMEKEY_INVALID;
static NameKeyType comboBoxSupplyPileLimitID = NAMEKEY_INVALID;

// Window Pointers ------------------------------------------------------------------------
static GameWindow *parentSkirmishGameOptions = NULL;
static GameWindow *buttonExit = NULL;
// the battle honours and career record, opened over the seats by the Record button, over a veil
// that dims the rest of the room
static GameWindow *recordPopover = NULL;
static GameWindow *recordVeil = NULL;
static NameKeyType buttonRecordID = NAMEKEY_INVALID;
static NameKeyType buttonRecordCloseID = NAMEKEY_INVALID;

static void showRecord( Bool show )
{
	// A combo box that has dropped its list moves itself to the front of the seat table for good
	// (GadgetComboBox's bringComboToFront), past the veil and the record declared after it, so they
	// come back to the front each time they open.
	if ( show )
	{
		recordVeil->winBringToTop();
		recordPopover->winBringToTop();
	}
	recordVeil->winHide( !show );
	recordPopover->winHide( !show );
}

// The open record is modal: a click on it never reaches the room under it.  Keys still go up to the
// room, so Escape closes it.
static WindowMsgHandledType recordPopoverInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	return msg == GWM_CHAR ? MSG_IGNORED : MSG_HANDLED;
}

// The presets, opened by the Presets button over the foot of the seats, under the record's veil.
static GameWindow *presetPopover = NULL;
static GameWindow *presetList = NULL;
static NameKeyType buttonPresetsID = NAMEKEY_INVALID;
static NameKeyType buttonPresetsCloseID = NAMEKEY_INVALID;
static Int selectedCustomPreset = -1;	///< the custom slot Load, Save and Clear act on
static void showCustomButtons( void );

static void showPresets( Bool show )
{
	if ( show )
	{
		recordVeil->winBringToTop();
		presetPopover->winBringToTop();
		GadgetListBoxSetSelected( presetList, -1 );	// so the row picked last time picks again
		selectedCustomPreset = -1;
		showCustomButtons();
	}
	recordVeil->winHide( !show );
	presetPopover->winHide( !show );
}

// a click on the dimmed room beside the record or the presets closes them, and goes no further
static WindowMsgHandledType recordVeilInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	if ( msg == GWM_CHAR )
		return MSG_IGNORED;
	if ( msg == GWM_LEFT_UP )
	{
		showRecord( FALSE );
		if ( presetPopover )
			showPresets( FALSE );
	}
	return MSG_HANDLED;
}

/** A big game in one pick. The local player keeps the first seat, his name, army and colour, and
	sits on the first team; every other seat of the preset is a computer on a random army and colour,
	the rest are closed. A map with a start spot for every seat stays; one with too few gives way to
	a generated map for them (GenerateMapForCrowdedRoom, then FitRandomMapToRoom as the seat count
	changes). */
enum { PRESET_MIXED = -1, PRESET_MAX_TEAMS = 8 };
static const Int PRESET_HARD = SLOT_BRUTAL_AI;							// the rung the menu calls Hard
static const Int PRESET_BRUTAL = AILevelAboveHardRating[ 0 ];	// the first above it
static const Int PRESET_MIX[] = { SLOT_EASY_AI, SLOT_MED_AI, PRESET_HARD, PRESET_BRUTAL };
struct SkirmishPreset
{
	const char *label;
	Int teams[ PRESET_MAX_TEAMS ];	///< seats a team, the local player's first; a free-for-all is one entry
	Bool freeForAll;
	Int allies;										///< the local player's team mates' pick (SlotApplyPick), or PRESET_MIXED
	Int enemies;
};
// In groups by seats, smallest first; the list heads each group with its count.
static const SkirmishPreset theSkirmishPresets[] =
{
	{ "GUI:SkirmishPreset7v1",         { 1, 7 },                    FALSE, PRESET_HARD,   PRESET_HARD },
	{ "GUI:SkirmishPreset4v4",         { 4, 4 },                    FALSE, SLOT_MED_AI,   SLOT_MED_AI },
	{ "GUI:SkirmishPresetFFA8",        { 8 },                       TRUE,  PRESET_MIXED,  PRESET_MIXED },
	{ "GUI:SkirmishPreset2x4",         { 2, 2, 2, 2 },              FALSE, SLOT_MED_AI,   SLOT_MED_AI },

	{ "GUI:SkirmishPreset11v1",        { 1, 11 },                   FALSE, PRESET_HARD,   PRESET_HARD },
	{ "GUI:SkirmishPreset6v6",         { 6, 6 },                    FALSE, PRESET_HARD,   PRESET_HARD },
	{ "GUI:SkirmishPresetFFA12",       { 12 },                      TRUE,  PRESET_MIXED,  PRESET_MIXED },
	{ "GUI:SkirmishPreset3x4",         { 4, 4, 4 },                 FALSE, SLOT_MED_AI,   SLOT_MED_AI },

	{ "GUI:SkirmishPreset15v1",        { 1, 15 },                   FALSE, PRESET_HARD,   PRESET_HARD },
	{ "GUI:SkirmishPreset8v8",         { 8, 8 },                    FALSE, PRESET_HARD,   PRESET_HARD },
	{ "GUI:SkirmishPresetFFA16",       { 16 },                      TRUE,  PRESET_MIXED,  PRESET_MIXED },
	{ "GUI:SkirmishPreset4x4",         { 4, 4, 4, 4 },              FALSE, SLOT_MED_AI,   SLOT_MED_AI },

	{ "GUI:SkirmishPreset23v1",        { 1, 23 },                   FALSE, PRESET_HARD,   PRESET_HARD },
	{ "GUI:SkirmishPreset12v12",       { 12, 12 },                  FALSE, PRESET_HARD,   PRESET_HARD },
	{ "GUI:SkirmishPresetFFA24",       { 24 },                      TRUE,  PRESET_MIXED,  PRESET_MIXED },
	{ "GUI:SkirmishPreset3x8",         { 8, 8, 8 },                 FALSE, SLOT_MED_AI,   SLOT_MED_AI },

	{ "GUI:SkirmishPreset31v1",        { 1, 31 },                   FALSE, PRESET_HARD,   PRESET_HARD },
	{ "GUI:SkirmishPreset16v16",       { 16, 16 },                  FALSE, PRESET_HARD,   PRESET_HARD },
	{ "GUI:SkirmishPreset16v16Brutal", { 16, 16 },                  FALSE, PRESET_BRUTAL, PRESET_BRUTAL },
	{ "GUI:SkirmishPresetFFA32",       { 32 },                      TRUE,  PRESET_MIXED,  PRESET_MIXED },
	{ "GUI:SkirmishPreset4Teams",      { 8, 8, 8, 8 },              FALSE, SLOT_MED_AI,   SLOT_MED_AI },
	{ "GUI:SkirmishPreset8Teams",      { 4, 4, 4, 4, 4, 4, 4, 4 },  FALSE, PRESET_MIXED,  PRESET_MIXED },
	{ "GUI:SkirmishPresetLastStand",   { 2, 30 },                   FALSE, PRESET_HARD,   PRESET_HARD },
	{ "GUI:SkirmishPreset4v28",        { 4, 28 },                   FALSE, SLOT_MED_AI,   SLOT_EASY_AI },
	{ "GUI:SkirmishPreset3Way",        { 11, 11, 10 },              FALSE, SLOT_MED_AI,   SLOT_MED_AI },
};

static Int presetSeats( const SkirmishPreset &preset )
{
	Int seats = 0;
	for ( Int team = 0; team < PRESET_MAX_TEAMS; ++team )
		seats += preset.teams[ team ];
	return seats;
}

/* Four custom slots, the player's own: the room as it stands (seats, map, the rules the room keeps)
	saved under Custom<n> keys in SkirmishPresets.ini in the user's data folder, beside Skirmish.ini,
	in the keys and forms Skirmish.ini uses for the same things. A click on an empty slot saves the
	room into it; a click on a saved one picks it for Load, Save (over it) and Clear, and a double
	click loads it. */
enum { CUSTOM_PRESETS = 4, CUSTOM_PRESET_ROW = 1000 };
static const char *const theCustomPresetFile = "SkirmishPresets.ini";
static GameWindow *presetLoadButton = NULL;
static GameWindow *presetSaveButton = NULL;
static GameWindow *presetClearButton = NULL;
static NameKeyType presetLoadID = NAMEKEY_INVALID;
static NameKeyType presetSaveID = NAMEKEY_INVALID;
static NameKeyType presetClearID = NAMEKEY_INVALID;
static Int chosenGameSpeedPercent( void );
static void populateGameSpeedComboBox( Int percent );
void updateSkirmishGameOptions( void );

static AsciiString customKey( Int slot, const char *field )
{
	AsciiString key;
	key.format( "Custom%d%s", slot + 1, field );
	return key;
}

// StartShrouded is the retired Hidden Map box's, nothing reads it; a cleared slot still drops an old one
static const char *const theCustomFields[] = { "SlotList", "Map", "Players", "StartingCash", "Superweapons",
	"UnitLimit", "StartShrouded", "DayNight", "SupplyRegrow", "ExtremeAI", "AISurrender", "FearlessAI", "IncomeSharing", "TechRespawn", "SupplyPileLimit", "GameSpeed" };

/// seats in the slot, 0 when it is empty
static Int customPresetPlayers( const UserPreferences &pref, Int slot )
{
	if ( pref.getAsciiString( customKey( slot, "SlotList" ), AsciiString::TheEmptyString ).isEmpty() )
		return 0;
	return max( 1, pref.getInt( customKey( slot, "Players" ), 1 ) );
}

static void saveCustomPreset( Int slot )
{
	UserPreferences pref;
	pref.load( theCustomPresetFile );
	// the replay's form of the slot list has no length to fit, so a full room of 32 always goes in
	pref.setAsciiString( customKey( slot, "SlotList" ), GameInfoToReplayString( TheSkirmishGameInfo ) );
	pref.setAsciiString( customKey( slot, "Map" ), AsciiStringToQuotedPrintable( TheSkirmishGameInfo->getMap() ) );
	pref.setInt( customKey( slot, "Players" ), TheSkirmishGameInfo->getNumNonObserverPlayers() );
	pref.setInt( customKey( slot, "StartingCash" ), TheSkirmishGameInfo->getStartingCash().countMoney() );
	pref.setInt( customKey( slot, "Superweapons" ), TheSkirmishGameInfo->getSuperweaponRestriction() );
	pref.setInt( customKey( slot, "UnitLimit" ), TheSkirmishGameInfo->getUnitLimit() );
	pref.setInt( customKey( slot, "DayNight" ), TheSkirmishGameInfo->getDayNight() ? 1 : 0 );
	pref.setInt( customKey( slot, "SupplyRegrow" ), TheSkirmishGameInfo->getSupplyRegrow() ? 1 : 0 );
	pref.setInt( customKey( slot, "ExtremeAI" ), TheSkirmishGameInfo->getExtremeAI() ? 1 : 0 );
	pref.setInt( customKey( slot, "AISurrender" ), TheSkirmishGameInfo->getAISurrender() ? 1 : 0 );
	pref.setInt( customKey( slot, "FearlessAI" ), TheSkirmishGameInfo->getFearlessAI() ? 1 : 0 );
	pref.setInt( customKey( slot, "IncomeSharing" ), TheSkirmishGameInfo->getIncomeSharing() );
	pref.setInt( customKey( slot, "TechRespawn" ), TheSkirmishGameInfo->getTechRespawn() );
	pref.setInt( customKey( slot, "SupplyPileLimit" ), TheSkirmishGameInfo->getSupplyPileLimit() );
	pref.setInt( customKey( slot, "GameSpeed" ), chosenGameSpeedPercent() );
	pref.write();
}

static void clearCustomPreset( Int slot )
{
	UserPreferences pref;
	pref.load( theCustomPresetFile );
	for ( Int f = 0; f < (Int)ARRAY_SIZE( theCustomFields ); ++f )
		pref.erase( customKey( slot, theCustomFields[ f ] ) );
	pref.write();
}

/// TRUE when the slot held a room; the local player keeps his name, the rest is the slot's
static Bool loadCustomPreset( Int slot )
{
	UserPreferences pref;
	pref.load( theCustomPresetFile );
	const AsciiString slots = pref.getAsciiString( customKey( slot, "SlotList" ), AsciiString::TheEmptyString );
	if ( slots.isEmpty() )
		return FALSE;
	const UnicodeString name = TheSkirmishGameInfo->getConstSlot( 0 )->getName();
	const AsciiString mapBefore = TheSkirmishGameInfo->getMap();
	ParseAsciiStringToGameInfo( TheSkirmishGameInfo, slots );
	TheSkirmishGameInfo->getSlot( 0 )->setName( name );
	// a new match from the same seats, as the room's own init draws one
	TheSkirmishGameInfo->setSeed( ( TheGlobalData->m_fixedSeed >= 0 ) ? TheGlobalData->m_fixedSeed : Clock_Milliseconds_Coarse() );

	Money cash;
	cash.deposit( (UnsignedInt)pref.getInt( customKey( slot, "StartingCash" ), TheMultiplayerSettings->getDefaultStartingMoney().countMoney() ), FALSE );
	TheSkirmishGameInfo->setStartingCash( TheMultiplayerSettings->getListedStartingMoney( cash.countMoney() ) );
	TheSkirmishGameInfo->setSuperweaponRestriction( (UnsignedShort)pref.getInt( customKey( slot, "Superweapons" ), SUPERWEAPONS_ALLOW ) );
	TheSkirmishGameInfo->setUnitLimit( pref.getInt( customKey( slot, "UnitLimit" ), 0 ) );
	TheSkirmishGameInfo->setStartShrouded( FALSE );	// an old preset's slot list may carry SH=1; no room starts black
	TheSkirmishGameInfo->setDayNight( pref.getInt( customKey( slot, "DayNight" ), 0 ) != 0 );
	TheSkirmishGameInfo->setSupplyRegrow( pref.getInt( customKey( slot, "SupplyRegrow" ), 1 ) != 0 );
	TheSkirmishGameInfo->setExtremeAI( pref.getInt( customKey( slot, "ExtremeAI" ), 0 ) != 0 );
	TheSkirmishGameInfo->setAISurrender( pref.getInt( customKey( slot, "AISurrender" ), 1 ) != 0 );
	TheSkirmishGameInfo->setFearlessAI( pref.getInt( customKey( slot, "FearlessAI" ), 0 ) != 0 );
	TheSkirmishGameInfo->setIncomeSharing( pref.getInt( customKey( slot, "IncomeSharing" ), INCOME_SHARING_OFF ) );
	TheSkirmishGameInfo->setTechRespawn( pref.getInt( customKey( slot, "TechRespawn" ), 0 ) );
	TheSkirmishGameInfo->setSupplyPileLimit( pref.getInt( customKey( slot, "SupplyPileLimit" ), 0 ) );
	populateGameSpeedComboBox( pref.getInt( customKey( slot, "GameSpeed" ), PLAYER_GAME_SPEED_PERCENT_DEFAULT ) );

	// the saved map; a generated one is built again from its name for the seats now in the room
	AsciiString map = QuotedPrintableToAsciiString( pref.getAsciiString( customKey( slot, "Map" ), AsciiString::TheEmptyString ) );
	map.trim();
	if ( isGeneratedMapPath( map ) )
	{
		AsciiString staged;
		if ( restageRandomMap( map, max( 2, TheSkirmishGameInfo->getNumNonObserverPlayers() ), staged ) )
			map = staged;
		map.toLower();
		TheMapCache->updateCache();
	}
	const MapMetaData *md = map.isEmpty() ? NULL : TheMapCache->findMap( map );
	if ( md == NULL )
	{
		map = mapBefore;	// a map no longer installed leaves the room on the one it had
		md = TheMapCache->findMap( map );
	}
	TheSkirmishGameInfo->setMap( map );
	TheSkirmishGameInfo->setMapCRC( md ? md->m_CRC : 0 );
	TheSkirmishGameInfo->setMapSize( md ? md->m_filesize : 0 );
	TheSkirmishGameInfo->getSlot( 0 )->setMapAvailability( TRUE );
	return TRUE;
}

static void showCustomButtons( void )
{
	UserPreferences pref;
	pref.load( theCustomPresetFile );
	const Bool saved = selectedCustomPreset >= 0 && customPresetPlayers( pref, selectedCustomPreset ) > 0;
	if ( presetLoadButton )
		presetLoadButton->winEnable( saved );
	if ( presetSaveButton )
		presetSaveButton->winEnable( selectedCustomPreset >= 0 );
	if ( presetClearButton )
		presetClearButton->winEnable( saved );
}

/// a group's heading in the layouts' green, item data -1, then its presets indented under it
static void fillPresetList( void )
{
	GadgetListBoxReset( presetList );
	// a list box drops the rows past its length; every preset and a heading a group, and the custom slots
	GadgetListBoxSetListLength( presetList, 2 * (Int)ARRAY_SIZE( theSkirmishPresets ) + 2 * CUSTOM_PRESETS );
	const Color color = presetList->winGetEnabledTextColor();

	// the player's own first
	{
		UserPreferences pref;
		pref.load( theCustomPresetFile );
		Int row = GadgetListBoxAddEntryText( presetList, TheGameText->fetch( "GUI:SkirmishPresetCustomGroup" ), UIStyle::ACTIVE, -1, 0 );
		GadgetListBoxSetItemData( presetList, (void *)(intptr_t)-1, row );
		for ( Int slot = 0; slot < CUSTOM_PRESETS; ++slot )
		{
			const Int players = customPresetPlayers( pref, slot );
			UnicodeString line( u"    " ), text;
			if ( players > 0 )
			{
				text.format( TheGameText->fetch( "GUI:SkirmishPresetCustom" ), slot + 1, players );
				AsciiString map = QuotedPrintableToAsciiString( pref.getAsciiString( customKey( slot, "Map" ), AsciiString::TheEmptyString ) );
				map.trim();
				const MapMetaData *md = isGeneratedMapPath( map ) ? NULL : TheMapCache->findMap( map );
				text.concat( u", " );
				text.concat( md ? md->m_displayName : TheGameText->fetch( "GUI:SkirmishPresetCustomGenerated" ) );
			}
			else
				text.format( TheGameText->fetch( "GUI:SkirmishPresetCustomEmpty" ), slot + 1 );
			line.concat( text );
			row = GadgetListBoxAddEntryText( presetList, line, players > 0 ? color : UIStyle::MUTED, -1, 0 );
			GadgetListBoxSetItemData( presetList, (void *)(intptr_t)( CUSTOM_PRESET_ROW + slot ), row );
		}
	}

	Int group = 0;
	for ( Int i = 0; i < (Int)ARRAY_SIZE( theSkirmishPresets ); ++i )
	{
		const Int seats = presetSeats( theSkirmishPresets[ i ] );
		if ( seats != group )
		{
			group = seats;
			UnicodeString heading;
			heading.format( TheGameText->fetch( "GUI:SkirmishPresetGroup" ), seats );
			const Int row = GadgetListBoxAddEntryText( presetList, heading, UIStyle::ACTIVE, -1, 0 );
			GadgetListBoxSetItemData( presetList, (void *)(intptr_t)-1, row );
		}
		UnicodeString line( u"    " );
		line.concat( TheGameText->fetch( theSkirmishPresets[ i ].label ) );
		const Int row = GadgetListBoxAddEntryText( presetList, line, color, -1, 0 );
		GadgetListBoxSetItemData( presetList, (void *)(intptr_t)i, row );
	}
}

static void applySkirmishPreset( const SkirmishPreset &preset )
{
	Int seat = 0;
	for ( Int team = 0; team < PRESET_MAX_TEAMS && preset.teams[ team ] > 0; ++team )
	{
		for ( Int n = 0; n < preset.teams[ team ] && seat < MAX_SLOTS; ++n, ++seat )
		{
			GameSlot *slot = TheSkirmishGameInfo->getSlot( seat );
			if ( seat > 0 )	// the local player keeps his seat as it is
			{
				Int pick = team == 0 && !preset.freeForAll ? preset.allies : preset.enemies;
				if ( pick == PRESET_MIXED )
					pick = PRESET_MIX[ seat % ARRAY_SIZE( PRESET_MIX ) ];
				SlotApplyPick( slot, pick );	// a new state takes the seat's team away, so the team goes in after
			}
			slot->setTeamNumber( preset.freeForAll ? -1 : team );
			if ( seat == 0 )
				continue;
			slot->setPlayerTemplate( PLAYERTEMPLATE_RANDOM );
			slot->setColor( -1 );
			slot->setStartPos( -1 );
			slot->setHandicap( HANDICAP_FULL );
		}
	}
	for ( ; seat < MAX_SLOTS; ++seat )
		TheSkirmishGameInfo->getSlot( seat )->setState( SLOT_CLOSED );
}
static GameWindow *buttonStart = NULL;
static GameWindow *buttonSelectMap = NULL;
static GameWindow *textEntryMapDisplay = NULL;
static GameWindow *buttonReset = NULL;
static GameWindow *windowMap = NULL;
static GameWindow *textEntryPlayerName = NULL;
static GameWindow *comboBoxSuperweapons = NULL;
static GameWindow *comboBoxStartingCash = NULL;
static GameWindow *comboBoxUnitLimit = NULL;
static GameWindow *checkBoxDayNight = NULL;
static GameWindow *checkBoxSupplyRegrow = NULL;
static GameWindow *checkBoxExtremeAI = NULL;
static GameWindow *checkBoxAISurrender = NULL;
static GameWindow *checkBoxFearlessAI = NULL;
static GameWindow *comboBoxIncomeSharing = NULL;
static GameWindow *comboBoxTechRespawn = NULL;
static GameWindow *comboBoxSupplyPileLimit = NULL;
static GameWindow *comboBoxPlayer[MAX_SLOTS] = {NULL,NULL,NULL,NULL,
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

WindowLayout *skirmishMapSelectLayout = NULL;

static Int	initialGadgetDelay = 2;
static Bool justEntered = FALSE;
static Bool buttonPushed = FALSE;
static Bool stillNeedsToSetOptions = FALSE;
void skirmishUpdateSlotList( void );
void skirmishPositionStartSpots( void );
static void populateSkirmishBattleHonors( void );
// The game speed combo, in percent of retail: 1.0x, 1.25x, 1.5x, 2.0x.  It is the fork's control, so
// a stock SkirmishGameOptionsMenu.wnd that wins over Run/Window has none and plays at the default.
// The old game speed dropdown's "FPS" preference and a TurboMode line are left in the file and
// never read.

static GameWindow *gameSpeedComboBox( void )
{
	return TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, comboBoxGameSpeedID );
}

static Int chosenGameSpeedPercent( void )
{
	GameWindow *combo = gameSpeedComboBox();
	Int selected = -1;
	if ( combo )
		GadgetComboBoxGetSelectedPos( combo, &selected );
	if ( selected < 0 )
		return PLAYER_GAME_SPEED_PERCENT_DEFAULT;
	return ClampPlayerGameSpeedPercent( (Int)(intptr_t)GadgetComboBoxGetItemData( combo, selected ) );
}

static void populateGameSpeedComboBox( Int percent )
{
	GameWindow *combo = gameSpeedComboBox();
	if ( combo == NULL )
		return;
	percent = ClampPlayerGameSpeedPercent( percent );
	GadgetComboBoxReset( combo );
	const Color color = GameMakeColor( 255, 255, 255, 255 );
	for ( Int i = 0; i < PLAYER_GAME_SPEED_COUNT; ++i )
	{
		const Int speed = PLAYER_GAME_SPEED_PERCENTS[ i ];
		UnicodeString text;
		// 1.0x, 1.25x, 1.5x, 2.0x: one decimal unless the second one counts
		if ( speed % 10 == 0 )
			text.format( u"%d.%dx", speed / 100, ( speed % 100 ) / 10 );
		else
			text.format( u"%d.%02dx", speed / 100, speed % 100 );
		const Int row = GadgetComboBoxAddEntry( combo, text, color );
		GadgetComboBoxSetItemData( combo, row, (void *)(intptr_t)speed );
		if ( speed == percent )
			GadgetComboBoxSetSelectedPos( combo, row );
	}
}
Bool doUpdateSlotList = TRUE;

static Int getNextSelectablePlayer(Int start)
{
	if (!TheSkirmishGameInfo->amIHost())
		return -1;
	for (Int j=start; j<MAX_SLOTS; ++j)
	{
		GameSlot *slot = TheSkirmishGameInfo->getSlot(j);
		if (slot && slot->getStartPos() == -1 && (j==TheSkirmishGameInfo->getLocalSlotNum() || slot->isAI()))
		{
			return j;
		}
	}
	return -1;
}

SkirmishPreferences::SkirmishPreferences( void )
{
	// note, the superclass will put this in the right dir automatically, this is just a leaf name
	load("Skirmish.ini");
}

SkirmishPreferences::~SkirmishPreferences()
{
}

AsciiString SkirmishPreferences::getSlotList(void)
{
	return getAsciiString("SlotList", AsciiString::TheEmptyString);
}

void SkirmishPreferences::setSlotList(void)
{
	setAsciiString("SlotList", GameInfoToAsciiString(TheSkirmishGameInfo));
}

UnicodeString SkirmishPreferences::getUserName(void)
{
	UnicodeString ret;
	SkirmishPreferences::const_iterator it = find("UserName");
	if (it == end())
	{
		IPEnumeration IPs;
		ret.translate(IPs.getMachineName());
		return ret;
	}

	ret = QuotedPrintableToUnicodeString(it->second);
	ret.trim();
	if (ret.isEmpty())
	{
		IPEnumeration IPs;
		ret.translate(IPs.getMachineName());
		return ret;
	}
	
	return ret;
}

Int SkirmishPreferences::getPreferredColor(void)
{
	Int ret;
	SkirmishPreferences::const_iterator it = find("Color");
	if (it == end())
	{
		return -1;
	}

	ret = atoi(it->second.str());
	if (ret < -1 || ret >= TheMultiplayerSettings->getNumColors())
		ret = -1;

	return ret;
}

Int SkirmishPreferences::getPreferredFaction(void)
{
	Int ret;
	SkirmishPreferences::const_iterator it = find("PlayerTemplate");
	if (it == end())
	{
		return PLAYERTEMPLATE_RANDOM;
	}

	ret = PlayerTemplateFromPreference(it->second);
	if (!IsValidPlayerTemplatePick(ret))
		ret = PLAYERTEMPLATE_RANDOM;

	if (ret >= 0)
	{
		const PlayerTemplate *fac = ThePlayerTemplateStore->getNthPlayerTemplate(ret);
		if (!fac)
			ret = PLAYERTEMPLATE_RANDOM;
		else if (fac->getStartingBuilding().isEmpty())
			ret = PLAYERTEMPLATE_RANDOM;
	}

	return ret;
}

Bool SkirmishPreferences::usesSystemMapDir(void)
{
	OptionPreferences::const_iterator it = find("UseSystemMapDir");
	if (it == end())
		return TRUE;

	if (strcasecmp(it->second.str(), "yes") == 0) {
		return TRUE;
	}
	return FALSE;
}

AsciiString SkirmishPreferences::getPreferredMap(void)
{
	AsciiString ret;
	SkirmishPreferences::const_iterator it = find("Map");
	if (it == end())
	{
		ret = getDefaultMap(TRUE);
		return ret;
	}

	ret = QuotedPrintableToAsciiString(it->second);
	ret.trim();
	// a mode's generated map is that mode room's, never a classic room's starting map
	if (ret.isEmpty() || !isValidMap(ret, TRUE) || IsDirectStrikeMap(ret) || IsApocalypseMap(ret) || IsAodMap(ret) || IsKothMap(ret))
	{
		ret = getDefaultMap(TRUE);
		return ret;
	}
	
	return ret;
}

static const char superweaponRestrictionKey[] = "SuperweaponRestrict";

Int SkirmishPreferences::getSuperweaponRestriction(void) const
{
  const_iterator it = find(superweaponRestrictionKey);
  if (it == end())
  {
    return SUPERWEAPONS_ALLOW;
  }

  return SuperweaponRestrictionFromPreference( it->second );
}

void SkirmishPreferences::setSuperweaponRestriction( Int restriction )
{
  AsciiString val;
  val.format( "%d", restriction );
  (*this)[superweaponRestrictionKey] = val;
}

static const char startingCashKey[] = "StartingCash";
Money SkirmishPreferences::getStartingCash(void) const
{
  const_iterator it = find(startingCashKey);
  if (it == end())
  {
    return TheMultiplayerSettings->getDefaultStartingMoney();
  }
  
  return TheMultiplayerSettings->getListedStartingMoney( strtoulAsWindows( it->second.str() ) );
}

void SkirmishPreferences::setStartingCash( const Money & startingCash )
{
  AsciiString option;
  
  option.format( "%d", startingCash.countMoney() );
  
  (*this)[startingCashKey] = option;
}



Bool SkirmishPreferences::write(void)
{
	if (!TheSkirmishGameInfo)
		return FALSE;

	AsciiString tmp;

	tmp.format("%d", TheSkirmishGameInfo->getConstSlot(0)->getColor());
	(*this)["Color"] = tmp;

	(*this)["PlayerTemplate"] = PlayerTemplatePreference(TheSkirmishGameInfo->getConstSlot(0)->getPlayerTemplate());
	(*this)["UserName"] = UnicodeStringToQuotedPrintable(TheSkirmishGameInfo->getConstSlot(0)->getName());

	// a Direct Strike room keeps its seats apart and leaves the classic room's map and rules alone
	if (skirmishDirectStrike)
	{
		setAsciiString("DirectStrikeSlotList", GameInfoToAsciiString(TheSkirmishGameInfo));
		return UserPreferences::write();
	}
	// so does an Apocalypse room: its four seats and its generated map are not the classic room's
	if (skirmishApocalypse)
	{
		setAsciiString("ApocalypseSlotList", GameInfoToAsciiString(TheSkirmishGameInfo));
		return UserPreferences::write();
	}
	if (skirmishAod)
	{
		setAsciiString("AodSlotList", GameInfoToAsciiString(TheSkirmishGameInfo));
		setInt("AodLevel", TheSkirmishGameInfo->getAodLevel());
		return UserPreferences::write();
	}
	if (skirmishKoth)
	{
		setAsciiString("KothSlotList", GameInfoToAsciiString(TheSkirmishGameInfo));
		setInt("KothTarget", TheSkirmishGameInfo->getKothTarget());
		setInt("KothMinutes", TheSkirmishGameInfo->getKothMinutes());
		return UserPreferences::write();
	}
	if (skirmishDeathmatch)
	{
		setAsciiString("DeathmatchSlotList", GameInfoToAsciiString(TheSkirmishGameInfo));
		setInt("DeathmatchTarget", TheSkirmishGameInfo->getDeathmatchTarget());
		setInt("DeathmatchMinutes", TheSkirmishGameInfo->getDeathmatchMinutes());
		return UserPreferences::write();
	}

	// read back through QuotedPrintableToAsciiString, whose escape is '_': a generated map's
	// "rmg_v17_..." written as it is came back as garbage and the room fell back to another map
	(*this)["Map"] = AsciiStringToQuotedPrintable(TheSkirmishGameInfo->getMap());

  setStartingCash( TheSkirmishGameInfo->getStartingCash() );
  setSuperweaponRestriction( TheSkirmishGameInfo->getSuperweaponRestriction() );
  setInt( "UnitLimit", TheSkirmishGameInfo->getUnitLimit() );
  setInt( "DayNight", TheSkirmishGameInfo->getDayNight() ? 1 : 0 );
  setInt( "SupplyRegrow", TheSkirmishGameInfo->getSupplyRegrow() ? 1 : 0 );
  setInt( "ExtremeAI", TheSkirmishGameInfo->getExtremeAI() ? 1 : 0 );
  setInt( "AISurrender", TheSkirmishGameInfo->getAISurrender() ? 1 : 0 );
  setInt( "FearlessAI", TheSkirmishGameInfo->getFearlessAI() ? 1 : 0 );
  setInt( "IncomeSharing", TheSkirmishGameInfo->getIncomeSharing() );
  setInt( "TechRespawn", TheSkirmishGameInfo->getTechRespawn() );
  setInt( "SupplyPileLimit", TheSkirmishGameInfo->getSupplyPileLimit() );

	setSlotList();

	setInt("GameSpeed", chosenGameSpeedPercent());

	return UserPreferences::write();
}

/*
static void playerTooltip(GameWindow *window,
													WinInstanceData *instData,
													UnsignedInt mouse)
{
	Int idx = -1;
	for (Int i=1; i<MAX_SLOTS; ++i)
	{
		if (window && window == GadgetComboBoxGetEditBox(comboBoxPlayer[i]))
		{
			idx = i;
			break;
		}
	}
	if (idx == -1)
		return;

	UnicodeString tooltip;
	/// @todo get this to display the correct tooltip for the player field CCB
	tooltip.format(TheGameText->fetch("TOOLTIP:LANPlayer") );
	TheMouse->setCursorTooltip( tooltip );
}
*/

void reallyDoStart( void )
{
	if (TheGameLogic->isInGame())
		TheGameLogic->clearGameData(FALSE);

	// on the game, so the replay's header carries it as a network lobby's does
	TheSkirmishGameInfo->setGameSpeedPercent( chosenGameSpeedPercent() );	// Direct Strike's from its lobby's speed chip
	const Int gameSpeedPercent = TheSkirmishGameInfo->getGameSpeedPercent();
	DEBUG_LOG(("Game speed %d%%: %d logic frames a second\n", gameSpeedPercent, GameEngine_matchFramesPerSecond()));

  TheWritableGlobalData->m_mapName = TheSkirmishGameInfo->getMap();
  // no room offers Hidden Map since 2026-11-25, whatever an old preference or slot list left on the game
  TheSkirmishGameInfo->setStartShrouded( FALSE );
  TheSkirmishGameInfo->startGame(0);

		Bool isSkirmish = TRUE;
	const MapMetaData *md = TheMapCache->findMap(TheSkirmishGameInfo->getMap());
	if (md)
	{
		isSkirmish = md->m_isMultiplayer; // we can now select solo campaign maps in Skirmish.
	}

	if (isSkirmish)
	{
		InitRandom(TheSkirmishGameInfo->getSeed());

		GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_NEW_GAME );
		msg->appendIntegerArgument(GAME_SKIRMISH);
		msg->appendIntegerArgument(DIFFICULTY_NORMAL);	// not really used; just specified so we can add the game speed last
		msg->appendIntegerArgument(0);									// not really used; just specified so we can add the game speed last
		GameEngine_appendNewGameRates( msg, gameSpeedPercent );
	}
	else
	{
		/* A solo campaign map can be launched from the skirmish menu, and it runs as
			 GAME_SINGLE_PLAYER - which is seeded with 0 everywhere else in the game.  EA seeded it
			 with the skirmish lobby's seed here and nowhere else, so the same mission played from the
			 two menus was not the same mission. */
		InitRandom(0);

		/* Nor is it a campaign mission.  The campaign manager still held whatever campaign was played
			 last, so the load picked that campaign's screen and read the briefing of a mission that was
			 not being played - or of none, when that campaign had been played through. */
		TheCampaignManager->setCampaign( AsciiString::TheEmptyString );

		GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_NEW_GAME );
		msg->appendIntegerArgument(GAME_SINGLE_PLAYER);
		msg->appendIntegerArgument(DIFFICULTY_NORMAL);	// not really used; just specified so we can add the game speed last
		msg->appendIntegerArgument(0);									// not really used; just specified so we can add the game speed last
		GameEngine_appendNewGameRates( msg, gameSpeedPercent );
	}
}

static MessageBoxReturnType cancelStartBecauseOfNoCD( void *userData )
{
	buttonPushed = FALSE;
	return MB_RETURN_CLOSE;
}

Bool IsFirstCDPresent(void)
{
#if !defined(_INTERNAL) && !defined(_DEBUG)
	return TheFileSystem->areMusicFilesOnCD();
#else
	return TRUE;
#endif
}

static MessageBoxReturnType checkCDCallback( void *userData )
{
	if (!IsFirstCDPresent())
	{
		return (IsFirstCDPresent())?MB_RETURN_CLOSE:MB_RETURN_KEEPOPEN;
	}
	else
	{
		gameStartCallback callback = (gameStartCallback)userData;
		if (callback)
			callback();
		return MB_RETURN_CLOSE;
	}
}

void CheckForCDAtGameStart( gameStartCallback callback )
{
	if (!IsFirstCDPresent())
	{
		// popup a dialog asking for a CD
		ExMessageBoxOkCancel(TheGameText->fetch("GUI:InsertCDPrompt"), TheGameText->fetch("GUI:InsertCDMessage"),
			(void *)callback, checkCDCallback, cancelStartBecauseOfNoCD);
	}
	else
	{
		callback();
	}
}

Bool sandboxOk = FALSE;
static void startPressed(void)
{
	// a fresh island for every match, its seed in the map's name for the replay
	if (skirmishDirectStrike)
	{
		SetDirectStrikeMap(TheSkirmishGameInfo);
		FitDirectStrikeRoom(TheSkirmishGameInfo);
	}
	// and a fresh Apocalypse map for the seats as they stand
	if (skirmishApocalypse)
	{
		FitApocalypseRoom(TheSkirmishGameInfo, APOCALYPSE_SKIRMISH_SEATS);
		SetApocalypseMap(TheSkirmishGameInfo);
	}
	// an Art of Defense map of its own seed for every match, the player alone
	if (skirmishAod)
	{
		FitAodRoom(TheSkirmishGameInfo, AOD_SKIRMISH_SEATS);
		SetAodMap(TheSkirmishGameInfo);
	}
	// and a hill of its own seed for the seats as they stand
	if (skirmishKoth)
	{
		FitKothRoom(TheSkirmishGameInfo);
		SetKothMap(TheSkirmishGameInfo);
	}

	if (FitRandomMapToRoom(TheSkirmishGameInfo))
	{
		if (skirmishApocalypse)
			FitApocalypseRoom(TheSkirmishGameInfo, APOCALYPSE_SKIRMISH_SEATS);	// a restaged map clears the start spots; the seats keep 1..n
		if (skirmishAod)
			FitAodRoom(TheSkirmishGameInfo, AOD_SKIRMISH_SEATS);	// the same: lane n is start n's
		skirmishPositionStartSpots();
		skirmishUpdateSlotList();
	}

	Bool isReady = FALSE;
	Int playerCount = TheSkirmishGameInfo->getNumPlayers();
	AsciiString lowerMap = TheSkirmishGameInfo->getMap();
	lowerMap.toLower();
	std::map<AsciiString, MapMetaData>::iterator it = TheMapCache->find(lowerMap);
	if (it == TheMapCache->end())
	{
		buttonPushed = FALSE;
		MessageBoxOk(TheGameText->fetch("GUI:ErrorStartingGame"), TheGameText->fetch("GUI:CantFindMap"), NULL);
		return;	// EA fell through to it->second on end() here
	}
	MapMetaData mmd = it->second;
	if(playerCount > mmd.m_numPlayers)
	{
		buttonPushed = FALSE;
		UnicodeString msg;
		msg.format(TheGameText->fetch("GUI:TooManyPlayers"), mmd.m_numPlayers);
		MessageBoxOk(TheGameText->fetch("GUI:ErrorStartingGame"), msg, NULL);
	}
	/*
  else if (playerCount < 2 && !sandboxOk)
  {
		sandboxOk = TRUE;
		MessageBoxOk(TheGameText->fetch("GUI:ErrorStartingGame"), TheGameText->fetch("GUI:SandboxWarning"), NULL);
  }
	*/
	else
	{
		isReady = TRUE;
	}
	
	if(isReady)
	{
		CheckForCDAtGameStart( reallyDoStart );
	}

}//void startPressed(void)

/////////////////////////////////////////////////////
// MapSelectorTooltip - shows tooltips for the tech buildings 
//											and supply depots
// Added By : Sadullah Nader
/////////////////////////////////////////////////////
void MapSelectorTooltip(GameWindow *window,
												WinInstanceData *instData,
												UnsignedInt mouse)
{
	Int x, y;
	x = LOLONGTOSHORT(mouse);
	y = HILONGTOSHORT(mouse);

	Int pixelX, pixelY;
	window->winGetScreenPosition(&pixelX, &pixelY);

	const Image *image = TheMappedImageCollection->findImageByName("TecBuilding");
	const Image *image2 = TheMappedImageCollection->findImageByName("Cash");


	ICoord2DList::iterator it = TheSupplyAndTechImageLocations.m_techPosList.begin();
	ICoord2DList::iterator it2 = TheSupplyAndTechImageLocations.m_supplyPosList.begin();
	
	if( image )
	{
		// Check to see if we mouse over a tech building 
		while(it != TheSupplyAndTechImageLocations.m_techPosList.end())
		{
			if ((x > (pixelX + it->x) && x < (pixelX + it->x + SUPPLY_TECH_SIZE)) 
				  && ( y > (pixelY + it->y) && y < (pixelY + it->y + SUPPLY_TECH_SIZE)))
			{
				TheMouse->setCursorTooltip( TheGameText->fetch("TOOLTIP:TechBuilding"), -1, NULL); //, 1.5f
				return;
			}
			it++;
		}
	}

	if (image2)
	{
		// Check to see if we mouse over a supply dock
		while (it2 != TheSupplyAndTechImageLocations.m_supplyPosList.end())
		{
			if ((x > (pixelX + it2->x) && x < (pixelX + it2->x + SUPPLY_TECH_SIZE))
					 && ( y > (pixelY + it2->y) && y < (pixelY + it2->y + SUPPLY_TECH_SIZE)))
			{
				TheMouse->setCursorTooltip( TheGameText->fetch("TOOLTIP:SupplyDock"), -1, NULL); // , 1.5f
				break;
			}
			it2++;
		}
	}
	
}


void positionStartSpotControls( GameWindow *win, GameWindow *mapWindow, Coord3D *pos, MapMetaData *mmd, GameWindow *buttonMapStartPositions[])
{
	if(!win || !mmd || !mapWindow || !buttonMapStartPositions)
		return;
	DEBUG_ASSERTCRASH(win && mmd,("positionStartSpotControls:: we don't have a window to position or any mapmetadata"));
	ICoord2D winMapSize, winMapPos, gadgetPos, gadgetSize;
	mapWindow->winGetSize(&winMapSize.x, &winMapSize.y);
	mapWindow->winGetScreenPosition(&winMapPos.x, &winMapPos.y);
	win->winGetSize(&gadgetSize.x, &gadgetSize.y);
	ICoord2D ul, lr;
	findDrawPositions(0,0, winMapSize.x, winMapSize.y,mmd->m_extent, &ul, &lr);
	Int smallWidth = lr.x - ul.x;
	Int smallHeight= lr.y - ul.y;
	
	// When we actually draw the map, save off it's screen position and use that instead of the map window's position/size
	Real position;
	position = (pos->x - mmd->m_extent.lo.x) / (mmd->m_extent.hi.x - mmd->m_extent.lo.x);
	gadgetPos.x = (position * smallWidth) - gadgetSize.x /2 + ul.x;// + winMapPos.x;

	position = (pos->y - mmd->m_extent.lo.y) / (mmd->m_extent.hi.y - mmd->m_extent.lo.y);
	gadgetPos.y = ((1- position) * smallHeight) - gadgetSize.y /2 + ul.y;// + winMapPos.y;
	
	

	// loop through and make sure we're not on top of anyone else
	for(Int i = 0; i < MAX_SLOTS; ++i)
	{
		if(buttonMapStartPositions[i] == win)
			break;
		ICoord2D tempPos;
		buttonMapStartPositions[i]->winGetScreenPosition(&tempPos.x, &tempPos.y);
		// we're inside the other gadget
		if(gadgetPos.x > tempPos.x && gadgetPos.x < tempPos.x + gadgetSize.x
				&& gadgetPos.y > tempPos.y && gadgetPos.y < tempPos.y + gadgetSize.y)
		{
			Int closerRight = tempPos.x + gadgetSize.x - gadgetPos.x;
			Int closerBottom = tempPos.y + gadgetSize.y - gadgetPos.y;
			// we're closer to the right then the bottom
			if( closerRight < closerBottom)
				gadgetPos.x = tempPos.x + gadgetSize.x + 1;
			else if( closerBottom < closerRight)
				gadgetPos.y = tempPos.y + gadgetSize.y + 1;
			else
			{
				gadgetPos.x = tempPos.x + gadgetSize.x + 1;
				gadgetPos.y = tempPos.y + gadgetSize.y + 1;
			}
		}
	}
	win->winSetPosition(gadgetPos.x,gadgetPos.y);
}
TechAndSupplyImages TheSupplyAndTechImageLocations;

void positionAdditionalImages( MapMetaData *mmd, GameWindow *mapWindow, Bool force)
{
	TheSupplyAndTechImageLocations.m_supplyPosList.clear();
	TheSupplyAndTechImageLocations.m_techPosList.clear();

	if( !mmd || !mapWindow || mapWindow->winIsHidden())
		return;
	static MapMetaData *prevMMD = NULL;
	if(force)
		prevMMD = NULL;
	// we already populated the supply and tech image locations.
	if(mmd == prevMMD)
		return;
	ICoord2D winMapSize, winMapPos;
	mapWindow->winGetSize(&winMapSize.x, &winMapSize.y);
	mapWindow->winGetScreenPosition(&winMapPos.x, &winMapPos.y);

	//SUPPLY_TECH_SIZE
	ICoord2D ul, lr;
	findDrawPositions(0,0, winMapSize.x, winMapSize.y,mmd->m_extent, &ul, &lr);
	Int smallWidth = lr.x - ul.x;
	Int smallHeight= lr.y - ul.y;
	
	Coord3DList::iterator it = mmd->m_supplyPositions.begin();
		// loop through and make sure we're not on top of anyone else
	while( it != mmd->m_supplyPositions.end())
	{
		
		ICoord2D markerPos;

		// When we actually draw the map, save off it's screen position and use that instead of the map window's position/size
		Real position;
		position = (it->x - mmd->m_extent.lo.x) / (mmd->m_extent.hi.x - mmd->m_extent.lo.x);
		markerPos.x = (position * smallWidth) - SUPPLY_TECH_SIZE /2 + ul.x;// + winMapPos.x;

		position = (it->y - mmd->m_extent.lo.y) / (mmd->m_extent.hi.y - mmd->m_extent.lo.y);
		markerPos.y = ((1- position) * smallHeight) - SUPPLY_TECH_SIZE /2 + ul.y;// + winMapPos.y;
		TheSupplyAndTechImageLocations.m_supplyPosList.push_front(markerPos);
		it++;
	}

	it = mmd->m_techPositions.begin();
		// loop through and make sure we're not on top of anyone else
	while( it != mmd->m_techPositions.end())
	{

		ICoord2D markerPos;
		// When we actually draw the map, save off it's screen position and use that instead of the map window's position/size
		Real position;
		position = (it->x - mmd->m_extent.lo.x) / (mmd->m_extent.hi.x - mmd->m_extent.lo.x);
		markerPos.x = (position * smallWidth) - SUPPLY_TECH_SIZE /2 + ul.x;// + winMapPos.x;

		position = (it->y - mmd->m_extent.lo.y) / (mmd->m_extent.hi.y - mmd->m_extent.lo.y);
		markerPos.y = ((1- position) * smallHeight) - SUPPLY_TECH_SIZE /2 + ul.y;// + winMapPos.y;
		TheSupplyAndTechImageLocations.m_techPosList.push_front(markerPos);
		it++;
	}


	//TheSupplyAndTechImageLocations
}

void positionStartSpots( AsciiString mapName, GameWindow *buttonMapStartPositions[], GameWindow *mapWindow)
{
	AsciiString lowerMap = mapName;
	lowerMap.toLower();
	std::map<AsciiString, MapMetaData>::iterator it = TheMapCache->find(lowerMap);
	if (it == TheMapCache->end())
	{
		mapWindow->winSetUserData(NULL);

		static const Image *unknownImage = NULL;
		if (!unknownImage)
			unknownImage = TheMappedImageCollection->findImageByName("UnknownMap");
		if (unknownImage)
		{
			mapWindow->winSetStatus(WIN_STATUS_IMAGE);
			mapWindow->winSetEnabledImage(0, unknownImage);
		}
		else
		{
			mapWindow->winClearStatus(WIN_STATUS_IMAGE);
		}

		positionAdditionalImages(NULL, mapWindow, TRUE);
		// i is used after the loop; VC6 for-scope let it escape.
		Int i;
		for (i = 0; i < MAX_SLOTS; ++i)
		{
			if (buttonMapStartPositions[i] != NULL)
			{
				buttonMapStartPositions[i]->winHide(TRUE);
			}
		}
	}
	else
	{
		MapMetaData mmd = it->second;
		// the room's map takes the map's own shape before the spots are put on it
		FitLobbyRoomMap(mapWindow, &it->second);

		Image *image = getMapPreviewImage(mapName);
		if (mapWindow != NULL) {
			mapWindow->winSetUserData((void *)TheMapCache->findMap(mapName));
			if(image)
			{
				mapWindow->winSetStatus(WIN_STATUS_IMAGE);
				mapWindow->winSetEnabledImage(0, image);
			}
			else
			{
				static const Image *unknownImage = NULL;
				if (!unknownImage)
					unknownImage = TheMappedImageCollection->findImageByName("UnknownMap");
				if (unknownImage)
				{
					mapWindow->winSetStatus(WIN_STATUS_IMAGE);
					mapWindow->winSetEnabledImage(0, unknownImage);
				}
				else
				{
					mapWindow->winClearStatus(WIN_STATUS_IMAGE);
				}
			}
		}

		positionAdditionalImages(&mmd, mapWindow, TRUE);

		AsciiString waypointName;				
		// The "hide the rest" loop below picks up where this one stopped, so i has
		// to outlive the VC6 for-scope.
		Int i;
		for(i = 0; i < mmd.m_numPlayers && mmd.m_isMultiplayer; ++i )
		{
			waypointName.format("Player_%d_Start", i+1); // start pos waypoints are 1-based
			WaypointMap::iterator wmIt = mmd.m_waypoints.find(waypointName);
			if( wmIt != mmd.m_waypoints.end())
			{
				Coord3D *pos = &wmIt->second;
				positionStartSpotControls(buttonMapStartPositions[i], mapWindow,pos, &mmd, buttonMapStartPositions);
				if (buttonMapStartPositions[i] != NULL)
				{
					buttonMapStartPositions[i]->winHide(FALSE);
				}
			}
			else
			{
				DEBUG_ASSERTCRASH(FALSE,("positionStartSpots:: someone messed with the map cash.  We couldn't find waypoint <%s> in map <%s>", waypointName.str(),lowerMap.str()));
			}
		}	
		// hide the rest
		for (; i < MAX_SLOTS; ++i)
		{
			if (buttonMapStartPositions[i] != NULL)
			{
				buttonMapStartPositions[i]->winHide(TRUE);
			}
		}
	}
}

void positionStartSpots( GameInfo *myGame, GameWindow *buttonMapStartPositions[], GameWindow *mapWindow)
{
	AsciiString localMapFname = myGame->getMap();
	if (!myGame->isGameInProgress())
	{
		Int localIdx = myGame->getLocalSlotNum();
		if (localIdx == -1)
			localMapFname = AsciiString::TheEmptyString;
		else
		{
			if (!myGame->getConstSlot(localIdx)->hasMap())
			{
				localMapFname = AsciiString::TheEmptyString;
			}
		}
	}
	// A generated map shows the shipped map it is made from (Surprise me the unknown map) until the
	// match loads.  Its spots, depots and tech are not that map's, so none is shown and nobody picks
	// a spot: every seat starts where the map puts it.
	if (isGeneratedMapPath(localMapFname))
	{
		AsciiString templatePath;
		generatedMapTemplate(localMapFname, templatePath);
		positionStartSpots(templatePath, buttonMapStartPositions, mapWindow);
		// an Apocalypse map has no shipped map to stand for it, and the unknown map said nothing; the
		// generator draws its own preview beside the map, from the name
		if (IsApocalypseMap(localMapFname) || IsAodMap(localMapFname) || IsKothMap(localMapFname))
		{
			if (Image *image = getMapPreviewImage(localMapFname))
			{
				mapWindow->winSetStatus(WIN_STATUS_IMAGE);
				mapWindow->winSetEnabledImage(0, image);
			}
		}
		mapWindow->winSetUserData(NULL);
		positionAdditionalImages(NULL, mapWindow, TRUE);
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			if (buttonMapStartPositions[i] != NULL)
				buttonMapStartPositions[i]->winHide(TRUE);
		}
		return;
	}
	positionStartSpots(localMapFname, buttonMapStartPositions, mapWindow);
}

// A start spot draws as the button it is; a taken one then has its dark middle filled with its team's
// colour, the blue ring left as it was, and the seat's number on it in black or white, whichever reads
// better on that colour.  The colour is
// kept here by window, not in the button's user data, which the push button's own draw reads as its
// PushButtonData.  The skirmish, LAN or online room and the load screen each own one set of spots,
// so two sets cover every screen that shows them.
struct StartSpotFill
{
	GameWindow *spot;
	Color fill;	// 0 for an open spot
};
static StartSpotFill theStartSpotFills[MAX_SLOTS * 2];
static GameWinDrawFunc theStartSpotButtonDraw = NULL;

static StartSpotFill *startSpotFill( GameWindow *spot )
{
	StartSpotFill *freeEntry = NULL;
	for ( Int i = 0; i < (Int)ARRAY_SIZE(theStartSpotFills); ++i )
	{
		if ( theStartSpotFills[i].spot == spot )
			return &theStartSpotFills[i];
		if ( freeEntry == NULL && theStartSpotFills[i].spot == NULL )
			freeEntry = &theStartSpotFills[i];
	}
	// a full table means a third set of spots is alive: start the table over for the newest one
	if ( freeEntry == NULL )
	{
		memset( theStartSpotFills, 0, sizeof( theStartSpotFills ) );
		freeEntry = &theStartSpotFills[0];
	}
	freeEntry->spot = spot;
	freeEntry->fill = 0;
	return freeEntry;
}

static void drawStartSpot( GameWindow *window, WinInstanceData *instData )
{
	theStartSpotButtonDraw( window, instData );
	const Color fill = startSpotFill( window )->fill;
	if ( fill == 0 )
		return;
	Int x, y, width, height;
	window->winGetScreenPosition( &x, &y );
	window->winGetSize( &width, &height );
	// colour only the stock spot's dark middle, inside its blue ring
	LobbyStartSpotFill( x, y, width, height, fill );
	DisplayString *number = instData->getTextDisplayString();
	// the number in the bold of the button's own face, so it holds up on a bright disc
	GameFont *font = number->getFont();
	if ( !font->bold )
		number->setFont( TheFontLibrary->getFont( font->nameString, font->pointSize, TRUE ) );
	Int textWidth, textHeight;
	number->getSize( &textWidth, &textHeight );
	number->draw( x + (width - textWidth) / 2, y + (height - textHeight) / 2, LobbyTextColorOn( fill ), 0 );
}

void updateMapStartSpots( GameInfo *myGame, GameWindow *buttonMapStartPositions[], Bool onLoadScreen )
{
	AsciiString lowerMap = myGame->getMap();
	lowerMap.toLower();
	std::map<AsciiString, MapMetaData>::iterator it = TheMapCache->find(lowerMap);
	if (it == TheMapCache->end())
	{
		for (Int i = 0; i < MAX_SLOTS; ++i)
    {
      if ( buttonMapStartPositions[i] != NULL )
      {
  			buttonMapStartPositions[i]->winHide(TRUE);
      }
    }
		return;
	}
	MapMetaData mmd = it->second;

	for(Int i = 0; i < MAX_SLOTS; ++i)
	{
    if ( buttonMapStartPositions[i] != NULL )
    {
		  GadgetButtonSetText(buttonMapStartPositions[i], UnicodeString::TheEmptyString);
		  if ( buttonMapStartPositions[i]->winGetDrawFunc() != drawStartSpot )
		  {
			  theStartSpotButtonDraw = buttonMapStartPositions[i]->winGetDrawFunc();
			  buttonMapStartPositions[i]->winSetDrawFunc( drawStartSpot );
		  }
		  startSpotFill( buttonMapStartPositions[i] )->fill = 0;
		  if (!onLoadScreen)
		  {
			  buttonMapStartPositions[i]->winSetTooltip(TheGameText->fetch("TOOLTIP:StartPosition"));
		  }
    }
	}
	for( Int i = 0; i < MAX_SLOTS; ++i)
	{
		GameSlot *gs =myGame->getSlot(i);
		// a taken spot is filled with its team's colour, or the player's without a team; the number
		// stays for whoever cannot tell the colours apart
		const Int spot = onLoadScreen ? gs->getApparentStartPos() : gs->getStartPos();
		// every seat may hold a spot; it is the spot's button the layout may not have
		if (spot < 0 || spot >= MAX_SLOTS || buttonMapStartPositions[spot] == NULL)
			continue;
		if (spot < mmd.m_numPlayers && gs->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER)
			startSpotFill(buttonMapStartPositions[spot])->fill =
				gs->getTeamNumber() >= 0 ? LobbyTeamColor(gs->getTeamNumber()) : LobbySeatColor(gs);
		if(onLoadScreen)
		{
			if(gs->getApparentStartPos() >=0 && gs->getApparentStartPos() < mmd.m_numPlayers && gs->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER )
			{
				AsciiString displayNumber;
				displayNumber.format("NUMBER:%d",i + 1);
				GadgetButtonSetText(buttonMapStartPositions[gs->getApparentStartPos()], TheGameText->fetch(displayNumber));
			}
		}
		else
		{
			if(gs->getStartPos() >=0 && gs->getStartPos() < mmd.m_numPlayers && gs->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER )
			{
				AsciiString displayNumber;
				displayNumber.format("NUMBER:%d",i + 1);
				GadgetButtonSetText(buttonMapStartPositions[gs->getStartPos()], TheGameText->fetch(displayNumber));
				//Added By Sadullah Nader
				//Fix for no tooltips at start positions
				//added start position tooltip
				//Fixed again to show the right number , ie "i + 1"
				UnicodeString temp;
				temp.format(TheGameText->fetch("TOOLTIP:StartPositionN"), i + 1);
				buttonMapStartPositions[gs->getStartPos()]->winSetTooltip(temp);
			}
		}
	}
}

static void handlePlayerSelection(int index)
{
  if( index == 0 || index >=MAX_SLOTS)
    return;

	GameWindow *combo = comboBoxPlayer[index];
	Int pick, selIndex;
	GadgetComboBoxGetSelectedPos(combo, &selIndex);
	pick = (Int)(intptr_t)GadgetComboBoxGetItemData(combo, selIndex);
	GameInfo *myGame = TheSkirmishGameInfo;

	if (myGame)
	{
		GameSlot * slot = myGame->getSlot(index);
    if(!slot)
      return;
		// the line the seat already sits on keeps it as it is, a Hard seat's -airating rating included
		if (SlotPickOf(slot) != pick)
			SlotApplyPick(slot, pick);
	}
  //skirmishUpdateSlotList();
}

static void handleColorSelection(int index)
{
	GameWindow *combo = comboBoxColor[index];
	Int color, selIndex;
	GadgetComboBoxGetSelectedPos(combo, &selIndex);
	color = (Int)(intptr_t)GadgetComboBoxGetItemData(combo, selIndex);

	GameInfo *myGame = TheSkirmishGameInfo;

	if (myGame)
	{
		GameSlot * slot = myGame->getSlot(index);
    if(!slot)
      return;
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
					if(checkSlot && color == checkSlot->getColor() && slot != checkSlot)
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
  }
  //skirmishUpdateSlotList();
}

static void handlePlayerTemplateSelection(int index)
{
	GameWindow *combo = comboBoxPlayerTemplate[index];
	Int playerTemplate, selIndex;
	GadgetComboBoxGetSelectedPos(combo, &selIndex);
	if (selIndex < 0)
		return;	// no row's data is NULL, which reads as army 0, the civilians
	playerTemplate = (Int)(intptr_t)GadgetComboBoxGetItemData(combo, selIndex);
	GameInfo *myGame = TheSkirmishGameInfo;

	if (myGame)
	{
		GameSlot * slot = myGame->getSlot(index);
    if(!slot)
      return;
		if (playerTemplate == slot->getPlayerTemplate())
			return;

		slot->setPlayerTemplate(playerTemplate);
	}
  //skirmishUpdateSlotList();
}

static void handleStartPositionSelection(int index, Int position)
{

	GameInfo *myGame = TheSkirmishGameInfo;

	if (myGame)
	{
		GameSlot * slot = myGame->getSlot(index);
		if (position == slot->getStartPos())
			return;
		if( position < 0)
		{
			slot->setStartPos(position);
			return;
		}
		// a Direct Strike seat: an open one, or a computer's, who takes the seat left
		if (IsDirectStrikeMap(myGame->getMap()))
		{
			DirectStrikeTakeSeat(myGame, index, position);
			return;
		}

		Bool isAvailable = TRUE;
		for(Int i = 0; i < MAX_SLOTS; ++i)
		{
			if(i != index && myGame->getSlot(i)->getStartPos() == position)
			{
				isAvailable = FALSE;
				break;
			}
		}
		if(isAvailable)
		{
			slot->setStartPos(position);
		}
	}
}

static void handleTeamSelection(int index)
{
	GameWindow *combo = comboBoxTeam[index];
	Int team, selIndex;
	GadgetComboBoxGetSelectedPos(combo, &selIndex);
	team = (Int)(intptr_t)GadgetComboBoxGetItemData(combo, selIndex);
	GameInfo *myGame = TheSkirmishGameInfo;

	if (myGame)
	{
		GameSlot * slot = myGame->getSlot(index);
    if(!slot)
      return;
		if (team == slot->getTeamNumber())
			return;

		slot->setTeamNumber(team);
	}
  //skirmishUpdateSlotList();
}

static void handleStartingCashSelection()
{
  GameInfo *myGame = TheSkirmishGameInfo;
  
  if (myGame)
  {
    //
    // Uninitialised, and the getter leaves it alone when there is nothing selected or no window to
    // ask - so what got handed to GadgetComboBoxGetItemData as a list index was whatever had been
    // on the stack.
    //
    Int selIndex = -1;
    GadgetComboBoxGetSelectedPos(comboBoxStartingCash, &selIndex);
    if (selIndex < 0)
      return;

    Money startingCash;
    startingCash.deposit( (UnsignedInt)(uintptr_t)GadgetComboBoxGetItemData( comboBoxStartingCash, selIndex ), FALSE );
    myGame->setStartingCash( startingCash );
  }
}

static void handleSuperweaponSelection()
{
  GameInfo *myGame = TheSkirmishGameInfo;

  if (myGame && comboBoxSuperweapons)
  {
    myGame->setSuperweaponRestriction( SuperweaponRestrictionFromComboBox( comboBoxSuperweapons ) );
  }
}

static void handleIncomeSharingSelection()
{
  if (comboBoxIncomeSharing)
    TheSkirmishGameInfo->setIncomeSharing( IncomeSharingFromComboBox( comboBoxIncomeSharing ) );
}

static void handleTechRespawnSelection()
{
  if (comboBoxTechRespawn)
    TheSkirmishGameInfo->setTechRespawn( TechRespawnFromComboBox( comboBoxTechRespawn ) );
}

static void handleSupplyPileLimitSelection()
{
  if (comboBoxSupplyPileLimit)
    TheSkirmishGameInfo->setSupplyPileLimit( SupplyPileLimitFromComboBox( comboBoxSupplyPileLimit ) );
}

static void handleUnitLimitSelection()
{
  if (comboBoxUnitLimit)
    TheSkirmishGameInfo->setUnitLimit( UnitLimitFromComboBox( comboBoxUnitLimit ) );
}

// The seat table ------------------------------------------------------------------------------
// The layout has sixteen rows (lobbyroom_layout.py) and the room seats MAX_SLOTS. The room look in
// GUIUtil.cpp orders the seats by team and says which seats its window shows (bindSkirmishSeats);
// the first row is always the local player's, wherever it stands, and the others take the shown
// seats in order. The seat arrays above stay indexed by seat, as every slot loop and the GUIUtil
// functions they are handed expect: bindSeatRows points a seat's entries at the row that shows it
// and leaves every other seat's NULL, the way a seat past a stock layout's rows always was.
struct SeatRowWindows
{
	GameWindow *player, *color, *army, *team, *persona, *handicap;
	NameKeyType playerID, colorID, armyID, teamID, personaID, handicapID;
};
static SeatRowWindows seatRows[MAX_SLOTS];
static Int seatRowCount = 0;
static Int rowSeat[MAX_SLOTS];		///< the seat each row shows, -1 for none

static void bindSeatRows( void )
{
	Int seatRow[ MAX_SLOTS ];
	for ( Int seat = 0; seat < MAX_SLOTS; ++seat )
	{
		seatRow[ seat ] = -1;
		comboBoxPlayer[ seat ] = comboBoxColor[ seat ] = comboBoxPlayerTemplate[ seat ] = NULL;
		comboBoxTeam[ seat ] = comboBoxAIPersona[ seat ] = comboBoxHandicap[ seat ] = NULL;
		comboBoxPlayerID[ seat ] = comboBoxColorID[ seat ] = comboBoxPlayerTemplateID[ seat ] = NAMEKEY_INVALID;
		comboBoxTeamID[ seat ] = comboBoxAIPersonaID[ seat ] = comboBoxHandicapID[ seat ] = NAMEKEY_INVALID;
	}
	for ( Int row = 0; row < seatRowCount; ++row )
	{
		const Int seat = rowSeat[ row ];
		if ( seat < 0 || seat >= MAX_SLOTS )
			continue;
		const SeatRowWindows &w = seatRows[ row ];
		seatRow[ seat ] = row;
		comboBoxPlayer[ seat ] = w.player;						comboBoxPlayerID[ seat ] = w.playerID;
		comboBoxColor[ seat ] = w.color;							comboBoxColorID[ seat ] = w.colorID;
		comboBoxPlayerTemplate[ seat ] = w.army;			comboBoxPlayerTemplateID[ seat ] = w.armyID;
		comboBoxTeam[ seat ] = w.team;								comboBoxTeamID[ seat ] = w.teamID;
		comboBoxAIPersona[ seat ] = w.persona;				comboBoxAIPersonaID[ seat ] = w.personaID;
		comboBoxHandicap[ seat ] = w.handicap;				comboBoxHandicapID[ seat ] = w.handicapID;
	}
	SetLobbySeatRows( seatRow );
}

/// Remember the layout's rows, as InitSkirmishGameGadgets found them under each row's own seat.
static void captureSeatRows( void )
{
	seatRowCount = 0;
	while ( seatRowCount < MAX_SLOTS && comboBoxColor[ seatRowCount ] )
	{
		const Int row = seatRowCount++;
		SeatRowWindows &w = seatRows[ row ];
		w.player = comboBoxPlayer[ row ];						w.playerID = comboBoxPlayerID[ row ];
		w.color = comboBoxColor[ row ];							w.colorID = comboBoxColorID[ row ];
		w.army = comboBoxPlayerTemplate[ row ];			w.armyID = comboBoxPlayerTemplateID[ row ];
		w.team = comboBoxTeam[ row ];								w.teamID = comboBoxTeamID[ row ];
		w.persona = comboBoxAIPersona[ row ];				w.personaID = comboBoxAIPersonaID[ row ];
		w.handicap = comboBoxHandicap[ row ];				w.handicapID = comboBoxHandicapID[ row ];
	}

	// the rows start on their own seats, as a Direct Strike lobby reads them; the room look moves them
	for ( Int row = 0; row < MAX_SLOTS; ++row )
		rowSeat[ row ] = row < seatRowCount ? row : -1;
}

/** The room look's binder (SetLobbyRowBinder): the window shows these seats, so the first row takes
	* seat 0 and the others the rest in order; then the rows repaint for the seats they now show. */
static void bindSkirmishSeats( const Int seats[], Int count )
{
	for ( Int row = 0; row < seatRowCount; ++row )
	{
		GameWindow *combos[] = { seatRows[ row ].player, seatRows[ row ].color, seatRows[ row ].army,
			seatRows[ row ].team, seatRows[ row ].persona, seatRows[ row ].handicap };
		for ( Int c = 0; c < (Int)ARRAY_SIZE( combos ); ++c )
			if ( combos[ c ] )
				GadgetComboBoxHideList( combos[ c ] );
		rowSeat[ row ] = row == 0 ? 0 : -1;
	}
	Int next = 1;
	for ( Int i = 0; i < count && next < seatRowCount; ++i )
		if ( seats[ i ] != 0 )
			rowSeat[ next++ ] = seats[ i ];
	bindSeatRows();
	// the colour boxes leave out the colours other seats hold, which now are other seats
	for ( Int row = 1; row < seatRowCount; ++row )
	{
		const Int seat = rowSeat[ row ];
		if ( seat >= 0 )
			PopulateColorComboBox( seat, comboBoxColor, TheSkirmishGameInfo,
				TheSkirmishGameInfo->getConstSlot( seat )->getPlayerTemplate() == PLAYERTEMPLATE_OBSERVER );
	}
	UpdateSlotList( TheSkirmishGameInfo, comboBoxPlayer, comboBoxColor, comboBoxPlayerTemplate,
		comboBoxTeam, NULL, buttonStart, buttonMapStartPosition );
	UpdateAIPersonaComboBoxes( TheSkirmishGameInfo, comboBoxAIPersona );
	UpdateHandicapComboBoxes( TheSkirmishGameInfo, comboBoxHandicap, comboBoxTeam );
}

/// the rows repainted where they are, after their seats changed under them (a preset loaded)
static void scrollSeats( Int, Bool = FALSE )
{
	skirmishUpdateSlotList();
}


//-------------------------------------------------------------------------------------------------
/** Initialize the Gadgets Options Menu */
//-------------------------------------------------------------------------------------------------
void InitSkirmishGameGadgets( void )
{
	//Initialize the gadget IDs
	parentSkirmishGameOptionsID = TheNameKeyGenerator->nameToKey( AsciiString( "SkirmishGameOptionsMenu.wnd:SkirmishGameOptionsMenuParent" ) );
	buttonExitID = TheNameKeyGenerator->nameToKey( AsciiString( "SkirmishGameOptionsMenu.wnd:ButtonBack" ) );
	buttonStartID = TheNameKeyGenerator->nameToKey( AsciiString( "SkirmishGameOptionsMenu.wnd:ButtonStart" ) );
	textEntryMapDisplayID = TheNameKeyGenerator->nameToKey( AsciiString( "SkirmishGameOptionsMenu.wnd:TextEntryMapDisplay" ) );
	buttonSelectMapID = TheNameKeyGenerator->nameToKey( AsciiString( "SkirmishGameOptionsMenu.wnd:ButtonSelectMap" ) );
	buttonResetID = TheNameKeyGenerator->nameToKey( AsciiString( "SkirmishGameOptionsMenu.wnd:ButtonReset" ) );
	windowMapID = TheNameKeyGenerator->nameToKey( AsciiString( "SkirmishGameOptionsMenu.wnd:MapWindow" ) );
  comboBoxSuperweaponsID = TheNameKeyGenerator->nameToKey( AsciiString( "SkirmishGameOptionsMenu.wnd:ComboBoxSuperweapons" ) );
  comboBoxStartingCashID = TheNameKeyGenerator->nameToKey( AsciiString( "SkirmishGameOptionsMenu.wnd:ComboBoxStartingCash" ) );
  comboBoxUnitLimitID = TheNameKeyGenerator->nameToKey( AsciiString( "SkirmishGameOptionsMenu.wnd:ComboBoxUnitLimit" ) );
  checkBoxDayNightID = TheNameKeyGenerator->nameToKey( AsciiString( "SkirmishGameOptionsMenu.wnd:CheckBoxDayNight" ) );
  checkBoxSupplyRegrowID = TheNameKeyGenerator->nameToKey( AsciiString( "SkirmishGameOptionsMenu.wnd:CheckBoxSupplyRegrow" ) );
  checkBoxExtremeAIID = TheNameKeyGenerator->nameToKey( AsciiString( "SkirmishGameOptionsMenu.wnd:CheckBoxExtremeAI" ) );
  checkBoxAISurrenderID = TheNameKeyGenerator->nameToKey( AsciiString( "SkirmishGameOptionsMenu.wnd:CheckBoxAISurrender" ) );
  checkBoxFearlessAIID = TheNameKeyGenerator->nameToKey( AsciiString( "SkirmishGameOptionsMenu.wnd:CheckBoxFearlessAI" ) );
  comboBoxIncomeSharingID = TheNameKeyGenerator->nameToKey( AsciiString( "SkirmishGameOptionsMenu.wnd:ComboBoxIncomeSharing" ) );
  comboBoxTechRespawnID = TheNameKeyGenerator->nameToKey( AsciiString( "SkirmishGameOptionsMenu.wnd:ComboBoxTechRespawn" ) );
  comboBoxSupplyPileLimitID = TheNameKeyGenerator->nameToKey( AsciiString( "SkirmishGameOptionsMenu.wnd:ComboBoxSupplyPileLimit" ) );

	// Initialize the pointers to our gadgets
	parentSkirmishGameOptions = TheWindowManager->winGetWindowFromId( NULL, parentSkirmishGameOptionsID );
	DEBUG_ASSERTCRASH(parentSkirmishGameOptions, ("Could not find the parentSkirmishGameOptions" ));
	buttonSelectMap = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions,buttonSelectMapID  );
	DEBUG_ASSERTCRASH(buttonSelectMap, ("Could not find the buttonSelectMap"));
	buttonStart = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions,buttonStartID  );
	DEBUG_ASSERTCRASH(buttonStart, ("Could not find the buttonStart"));
	buttonExit = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions,  buttonExitID);
	DEBUG_ASSERTCRASH(buttonExit, ("Could not find the buttonExit"));
	buttonRecordID = NAMEKEY( "SkirmishGameOptionsMenu.wnd:ButtonRecord" );
	buttonRecordCloseID = NAMEKEY( "SkirmishGameOptionsMenu.wnd:ButtonRecordClose" );
	recordPopover = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, NAMEKEY( "SkirmishGameOptionsMenu.wnd:RecordPopover" ) );
	recordVeil = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, NAMEKEY( "SkirmishGameOptionsMenu.wnd:RecordVeil" ) );
	// a layout from before the record (retail's, in the install folder) has neither, and
	// no Record button to open them
	if ( recordPopover )
	{
		recordPopover->winSetInputFunc( recordPopoverInput );
		// Close's press goes to its parent, the record, which hands it up to the room; the layout gives
		// the record no system callback, and the press died there
		recordPopover->winSetSystemFunc( PassMessagesToParentSystem );
		recordVeil->winSetInputFunc( recordVeilInput );
		showRecord( FALSE );
	}
	// the presets, a layout from before them has none and no button to open them
	buttonPresetsID = NAMEKEY( "SkirmishGameOptionsMenu.wnd:ButtonPresets" );
	buttonPresetsCloseID = NAMEKEY( "SkirmishGameOptionsMenu.wnd:ButtonPresetsClose" );
	presetPopover = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, NAMEKEY( "SkirmishGameOptionsMenu.wnd:PresetPopover" ) );
	presetList = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, NAMEKEY( "SkirmishGameOptionsMenu.wnd:ListboxPresets" ) );
	presetLoadID = NAMEKEY( "SkirmishGameOptionsMenu.wnd:ButtonPresetLoad" );
	presetSaveID = NAMEKEY( "SkirmishGameOptionsMenu.wnd:ButtonPresetSave" );
	presetClearID = NAMEKEY( "SkirmishGameOptionsMenu.wnd:ButtonPresetClear" );
	presetLoadButton = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, presetLoadID );
	presetSaveButton = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, presetSaveID );
	presetClearButton = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, presetClearID );
	if ( presetPopover && presetList && recordVeil )
	{
		presetPopover->winSetInputFunc( recordPopoverInput );
		presetPopover->winSetSystemFunc( PassMessagesToParentSystem );	// the list's pick and Close go up to the room
		fillPresetList();
		showPresets( FALSE );
	}
	else
		presetPopover = NULL;
	// an Apocalypse room has no map to pick and no preset to load one: it names its mode, its version
	// with it, where the room says Skirmish
	if ( GameWindow *title = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, NAMEKEY( "SkirmishGameOptionsMenu.wnd:StaticTextTitle" ) ) )
		GadgetStaticTextSetText( title, skirmishApocalypse ? ModeNameWithVersion( "GUI:Apocalypse", "GUI:ApocalypseVersion" )
			: skirmishAod ? ModeNameWithVersion( "GUI:RandomMapAod", "GUI:AodVersion" )
			: skirmishKoth ? ModeNameWithVersion( "GUI:RandomMapKoth", "GUI:KothVersion" )
			: skirmishDeathmatch ? ModeNameWithVersion( "GUI:GameModeDeathmatch", "GUI:DeathmatchVersion" ) : TheGameText->fetch( "GUI:Skirmish" ) );
	if ( buttonSelectMap )
	{
		buttonSelectMap->winEnable( !skirmishApocalypse && !skirmishAod && !skirmishKoth );
		buttonSelectMap->winHide( skirmishAod || skirmishKoth );	// as the presets below
	}
	if ( GameWindow *presets = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, buttonPresetsID ) )
	{
		presets->winEnable( !skirmishApocalypse && !skirmishAod && !skirmishKoth );
		presets->winHide( skirmishAod || skirmishKoth );	// FitLobbyRoomMap hides it in the AOD and hill rooms; a classic room shows it again
	}
	textEntryMapDisplay =TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, textEntryMapDisplayID );
	DEBUG_ASSERTCRASH(textEntryMapDisplay, ("Could not find the textEntryMapDisplay"));
	buttonReset = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, buttonResetID );
	DEBUG_ASSERTCRASH(buttonReset, ("Could not find the buttonReset"));
  comboBoxSuperweapons = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, comboBoxSuperweaponsID );
  DEBUG_ASSERTCRASH(comboBoxSuperweapons, ("Could not find the comboBoxSuperweapons"));
  if ( comboBoxSuperweapons )
    PopulateSuperweaponComboBox( comboBoxSuperweapons, TheSkirmishGameInfo, TRUE );
  comboBoxStartingCash = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, comboBoxStartingCashID );
  DEBUG_ASSERTCRASH(comboBoxStartingCash, ("Could not find the comboBoxStartingCash"));
  PopulateStartingCashComboBox(comboBoxStartingCash, TheSkirmishGameInfo );
  // the fork's own control; a stale Run/Window has a layout without it, and that is survivable
  comboBoxUnitLimit = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, comboBoxUnitLimitID );
  DEBUG_ASSERTCRASH(comboBoxUnitLimit, ("Could not find the comboBoxUnitLimit"));
  if ( comboBoxUnitLimit )
    PopulateUnitLimitComboBox( comboBoxUnitLimit, TheSkirmishGameInfo, TRUE );
  // the day and night cycle's box, the same kind; it travels as DN
  checkBoxDayNight = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, checkBoxDayNightID );
  DEBUG_ASSERTCRASH(checkBoxDayNight, ("Could not find the checkBoxDayNight"));
  if ( checkBoxDayNight )
    UpdateDayNightCheckBox( checkBoxDayNight, TheSkirmishGameInfo, TRUE );
  checkBoxSupplyRegrow = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, checkBoxSupplyRegrowID );
  DEBUG_ASSERTCRASH(checkBoxSupplyRegrow, ("Could not find the checkBoxSupplyRegrow"));
  if ( checkBoxSupplyRegrow )
    UpdateSupplyRegrowCheckBox( checkBoxSupplyRegrow, TheSkirmishGameInfo, TRUE );
  checkBoxExtremeAI = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, checkBoxExtremeAIID );
  DEBUG_ASSERTCRASH(checkBoxExtremeAI, ("Could not find the checkBoxExtremeAI"));
  if ( checkBoxExtremeAI )
    UpdateExtremeAICheckBox( checkBoxExtremeAI, TheSkirmishGameInfo, TRUE );
  if ( checkBoxAISurrender )
    UpdateAISurrenderCheckBox( checkBoxAISurrender, TheSkirmishGameInfo, TRUE );
  checkBoxAISurrender = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, checkBoxAISurrenderID );
  DEBUG_ASSERTCRASH(checkBoxAISurrender, ("Could not find the checkBoxAISurrender"));
  if ( checkBoxAISurrender )
    UpdateAISurrenderCheckBox( checkBoxAISurrender, TheSkirmishGameInfo, TRUE );
  checkBoxFearlessAI = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, checkBoxFearlessAIID );
  DEBUG_ASSERTCRASH(checkBoxFearlessAI, ("Could not find the checkBoxFearlessAI"));
  if ( checkBoxFearlessAI )
    UpdateFearlessAICheckBox( checkBoxFearlessAI, TheSkirmishGameInfo, TRUE );
  comboBoxIncomeSharing =TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, comboBoxIncomeSharingID );
  DEBUG_ASSERTCRASH(comboBoxIncomeSharing, ("Could not find the comboBoxIncomeSharing"));
  if ( comboBoxIncomeSharing )
    PopulateIncomeSharingComboBox( comboBoxIncomeSharing, TheSkirmishGameInfo, TRUE );
  comboBoxTechRespawn = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, comboBoxTechRespawnID );
  DEBUG_ASSERTCRASH(comboBoxTechRespawn, ("Could not find the comboBoxTechRespawn"));
  if ( comboBoxTechRespawn )
    PopulateTechRespawnComboBox( comboBoxTechRespawn, TheSkirmishGameInfo, TRUE );
  comboBoxSupplyPileLimit = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, comboBoxSupplyPileLimitID );
  DEBUG_ASSERTCRASH(comboBoxSupplyPileLimit, ("Could not find the comboBoxSupplyPileLimit"));
  if ( comboBoxSupplyPileLimit )
    PopulateSupplyPileLimitComboBox( comboBoxSupplyPileLimit, TheSkirmishGameInfo, TRUE );

	textEntryPlayerNameID = TheNameKeyGenerator->nameToKey( AsciiString( "SkirmishGameOptionsMenu.wnd:TextEntryPlayerName" ) );
  textEntryPlayerName = TheWindowManager->winGetWindowFromId( NULL, textEntryPlayerNameID );
	DEBUG_ASSERTCRASH(textEntryPlayerName, ("Could not find the textEntryPlayerName" ));
	
	windowMap = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions,windowMapID  );
	DEBUG_ASSERTCRASH(windowMap, ("Could not find the SkirmishGameOptionsMenu.wnd:MapWindow" ));

	windowMap->winSetTooltipFunc(MapSelectorTooltip);

	for (Int i = 0; i < MAX_SLOTS; i++)
	{
		AsciiString tmpString;
		tmpString.format("SkirmishGameOptionsMenu.wnd:ComboBoxPlayer%d", i);
		if(i != 0)
    {
      comboBoxPlayerID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		  comboBoxPlayer[i] = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, comboBoxPlayerID[i] );
		  GadgetComboBoxReset(comboBoxPlayer[i]);
		  //GadgetComboBoxGetEditBox(comboBoxPlayer[i])->winSetTooltipFunc(playerTooltip);
    }    
		Color white = GameMakeColor( 255, 255, 255, 255 );

		if( i == 0 )
		{
      GadgetTextEntrySetText(textEntryPlayerName, TheGameText->fetch("GUI:Player") );
			//GadgetComboBoxAddEntry(comboBoxPlayer[i], TheGameText->fetch( "GUI:Start" ), white);
			//GadgetComboBoxSetSelectedPos(comboBoxPlayer[i],0);
		}
		else
		{
			PopulatePlayerSlotComboBox(comboBoxPlayer[i], white, !skirmishApocalypse && !skirmishAod, !skirmishApocalypse && !skirmishAod);
		}

		tmpString.format("SkirmishGameOptionsMenu.wnd:ComboBoxColor%d", i);
		comboBoxColorID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		comboBoxColor[i] = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, comboBoxColorID[i] );
		// seats past the layout's rows have no controls: ids are still made, windows stay NULL
		DEBUG_ASSERTCRASH(comboBoxColor[i] || (i > 0 && !comboBoxPlayer[i]), ("Could not find the comboBoxColor[%d]",i ));

		tmpString.format("SkirmishGameOptionsMenu.wnd:ComboBoxPlayerTemplate%d", i);
		comboBoxPlayerTemplateID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		comboBoxPlayerTemplate[i] = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, comboBoxPlayerTemplateID[i] );
		DEBUG_ASSERTCRASH(comboBoxPlayerTemplate[i] || !comboBoxColor[i], ("Could not find the comboBoxPlayerTemplate[%d]",i ));

		// add tooltips to the player template combobox and listbox
		if (comboBoxPlayerTemplate[i])
		{
			comboBoxPlayerTemplate[i]->winSetTooltipFunc(playerTemplateComboBoxTooltip);
			GadgetComboBoxGetListBox(comboBoxPlayerTemplate[i])->winSetTooltipFunc(playerTemplateListBoxTooltip);
		}

		tmpString.format("SkirmishGameOptionsMenu.wnd:ComboBoxTeam%d", i);
		comboBoxTeamID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		comboBoxTeam[i] = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, comboBoxTeamID[i] );
		DEBUG_ASSERTCRASH(comboBoxTeam[i] || !comboBoxColor[i], ("Could not find the comboBoxTeam[%d]",i ));
		

//		tmpString.format("SkirmishGameOptionsMenu.wnd:ButtonStartPosition%d", i);
//		buttonStartPositionID[i] = TheNameKeyGenerator->nameToKey( tmpString );
//		buttonStartPosition[i] = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, buttonStartPositionID[i] );
//		DEBUG_ASSERTCRASH(buttonStartPosition[i], ("Could not find the ButtonStartPosition[%d]",i ));
//
		tmpString.format("SkirmishGameOptionsMenu.wnd:ButtonMapStartPosition%d", i);
		buttonMapStartPositionID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		buttonMapStartPosition[i] = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, buttonMapStartPositionID[i] );
		DEBUG_ASSERTCRASH(buttonMapStartPosition[i] || !comboBoxColor[i], ("Could not find the ButtonMapStartPosition[%d]",i ));
	}
   
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		PopulateColorComboBox(i, comboBoxColor, TheSkirmishGameInfo );
		GadgetComboBoxSetSelectedPos(comboBoxColor[i], 0);
		PopulatePlayerTemplateComboBox(i, comboBoxPlayerTemplate, TheSkirmishGameInfo, FALSE );
		PopulateTeamComboBox(i, comboBoxTeam, TheSkirmishGameInfo );

//		if (buttonStartPosition[i])
//			buttonStartPosition[i]->winHide(TRUE); // not using these right now
	}
	
	InitAIPersonaComboBoxes( parentSkirmishGameOptions, "SkirmishGameOptionsMenu.wnd", comboBoxAIPersona, comboBoxAIPersonaID );
	InitHandicapComboBoxes( parentSkirmishGameOptions, "SkirmishGameOptionsMenu.wnd", comboBoxHandicap, comboBoxHandicapID );
	InitLobbySeatVisuals( parentSkirmishGameOptions, "SkirmishGameOptionsMenu.wnd" );
	captureSeatRows();
	bindSeatRows();
	// a Direct Strike room's six seats all have their rows, one to one; only a classic room binds rows to seats
	SetLobbyRowBinder( skirmishDirectStrike ? NULL : bindSkirmishSeats );
	SnapLobbyRulesLists( parentSkirmishGameOptions, "SkirmishGameOptionsMenu.wnd" );

	populateSkirmishBattleHonors();

	// the settings page and the map info list share one rectangle; this opens on the info list
	InitLobbyTabs( parentSkirmishGameOptions, "SkirmishGameOptionsMenu.wnd", "TabInfo", "ListboxInfo" );
}

void skirmishUpdateSlotList( void )
{
  if(doUpdateSlotList)
  {
    doUpdateSlotList = FALSE;

	  AsciiString lowerMap = TheSkirmishGameInfo->getMap();
	  lowerMap.toLower();
	  std::map<AsciiString, MapMetaData>::iterator it = TheMapCache->find(lowerMap);
	  if (it != TheMapCache->end())
	  {
      GadgetStaticTextSetText(textEntryMapDisplay, it->second.m_displayName);
    }
    GadgetTextEntrySetText( textEntryPlayerName, TheSkirmishGameInfo->getSlot(0)->getName() );
		if (skirmishDirectStrike)
			FitDirectStrikeRoom(TheSkirmishGameInfo);
		if (skirmishApocalypse)
			FitApocalypseRoom(TheSkirmishGameInfo, APOCALYPSE_SKIRMISH_SEATS);
		if (skirmishAod)
			FitAodRoom(TheSkirmishGameInfo, AOD_SKIRMISH_SEATS);
		if (skirmishKoth)
			FitKothRoom(TheSkirmishGameInfo);
		if (skirmishDeathmatch)
			FitDeathmatchRoom(TheSkirmishGameInfo);
    UpdateSlotList( TheSkirmishGameInfo, comboBoxPlayer,
										comboBoxColor, comboBoxPlayerTemplate,
									  comboBoxTeam, NULL, buttonStart, buttonMapStartPosition );
		UpdateAIPersonaComboBoxes( TheSkirmishGameInfo, comboBoxAIPersona );
		UpdateHandicapComboBoxes( TheSkirmishGameInfo, comboBoxHandicap, comboBoxTeam );
		UpdateLobbySeatVisuals( TheSkirmishGameInfo );
		updateMapStartSpots(TheSkirmishGameInfo, buttonMapStartPosition, FALSE);
		// the player's own seat and no more; the scroll stays on the first page (seatScrollMax)
		if (skirmishApocalypse)
			HideLobbySeatRowsFrom(parentSkirmishGameOptions, "SkirmishGameOptionsMenu.wnd", APOCALYPSE_SKIRMISH_SEATS);
		if (skirmishAod)
			HideLobbySeatRowsFrom(parentSkirmishGameOptions, "SkirmishGameOptionsMenu.wnd", AOD_SKIRMISH_SEATS);
    doUpdateSlotList = TRUE;
  }
}
void updateSkirmishGameOptions( void );
void skirmishPositionStartSpots( void )
{
	positionStartSpots( TheSkirmishGameInfo, buttonMapStartPosition, windowMap);

	updateSkirmishGameOptions();
}
//-------------------------------------------------------------------------------------------------
/** Init TextEntryMapDisplay */
//-------------------------------------------------------------------------------------------------
void initSkirmishGameOptions( void )
{

}

static const char *layoutFilename = "SkirmishGameOptionsMenu.wnd";
static const char *parentName = "SkirmishGameOptionsMenuParent";
static const char *gadgetsToHide[] =
{
	"TextEntryPlayerName",
	"StaticTextPlayers",
	"StaticTextColor",
	"StaticTextTeam",
	"StaticTextHandicap",
	"StaticTextFaction",
	NULL // keep this last
};
static const char *perPlayerGadgetsToHide[] =
{
	"ComboBoxPlayer",
	"ComboBoxTeam",
	"ComboBoxHandicap",
	"ComboBoxColor",
	"ComboBoxPlayerTemplate",
	"ComboBoxAIPersona",
	NULL // keep this last
};

//-------------------------------------------------------------------------------------------------
/** Update options on screen */
//-------------------------------------------------------------------------------------------------
void updateSkirmishGameOptions( void )
{
	Bool isSkirmish = TRUE;
	const MapMetaData *md = TheMapCache->findMap(TheSkirmishGameInfo->getMap());
	if (md)
	{
		isSkirmish = md->m_isMultiplayer; // we can now select solo campaign maps in Skirmish.
    GadgetStaticTextSetText(textEntryMapDisplay, md->m_displayName);
	}
	else
	{
		DEBUG_CRASH(("map not found, should not happen"));
		UnicodeString mapDisplay;
		mapDisplay.translate(AsciiString(TheSkirmishGameInfo->getMap().str()));
		GadgetStaticTextSetText(textEntryMapDisplay, mapDisplay);
	}
	if (isSkirmish)
	{
		ShowUnderlyingGUIElements(TRUE, layoutFilename, parentName, gadgetsToHide, perPlayerGadgetsToHide );
		UpdateAIPersonaComboBoxes( TheSkirmishGameInfo, comboBoxAIPersona );	// a human seat has none
		UpdateLobbySeatVisuals( TheSkirmishGameInfo );
	}
	else
	{
		ShowUnderlyingGUIElements(FALSE, layoutFilename, parentName, gadgetsToHide, perPlayerGadgetsToHide );
		for (Int i=1; i<MAX_SLOTS; ++i)
		{
			GadgetComboBoxSetSelectedPos(comboBoxPlayer[i], 0);
		}
	}
  if ( comboBoxSuperweapons )
    UpdateSuperweaponComboBox( comboBoxSuperweapons, TheSkirmishGameInfo, TRUE );
  if ( comboBoxUnitLimit )
    UpdateUnitLimitComboBox( comboBoxUnitLimit, TheSkirmishGameInfo, TRUE );
  if ( checkBoxDayNight )
    UpdateDayNightCheckBox( checkBoxDayNight, TheSkirmishGameInfo, TRUE );
  if ( checkBoxSupplyRegrow )
    UpdateSupplyRegrowCheckBox( checkBoxSupplyRegrow, TheSkirmishGameInfo, TRUE );
  if ( checkBoxExtremeAI )
    UpdateExtremeAICheckBox( checkBoxExtremeAI, TheSkirmishGameInfo, TRUE );
  if ( checkBoxAISurrender )
    UpdateAISurrenderCheckBox( checkBoxAISurrender, TheSkirmishGameInfo, TRUE );
  if ( checkBoxFearlessAI )
    UpdateFearlessAICheckBox( checkBoxFearlessAI, TheSkirmishGameInfo, TRUE );
  if ( comboBoxIncomeSharing )
    UpdateIncomeSharingComboBox( comboBoxIncomeSharing, TheSkirmishGameInfo, TRUE );
  if ( comboBoxTechRespawn )
    UpdateTechRespawnComboBox( comboBoxTechRespawn, TheSkirmishGameInfo, TRUE );
  if ( comboBoxSupplyPileLimit )
    UpdateSupplyPileLimitComboBox( comboBoxSupplyPileLimit, TheSkirmishGameInfo, TRUE );
  Int itemCount = GadgetComboBoxGetLength(comboBoxStartingCash);
  Int index;
  for ( index = 0; index < itemCount; index++ )
  {
    Int value  = (Int)(intptr_t)GadgetComboBoxGetItemData(comboBoxStartingCash, index);
    if ( value == TheSkirmishGameInfo->getStartingCash().countMoney() )
    {
      GadgetComboBoxSetSelectedPos(comboBoxStartingCash, index, TRUE);
      break;
    }
  }

  // see LanGameOptionsMenu: an amount from the player's INI that the list does not carry
  if ( index == itemCount )
    PopulateStartingCashComboBox( comboBoxStartingCash, TheSkirmishGameInfo );
}

//-------------------------------------------------------------------------------------------------
/** Initialize the Skirmish Game Options Menu */
//-------------------------------------------------------------------------------------------------
void SkirmishGameOptionsMenuInit( WindowLayout *layout, void *userData )
{
	if (TheGameEngine->getQuitting())
		return;

	stillNeedsToSetOptions = FALSE;

	comboBoxGameSpeedID = TheNameKeyGenerator->nameToKey( AsciiString( "SkirmishGameOptionsMenu.wnd:ComboBoxGameSpeed" ) );
	
	sandboxOk = FALSE;
  doUpdateSlotList = FALSE;
  if( !TheSkirmishGameInfo )
	{
    TheSkirmishGameInfo = NEW SkirmishGameInfo;
		SignalUIInteraction(SHELL_SCRIPT_HOOK_SKIRMISH_OPENED);
	}
  else if( TheSkirmishGameInfo->isInGame() )
	{
    TheSkirmishGameInfo->endGame();
	}
	else
	{
		SignalUIInteraction(SHELL_SCRIPT_HOOK_SKIRMISH_OPENED);
	}
  TheSkirmishGameInfo->init();  
  TheSkirmishGameInfo->clearSlotList();
	TheSkirmishGameInfo->reset();
  Int localIP = TheSkirmishGameInfo->getSlot(0)->getIP();
	TheSkirmishGameInfo->setLocalIP(localIP);

  TheSkirmishGameInfo->enterGame();

  EnableSlotListUpdates(FALSE);
	//initialize the gadgets
	InitSkirmishGameGadgets();
  EnableSlotListUpdates(TRUE);

  SkirmishPreferences prefs;
  GameSlot gSlot;
  gSlot.setName(prefs.getUserName());
  gSlot.setState( SLOT_PLAYER, prefs.getUserName() );
  gSlot.setColor(prefs.getPreferredColor());
  gSlot.setPlayerTemplate(prefs.getPreferredFaction());
  TheSkirmishGameInfo->setSlot(0,gSlot);

	SkirmishBattleHonors honors;
	if (honors.getWins() > 10)
		gSlot.setState(SLOT_BRUTAL_AI);
	else if (honors.getWins() > 5)
		gSlot.setState(SLOT_MED_AI);
	else
		gSlot.setState(SLOT_EASY_AI);
	TheSkirmishGameInfo->setSlot(1, gSlot);

	ParseAsciiStringToGameInfo(TheSkirmishGameInfo,
		skirmishDirectStrike ? prefs.getAsciiString("DirectStrikeSlotList", AsciiString::TheEmptyString)
		: skirmishApocalypse ? prefs.getAsciiString("ApocalypseSlotList", AsciiString::TheEmptyString)
		: skirmishAod ? prefs.getAsciiString("AodSlotList", AsciiString::TheEmptyString)
		: skirmishKoth ? prefs.getAsciiString("KothSlotList", AsciiString::TheEmptyString)
		: skirmishDeathmatch ? prefs.getAsciiString("DeathmatchSlotList", AsciiString::TheEmptyString) : prefs.getSlotList());
	// -seed repeats a match set up here too, as it does -autoskirmish's (GameEngine.cpp): the same match from the
	// same choices
	TheSkirmishGameInfo->setSeed((TheGlobalData->m_fixedSeed >= 0) ? TheGlobalData->m_fixedSeed : Clock_Milliseconds_Coarse());

	UnsignedInt isPreorder = 0;
	GetUnsignedIntFromRegistry("", "Preorder", isPreorder);
	if (isPreorder != 0)
	{
		TheSkirmishGameInfo->markPlayerAsPreorder(0);
	}

  TheSkirmishGameInfo->setStartingCash( prefs.getStartingCash() );
  TheSkirmishGameInfo->setSuperweaponRestriction( prefs.getSuperweaponRestriction() );
  TheSkirmishGameInfo->setUnitLimit( prefs.getInt( "UnitLimit", 0 ) );
  TheSkirmishGameInfo->setStartShrouded( FALSE );	// the saved slot list may carry an old SH=1
  TheSkirmishGameInfo->setDayNight( prefs.getInt( "DayNight", 0 ) != 0 );
  TheSkirmishGameInfo->setSupplyRegrow( prefs.getInt( "SupplyRegrow", 1 ) != 0 );
  TheSkirmishGameInfo->setExtremeAI( prefs.getInt( "ExtremeAI", 0 ) != 0 );
  TheSkirmishGameInfo->setAISurrender( prefs.getInt( "AISurrender", 1 ) != 0 );
  TheSkirmishGameInfo->setFearlessAI( prefs.getInt( "FearlessAI", 0 ) != 0 );
  TheSkirmishGameInfo->setIncomeSharing( prefs.getInt( "IncomeSharing", INCOME_SHARING_OFF ) );
  TheSkirmishGameInfo->setTechRespawn( prefs.getInt( "TechRespawn", 0 ) );
  TheSkirmishGameInfo->setSupplyPileLimit( prefs.getInt( "SupplyPileLimit", 0 ) );
  // Pro Rules are for people playing each other; a skirmish against the computer never has them.
  TheSkirmishGameInfo->setProRules( FALSE );
 
  TheSkirmishGameInfo->setMap(prefs.getPreferredMap());
	// Direct Strike stands on a lane map from the start, a stand-in for the seats and start spots;
	// Start makes the match's own
	if (skirmishDirectStrike)
	{
		SetDirectStrikeMap(TheSkirmishGameInfo);
		FitDirectStrikeRoom(TheSkirmishGameInfo);
	}
	// Apocalypse the same way: a stand-in map for the seats, Start makes the match's own
	if (skirmishApocalypse)
	{
		FitApocalypseRoom(TheSkirmishGameInfo, APOCALYPSE_SKIRMISH_SEATS);	// the default Easy AI in seat 2 goes too
		SetApocalypseMap(TheSkirmishGameInfo);
	}
	// and Art of Defense: the player alone on a stand-in map, Start makes the match's own; the difficulty he played last
	if (skirmishAod)
	{
		FitAodRoom(TheSkirmishGameInfo, AOD_SKIRMISH_SEATS);
		SetAodMap(TheSkirmishGameInfo);
		TheSkirmishGameInfo->setAodLevel( Aod_clampLevel( prefs.getInt( "AodLevel", AOD_LEVEL_ROOM ) ) );
	}
	// and King of the Hill: a stand-in hill for the seats, Start makes the match's own; the rules he played last
	if (skirmishKoth)
	{
		TheSkirmishGameInfo->setKothTarget( Koth_clampTarget( prefs.getInt( "KothTarget", KOTH_TARGET_ROOM ) ) );
		TheSkirmishGameInfo->setKothMinutes( Koth_clampMinutes( prefs.getInt( "KothMinutes", KOTH_MINUTES_ROOM ) ) );
		FitKothRoom(TheSkirmishGameInfo);
		SetKothMap(TheSkirmishGameInfo);
	}
	// and Deathmatch: the map he played last like any skirmish, the rules he played last; any other room is no Deathmatch
	if (skirmishDeathmatch)
	{
		TheSkirmishGameInfo->setDeathmatchTarget( Deathmatch_clampTarget( prefs.getInt( "DeathmatchTarget", DEATHMATCH_TARGET_ROOM ) ) );
		TheSkirmishGameInfo->setDeathmatchMinutes( Deathmatch_clampMinutes( prefs.getInt( "DeathmatchMinutes", DEATHMATCH_MINUTES_ROOM ) ) );
		FitDeathmatchRoom(TheSkirmishGameInfo);
	}
	else
		TheSkirmishGameInfo->setDeathmatchTarget( 0 );
	const MapMetaData *md = TheMapCache->findMap(TheSkirmishGameInfo->getMap());
	if (!md)
	{
		TheSkirmishGameInfo->setMapCRC(0);
		TheSkirmishGameInfo->setMapSize(0);
	}
	else
	{
		TheSkirmishGameInfo->setMapCRC(md->m_CRC);
		TheSkirmishGameInfo->setMapSize(md->m_filesize);
	}

	AsciiString lowerMap = prefs.getPreferredMap();
	lowerMap.toLower();
	std::map<AsciiString, MapMetaData>::iterator it = TheMapCache->find(lowerMap);
	if (it != TheMapCache->end())
	{
    GadgetStaticTextSetText(textEntryMapDisplay, it->second.m_displayName);
  }

	skirmishPositionStartSpots();
	//updateSkirmishGameOptions();
	//initSkirmishGameOptions();

	// the game speed combo, which a stock layout does not have (chosenGameSpeedPercent)
	// a Direct Strike room opens at 1.0x and its lobby's speed chip picks on this hidden box
	populateGameSpeedComboBox( skirmishDirectStrike ? (Int)RETAIL_GAME_SPEED_PERCENT : prefs.getInt( "GameSpeed", PLAYER_GAME_SPEED_PERCENT_DEFAULT ) );
	buttonStart->winSetText(TheGameText->fetch("GUI:Start"));
	/* hey, for now we're also going to disable the map select button until it doesn't crash */
	//buttonSelectMap->winEnable( FALSE );
	//buttonSelectMap->winEnable( TRUE );
	//updateSkirmishGameOptions();

	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		if (!comboBoxColor[i])
			continue;
		comboBoxColor[i]->winEnable(TRUE);
		comboBoxPlayerTemplate[i]->winEnable(TRUE);
		comboBoxTeam[i]->winEnable(TRUE);
	}

	// Show the Menu
	layout->hide( FALSE );
	
	// Set Keyboard to Main Parent
	TheWindowManager->winSetFocus( parentSkirmishGameOptions );

	// animate controls
  TheShell->showShellMap(TRUE);
//	TheShell->registerWithAnimateManager(buttonExit, WIN_ANIMATION_SLIDE_RIGHT, TRUE, 1);
  doUpdateSlotList = TRUE;
  skirmishUpdateSlotList();
	justEntered = TRUE;
	initialGadgetDelay = 2;
	GameWindow *win = TheWindowManager->winGetWindowFromId(NULL, TheNameKeyGenerator->nameToKey("SkirmishGameOptionsMenu.wnd:SubParent"));
	if(win)
		win->winHide(TRUE);
	buttonPushed = FALSE;
}// void SkirmishGameOptionsMenuInit( WindowLayout *layout, void *userData )

//-------------------------------------------------------------------------------------------------
/** This is called when a shutdown is complete for this menu */
//-------------------------------------------------------------------------------------------------
static void shutdownComplete( WindowLayout *layout )
{

	// hide the layout
	layout->hide( TRUE );
  TheShell->shutdownComplete( layout );

	// our shutdown is complete
	// what the munkees does this do?

	//TheShell->shutdownComplete( layout, (LANnextScreen != NULL) );

	//if (LANnextScreen != NULL)
	//{
	//	TheShell->push(LANnextScreen);
	//}

	//LANnextScreen = NULL;

}  // end if

//-------------------------------------------------------------------------------------------------
/** Skirmish Game Options menu shutdown method */
//-------------------------------------------------------------------------------------------------
void SkirmishGameOptionsMenuShutdown( WindowLayout *layout, void *userData )
{
	SignalUIInteraction(SHELL_SCRIPT_HOOK_SKIRMISH_CLOSED);

	ShutdownLobbyTabs();
	ShutdownLobbySeatVisuals();

	TheMouse->setCursor(Mouse::ARROW);
	TheMouse->setMouseText(UnicodeString::TheEmptyString,NULL,NULL);
  // if we are shutting down for an immediate pop, skip the animations
	Bool popImmediate = *(Bool *)userData;
	if( popImmediate )
	{

		shutdownComplete( layout );
		return;

	}  //end if

	TheShell->reverseAnimatewindow();

	
	// hide menu
//	layout->hide( TRUE );

	// our shutdown is complete
	TheTransitionHandler->reverse("SkirmishGameOptionsMenuFade");
	
}  // void SkirmishGameOptionsMenuShutdown( WindowLayout *layout, void *userData )

//-------------------------------------------------------------------------------------------------
/** Skirmish Game Options menu update method */
//-------------------------------------------------------------------------------------------------
void SkirmishGameOptionsMenuUpdate( WindowLayout * layout, void *userData)
{
	if (TheGameLogic->isInShellGame() && TheGameLogic->getFrame() == 1)
	{
		SignalUIInteraction(SHELL_SCRIPT_HOOK_SKIRMISH_ENTERED_FROM_GAME);
	}

	if(justEntered)
	{
		if(initialGadgetDelay == 1)
		{
			stillNeedsToSetOptions = TRUE;
			TheWindowManager->winSetFocus( parentSkirmishGameOptions );
			initialGadgetDelay = 2;
			justEntered = FALSE;
		}
		else
			initialGadgetDelay--;
	}

	// Coming back from a game, the shell map will be reloading,
	// in which case this transition isn't wanted until the load is done.
	if(stillNeedsToSetOptions && !TheGameLogic->isLoadingMap())
	{
		TheTransitionHandler->setGroup("SkirmishGameOptionsMenuFade");
		stillNeedsToSetOptions = FALSE;
	}

	// Back deletes the room's game at once, and the screen goes on updating while it animates out.
	// A ninth player on a map with too few start spots takes the room to a generated one, which then
	// follows the seats.
	if (TheSkirmishGameInfo && (GenerateMapForCrowdedRoom(TheSkirmishGameInfo) || FitRandomMapToRoom(TheSkirmishGameInfo)))
	{
		skirmishPositionStartSpots();
		skirmishUpdateSlotList();
	}

	// a team change held while its list was open lands now
	LobbyRoomUpdate();

	if(TheShell->isAnimFinished() && TheTransitionHandler->isFinished())
			TheShell->shutdownComplete( layout );
}// void SkirmishGameOptionsMenuUpdate( WindowLayout * layout, void *userData)

//-------------------------------------------------------------------------------------------------
/** Skirmish Game Options menu input callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType SkirmishGameOptionsMenuInput( GameWindow *window, UnsignedInt msg,
																			 WindowMsgData mData1, WindowMsgData mData2 )
{
	switch( msg ) 
	{

		// --------------------------------------------------------------------------------------------
		case GWM_CHAR:
		{
			UnsignedByte key = mData1;
			UnsignedByte state = mData2;

			switch( key )
			{
				// ----------------------------------------------------------------------------------------
				case KEY_ESC:
				{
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
					// a touch room's open seat sheet closes first (the phone's Back is Escape)
					if( LobbySeatSheetEscape( BitTest( state, KEY_STATE_UP ) ) )
						return MSG_HANDLED;
					// an open record closes first
					if( BitTest( state, KEY_STATE_UP ) && recordPopover && !recordPopover->winIsHidden() )
						showRecord( FALSE );
					else if( BitTest( state, KEY_STATE_UP ) && presetPopover && !presetPopover->winIsHidden() )
						showPresets( FALSE );
					else if( BitTest( state, KEY_STATE_UP ) )
					{
						TheWindowManager->winSendSystemMsg( window, GBM_SELECTED,
																							(WindowMsgData)buttonExit, buttonExitID );
					}  // end if
					// don't let key fall through anywhere else
					return MSG_HANDLED;
				}  // end escape
			}  // end switch( key )
		}  // end char
		break;

		// a wheel over the seats, or a click on their strips and track, that nothing under it took scrolls
		// them; a press on the track's thumb drags it, its moves and release held here until the release
		case GWM_WHEEL_UP:
		case GWM_WHEEL_DOWN:
		case GWM_LEFT_DOWN:
		case GWM_LEFT_DRAG:
		case GWM_LEFT_UP:
		{
			if ( ( recordPopover && !recordPopover->winIsHidden() ) || ( presetPopover && !presetPopover->winIsHidden() ) )
				break;
			if ( LobbyRoomInput( msg, mData1 ) )
				return MSG_HANDLED;
			break;
		}
	}  // end switch( msg )
	return MSG_IGNORED;
}//WindowMsgHandledType SkirmishGameOptionsMenuInput( GameWindow *window, UnsignedInt msg,


//-------------------------------------------------------------------------------------------------
/** Skirmish Game Options menu window system callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType SkirmishGameOptionsMenuSystem( GameWindow *window, UnsignedInt msg, 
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
				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();
        if ( controlID == comboBoxStartingCashID )
        {
          handleStartingCashSelection();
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
        else if ( HandleAIPersonaSelection( TheSkirmishGameInfo, comboBoxAIPersona, comboBoxAIPersonaID, (NameKeyType)controlID ) )
        {
          // the slot has it; Skirmish.ini keeps it with the rest of the slot list
        }
        else if ( HandleHandicapSelection( TheSkirmishGameInfo, comboBoxHandicap, comboBoxHandicapID, (NameKeyType)controlID ) )
        {
          // the same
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
            else if (controlID == comboBoxPlayerID[i])
            {
              handlePlayerSelection(i);
            }
				  }
        }
				sandboxOk = FALSE;
        skirmishUpdateSlotList();
        break;
			}// case GCM_SELECTED:
		//-------------------------------------------------------------------------------------------------
		case GBM_SELECTED:
			{
				
				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();
///				static NameKeyType buttonResetFPSID = TheNameKeyGenerator->nameToKey( AsciiString( "SkirmishGameOptionsMenu.wnd:ButtonResetFPS" ) );
				if(buttonPushed)
					break;
				if ( controlID == checkBoxDayNightID )
				{
					TheSkirmishGameInfo->setDayNight( GadgetCheckBoxIsChecked( control ) );
					break;
				}
				if ( controlID == checkBoxSupplyRegrowID )
				{
					TheSkirmishGameInfo->setSupplyRegrow( GadgetCheckBoxIsChecked( control ) );
					break;
				}
				if ( controlID == checkBoxExtremeAIID )
				{
					TheSkirmishGameInfo->setExtremeAI( GadgetCheckBoxIsChecked( control ) );
					break;
				}
				if ( controlID == checkBoxAISurrenderID )
				{
					TheSkirmishGameInfo->setAISurrender( GadgetCheckBoxIsChecked( control ) );
					break;
				}
				if ( controlID == checkBoxFearlessAIID )
				{
					TheSkirmishGameInfo->setFearlessAI( GadgetCheckBoxIsChecked( control ) );
					break;
				}
				if ( LobbyTabClicked( (NameKeyType)controlID ) )
					break;
				if ( LobbyRulesModalHandleButton( (NameKeyType)controlID ) )
					break;
				if ( controlID == buttonRecordID || controlID == buttonRecordCloseID )
				{
					showRecord( controlID == buttonRecordID );
					break;
				}
				if ( presetPopover && ( controlID == buttonPresetsID || controlID == buttonPresetsCloseID ) )
				{
					showPresets( controlID == buttonPresetsID && presetPopover->winIsHidden() );
					break;
				}
				if ( presetPopover && selectedCustomPreset >= 0 && ( controlID == presetSaveID || controlID == presetClearID ) )
				{
					if ( controlID == presetSaveID )
						saveCustomPreset( selectedCustomPreset );
					else
						clearCustomPreset( selectedCustomPreset );
					fillPresetList();
					selectedCustomPreset = -1;
					showCustomButtons();
					break;
				}
				if ( presetPopover && selectedCustomPreset >= 0 && controlID == presetLoadID )
				{
					// as a double click on the slot's row does
					for ( Int row = 0; row < GadgetListBoxGetNumEntries( presetList ); ++row )
					{
						if ( (Int)(intptr_t)GadgetListBoxGetItemData( presetList, row ) == CUSTOM_PRESET_ROW + selectedCustomPreset )
						{
							TheWindowManager->winSendSystemMsg( window, GLM_DOUBLE_CLICKED, (WindowMsgData)presetList, row );
							break;
						}
					}
					break;
				}
				if ( controlID == buttonExitID )
				{
					buttonPushed = TRUE;
          SkirmishPreferences prefs;
          prefs.write();
					if( skirmishMapSelectLayout )
						{
							skirmishMapSelectLayout->destroyWindows();
							skirmishMapSelectLayout->deleteInstance();
							skirmishMapSelectLayout = NULL;
						}
					TheShell->pop();
          if (TheGameInfo == TheSkirmishGameInfo)
            TheGameInfo = NULL;	// or it is left pointing at freed memory
          delete TheSkirmishGameInfo;
          TheSkirmishGameInfo = NULL;

				} //if ( controlID == buttonBack )
//				else if ( controlID == buttonResetFPSID )
//				{
//					static NameKeyType sliderGameSpeedID = TheNameKeyGenerator->nameToKey( AsciiString( "SkirmishGameOptionsMenu.wnd:SliderGameSpeed" ) );
//					GameWindow *sliderGameSpeed = TheWindowManager->winGetWindowFromId( parentSkirmishGameOptions, sliderGameSpeedID );
//					GadgetSliderSetPosition( sliderGameSpeed, TheGlobalData->m_framesPerSecondLimit );
//				}
				else if ( controlID == buttonSelectMapID )
				{
					sandboxOk = FALSE;
					//buttonBack->winEnable( false );
					skirmishMapSelectLayout = TheWindowManager->winCreateLayout( AsciiString( "Menus/SkirmishMapSelectMenu.wnd" ) );
					skirmishMapSelectLayout->runInit();
					skirmishMapSelectLayout->hide( FALSE );
					skirmishMapSelectLayout->bringForward();

				}
				else if ( controlID == buttonStartID )
				{
					buttonPushed = TRUE;
          SkirmishPreferences prefs;
          prefs.write();
					startPressed();
				}
				else if ( controlID == buttonResetID )
				{
					SkirmishBattleHonors stats;
					stats.clear();
					stats.write();
					populateSkirmishBattleHonors();
				}
				else
				{
					for (Int i = 0; i < MAX_SLOTS; i++)
					{
						if (controlID == buttonMapStartPositionID[i] && IsDirectStrikeMap(TheSkirmishGameInfo->getMap()))
						{
							// a Direct Strike seat: this spot, an open seat's row or a team's head (GUIUtil.cpp's dsMoveTo)
							handleStartPositionSelection(TheSkirmishGameInfo->getLocalSlotNum(), i);
							skirmishUpdateSlotList();
							sandboxOk = FALSE;
						}
						else if (controlID == buttonMapStartPositionID[i])
						{
							Int playerIdxInPos = -1;
							for (Int j=0; j<MAX_SLOTS; ++j)
							{
								GameSlot *slot = TheSkirmishGameInfo->getSlot(j);
								if (slot && slot->getStartPos() == i)
								{
									playerIdxInPos = j;
									break;
								}
							}
							if (playerIdxInPos >= 0)
							{
								GameSlot *slot = TheSkirmishGameInfo->getSlot(playerIdxInPos);
								if (playerIdxInPos == TheSkirmishGameInfo->getLocalSlotNum() || (TheSkirmishGameInfo->amIHost() && slot && slot->isAI()))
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
									nextPlayer = TheSkirmishGameInfo->getLocalSlotNum();
								handleStartPositionSelection(nextPlayer, i);
							}
							skirmishUpdateSlotList();
							sandboxOk = FALSE;
						}
					}
				}
				break;
			}// case GBM_SELECTED:
		//-------------------------------------------------------------------------------------------------
		case GBM_SELECTED_RIGHT:
		{
			GameWindow *control = (GameWindow *)mData1;
			Int controlID = control->winGetWindowId();
			for (Int i = 0; i < MAX_SLOTS; i++)
			{
				if (controlID == buttonMapStartPositionID[i])
				{
					Int playerIdxInPos = -1;
					for (Int j=0; j<MAX_SLOTS; ++j)
					{
						GameSlot *slot = TheSkirmishGameInfo->getSlot(j);
						if (slot && slot->getStartPos() == i)
						{
							playerIdxInPos = j;
							break;
						}
					}
					if (playerIdxInPos >= 0)
					{
						GameSlot *slot = TheSkirmishGameInfo->getSlot(playerIdxInPos);
						if (playerIdxInPos == TheSkirmishGameInfo->getLocalSlotNum() || (TheSkirmishGameInfo->amIHost() && slot && slot->isAI()))
						{
							// it's one of my type.  Remove it.
							handleStartPositionSelection(playerIdxInPos, -1);
						}
						skirmishUpdateSlotList();
						sandboxOk = FALSE;
					}
				}
			}					
			break;
		}
		//-------------------------------------------------------------------------------------------------
		case GLM_SELECTED:
		case GLM_DOUBLE_CLICKED:
		{
			// the Art of Defense room hides the presets; a pick that reaches the list anyway seats no computer
			if ( !presetPopover || (GameWindow *)mData1 != presetList || (Int)mData2 < 0 || skirmishAod )
				break;
			const Int preset = (Int)(intptr_t)GadgetListBoxGetItemData( presetList, (Int)mData2 );
			Bool loaded = FALSE;
			if ( preset >= CUSTOM_PRESET_ROW && preset < CUSTOM_PRESET_ROW + CUSTOM_PRESETS )
			{
				// an empty slot takes the room at once; a saved one is picked, and a double click loads it
				const Int slot = preset - CUSTOM_PRESET_ROW;
				UserPreferences pref;
				pref.load( theCustomPresetFile );
				selectedCustomPreset = slot;
				if ( customPresetPlayers( pref, slot ) == 0 )
				{
					saveCustomPreset( slot );
					fillPresetList();
					selectedCustomPreset = -1;
				}
				else if ( msg == GLM_DOUBLE_CLICKED )
					loaded = loadCustomPreset( slot );
				showCustomButtons();
				if ( !loaded )
					break;
			}
			else if ( preset >= 0 && preset < (Int)ARRAY_SIZE( theSkirmishPresets ) && msg == GLM_SELECTED )
			{
				applySkirmishPreset( theSkirmishPresets[ preset ] );
				loaded = TRUE;
			}
			if ( !loaded )
				break;
			// the room repaints and fits its map to the new seats: a map that holds them stays, one with
			// too few start spots takes a generated one
			showPresets( FALSE );
			sandboxOk = FALSE;
			if ( !GenerateMapForCrowdedRoom( TheSkirmishGameInfo, TRUE ) )
				FitRandomMapToRoom( TheSkirmishGameInfo );
			skirmishPositionStartSpots();
			scrollSeats( 0, TRUE );
			break;
		}
		//-------------------------------------------------------------------------------------------------
	  case GEM_EDIT_DONE:
	  case GEM_UPDATE_TEXT:
      {
        GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();
        if( controlID == textEntryPlayerNameID)
        {
          TheSkirmishGameInfo->getSlot(0)->setName(GadgetTextEntryGetText(textEntryPlayerName));
          //GadgetTextEntrySetText( textEntryPlayerName, TheSkirmishGameInfo->getSlot(0)->getName() );
        }
        break;
      }

		//-------------------------------------------------------------------------------------------------
		default:
			return MSG_IGNORED;
	}//Switch
	return MSG_HANDLED;
}

void populateSkirmishBattleHonors(void)
{
	GameWindow *list = TheWindowManager->winGetWindowFromId(NULL, NAMEKEY("SkirmishGameOptionsMenu.wnd:ListboxInfo"));
	if (!list)
		return;

	SkirmishBattleHonors stats;

	list->winSetTooltipFunc(BattleHonorTooltip);
	GadgetListBoxReset( list );
	Int column = 0;
	Int row = 0;
	Int honors = stats.getHonors();

	UnicodeString uStr;
	GameWindow *streakWindow = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY("SkirmishGameOptionsMenu.wnd:StaticTextStreakValue") );
	if (streakWindow)
	{
		uStr.format(u"%d", stats.getWinStreak());
		GadgetStaticTextSetText(streakWindow, uStr);
	}
	GameWindow *bestStreakWindow = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY("SkirmishGameOptionsMenu.wnd:StaticTextBestStreakValue") );
	if (bestStreakWindow)
	{
		uStr.format(u"%d", stats.getBestWinStreak());
		GadgetStaticTextSetText(bestStreakWindow, uStr);
	}
	GameWindow *winsWindow = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY("SkirmishGameOptionsMenu.wnd:StaticTextWinsValue") );
	if (winsWindow)
	{
		uStr.format(u"%d", stats.getWins());
		GadgetStaticTextSetText(winsWindow, uStr);
	}
	GameWindow *lossesWindow = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY("SkirmishGameOptionsMenu.wnd:StaticTextLossesValue") );
	if (lossesWindow)
	{
		uStr.format(u"%d", stats.getLosses());
		GadgetStaticTextSetText(lossesWindow, uStr);
	}

	ResetBattleHonorInsertion();
	GadgetListBoxAddEntryImage(list, NULL, 0, 0, 10, 10, TRUE, GameMakeColor(255,255,255,255));
	
	// FIRST ROW OF HONORS
	row = 1; column = 0;

	// TEST FOR CHINA CAMPAIGN HONOR (GOLD, SILVER, BRONZE or GREYED OUT)
	if (stats.getCHINACampaignComplete(DIFFICULTY_HARD))
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("ChinaCampaign_G"), TRUE,
			BATTLE_HONOR_CAMPAIGN_CHINA, row, column);
	} 
	else if (stats.getCHINACampaignComplete(DIFFICULTY_NORMAL))
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("ChinaCampaign_S"), TRUE,
			BATTLE_HONOR_CAMPAIGN_CHINA, row, column);
	}
	else if (stats.getCHINACampaignComplete(DIFFICULTY_EASY))
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("ChinaCampaign_B"), TRUE,
			BATTLE_HONOR_CAMPAIGN_CHINA, row, column);
	}
	else
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("ChinaCampaign_B"), (honors & BATTLE_HONOR_CAMPAIGN_CHINA),
			BATTLE_HONOR_CAMPAIGN_CHINA, row, column);
	}

	// TEST FOR GLA CAMPAIGN HONOR (GOLD, SILVER, BRONZE or GREYED OUT)
	if (stats.getGLACampaignComplete(DIFFICULTY_HARD))
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("GLACampaign_G"), TRUE,
			BATTLE_HONOR_CAMPAIGN_GLA, row, column);
	} 
	else if (stats.getGLACampaignComplete(DIFFICULTY_NORMAL))
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("GLACampaign_S"), TRUE,
			BATTLE_HONOR_CAMPAIGN_GLA, row, column);
	}
	else if (stats.getGLACampaignComplete(DIFFICULTY_EASY))
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("GLACampaign_B"), TRUE,
			BATTLE_HONOR_CAMPAIGN_GLA, row, column);
	}
	else
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("GLACampaign_B"), (honors & BATTLE_HONOR_CAMPAIGN_GLA),
			BATTLE_HONOR_CAMPAIGN_GLA, row, column);
	}

	// TEST FOR GLA CAMPAIGN HONOR (GOLD, SILVER, BRONZE or GREYED OUT)
	if (stats.getUSACampaignComplete(DIFFICULTY_HARD))
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("USACampaign_G"), TRUE,
			BATTLE_HONOR_CAMPAIGN_USA, row, column);
	} 
	else if (stats.getUSACampaignComplete(DIFFICULTY_NORMAL))
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("USACampaign_S"), TRUE,
			BATTLE_HONOR_CAMPAIGN_USA, row, column);
	}
	else if (stats.getUSACampaignComplete(DIFFICULTY_EASY))
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("USACampaign_B"), TRUE,
			BATTLE_HONOR_CAMPAIGN_USA, row, column);
	}
	else
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("USACampaign_B"), (honors & BATTLE_HONOR_CAMPAIGN_USA),
			BATTLE_HONOR_CAMPAIGN_USA, row, column);
	}

	// TEST FOR GENERALS CHALLENGE HONOR (GOLD, SILVER, BRONZE or GREYED OUT)
	Bool completedOnHard		= FALSE;
	Bool completedOnNormal	= FALSE;
	Bool completedOnEasy		= FALSE;
	for (int i = 0; i < MAX_GLOBAL_GENERAL_TYPES; ++i)
	{
		if (stats.getChallengeCampaignComplete(i, DIFFICULTY_HARD))
			completedOnHard = TRUE;

		if (stats.getChallengeCampaignComplete(i, DIFFICULTY_NORMAL))
			completedOnNormal = TRUE;

		if (stats.getChallengeCampaignComplete(i, DIFFICULTY_EASY))
			completedOnEasy = TRUE;
	}

	if (completedOnHard)
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("Challenge_Gold"), TRUE,
			BATTLE_HONOR_CHALLENGE_MODE, row, column);
	} 
	else if (completedOnNormal)
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("Challenge_Silver"), TRUE,
			BATTLE_HONOR_CHALLENGE_MODE, row, column);
	}
	else if (completedOnEasy)
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("Challenge_Bronz"), TRUE,
			BATTLE_HONOR_CHALLENGE_MODE, row, column);
	}
	else
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("Challenge_Bronz"), FALSE,
			BATTLE_HONOR_CHALLENGE_MODE, row, column);
	}

	// TEST FOR AIR WING HONOR
	InsertBattleHonor(list, TheMappedImageCollection->findImageByName("HonorAirWing"), (honors & BATTLE_HONOR_AIR_WING),
		BATTLE_HONOR_AIR_WING, row, column);

	// TEST FOR BATTLE TANK HONOR
	InsertBattleHonor(list, TheMappedImageCollection->findImageByName("HonorBattleTank"), (honors & BATTLE_HONOR_BATTLE_TANK),
		BATTLE_HONOR_BATTLE_TANK, row, column);
	GadgetListBoxAddEntryImage(list, NULL, 2, 0, 10, 10, TRUE, GameMakeColor(255,255,255,255));

	// NEXT ROW OF HONORS
	row = 3; column = 0;

	// TEST FOR ENDURANCE HONOR (GOLD, SILVER, BRONZE or GREYED OUT)
	MapCache::const_iterator it;
	Bool missingEasy = FALSE;
	Bool missingMedium = FALSE;
	Bool missingBrutal = FALSE;
	for (it = TheMapCache->begin(); it != TheMapCache->end(); ++it)
	{
		if (!it->second.m_isOfficial || !it->second.m_isMultiplayer)
			continue;

		Bool easy = TRUE;
		Bool med = TRUE;
		Bool hard = TRUE;
		if (stats.getEnduranceMedal(it->first, SLOT_EASY_AI) == 0)
			easy = FALSE;
		if (stats.getEnduranceMedal(it->first, SLOT_MED_AI) == 0)
			med = FALSE;
		if (stats.getEnduranceMedal(it->first, SLOT_BRUTAL_AI) == 0)
			hard = FALSE;

		if (!easy && !med && !hard)
			missingEasy = TRUE;

		if (!med && !hard)
			missingMedium = TRUE;

		if (!hard)
			missingBrutal = TRUE;
	}
	if (!missingBrutal)
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("Endurance_G"), TRUE,
			BATTLE_HONOR_ENDURANCE, row, column);
	}
	else if (!missingMedium)
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("Endurance_S"), TRUE,
			BATTLE_HONOR_ENDURANCE, row, column);
	}
	else if (!missingEasy)
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("Endurance_B"), TRUE,
			BATTLE_HONOR_ENDURANCE, row, column);
	}
	else
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("Endurance_B"), FALSE,
			BATTLE_HONOR_ENDURANCE, row, column);
	}

	// TEST FOR APOCALYPSE HONOR
	InsertBattleHonor(list, TheMappedImageCollection->findImageByName("Apocalypse"), (honors & BATTLE_HONOR_APOCALYPSE),
		BATTLE_HONOR_APOCALYPSE, row, column);

	// TEST FOR BLITZ HONOR
	if (honors & BATTLE_HONOR_BLITZ5)
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("HonorBlitz5"), TRUE,
			BATTLE_HONOR_BLITZ5, row, column);
	}
	else if (honors & BATTLE_HONOR_BLITZ10)
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("HonorBlitz10"), TRUE,
			BATTLE_HONOR_BLITZ10, row, column);
	}
	else
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("HonorBlitz10"), FALSE,
			BATTLE_HONOR_BLITZ10, row, column);
	}

	// TEST FOR STREAK HONOR
	Int streak = stats.getBestWinStreak();
	uStr.format(u"%10d", streak);
	if (streak >= 1000)
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("HonorStreak_1000"), TRUE,
			BATTLE_HONOR_STREAK, row, column, uStr, streak);
	}
	else if (streak >= 500)
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("HonorStreak_500"), TRUE,
			BATTLE_HONOR_STREAK, row, column, uStr, streak);
	}
	else if (streak >= 100)
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("HonorStreak_100"), TRUE,
			BATTLE_HONOR_STREAK, row, column, uStr, streak);
	}
	else if (streak >= 25)
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("HonorStreak_G"), TRUE,
			BATTLE_HONOR_STREAK, row, column, uStr, streak);
	}
	else if (streak >= 10)
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("HonorStreak_S"), TRUE,
			BATTLE_HONOR_STREAK, row, column, uStr, streak);
	}
	else if (streak >= 3)
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("HonorStreak_B"), TRUE,
			BATTLE_HONOR_STREAK, row, column, uStr, streak);
	}
	else
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("HonorStreak_B"), FALSE,
			BATTLE_HONOR_STREAK, row, column, uStr, streak);
	}

	// TEST FOR DOMINATION HONOR
	Int totalWins = stats.getWins();
	uStr.format(u"%10d", totalWins);
	if (totalWins >= 10000)
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("Domination_10000"), TRUE,
			BATTLE_HONOR_DOMINATION, row, column, uStr, totalWins);
	}
	else if (totalWins >= 1000)
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("Domination_1000"), TRUE,
			BATTLE_HONOR_DOMINATION, row, column, uStr, totalWins);
	}
	else if (totalWins >= 500)
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("Domination_500"), TRUE,
			BATTLE_HONOR_DOMINATION, row, column, uStr, totalWins);
	}
	else if (totalWins >= 100)
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("Domination_100"), TRUE,
			BATTLE_HONOR_DOMINATION, row, column, uStr, totalWins);
	}
	else
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("Domination_100"), FALSE,
			BATTLE_HONOR_DOMINATION, row, column, uStr, totalWins);
	}

	// TEST FOR ULTIMATE HONOR
	Bool perfect = TRUE;
	for (it = TheMapCache->begin(); it != TheMapCache->end(); ++it)
	{
		if (!it->second.m_isOfficial || !it->second.m_isMultiplayer)
			continue;
	
		Int totalOpponentSlots = it->second.m_numPlayers - 1;
		Int numBrutalOpponentsBeaten = stats.getEnduranceMedal(it->first, SLOT_BRUTAL_AI);
		if (numBrutalOpponentsBeaten < totalOpponentSlots)
		{
			perfect = FALSE;
			break;
		}
	}
	InsertBattleHonor(list, TheMappedImageCollection->findImageByName("Ultimate"), perfect,
		BATTLE_HONOR_ULTIMATE, row, column);

	// TEST FOR CHALLENGE HONOR

	/*
	InsertBattleHonor(list, TheMappedImageCollection->findImageByName("Loyalty_USA"), (honors & BATTLE_HONOR_LOYALTY_USA),
		BATTLE_HONOR_LOYALTY_USA, row, column);
	InsertBattleHonor(list, TheMappedImageCollection->findImageByName("Loyalty_China"), (honors & BATTLE_HONOR_LOYALTY_CHINA),
		BATTLE_HONOR_LOYALTY_CHINA, row, column);
	InsertBattleHonor(list, TheMappedImageCollection->findImageByName("Loyalty_GLA"), (honors & BATTLE_HONOR_LOYALTY_GLA),
		BATTLE_HONOR_LOYALTY_GLA, row, column);
	*/

	/*
	if(BitTest(challenge, BH_CHALLENGE_MASK_7))
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("HonorChallenge7"), TRUE,
			BATTLE_HONOR_CHALLENGE, row, column);
	}
	else if (BitTest(challenge, BH_CHALLENGE_MASK_6))
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("HonorChallenge6"), TRUE,
			BATTLE_HONOR_CHALLENGE, row, column);
	}
	else if (BitTest(challenge, BH_CHALLENGE_MASK_5))
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("HonorChallenge5"), TRUE,
			BATTLE_HONOR_CHALLENGE, row, column);
	}
	else if (BitTest(challenge, BH_CHALLENGE_MASK_4))
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("HonorChallenge4"), TRUE,
			BATTLE_HONOR_CHALLENGE, row, column);
	}
	else if (BitTest(challenge, BH_CHALLENGE_MASK_3))
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("HonorChallenge3"), TRUE,
			BATTLE_HONOR_CHALLENGE, row, column);
	}
	else if (BitTest(challenge, BH_CHALLENGE_MASK_2))
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("HonorChallenge2"), TRUE,
			BATTLE_HONOR_CHALLENGE, row, column);
	}
	else if (BitTest(challenge, BH_CHALLENGE_MASK_1))
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("HonorChallenge1"), TRUE,
			BATTLE_HONOR_CHALLENGE, row, column);
	}
	else
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("HonorChallenge1"), FALSE,
			BATTLE_HONOR_CHALLENGE, row, column);
	}
	*/

	UnsignedInt isPreorder = 0;
	GetUnsignedIntFromRegistry("", "Preorder", isPreorder);
	if (isPreorder != 0)
	{
		InsertBattleHonor(list, TheMappedImageCollection->findImageByName("OfficersClub"), TRUE,
			BATTLE_HONOR_OFFICERSCLUB, row, column);
	}
}

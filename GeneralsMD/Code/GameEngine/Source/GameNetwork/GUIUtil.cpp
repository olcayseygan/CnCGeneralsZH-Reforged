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

// FILE: GUIUtil.cpp //////////////////////////////////////////////////////
// Author: Matthew D. Campbell, Sept 2002

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "GameNetwork/GUIUtil.h"
#include "GameNetwork/RoomPicks.h"
#include "GameNetwork/NetworkDefs.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/MapUtil.h"
#include "Common/NameKeyGenerator.h"

#include "Common/MultiplayerSettings.h"
#include "GameClient/GadgetCheckBox.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/GadgetComboBox.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GameText.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Gadget.h"
#include "GameClient/Image.h"
#include "GameNetwork/Online/OnlineQueues.h"
#include "GameClient/Mouse.h"
#include "GameClient/UIStyle.h"
#include "GameLogic/GameLogic.h" // SUPERWEAPON_RESTRICT_COUNT
#include "GameLogic/AI.h" // AIPersonality, for the personality column
#include "GameNetwork/GameInfo.h"
#include "Common/Player.h"
#include "Common/PlayerTemplate.h"
#include "GameClient/MessageBox.h"
#include "GameNetwork/LANAPICallbacks.h" // for acceptTrueColor, etc
#include "GameClient/ChallengeGenerals.h"
#include "GameClient/CampaignManager.h"
#include "GameClient/ModMissions.h"
#include "GameClient/DirectStrikeLayout.h"
#include "GameNetwork/LANGameInfo.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameClient/DirectStrikeTheme.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/MapPicker.h"
#include "Common/GlobalData.h"
#include "Lib/WideCharFns.h"
#include "Lib/Clock.h"
#include "Common/RandomMapGenerator.h"
#include "Common/RandomMapTemplate.h"
#include "Common/UserPreferences.h"
#include "GameClient/GadgetRadioButton.h"
#include "GameLogic/ApocalypseDirector.h"	// the Apocalypse room's nights and roster, read only
#include "GameLogic/AodDirector.h"	// the Art of Defense room's difficulty ladder
#include "GameLogic/KothDirector.h"	// the King of the Hill room's two rules
#include "GameLogic/DeathmatchDirector.h"	// and the Deathmatch room's, in the same rows
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameNetwork/GameSpy/LobbyUtils.h"	// LobbySlotPlatform
#include <algorithm>
#include <map>

// -----------------------------------------------------------------------------

// the lens argument is the room's or a picker's: every one of them lies on the same board
IRegion2D LobbyLensRect(Int, Int left, Int top, Int right, Int bottom)
{
	return UIStyle::boardRect(left, top, right, bottom);
}

IRegion2D LobbyRoomRect(Int left, Int top, Int right, Int bottom)
{
	return LobbyLensRect(LOBBY_LENS_ROOM, left, top, right, bottom);
}

void LobbyLensUnmap(Int, Int screenX, Int screenY, Int *x, Int *y)
{
	const UIStyle::BoardFit fit = UIStyle::boardFit(TheDisplay->getWidth(), TheDisplay->getHeight());
	const Real scale = fit.scale > 0.0f ? fit.scale : 1.0f;
	*x = REAL_TO_INT((screenX - fit.x) / scale + 0.5f);
	*y = REAL_TO_INT((screenY - fit.y) / scale + 0.5f);
}

Int LobbyRoomPx(Real at1080)
{
	return UIStyle::pxOn(at1080, TheDisplay->getWidth(), TheDisplay->getHeight());
}

/// a screen row back to the seat column's board y, for the seat track's drag
static Int roomBoardYOfScreen(Int screenY)
{
	const UIStyle::BoardFit fit = UIStyle::boardFit(TheDisplay->getWidth(), TheDisplay->getHeight());
	return fit.scale > 0.0f ? REAL_TO_INT((screenY - fit.y) / fit.scale) : screenY;
}

GameFont *LobbyMenuFont(Int px1080, Bool bold)
{
	return UIStyle::menuFont(px1080, bold);
}

void LobbyMenuHeader(DisplayString *title, DisplayString *subtitle, Int)
{
	UIStyle::menuHeader(title, subtitle);
}

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif

// -----------------------------------------------------------------------------

static Bool winInitialized = FALSE;

void EnableSlotListUpdates( Bool val )
{
	winInitialized = val;
}

Bool AreSlotListUpdatesEnabled( void )
{
	return winInitialized;
}

// -----------------------------------------------------------------------------

void EnableAcceptControls(Bool Enabled, GameInfo *myGame, GameWindow *comboPlayer[],
										GameWindow *comboColor[], GameWindow *comboPlayerTemplate[],
										GameWindow *comboTeam[], GameWindow *buttonAccept[], GameWindow *buttonStart,
										GameWindow *buttonMapStartPosition[], Int slotNum)
{
	if(slotNum == -1 || slotNum >= MAX_SLOTS )
		slotNum = myGame->getLocalSlotNum();

	Bool isObserver = myGame->getConstSlot(slotNum)->getPlayerTemplate() == PLAYERTEMPLATE_OBSERVER;

	if( !myGame->amIHost() && (buttonStart != NULL) )
		buttonStart->winEnable(Enabled);
	if(comboColor[slotNum])
	{
		if (isObserver)
		{
			GadgetComboBoxHideList(comboColor[slotNum]);
		}
		comboColor[slotNum]->winEnable(Enabled && !isObserver);
	}
	if(comboPlayerTemplate[slotNum])
		comboPlayerTemplate[slotNum]->winEnable(Enabled);
	if(comboTeam[slotNum])
	{
		if (isObserver)
		{
			GadgetComboBoxHideList(comboTeam[slotNum]);
		}
		comboTeam[slotNum]->winEnable(Enabled && !isObserver);
	}

	Bool canChooseStartSpot = FALSE;
	if (!isObserver)
		canChooseStartSpot = TRUE;
	for (Int i=0; i<MAX_SLOTS && !canChooseStartSpot && myGame->amIHost(); ++i)
	{
		if (myGame->getConstSlot(i) && myGame->getConstSlot(i)->isAI())
			canChooseStartSpot = TRUE;
	}

	if (slotNum == myGame->getLocalSlotNum())
	{
		if (myGame->getConstSlot(myGame->getLocalSlotNum())->hasMap())
		{
			for (Int i=0; i<MAX_SLOTS; ++i)
			{
				if (buttonMapStartPosition[i])
				{
					buttonMapStartPosition[i]->winEnable(Enabled && canChooseStartSpot);
				}
			}
		}
		else
		{
			for (Int i=0; i<MAX_SLOTS; ++i)
			{
				if (buttonMapStartPosition[i])
					buttonMapStartPosition[i]->winEnable(FALSE);
			}
		}
	}
}

// -----------------------------------------------------------------------------

// What the hiding took down, so showing brings back exactly that: a seat's personality box, ready
// mark or ping that was already hidden for its own reason stays hidden.  Kept by name, since the
// windows can be destroyed while the list waits.
static std::vector<NameKeyType> theUnderlyingHidden;
// a map picker lies over the seat column: the room look draws no seats under it
static Bool theSeatsUnderPicker = FALSE;

static void hideUnderlying( GameWindow *parent, NameKeyType id )
{
	GameWindow *win = TheWindowManager->winGetWindowFromId( parent, id );
	if (win == NULL || win->winIsHidden())
		return;
	win->winHide( TRUE );
	theUnderlyingHidden.push_back( id );
}

void ShowUnderlyingGUIElements( Bool show, const char *layoutFilename, const char *parentName,
															 const char **gadgetsToHide, const char **perPlayerGadgetsToHide )
{
	theSeatsUnderPicker = !show;
	AsciiString parentNameStr;
	parentNameStr.format("%s:%s", layoutFilename, parentName);
	NameKeyType parentID = NAMEKEY(parentNameStr);
	GameWindow *parent = TheWindowManager->winGetWindowFromId( NULL, parentID );
	if (!parent)
	{
		DEBUG_CRASH(("Window %s not found\n", parentNameStr.str()));
		return;
	}

	if (show)
	{
		for (size_t i = 0; i < theUnderlyingHidden.size(); ++i)
		{
			GameWindow *win = TheWindowManager->winGetWindowFromId( parent, theUnderlyingHidden[i] );
			if (win)
				win->winHide( FALSE );
		}
		theUnderlyingHidden.clear();
		return;
	}

	// hide some GUI elements of the screen underneath; a window the layout does not have is skipped
	for (const char **text = gadgetsToHide; *text; ++text)
	{
		AsciiString gadgetName;
		gadgetName.format("%s:%s", layoutFilename, *text);
		hideUnderlying( parent, NAMEKEY(gadgetName) );
	}

	for (const char **text = perPlayerGadgetsToHide; *text; ++text)
	{
		for (Int player = 0; player < MAX_SLOTS; ++player)
		{
			AsciiString gadgetName;
			gadgetName.format("%s:%s%d", layoutFilename, *text, player);
			hideUnderlying( parent, NAMEKEY(gadgetName) );
		}
	}
}

// -----------------------------------------------------------------------------

/** Fill a lobby's player slot combo box with every seat it can offer.
	*
	* All three lobbies used to keep their own list.  The LAN and online ones held five entries in
	* SlotState order and read the choice back as SlotState(position), so a seat appended to the enum
	* - the takeover seat - could not be offered there at all.  Every entry now carries the state it
	* stands for and the position it sits at means nothing. */
void PopulatePlayerSlotComboBox(GameWindow *comboBox, Int color, Bool allowTakeover, Bool allowComputers)
{
	if (!comboBox)
		return;

	// the order the ladder climbs in, the levels above Hard last (SlotPickOf); what each one is called
	// is SlotStateName's business
	static const Int seats[] =
	{
		SLOT_OPEN,
		SLOT_CLOSED,
		SLOT_TAKEOVER,
		SLOT_EASY_AI,
		SLOT_MED_AI,
		SLOT_BRUTAL_AI,
		AILevelAboveHardRating[0],
		AILevelAboveHardRating[1],
		AILevelAboveHardRating[2],
		AILevelAboveHardRating[3],
	};

	// The combo box only grows its listbox when an add crosses the current length, and both
	// GadgetListBoxSetItemData and the add itself silently do nothing past it - so make room for
	// the whole list first, and tell the box how many rows to drop down before the first add.
	// Open and Closed come first, the takeover seat next, the ladder after it
	const Int firstComputer = 3;
	const Int ladder = (Int)(sizeof(seats)/sizeof(seats[0])) - firstComputer;
	Int numSeats = (Int)(sizeof(seats)/sizeof(seats[0]));
	if (!allowTakeover)
		--numSeats;
	if (!allowComputers)
		numSeats -= ladder;
	GameWindow *listBox = GadgetComboBoxGetListBox(comboBox);
	if (listBox)
	{
		ListboxData *listData = (ListboxData *)listBox->winGetUserData();
		if (listData && listData->listLength < numSeats)
			GadgetListBoxSetListLength(listBox, numSeats);
	}
	GadgetComboBoxSetMaxDisplay(comboBox, numSeats);

	Int shown = 0;
	for (Int i = 0; i < (Int)(sizeof(seats)/sizeof(seats[0])); ++i)
	{
		if (seats[i] == SLOT_TAKEOVER && !allowTakeover)
			continue;
		if (i >= firstComputer && !allowComputers)
			continue;
		const UnicodeString name = seats[i] > SLOT_TAKEOVER ? SlotStateName(SLOT_BRUTAL_AI, seats[i]) : SlotStateName((SlotState)seats[i]);
		GadgetComboBoxAddEntry(comboBox, name, color);
		GadgetComboBoxSetItemData(comboBox, shown, (void *)(intptr_t)seats[i]);
		++shown;
	}
	GadgetComboBoxSetSelectedPos(comboBox, 0);
}

void PopulateColorComboBox(Int comboBox, GameWindow *comboArray[], GameInfo *myGame, Bool isObserver)
{
	Int numColors = TheMultiplayerSettings->getNumColors();
	UnicodeString colorName;
	std::vector<bool> availableColors;

	// i is used after the loop; VC6 for-scope let it escape.
	Int i;
	for (i = 0; i < numColors; i++)
		availableColors.push_back(true);

	for (i = 0; i < MAX_SLOTS; i++)
	{
		GameSlot *slot = myGame->getSlot(i);	
		if( slot && (i != comboBox) && (slot->getColor() >= 0 )&& (slot->getColor() < numColors))
		{
			DEBUG_ASSERTCRASH(slot->getColor() >= 0,("We've tried to access array %d and that ain't good",slot->getColor()));
			availableColors[slot->getColor()] = false;
		}
	}

	Bool wasObserver = (GadgetComboBoxGetLength(comboArray[comboBox]) == 1);
	GadgetComboBoxReset(comboArray[comboBox]);

	MultiplayerColorDefinition *def = TheMultiplayerSettings->getColor(PLAYERTEMPLATE_RANDOM);
	Int newIndex = GadgetComboBoxAddEntry(comboArray[comboBox],
		(isObserver)?TheGameText->fetch("GUI:None"):TheGameText->fetch("GUI:???"), def->getColor());
	GadgetComboBoxSetItemData(comboArray[comboBox], newIndex, (void *)-1);

	if (isObserver)
	{
		GadgetComboBoxSetSelectedPos(comboArray[comboBox], 0);
		return;
	}

	for (Int c=0; c<numColors; ++c)
	{
		def = TheMultiplayerSettings->getColor(c);
		if (!def || availableColors[c] == false)
			continue;

		colorName = TheGameText->fetch(def->getTooltipName().str());
		// a colour's name is words in that colour; the swatch beside it keeps the colour itself
		newIndex = GadgetComboBoxAddEntry(comboArray[comboBox], colorName, UIStyle::readable(def->getColor()));
		GadgetComboBoxSetItemData(comboArray[comboBox], newIndex, (void *)(intptr_t)c);
	}
	if (wasObserver)
		GadgetComboBoxSetSelectedPos(comboArray[comboBox], 0);
}

// -----------------------------------------------------------------------------

std::vector<Int> RoomArmies(const GameInfo *game)
{
	const Int numPlayerTemplates = ThePlayerTemplateStore->getPlayerTemplateCount();
	std::vector<Int> armies;
	std::set<AsciiString> seenSides;

	// retail's armies, then each mod's own block; the fork's own factions load after the mods' and still
	// belong with retail's
	std::vector<Int> order(numPlayerTemplates);
	for (Int c=0; c<numPlayerTemplates; ++c)
		order[c] = c;
	std::stable_sort(order.begin(), order.end(), [](Int a, Int b) {
		return ThePlayerTemplateStore->getNthPlayerTemplate(a)->getModIndex() < ThePlayerTemplateStore->getNthPlayerTemplate(b)->getModIndex();
	});

	for (Int n=0; n<numPlayerTemplates; ++n)
	{
		const Int c = order[n];
		const PlayerTemplate *fac = ThePlayerTemplateStore->getNthPlayerTemplate(c);
		if (!fac)
			continue;

		if (fac->getStartingBuilding().isEmpty())
			continue;

		if ( game->oldFactionsOnly() && !fac->isOldFaction() )
		  continue;

		if (IsLockedArmy( fac, game == TheSkirmishGameInfo ))
			continue;


		AsciiString side;
		side.format("SIDE:%s", fac->getSide().str());
		// each mod's America is a side of its own, "<mod name> - USA"
		AsciiString seenKey;
		seenKey.format("%d:%s", fac->getModIndex(), side.str());
		if (seenSides.find(seenKey) != seenSides.end())
			continue;

		seenSides.insert(seenKey);
		armies.push_back(c);
	}
	return armies;
}

std::vector<RoomModArmies> RoomArmiesByMod(const GameInfo *game)
{
	std::vector<RoomModArmies> mods;
	for (const Int army : RoomArmies(game))
	{
		const Int mod = ThePlayerTemplateStore->getNthPlayerTemplate(army)->getModIndex();
		if (mods.empty() || mods.back().mod != mod)
		{
			const RoomModArmies started = { mod };
			mods.push_back(started);
		}
		mods.back().armies.push_back(army);
	}
	return mods;
}

UnicodeString RoomModName(Int mod)
{
	if (mod < 0)
		return UnicodeString(u"Zero Hour");
	WideChar name[128];
	WideCharFromUtf8(TheGlobalData->m_modNames[mod].str(), name, ARRAY_SIZE(name));
	return UnicodeString(name);
}

UnicodeString RoomArmyOwnName(Int playerTemplate)
{
	const PlayerTemplate *fac = ThePlayerTemplateStore->getNthPlayerTemplate(playerTemplate);
	AsciiString side;
	side.format("SIDE:%s", fac->getSide().str());
	if (fac->getModIndex() < 0)
		return TheGameText->fetch(side);
	// the mod's own name for the faction: The End of Days' Russia sits on our China Nuke General's side
	static const WideChar MissingLabel[] = u"MISSING";
	const Int missingLength = ARRAY_SIZE(MissingLabel) - 1;
	UnicodeString sideLabel = fac->getDisplayName();
	if (sideLabel.isEmpty() || (sideLabel.getLength() >= missingLength
		&& std::char_traits<WideChar>::compare(sideLabel.str(), MissingLabel, missingLength) == 0))
	{
		AsciiString modSide;
		modSide.format("M%d~%s", fac->getModIndex() + 1, side.str());
		sideLabel = TheGameText->fetch(modSide);
	}
	return sideLabel;
}

UnicodeString RoomArmyName(Int playerTemplate)
{
	const Int mod = ThePlayerTemplateStore->getNthPlayerTemplate(playerTemplate)->getModIndex();
	if (mod < 0)
		return RoomArmyOwnName(playerTemplate);
	UnicodeString label = RoomModName(mod);
	label.concat(UnicodeString(u" - "));
	label.concat(RoomArmyOwnName(playerTemplate));
	return label;
}

void PopulatePlayerTemplateComboBox(Int comboBox, GameWindow *comboArray[], GameInfo *myGame, Bool allowObservers)
{
	GadgetComboBoxReset(comboArray[comboBox]);

	MultiplayerColorDefinition *def = TheMultiplayerSettings->getColor(PLAYERTEMPLATE_RANDOM);
	Int newIndex = GadgetComboBoxAddEntry(comboArray[comboBox], TheGameText->fetch("GUI:Random"), def->getColor());
	GadgetComboBoxSetItemData(comboArray[comboBox], newIndex, (void *)PLAYERTEMPLATE_RANDOM);

	const std::vector<Int> armies = RoomArmies(myGame);
	for (size_t i = 0; i < armies.size(); ++i)
	{
		newIndex = GadgetComboBoxAddEntry(comboArray[comboBox], RoomArmyName(armies[i]), def->getColor());
		GadgetComboBoxSetItemData(comboArray[comboBox], newIndex, (void *)(intptr_t)armies[i]);
	}

	// disabling observers for Multiplayer test
	if (allowObservers)
	{
		def = TheMultiplayerSettings->getColor(PLAYERTEMPLATE_OBSERVER);
		newIndex = GadgetComboBoxAddEntry(comboArray[comboBox], TheGameText->fetch("GUI:Observer"), def->getColor());
		GadgetComboBoxSetItemData(comboArray[comboBox], newIndex, (void *)PLAYERTEMPLATE_OBSERVER);
	}
	GadgetComboBoxSetSelectedPos(comboArray[comboBox], 0);

}

// -----------------------------------------------------------------------------

void PopulateTeamComboBox(Int comboBox, GameWindow *comboArray[], GameInfo *myGame, Bool isObserver)
{
	UnicodeString teamName;

	GadgetComboBoxReset(comboArray[comboBox]);

	MultiplayerColorDefinition *def = TheMultiplayerSettings->getColor(PLAYERTEMPLATE_RANDOM);
	Int newIndex = GadgetComboBoxAddEntry(comboArray[comboBox], TheGameText->fetch("Team:0"), def->getColor());
	GadgetComboBoxSetItemData(comboArray[comboBox], newIndex, (void *)-1);

	if (isObserver)
	{
		GadgetComboBoxSetSelectedPos(comboArray[comboBox], 0);
		return;
	}

	for (Int c=0; c<MAX_SLOTS/2; ++c)
	{
		AsciiString teamStr;
		teamStr.format("Team:%d", c + 1);
		teamName = TheGameText->fetch(teamStr.str());
		newIndex = GadgetComboBoxAddEntry(comboArray[comboBox], teamName, def->getColor());
		GadgetComboBoxSetItemData(comboArray[comboBox], newIndex, (void *)(intptr_t)c);
	}
	GadgetComboBoxSetSelectedPos(comboArray[comboBox], 0);
}

// -----------------------------------------------------------------------------
static UnicodeString formatMoneyForStartingCashComboBox( const Money & moneyAmount )
{
  if ( moneyAmount.countMoney() == Money::UNLIMITED )
    return TheGameText->fetch( "GUI:StartingMoneyUnlimited" );
  UnicodeString rtn;
  rtn.format( TheGameText->fetch( "GUI:StartingMoneyFormat" ), moneyAmount.countMoney() );
  return rtn;
}

void PopulateStartingCashComboBox(GameWindow *comboBox, GameInfo *myGame)
{
  GadgetComboBoxReset(comboBox);

  const MultiplayerStartingMoneyList & startingCashMap = TheMultiplayerSettings->getStartingMoneyList(); 
  Int currentSelectionIndex = -1;
  
  // it is used after the loop; VC6 for-scope let it escape.
  MultiplayerStartingMoneyList::const_iterator it;
  for ( it = startingCashMap.begin(); it != startingCashMap.end(); it++ )
  {
    Int newIndex = GadgetComboBoxAddEntry(comboBox, formatMoneyForStartingCashComboBox( *it ), 
                                          comboBox->winGetEnabled() ? comboBox->winGetEnabledTextColor() : comboBox->winGetDisabledTextColor());
    GadgetComboBoxSetItemData(comboBox, newIndex, (void *)(uintptr_t)it->countMoney());

    if ( myGame->getStartingCash().amountEqual( *it ) )
    {
      currentSelectionIndex = newIndex;
    }
  }

  if ( currentSelectionIndex == -1 )
  {
    // a StartingCash from the player's own INI that Multiplayer.ini does not list: show it as an
    // entry of its own. The item data read the loop's end iterator here.
    currentSelectionIndex = GadgetComboBoxAddEntry(comboBox, formatMoneyForStartingCashComboBox( myGame->getStartingCash() ),
                                          comboBox->winGetEnabled() ? comboBox->winGetEnabledTextColor() : comboBox->winGetDisabledTextColor());
    GadgetComboBoxSetItemData(comboBox, currentSelectionIndex, (void *)(uintptr_t)myGame->getStartingCash().countMoney() );
  }

  GadgetComboBoxSetSelectedPos(comboBox, currentSelectionIndex);
}

// -----------------------------------------------------------------------------
// Peace time: minutes at the head of the match during which nobody can shoot anybody and a
// command center's yard burns.  One list for both network lobbies; the skirmish lobby has no such
// control, because a skirmish is played against computer players and those have no peace time.
static const Int thePeaceTimeChoices[] = { 0, 3, 5, 10, 15 };

void PopulatePeaceTimeComboBox(GameWindow *comboBox, GameInfo *myGame, Bool hostMayEdit)
{
  GadgetComboBoxReset(comboBox);

  Color color = comboBox->winGetEnabled() ? comboBox->winGetEnabledTextColor() : comboBox->winGetDisabledTextColor();
  for ( Int i = 0; i < (Int)(sizeof(thePeaceTimeChoices)/sizeof(thePeaceTimeChoices[0])); i++ )
  {
    UnicodeString text;
    if ( thePeaceTimeChoices[i] == 0 )
      text = TheGameText->fetch( "GUI:PeaceTimeOff" );
    else
      text.format( TheGameText->fetch( "GUI:PeaceTimeFormat" ), thePeaceTimeChoices[i] );

    Int newIndex = GadgetComboBoxAddEntry(comboBox, text, color);
    GadgetComboBoxSetItemData(comboBox, newIndex, (void *)(intptr_t)thePeaceTimeChoices[i]);
  }

  UpdatePeaceTimeComboBox(comboBox, myGame, hostMayEdit);
}

void UpdatePeaceTimeComboBox(GameWindow *comboBox, GameInfo *myGame, Bool hostMayEdit)
{
  // getPeaceTime() already answers 0 for a lobby with a computer player in it, so the box shows
  // "No Peace Time" on its own; this is what tells the host why the box has stopped responding
  comboBox->winEnable( hostMayEdit && !myGame->hasAIPlayers() );

  Int itemCount = GadgetComboBoxGetLength(comboBox);
  for ( Int index = 0; index < itemCount; index++ )
  {
    if ( (Int)(intptr_t)GadgetComboBoxGetItemData(comboBox, index) == myGame->getPeaceTime() )
    {
      Int selected = -1;
      GadgetComboBoxGetSelectedPos( comboBox, &selected );
      if ( selected != index )
        GadgetComboBoxSetSelectedPos(comboBox, index, TRUE);
      return;
    }
  }

  // a host on a build with a longer list than ours: show the nearest thing we have rather than
  // leaving the box blank
  GadgetComboBoxSetSelectedPos(comboBox, 0, TRUE);
}

Int PeaceTimeFromComboBox(GameWindow *comboBox)
{
  Int selIndex = -1;
  GadgetComboBoxGetSelectedPos(comboBox, &selIndex);
  if ( selIndex < 0 )
    return 0;
  return (Int)(intptr_t)GadgetComboBoxGetItemData(comboBox, selIndex);
}

// -----------------------------------------------------------------------------
// The superweapon rule.  EA shipped a checkbox, which can say two things about a rule that has
// three, and the number behind it was a cap for everybody alike.  The three entries here are modes;
// what each one leaves a given player is SuperweaponBuildCap's business.
static const Int theSuperweaponChoices[] =
{
  SUPERWEAPONS_ALLOW, SUPERWEAPONS_LIMIT, SUPERWEAPONS_NONE
};

static const char * theSuperweaponCaptions[] =
{
  "GUI:SuperweaponsAllow", "GUI:SuperweaponsLimit", "GUI:SuperweaponsNone"
};

void PopulateSuperweaponComboBox(GameWindow *comboBox, GameInfo *myGame, Bool hostMayEdit)
{
  GadgetComboBoxReset(comboBox);

  Color color = comboBox->winGetEnabled() ? comboBox->winGetEnabledTextColor() : comboBox->winGetDisabledTextColor();
  for ( Int i = 0; i < (Int)(sizeof(theSuperweaponChoices)/sizeof(theSuperweaponChoices[0])); i++ )
  {
    Int newIndex = GadgetComboBoxAddEntry(comboBox, TheGameText->fetch( theSuperweaponCaptions[i] ), color);
    GadgetComboBoxSetItemData(comboBox, newIndex, (void *)(intptr_t)theSuperweaponChoices[i]);
  }

  UpdateSuperweaponComboBox(comboBox, myGame, hostMayEdit);
}

void UpdateSuperweaponComboBox(GameWindow *comboBox, GameInfo *myGame, Bool hostMayEdit)
{
  comboBox->winEnable( hostMayEdit );

  Int restriction = myGame->getSuperweaponRestriction();
  Int itemCount = GadgetComboBoxGetLength(comboBox);
  for ( Int index = 0; index < itemCount; index++ )
  {
    if ( (Int)(intptr_t)GadgetComboBoxGetItemData(comboBox, index) == restriction )
    {
      Int selected = -1;
      GadgetComboBoxGetSelectedPos( comboBox, &selected );
      if ( selected != index )
        GadgetComboBoxSetSelectedPos(comboBox, index, TRUE);
      return;
    }
  }

  // a mode this build does not have an entry for, which is what a preferences file or a host from
  // another build can hand us: the game plays unrestricted then, so the box says so
  GadgetComboBoxSetSelectedPos(comboBox, 0, TRUE);
}

Int SuperweaponRestrictionFromComboBox(GameWindow *comboBox)
{
  Int selIndex = -1;
  GadgetComboBoxGetSelectedPos(comboBox, &selIndex);
  if ( selIndex < 0 )
    return SUPERWEAPONS_ALLOW;
  return (Int)(intptr_t)GadgetComboBoxGetItemData(comboBox, selIndex);
}

const char *SuperweaponCaption(Int restriction)
{
  for ( Int i = 0; i < (Int)(sizeof(theSuperweaponChoices)/sizeof(theSuperweaponChoices[0])); i++ )
  {
    if ( theSuperweaponChoices[i] == restriction )
      return theSuperweaponCaptions[i];
  }
  // as the dropdown shows a mode it has no entry for
  return theSuperweaponCaptions[0];
}

static const Int theUnitLimitChoices[] = { UNIT_LIMIT_OFF, 25, 50, 75, 100, 125, 150, 200, 300, UNIT_LIMIT_AUTO };

void PopulateUnitLimitComboBox(GameWindow *comboBox, GameInfo *myGame, Bool hostMayEdit)
{
  GadgetComboBoxReset(comboBox);

  Color color = comboBox->winGetEnabled() ? comboBox->winGetEnabledTextColor() : comboBox->winGetDisabledTextColor();
  for ( Int i = 0; i < (Int)(sizeof(theUnitLimitChoices)/sizeof(theUnitLimitChoices[0])); i++ )
  {
    UnicodeString text;
    if ( theUnitLimitChoices[i] == UNIT_LIMIT_OFF )
      text = TheGameText->fetch( "GUI:UnitLimitOff" );
    else if ( theUnitLimitChoices[i] == UNIT_LIMIT_AUTO )
      text = TheGameText->fetch( "GUI:UnitLimitAuto" );
    else
      text.format( TheGameText->fetch( "GUI:UnitLimitFormat" ), theUnitLimitChoices[i] );

    Int newIndex = GadgetComboBoxAddEntry(comboBox, text, color);
    GadgetComboBoxSetItemData(comboBox, newIndex, (void *)(intptr_t)theUnitLimitChoices[i]);
  }

  UpdateUnitLimitComboBox(comboBox, myGame, hostMayEdit);
}

void UpdateUnitLimitComboBox(GameWindow *comboBox, GameInfo *myGame, Bool hostMayEdit)
{
  comboBox->winEnable( hostMayEdit );

  const Int unitLimit = myGame->getUnitLimit();
  Int itemCount = GadgetComboBoxGetLength(comboBox);
  for ( Int index = 0; index < itemCount; index++ )
  {
    if ( (Int)(intptr_t)GadgetComboBoxGetItemData(comboBox, index) == unitLimit )
    {
      Int selected = -1;
      GadgetComboBoxGetSelectedPos( comboBox, &selected );
      if ( selected != index )
        GadgetComboBoxSetSelectedPos(comboBox, index, TRUE);
      return;
    }
  }

  GadgetComboBoxSetSelectedPos(comboBox, 0, TRUE);
}

Int UnitLimitFromComboBox(GameWindow *comboBox)
{
  Int selIndex = -1;
  GadgetComboBoxGetSelectedPos(comboBox, &selIndex);
  if ( selIndex < 0 )
    return UNIT_LIMIT_OFF;
  return (Int)(intptr_t)GadgetComboBoxGetItemData(comboBox, selIndex);
}

void UpdateProRulesCheckBox(GameWindow *checkBox, GameInfo *myGame, Bool hostMayEdit)
{
  checkBox->winEnable( hostMayEdit );

  const Bool proRules = myGame->getProRules();
  if ( GadgetCheckBoxIsChecked( checkBox ) != proRules )
    GadgetCheckBoxSetChecked( checkBox, proRules );
}

void UpdateDayNightCheckBox(GameWindow *checkBox, GameInfo *myGame, Bool hostMayEdit)
{
  checkBox->winEnable( hostMayEdit );

  const Bool dayNight = myGame->getDayNight();
  if ( GadgetCheckBoxIsChecked( checkBox ) != dayNight )
    GadgetCheckBoxSetChecked( checkBox, dayNight );
}

void UpdateSupplyRegrowCheckBox(GameWindow *checkBox, GameInfo *myGame, Bool hostMayEdit)
{
  checkBox->winEnable( hostMayEdit );

  const Bool regrow = myGame->getSupplyRegrow();
  if ( GadgetCheckBoxIsChecked( checkBox ) != regrow )
    GadgetCheckBoxSetChecked( checkBox, regrow );
}

void UpdateExtremeAICheckBox(GameWindow *checkBox, GameInfo *myGame, Bool hostMayEdit)
{
  checkBox->winEnable( hostMayEdit );

  const Bool extreme = myGame->getExtremeAI();
  if ( GadgetCheckBoxIsChecked( checkBox ) != extreme )
    GadgetCheckBoxSetChecked( checkBox, extreme );
}

void UpdateAISurrenderCheckBox(GameWindow *checkBox, GameInfo *myGame, Bool hostMayEdit)
{
  checkBox->winEnable( hostMayEdit );

  const Bool surrender = myGame->getAISurrender();
  if ( GadgetCheckBoxIsChecked( checkBox ) != surrender )
    GadgetCheckBoxSetChecked( checkBox, surrender );
}

void UpdateFearlessAICheckBox(GameWindow *checkBox, GameInfo *myGame, Bool hostMayEdit)
{
  checkBox->winEnable( hostMayEdit );

  const Bool fearless = myGame->getFearlessAI();
  if ( GadgetCheckBoxIsChecked( checkBox ) != fearless )
    GadgetCheckBoxSetChecked( checkBox, fearless );
}

Bool CaptainSyncTeam( GameInfo *game, Int fromSlot )
{
  /* Captain mode (CAPTAIN-MODE.md): a team is one country, so whatever its seat at fromSlot picked for
     army, colour and start goes to every playing seat of its team.  The host calls this after a seat's
     request; a seat joining a team, or the box ticked, syncs the team to its first seat instead. */
  if ( game == NULL || !game->getCaptain() )
    return FALSE;
  const GameSlot *from = game->getConstSlot( fromSlot );
  if ( from == NULL || !from->isHuman() || from->getTeamNumber() < 0 || from->getPlayerTemplate() == PLAYERTEMPLATE_OBSERVER )
    return FALSE;
  Bool changed = FALSE;
  for ( Int i = 0; i < MAX_SLOTS; ++i )
  {
    GameSlot *mate = game->getSlot( i );
    if ( i == fromSlot || mate == NULL || !mate->isHuman() || mate->getTeamNumber() != from->getTeamNumber()
        || mate->getPlayerTemplate() == PLAYERTEMPLATE_OBSERVER )
      continue;
    if ( mate->getPlayerTemplate() != from->getPlayerTemplate() ) { mate->setPlayerTemplate( from->getPlayerTemplate() ); changed = TRUE; }
    if ( mate->getColor() != from->getColor() ) { mate->setColor( from->getColor() ); changed = TRUE; }
    if ( mate->getStartPos() != from->getStartPos() ) { mate->setStartPos( from->getStartPos() ); changed = TRUE; }
    if ( mate->getHandicap() != from->getHandicap() ) { mate->setHandicap( from->getHandicap() ); changed = TRUE; }
  }
  return changed;
}

Bool CaptainSyncAllTeams( GameInfo *game )
{
  Bool changed = FALSE;
  for ( Int slot = 0; game != NULL && slot < MAX_SLOTS; ++slot )
  {
    if ( game->getCaptain() && game->captainOwnerSlot( slot ) == slot )
      changed = CaptainSyncTeam( game, slot ) || changed;
  }
  return changed;
}

// -----------------------------------------------------------------------------
// Income sharing.  The entries are the IncomeSharing values in order, so an entry's position is
// its value.
static const char * theIncomeSharingCaptions[ INCOME_SHARING_COUNT ] =
{
  "GUI:IncomeSharingOff", "GUI:IncomeSharingTech", "GUI:IncomeSharingAll"
};

const char *IncomeSharingCaption(Int incomeSharing)
{
  if ( incomeSharing < 0 || incomeSharing >= INCOME_SHARING_COUNT )
    return theIncomeSharingCaptions[ INCOME_SHARING_OFF ];
  return theIncomeSharingCaptions[ incomeSharing ];
}

void PopulateIncomeSharingComboBox(GameWindow *comboBox, GameInfo *myGame, Bool hostMayEdit)
{
  GadgetComboBoxReset(comboBox);

  Color color = comboBox->winGetEnabled() ? comboBox->winGetEnabledTextColor() : comboBox->winGetDisabledTextColor();
  for ( Int i = 0; i < INCOME_SHARING_COUNT; i++ )
    GadgetComboBoxAddEntry(comboBox, TheGameText->fetch( theIncomeSharingCaptions[i] ), color);

  UpdateIncomeSharingComboBox(comboBox, myGame, hostMayEdit);
}

void UpdateIncomeSharingComboBox(GameWindow *comboBox, GameInfo *myGame, Bool hostMayEdit)
{
  comboBox->winEnable( hostMayEdit );

  Int selected = -1;
  GadgetComboBoxGetSelectedPos( comboBox, &selected );
  if ( selected != myGame->getIncomeSharing() )
    GadgetComboBoxSetSelectedPos( comboBox, myGame->getIncomeSharing(), TRUE );
}

Int IncomeSharingFromComboBox(GameWindow *comboBox)
{
  Int selIndex = -1;
  GadgetComboBoxGetSelectedPos(comboBox, &selIndex);
  return selIndex < 0 ? INCOME_SHARING_OFF : selIndex;
}

// -----------------------------------------------------------------------------
// Tech building respawn: minutes a destroyed tech building lies in ruins before a neutral one
// comes back, the rungs GitHub #23 asked for.
static const Int theTechRespawnChoices[] = { 0, 3, 5, 10 };

void PopulateTechRespawnComboBox(GameWindow *comboBox, GameInfo *myGame, Bool hostMayEdit)
{
  GadgetComboBoxReset(comboBox);

  Color color = comboBox->winGetEnabled() ? comboBox->winGetEnabledTextColor() : comboBox->winGetDisabledTextColor();
  for ( Int i = 0; i < (Int)(sizeof(theTechRespawnChoices)/sizeof(theTechRespawnChoices[0])); i++ )
  {
    UnicodeString text;
    if ( theTechRespawnChoices[i] == 0 )
      text = TheGameText->fetch( "GUI:TechRespawnOff" );
    else
      text.format( TheGameText->fetch( "GUI:TechRespawnFormat" ), theTechRespawnChoices[i] );

    Int newIndex = GadgetComboBoxAddEntry(comboBox, text, color);
    GadgetComboBoxSetItemData(comboBox, newIndex, (void *)(intptr_t)theTechRespawnChoices[i]);
  }

  UpdateTechRespawnComboBox(comboBox, myGame, hostMayEdit);
}

void UpdateTechRespawnComboBox(GameWindow *comboBox, GameInfo *myGame, Bool hostMayEdit)
{
  comboBox->winEnable( hostMayEdit );

  Int itemCount = GadgetComboBoxGetLength(comboBox);
  for ( Int index = 0; index < itemCount; index++ )
  {
    if ( (Int)(intptr_t)GadgetComboBoxGetItemData(comboBox, index) == myGame->getTechRespawn() )
    {
      Int selected = -1;
      GadgetComboBoxGetSelectedPos( comboBox, &selected );
      if ( selected != index )
        GadgetComboBoxSetSelectedPos(comboBox, index, TRUE);
      return;
    }
  }

  // a host on a build with a longer list than ours
  GadgetComboBoxSetSelectedPos(comboBox, 0, TRUE);
}

Int TechRespawnFromComboBox(GameWindow *comboBox)
{
  Int selIndex = -1;
  GadgetComboBoxGetSelectedPos(comboBox, &selIndex);
  if ( selIndex < 0 )
    return 0;
  return (Int)(intptr_t)GadgetComboBoxGetItemData(comboBox, selIndex);
}

// -----------------------------------------------------------------------------
// Supply pile limit: how many players may gather from one pile at the same time, GitHub #30.
static const Int theSupplyPileLimitChoices[] = { 0, 1, 2, 3 };

void PopulateSupplyPileLimitComboBox(GameWindow *comboBox, GameInfo *myGame, Bool hostMayEdit)
{
  GadgetComboBoxReset(comboBox);

  Color color = comboBox->winGetEnabled() ? comboBox->winGetEnabledTextColor() : comboBox->winGetDisabledTextColor();
  for ( Int i = 0; i < (Int)(sizeof(theSupplyPileLimitChoices)/sizeof(theSupplyPileLimitChoices[0])); i++ )
  {
    UnicodeString text;
    if ( theSupplyPileLimitChoices[i] == 0 )
      text = TheGameText->fetch( "GUI:SupplyPileLimitOff" );
    else
      text.format( TheGameText->fetch( "GUI:SupplyPileLimitFormat" ), theSupplyPileLimitChoices[i] );

    Int newIndex = GadgetComboBoxAddEntry(comboBox, text, color);
    GadgetComboBoxSetItemData(comboBox, newIndex, (void *)(intptr_t)theSupplyPileLimitChoices[i]);
  }

  UpdateSupplyPileLimitComboBox(comboBox, myGame, hostMayEdit);
}

void UpdateSupplyPileLimitComboBox(GameWindow *comboBox, GameInfo *myGame, Bool hostMayEdit)
{
  comboBox->winEnable( hostMayEdit );

  Int itemCount = GadgetComboBoxGetLength(comboBox);
  for ( Int index = 0; index < itemCount; index++ )
  {
    if ( (Int)(intptr_t)GadgetComboBoxGetItemData(comboBox, index) == myGame->getSupplyPileLimit() )
    {
      Int selected = -1;
      GadgetComboBoxGetSelectedPos( comboBox, &selected );
      if ( selected != index )
        GadgetComboBoxSetSelectedPos(comboBox, index, TRUE);
      return;
    }
  }

  // a host on a build with a longer list than ours
  GadgetComboBoxSetSelectedPos(comboBox, 0, TRUE);
}

Int SupplyPileLimitFromComboBox(GameWindow *comboBox)
{
  return TechRespawnFromComboBox( comboBox ); // the same read: the selected entry's item data
}

// -----------------------------------------------------------------------------
// The network rooms' game speed: the slow room picks 0.5x and 0.75x (wall pacing over retail's speed,
// GameSpeed_isRoomSlow), then PLAYER_GAME_SPEED_PERCENTS as 1.0x, 1.25x, 1.5x, 2.0x of retail, the
// skirmish room's list.  The host picks from it and a joiner sees it greyed, following the host.
void PopulateGameSpeedComboBox(GameWindow *comboBox, GameInfo *myGame, Bool hostMayEdit)
{
  GadgetComboBoxReset(comboBox);

  Color color = comboBox->winGetEnabled() ? comboBox->winGetEnabledTextColor() : comboBox->winGetDisabledTextColor();
  for ( Int i = 0; i < ROOM_SLOW_GAME_SPEED_COUNT; i++ )
  {
    const Int speed = ROOM_SLOW_GAME_SPEED_PERCENTS[i];
    Int newIndex = GadgetComboBoxAddEntry(comboBox, GameSpeedText( speed ), color);
    GadgetComboBoxSetItemData(comboBox, newIndex, (void *)(intptr_t)speed);
  }
  for ( Int i = 0; i < PLAYER_GAME_SPEED_COUNT; i++ )
  {
    const Int speed = PLAYER_GAME_SPEED_PERCENTS[i];
    Int newIndex = GadgetComboBoxAddEntry(comboBox, GameSpeedText( speed ), color);
    GadgetComboBoxSetItemData(comboBox, newIndex, (void *)(intptr_t)speed);
  }

  UpdateGameSpeedComboBox(comboBox, myGame, hostMayEdit);
}

UnicodeString GameSpeedText(Int percent)
{
  UnicodeString text;
  // one decimal unless the second one counts, as the skirmish room writes them
  if ( percent % 10 == 0 )
    text.format( u"%d.%dx", percent / 100, ( percent % 100 ) / 10 );
  else
    text.format( u"%d.%02dx", percent / 100, percent % 100 );
  return text;
}

// The speed a player prefers for a match the server sets up (Quick Match, Play vs AI): the same list,
// always his to pick, percent selected without a selection message.
void PopulatePlayerGameSpeedComboBox(GameWindow *comboBox, Int percent)
{
  GadgetComboBoxReset(comboBox);
  const Color color = comboBox->winGetEnabledTextColor();
  for ( Int i = 0; i < PLAYER_GAME_SPEED_COUNT; i++ )
  {
    const Int speed = PLAYER_GAME_SPEED_PERCENTS[i];
    const Int row = GadgetComboBoxAddEntry(comboBox, GameSpeedText( speed ), color);
    GadgetComboBoxSetItemData(comboBox, row, (void *)(intptr_t)speed);
    if ( speed == percent )
      GadgetComboBoxSetSelectedPos(comboBox, row, TRUE);
  }
}

Int PlayerGameSpeedFromComboBox(GameWindow *comboBox, Int fallback)
{
  Int selIndex = -1;
  if ( comboBox )
    GadgetComboBoxGetSelectedPos(comboBox, &selIndex);
  if ( selIndex < 0 )
    return fallback;
  return ClampPlayerGameSpeedPercent( (Int)(intptr_t)GadgetComboBoxGetItemData(comboBox, selIndex) );
}

void UpdateGameSpeedComboBox(GameWindow *comboBox, GameInfo *myGame, Bool hostMayEdit)
{
  comboBox->winEnable( hostMayEdit );

  Int itemCount = GadgetComboBoxGetLength(comboBox);
  for ( Int index = 0; index < itemCount; index++ )
  {
    if ( (Int)(intptr_t)GadgetComboBoxGetItemData(comboBox, index) == myGame->getGameSpeedPercent() )
    {
      Int selected = -1;
      GadgetComboBoxGetSelectedPos( comboBox, &selected );
      if ( selected != index )
        GadgetComboBoxSetSelectedPos(comboBox, index, TRUE);
      return;
    }
  }
}

Int GameSpeedFromComboBox(GameWindow *comboBox, GameInfo *myGame)
{
  Int selIndex = -1;
  GadgetComboBoxGetSelectedPos(comboBox, &selIndex);
  if ( selIndex < 0 )
    return myGame->getDefaultGameSpeedPercent();
  const Int speed = (Int)(intptr_t)GadgetComboBoxGetItemData(comboBox, selIndex);
  return GameSpeed_isRoomSlow( speed ) ? speed : ClampPlayerGameSpeedPercent( speed );
}

// -----------------------------------------------------------------------------
// The rules as data (RoomRule in GUIUtil.h): the room's side bar draws its own lists and ticks, off the
// choices the boxes above are filled with.
struct RoomRuleRow
{
	const char *label;
	Bool isTick;
	Int (*get)( const GameInfo *game );
	void (*set)( GameInfo *game, Int value );
};

/// a Direct Strike team's seats that are not closed
static Int directStrikeTeamSize( const GameInfo *game, Int team )
{
	Int seatOf[ MAX_SLOTS ], slotAt[ DSLOBBY_SEATS ];
	DirectStrikeSeats( game, seatOf, slotAt );
	Int size = 0;
	for (Int row = 0; row < DSLOBBY_ROWS; ++row)
		size += game->getConstSlot( slotAt[ DirectStrikeLobby_seat( team, row ) ] )->getState() != SLOT_CLOSED ? 1 : 0;
	return size;
}

/// `size` seats a team: an empty or a computer's seat past it closes, a closed one within it opens.  A human
/// outside it stays, since closing his seat would be a kick
static void setDirectStrikeTeamSize( GameInfo *game, Int size )
{
	Int seatOf[ MAX_SLOTS ], slotAt[ DSLOBBY_SEATS ];
	DirectStrikeSeats( game, seatOf, slotAt );
	for (Int seat = 0; seat < DSLOBBY_SEATS; ++seat)
	{
		GameSlot *slot = game->getSlot( slotAt[ seat ] );
		const Bool within = DirectStrikeLobby_row( seat ) < size;
		if (!within && !slot->isHuman())
			slot->setState( SLOT_CLOSED );
		else if (within && slot->getState() == SLOT_CLOSED)
			slot->setState( SLOT_OPEN );
	}
}

static Bool isDeathmatchRoom( const GameInfo *game )
{
	return game->getDeathmatchTarget() > 0 && !IsKothMap( game->getMap() );
}

static const RoomRuleRow theRoomRules[ ROOM_RULES ] =
{
	{ "GUI:StartingMoney", FALSE, []( const GameInfo *game ) { return (Int)game->getStartingCash().countMoney(); },
		[]( GameInfo *game, Int cash ) { game->setStartingCash( Money( (UnsignedInt)cash ) ); } },
	{ "GUI:IncomeSharing", FALSE, []( const GameInfo *game ) { return game->getIncomeSharing(); },
		[]( GameInfo *game, Int sharing ) { game->setIncomeSharing( sharing ); } },
	{ "GUI:SupplyPileLimit", FALSE, []( const GameInfo *game ) { return game->getSupplyPileLimit(); },
		[]( GameInfo *game, Int players ) { game->setSupplyPileLimit( players ); } },
	{ "GUI:TechRespawn", FALSE, []( const GameInfo *game ) { return game->getTechRespawn(); },
		[]( GameInfo *game, Int minutes ) { game->setTechRespawn( minutes ); } },
	{ "GUI:SupplyRegrow", TRUE, []( const GameInfo *game ) { return (Int)game->getSupplyRegrow(); },
		[]( GameInfo *game, Int on ) { game->setSupplyRegrow( on ); } },
	{ "GUI:LateIncomeCap", TRUE, []( const GameInfo *game ) { return (Int)game->getLateIncomeCap(); },
		[]( GameInfo *game, Int on ) { game->setLateIncomeCap( on ); } },
	{ "GUI:DayNight", TRUE, []( const GameInfo *game ) { return (Int)game->getDayNight(); },
		[]( GameInfo *game, Int on ) { game->setDayNight( on ); } },
	{ "GUI:GameSpeed", FALSE, []( const GameInfo *game ) { return game->getGameSpeedPercent(); },
		[]( GameInfo *game, Int percent ) { game->setGameSpeedPercent( percent ); } },
	{ "GUI:Superweapons", FALSE, []( const GameInfo *game ) { return (Int)game->getSuperweaponRestriction(); },
		[]( GameInfo *game, Int restriction ) { game->setSuperweaponRestriction( restriction ); } },
	{ "GUI:PeaceTimeLabel", FALSE, []( const GameInfo *game ) { return game->getPeaceTime(); },
		[]( GameInfo *game, Int minutes ) { game->setPeaceTime( minutes ); } },
	{ "GUI:UnitLimit", FALSE, []( const GameInfo *game ) { return game->getUnitLimit(); },
		[]( GameInfo *game, Int limit ) { game->setUnitLimit( limit ); } },
	{ "GUI:AutoTunneling", TRUE, []( const GameInfo *game ) { return (Int)game->getAutoTunneling(); },
		[]( GameInfo *game, Int on ) { game->setAutoTunneling( on ); } },
	{ "GUI:UnitRepeat", TRUE, []( const GameInfo *game ) { return (Int)game->getUnitRepeat(); },
		[]( GameInfo *game, Int on ) { game->setUnitRepeat( on ); } },
	{ "GUI:ProRules", TRUE, []( const GameInfo *game ) { return (Int)game->getProRules(); },
		[]( GameInfo *game, Int on ) { game->setProRules( on ); } },
	{ "GUI:CheatPanelTitle", TRUE, []( const GameInfo *game ) { return (Int)game->getCheats(); },
		[]( GameInfo *game, Int on ) { game->setCheats( on ); } },
	{ "GUI:LimitArmies", TRUE, []( const GameInfo *game ) { return (Int)game->oldFactionsOnly(); }, NULL },
	{ "GUI:UseStats", TRUE, []( const GameInfo *game ) { return game->getUseStats(); }, NULL },
	{ "GUI:ExtremeAI", TRUE, []( const GameInfo *game ) { return (Int)game->getExtremeAI(); },
		[]( GameInfo *game, Int on ) { game->setExtremeAI( on ); } },
	{ "GUI:AISurrender", TRUE, []( const GameInfo *game ) { return (Int)game->getAISurrender(); },
		[]( GameInfo *game, Int on ) { game->setAISurrender( on ); } },
	{ "GUI:FearlessAI", TRUE, []( const GameInfo *game ) { return (Int)game->getFearlessAI(); },
		[]( GameInfo *game, Int on ) { game->setFearlessAI( on ); } },
	{ "GUI:PlayTeam", FALSE,
		[]( const GameInfo *game ) { return max( directStrikeTeamSize( game, 0 ), directStrikeTeamSize( game, 1 ) ); },
		setDirectStrikeTeamSize },
	{ "GUI:DirectStrikeMixed", TRUE, []( const GameInfo *game ) { return (Int)game->getDirectStrikeMixed(); },
		[]( GameInfo *game, Int on ) { game->setDirectStrikeMixed( on ); } },
	{ "GUI:AodLevelLabel", FALSE, []( const GameInfo *game ) { return Aod_clampLevel( game->getAodLevel() ); },
		[]( GameInfo *game, Int level ) { game->setAodLevel( level ); } },
	{ "GUI:KothTargetLabel", FALSE,
		[]( const GameInfo *game ) { return isDeathmatchRoom( game ) ? game->getDeathmatchTarget() : game->getKothTarget(); },
		[]( GameInfo *game, Int points )
		{
			if (isDeathmatchRoom( game ))
				game->setDeathmatchTarget( points );
			else
				game->setKothTarget( points );
		} },
	{ "GUI:KothTimeLabel", FALSE,
		[]( const GameInfo *game ) { return isDeathmatchRoom( game ) ? game->getDeathmatchMinutes() : game->getKothMinutes(); },
		[]( GameInfo *game, Int minutes )
		{
			if (isDeathmatchRoom( game ))
				game->setDeathmatchMinutes( minutes );
			else
				game->setKothMinutes( minutes );
		} },
};

const char *RoomRuleLabel( const GameInfo *game, RoomRule rule )
{
	return rule == ROOM_RULE_POINTS && isDeathmatchRoom( game ) ? "GUI:DeathmatchTargetLabel" : theRoomRules[ rule ].label;
}

UnicodeString RoomRuleHint( const GameInfo *game, RoomRule rule )
{
	AsciiString key;
	key.format( "TOOLTIP:Room%s", strchr( RoomRuleLabel( game, rule ), ':' ) + 1 );
	return TheGameText->fetch( key );
}

Bool RoomRuleIsTick( RoomRule rule )
{
	return theRoomRules[ rule ].isTick;
}

Int RoomRuleValue( const GameInfo *game, RoomRule rule )
{
	return theRoomRules[ rule ].get( game );
}

Bool RoomRuleMayChange( const GameInfo *game, RoomRule rule )
{
	return theRoomRules[ rule ].set != NULL && ( rule != ROOM_RULE_PEACE || !game->hasAIPlayers() );
}

void RoomRuleSet( GameInfo *game, RoomRule rule, Int value )
{
	theRoomRules[ rule ].set( game, value );
}

UnicodeString RoomRuleWords( RoomRule rule, Int value )
{
	UnicodeString words;
	switch (rule)
	{
		case ROOM_RULE_CASH:
		{
			// the lists' words with the thousands apart, whichever side of the figure a language's sign stands on
			std::u16string cash = formatMoneyForStartingCashComboBox( Money( (UnsignedInt)value ) ).str();
			words.format( u"%d", value );
			const size_t figure = cash.find( words.str() );
			if (figure != std::u16string::npos)
				cash.replace( figure, words.getLength(), UIStyle::grouped( value ).str() );
			return UnicodeString( cash.c_str() );
		}
		case ROOM_RULE_INCOME:
			return TheGameText->fetch( value == INCOME_SHARING_ALL ? "GUI:RoomRuleAll" : value == INCOME_SHARING_OFF ? "GUI:RoomRuleOff"
				: "GUI:RoomRuleOil" );
		case ROOM_RULE_SUPERWEAPONS:
			return TheGameText->fetch( value == SUPERWEAPONS_NONE ? "GUI:RoomRuleOff" : value == SUPERWEAPONS_LIMIT ? "GUI:RoomRuleLimit"
				: "GUI:RoomRuleAll" );
		case ROOM_RULE_SPEED:
			return GameSpeedText( value );
		case ROOM_RULE_AOD_LEVEL:
			return TheGameText->fetch( AodLevelNameKey( value ) );
		case ROOM_RULE_TEAM_SIZE:
			words.format( TheGameText->fetch( "GUI:DirectStrikeTeamSize" ).str(), value, value );
			return words;
		case ROOM_RULE_UNITS:
			if (value == UNIT_LIMIT_AUTO)
				return TheGameText->fetch( "GUI:UnitLimitAuto" );
			break;
		default:
			break;
	}
	if (value == 0)
		return TheGameText->fetch( rule == ROOM_RULE_MINUTES ? "GUI:KothUnlimited" : rule == ROOM_RULE_PILE ? "GUI:SupplyPileLimitOff"
			: rule == ROOM_RULE_TECH ? "GUI:TechRespawnOff" : rule == ROOM_RULE_UNITS ? "GUI:UnitLimitOff" : "GUI:RoomRuleOff" );
	const char *const counted = rule == ROOM_RULE_UNITS ? "GUI:UnitLimitFormat" : rule == ROOM_RULE_PILE ? "GUI:SupplyPileLimitFormat"
		: rule == ROOM_RULE_POINTS ? "GUI:KothPoints" : "GUI:RoomRuleMinutes";
	words.format( TheGameText->fetch( counted ).str(), value );
	return words;
}

static Bool isSkirmishRoom( const GameInfo *game )
{
	return game == TheSkirmishGameInfo;
}

std::vector<Int> RoomRuleChoices( const GameInfo *game, RoomRule rule )
{
	std::vector<Int> choices;
	const Bool deathmatch = isDeathmatchRoom( game );
	switch (rule)
	{
		case ROOM_RULE_CASH:
		{
			const MultiplayerStartingMoneyList &cash = TheMultiplayerSettings->getStartingMoneyList();
			for (MultiplayerStartingMoneyList::const_iterator it = cash.begin(); it != cash.end(); ++it)
				choices.push_back( (Int)it->countMoney() );
			break;
		}
		case ROOM_RULE_INCOME:
			for (Int sharing = 0; sharing < INCOME_SHARING_COUNT; ++sharing)
				choices.push_back( sharing );
			break;
		case ROOM_RULE_PILE:
			choices.assign( std::begin( theSupplyPileLimitChoices ), std::end( theSupplyPileLimitChoices ) );
			break;
		case ROOM_RULE_TECH:
			choices.assign( std::begin( theTechRespawnChoices ), std::end( theTechRespawnChoices ) );
			break;
		case ROOM_RULE_SPEED:
			if (!isSkirmishRoom( game ))		// the slow ones are a network room's
				choices.assign( std::begin( ROOM_SLOW_GAME_SPEED_PERCENTS ), std::end( ROOM_SLOW_GAME_SPEED_PERCENTS ) );
			choices.insert( choices.end(), std::begin( PLAYER_GAME_SPEED_PERCENTS ), std::end( PLAYER_GAME_SPEED_PERCENTS ) );
			break;
		case ROOM_RULE_SUPERWEAPONS:
			choices.assign( std::begin( theSuperweaponChoices ), std::end( theSuperweaponChoices ) );
			break;
		case ROOM_RULE_PEACE:
			choices.assign( std::begin( thePeaceTimeChoices ), std::end( thePeaceTimeChoices ) );
			break;
		case ROOM_RULE_UNITS:
			choices.assign( std::begin( theUnitLimitChoices ), std::end( theUnitLimitChoices ) );
			break;
		case ROOM_RULE_TEAM_SIZE:
			for (Int size = 1; size <= DSLOBBY_ROWS; ++size)
				choices.push_back( size );
			break;
		case ROOM_RULE_AOD_LEVEL:
			for (Int level = 0; level < AOD_LEVEL_COUNT; ++level)
				choices.push_back( level );
			break;
		case ROOM_RULE_POINTS:
			choices.assign( deathmatch ? Deathmatch_targets : Koth_targets, ( deathmatch ? Deathmatch_targets : Koth_targets ) + KOTH_CHOICES );
			break;
		case ROOM_RULE_MINUTES:
			choices.assign( deathmatch ? Deathmatch_minutes : Koth_minutes, ( deathmatch ? Deathmatch_minutes : Koth_minutes ) + KOTH_CHOICES );
			break;
		default:
			break;
	}
	return choices;
}

/// the cheats among them: a skirmish has the trainer without asking anybody
static Bool isRuleForPeople( RoomRule rule )
{
	return rule == ROOM_RULE_PEACE || rule == ROOM_RULE_PRO || rule == ROOM_RULE_CHEATS || rule == ROOM_RULE_ORIGINAL_ARMIES || rule == ROOM_RULE_STATS;
}

static std::vector<RoomRule> networkRulesOfMode( const GameInfo *game )
{
	if (IsDirectStrikeMap( game->getMap() ))
		return { ROOM_RULE_SPEED, ROOM_RULE_TEAM_SIZE, ROOM_RULE_MIXED, ROOM_RULE_CHEATS };
	if (IsAodMap( game->getMap() ))
		return { ROOM_RULE_SPEED, ROOM_RULE_AOD_LEVEL, ROOM_RULE_CHEATS, ROOM_RULE_STATS, ROOM_RULE_ORIGINAL_ARMIES };
	if (IsApocalypseMap( game->getMap() ))
		return { ROOM_RULE_SPEED, ROOM_RULE_CASH, ROOM_RULE_SUPERWEAPONS, ROOM_RULE_INCOME, ROOM_RULE_CHEATS, ROOM_RULE_STATS, ROOM_RULE_ORIGINAL_ARMIES };
	// a Deathmatch pins the rules the hill pins (FitDeathmatchRoom), so it shows the same ones
	if (IsKothMap( game->getMap() ) || game->getDeathmatchTarget() > 0)
		return { ROOM_RULE_SPEED, ROOM_RULE_CASH, ROOM_RULE_POINTS, ROOM_RULE_MINUTES, ROOM_RULE_SUPERWEAPONS, ROOM_RULE_INCOME,
			ROOM_RULE_UNITS, ROOM_RULE_TUNNELING, ROOM_RULE_REPEAT, ROOM_RULE_CHEATS, ROOM_RULE_EXTREME_AI };
	return { ROOM_RULE_CASH, ROOM_RULE_INCOME, ROOM_RULE_PILE, ROOM_RULE_TECH, ROOM_RULE_REGROW, ROOM_RULE_LATE_INCOME, ROOM_RULE_DAY_NIGHT, ROOM_RULE_SPEED,
		ROOM_RULE_SUPERWEAPONS, ROOM_RULE_PEACE, ROOM_RULE_UNITS, ROOM_RULE_TUNNELING, ROOM_RULE_REPEAT, ROOM_RULE_PRO,
		ROOM_RULE_CHEATS, ROOM_RULE_ORIGINAL_ARMIES, ROOM_RULE_STATS,
		ROOM_RULE_EXTREME_AI, ROOM_RULE_SURRENDER, ROOM_RULE_FEARLESS };
}

std::vector<RoomRule> RoomRulesOfMode( const GameInfo *game )
{
	std::vector<RoomRule> rules = networkRulesOfMode( game );
	if (!isSkirmishRoom( game ))
		return rules;
	rules.erase( std::remove_if( rules.begin(), rules.end(), isRuleForPeople ), rules.end() );
	if (IsApocalypseMap( game->getMap() ))		// he plays it alone: nobody shares an income
		rules.erase( std::remove( rules.begin(), rules.end(), ROOM_RULE_INCOME ), rules.end() );
	return rules;
}

/// what a preset sets apart from the plain rules every one of them shares
struct RoomPresetRow
{
	Int cash, superweapons, peace;
	Bool pro, dayNight;
};
static const RoomPresetRow theRoomPresetRows[ ROOM_PRESETS ] =
{
	{ 10000, SUPERWEAPONS_ALLOW, 0, FALSE, FALSE },
	{ 10000, SUPERWEAPONS_LIMIT, 0, TRUE, FALSE },
	{ 25000, SUPERWEAPONS_ALLOW, 10, FALSE, FALSE },
	{ 50000, SUPERWEAPONS_ALLOW, 0, FALSE, TRUE },
};

/// every rule a preset sets in that room and its value; the speed is set and never compared, as the rules box always did
static std::vector< std::pair<RoomRule, Int> > roomPresetValues( const GameInfo *game, RoomPreset preset )
{
	const RoomPresetRow &row = theRoomPresetRows[ preset ];
	std::vector< std::pair<RoomRule, Int> > values = { { ROOM_RULE_SPEED, RETAIL_GAME_SPEED_PERCENT }, { ROOM_RULE_CASH, row.cash }, { ROOM_RULE_SUPERWEAPONS, row.superweapons },
		{ ROOM_RULE_PEACE, row.peace }, { ROOM_RULE_PRO, row.pro }, { ROOM_RULE_DAY_NIGHT, row.dayNight }, { ROOM_RULE_PILE, 0 },
		{ ROOM_RULE_TECH, 0 }, { ROOM_RULE_INCOME, INCOME_SHARING_OFF }, { ROOM_RULE_UNITS, UNIT_LIMIT_OFF }, { ROOM_RULE_REGROW, TRUE },
		{ ROOM_RULE_LATE_INCOME, FALSE }, { ROOM_RULE_CHEATS, FALSE }, { ROOM_RULE_TUNNELING, TRUE }, { ROOM_RULE_REPEAT, TRUE },
		{ ROOM_RULE_EXTREME_AI, FALSE }, { ROOM_RULE_SURRENDER, TRUE }, { ROOM_RULE_FEARLESS, FALSE } };
	if (isSkirmishRoom( game ))
		values.erase( std::remove_if( values.begin(), values.end(),
			[]( const std::pair<RoomRule, Int> &value ) { return isRuleForPeople( value.first ); } ), values.end() );
	return values;
}

Bool RoomPresetIsThere( const GameInfo *game, RoomPreset preset )
{
	return game->getDeathmatchTarget() <= 0 && ( theRoomPresetRows[ preset ].peace == 0 || !isSkirmishRoom( game ) );
}

Bool RoomPresetIsOn( const GameInfo *game, RoomPreset preset )
{
	const std::vector< std::pair<RoomRule, Int> > values = roomPresetValues( game, preset );
	for (size_t i = 0; i < values.size(); ++i)
		if (values[ i ].first != ROOM_RULE_SPEED && RoomRuleValue( game, values[ i ].first ) != values[ i ].second)
			return FALSE;
	return TRUE;
}

void RoomPresetSet( GameInfo *game, RoomPreset preset )
{
	const std::vector< std::pair<RoomRule, Int> > values = roomPresetValues( game, preset );
	for (size_t i = 0; i < values.size(); ++i)
		RoomRuleSet( game, values[ i ].first, values[ i ].second );
}

// -----------------------------------------------------------------------------
// The lobby tab strip.
static GameWindow *theLobbySettingsPage = NULL;
static GameWindow *theLobbyOtherWindow = NULL;
static GameWindow *theLobbySettingsTab = NULL;
static GameWindow *theLobbyOtherTab = NULL;
static NameKeyType theLobbySettingsTabID = NAMEKEY_INVALID;
static NameKeyType theLobbyOtherTabID = NAMEKEY_INVALID;
static GameWindow *theLobbyChatEntry = NULL;
static GameWindow *theLobbyChatSend = NULL;

static void showLobbySettings( Bool settings )
{
  if ( theLobbySettingsPage == NULL )
    return;

  theLobbySettingsPage->winHide( !settings );
  theLobbyOtherWindow->winHide( settings );
  // the chat's line to write in and its SEND go with it
  if ( theLobbyChatEntry )
    theLobbyChatEntry->winHide( settings );
  if ( theLobbyChatSend )
    theLobbyChatSend->winHide( settings );
  // the tab you are on is the disabled one, which is the only tab feedback there is without
  // artwork nobody drew
  theLobbySettingsTab->winEnable( !settings );
  theLobbyOtherTab->winEnable( settings );
}

void InitLobbyTabs(GameWindow *parent, const char *layoutFilename,
                   const char *otherTabName, const char *otherWindowName)
{
  AsciiString name;

  name.format( "%s:%s", layoutFilename, "PageLobbySettings" );
  theLobbySettingsPage = TheWindowManager->winGetWindowFromId( parent, TheNameKeyGenerator->nameToKey( name ) );

  name.format( "%s:%s", layoutFilename, "TabLobbySettings" );
  theLobbySettingsTabID = TheNameKeyGenerator->nameToKey( name );
  theLobbySettingsTab = TheWindowManager->winGetWindowFromId( parent, theLobbySettingsTabID );

  name.format( "%s:%s", layoutFilename, otherTabName );
  theLobbyOtherTabID = TheNameKeyGenerator->nameToKey( name );
  theLobbyOtherTab = TheWindowManager->winGetWindowFromId( parent, theLobbyOtherTabID );

  name.format( "%s:%s", layoutFilename, otherWindowName );
  theLobbyOtherWindow = TheWindowManager->winGetWindowFromId( parent, TheNameKeyGenerator->nameToKey( name ) );
  name.format( "%s:TextEntryChat", layoutFilename );
  theLobbyChatEntry = TheWindowManager->winGetWindowFromId( parent, TheNameKeyGenerator->nameToKey( name ) );
  name.format( "%s:ButtonEmote", layoutFilename );
  theLobbyChatSend = TheWindowManager->winGetWindowFromId( parent, TheNameKeyGenerator->nameToKey( name ) );

  // With the two-layer rules layout (ButtonMoreRules present), core rules and chat
  // are both visible simultaneously in the right column — no RULES/CHAT tab swapping needed.
  name.format( "%s:ButtonMoreRules", layoutFilename );
  GameWindow *moreRules = TheWindowManager->winGetWindowFromId( parent, TheNameKeyGenerator->nameToKey( name ) );
  if ( moreRules != NULL && theLobbySettingsPage != NULL )
  {
    theLobbySettingsPage->winHide( FALSE );
    if ( theLobbyOtherWindow != NULL )
      theLobbyOtherWindow->winHide( FALSE );
    if ( theLobbyChatEntry != NULL )
      theLobbyChatEntry->winHide( FALSE );
    if ( theLobbyChatSend != NULL )
      theLobbyChatSend->winHide( FALSE );
    if ( theLobbySettingsTab != NULL )
      theLobbySettingsTab->winHide( TRUE );
    if ( theLobbyOtherTab != NULL )
      theLobbyOtherTab->winHide( TRUE );
    return;
  }

  // A player whose Window/Menus copy is older than his exe gets a lobby without the tabs rather
  // than one he cannot click; layouts are not in the multiplayer checksum, so that copy joins games.
  if ( theLobbySettingsPage == NULL || theLobbySettingsTab == NULL
       || theLobbyOtherTab == NULL || theLobbyOtherWindow == NULL )
  {
    DEBUG_LOG(("InitLobbyTabs: %s has no tab strip; the settings stay where the layout put them\n",
               layoutFilename));
    ShutdownLobbyTabs();
    return;
  }

  showLobbySettings( FALSE );
}

Bool LobbyTabClicked(NameKeyType controlID)
{
  if ( theLobbySettingsPage == NULL )
    return FALSE;

  if ( controlID == theLobbySettingsTabID )
  {
    showLobbySettings( TRUE );
    return TRUE;
  }

  if ( controlID == theLobbyOtherTabID )
  {
    showLobbySettings( FALSE );
    return TRUE;
  }

  return FALSE;
}

void ShutdownLobbyTabs(void)
{
  theLobbySettingsPage = NULL;
  theLobbyOtherWindow = NULL;
  theLobbySettingsTab = NULL;
  theLobbyOtherTab = NULL;
  theLobbySettingsTabID = NAMEKEY_INVALID;
  theLobbyOtherTabID = NAMEKEY_INVALID;
  theLobbyChatEntry = NULL;
  theLobbyChatSend = NULL;
}

// -----------------------------------------------------------------------------

// The personality box stands under a computer's level and only a computer's seat shows it (the room
// look places both); it goes with the seat's army box, which a map list over the seats hides.
// Both are kept by the layout's row, and the row is found from the personality box itself: a
// skirmish room hands its boxes over by seat, and after the room's seat visuals shut down
// theSeatRow says seat 20 is on row 20, which has no army box (report 5025).
static GameWindow *thePersonaRowBox[MAX_SLOTS];
static GameWindow *thePersonaSeatArmy[MAX_SLOTS];
// the arrays above and the seat windows below are kept by the layout's row; this says which row a
// seat is on (SetLobbySeatRows)
static Int theSeatRow[MAX_SLOTS];

static void resetSeatRows(void)
{
	for (Int i = 0; i < MAX_SLOTS; ++i)
		theSeatRow[i] = i;
}

void SetLobbySeatRows(const Int seatRow[])
{
	for (Int i = 0; i < MAX_SLOTS; ++i)
		theSeatRow[i] = seatRow[i];
}

static GameWindow *findSeatWindow(GameWindow *parent, const char *layoutFilename, const char *name, Int seat)
{
	AsciiString full;
	full.format("%s:%s%d", layoutFilename, name, seat);
	return TheWindowManager->winGetWindowFromId(parent, NAMEKEY(full));
}

static void measurePersonaSeat(GameWindow *parent, const char *layoutFilename, GameWindow *persona, Int row)
{
	thePersonaRowBox[row] = persona;
	thePersonaSeatArmy[row] = findSeatWindow(parent, layoutFilename, "ComboBoxPlayerTemplate", row);
}

/// the army box on the personality box's own row, NULL when the layout has none
static GameWindow *personaArmyBox(GameWindow *persona)
{
	for (Int row = 0; row < MAX_SLOTS; ++row)
		if (thePersonaRowBox[row] == persona)
			return thePersonaSeatArmy[row];
	return NULL;
}

static UnicodeString personaTooltip(Int persona)
{
	AsciiString label;
	label.format("GUI:AIPersonaTooltip%s", aiPersonalityName((AIPersonality)persona));
	return TheGameText->fetch(label);
}

// the box's own text, its arrow and its edit field all say what the picked personality does
static void personaComboTooltip(GameWindow *window, WinInstanceData *, UnsignedInt)
{
	GameWindow *combo = BitTest(window->winGetStyle(), GWS_COMBO_BOX) ? window : window->winGetParent();
	Int pos = 0;
	GadgetComboBoxGetSelectedPos(combo, &pos);
	TheMouse->setCursorTooltip(personaTooltip((Int)(intptr_t)GadgetComboBoxGetItemData(combo, pos)));
}

// an open list says what the line under the pointer does
static void personaListTooltip(GameWindow *listBox, WinInstanceData *, UnsignedInt mouse)
{
	Int row, col;
	GadgetListBoxGetEntryBasedOnXY(listBox, LOLONGTOSHORT(mouse), HILONGTOSHORT(mouse), row, col);
	if (row == -1 || col == -1)
		return;
	TheMouse->setCursorTooltip(personaTooltip((Int)(intptr_t)GadgetListBoxGetItemData(listBox, row, col)), 0);
}

// the line that shows a seat's personality; one the list does not offer shows as its nearest
static Int personaComboPos(GameWindow *combo, Int persona)
{
	const Int shown = aiPersonalityOffered((AIPersonality)persona);
	for (Int pos = GadgetComboBoxGetLength(combo) - 1; pos > 0; --pos)
		if ((Int)(intptr_t)GadgetComboBoxGetItemData(combo, pos) == shown)
			return pos;
	return 0;	// Normal heads the list
}

void InitAIPersonaComboBoxes(GameWindow *parent, const char *layoutFilename,
														 GameWindow *comboPersona[], NameKeyType comboPersonaID[])
{
	resetSeatRows();
	for (Int i = 0; i < MAX_SLOTS; ++i)
		thePersonaRowBox[i] = thePersonaSeatArmy[i] = NULL;	// the last screen's windows are gone
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		AsciiString name;
		name.format("%s:ComboBoxAIPersona%d", layoutFilename, i);
		comboPersonaID[i] = NAMEKEY(name);
		comboPersona[i] = TheWindowManager->winGetWindowFromId(parent, comboPersonaID[i]);
		if (!comboPersona[i])
			continue;	// a layout from before the column
		measurePersonaSeat(parent, layoutFilename, comboPersona[i], i);

		// make room for the whole list before the first add, as PopulatePlayerSlotComboBox does
		GameWindow *listBox = GadgetComboBoxGetListBox(comboPersona[i]);
		ListboxData *listData = (ListboxData *)listBox->winGetUserData();
		if (listData->listLength < AIPERSONA_COUNT)
			GadgetListBoxSetListLength(listBox, AIPERSONA_COUNT);
		// sixteen lines from a lower seat ran off the bottom of the screen; eight and a scroll bar
		GadgetComboBoxSetMaxDisplay(comboPersona[i], min((Int)AIPERSONA_COUNT, 8));
		comboPersona[i]->winSetTooltipFunc(personaComboTooltip);
		GadgetComboBoxGetEditBox(comboPersona[i])->winSetTooltipFunc(personaComboTooltip);
		GadgetComboBoxGetDropDownButton(comboPersona[i])->winSetTooltipFunc(personaComboTooltip);
		listBox->winSetTooltipFunc(personaListTooltip);

		GadgetComboBoxReset(comboPersona[i]);
		const Color color = comboPersona[i]->winGetEnabledTextColor();
		for (Int p = 0; p < AIPERSONA_COUNT; ++p)
		{
			if (aiPersonalityOffered((AIPersonality)p) != p)
				continue;
			AsciiString label;
			label.format("GUI:AIPersona%s", aiPersonalityName((AIPersonality)p));
			Int index = GadgetComboBoxAddEntry(comboPersona[i], TheGameText->fetch(label), color);
			GadgetComboBoxSetItemData(comboPersona[i], index, (void *)(intptr_t)p);
		}
		GadgetComboBoxSetSelectedPos(comboPersona[i], 0, TRUE);	// Normal
	}
}

void UpdateAIPersonaComboBoxes(GameInfo *myGame, GameWindow *comboPersona[])
{
	if (!AreSlotListUpdatesEnabled())
		return;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		if (!comboPersona[i])
			continue;
		const GameSlot *slot = myGame->getConstSlot(i);
		// a takeover seat has no AI behind it, so nothing for a personality to steer
		const Bool computer = slot->isAI() && !slot->isTakeover();
		// the personality goes with the seat's army box, which ShowUnderlyingGUIElements hides while a
		// map list lies over the seats, so a network update then cannot bring it back through the list
		GameWindow *army = personaArmyBox(comboPersona[i]);
		comboPersona[i]->winHide(!computer || (army && army->winIsHidden()));
		// the room lays the player box out over the personality itself (the room look); a Direct
		// Strike lobby lies over both
		if (!computer)
			continue;
		comboPersona[i]->winEnable(myGame->amIHost());
		Int pos = -1;
		GadgetComboBoxGetSelectedPos(comboPersona[i], &pos);
		const Int want = personaComboPos(comboPersona[i], slot->getAIPersonality());
		if (pos != want)
			GadgetComboBoxSetSelectedPos(comboPersona[i], want, TRUE);
	}
}

Bool HandleAIPersonaSelection(GameInfo *myGame, GameWindow *comboPersona[], NameKeyType comboPersonaID[],
															NameKeyType controlID)
{
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		if (!comboPersona[i] || controlID != comboPersonaID[i])
			continue;
		Int pos = -1;
		GadgetComboBoxGetSelectedPos(comboPersona[i], &pos);
		GameSlot *slot = myGame->getSlot(i);
		// Random goes into the slot as Random; the AI draws the real one from the logic stream
		const Int persona = (Int)(intptr_t)GadgetComboBoxGetItemData(comboPersona[i], pos);
		if (!myGame->amIHost() || !slot->isAI() || persona == slot->getAIPersonality())
			return FALSE;
		const Int was = slot->getAIPersonality();
		slot->setAIPersonality(persona);
		// an options string past the LAN budget comes back empty and is never sent: the host would
		// start with a persona nobody else has, so the pick does not stand
		if (GameInfoToAsciiString(myGame).isEmpty())
		{
			slot->setAIPersonality(was);
			GadgetComboBoxSetSelectedPos(comboPersona[i], personaComboPos(comboPersona[i], was), TRUE);
			return FALSE;
		}
		return TRUE;
	}
	return FALSE;
}

// -----------------------------------------------------------------------------

// the box's lines run 100, 90 ... 10
static Int handicapComboPos(Int handicap)
{
	return (HANDICAP_FULL - handicap) / HANDICAP_STEP;
}

void InitHandicapComboBoxes(GameWindow *parent, const char *layoutFilename,
														GameWindow *comboHandicap[], NameKeyType comboHandicapID[])
{
	const Int lines = HANDICAP_FULL / HANDICAP_STEP;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		AsciiString name;
		name.format("%s:ComboBoxHandicap%d", layoutFilename, i);
		comboHandicapID[i] = NAMEKEY(name);
		comboHandicap[i] = TheWindowManager->winGetWindowFromId(parent, comboHandicapID[i]);
		if (!comboHandicap[i])
			continue;	// a layout from before the column

		GameWindow *listBox = GadgetComboBoxGetListBox(comboHandicap[i]);
		ListboxData *listData = (ListboxData *)listBox->winGetUserData();
		if (listData->listLength < lines)
			GadgetListBoxSetListLength(listBox, lines);
		GadgetComboBoxSetMaxDisplay(comboHandicap[i], min(lines, 8));	// as the personality box, for the lower seats

		GadgetComboBoxReset(comboHandicap[i]);
		const Color color = comboHandicap[i]->winGetEnabledTextColor();
		for (Int handicap = HANDICAP_FULL; handicap >= HANDICAP_STEP; handicap -= HANDICAP_STEP)
		{
			UnicodeString label;
			label.format(u"%d%%", handicap);
			Int index = GadgetComboBoxAddEntry(comboHandicap[i], label, color);
			GadgetComboBoxSetItemData(comboHandicap[i], index, (void *)(intptr_t)handicap);
		}
		GadgetComboBoxSetSelectedPos(comboHandicap[i], handicapComboPos(HANDICAP_FULL), TRUE);
		comboHandicap[i]->winEnable(FALSE);	// until UpdateHandicapComboBoxes knows whose seat it is
	}
}

void UpdateHandicapComboBoxes(GameInfo *myGame, GameWindow *comboHandicap[], GameWindow *comboTeam[])
{
	if (!AreSlotListUpdatesEnabled())
		return;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		if (!comboHandicap[i])
			continue;
		comboHandicap[i]->winEnable(comboTeam[i] && BitTest(comboTeam[i]->winGetStatus(), WIN_STATUS_ENABLED));
		const Int wanted = handicapComboPos(myGame->getConstSlot(i)->getHandicap());
		Int pos = -1;
		GadgetComboBoxGetSelectedPos(comboHandicap[i], &pos);
		if (pos != wanted)
			GadgetComboBoxSetSelectedPos(comboHandicap[i], wanted, TRUE);
	}
}

Int HandleHandicapSelection(GameInfo *myGame, GameWindow *comboHandicap[], NameKeyType comboHandicapID[],
														NameKeyType controlID)
{
	// setting a box's selection sends this too, and filling the boxes at init is no pick
	if (!AreSlotListUpdatesEnabled())
		return 0;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		if (!comboHandicap[i] || controlID != comboHandicapID[i])
			continue;
		Int pos = -1;
		GadgetComboBoxGetSelectedPos(comboHandicap[i], &pos);
		GameSlot *slot = myGame->getSlot(i);
		const Int was = slot->getHandicap();
		const Int handicap = (Int)(intptr_t)GadgetComboBoxGetItemData(comboHandicap[i], pos);
		if (handicap == was)
			return 0;
		// A guest's slot takes it from the host's list. Written here, a start already on its way would
		// have this seat play a handicap nobody else ever saw.
		if (!myGame->amIHost())
			return handicap;
		slot->setHandicap(handicap);
		// an options string past the LAN budget comes back empty and is never sent
		if (GameInfoToAsciiString(myGame).isEmpty())
		{
			slot->setHandicap(was);
			GadgetComboBoxSetSelectedPos(comboHandicap[i], handicapComboPos(was), TRUE);
			return 0;
		}
		// a One Flag team plays one handicap, its first seat's
		CaptainSyncTeam(myGame, i);
		return handicap;
	}
	return 0;
}

// -----------------------------------------------------------------------------

static GameWindow *theSeatCard[MAX_SLOTS];
static GameWindow *theSeatBar[MAX_SLOTS];
static GameWindow *theSeatSwatch[MAX_SLOTS];
static GameWindow *theSeatTeam[MAX_SLOTS];
static Bool theSeatsShowReady;

// The eight player colours (gold, red, blue, green, orange, sky blue, purple, pink) take every bright
// hue, so the teams go by lightness as much as hue: white, black, brown and a dark teal.  Even with
// no colour vision at all white, teal, brown and black come out as four different greys, and the
// spot's number stays besides.
static const Color theTeamColors[] =
{
	GameMakeColor(245, 245, 245, 255),
	GameMakeColor(16, 16, 20, 255),
	GameMakeColor(150, 88, 30, 255),
	GameMakeColor(0, 128, 128, 255),
};
static const Color theSeatEmptyColor = GameMakeColor(48, 54, 76, 255);
static const Color theSeatUnpickedColor = GameMakeColor(128, 128, 128, 255);
// a card is UIStyle's panel in its frame, the host's framed in gold; ready is a state of its own
static const Color theCardReadyColor = GameMakeColor(22, 74, 40, 210);

Color LobbyTeamColor(Int team)
{
	return team >= 0 && team < (Int)ARRAY_SIZE(theTeamColors) ? theTeamColors[team] : theSeatEmptyColor;
}

Color LobbySeatColor(const GameSlot *slot)
{
	if (!slot->isOccupied())
		return theSeatEmptyColor;
	if (slot->getColor() >= 0 && slot->getColor() < TheMultiplayerSettings->getNumColors())
		return TheMultiplayerSettings->getColor(slot->getColor())->getColor();
	return theSeatUnpickedColor;
}

// WCAG's relative luminance of one 0-255 channel
static Real linearChannel(Int channel)
{
	const Real c = channel / 255.0f;
	return c <= 0.03928f ? c / 12.92f : (Real)pow((c + 0.055f) / 1.055f, 2.4f);
}

Color LobbyTextColorOn(Color fill)
{
	UnsignedByte r, g, b, a;
	GameGetColorComponents(fill, &r, &g, &b, &a);
	const Real luminance = 0.2126f * linearChannel(r) + 0.7152f * linearChannel(g) + 0.0722f * linearChannel(b);
	// black on it beats white on it in contrast exactly when the luminance is over about 0.179
	const Real blackContrast = (luminance + 0.05f) / 0.05f;
	const Real whiteContrast = 1.05f / (luminance + 0.05f);
	return blackContrast > whiteContrast ? GameMakeColor(0, 0, 0, 255) : GameMakeColor(255, 255, 255, 255);
}

void LobbyStartSpotFill(Int x, Int y, Int width, Int height, Color fill)
{
	// both halves are cut from EA's PlayerStart cell (Tools/lobby_spot.py), so they lie on it pixel for
	// pixel: the white middle multiplied by the colour, then the ring over it untinted, its inner edge
	// fading into the colour as it faded into the black
	TheDisplay->drawImage(TheMappedImageCollection->findImageByName("ReforgedLobbySpot"), x, y, x + width, y + height, fill);
	TheDisplay->drawImage(TheMappedImageCollection->findImageByName("ReforgedLobbySpotRing"), x, y, x + width, y + height);
}

// A colour swatch drawn as one of the rules page's check boxes: their own empty box, and the colour
// inside its hole with the same room on all four sides.
static void drawSwatch(GameWindow *window, WinInstanceData *instData)
{
	Int x, y, width, height;
	window->winGetScreenPosition(&x, &y);
	window->winGetSize(&width, &height);
	LobbySwatchFill(x, y, width, height, window->winGetEnabledColor(0));
}

void LobbySwatchFill(Int x, Int y, Int width, Int height, Color fill)
{
	TheDisplay->drawImage(TheMappedImageCollection->findImageByName("Active-Unchecked"), x, y, x + width, y + height);
	// the art is a 22 pixel cell whose black hole runs from 3 to 17 on both axes, up and left of the
	// middle because the drop shadow takes the last two; each edge is rounded on its own so the hole
	// is found again at whatever size the room was scaled to
	const Int CELL = 22, HOLE_START = 3, HOLE_END = 17;
	const Int holeLeft = x + (HOLE_START * width + CELL / 2) / CELL;
	const Int holeRight = x + (HOLE_END * width + CELL / 2) / CELL;
	const Int holeTop = y + (HOLE_START * height + CELL / 2) / CELL;
	const Int holeBottom = y + (HOLE_END * height + CELL / 2) / CELL;
	const Int gap = max(1, min(holeRight - holeLeft, holeBottom - holeTop) / 8);
	TheDisplay->drawFillRect(holeLeft + gap, holeTop + gap, holeRight - holeLeft - 2 * gap,
		holeBottom - holeTop - 2 * gap, fill);
}

void DrawMapListTab(GameWindow *window, WinInstanceData *instData)
{
	// the menu's tab, a list tab's count after its name (MapPicker.cpp)
	MapPickerDrawTab(window, instData);
}

// The Random tab ------------------------------------------------------------------------------
// The choice outlives the picker in RandomMap.ini; the windows go with it.  Nothing is generated
// until Accept: the preview shows the shipped map a template row names.

void positionStartSpots(AsciiString mapName, GameWindow *buttonMapStartPositions[], GameWindow *mapWindow);

static const char *const theRandomMapPrefsFile = "RandomMap.ini";

static const char *theRandomLayout = NULL;
static GameWindow *theRandomParent = NULL;
static GameWindow *theRandomTab = NULL;					// NULL while no picker is open
static GameWindow *theListTabs[2] = { NULL, NULL };	// Official, Unofficial
static GameWindow *theMapListWindow = NULL;
static GameWindow *theTemplateList = NULL;
enum { PICKER_WINDOW_SIZES = RANDOM_MAP_SIZE_HUGE + 1 };	// the picker layouts' size buttons, Tiny to Extra Large; the room's own page has every size
static GameWindow *theSizeButtons[PICKER_WINDOW_SIZES];
static std::vector<GameWindow *> theRandomPanel;		// everything the tab shows in the list's place
static GameWindow *theRandomPreview = NULL;
static GameWindow **theRandomStartSpots = NULL;
static const GameInfo *theRandomRoom = NULL;

static Bool theRandomTabOpen = FALSE;
static AsciiString theRandomTemplate;					// a MapCache key; empty lets the generator pick
static Int theRandomSize = RANDOM_MAP_SIZE_NORMAL;
static std::vector<AsciiString> theTemplates;			// the template list's rows; item data is the index
static UnsignedInt theRolls = 0;

/// Who a generated map is for: every occupied seat that plays, human or AI, two to eight.
static Int roomRandomMapPlayers(const GameInfo *game)
{
	const Int players = game->getNumNonObserverPlayers();
	return max((Int)RandomMapGenerator::MIN_PLAYERS, min((Int)RandomMapGenerator::MAX_PLAYERS, players));
}

// the type list's row for the symmetric team map; not a path, so no shipped map answers to it
static const char *const theSymmetricRow = "*symmetric";
enum { SYMMETRIC_TEAMS_MOST = 8, SYMMETRIC_PER_TEAM_MOST = 4 };

/** The room's teams for a symmetric map: every team seated, a player on no team a team of his own, each as
	big as the biggest. A room of one team or none is everybody apart. */
static void roomTeamLayout(const GameInfo *game, Int *teams, Int *perTeam)
{
	Int count[MAX_SLOTS] = { 0 };
	Int alone = 0, players = 0;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const GameSlot *slot = game->getConstSlot(i);
		if (slot == NULL || !slot->isOccupied() || slot->getPlayerTemplate() == PLAYERTEMPLATE_OBSERVER)
			continue;
		++players;
		const Int team = slot->getTeamNumber();
		if (team >= 0 && team < MAX_SLOTS)
			++count[team];
		else
			++alone;
	}
	*teams = alone;
	*perTeam = 1;
	for (Int t = 0; t < MAX_SLOTS; ++t)
	{
		if (count[t] > 0)
		{
			++*teams;
			*perTeam = max(*perTeam, count[t]);
		}
	}
	if (*teams < 2)
	{
		*teams = max(2, players);
		*perTeam = 1;
	}
	if (*teams > SYMMETRIC_TEAMS_MOST)
	{
		*perTeam = max(*perTeam, (players + SYMMETRIC_TEAMS_MOST - 1) / SYMMETRIC_TEAMS_MOST);
		*teams = SYMMETRIC_TEAMS_MOST;
	}
	*perTeam = min(*perTeam, (Int)SYMMETRIC_PER_TEAM_MOST);
}

// the type list's row for the walled team map, which seats up to eight; a bigger room gets a plain map from it
static const char *const theWalledRow = "*walled";
enum { WALLED_PLAYERS_MOST = 8 };

/** The room's players behind a walled map's wall: its smallest team, a player on no team a team of his own,
	and never more than half the room. */
static Int roomFortPlayers(const GameInfo *game)
{
	const Int players = roomRandomMapPlayers(game);
	Int count[MAX_SLOTS] = { 0 };
	Int smallest = players / 2;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const GameSlot *slot = game->getConstSlot(i);
		if (slot == NULL || !slot->isOccupied() || slot->getPlayerTemplate() == PLAYERTEMPLATE_OBSERVER)
			continue;
		const Int team = slot->getTeamNumber();
		if (team >= 0 && team < MAX_SLOTS)
			++count[team];
		else
			smallest = 1;
	}
	for (Int team = 0; team < MAX_SLOTS; ++team)
	{
		if (count[team] > 0)
			smallest = min(smallest, count[team]);
	}
	return smallest;
}

static GameWindow *randomTabWindow(const char *name, Int index = -1)
{
	AsciiString fullName;
	if (index < 0)
		fullName.format("%s:%s", theRandomLayout, name);
	else
		fullName.format("%s:%s%d", theRandomLayout, name, index);
	return TheWindowManager->winGetWindowFromId(theRandomParent, NAMEKEY(fullName));
}

static void saveRandomTab(void)
{
	UserPreferences pref;
	pref.load(theRandomMapPrefsFile);
	pref.setBool("Open", theRandomTabOpen);
	pref.setInt("Size", theRandomSize);
	pref.setAsciiString("Template", theRandomTemplate);
	pref.write();
}

static const char *const theThemePrefix = "theme:";

static Int randomThemeFromChoice(const AsciiString &choice)
{
	if (!choice.startsWith(theThemePrefix))
		return 0;
	return RandomMapGenerator::themeNamed(choice.str() + strlen(theThemePrefix));
}

static const char *const theThemeLabels[] =
{
	"GUI:RandomMapThemeTemperate",
	"GUI:RandomMapThemeDesert",
	"GUI:RandomMapThemeWinter",
	"GUI:RandomMapThemeSteppe",
	"GUI:RandomMapThemeAlpine",
	"GUI:RandomMapThemeBadlands",
};
static const Int theThemeSampleSeeds[ARRAY_SIZE(theThemeLabels)] = { 101, 202, 303, 404, 505, 606 };
enum { THEME_SAMPLE_PLAYERS = 4, THEME_SAMPLE_CELLS = 128 };

/** A theme row's preview: that theme's sample map.  Its name is worked out once, which stages it once; the
	grid asks for every row's name on every draw, and the generator keeps only a few maps staged, so staging
	all six on each ask rebuilt them over and over.  stageNow stages it again for the room's preview, which
	needs it in the map cache before the grid's tiles have drawn it. */
static AsciiString randomChoicePreviewPath(const AsciiString &choice, Bool stageNow = FALSE)
{
	const Int theme = randomThemeFromChoice(choice);
	if (theme <= 0)
		return choice;
	const Int sample = (theme - 1) % ARRAY_SIZE(theThemeSampleSeeds);
	static AsciiString theSamplePaths[ARRAY_SIZE(theThemeSampleSeeds)];
	AsciiString &path = theSamplePaths[sample];
	if (path.isEmpty() || stageNow)
	{
		RandomMapSettings settings;
		settings.m_seed = theThemeSampleSeeds[sample];
		settings.m_numPlayers = THEME_SAMPLE_PLAYERS;
		settings.m_playableCells = THEME_SAMPLE_CELLS;
		settings.m_theme = theme;
		stageRandomMap(settings, path);
		path.toLower();
	}
	return path;
}

/// The string key a type-list choice is shown under: its theme, the symmetric or walled map, or Surprise me.
static const char *randomChoiceLabelKey(const AsciiString &choice)
{
	if (choice == theSymmetricRow)
		return "GUI:RandomMapSymmetric";
	if (choice == theWalledRow)
		return "GUI:RandomMapWalled";
	const Int theme = randomThemeFromChoice(choice);
	if (theme >= 1 && theme <= (Int)ARRAY_SIZE(theThemeLabels))
		return theThemeLabels[theme - 1];
	return "GUI:RandomMapAnyTemplate";
}

static AsciiString randomTabChoiceAt(Int row)
{
	if (theRandomTab == NULL || theTemplateList == NULL || row < 0 || row >= GadgetListBoxGetNumEntries(theTemplateList))
		return AsciiString::TheEmptyString;
	const Int index = (Int)(intptr_t)GadgetListBoxGetItemData(theTemplateList, row);
	return index >= 0 && index < (Int)theTemplates.size() ? theTemplates[index] : AsciiString::TheEmptyString;
}

/// Preview of the picked theme (a deterministic sample map for that theme); Surprise me shows the unknown map.
static void showRandomTemplate(void)
{
	const AsciiString preview = randomChoicePreviewPath(theRandomTemplate, TRUE);
	if (isGeneratedMapPath(preview) && TheMapCache->findMap(preview) == NULL)
		TheMapCache->updateCache();
	positionStartSpots(preview, theRandomStartSpots, theRandomPreview);
	for (Int i = 0; theRandomStartSpots && i < MAX_SLOTS; ++i)
		if (theRandomStartSpots[i])
			theRandomStartSpots[i]->winHide(TRUE);
}

static void showRandomTab(Bool open)
{
	theRandomTabOpen = open;
	theMapListWindow->winHide(open);
	for (size_t i = 0; i < theRandomPanel.size(); ++i)
		theRandomPanel[i]->winHide(!open);
	if (open)
		showRandomTemplate();
}

/** Fully generated random map choices: Surprise me (seed picks theme), Symmetric teams, Walled, and
	the six selectable themes (Temperate, Desert, Winter, Steppe, Alpine, Badlands). */
static void fillTemplateList(void)
{
	theTemplates.clear();
	GadgetListBoxReset(theTemplateList);
	const Int column = GadgetListBoxGetNumColumns(theTemplateList) - 1;
	const Color color = GameMakeColor(255, 255, 255, 255);
	Int selected = GadgetListBoxAddEntryText(theTemplateList, TheGameText->fetch("GUI:RandomMapAnyTemplate"), color, -1, column);
	GadgetListBoxSetItemData(theTemplateList, (void *)(intptr_t)0, selected);
	theTemplates.push_back(AsciiString::TheEmptyString);
	Bool found = FALSE;
	const std::vector<AsciiString> kinds = RoomRandomKinds();
	for (size_t kind = 1; kind < kinds.size(); ++kind)		// 0 is Surprise me, listed above
	{
		const AsciiString &choice = kinds[kind];
		Int at = GadgetListBoxAddEntryText(theTemplateList, TheGameText->fetch(randomChoiceLabelKey(choice)), color, -1, column);
		GadgetListBoxSetItemData(theTemplateList, (void *)(intptr_t)theTemplates.size(), at);
		theTemplates.push_back(choice);
		if (choice == theRandomTemplate)
		{
			selected = at;
			found = TRUE;
		}
	}
	if (!found)
		theRandomTemplate.clear();
	GadgetListBoxSetSelected(theTemplateList, selected);
}

void RandomMapTabInit(const char *layoutFilename, GameWindow *parent, GameWindow *preview,
										GameWindow *startSpots[], const GameInfo *game, Bool allowed)
{
	theRandomLayout = layoutFilename;
	theRandomParent = parent;
	theRandomPreview = preview;
	theRandomStartSpots = startSpots;
	theRandomRoom = game;

	theRandomTab = randomTabWindow("RadioButtonRandomMaps");
	theListTabs[0] = randomTabWindow("RadioButtonSystemMaps");
	theListTabs[1] = randomTabWindow("RadioButtonUserMaps");
	theMapListWindow = randomTabWindow("ListboxMap");
	theTemplateList = randomTabWindow("ListboxRandomTemplate");

	theRandomPanel.clear();
	theRandomPanel.push_back(randomTabWindow("StaticTextRandomTemplate"));
	theRandomPanel.push_back(theTemplateList);
	theRandomPanel.push_back(randomTabWindow("StaticTextRandomSize"));
	for (Int size = 0; size < PICKER_WINDOW_SIZES; ++size)
	{
		theSizeButtons[size] = randomTabWindow("RadioButtonRandomSize", size);
		theRandomPanel.push_back(theSizeButtons[size]);
	}

	// a layout without the tab (EA's own, or a mod's loose copy beating ours): the picker works as
	// retail's did, Official and Unofficial only
	Bool complete = theRandomTab && theListTabs[0] && theListTabs[1] && theMapListWindow;
	for (size_t i = 0; i < theRandomPanel.size(); ++i)
		complete = complete && theRandomPanel[i] != NULL;
	if (!complete)
	{
		DEBUG_LOG(("RandomMapTabInit: %s has no Random tab; the picker offers shipped maps only\n", layoutFilename));
		if (theRandomTab)
			theRandomTab->winHide(TRUE);
		RandomMapTabShutdown();
		return;
	}

	theRandomTab->winSetDrawFunc(DrawMapListTab);
	theRandomTab->winEnable(allowed);
	for (Int size = 0; size < PICKER_WINDOW_SIZES; ++size)
		theSizeButtons[size]->winSetDrawFunc(DrawMapListTab);

	UserPreferences pref;
	pref.load(theRandomMapPrefsFile);
	theRandomSize = pref.getInt("Size", RANDOM_MAP_SIZE_NORMAL);
	if (theRandomSize < 0 || theRandomSize >= PICKER_WINDOW_SIZES)
		theRandomSize = RANDOM_MAP_SIZE_NORMAL;
	theRandomTemplate = pref.getAsciiString("Template", AsciiString::TheEmptyString);

	fillTemplateList();
	GadgetRadioSetSelection(theSizeButtons[theRandomSize], FALSE);
	// the type list as the map list's grid of pictures, MAP SIZE and MAP TYPE as heads
	MapPickerAttachTypes(theTemplateList, randomTabWindow("StaticTextRandomSize"), randomTabWindow("StaticTextRandomTemplate"));

	// more players than a shipped map holds: the lists keep the maps with a start spot for each of
	// them (the picker fills them so, and the grid says so under the tabs), and a room already on a
	// generated map opens on this tab
	const Bool crowded = allowed && game->getNumNonObserverPlayers() > SHIPPED_MAP_MAX_PLAYERS;

	const Bool open = allowed && ((crowded && isGeneratedMapPath(game->getMap())) || pref.getBool("Open", FALSE));
	if (open)
		GadgetRadioSetSelection(theRandomTab, FALSE);
	showRandomTab(open);
}

Bool RandomMapTabHandle(UnsignedInt msg, UnsignedIntPtr mData1, UnsignedIntPtr mData2)
{
	if (theRandomTab == NULL)
		return FALSE;
	GameWindow *control = (GameWindow *)mData1;

	if ((msg == GLM_SELECTED || msg == GLM_DOUBLE_CLICKED) && control == theTemplateList)
	{
		const Int row = (Int)mData2;
		if (row < 0)
			return TRUE;
		// a row picked again (row 0, Surprise me, is the pick on a first visit) still answers.  Only the
		// open tab shows its type: the list's own fill at the picker's init selects a row too, and with
		// the map list open that put Surprise me's unknown map over the picked map's preview
		const AsciiString chosen = randomTabChoiceAt(row);
		if (chosen != theRandomTemplate)
		{
			theRandomTemplate = chosen;
			saveRandomTab();
		}
		if (theRandomTabOpen)
			showRandomTemplate();
		if (msg == GLM_DOUBLE_CLICKED)
		{
			GameWindow *ok = randomTabWindow("ButtonOK");
			TheWindowManager->winSendSystemMsg(theRandomParent, GBM_SELECTED, (WindowMsgData)ok, ok->winGetWindowId());
		}
		return TRUE;
	}
	if (msg != GBM_SELECTED)
		return FALSE;

	if (control == theRandomTab)
	{
		showRandomTab(TRUE);
		saveRandomTab();
		return TRUE;
	}
	if (control == theListTabs[0] || control == theListTabs[1])
	{
		showRandomTab(FALSE);
		saveRandomTab();
		return FALSE;	// the picker fills its list
	}
	for (Int size = 0; size < PICKER_WINDOW_SIZES; ++size)
	{
		if (control == theSizeButtons[size])
		{
			theRandomSize = size;
			saveRandomTab();
			return TRUE;
		}
	}
	return FALSE;
}

/** A new map from the choice, for everybody seated now.  The seed comes off the clock: this is the
	client choosing a map, not the simulation, and the joining machines rebuild it from the name the
	host sends. */
static AsciiString stageRoomRandomMap(const GameInfo *game, Int size, const AsciiString &templatePath)
{
	const Int players = roomRandomMapPlayers(game);
	RandomMapSettings settings;
	settings.m_seed = (Int)((Clock_Milliseconds() + 7919u * ++theRolls) & 0x7fffffff);
	settings.m_numPlayers = players;
	if (templatePath == theSymmetricRow)
	{
		Int teams, perTeam;
		roomTeamLayout(game, &teams, &perTeam);
		AsciiString style;
		style.format("sym%d", teams);
		settings.m_style = RandomMapGenerator::styleNamed(style.str());
		settings.m_numPlayers = teams * perTeam;
		settings.m_playableCells = RandomMapGenerator::cellsForTeams((RandomMapSize)size, teams, perTeam);
	}
	else if (templatePath == theWalledRow && players <= WALLED_PLAYERS_MOST)
	{
		const Int inside = roomFortPlayers(game);
		AsciiString style;
		style.format("fort%dv%d", inside, players - inside);
		settings.m_style = RandomMapGenerator::styleNamed(style.str());
	}
	else if (const Int theme = randomThemeFromChoice(templatePath))
	{
		settings.m_theme = theme;
		settings.m_playableCells = RandomMapGenerator::cellsFor((RandomMapSize)size, players);
	}
	else
	{
		settings.m_playableCells = RandomMapGenerator::cellsFor((RandomMapSize)size, players);
	}
	AsciiString map;
	stageRandomMap(settings, map);
	map.toLower();
	TheMapCache->updateCache();
	return map;
}

Bool SetRoomRandomMap(GameInfo *game, Int size, const AsciiString &kind)
{
	const AsciiString map = stageRoomRandomMap(game, size, kind);
	const MapMetaData *md = map.isEmpty() ? NULL : TheMapCache->findMap(map);
	if (md == NULL)
		return FALSE;
	game->setMap(map);
	game->setMapCRC(md->m_CRC);
	game->setMapSize(md->m_filesize);
	game->getSlot(0)->setMapAvailability(TRUE);
	game->resetStartSpots();
	return TRUE;
}

RoomRandomPick RoomRandomPickRemembered(void)
{
	UserPreferences pref;
	pref.load(theRandomMapPrefsFile);
	const Int size = pref.getInt("Size", RANDOM_MAP_SIZE_NORMAL);
	RoomRandomPick pick;
	pick.size = size >= 0 && size < RANDOM_MAP_SIZE_COUNT ? size : (Int)RANDOM_MAP_SIZE_NORMAL;
	pick.kind = pref.getAsciiString("Template", AsciiString::TheEmptyString);
	return pick;
}

void RememberRoomRandomPick(const RoomRandomPick &pick)
{
	UserPreferences pref;
	pref.load(theRandomMapPrefsFile);
	pref.setInt("Size", pick.size);
	pref.setAsciiString("Template", pick.kind);
	pref.write();
}

const char *RandomMapSizeLabel(Int size)
{
	static const char *const LABELS[RANDOM_MAP_SIZE_COUNT] = { "GUI:RandomMapSizeTiny", "GUI:RandomMapSizeSmall",
		"GUI:RandomMapSizeMedium", "GUI:RandomMapSizeLarge", "GUI:RandomMapSizeHuge", "GUI:RandomMapSizeVast",
		"GUI:RandomMapSizeGiant", "GUI:RandomMapSizeColossal", "GUI:RandomMapSizeTitanic" };
	return LABELS[size];
}

std::vector<AsciiString> RoomRandomKinds(void)
{
	std::vector<AsciiString> kinds;
	kinds.push_back(AsciiString::TheEmptyString);
	kinds.push_back(AsciiString(theSymmetricRow));
	kinds.push_back(AsciiString(theWalledRow));
	for (Int theme = 1; theme <= RandomMapGenerator::themeCount(); ++theme)
	{
		AsciiString kind;
		kind.format("%s%s", theThemePrefix, RandomMapGenerator::themeName(theme));
		kinds.push_back(kind);
	}
	return kinds;
}

const char *RoomRandomKindLabel(const AsciiString &kind)
{
	return randomChoiceLabelKey(kind);
}

AsciiString RoomRandomKindSample(const AsciiString &kind)
{
	return randomThemeFromChoice(kind) > 0 ? randomChoicePreviewPath(kind) : AsciiString::TheEmptyString;
}

AsciiString RandomMapTabMap(void)
{
	if (!theRandomTabOpen)
		return AsciiString::TheEmptyString;
	return stageRoomRandomMap(theRandomRoom, theRandomSize, theRandomTemplate);
}

// what the grid (MapPicker.cpp) reads of the tab
Bool RandomMapTabIsOpen(void)
{
	return theRandomTab != NULL && theRandomTabOpen;
}

AsciiString RandomMapTabTemplateAt(Int row)
{
	return randomChoicePreviewPath(randomTabChoiceAt(row));
}

AsciiString RandomMapTabTemplate(void)
{
	return theRandomTemplate;
}

UnicodeString RandomMapTabChoiceName(void)
{
	return TheGameText->fetch(randomChoiceLabelKey(theRandomTemplate));
}

Int RandomMapTabSize(void)
{
	return theRandomSize;
}

Int RandomMapTabPlayers(void)
{
	return theRandomRoom ? roomRandomMapPlayers(theRandomRoom) : (Int)RandomMapGenerator::MIN_PLAYERS;
}

Bool RandomMapTabSymmetric(Int *teams, Int *perTeam)
{
	if (theRandomRoom == NULL || theRandomTemplate != theSymmetricRow)
		return FALSE;
	roomTeamLayout(theRandomRoom, teams, perTeam);
	return TRUE;
}

Bool RandomMapTabWalled(Int *inside, Int *outside)
{
	if (theRandomRoom == NULL || theRandomTemplate != theWalledRow || roomRandomMapPlayers(theRandomRoom) > WALLED_PLAYERS_MOST)
		return FALSE;
	*inside = roomFortPlayers(theRandomRoom);
	*outside = roomRandomMapPlayers(theRandomRoom) - *inside;
	return TRUE;
}

GameWindow *RandomMapTabButton(Int which)
{
	if (theRandomTab == NULL || which < 0 || which > 2)
		return NULL;
	return which == 2 ? theRandomTab : theListTabs[which];
}

Bool GenerateMapForCrowdedRoom(GameInfo *game, Bool whenTooSmall)
{
	if (isGeneratedMapPath(game->getMap()))
		return FALSE;
	const Int players = game->getNumNonObserverPlayers();
	if (players <= SHIPPED_MAP_MAX_PLAYERS && !whenTooSmall)
		return FALSE;
	// a map with a start spot for every seat stays, a custom one past eight included
	const MapMetaData *current = TheMapCache->findMap(game->getMap());
	if (current != NULL && (Int)current->m_numPlayers >= players)
		return FALSE;
	if (current == NULL && players <= SHIPPED_MAP_MAX_PLAYERS)
		return FALSE;
	// a room whose map could not be made is not asked again every frame until its map changes
	static AsciiString theFailedMap;
	if (game->getMap().compareNoCase(theFailedMap) == 0)
		return FALSE;

	const RoomRandomPick pick = RoomRandomPickRemembered();
	// a template that builds nothing for this many leaves the plain generator, which always builds
	if (!SetRoomRandomMap(game, pick.size, pick.kind) && !SetRoomRandomMap(game, pick.size, AsciiString::TheEmptyString))
	{
		theFailedMap = game->getMap();
		return FALSE;
	}
	DEBUG_LOG(("random map: the room seats %d, more than its map holds; map now '%s'\n",
		game->getNumNonObserverPlayers(), game->getMap().str()));
	return TRUE;
}

void RandomMapTabShutdown(void)
{
	theRandomTab = NULL;
	theRandomParent = NULL;
	theRandomRoom = NULL;
	theRandomPanel.clear();
	theRandomTabOpen = FALSE;
}

/** The Direct Strike seats the room has filled, as the lane map's starts (stageLaneMap's bits): bit n for
	seat n, which is start n + 1.  A slot that is filled but has no start yet counts where the lobby shows it. */
static UnsignedInt directStrikeRoomSeats(const GameInfo *game)
{
	Int seatOf[MAX_SLOTS], slotAt[DSLOBBY_SEATS];
	DirectStrikeSeats(game, seatOf, slotAt);
	UnsignedInt seats = 0;
	for (Int seat = 0; seat < DSLOBBY_SEATS; ++seat)
	{
		const GameSlot *slot = game->getConstSlot(slotAt[seat]);
		if (slot->isOccupied() && !slot->isWatching())
			seats |= 1u << seat;
	}
	return seats;
}

/** The room's lane map made again for the seats filled, the same seed: a plot for every seat taken and none
	for the rest (the owner's order of 2026-11-30).  The starts stay as they are, the seats being the starts. */
static Bool fitDirectStrikeMapToSeats(GameInfo *game)
{
	static AsciiString theFittedMap;
	static UnsignedInt theFittedSeats = 0;
	const UnsignedInt seats = directStrikeRoomSeats(game);
	if (seats == theFittedSeats && game->getMap().compareNoCase(theFittedMap) == 0)
		return FALSE;
	theFittedMap = game->getMap();
	theFittedSeats = seats;
	AsciiString map;
	if (!restageLaneMap(game->getMap(), seats, map) || map.compareNoCase(game->getMap()) == 0)
		return FALSE;
	map.toLower();
	TheMapCache->updateCache();
	const MapMetaData *md = TheMapCache->findMap(map);
	if (md == NULL)
		return FALSE;
	game->setMap(map);
	game->setMapCRC(md->m_CRC);
	game->setMapSize(md->m_filesize);
	game->getSlot(0)->setMapAvailability(TRUE);
	theFittedMap = map;
	DEBUG_LOG(("Direct Strike: the room's seats are %02X, map now '%s'\n", seats, map.str()));
	return TRUE;
}

Bool FitSmallMapRoom(GameInfo *game)
{
	// Small Map (SMALL-MAP-MODE.md) plays close starts: a generated Tiny map for the seats, whatever map was picked
	if (game == NULL || !game->getSmallMap() || isTinyGeneratedMapPath(game->getMap()))
		return FALSE;
	if (!SetRoomRandomMap(game, RANDOM_MAP_SIZE_TINY, AsciiString::TheEmptyString))
		return FALSE;
	DEBUG_LOG(("Small Map: the room plays '%s'\n", game->getMap().str()));
	return TRUE;
}

Bool FitRandomMapToRoom(GameInfo *game)
{
	// a Direct Strike island follows the seats filled, not the head count: a plot for each seat taken
	if (IsDirectStrikeMap(game->getMap()))
		return fitDirectStrikeMapToSeats(game);

	// Art of Defense is for people alone: a computer seat in the room opens again, and the map is the humans'
	Bool opened = FALSE;
	const Bool aod = IsAodMap(game->getMap());
	if (aod)
	{
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			GameSlot *slot = game->getSlot(i);
			if (slot != NULL && slot->isAI())
			{
				slot->setState(SLOT_OPEN);
				opened = TRUE;
			}
		}
	}

	// the rooms ask every frame; a map and a count already answered cost a compare
	static AsciiString theFittedMap;
	static Int theFittedPlayers = 0;
	static Int theFittedTeams = 0;
	Int players = aod ? max(1, game->getNumNonObserverPlayers()) : roomRandomMapPlayers(game);
	// a symmetric team map follows the room's teams as well as its seats: a slice a team, a start a teammate
	Int teams = 0;
	if (!aod && generatedMapTeams(game->getMap()) > 0)
	{
		Int perTeam;
		roomTeamLayout(game, &teams, &perTeam);
		players = teams * perTeam;
	}
	// and a walled one the size of its smallest team, which sits behind the wall
	else if (generatedFortSeats(game->getMap()) > 0)
		teams = roomFortPlayers(game);
	if (players == theFittedPlayers && teams == theFittedTeams && game->getMap().compareNoCase(theFittedMap) == 0)
		return opened;
	theFittedMap = game->getMap();
	theFittedPlayers = players;
	theFittedTeams = teams;

	AsciiString map;
	if (!restageRandomMap(game->getMap(), players, map, teams) || map.compareNoCase(game->getMap()) == 0)
		return opened;
	map.toLower();
	TheMapCache->updateCache();
	const MapMetaData *md = TheMapCache->findMap(map);
	// a template that built nothing leaves no map under the new name; the room keeps the one it has
	if (md == NULL)
		return opened;
	game->setMap(map);
	game->setMapCRC(md->m_CRC);
	game->setMapSize(md->m_filesize);
	game->getSlot(0)->setMapAvailability(TRUE);
	game->resetStartSpots();
	theFittedMap = map;
	DEBUG_LOG(("random map: the room seats %d, map now '%s'\n", players, map.str()));
	return TRUE;
}

// Direct Strike ------------------------------------------------------------------------------

enum { DIRECT_STRIKE_SEATS = DSLOBBY_SEATS, DIRECT_STRIKE_TEAM_SEATS = DSLOBBY_ROWS };

static Int directStrikeTeamOfSeat(Int seat) { return DirectStrikeLobby_team(seat); }

/// the slots that play on the lane: the first six, and for one of them that only watches the next slot that does not
static void directStrikeSlots(const GameInfo *game, Int slots[DSLOBBY_SEATS])
{
	Int next = DSLOBBY_SEATS;
	for (Int i = 0; i < DSLOBBY_SEATS; ++i)
	{
		slots[i] = i;
		if (!game->getConstSlot(i)->isWatching())
			continue;
		while (next < MAX_SLOTS && game->getConstSlot(next)->isWatching())
			++next;
		if (next < MAX_SLOTS)
			slots[i] = next++;
	}
}

void DirectStrikeSeats(const GameInfo *game, Int (&seatOf)[MAX_SLOTS], Int (&slotAt)[DSLOBBY_SEATS])
{
	Int slots[DSLOBBY_SEATS], start[DSLOBBY_SEATS], seatOfPlace[DSLOBBY_SEATS], placeAt[DSLOBBY_SEATS];
	directStrikeSlots(game, slots);
	for (Int i = 0; i < DSLOBBY_SEATS; ++i)
	{
		const GameSlot *slot = game->getConstSlot(slots[i]);
		start[i] = slot->isOccupied() ? slot->getStartPos() : -1;
	}
	DirectStrikeLobby_seats(start, seatOfPlace, placeAt);
	std::fill(std::begin(seatOf), std::end(seatOf), -1);
	for (Int i = 0; i < DSLOBBY_SEATS; ++i)
	{
		seatOf[slots[i]] = seatOfPlace[i];
		slotAt[i] = slots[placeAt[i]];
	}
}

Bool DirectStrikeCanTakeSeat(const GameInfo *game, Int slot, Int seat)
{
	if (seat < 0 || seat >= DSLOBBY_SEATS || slot < 0 || slot >= MAX_SLOTS)
		return FALSE;
	const GameSlot *mover = game->getConstSlot(slot);
	Int seatOf[MAX_SLOTS], slotAt[DSLOBBY_SEATS];
	DirectStrikeSeats(game, seatOf, slotAt);
	if (!mover->isOccupied() || slotAt[seat] == slot || (seatOf[slot] < 0 && !mover->isWatching()))
		return FALSE;
	const GameSlot *there = game->getConstSlot(slotAt[seat]);
	// a computer changes places with a player, and an observer has none to give it
	return there->isOpen() || (there->isAI() && !mover->isWatching());
}

Bool DirectStrikeTakeSeat(GameInfo *game, Int slot, Int seat)
{
	if (!DirectStrikeCanTakeSeat(game, slot, seat))
		return FALSE;
	Int seatOf[MAX_SLOTS], slotAt[DSLOBBY_SEATS];
	DirectStrikeSeats(game, seatOf, slotAt);
	GameSlot *there = game->getSlot(slotAt[seat]);
	// a computer takes the seat the player left; an open slot has no start and keeps showing where it is free
	if (there->isAI())
	{
		there->setStartPos(seatOf[slot]);
		there->setTeamNumber(directStrikeTeamOfSeat(seatOf[slot]));
	}
	GameSlot *mover = game->getSlot(slot);
	if (mover->isWatching())
	{
		mover->setPlayerTemplate(PLAYERTEMPLATE_RANDOM);
		RoomKeepForObserver(there);
	}
	mover->setStartPos(seat);
	mover->setTeamNumber(directStrikeTeamOfSeat(seat));
	DEBUG_LOG(("Direct Strike: slot %d takes seat %d from slot %d, which goes to seat %d\n", slot, seat, slotAt[seat], seatOf[slot]));
	return TRUE;
}

Bool IsDirectStrikeMap(const AsciiString &map)
{
	UnsignedInt line, edge;
	return LaneGridColours(map, &line, &edge);	// TRUE for a generated lane map and nothing else
}

Bool SetDirectStrikeMap(GameInfo *game)
{
	static UnsignedInt theDirectStrikeRolls = 0;
	RandomMapSettings settings;
	// the client choosing a map, not the simulation: every other machine rebuilds it from the name
	settings.m_seed = (Int)((Clock_Milliseconds() + 7919u * ++theDirectStrikeRolls) & 0x7fffffff);
	// a plot for every seat the room has filled (FitRandomMapToRoom follows the seats after this)
	AsciiString map;
	if (!stageLaneMap(settings.m_seed, directStrikeRoomSeats(game), map))
		return FALSE;
	map.toLower();
	TheMapCache->updateCache();
	const MapMetaData *md = TheMapCache->findMap(map);
	if (md == NULL)
		return FALSE;
	game->setMap(map);
	game->setMapCRC(md->m_CRC);
	game->setMapSize(md->m_filesize);
	game->getSlot(0)->setMapAvailability(TRUE);
	DEBUG_LOG(("Direct Strike: seed %d, map '%s'\n", settings.m_seed, map.str()));
	return TRUE;
}

/** A room's seats to play in made `seats` again where the others are an observer's: a seat too many is his, the last
	ones first, and nobody who plays loses his; one too few is taken back from the observers' empty ones. */
static Bool fitPlaySeats(GameInfo *game, Int seats)
{
	Bool changed = FALSE;
	Int playing = 0;
	for (Int i = 0; i < MAX_SLOTS; ++i)
		playing += game->getConstSlot(i)->isWatching() ? 0 : 1;
	for (Int i = MAX_SLOTS - 1; i >= 0 && playing > seats; --i)
	{
		GameSlot *slot = game->getSlot(i);
		if (slot->isHuman() || slot->isWatching())
			continue;
		RoomKeepForObserver(slot);
		--playing;
		changed = TRUE;
	}
	for (Int i = 0; i < MAX_SLOTS && playing < seats; ++i)
	{
		GameSlot *slot = game->getSlot(i);
		if (!slot->isOpen() || !slot->isWatching())
			continue;
		slot->setState(SLOT_OPEN);
		++playing;
		changed = TRUE;
	}
	return changed;
}

/// a lane nobody may watch: its six seats alone, an observer on Random
static Bool closeDirectStrikeRoom(GameInfo *game)
{
	Bool changed = FALSE;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		GameSlot *slot = game->getSlot(i);
		if (slot->isOccupied() && slot->getPlayerTemplate() == PLAYERTEMPLATE_OBSERVER)
		{
			slot->setPlayerTemplate(PLAYERTEMPLATE_RANDOM);
			changed = TRUE;
		}
		// a human is never thrown out; seven players cannot start (the map has six starts)
		if (i >= DIRECT_STRIKE_SEATS && !slot->isHuman() && slot->getState() != SLOT_CLOSED)
		{
			slot->setState(SLOT_CLOSED);
			changed = TRUE;
		}
	}
	return changed;
}

Bool FitDirectStrikeRoom(GameInfo *game)
{
	Bool changed = RoomMayBeWatched(game) ? fitPlaySeats(game, DIRECT_STRIKE_SEATS) : closeDirectStrikeRoom(game);
	// where every slot shows, read once before anything below moves a start
	Int seatOf[MAX_SLOTS], slotAt[DSLOBBY_SEATS];
	DirectStrikeSeats(game, seatOf, slotAt);
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		GameSlot *slot = game->getSlot(i);
		if (slot == NULL)
			continue;
		if (!slot->isOccupied())
		{
			if (slot->getStartPos() != -1)
			{
				slot->setStartPos(-1);
				changed = TRUE;
			}
			continue;
		}
		if (seatOf[i] < 0)
			continue;

		// The seat is the place: seats 1, 3, 5 are team 1's, on the left, and 2, 4, 6 team 2's, on the
		// right, and seat n is start n, which is how the director reads the teams (DirectStrike_teamOfStart:
		// start 1 is team A's first, start 2 team B's first, start 3 A's second).  A player who moved
		// keeps the start he took; one with none yet (a joiner, a new AI) takes the seat he was shown at.
		const Int seat = seatOf[i];
		const Int team = directStrikeTeamOfSeat(seat);
		if (team != slot->getTeamNumber())
		{
			slot->setTeamNumber(team);
			changed = TRUE;
		}
		if (seat != slot->getStartPos())
		{
			slot->setStartPos(seat);
			changed = TRUE;
		}
	}

	if (game->getUnitLimit() != 0) { game->setUnitLimit(0); changed = TRUE; }
	if (game->getPeaceTime() != 0) { game->setPeaceTime(0); changed = TRUE; }
	if (game->getIncomeSharing() != INCOME_SHARING_OFF) { game->setIncomeSharing(INCOME_SHARING_OFF); changed = TRUE; }
	if (game->getLateIncomeCap()) { game->setLateIncomeCap(FALSE); changed = TRUE; }
	if (game->getTechRespawn() != 0) { game->setTechRespawn(0); changed = TRUE; }
	if (game->getSupplyPileLimit() != 0) { game->setSupplyPileLimit(0); changed = TRUE; }
	if (game->getProRules()) { game->setProRules(FALSE); changed = TRUE; }
	if (game->getDayNight()) { game->setDayNight(FALSE); changed = TRUE; }	// the lane runs its own light
	if (!game->getSupplyRegrow()) { game->setSupplyRegrow(TRUE); changed = TRUE; }
	if (game->getExtremeAI()) { game->setExtremeAI(FALSE); changed = TRUE; }	// the lane pays its own income
	if (game->getFearlessAI()) { game->setFearlessAI(FALSE); changed = TRUE; }	// and the director drives its waves
	if (!game->getAutoTunneling()) { game->setAutoTunneling(TRUE); changed = TRUE; }
	if (!game->getUnitRepeat()) { game->setUnitRepeat(TRUE); changed = TRUE; }
	if (game->getCaptain()) { game->setCaptain(FALSE); changed = TRUE; }	// every seat buys its own plots
	if (game->getSmallMap()) { game->setSmallMap(FALSE); changed = TRUE; }	// the lane is the map
	// the speed is the host's pick on the lobby's own chip, 1.0x when the room opens (the owner, 2026-11-23);
	// the director's clock is game time, so every speed plays the same match
	return changed;
}

// Apocalypse ---------------------------------------------------------------------------------

/// a fresh map of a mode's generator style for `players`, staged and set as the room's map
static Bool stageModeMap(GameInfo *game, const char *style, Int players, const char *logTag)
{
	static UnsignedInt theModeRolls = 0;
	RandomMapSettings settings;
	// the client choosing a map, as for Direct Strike: the replay rebuilds it from the name
	settings.m_seed = (Int)((Clock_Milliseconds() + 7919u * ++theModeRolls) & 0x7fffffff);
	settings.m_style = RandomMapGenerator::styleNamed(style);
	settings.m_numPlayers = players;
	AsciiString map;
	if (!stageRandomMap(settings, map))
		return FALSE;
	map.toLower();
	TheMapCache->updateCache();
	const MapMetaData *md = TheMapCache->findMap(map);
	if (md == NULL)
		return FALSE;
	game->setMap(map);
	game->setMapCRC(md->m_CRC);
	game->setMapSize(md->m_filesize);
	game->getSlot(0)->setMapAvailability(TRUE);
	DEBUG_LOG(("%s: seed %d, map '%s'\n", logTag, settings.m_seed, map.str()));
	return TRUE;
}

Bool SetApocalypseMap(GameInfo *game, Bool allSeats)
{
	// a network room opens on four starts so adjustSlotsForMap leaves four seats open; Start makes it again
	// for the seats taken (FitRandomMapToRoom)
	return stageModeMap(game, "apocalypse", allSeats ? (Int)APOCALYPSE_SEATS : min((Int)APOCALYPSE_SEATS, roomRandomMapPlayers(game)), "Apocalypse");
}

/// the humans seated to play, observers not counted
static Int roomHumans(const GameInfo *game)
{
	Int humans = 0;
	for (Int i = 0; i < MAX_SLOTS; ++i)
		if (game->getConstSlot(i) != NULL && game->getConstSlot(i)->isHuman() && game->getConstSlot(i)->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER)
			++humans;
	return humans;
}

/** The seats of a mode for people alone (the owner, 2026-11-28 for Art of Defense): a computer's opens, and past the
	mode's own they are an observer's, or closed where nobody may watch. */
static Bool fitHumanSeats(GameInfo *game, Int seats)
{
	Bool changed = FALSE;
	const Bool isWatched = RoomMayBeWatched(game);
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		GameSlot *slot = game->getSlot(i);
		if (slot->isHuman())
			continue;
		const SlotState fit = isWatched ? SLOT_OPEN : (SlotState)ApocalypseSeatState(i, seats, slot->getState());
		if (slot->getState() == fit)
			continue;
		slot->setState(fit);
		changed = TRUE;
	}
	return (isWatched && fitPlaySeats(game, seats)) || changed;
}

Bool SetAodMap(GameInfo *game, Bool allSeats)
{
	// six starts open six seats in a network room; the room makes it again for the humans seated (FitRandomMapToRoom)
	return stageModeMap(game, "aod", allSeats ? (Int)AOD_SEATS : max(1, min((Int)AOD_SEATS, roomHumans(game))), "Art of Defense");
}

Bool FitAodRoom(GameInfo *game, Int seats)
{
	Bool changed = fitHumanSeats(game, seats);
	Int nextStart = 0;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		GameSlot *slot = game->getSlot(i);
		if (slot == NULL)
			continue;
		/* The seats stand on starts 1..n in seat order.  Lane n is start n's (AodDirector::seatOfLane) and the map
			 has one start more, the waves': a seat left to the random draw stood there half the time, and its lane
			 paid nobody, neither the start money's stipends nor its kills. */
		const Bool seated = slot->isOccupied() && slot->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER;
		const Int start = seated ? nextStart++ : -1;
		if (slot->getStartPos() != start)
		{
			slot->setStartPos(start);
			changed = TRUE;
		}
		/* Every seat is one team at full health (the owner, 2026-11-29: "zaten herkes takım olacak"): the room shows no
			 team or handicap box, so a saved slot list, a joiner's pick or an old options string carries none in. */
		if (seated && slot->getTeamNumber() != AOD_ROOM_TEAM)
		{
			slot->setTeamNumber(AOD_ROOM_TEAM);
			changed = TRUE;
		}
		if (seated && slot->getHandicap() != HANDICAP_FULL)
		{
			slot->setHandicap(HANDICAP_FULL);
			changed = TRUE;
		}
	}
	/* The rules the room hides (FitLobbyRoomMap) go to their plain values: the waves come on the director's clock,
		 the map has no piles or tech, the seed picks the hour, and the director pays its own start money.  The
		 starting cash is left alone; the director takes it back at the first frame. */
	if (game->getSuperweaponRestriction() != 0) { game->setSuperweaponRestriction(0); changed = TRUE; }
	if (game->getIncomeSharing() != INCOME_SHARING_OFF) { game->setIncomeSharing(INCOME_SHARING_OFF); changed = TRUE; }
	if (game->getLateIncomeCap()) { game->setLateIncomeCap(FALSE); changed = TRUE; }
	if (game->getPeaceTime() != 0) { game->setPeaceTime(0); changed = TRUE; }
	if (game->getSupplyPileLimit() != 0) { game->setSupplyPileLimit(0); changed = TRUE; }
	if (game->getTechRespawn() != 0) { game->setTechRespawn(0); changed = TRUE; }
	if (game->getUnitLimit() != 0) { game->setUnitLimit(0); changed = TRUE; }
	if (game->getProRules()) { game->setProRules(FALSE); changed = TRUE; }
	if (game->getDayNight()) { game->setDayNight(FALSE); changed = TRUE; }
	if (!game->getSupplyRegrow()) { game->setSupplyRegrow(TRUE); changed = TRUE; }
	if (game->getExtremeAI()) { game->setExtremeAI(FALSE); changed = TRUE; }
	if (game->getFearlessAI()) { game->setFearlessAI(FALSE); changed = TRUE; }
	if (game->getCaptain()) { game->setCaptain(FALSE); changed = TRUE; }
	if (game->getSmallMap()) { game->setSmallMap(FALSE); changed = TRUE; }
	if (!game->getAutoTunneling()) { game->setAutoTunneling(TRUE); changed = TRUE; }
	if (!game->getUnitRepeat()) { game->setUnitRepeat(TRUE); changed = TRUE; }
	return changed;
}

// King of the Hill ---------------------------------------------------------------------------

Bool SetKothMap(GameInfo *game, Bool allSeats)
{
	// eight starts open eight seats in a network room; the room makes it again for the seats taken (FitRandomMapToRoom)
	return stageModeMap(game, "koth", allSeats ? (Int)MAX_SLOTS : roomRandomMapPlayers(game), "King of the Hill");
}

Bool FitKothRoom(GameInfo *game)
{
	/* The room shows game speed, cash, the two hill rules, superweapons, income sharing, the unit limit and Extreme
		 AI (placeKothRules); the rest it hides go plain: no peace, no pile or tech rule, no Pro Rules, no day and
		 night, piles that regrow, no captain, no Nomad start and no Fearless AI, whose push ignores the hill.  Teams
		 and seats are any room's. */
	Bool changed = FALSE;
	if (game->getLateIncomeCap()) { game->setLateIncomeCap(FALSE); changed = TRUE; }
	if (game->getPeaceTime() != 0) { game->setPeaceTime(0); changed = TRUE; }
	if (game->getSupplyPileLimit() != 0) { game->setSupplyPileLimit(0); changed = TRUE; }
	if (game->getTechRespawn() != 0) { game->setTechRespawn(0); changed = TRUE; }
	if (game->getProRules()) { game->setProRules(FALSE); changed = TRUE; }
	if (game->getDayNight()) { game->setDayNight(FALSE); changed = TRUE; }
	if (!game->getSupplyRegrow()) { game->setSupplyRegrow(TRUE); changed = TRUE; }
	if (game->getFearlessAI()) { game->setFearlessAI(FALSE); changed = TRUE; }
	if (game->getCaptain()) { game->setCaptain(FALSE); changed = TRUE; }
	if (game->getSmallMap()) { game->setSmallMap(FALSE); changed = TRUE; }
	const Int target = Koth_clampTarget(game->getKothTarget()), minutes = Koth_clampMinutes(game->getKothMinutes());
	if (game->getKothTarget() != target) { game->setKothTarget(target); changed = TRUE; }
	if (game->getKothMinutes() != minutes) { game->setKothMinutes(minutes); changed = TRUE; }
	return changed;
}

Bool FitDeathmatchRoom(GameInfo *game)
{
	if (game == NULL || game->getDeathmatchTarget() <= 0)
		return FALSE;
	// the same rules as the hill room's, which shows the same rows (placeKothRules); the map stays the host's pick
	Bool changed = FALSE;
	if (game->getLateIncomeCap()) { game->setLateIncomeCap(FALSE); changed = TRUE; }
	if (game->getPeaceTime() != 0) { game->setPeaceTime(0); changed = TRUE; }
	if (game->getSupplyPileLimit() != 0) { game->setSupplyPileLimit(0); changed = TRUE; }
	if (game->getTechRespawn() != 0) { game->setTechRespawn(0); changed = TRUE; }
	if (game->getProRules()) { game->setProRules(FALSE); changed = TRUE; }
	if (game->getDayNight()) { game->setDayNight(FALSE); changed = TRUE; }
	if (!game->getSupplyRegrow()) { game->setSupplyRegrow(TRUE); changed = TRUE; }
	if (game->getFearlessAI()) { game->setFearlessAI(FALSE); changed = TRUE; }
	if (game->getCaptain()) { game->setCaptain(FALSE); changed = TRUE; }
	if (game->getSmallMap()) { game->setSmallMap(FALSE); changed = TRUE; }
	const Int target = Deathmatch_clampTarget(game->getDeathmatchTarget()), minutes = Deathmatch_clampMinutes(game->getDeathmatchMinutes());
	if (game->getDeathmatchTarget() != target) { game->setDeathmatchTarget(target); changed = TRUE; }
	if (game->getDeathmatchMinutes() != minutes) { game->setDeathmatchMinutes(minutes); changed = TRUE; }
	return changed;
}

Int ApocalypseSeatState(Int seat, Int seats, Int state)
{
	/* No computer in Apocalypse (the owner, 2026-11-27: solo alone, co-op for up to four players).  A
		 computer seat, a saved slot list's or the room's default one, opens for a player within the room's
		 seats; past them every seat but a human's closes (the map has four starts; a human is never thrown
		 out). */
	if (state == SLOT_PLAYER)
		return state;
	if (seat >= seats)
		return SLOT_CLOSED;
	return IsAISlotState((SlotState)state) ? (Int)SLOT_OPEN : state;
}

Bool FitApocalypseRoom(GameInfo *game, Int seats)
{
	Bool changed = fitHumanSeats(game, seats);
	Int nextStart = 0;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		GameSlot *slot = game->getSlot(i);
		if (slot == NULL)
			continue;
		/* The seats stand on starts 1, 2, 3 in seat order.  The day waves rotate over as many fronts as
			 there are seats and the first front faces start 1, so a player alone on start 2 watched them
			 walk into an empty lobe. */
		const Bool seated = slot->isOccupied() && slot->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER;
		const Int start = seated ? nextStart++ : -1;
		if (slot->getStartPos() != start)
		{
			slot->setStartPos(start);
			changed = TRUE;
		}
	}
	// every seat holds out together (the director allies them), so the rules that set players apart go
	if (game->getLateIncomeCap()) { game->setLateIncomeCap(FALSE); changed = TRUE; }
	if (game->getUnitLimit() != 0) { game->setUnitLimit(0); changed = TRUE; }
	if (game->getPeaceTime() != 0) { game->setPeaceTime(0); changed = TRUE; }
	if (game->getTechRespawn() != 0) { game->setTechRespawn(0); changed = TRUE; }
	if (game->getSupplyPileLimit() != 0) { game->setSupplyPileLimit(0); changed = TRUE; }
	if (game->getProRules()) { game->setProRules(FALSE); changed = TRUE; }
	if (game->getDayNight()) { game->setDayNight(FALSE); changed = TRUE; }	// the mode runs its own day and night
	if (!game->getSupplyRegrow()) { game->setSupplyRegrow(TRUE); changed = TRUE; }
	if (game->getExtremeAI()) { game->setExtremeAI(FALSE); changed = TRUE; }
	if (game->getFearlessAI()) { game->setFearlessAI(FALSE); changed = TRUE; }
	if (game->getCaptain()) { game->setCaptain(FALSE); changed = TRUE; }
	if (game->getSmallMap()) { game->setSmallMap(FALSE); changed = TRUE; }
	if (!game->getAutoTunneling()) { game->setAutoTunneling(TRUE); changed = TRUE; }
	if (!game->getUnitRepeat()) { game->setUnitRepeat(TRUE); changed = TRUE; }
	return changed;
}

Int ApocalypseNightFallsAt(Int night)
{
	// the phases run day, dusk, night, dawn from the start (Apocalypse_phaseAt)
	const Int cycle = APOCALYPSE_DAY_SECONDS + APOCALYPSE_DUSK_SECONDS + APOCALYPSE_NIGHT_SECONDS + APOCALYPSE_DAWN_SECONDS;
	return APOCALYPSE_DAY_SECONDS + APOCALYPSE_DUSK_SECONDS + max(0, night - 1) * cycle;
}

Int ApocalypseWallSeconds(Int gameSeconds, Int speedPercent)
{
	return speedPercent > 0 ? (gameSeconds * 100 + speedPercent / 2) / speedPercent : gameSeconds;
}

Int ApocalypseNewKindsOfNight(Int night, Int kinds[], Int most)
{
	Int count = 0;
	for (Int k = 0; k < Apocalypse_kindCount(); ++k)
	{
		const ApocalypseKind &kind = Apocalypse_kind(k);
		Bool rolled = FALSE;
		for (Int phase = 0; phase < APOCALYPSE_PHASES; ++phase)
			rolled = rolled || kind.weight[phase] > 0;
		if (!rolled || (kind.flags & APOCALYPSE_KIND_BOSS) || kind.firstNight != night)
			continue;
		if (count < most)
			kinds[count] = k;
		++count;
	}
	return count;
}

void ApocalypsePlanRoom(Int count, Int mostShown, LobbyRoomPlan &plan, Int seats)
{
	count = max(0, min(min(count, seats), mostShown));
	const LobbyRoomItem head = { TRUE, LOBBY_GROUP_ALONE, -1, count, 0, LOBBY_ROW_HEAD };
	plan.items[0] = head;
	plan.itemCount = 1;
	for (Int i = 0; i < count; ++i)
	{
		const LobbyRoomItem row = { FALSE, LOBBY_GROUP_ALONE, i, 1, LOBBY_ROW_HEAD + i * LOBBY_ROW_SEAT, LOBBY_ROW_SEAT };
		plan.items[plan.itemCount++] = row;
		plan.order[i] = i;
	}
	plan.orderCount = count;
	plan.scroll = plan.maxScroll = 0;
	plan.above = plan.below = 0;
}

UnicodeString ModeNameWithVersion(const char *nameKey, const char *versionKey)
{
	UnicodeString name = TheGameText->fetch(nameKey);
	Bool exists = FALSE;
	const UnicodeString version = TheGameText->fetch(versionKey, &exists);
	if (exists && !version.isEmpty())
	{
		name.concat(u" ");
		name.concat(version);
	}
	return name;
}

Int TheHostGameMode = HOST_MODE_CLASSIC;

CoopPick TheCoopPick = { 0, AsciiString(), 0, 0, -1 };
CoopContinue TheCoopContinue = { FALSE, AsciiString(), 0 };

Bool CoopContinueLive(void)
{
	if (TheCoopContinue.until != 0 && Clock_Milliseconds() > TheCoopContinue.until)
		TheCoopContinue.until = 0;
	return TheCoopContinue.until != 0;
}

Bool IsCoopContinueInvite(const AsciiString &mode, const AsciiString &nick)
{
	return !TheCoopContinue.host && mode == "coop" && !TheCoopContinue.hostNick.isEmpty()
		&& OnlineIsSameNick(nick, TheCoopContinue.hostNick) && CoopContinueLive();
}

UnicodeString CoopMissionLabel(Int kind, const AsciiString &campaign, Int mission, Int difficulty, Int general)
{
	UnicodeString who;
	const Int mod = CampaignManager::modOf(campaign);
	Campaign *c = TheCampaignManager ? TheCampaignManager->findCampaign(campaign) : NULL;
	if (kind == GameInfo::COOP_KIND_CHALLENGE && TheChallengeGenerals && general >= 0 && general < NUM_GENERALS)
		who = TheGameText->fetch(TheChallengeGenerals->getGeneralsOf(mod)[general].getBioName());
	else if (mod >= 0 && c)
		who = modCampaignFullName(c);
	else
	{
		// the side as the main menu's rail names it; an original Generals campaign says so first
		const AsciiString side = c ? c->getSide() : campaign;
		who = TheGameText->fetch(side.compareNoCase("China") == 0 ? "GUI:CHINA_Caps" : side.compareNoCase("GLA") == 0 ? "GUI:GLA" : "GUI:USA");
		if (campaign.startsWithNoCase("GEN_"))
		{
			UnicodeString both = TheGameText->fetch("GUI:CampaignGenerals");
			both.concat(u" ");
			both.concat(who);
			who = both;
		}
	}
	static const char *const levels[] = { "GUI:AodLevelEasy", "GUI:AodLevelMedium", "GUI:AodLevelHard" };
	UnicodeString label;
	label.format(u"%s %d, %s", who.str(), mission + 1, TheGameText->fetch(levels[max(0, min(2, difficulty))]).str());
	return label;
}

void HideLobbySeatRowsFrom(GameWindow *parent, const char *layoutFilename, Int firstHiddenRow)
{
	// every window a layout gives a seat row, by the row's number
	static const char *const names[] = { "ComboBoxPlayer", "ComboBoxAIPersona", "ComboBoxPlayerTemplate",
		"ComboBoxColor", "ComboBoxTeam", "ComboBoxHandicap", "SeatCard", "SeatBar", "SeatSwatch", "SeatTeam", "ButtonAccept" };
	for (Int row = max(0, firstHiddenRow); row < MAX_SLOTS; ++row)
	{
		if (findSeatWindow(parent, layoutFilename, "ComboBoxColor", row) == NULL)
			break;	// past the layout's rows
		for (Int n = 0; n < (Int)ARRAY_SIZE(names); ++n)
			if (GameWindow *window = findSeatWindow(parent, layoutFilename, names[n], row))
				if (!window->winIsHidden())
					window->winHide(TRUE);
	}
	// the chat is a tab in the right column now, so nothing under the seats grows
}

Bool IsApocalypseMap(const AsciiString &map)
{
	const char *path = map.str();
	const char *leaf = path;
	for (const char *c = path; *c; ++c)
		if (*c == '\\' || *c == '/')
			leaf = c + 1;
	// the generator's own name only: a template map's tail is its shipped map's folder, which could say anything
	if (!AsciiString(leaf).startsWithNoCase("rmg_v"))
		return FALSE;
	Int version = 0, seed = 0, players = 0, cells = 0, rest = -1;
	if (sscanf(leaf + 5, "%d_%d_%dp_%dc_%n", &version, &seed, &players, &cells, &rest) != 4 || rest < 0)
		return FALSE;
	const AsciiString tail(leaf + 5 + rest);
	return tail.compareNoCase("apocalypse") == 0 || tail.compareNoCase("apocalypse.map") == 0;
}

const char *AodLevelNameKey(Int level)
{
	static const char *const names[AOD_LEVEL_COUNT] = { "GUI:AodLevelEasy", "GUI:AodLevelMedium", "GUI:AodLevelHard",
		"GUI:AodLevelBrutal", "GUI:AodLevelVicious", "GUI:AodLevelSavage", "GUI:AodLevelInsane" };
	return names[Aod_clampLevel(level)];
}

Bool IsAodMap(const AsciiString &map)
{
	const char *path = map.str();
	const char *leaf = path;
	for (const char *c = path; *c; ++c)
		if (*c == '\\' || *c == '/')
			leaf = c + 1;
	if (!AsciiString(leaf).startsWithNoCase("rmg_v"))
		return FALSE;
	Int version = 0, seed = 0, players = 0, cells = 0, rest = -1;
	if (sscanf(leaf + 5, "%d_%d_%dp_%dc_%n", &version, &seed, &players, &cells, &rest) != 4 || rest < 0)
		return FALSE;
	const AsciiString tail(leaf + 5 + rest);
	return tail.compareNoCase("aod") == 0 || tail.compareNoCase("aod.map") == 0;
}

Bool IsKothMap(const AsciiString &map)
{
	const char *path = map.str();
	const char *leaf = path;
	for (const char *c = path; *c; ++c)
		if (*c == '\\' || *c == '/')
			leaf = c + 1;
	if (!AsciiString(leaf).startsWithNoCase("rmg_v"))
		return FALSE;
	Int version = 0, seed = 0, players = 0, cells = 0, rest = -1;
	if (sscanf(leaf + 5, "%d_%d_%dp_%dc_%n", &version, &seed, &players, &cells, &rest) != 4 || rest < 0)
		return FALSE;
	const AsciiString tail(leaf + 5 + rest);
	return tail.compareNoCase("koth") == 0 || tail.compareNoCase("koth.map") == 0;
}

/// what AskGameMode's box answers with; GameModeBoxSystem deletes it with the box
struct GameModeBoxData
{
	void (*answer)(Int mode);
};

// GameModeBox.wnd's system callback (FunctionLexicon): a mode button answers and closes the box, Cancel closes it
WindowMsgHandledType GameModeBoxSystem(GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
{
	switch (msg)
	{
		case GWM_DESTROY:
			delete (GameModeBoxData *)window->winGetUserData();
			window->winSetUserData(NULL);
			break;
		case GWM_INPUT_FOCUS:
			if (mData1 == TRUE)
				*(Bool *)mData2 = TRUE;
			break;
		case GBM_SELECTED:
		{
			const Int controlID = ((GameWindow *)mData1)->winGetWindowId();
			static const NameKeyType classicID = NAMEKEY("GameModeBox.wnd:ButtonClassic");
			static const NameKeyType directStrikeID = NAMEKEY("GameModeBox.wnd:ButtonDirectStrike");
			static const NameKeyType apocalypseID = NAMEKEY("GameModeBox.wnd:ButtonApocalypse");
			static const NameKeyType aodID = NAMEKEY("GameModeBox.wnd:ButtonAod");
			static const NameKeyType oneFlagID = NAMEKEY("GameModeBox.wnd:ButtonOneFlag");
			static const NameKeyType nomadID = NAMEKEY("GameModeBox.wnd:ButtonNomad");
			static const NameKeyType kothID = NAMEKEY("GameModeBox.wnd:ButtonKoth");
			static const NameKeyType deathmatchID = NAMEKEY("GameModeBox.wnd:ButtonDeathmatch");
			static const NameKeyType cancelID = NAMEKEY("GameModeBox.wnd:ButtonCancel");
			const Int mode = controlID == classicID ? HOST_MODE_CLASSIC : controlID == directStrikeID ? HOST_MODE_DIRECT_STRIKE
				: controlID == apocalypseID ? HOST_MODE_APOCALYPSE : controlID == aodID ? HOST_MODE_AOD
				: controlID == oneFlagID ? HOST_MODE_ONE_FLAG : controlID == nomadID ? HOST_MODE_NOMAD
				: controlID == kothID ? HOST_MODE_KOTH : controlID == deathmatchID ? HOST_MODE_DEATHMATCH : -1;
			if (mode < 0 && controlID != cancelID)
				return MSG_IGNORED;
			GameModeBoxData *data = (GameModeBoxData *)window->winGetUserData();
			void (*answer)(Int) = data ? data->answer : NULL;
			// the box goes first: an answer opens the next screen or a popup over where it stood
			TheWindowManager->winDestroy(window);
			if (answer && mode >= 0)
				answer(mode);
			break;
		}
		default:
			return MSG_IGNORED;
	}
	return MSG_HANDLED;
}

/* The mode question's face, a box in the menu language (README-classic-room.md, "The box pattern";
	 mode.py draws it).  GameModeBox.wnd (Tools/gamemode_layout.py) brings the windows: the modal root,
	 its panel, and four buttons whose clicks GameModeBoxSystem answers.  Nothing of EA's message box is
	 drawn: the panel is the box (frame A on its glass, the title with its question after it, the lit
	 rule), the mode buttons are cards 340 by 300 in rows of three, a short last row centred (40 over Cancel) with the mode's painting (a drawn emblem without it), the name and its version
	 tag, a line and the seats, the default one lit as Enter's key, and Cancel is a key at the foot's
	 right with the hint at its left.  Every number is at 1080 on the menu board. */
namespace
{
	enum
	{
		// rows of three full-size cards: six in two rows, the Mods buttons' five as three over two
		PICKER_CARD_W = 340, PICKER_CARD_H = 300, PICKER_GAP = 24, PICKER_PAD = 32, PICKER_CARDS_TOP = 106,
		PICKER_INSET = 14, PICKER_PICTURE_H = 176, PICKER_KEY_W = 220, PICKER_KEY_H = 48,
		PICKER_FOOT = 108, PICKER_COLUMNS = 3,
		// past six cards a third row would not fit 1080: rows of four, narrower so they still fit 4:3 (1440)
		PICKER_WIDE_CARDS = 6, PICKER_WIDE_COLUMNS = 4, PICKER_WIDE_CARD_W = 316,
	};
	Int pickerPerRow(Int cards) { return cards > PICKER_WIDE_CARDS ? PICKER_WIDE_COLUMNS : PICKER_COLUMNS; }
	Int pickerCardW(Int cards) { return cards > PICKER_WIDE_CARDS ? PICKER_WIDE_CARD_W : PICKER_CARD_W; }
	Int pickerColumns(Int cards) { return min(pickerPerRow(cards), cards); }
	Int pickerRows(Int cards) { return (cards + pickerPerRow(cards) - 1) / pickerPerRow(cards); }
	/// the box round `cards` cards in rows of three (four past six)
	Int pickerPanelW(Int cards) { return 2 * PICKER_PAD + pickerColumns(cards) * pickerCardW(cards) + (pickerColumns(cards) - 1) * PICKER_GAP; }
	Int pickerPanelH(Int cards) { return PICKER_CARDS_TOP + pickerRows(cards) * (PICKER_CARD_H + PICKER_GAP) - PICKER_GAP + PICKER_FOOT; }
	/// card k's column offset in its row, a short last row centred under the full ones (in card steps times two)
	Int pickerHalfSteps(Int k, Int cards)
	{
		const Int perRow = pickerPerRow(cards);
		const Int row = k / perRow, inRow = min(perRow, cards - row * perRow);
		return 2 * (k % perRow) + (pickerColumns(cards) - inRow);
	}
	Bool thePickerModsOnly = TRUE;		///< the box up now is the Mods buttons' (no Classic card)
	Bool thePickerSolo = FALSE;				///< Solo Play's words
	/// `picture` is the card's painting (ReforgedModeArt.ini); the drawn emblem stands in when it is missing.
	/// `kind` is the game server's word for the mode (game.kind)
	struct PickerCard { const char *button, *nameKey, *lineKey, *seatsKey, *soloKey, *picture, *kind; Int mode; };
	const PickerCard thePickerCards[] =
	{
		{ "GameModeBox.wnd:ButtonClassic", "GUI:GameModeClassic", "GUI:GameModeClassicFact", "GUI:GameModeClassicSeats", "GUI:GameModeClassicSolo", "ReforgedModeClassic", "classic", HOST_MODE_CLASSIC },
		{ "GameModeBox.wnd:ButtonDirectStrike", "GUI:GameModeDirectStrike", "GUI:GameModeDirectStrikeFact", "GUI:GameModeDirectStrikeSeats", "GUI:GameModeDirectStrikeSolo", "ReforgedModeDirectStrike", "directstrike", HOST_MODE_DIRECT_STRIKE },
		{ "GameModeBox.wnd:ButtonApocalypse", "GUI:GameModeApocalypse", "GUI:GameModeApocalypseFact", "GUI:GameModeApocalypseSeats", "GUI:GameModeApocalypseSolo", "ReforgedModeApocalypse", "apocalypse", HOST_MODE_APOCALYPSE },
		{ "GameModeBox.wnd:ButtonAod", "GUI:GameModeAod", "GUI:GameModeAodFact", "GUI:GameModeAodSeats", "GUI:GameModeAodSolo", "ReforgedModeAod", "aod", HOST_MODE_AOD },
		{ "GameModeBox.wnd:ButtonKoth", "GUI:GameModeKoth", "GUI:GameModeKothFact", "GUI:GameModeKothSeats", "GUI:GameModeKothSolo", "ReforgedModeKoth", "koth", HOST_MODE_KOTH },
		{ "GameModeBox.wnd:ButtonDeathmatch", "GUI:GameModeDeathmatch", "GUI:GameModeDeathmatchFact", "GUI:GameModeKothSeats", "GUI:GameModeKothSolo", "ReforgedModeDeathmatch", "deathmatch", HOST_MODE_DEATHMATCH },
		// humans only, so never asked for Solo Play: its solo words are its seats'
		{ "GameModeBox.wnd:ButtonOneFlag", "GUI:GameModeOneFlag", "GUI:GameModeOneFlagFact", "GUI:GameModeOneFlagSeats", "GUI:GameModeOneFlagSeats", "ReforgedModeOneFlag", "oneflag", HOST_MODE_ONE_FLAG },
		// computers cannot start without a base, so humans only as well
		{ "GameModeBox.wnd:ButtonNomad", "GUI:GameModeNomad", "GUI:GameModeNomadFact", "GUI:GameModeNomadSeats", "GUI:GameModeNomadSeats", "ReforgedModeNomad", "nomad", HOST_MODE_NOMAD },
	};
	/// online, the hill and the kill count only on a server whose welcome said koth:1
	Bool serverHosts(const PickerCard &card)
	{
		return OnlineKothAvailable() || (card.mode != HOST_MODE_KOTH && card.mode != HOST_MODE_DEATHMATCH);
	}
	enum { PICKER_CARD_COUNT = ARRAY_SIZE(thePickerCards) };
	/// the card Enter picks: Classic, or Direct Strike when the box has no Classic card
	Int pickerLitMode(void) { return thePickerModsOnly ? HOST_MODE_DIRECT_STRIKE : HOST_MODE_CLASSIC; }
	enum { PICKER_TEXTS = 3 + 4 * PICKER_CARD_COUNT + 1 };	// title, question, hint; four a card; Cancel last
	DisplayString *thePickerTexts[PICKER_TEXTS];
	DisplayString *pickerText(Int key, const UnicodeString &text, GameFont *font)
	{
		DisplayString *&s = thePickerTexts[key];
		if (s == NULL)
			s = TheDisplayStringManager->newDisplayString();
		if (s->getFont() != font)
			s->setFont(font);
		if (s->getText().compare(text) != 0)
			s->setText(text);
		return s;
	}
	/// words centred on x and y, or from x when left; their width
	Int pickerDraw(Int key, const UnicodeString &text, GameFont *font, Int x, Int y, Color color, Bool left = FALSE)
	{
		DisplayString *s = pickerText(key, text, font);
		Int w, h;
		s->getSize(&w, &h);
		s->draw(left ? x : x - w / 2, y - h / 2, color, GameMakeColor(0, 0, 0, 160));
		return w;
	}

	Real pickerScale(void)
	{
		return TheDisplay ? UIStyle::boardFit(TheDisplay->getWidth(), TheDisplay->getHeight()).scale : 1.0f;
	}
	Int px(Int v1080)
	{
		return REAL_TO_INT(v1080 * pickerScale() + 0.5f);
	}
	DirectStrikeHudBox screenBox(GameWindow *window)
	{
		DirectStrikeHudBox b;
		window->winGetScreenPosition(&b.x, &b.y);
		window->winGetSize(&b.w, &b.h);
		return b;
	}
	DirectStrikeHudBox inset(const DirectStrikeHudBox &b, Int by)
	{
		DirectStrikeHudBox r = { b.x + by, b.y + by, b.w - 2 * by, b.h - 2 * by };
		return r;
	}
	void fill(Int x, Int y, Int w, Int h, Color color)
	{
		TheDisplay->drawFillRect(x, y, w, h, color);
	}

	/// a picture of the mode from flat shapes: four bases round a field, a lane between two forts, a walled basin in red fog
	void drawModeEmblem(Int mode, const DirectStrikeHudBox &b)
	{
		const Color blue = GameMakeColor(70, 120, 220, 255), red = GameMakeColor(210, 60, 50, 255);
		const Color green = GameMakeColor(80, 170, 80, 255), gold = GameMakeColor(230, 190, 60, 255);
		const Int u = max(1, min(b.w, b.h) / 12);
		const Int cx = b.x + b.w / 2, cy = b.y + b.h / 2;
		if (mode == HOST_MODE_DIRECT_STRIKE)
		{
			fill(b.x, b.y, b.w, b.h, GameMakeColor(18, 38, 64, 255));					// sea
			fill(b.x + u, cy - 2 * u, b.w - 2 * u, 4 * u, GameMakeColor(92, 104, 70, 255));	// the island's lane
			fill(b.x + 2 * u, cy - 2 * u, 3 * u, 4 * u, blue);							// the two fortresses
			fill(b.x + b.w - 5 * u, cy - 2 * u, 3 * u, 4 * u, red);
			for (Int i = 0; i < 3; ++i)																	// a wave down each side
			{
				fill(cx - (4 - i) * u * 3 / 2, cy - u / 2, u, u, blue);
				fill(cx + (2 + i) * u * 3 / 2 - u, cy - u / 2, u, u, red);
			}
		}
		else if (mode == HOST_MODE_APOCALYPSE)
		{
			fill(b.x, b.y, b.w, b.h, GameMakeColor(96, 20, 18, 255));					// the red fog
			const Int r = min(b.w, b.h) / 3;
			fill(cx - r, cy - r, 2 * r, 2 * r, GameMakeColor(58, 54, 48, 255));		// the walled basin
			TheDisplay->drawOpenRect(cx - r, cy - r, 2 * r, 2 * r, (Real)max(2, u / 2), GameMakeColor(28, 24, 22, 255));
			const Int s = max(2, u);
			fill(cx - u - s / 2, cy - u - s / 2, s, s, blue);							// four seats together
			fill(cx + u - s / 2, cy - u - s / 2, s, s, gold);
			fill(cx - u - s / 2, cy + u - s / 2, s, s, green);
			fill(cx + u - s / 2, cy + u - s / 2, s, s, GameMakeColor(200, 200, 200, 255));
			for (Int i = 0; i < 6; ++i)																	// the dead at the edge
			{
				const Int ex = b.x + u + (i % 3) * (b.w - 3 * u) / 2, ey = i < 3 ? b.y + u : b.y + b.h - 2 * u;
				fill(ex, ey, s, s, GameMakeColor(30, 6, 6, 255));
			}
		}
		else if (mode == HOST_MODE_AOD)
		{
			fill(b.x, b.y, b.w, b.h, GameMakeColor(78, 84, 60, 255));					// the high ground
			const Color trench = GameMakeColor(36, 32, 26, 255);
			const Int lane = max(2, u * 3 / 2);
			for (Int i = 0; i < 4; ++i)																	// a switchback trench, edge to edge
			{
				const Int y = b.y + 2 * u + i * (b.h - 5 * u) / 3;
				fill(b.x + (i == 0 ? 0 : 2 * u), y, b.w - (i == 0 || i == 3 ? 2 * u : 4 * u), lane, trench);
				if (i < 3)
					fill(i % 2 == 0 ? b.x + b.w - 2 * u - lane : b.x + 2 * u, y, lane, (b.h - 5 * u) / 3 + lane, trench);
			}
			const Int s = max(2, u);
			for (Int i = 0; i < 3; ++i)																	// guns on the rims, a wave in the lane
			{
				fill(b.x + 4 * u + i * (b.w - 8 * u) / 2, b.y + 2 * u + (b.h - 5 * u) / 6 + lane / 2 - s / 2, s, s, blue);
				fill(b.x + 5 * u + i * 2 * s, b.y + 2 * u + (b.h - 5 * u) / 3 + lane / 2 - s / 2, s, s, red);
			}
		}
		else if (mode == HOST_MODE_ONE_FLAG)
		{
			fill(b.x, b.y, b.w, b.h, GameMakeColor(52, 60, 44, 255));					// open ground
			const Int pole = max(1, u / 3);
			const Int s = max(2, u);
			const Color sides[2] = { blue, red };
			for (Int side = 0; side < 2; ++side)
			{
				// a flag a side, two commanders under it
				const Int x = side == 0 ? b.x + 3 * u : b.x + b.w - 6 * u;
				fill(x, b.y + 2 * u, pole, b.h - 5 * u, GameMakeColor(200, 200, 200, 255));
				fill(x + pole, b.y + 2 * u, 3 * u, 2 * u, sides[side]);
				fill(x - s, b.y + b.h - 2 * u - s, s, s, sides[side]);
				fill(x + 2 * s, b.y + b.h - 2 * u - s, s, s, sides[side]);
			}
		}
		else if (mode == HOST_MODE_NOMAD)
		{
			fill(b.x, b.y, b.w, b.h, GameMakeColor(120, 100, 66, 255));				// bare desert
			const Color oil = GameMakeColor(24, 20, 16, 255);
			const Int s = max(2, u);
			const Color sides[2] = { blue, red };
			for (Int side = 0; side < 2; ++side)
			{
				// a lone builder a side, and the derrick it puts up beside it
				const Int x = side == 0 ? b.x + 3 * u : b.x + b.w - 5 * u;
				fill(x, cy + u, s, s, sides[side]);
				fill(x, cy - 3 * u, 2 * u, 3 * u, oil);
				fill(x + u / 2, cy - 4 * u, u, u, oil);
			}
		}
		else if (mode == HOST_MODE_KOTH)
		{
			fill(b.x, b.y, b.w, b.h, GameMakeColor(60, 72, 48, 255));					// open ground
			const Int r = min(b.w, b.h) / 3;
			fill(cx - r, cy - r, 2 * r, 2 * r, GameMakeColor(104, 96, 70, 255));		// the hill, its top lighter
			fill(cx - r / 2, cy - r / 2, r, r, GameMakeColor(150, 138, 100, 255));
			const Int s = max(2, u);
			fill(cx - s, cy - s, 2 * s, 2 * s, gold);										// the building on top
			const Color sides[4] = { blue, red, green, GameMakeColor(200, 200, 200, 255) };
			for (Int i = 0; i < 4; ++i)																	// a start at each side
				fill(i % 2 == 0 ? cx - s / 2 : (i == 1 ? b.x + u : b.x + b.w - u - s), i % 2 == 0 ? (i == 0 ? b.y + u : b.y + b.h - u - s) : cy - s / 2, s, s, sides[i]);
		}
		else if (mode == HOST_MODE_DEATHMATCH)
		{
			fill(b.x, b.y, b.w, b.h, GameMakeColor(40, 30, 30, 255));					// scorched ground
			const Color crimson = GameMakeColor(190, 46, 36, 255);
			const Int r = min(b.w, b.h) / 3, t = max(1, u / 2);
			TheDisplay->drawOpenRect(cx - r, cy - r, 2 * r, 2 * r, (Real)t, crimson);	// a sight, its ticks through the ring
			fill(cx - r - 2 * u, cy - t / 2, r, t, crimson);
			fill(cx + 2 * u, cy - t / 2, r, t, crimson);
			fill(cx - t / 2, cy - r - 2 * u, t, r, crimson);
			fill(cx - t / 2, cy + 2 * u, t, r, crimson);
			const Int s = max(2, u);
			fill(b.x + u, b.y + u, s, s, blue);												// a base in two corners
			fill(b.x + b.w - u - s, b.y + b.h - u - s, s, s, red);
		}
		else
		{
			fill(b.x, b.y, b.w, b.h, GameMakeColor(52, 60, 44, 255));					// open ground
			TheDisplay->drawLine(b.x + 3 * u, b.y + 3 * u, b.x + b.w - 3 * u, b.y + b.h - 3 * u, (Real)max(1, u / 3), GameMakeColor(120, 112, 90, 255));
			TheDisplay->drawLine(b.x + b.w - 3 * u, b.y + 3 * u, b.x + 3 * u, b.y + b.h - 3 * u, (Real)max(1, u / 3), GameMakeColor(120, 112, 90, 255));
			const Int s = 3 * u;
			fill(b.x + u, b.y + u, s, s, blue);												// four bases, a corner each
			fill(b.x + b.w - u - s, b.y + u, s, s, red);
			fill(b.x + u, b.y + b.h - u - s, s, s, green);
			fill(b.x + b.w - u - s, b.y + b.h - u - s, s, s, gold);
		}
	}

	IRegion2D windowRegion(GameWindow *window)
	{
		IRegion2D r;
		Int w, h;
		window->winGetScreenPosition(&r.lo.x, &r.lo.y);
		window->winGetSize(&w, &h);
		r.hi.x = r.lo.x + w;
		r.hi.y = r.lo.y + h;
		return r;
	}

	void drawPickerRoot(GameWindow *, WinInstanceData *)
	{
		// boxShell steps the screen back itself
	}

	void drawPickerPanel(GameWindow *window, WinInstanceData *)
	{
		const IRegion2D box = windowRegion(window);
		DisplayString *title = pickerText(0, UIStyle::capitals(TheGameText->fetch(thePickerModsOnly ? "GUI:Mods" : thePickerSolo ? "GUI:GameModeSoloTitle" : "GUI:GameModeTitle")),
			LobbyMenuFont(UIStyle::MENU_TEXT_BOX_TITLE, TRUE));
		UIStyle::boxShell(box, title, FALSE);
		// the question after the title on its line, MUTED
		Int titleW, titleH;
		title->getSize(&titleW, &titleH);
		if (!thePickerModsOnly)
			pickerDraw(1, TheGameText->fetch(thePickerSolo ? "GUI:GameModeSoloQuestion" : "GUI:GameModeBody"), LobbyMenuFont(UIStyle::MENU_TEXT_BODY),
				box.lo.x + px(PICKER_PAD) + titleW + px(18), box.lo.y + px(46), UIStyle::MUTED, TRUE);
		UIStyle::boxFootRule(box);
		pickerDraw(2, TheGameText->fetch("GUI:GameModeHint"), LobbyMenuFont(UIStyle::MENU_TEXT_HINT),
			box.lo.x + px(PICKER_PAD), box.hi.y - px(44), UIStyle::MUTED, TRUE);
	}

	void drawModePicture(const PickerCard &card, const DirectStrikeHudBox &picture)
	{
		const Bool allowArt = TheGlobalData == NULL || !TheGlobalData->m_disableAIContent;
		if (const Image *painting = allowArt && TheMappedImageCollection ? TheMappedImageCollection->findImageByName(card.picture) : NULL)
			UIStyle::coverImage(painting, picture.x, picture.y, picture.w, picture.h);
		else
			drawModeEmblem(card.mode, picture);
	}

	void drawPickerCard(GameWindow *window, WinInstanceData *instData)
	{
		const PickerCard *card = NULL;
		Int index = 0;
		for (Int i = 0; i < (Int)ARRAY_SIZE(thePickerCards); ++i)
			if (window->winGetWindowId() == NAMEKEY(thePickerCards[i].button))
			{
				card = &thePickerCards[i];
				index = i;
			}
		if (card == NULL)
			return;
		const Bool hot = BitTest(instData->getState(), WIN_STATE_HILITED);
		const Bool pressed = BitTest(instData->getState(), WIN_STATE_SELECTED);
		const Bool lit = card->mode == pickerLitMode();
		const IRegion2D box = windowRegion(window);
		const Int w = box.hi.x - box.lo.x, h = box.hi.y - box.lo.y;
		// the card: a FRAME line, the lit one the primary key's light, the pointer's a white lift
		TheDisplay->drawFillRect(box.lo.x, box.lo.y, w, h, GameMakeColor(0, 0, 0, 150));
		if (lit)
		{
			TheDisplay->drawFillRect(box.lo.x, box.lo.y, w, h, UIStyle::withAlpha(UIStyle::EDGE, pressed ? 110 : 60));
			UIStyle::litEdge(box, UIStyle::EDGE_LIT);
		}
		else
			TheDisplay->drawOpenRect(box.lo.x, box.lo.y, w, h, 1.0f, hot ? UIStyle::EDGE_LIT : UIStyle::FRAME);
		if (hot)
			TheDisplay->drawFillRect(box.lo.x, box.lo.y, w, h, GameMakeColor(255, 255, 255, 14));
		const Int frame = px(PICKER_INSET);
		const DirectStrikeHudBox picture = { box.lo.x + frame, box.lo.y + frame, w - 2 * frame, px(PICKER_PICTURE_H) };
		drawModePicture(*card, picture);
		TheDisplay->drawOpenRect(picture.x, picture.y, picture.w, picture.h, 1.0f, UIStyle::withAlpha(UIStyle::EDGE, 160));
		if (pressed)
			fill(picture.x, picture.y, picture.w, picture.h, GameMakeColor(0, 0, 0, 90));

		// the name in spaced capitals, centred; no version tag, as on the main menu's Mods cards
		const Int centre = box.lo.x + w / 2;
		pickerDraw(3 + 4 * index, TheGameText->fetch(card->nameKey), LobbyMenuFont(UIStyle::MENU_TEXT_BOX_TITLE, TRUE),
			centre, box.lo.y + px(221), UIStyle::INK);
		pickerDraw(5 + 4 * index, TheGameText->fetch(card->lineKey), LobbyMenuFont(UIStyle::MENU_TEXT_BODY), centre, box.lo.y + px(257), UIStyle::INK);
		pickerDraw(6 + 4 * index, TheGameText->fetch(thePickerSolo ? card->soloKey : card->seatsKey), LobbyMenuFont(UIStyle::MENU_TEXT_LABEL, TRUE),
			centre, box.lo.y + px(284), UIStyle::EDGE_LIT);
	}

	void drawPickerCancel(GameWindow *window, WinInstanceData *instData)
	{
		const Bool hot = BitTest(instData->getState(), WIN_STATE_HILITED);
		const Bool pressed = BitTest(instData->getState(), WIN_STATE_SELECTED);
		DisplayString *words = pickerText(PICKER_TEXTS - 1, UIStyle::capitals(TheGameText->fetch("GUI:Cancel")), LobbyMenuFont(UIStyle::MENU_TEXT_KEY, TRUE));
		UIStyle::menuKey(windowRegion(window), words, pressed ? UIStyle::KEY_PRESSED : hot ? UIStyle::KEY_HOVER : UIStyle::KEY_NORMAL, FALSE);
	}

	/// the card Enter picks, by its mode
	GameWindow *pickerCard(GameWindow *box, Int mode)
	{
		for (Int i = 0; i < (Int)ARRAY_SIZE(thePickerCards); ++i)
			if (thePickerCards[i].mode == mode)
				return TheWindowManager->winGetWindowFromId(box, NAMEKEY(thePickerCards[i].button));
		return NULL;
	}

	// Escape closes the question unanswered, as Cancel does; Enter picks the lit card
	WindowMsgHandledType pickerInput(GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
	{
		if (msg == GWM_CHAR && mData1 == KEY_ESC)
		{
			if (BitTest(mData2, KEY_STATE_UP) && window->winGetParent())
				TheWindowManager->winDestroy(window->winGetParent());
			return MSG_HANDLED;
		}
		if (msg == GWM_CHAR && (mData1 == KEY_ENTER || mData1 == KEY_KPENTER))
		{
			GameWindow *root = window->winGetParent();
			GameWindow *card = root ? pickerCard(root, pickerLitMode()) : NULL;
			if (BitTest(mData2, KEY_STATE_UP) && card)
				TheWindowManager->winSendSystemMsg(root, GBM_SELECTED, (WindowMsgData)card, card->winGetWindowId());
			return MSG_HANDLED;
		}
		return MSG_IGNORED;
	}
}

std::vector<GameModeCard> GameModesHosted(void)
{
	std::vector<GameModeCard> hosted;
	for (Int i = 0; i < PICKER_CARD_COUNT; ++i)
	{
		const PickerCard &card = thePickerCards[i];
		const GameModeCard mode = { card.mode, card.kind, card.nameKey, card.lineKey, card.seatsKey };
		if (serverHosts(card))
			hosted.push_back(mode);
	}
	return hosted;
}

GameModeCard GameModeOfDay(Int day)
{
	const std::vector<GameModeCard> hosted = GameModesHosted();
	return hosted[day % hosted.size()];
}

GameModeCard GameModeSolo(Int mode)
{
	const PickerCard *const found = std::find_if(std::begin(thePickerCards), std::end(thePickerCards),
		[mode](const PickerCard &each) { return each.mode == mode; });
	const PickerCard &card = found != std::end(thePickerCards) ? *found : thePickerCards[0];
	const GameModeCard solo = { card.mode, card.kind, card.nameKey, card.lineKey, card.soloKey };
	return solo;
}

const char *GameModeNameKey(const AsciiString &kind)
{
	for (Int i = 0; i < PICKER_CARD_COUNT; ++i)
		if (kind == thePickerCards[i].kind)
			return thePickerCards[i].nameKey;
	return NULL;
}

void DrawGameModePicture(Int mode, const IRegion2D &box)
{
	const DirectStrikeHudBox picture = { box.lo.x, box.lo.y, box.hi.x - box.lo.x, box.hi.y - box.lo.y };
	for (Int i = 0; i < PICKER_CARD_COUNT; ++i)
		if (thePickerCards[i].mode == mode)
			drawModePicture(thePickerCards[i], picture);
}

void AskGameMode(void (*answer)(Int mode), Bool modsOnly, Bool solo, Bool online)
{
	thePickerModsOnly = modsOnly;
	thePickerSolo = solo && !modsOnly;
	GameWindow *box = TheWindowManager->winCreateFromScript(AsciiString("Menus/GameModeBox.wnd"));
	if (box == NULL)
		return;
	GameWindow *panel = TheWindowManager->winGetWindowFromId(box, NAMEKEY("GameModeBox.wnd:MessageBoxParent"));
	static const char *const keys[] = { "GameModeBox.wnd:ButtonClassic", "GameModeBox.wnd:ButtonDirectStrike",
		"GameModeBox.wnd:ButtonApocalypse", "GameModeBox.wnd:ButtonAod", "GameModeBox.wnd:ButtonKoth", "GameModeBox.wnd:ButtonDeathmatch", "GameModeBox.wnd:ButtonOneFlag", "GameModeBox.wnd:ButtonNomad", "GameModeBox.wnd:ButtonCancel" };
	const Int count = (Int)ARRAY_SIZE(keys);
	const Int cards = count - 1;		// Cancel last
	GameWindow *buttons[ARRAY_SIZE(keys)];
	for (Int i = 0; i < count; ++i)
	{
		buttons[i] = TheWindowManager->winGetWindowFromId(box, NAMEKEY(keys[i]));
		if (buttons[i] == NULL || panel == NULL)
		{
			TheWindowManager->winDestroy(box);
			return;
		}
	}
	GameModeBoxData *data = NEW GameModeBoxData;
	data->answer = answer;
	box->winSetUserData(data);
	TheWindowManager->winSetModal(box);
	TheWindowManager->winSetFocus(NULL);
	TheWindowManager->winSetFocus(panel);
	// the layout's own text and header band stay hidden; the plate, the cards and Cancel are drawn
	for (GameWindow *child = panel->winGetChild(); child; child = child->winGetNext())
		child->winHide(TRUE);
	box->winSetDrawFunc(drawPickerRoot);
	panel->winSetDrawFunc(drawPickerPanel);
	panel->winSetInputFunc(pickerInput);

	// the box centred on the board, the cards in a row (the Mods buttons' without Classic), Cancel at the foot's right
	GameWindow *shown[ARRAY_SIZE(keys)];
	Int n = 0;
	for (Int i = modsOnly ? 1 : 0; i < cards; ++i)
		if (!online || serverHosts(thePickerCards[i]))		// keys[] is in the cards' order
			shown[n++] = buttons[i];
	GameWindow *cancel = buttons[cards];
	Int rootW, rootH;
	box->winGetSize(&rootW, &rootH);
	const Int panelW = px(pickerPanelW(n)), panelH = px(pickerPanelH(n));
	const Int cardW = pickerCardW(n);
	panel->winSetSize(panelW, panelH);
	panel->winSetPosition((rootW - panelW) / 2, (rootH - panelH) / 2);
	for (Int k = 0; k < n; ++k)
	{
		shown[k]->winSetSize(px(cardW), px(PICKER_CARD_H));
		shown[k]->winSetPosition(px(PICKER_PAD + pickerHalfSteps(k, n) * (cardW + PICKER_GAP) / 2),
			px(PICKER_CARDS_TOP + (k / pickerPerRow(n)) * (PICKER_CARD_H + PICKER_GAP)));
		shown[k]->winSetDrawFunc(drawPickerCard);
		shown[k]->winHide(FALSE);
	}
	cancel->winSetSize(px(PICKER_KEY_W), px(PICKER_KEY_H));
	cancel->winSetPosition(panelW - px(PICKER_PAD + PICKER_KEY_W), panelH - px(20 + PICKER_KEY_H));
	cancel->winSetDrawFunc(drawPickerCancel);
	cancel->winHide(FALSE);
	panel->winHide(FALSE);
	panel->winBringToTop();
}

// =============================================================================================
// The Classic room in the menu language (MENU-REDESIGN.md package 3a, README-classic-room.md).
// The order and the window are pure and tested (test_room_layout.inc); the look below them draws
// on the room's container and moves its rows.
// =============================================================================================

/// alone first, then the teams by size and number, the unseated last
static Bool lobbyGroupBefore(Int group, Int size, Int other, Int otherSize)
{
	const Int rank = group == LOBBY_GROUP_ALONE ? 0 : group == LOBBY_GROUP_UNSEATED ? 2 : 1;
	const Int otherRank = other == LOBBY_GROUP_ALONE ? 0 : other == LOBBY_GROUP_UNSEATED ? 2 : 1;
	if (rank != otherRank)
		return rank < otherRank;
	if (size != otherSize)
		return size < otherSize;
	return group < other;
}

void LobbyOrderSeats(const LobbySeatState seats[], Int count, Int order[], Int group[])
{
	count = max(0, min(count, (Int)MAX_SLOTS));
	Int groupOf[MAX_SLOTS];
	Int groups[MAX_SLOTS], sizes[MAX_SLOTS];
	Int groupCount = 0;
	for (Int i = 0; i < count; ++i)
	{
		groupOf[i] = seats[i].team >= 0 ? seats[i].team : seats[i].seated ? LOBBY_GROUP_ALONE : LOBBY_GROUP_UNSEATED;
		Int g = 0;
		while (g < groupCount && groups[g] != groupOf[i])
			++g;
		if (g == groupCount)
		{
			groups[g] = groupOf[i];
			sizes[g] = 0;
			++groupCount;
		}
		++sizes[g];
	}
	// an insertion sort: a room holds 32 groups at most
	for (Int a = 1; a < groupCount; ++a)
		for (Int b = a; b > 0 && lobbyGroupBefore(groups[b], sizes[b], groups[b - 1], sizes[b - 1]); --b)
		{
			std::swap(groups[b], groups[b - 1]);
			std::swap(sizes[b], sizes[b - 1]);
		}
	Int n = 0;
	for (Int g = 0; g < groupCount; ++g)
		for (Int i = 0; i < count; ++i)
			if (groupOf[i] == groups[g])
			{
				order[n] = i;
				group[n] = groups[g];
				++n;
			}
}

/// the window from the ordered seat `first`: what it shows, into plan when given; the seats shown
static Int lobbyLayRoom(const LobbySeatState seats[], const Int order[], const Int group[], Int count, Int first,
	Int height, Int mostShown, Int teamHeadHeight, Bool compact, LobbyRoomPlan *plan)
{
	Int y = first > 0 ? LOBBY_ROW_STRIP : 0;
	Int shown = 0, items = 0;
	for (Int k = first; k < count && shown < mostShown; ++k)
	{
		const Bool newGroup = k == first || group[k] != group[k - 1];
		const Int baseHead = compact ? (Int)LOBBY_ROW_HEAD_COMPACT : (Int)LOBBY_ROW_HEAD;
		const Int headHeight = group[k] >= 0 ? (teamHeadHeight > LOBBY_ROW_HEAD ? teamHeadHeight : baseHead) : baseHead;
		const Int rowHeight = compact
			? (seats[order[k]].seated ? (Int)LOBBY_ROW_SEAT_COMPACT : (Int)LOBBY_ROW_EMPTY_COMPACT)
			: (Int)LOBBY_ROW_SEAT;
		// a seat after this one needs the foot's strip should it not fit
		const Int reserve = k < count - 1 ? LOBBY_ROW_STRIP : 0;
		if (y + (newGroup ? headHeight : 0) + rowHeight + reserve > height)
			break;
		if (newGroup)
		{
			if (plan)
			{
				Int size = 0;
				for (Int j = 0; j < count; ++j)
					size += group[j] == group[k] ? 1 : 0;
				const LobbyRoomItem head = { TRUE, group[k], -1, size, y, headHeight };
				plan->items[items++] = head;
			}
			y += headHeight;
		}
		if (plan)
		{
			const LobbyRoomItem row = { FALSE, group[k], order[k], 1, y, rowHeight };
			plan->items[items++] = row;
		}
		y += rowHeight;
		++shown;
	}
	if (plan)
	{
		plan->itemCount = items;
		plan->above = first;
		plan->below = count - first - shown;
	}
	return shown;
}

void LobbyPlanRoom(const LobbySeatState seats[], Int count, Int scroll, Int height, Int mostShown, LobbyRoomPlan &plan,
	Int teamHeadHeight, Bool compact)
{
	count = max(0, min(count, (Int)MAX_SLOTS));
	Int group[MAX_SLOTS];
	LobbyOrderSeats(seats, count, plan.order, group);
	plan.orderCount = count;
	// the furthest the list scrolls: the first seat from which the rest all fit
	plan.maxScroll = 0;
	while (plan.maxScroll < count - 1
		&& lobbyLayRoom(seats, plan.order, group, count, plan.maxScroll, height, mostShown, teamHeadHeight, compact, NULL) < count - plan.maxScroll)
		++plan.maxScroll;
	plan.scroll = max(0, min(scroll, plan.maxScroll));
	lobbyLayRoom(seats, plan.order, group, count, plan.scroll, height, mostShown, teamHeadHeight, compact, &plan);
}

namespace
{
	enum RoomKind { ROOM_NONE, ROOM_SKIRMISH, ROOM_LAN };
	struct RoomRow
	{
		GameWindow *player, *persona, *army, *colour, *team, *handicap;
	};
	RoomKind theRoomKind = ROOM_NONE;
	GameWindow *theRoomParent = NULL;
	GameWindow *theRoomContainer = NULL;
	GameWindow *theRoomTitle = NULL;
	GameWindow *theRoomMap = NULL;
	GameWindow *theRoomMapName = NULL;
	GameWindow *theRoomSelectMap = NULL;
	GameWindow *theRoomStart = NULL;
	Bool theRoomStartLocked = FALSE;			///< a One Flag room that cannot start turned Start off
	GameWindow *theRoomPresets = NULL;
	GameWindow *theRoomStats[4];					///< the skirmish record's wins, losses, streak, best streak
	RoomRow theRoomRows[MAX_SLOTS];
	Int theRoomRowCount = 0;
	GameInfo *theRoomGame = NULL;
	LobbyRoomPlan theRoomPlan;
	Int theRoomScroll = 0;
	Int theRoomSortTeam[MAX_SLOTS];
	Bool theRoomHeld = FALSE;							///< a team change waits for its list to close
	Bool theRoomDirty = FALSE;
	Int theRoomMoved = -1;								///< the seat that just changed group, lit for a second
	UnsignedInt theRoomMovedUntil = 0;
	Int theRoomBound[MAX_SLOTS];					///< the seats the binder last got
	Int theRoomBoundCount = -1;
	LobbyRowBinder theRoomBinder = NULL;
	GameWindow *theRoomChat = NULL;
	Int theRoomChatSeen = 0;
	const Int ROOM_SORT_UNSET = -99;
	const Int ROOM_SEAT_COLUMN_RIGHT = 1294;
	const Int ROOM_CELLS_RIGHT = 1262;
	const Int ROOM_COLUMN_LEFT = 1318;
	const Int ROOM_RIGHT = 1860;
	const Int ROOM_LEFT = 60;
	const char *theRoomLayout = NULL;
	GameWinDrawFunc theRoomMapDraw = NULL;		///< the map window's own draw, under the Apocalypse fog edge

	// The Apocalypse room (README-apocalypse-room.md): the nights band under the seats, the chat under it
	// in a network room, the rules the mode pins read only in the right column's foot
	const Int APOC_CELL_LEFT = 152;
	const Int APOC_RIGHT = 1270;							///< the seat rows' and the band's right edge
	const Color APOC_BLOOD_TEXT = GameMakeColor(236, 92, 78, 255);	///< the Blood Moon's red lifted for words on the glass
	const Int APOC_NIGHT_CELLS = 10;					///< nights 1 to 9, then the twelfth and on
	// the nights band stands 14 under the four seats' rows, whatever a row's height; the chat under it takes the rest
	const Int APOC_NIGHTS_TOP = LOBBY_SEATS_TOP + LOBBY_ROW_HEAD + APOCALYPSE_SEATS * LOBBY_ROW_SEAT + 14;
	const Int APOC_DAY_TOP = APOC_NIGHTS_TOP + 40, APOC_DAY_BOTTOM = APOC_NIGHTS_TOP + 82;
	const Int APOC_TABLE_TOP = APOC_NIGHTS_TOP + 98;
	const Int APOC_CHAT_TOP = APOC_NIGHTS_TOP + 218;
	const Int APOC_RULES_TOP = 542;
	const Int APOC_MODE_TOP = 804;
	const Color APOC_BLOOD = GameMakeColor(184, 38, 31, 255);	///< BRAND.md's red, the Blood Moon's only

	// one display string a place on the screen, so a string's texture is rebuilt only when its words change
	enum
	{
		TEXT_HEADS = 0, TEXT_TITLE = 8, TEXT_SUBTITLE, TEXT_TENANT, TEXT_TENANT_NAME, TEXT_TENANT_SEATS,
		TEXT_FOOT = 16, TEXT_STRIPS = 28, TEXT_MAP = 32, TEXT_TAB = 36, TEXT_GROUPS = 40, TEXT_ROWS = 120,
		// a seat's words: its number, the portrait's "?", the state, the name fitted before them
		TEXT_ROW_NUMBER = 0, TEXT_ROW_UNKNOWN, TEXT_ROW_STATE, TEXT_ROW_NAME, TEXT_ROW_KEYS,
		TEXT_APOCALYPSE = TEXT_ROWS + TEXT_ROW_KEYS * MAX_SLOTS,
		// the Apocalypse room's own words, from TEXT_APOCALYPSE on
		APOC_HEAD = 0,				///< survivors, their count, then three facts as a word and a note each
		APOC_OPEN_SEAT = 8,		///< one a row
		APOC_NIGHTS = 12,			///< the band's head, the clock's speed, the Blood Moon's key and note
		APOC_DAY = 16,				///< ONE DAY, then four phase words, four lengths, the first wave and its time
		APOC_LABELS = 28,			///< the table's row words, DAY 1 and the walker
		APOC_CELLS = 36,			///< night numbers, falls at, new dead, boss: ten cells each
		APOC_NAMES = 76,			///< the skirmish table's names, six a cell
		APOC_MAP = 136,				///< the map's two facts and its four key lines
		APOC_MODE = 142,			///< SET BY THE MODE, its eight pairs
		APOC_FOOT = 159,			///< what the mode counts, the RULES head
		APOC_COUNT = 162,
		// the rules' keys: RULE_WORDS a control, its label then a word a key
		TEXT_RULES = TEXT_APOCALYPSE + APOC_COUNT,
		RULE_CONTROLS = 32, RULE_WORDS = 6,		///< the rooms' own rules and eight labels, the Direct Strike, Art of Defense and King of the Hill ones with them
		// a Direct Strike room's TAKE SEAT on each open seat's row
		TEXT_DS_TAKE = TEXT_RULES + RULE_CONTROLS * RULE_WORDS,
		// active non-default rule badges under the core rules, plus 3 category heads in RulesModal
		TEXT_BADGES = TEXT_DS_TAKE + DSLOBBY_SEATS,
		BADGE_MAX = 12,
		TEXT_RULES_CAT = TEXT_BADGES + BADGE_MAX,

		TEXT_COUNT = TEXT_RULES_CAT + 3
	};
	DisplayString *theRoomTexts[TEXT_COUNT];

	DisplayString *roomText(Int key, const UnicodeString &text, GameFont *font)
	{
		if (key < 0 || key >= TEXT_COUNT)
			return NULL;
		DisplayString *&s = theRoomTexts[key];
		if (s == NULL)
			s = TheDisplayStringManager->newDisplayString();
		if (s->getFont() != font)
			s->setFont(font);
		if (s->getText().compare(text) != 0)
			s->setText(text);
		return s;
	}

	Int roomX(Int x) { return LobbyRoomRect(x, 0, x, 0).lo.x; }
	/// a board y on screen
	Int roomY(Int y, Int x = 0) { return LobbyRoomRect(x, y, x, y).lo.y; }
	Int roomPx(Int length) { return LobbyRoomPx((Real)length); }
	/// the seats' window's foot
	Int roomSeatsBottom(void) { return (Int)LOBBY_SEATS_BOTTOM; }
	/// the seat column shows something else: a map picker
	Bool roomSeatsHidden(void) { return theSeatsUnderPicker; }
	void roomFill(Int l, Int t, Int r, Int b, Color color)
	{
		const IRegion2D box = LobbyRoomRect(l, t, r, b);
		TheDisplay->drawFillRect(box.lo.x, box.lo.y, max(1, box.hi.x - box.lo.x), max(1, box.hi.y - box.lo.y), color);
	}

	/// words at board x (left, centre or right by align 0, 1, 2), centred on board y; their width on screen
	Int roomDraw(Int key, const UnicodeString &text, GameFont *font, Int x, Int middle, Color color, Int align = 0)
	{
		DisplayString *s = roomText(key, text, font);
		if (s == NULL || text.isEmpty())
			return 0;
		Int w, h;
		s->getSize(&w, &h);
		Int left = roomX(x);
		if (align == 1)
			left -= w / 2;
		else if (align == 2)
			left -= w;
		s->draw(left, roomY(middle, x) - h / 2, color, GameMakeColor(0, 0, 0, 160));
		return w;
	}

	/// a skirmish room's first seat names its player in a text entry: its data is no combo's, so no list is read off it
	Bool roomComboOpen(GameWindow *combo)
	{
		GameWindow *list = combo && BitTest(combo->winGetStyle(), GWS_COMBO_BOX) ? GadgetComboBoxGetListBox(combo) : NULL;
		return list != NULL && !list->winIsHidden();
	}

	/// a combo at a size: its caret block 28 wide (narrower than the box, so a team's or a handicap's
	/// narrow box keeps room for its value), the field the rest
	void roomSizeCombo(GameWindow *combo, Int width, Int height)
	{
		const Int caret = min(height, roomPx(28));
		combo->winSetSize(width, height);
		if (GameWindow *button = GadgetComboBoxGetDropDownButton(combo))
		{
			button->winSetSize(caret, height);
			button->winSetPosition(width - caret, 0);
		}
		if (GameWindow *edit = GadgetComboBoxGetEditBox(combo))
		{
			edit->winSetSize(width - caret, height);
			edit->winSetPosition(0, 0);
		}
	}

	/// a window on a board rectangle, its parent's offset taken off
	void roomPlaceBox(GameWindow *window, const IRegion2D &box);
	void roomPlace(GameWindow *window, Int l, Int t, Int r, Int b)
	{
		if (window != NULL)
			roomPlaceBox(window, LobbyRoomRect(l, t, r, b));
	}

	void roomPlaceBox(GameWindow *window, const IRegion2D &box)
	{
		Int parentX = 0, parentY = 0;
		if (GameWindow *parent = window->winGetParent())
			parent->winGetScreenPosition(&parentX, &parentY);
		Int x, y, w, h;
		/* An open combo is its box plus the list it dropped (placeOpenList grows the window, and one that
			 opened upward is moved up by the list, its field moved down), and HideListBox undoes exactly
			 that.  Moved or sized while open, it was left a list's height taller than its box, or a list's
			 height off its row once the list closed: an unseen window over the seats that took their
			 clicks.  Its field stands where the closed box does, so a combo whose field is already on
			 the rectangle keeps its list open; any other closes it first. */
		if (roomComboOpen(window))
		{
			GameWindow *field = GadgetComboBoxGetEditBox(window);
			Int fx = 0, fy = 0, fw = 0, fh = 0;
			if (field)
			{
				field->winGetScreenPosition(&fx, &fy);
				field->winGetSize(&fw, &fh);
			}
			window->winGetSize(&w, &h);
			if (field == NULL || fx != box.lo.x || fy != box.lo.y || fh != box.hi.y - box.lo.y || w != box.hi.x - box.lo.x)
				GadgetComboBoxHideList(window);
			else
				return;
		}
		window->winGetPosition(&x, &y);
		if (x != box.lo.x - parentX || y != box.lo.y - parentY)
			window->winSetPosition(box.lo.x - parentX, box.lo.y - parentY);
		window->winGetSize(&w, &h);
		const Int width = box.hi.x - box.lo.x, height = box.hi.y - box.lo.y;
		if (w == width && h == height)
			return;
		if (BitTest(window->winGetStyle(), GWS_COMBO_BOX))
			roomSizeCombo(window, width, height);
		else
			window->winSetSize(width, height);
	}

	/// ponytail: a row out of the window is parked off the board rather than hidden, so the hidden
	/// states the room's own code keeps (a computer's personality, a map list over the seats) stay its own
	void roomPark(GameWindow *window)
	{
		if (window == NULL)
			return;
		if (BitTest(window->winGetStyle(), GWS_COMBO_BOX))
			GadgetComboBoxHideList(window);
		Int x, y;
		window->winGetPosition(&x, &y);
		if (x != -20000)
			window->winSetPosition(-20000, -20000);
	}

	GameWindow *roomWindow(const char *layoutFilename, const char *name);
	/// the Art of Defense room's map is the mode's: no Select Map, no presets, and none of the rules the mode
	/// sets itself (FitAodRoom pins them, the director pays its own money); game speed is left.
	/// The room refresh and the map fit both ask it
	void hideAodRoomParts(void)
	{
		if (theRoomGame == NULL || !IsAodMap(theRoomGame->getMap()))
			return;
		if (theRoomSelectMap && !theRoomSelectMap->winIsHidden())
			theRoomSelectMap->winHide(TRUE);
		if (theRoomPresets && !theRoomPresets->winIsHidden())
			theRoomPresets->winHide(TRUE);
		static const char *const pinned[] = { "StartingCashLabel", "ComboBoxStartingCash", "LabelSuperweapons", "ComboBoxSuperweapons",
			"LabelIncomeSharing", "ComboBoxIncomeSharing", "LabelPeaceTime", "ComboBoxPeaceTime", "LabelSupplyPileLimit",
			"ComboBoxSupplyPileLimit", "LabelTechRespawn", "ComboBoxTechRespawn", "LabelUnitLimit", "ComboBoxUnitLimit", "CheckBoxProRules", "CheckBoxDayNight",
			"CheckBoxSupplyRegrow", "CheckBoxExtremeAI", "CheckBoxAISurrender", "CheckBoxFearlessAI", "CheckBoxCaptain", "CheckBoxSmallMap" };
		for (Int i = 0; theRoomLayout != NULL && i < (Int)ARRAY_SIZE(pinned); ++i)
			roomPark(roomWindow(theRoomLayout, pinned[i]));
	}

	void roomFont(GameWindow *window, Int px1080, Bool bold = FALSE)
	{
		if (window == NULL)
			return;
		GameFont *font = LobbyMenuFont(px1080, bold);
		if (BitTest(window->winGetStyle(), GWS_COMBO_BOX))
		{
			// GadgetComboBoxSetFont leaves the combo's own font as the layout had it: ask its field
			GameWindow *edit = GadgetComboBoxGetEditBox(window);
			if (edit == NULL || edit->winGetFont() != font)
				GadgetComboBoxSetFont(window, font);
			return;
		}
		if (window->winGetFont() == font)
			return;
		if (BitTest(window->winGetStyle(), GWS_COMBO_BOX))
			GadgetComboBoxSetFont(window, font);
		else if (BitTest(window->winGetStyle(), GWS_ENTRY_FIELD))
			GadgetTextEntrySetFont(window, font);
		else if (BitTest(window->winGetStyle(), GWS_SCROLL_LISTBOX))
			GadgetListBoxSetFont(window, font);
		else if (BitTest(window->winGetStyle(), GWS_STATIC_TEXT))
			GadgetStaticTextSetFont(window, font);
		else
			window->winSetFont(font);
	}

	const GameSlot *roomSlot(Int seat)
	{
		return theRoomGame && seat >= 0 && seat < MAX_SLOTS ? theRoomGame->getConstSlot(seat) : NULL;
	}

	/// the row a seat's combo is on, and which of its boxes it is: 0 colour, 1 team, 2 player, -1 none
	Int roomFieldOf(GameWindow *combo, Int *seat)
	{
		*seat = -1;
		for (Int row = 0; row < theRoomRowCount; ++row)
		{
			const RoomRow &w = theRoomRows[row];
			const Int kind = combo == w.colour ? 0 : combo == w.team ? 1 : combo == w.player ? 2 : -1;
			if (kind < 0)
				continue;
			for (Int s = 0; s < MAX_SLOTS; ++s)
				if (theSeatRow[s] == row)
					*seat = s;
			return kind;
		}
		return -1;
	}

	/// a combo's field, the room's way: its words in body type, a colour's swatch before them, the local
	/// player's name in gold; nothing of EA's art (the team's flag went on the owner's word, 2026-11-28)
	void drawRoomField(GameWindow *window, WinInstanceData *)
	{
		EntryData *e = (EntryData *)window->winGetUserData();
		if (e == NULL || e->text == NULL)
			return;
		GameWindow *combo = window->winGetParent();
		Int x, y, w, h;
		window->winGetScreenPosition(&x, &y);
		window->winGetSize(&w, &h);
		Int seat = -1;
		const Int kind = combo ? roomFieldOf(combo, &seat) : -1;
		const GameSlot *slot = roomSlot(seat);
		Int left = x + roomPx(10);
		if (kind == 0 && slot && slot->isOccupied())
		{
			const Int side = roomPx(16);
			const Int top = y + (h - side) / 2;
			TheDisplay->drawFillRect(left, top, side, side, LobbySeatColor(slot));
			TheDisplay->drawOpenRect(left, top, side, side, 1.0f, GameMakeColor(0, 0, 0, 200));
			left += roomPx(26);
		}
		GameFont *font = window->winGetFont();
		if (e->text->getFont() != font)
			e->text->setFont(font);
		IRegion2D clip;
		clip.lo.x = x;
		clip.lo.y = y;
		clip.hi.x = x + w;
		clip.hi.y = y + h;
		e->text->setClipRegion(&clip);
		Int textW, textH;
		e->text->getSize(&textW, &textH);
		const Bool local = kind == 2 && theRoomGame && seat >= 0 && seat == theRoomGame->getLocalSlotNum();
		const Color ink = local ? UIStyle::GOLD : UIStyle::INK;
		if (kind != 2 || slot == NULL || !slot->isHuman() || theRoomKind == ROOM_SKIRMISH)
		{
			e->text->draw(left, y + (h - textH) / 2, ink, GameMakeColor(0, 0, 0, 160));
			return;
		}

		/* A network player's one line: his name, then at the field's right the seat's state (HOST, READY with
			 its tick, NOT READY), the name cut with an ellipsis before it. */
		const Int key = TEXT_ROWS + TEXT_ROW_KEYS * (seat % MAX_SLOTS);
		const Int middle = y + h / 2;
		Int right = x + w - roomPx(10);
		const Bool ready = seat != 0 && slot->isAccepted();
		const char *state = seat == 0 ? "GUI:RoomHost" : ready ? "GUI:RoomReady" : "GUI:RoomNotReady";
		DisplayString *words = roomText(key + TEXT_ROW_STATE, TheGameText->fetch(state), LobbyMenuFont(UIStyle::MENU_TEXT_LABEL, TRUE));
		Int sw, sh;
		words->getSize(&sw, &sh);
		right -= sw;
		words->draw(right, middle - sh / 2, ready ? UIStyle::ACTIVE : UIStyle::MUTED, GameMakeColor(0, 0, 0, 160));
		if (ready)
		{
			// the tick before READY
			const Int size = roomPx(10);
			const Int tx = right - roomPx(6) - size;
			const Real line = (Real)max(1, roomPx(2));
			TheDisplay->drawLine(tx, middle, tx + size / 3, middle + size / 3, line, UIStyle::ACTIVE);
			TheDisplay->drawLine(tx + size / 3, middle + size / 3, tx + size, middle - size / 2, line, UIStyle::ACTIVE);
			right = tx;
		}
		// his platform's mark before the name, as tall as its letters; the name is cut to leave it room
		const Int markSize = min(roomPx(20), TheWindowManager->winFontHeight(font));
		left += UIStyle::drawPlatform(LobbySlotPlatform(slot), left, middle, markSize, local ? UIStyle::GOLD : UIStyle::INK);
		DisplayString *fitted = roomText(key + TEXT_ROW_NAME, UIStyle::fitName(e->text->getText(), font, max(0, right - roomPx(10) - left)), font);
		Int nw, nh;
		fitted->getSize(&nw, &nh);
		fitted->draw(left, middle - nh / 2, ink, GameMakeColor(0, 0, 0, 160));
	}

	/// the skirmish room's own name, a text entry: the field's box and the name in gold
	void drawRoomNameEntry(GameWindow *window, WinInstanceData *instData)
	{
		const Bool focused = window == TheWindowManager->winGetFocus();
		Int x, y, w, h;
		window->winGetScreenPosition(&x, &y);
		window->winGetSize(&w, &h);
		TheDisplay->drawFillRect(x, y, w, h, GameMakeColor(0, 0, 0, 120));
		TheDisplay->drawOpenRect(x, y, w, h, 1.0f, focused ? UIStyle::EDGE_LIT : UIStyle::FRAME);
		EntryData *e = (EntryData *)window->winGetUserData();
		if (e == NULL || e->text == NULL)
			return;
		if (e->text->getFont() != window->winGetFont())
			e->text->setFont(window->winGetFont());
		Int textW, textH;
		e->text->getSize(&textW, &textH);
		const Int left = x + roomPx(10);
		e->text->draw(left, y + (h - textH) / 2, UIStyle::GOLD, GameMakeColor(0, 0, 0, 160));
		// the caret while it is being typed in, blinking as EA's did
		if (focused && ((Clock_Milliseconds() / 400) & 1))
			TheDisplay->drawFillRect(left + e->text->getWidth() + roomPx(2), y + roomPx(8), max(1, roomPx(2)), h - 2 * roomPx(8), UIStyle::GOLD);
	}

	/// a combo nobody here may change is pinned (its value as plain words, no box and no caret); its
	/// field is the room's own, with a colour's swatch, a team's pennant and the local player's gold
	void styleRoomCombo(GameWindow *combo, Int px1080)
	{
		if (combo == NULL)
			return;
		UIStyle::setMenuComboBoxPinned(combo);
		if (GameWindow *edit = GadgetComboBoxGetEditBox(combo))
			edit->winSetDrawFunc(drawRoomField);
		roomFont(combo, px1080);
		// the room's narrow caret from the start, whatever the layout made it
		Int w, h;
		combo->winGetSize(&w, &h);
		roomSizeCombo(combo, w, h);
	}

	/* The rules as keys, the owner's pick of 2026-11-28 (v3, "every choice on show"): a short list is a row
		 of segmented keys, a long one a stepper with an arrow either side, one click either way and no list
		 to open.  The windows stay EA's combos and check boxes: a key sets the combo's pick or the box's tick
		 the way the list did (GCM_SELECTED, GBM_SELECTED to the menu), so the menus' own handlers write the
		 options string as before, and a rule nobody here may change is a disabled window as before. */
	GameWindow *theRules[RULE_CONTROLS];
	Int theRuleCount = 0;
	GameWindow *theRuleSuperweapons = NULL, *theRuleIncome = NULL, *theRulePeace = NULL;
	const Int RULE_ARROW = 40;		///< a stepper's arrow key, at 1080

	/// a stepper's arrow key on a w wide control
	Int ruleArrow(Int w)
	{
		return min(w / 4, roomPx(RULE_ARROW));
	}

	Int ruleKey(GameWindow *window, Int word)
	{
		for (Int i = 0; i < theRuleCount; ++i)
			if (theRules[i] == window)
				return TEXT_RULES + i * RULE_WORDS + min(word, (Int)RULE_WORDS - 1);
		return -1;
	}

	/// the item a segmented combo's key shows: superweapons read Off, Limit, On, the others in list order
	Int ruleItem(GameWindow *combo, Int key, Int count)
	{
		return combo == theRuleSuperweapons ? count - 1 - key : key;
	}

	/// a rule's value in a word or two: the three lists whose entries are long say it short
	UnicodeString ruleWord(GameWindow *combo, Int item)
	{
		const Int data = (Int)(intptr_t)GadgetComboBoxGetItemData(combo, item);
		if (combo == theRuleSuperweapons)
			return TheGameText->fetch(data == SUPERWEAPONS_ALLOW ? "GUI:RoomRuleOn" : data == SUPERWEAPONS_NONE ? "GUI:RoomRuleOff" : "GUI:RoomRuleLimit");
		if (combo == theRuleIncome)
			return TheGameText->fetch(item == INCOME_SHARING_OFF ? "GUI:RoomRuleOff" : item == INCOME_SHARING_ALL ? "GUI:RoomRuleAll" : "GUI:RoomRuleOil");
		if (combo == theRulePeace)
		{
			if (data == 0)
				return TheGameText->fetch("GUI:RoomRuleOff");
			UnicodeString minutes;
			minutes.format(TheGameText->fetch("GUI:RoomRuleMinutes").str(), data);
			return minutes;
		}
		GameWindow *list = GadgetComboBoxGetListBox(combo);
		return list ? GadgetListBoxGetText(list, item) : UnicodeString::TheEmptyString;
	}

	/// the mouse over this window and no other in front of it
	Bool ruleHovered(GameWindow *window, Int *mouseX)
	{
		const MouseIO *mouse = TheMouse ? TheMouse->getMouseStatus() : NULL;
		if (mouse == NULL || !BitTest(window->winGetStatus(), WIN_STATUS_ENABLED))
			return FALSE;
		*mouseX = mouse->pos.x;
		return TheWindowManager->getWindowUnderCursor(mouse->pos.x, mouse->pos.y) == window;
	}

	/// a rule's label in the 14 px capitals, centred on middle
	void drawRuleLabel(GameWindow *window, const UnicodeString &text, Int left, Int middle)
	{
		const Int key = ruleKey(window, 0);
		if (key >= 0 && !text.isEmpty())
			UIStyle::columnHeadAt(roomText(key, UIStyle::capitals(text), LobbyMenuFont(UIStyle::MENU_TEXT_LABEL, TRUE)), left, middle, UIStyle::MUTED);
	}

	/// one key: the picked one an EDGE wash edged cyan (a joiner's dimmer), a hovered one lifted
	void drawRuleKey(Int x, Int y, Int w, Int h, Bool picked, Bool hovered, Bool enabled)
	{
		TheDisplay->drawFillRect(x, y, w, h, picked ? UIStyle::withAlpha(UIStyle::EDGE, enabled ? 120 : 64) : GameMakeColor(0, 0, 0, 150));
		if (hovered && !picked)
			TheDisplay->drawFillRect(x, y, w, h, GameMakeColor(255, 255, 255, 18));
		const Color edge = picked ? (enabled ? UIStyle::EDGE_LIT : UIStyle::FRAME) : hovered ? UIStyle::EDGE_LIT : UIStyle::withAlpha(UIStyle::FRAME, enabled ? 255 : 150);
		TheDisplay->drawOpenRect(x, y, w, h, 1.0f, edge);
	}

	/// the keys' boxes over a w wide control: count of them edge to edge, each sharing its edge line
	/// with the next, the last one's right edge the control's
	Int ruleKeyLeft(Int x, Int w, Int count, Int key)
	{
		return x + (w - 1) * key / max(1, count);
	}

	void drawRuleWords(Int key, const UnicodeString &text, GameFont *font, Int centre, Int middle, Color color)
	{
		DisplayString *s = roomText(key, text, font);
		if (s == NULL || text.isEmpty())
			return;
		Int w, h;
		s->getSize(&w, &h);
		s->draw(centre - w / 2, middle - h / 2, color, GameMakeColor(0, 0, 0, 160));
	}

	/* The Direct Strike room is the classic one since 2026-11-28 (the owner: "like the classic rooms"), and its
		 two rules of its own stand in the rules column as keys: the team size and Mixed.  No menu handles
		 either window, so they act here and draw what the game holds: the team size opens and closes
		 seats through each seat's own box, as a click on it would, so a network room sends it as a seat
		 change; Mixed sets the game's MX option and sends it as the rooms' own boxes do. */
	GameWindow *theDsTeams = NULL, *theDsTeamsLabel = NULL, *theDsMixed = NULL;

	Bool roomDirectStrike(void)
	{
		return theRoomGame != NULL && IsDirectStrikeMap(theRoomGame->getMap());
	}

	Bool roomHost(void)
	{
		return theRoomGame != NULL && (theRoomKind == ROOM_SKIRMISH || theRoomGame->amIHost());
	}

	/// a co-op mission's room: the mission's map and its one country, two seats sharing it
	Bool roomCoop(void)
	{
		return theRoomGame != NULL && theRoomGame->getCoopKind() > 0;
	}

	/* A One Flag room (Captain, CP=1): a team is one country, so its army, colour and handicap stand
		 once on its head, in its first seat's boxes, and a seat's row keeps its team box alone.  The mode rooms
		 (Direct Strike, Apocalypse, Art of Defense, co-op) turn One Flag off. */
	Bool roomCaptain(void)
	{
		return theRoomGame != NULL && theRoomKind != ROOM_SKIRMISH && theRoomGame->getCaptain()
			&& !roomCoop() && !roomDirectStrike() && !IsApocalypseMap(theRoomGame->getMap()) && !IsAodMap(theRoomGame->getMap());
	}

	/// the seat whose boxes a One Flag team's head shows: its first playing human seat, -1 for none (AI keeps its own)
	Int roomCaptainOwner(Int team)
	{
		for (Int i = 0; team >= 0 && i < MAX_SLOTS; ++i)
		{
			const GameSlot *slot = theRoomGame->getConstSlot(i);
			if (slot && slot->isOccupied() && !slot->isAI() && slot->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER && slot->getTeamNumber() == team)
				return theRoomGame->captainOwnerSlot(i);
		}
		return -1;
	}

	/// a One Flag human seat whose army, colour and handicap are its team's head's (each AI keeps its own country)
	Bool roomCaptainTeamed(const GameSlot *slot)
	{
		return roomCaptain() && slot != NULL && slot->isOccupied() && !slot->isAI()
			&& slot->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER && slot->getTeamNumber() >= 0;
	}

	/* What a co-op room shows, on every refresh: no Select Map and no presets, since the map is the mission's,
		 and none of the rules, since the mission's script sets money, armies and everything a rule would. */
	void coopRoomParts(void)
	{
		if (!roomCoop() || theRoomLayout == NULL)
			return;
		if (theRoomSelectMap && !theRoomSelectMap->winIsHidden())
			theRoomSelectMap->winHide(TRUE);
		if (theRoomPresets && !theRoomPresets->winIsHidden())
			theRoomPresets->winHide(TRUE);
		static const char *const off[] = { "StartingCashLabel", "ComboBoxStartingCash", "LabelSuperweapons", "ComboBoxSuperweapons",
			"LabelIncomeSharing", "ComboBoxIncomeSharing", "LabelPeaceTime", "ComboBoxPeaceTime", "LabelSupplyPileLimit",
			"ComboBoxSupplyPileLimit", "LabelTechRespawn", "ComboBoxTechRespawn", "LabelUnitLimit", "ComboBoxUnitLimit", "CheckBoxProRules", "CheckBoxDayNight",
			"CheckBoxSupplyRegrow", "CheckBoxExtremeAI", "CheckBoxAISurrender", "CheckBoxFearlessAI", "CheckBoxCaptain", "CheckBoxSmallMap", "LabelGameSpeed", "ComboBoxGameSpeed",
			"LabelAodLevel", "ComboBoxAodLevel", "LabelKothTarget", "ComboBoxKothTarget", "LabelKothTime", "ComboBoxKothTime" };
		for (Int i = 0; i < (Int)ARRAY_SIZE(off); ++i)
			roomPark(roomWindow(theRoomLayout, off[i]));
	}

	/// a team's seats that are not closed
	Int dsTeamSeats(Int team)
	{
		Int seatOf[MAX_SLOTS], slotAt[DSLOBBY_SEATS];
		DirectStrikeSeats(theRoomGame, seatOf, slotAt);
		Int size = 0;
		for (Int row = 0; row < DSLOBBY_ROWS; ++row)
		{
			const GameSlot *s = theRoomGame->getConstSlot(slotAt[DirectStrikeLobby_seat(team, row)]);
			size += s != NULL && s->getState() != SLOT_CLOSED ? 1 : 0;
		}
		return size;
	}

	/// the team size key lit: n v n is the item n - 1, and teams of two sizes light none
	Int dsTeamsPicked(void)
	{
		if (!roomDirectStrike())
			return -1;
		const Int a = dsTeamSeats(0), b = dsTeamSeats(1);
		return a == b && a >= 1 ? a - 1 : -1;
	}

	/// `size` seats a team: rows past it close and rows within it open, through each seat's own box.  A seat
	/// within keeps whoever holds it, and a human outside it stays, since closing him would be a kick.  The
	/// room hears each pick at once and may move a computer or leave, so the seats are read again every time
	void dsChooseSize(Int size)
	{
		for (Int pass = 0; pass < 2; ++pass)
			for (Int at = 0; at < DSLOBBY_SEATS; ++at)
			{
				if (!roomDirectStrike())
					return;
				Int seatOf[MAX_SLOTS], slotAt[DSLOBBY_SEATS];
				DirectStrikeSeats(theRoomGame, seatOf, slotAt);
				const Int slot = slotAt[at];
				const GameSlot *s = theRoomGame->getConstSlot(slot);
				const Int row = theSeatRow[slot];
				GameWindow *combo = s != NULL && slot != theRoomGame->getLocalSlotNum() && row >= 0 && row < theRoomRowCount
					? theRoomRows[row].player : NULL;
				if (combo == NULL || !BitTest(combo->winGetStyle(), GWS_COMBO_BOX))
					continue;
				const Bool within = DirectStrikeLobby_row(at) < size;
				const Int state = !within && !s->isHuman() && s->getState() != SLOT_CLOSED ? (Int)SLOT_CLOSED
					: within && s->getState() == SLOT_CLOSED ? (Int)SLOT_OPEN : -1;
				for (Int i = 0; state >= 0 && i < GadgetComboBoxGetLength(combo); ++i)
					if ((Int)(intptr_t)GadgetComboBoxGetItemData(combo, i) == state)
					{
						GadgetComboBoxSetSelectedPos(combo, i);
						break;
					}
			}
	}

	/// a rule this file owns changed on the host: a network room sends its options, as the rooms' own boxes do
	void roomRuleChanged(void)
	{
		GameInfo *game = theRoomGame;
		if (game == NULL || theRoomKind == ROOM_SKIRMISH)
			return;
		game->resetAccepted();
		TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
		lanUpdateSlotList();
	}

	/// the host ticks Mixed: the game takes it and a network room sends its options
	void dsSetMixed(Bool on)
	{
		if (theRoomGame == NULL || theRoomGame->getDirectStrikeMixed() == on)
			return;
		theRoomGame->setDirectStrikeMixed(on);
		DEBUG_LOG(("Direct Strike room: mixed %d\n", (Int)on));
		roomRuleChanged();
	}

	/* The Art of Defense room's difficulty: a stepper over the skirmish AI's seven
		 rungs in the rules column, the host's to pick and a joiner's to read.  No menu handles the window: it draws the
		 game's AL and a pick sets it and sends the options, as Mixed does. */
	GameWindow *theAodLevel = NULL, *theAodLevelLabel = NULL;

	Int aodLevelPicked(void)
	{
		return theRoomGame != NULL ? Aod_clampLevel(theRoomGame->getAodLevel()) : -1;
	}

	void aodSetLevel(Int level)
	{
		level = Aod_clampLevel(level);
		if (theRoomGame == NULL || theRoomGame->getAodLevel() == level)
			return;
		theRoomGame->setAodLevel(level);
		DEBUG_LOG(("Art of Defense room: level %d\n", level));
		roomRuleChanged();
	}

	/* The King of the Hill room's two rules: four keys each, the
		 points to win and the time limit, the host's to pick and a joiner's to read.  As the AOD difficulty, the keys
		 draw the game's KS and KM and a pick sets it and sends the options. */
	GameWindow *theKothTarget = NULL, *theKothTargetLabel = NULL, *theKothTime = NULL, *theKothTimeLabel = NULL;

	Bool roomKoth(void)
	{
		return theRoomGame != NULL && IsKothMap(theRoomGame->getMap());
	}

	/// a Deathmatch room plays the host's map and borrows the hill's two rows for kills to win and the time limit
	Bool roomDeathmatch(void)
	{
		return theRoomGame != NULL && !roomKoth() && theRoomGame->getDeathmatchTarget() > 0;
	}

	/// the key lit on one of the two rules, -1 for another window
	Int kothPicked(GameWindow *window)
	{
		if (theRoomGame == NULL)
			return -1;
		const Bool deathmatch = roomDeathmatch();
		if (window == theKothTarget)
			return deathmatch ? Deathmatch_targetIndex(theRoomGame->getDeathmatchTarget()) : Koth_targetIndex(theRoomGame->getKothTarget());
		if (window == theKothTime)
			return deathmatch ? Deathmatch_minutesIndex(theRoomGame->getDeathmatchMinutes()) : Koth_minutesIndex(theRoomGame->getKothMinutes());
		return -1;
	}

	void kothPick(GameWindow *window, Int index)
	{
		if (theRoomGame == NULL || index < 0 || index >= KOTH_CHOICES || index == kothPicked(window))
			return;
		if (roomDeathmatch())
		{
			if (window == theKothTarget)
				theRoomGame->setDeathmatchTarget(Deathmatch_targets[index]);
			else
				theRoomGame->setDeathmatchMinutes(Deathmatch_minutes[index]);
			DEBUG_LOG(("Deathmatch room: target %d, %d minutes\n", theRoomGame->getDeathmatchTarget(), theRoomGame->getDeathmatchMinutes()));
		}
		else
		{
			if (window == theKothTarget)
				theRoomGame->setKothTarget(Koth_targets[index]);
			else
				theRoomGame->setKothMinutes(Koth_minutes[index]);
			DEBUG_LOG(("King of the Hill room: target %d, %d minutes\n", theRoomGame->getKothTarget(), theRoomGame->getKothMinutes()));
		}
		roomRuleChanged();
	}

	/// which mode's figures the two rows hold: -1 none yet, 0 the hill's, 1 Deathmatch's
	Int theKothRowsFilled = -1;

	/// fill the two rows with the hill's or Deathmatch's choices, item n choice n, and name the target row to match
	void fillKothRules(Bool deathmatch)
	{
		if (theKothTarget == NULL || theKothTime == NULL || theKothRowsFilled == (Int)deathmatch)
			return;
		theKothRowsFilled = deathmatch;
		const Int *const targets = deathmatch ? Deathmatch_targets : Koth_targets;
		const Int *const minutes = deathmatch ? Deathmatch_minutes : Koth_minutes;
		GadgetComboBoxReset(theKothTarget);
		GadgetComboBoxReset(theKothTime);
		for (Int i = 0; i < KOTH_CHOICES; ++i)
		{
			UnicodeString words;
			words.format(TheGameText->fetch("GUI:KothPoints").str(), targets[i]);
			GadgetComboBoxSetItemData(theKothTarget, GadgetComboBoxAddEntry(theKothTarget, words, UIStyle::INK), (void *)(intptr_t)i);
			if (minutes[i] == 0)
				words = TheGameText->fetch("GUI:KothUnlimited");
			else
				words.format(TheGameText->fetch("GUI:KothMinutes").str(), minutes[i]);
			GadgetComboBoxSetItemData(theKothTime, GadgetComboBoxAddEntry(theKothTime, words, UIStyle::INK), (void *)(intptr_t)i);
		}
		if (theKothTargetLabel)
		{
			GadgetStaticTextSetText(theKothTargetLabel, TheGameText->fetch(deathmatch ? "GUI:DeathmatchTargetLabel" : "GUI:KothTargetLabel"));
			theKothTargetLabel->winSetTooltip(TheGameText->fetch(deathmatch ? "TOOLTIP:DeathmatchTarget" : "TOOLTIP:KothTarget"));
		}
		if (theKothTimeLabel)
			theKothTimeLabel->winSetTooltip(TheGameText->fetch(deathmatch ? "TOOLTIP:DeathmatchTime" : "TOOLTIP:KothTime"));
	}

	/// the seat a press at a screen pixel takes the local player to in a Direct Strike room, as the steel
	/// lobby's seat cards and team heads did: an open seat's row he may take, or the other team's head (its
	/// first open seat, else its first computer's, who swaps with him); -1 for anything else
	Int dsMoveAt(Int screenX, Int screenY)
	{
		if (!roomDirectStrike() || roomSeatsHidden())
			return -1;
		const Int local = theRoomGame->getLocalSlotNum();
		if (local < 0 || local >= DSLOBBY_SEATS)
			return -1;
		Int seatOf[MAX_SLOTS], slotAt[DSLOBBY_SEATS];
		DirectStrikeSeats(theRoomGame, seatOf, slotAt);
		for (Int i = 0; i < theRoomPlan.itemCount; ++i)
		{
			const LobbyRoomItem &item = theRoomPlan.items[i];
			const IRegion2D r = LobbyRoomRect(ROOM_LEFT, LOBBY_SEATS_TOP + item.top, ROOM_CELLS_RIGHT, LOBBY_SEATS_TOP + item.top + item.height);
			if (screenX < r.lo.x || screenX >= r.hi.x || screenY < r.lo.y || screenY >= r.hi.y)
				continue;
			if (!item.head)
			{
				const GameSlot *slot = item.slot >= 0 && item.slot < DSLOBBY_SEATS ? theRoomGame->getConstSlot(item.slot) : NULL;
				return slot && slot->isOpen() && DirectStrikeCanTakeSeat(theRoomGame, local, seatOf[item.slot]) ? seatOf[item.slot] : -1;
			}
			if (item.group < 0 || item.group >= DSLOBBY_TEAMS || item.group == DirectStrikeLobby_team(seatOf[local]))
				return -1;
			for (Int pass = 0; pass < 2; ++pass)
				for (Int row = 0; row < DSLOBBY_ROWS; ++row)
				{
					const Int at = DirectStrikeLobby_seat(item.group, row);
					const GameSlot *there = theRoomGame->getConstSlot(slotAt[at]);
					if (DirectStrikeCanTakeSeat(theRoomGame, local, at) && (pass == 1 || (there && there->isOpen())))
						return at;
				}
			return -1;
		}
		return -1;
	}

	/// the move to `seat`: its start spot pressed, as a click on the map would, so the room's own handler seats
	/// the host or a skirmish's player at once and sends a joiner's request (DirectStrikeTakeSeat)
	void dsMoveTo(Int seat)
	{
		AsciiString name;
		name.format("%s:ButtonMapStartPosition%d", theRoomLayout, seat);
		GameWindow *spot = theRoomLayout ? TheWindowManager->winGetWindowFromId(theRoomParent, NAMEKEY(name)) : NULL;
		DEBUG_LOG(("Direct Strike room: slot %d to seat %d\n", theRoomGame->getLocalSlotNum(), seat));
		if (spot)
			TheWindowManager->winSendSystemMsg(theRoomParent, GBM_SELECTED, (WindowMsgData)spot, spot->winGetWindowId());
	}

	void drawRuleSegments(GameWindow *window, WinInstanceData *)
	{
		Int x, y, w, h;
		window->winGetScreenPosition(&x, &y);
		window->winGetSize(&w, &h);
		const Bool enabled = BitTest(window->winGetStatus(), WIN_STATUS_ENABLED);
		Int mouseX = 0;
		const Bool hovered = ruleHovered(window, &mouseX);
		const Int count = min(GadgetComboBoxGetLength(window), (Int)RULE_WORDS - 1);
		Int picked = -1;
		if (window == theDsTeams)
			picked = dsTeamsPicked();
		else if (window == theKothTarget || window == theKothTime)
			picked = kothPicked(window);
		else
			GadgetComboBoxGetSelectedPos(window, &picked);
		// the picked key last, so its cyan edge stands over the neighbours' shared line
		for (Int pass = 0; pass < 2; ++pass)
			for (Int k = 0; k < count; ++k)
			{
				const Int item = ruleItem(window, k, count);
				if ((item == picked) != (pass == 1))
					continue;
				const Int left = ruleKeyLeft(x, w, count, k), right = ruleKeyLeft(x, w, count, k + 1);
				drawRuleKey(left, y, right - left + 1, h, item == picked, hovered && mouseX >= left && mouseX < right, enabled);
				const Color ink = item == picked ? UIStyle::INK : enabled ? UIStyle::MUTED : UIStyle::withAlpha(UIStyle::MUTED, 150);
				drawRuleWords(ruleKey(window, 1 + k), ruleWord(window, item), LobbyMenuFont(UIStyle::MENU_TEXT_BODY, item == picked), (left + right) / 2, y + h / 2, ink);
			}
	}

	/// an arrow either side of the value; a joiner reads the value alone
	void drawRuleStepper(GameWindow *window, WinInstanceData *)
	{
		Int x, y, w, h;
		window->winGetScreenPosition(&x, &y);
		window->winGetSize(&w, &h);
		const Bool enabled = BitTest(window->winGetStatus(), WIN_STATUS_ENABLED);
		Int mouseX = 0;
		const Bool hovered = ruleHovered(window, &mouseX);
		const Int count = GadgetComboBoxGetLength(window);
		Int picked = -1;
		if (window == theAodLevel)
			picked = aodLevelPicked();
		else
			GadgetComboBoxGetSelectedPos(window, &picked);
		TheDisplay->drawFillRect(x, y, w, h, GameMakeColor(0, 0, 0, enabled ? 150 : 90));
		TheDisplay->drawOpenRect(x, y, w, h, 1.0f, UIStyle::withAlpha(UIStyle::FRAME, enabled ? 255 : 150));
		const Int arrow = ruleArrow(w);
		if (enabled)
			for (Int side = 0; side < 2; ++side)
			{
				const Int left = side == 0 ? x : x + w - arrow;
				const Bool can = side == 0 ? picked > 0 : picked >= 0 && picked < count - 1;
				const Bool over = can && hovered && mouseX >= left && mouseX < left + arrow;
				if (over)
				{
					TheDisplay->drawFillRect(left, y, arrow, h, GameMakeColor(255, 255, 255, 18));
					TheDisplay->drawOpenRect(left, y, arrow, h, 1.0f, UIStyle::EDGE_LIT);
				}
				else
					TheDisplay->drawFillRect(side == 0 ? left + arrow - 1 : left, y, 1, h, UIStyle::FRAME);
				// a chevron, ‹ or ›, dim where it would step past the list's end
				const Int cx = left + arrow / 2, cy = y + h / 2, s = max(3, roomPx(7));
				const Int tip = side == 0 ? cx - s / 2 : cx + s / 2, back = side == 0 ? cx + s / 2 : cx - s / 2;
				const Real line = (Real)max(1, roomPx(2));
				const Color ink = can ? UIStyle::INK : UIStyle::withAlpha(UIStyle::MUTED, 110);
				TheDisplay->drawLine(back, cy - s, tip, cy, line, ink);
				TheDisplay->drawLine(tip, cy, back, cy + s, line, ink);
			}
		if (picked >= 0)
			drawRuleWords(ruleKey(window, 1), ruleWord(window, picked), LobbyMenuFont(UIStyle::MENU_TEXT_KEY), x + w / 2, y + h / 2, enabled ? UIStyle::INK : UIStyle::MUTED);
	}

	/// a check box as Off and On, its own words the label over it
	void drawRuleSwitch(GameWindow *window, WinInstanceData *instData)
	{
		Int x, y, w, h;
		window->winGetScreenPosition(&x, &y);
		window->winGetSize(&w, &h);
		// the label's band over the box: 22 at 1080
		drawRuleLabel(window, window->winGetText(), x, y - roomPx(11));
		const Bool enabled = BitTest(window->winGetStatus(), WIN_STATUS_ENABLED);
		Int mouseX = 0;
		const Bool hovered = ruleHovered(window, &mouseX);
		const Bool on = window == theDsMixed ? theRoomGame != NULL && theRoomGame->getDirectStrikeMixed()
			: BitTest(instData->getState(), WIN_STATE_SELECTED);
		for (Int pass = 0; pass < 2; ++pass)
			for (Int k = 0; k < 2; ++k)
			{
				const Bool picked = (k == 1) == on;
				if (picked != (pass == 1))
					continue;
				const Int left = ruleKeyLeft(x, w, 2, k), right = ruleKeyLeft(x, w, 2, k + 1);
				drawRuleKey(left, y, right - left + 1, h, picked, hovered && mouseX >= left && mouseX < right, enabled);
				const Color ink = picked ? UIStyle::INK : enabled ? UIStyle::MUTED : UIStyle::withAlpha(UIStyle::MUTED, 150);
				drawRuleWords(ruleKey(window, 1 + k), TheGameText->fetch(k == 0 ? "GUI:RoomRuleOff" : "GUI:RoomRuleOn"), LobbyMenuFont(UIStyle::MENU_TEXT_BODY, picked),
					(left + right) / 2, y + h / 2, ink);
			}
	}

	/// a combo's label window: the capitals at its left, whatever its height (an Apocalypse room's
	/// labels stand beside their keys)
	void drawRuleLabelWindow(GameWindow *window, WinInstanceData *)
	{
		Int x, y, w, h;
		window->winGetScreenPosition(&x, &y);
		window->winGetSize(&w, &h);
		drawRuleLabel(window, GadgetStaticTextGetText(window), x, y + h / 2);
	}

	/// a press picks: a key its item, an arrow the next or the one before; the rest is the gadget's own
	WindowMsgHandledType ruleComboInput(GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
	{
		if (msg == GWM_LEFT_UP || msg == GWM_LEFT_DRAG)
			return MSG_HANDLED;
		if (msg != GWM_LEFT_DOWN)
			return msg == GWM_MOUSE_ENTERING || msg == GWM_MOUSE_LEAVING ? GadgetComboBoxInput(window, msg, mData1, mData2) : MSG_IGNORED;
		if (!BitTest(window->winGetStatus(), WIN_STATUS_ENABLED))
			return MSG_HANDLED;
		Int x, y, w, h;
		window->winGetScreenPosition(&x, &y);
		window->winGetSize(&w, &h);
		const Int mouseX = (Short)LOLONGTOSHORT(mData1);
		const Int count = GadgetComboBoxGetLength(window);
		Int picked = -1;
		if (window == theDsTeams)
			picked = dsTeamsPicked();
		else if (window == theAodLevel)
			picked = aodLevelPicked();
		else if (window == theKothTarget || window == theKothTime)
			picked = kothPicked(window);
		else
			GadgetComboBoxGetSelectedPos(window, &picked);
		Int pick = picked;
		if (window->winGetDrawFunc() == drawRuleSegments)
		{
			const Int keys = min(count, (Int)RULE_WORDS - 1);
			for (Int k = 0; k < keys; ++k)
				if (mouseX >= ruleKeyLeft(x, w, keys, k) && mouseX < ruleKeyLeft(x, w, keys, k + 1))
					pick = ruleItem(window, k, keys);
		}
		else
		{
			const Int arrow = ruleArrow(w);
			if (mouseX < x + arrow)
				pick = max(0, picked - 1);
			else if (mouseX >= x + w - arrow)
				pick = min(count - 1, picked + 1);
		}
		if (pick >= 0 && pick != picked && window == theDsTeams)
			dsChooseSize(pick + 1);
		else if (pick >= 0 && pick != picked && window == theAodLevel)
			aodSetLevel(pick);
		else if (pick >= 0 && pick != picked && (window == theKothTarget || window == theKothTime))
			kothPick(window, pick);
		else if (pick >= 0 && pick != picked)
			GadgetComboBoxSetSelectedPos(window, pick);
		return MSG_HANDLED;
	}

	WindowMsgHandledType ruleSwitchInput(GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
	{
		if (msg == GWM_LEFT_UP || msg == GWM_LEFT_DRAG)
			return MSG_HANDLED;
		if (msg != GWM_LEFT_DOWN)
			return msg == GWM_MOUSE_ENTERING || msg == GWM_MOUSE_LEAVING ? GadgetCheckBoxInput(window, msg, mData1, mData2) : MSG_IGNORED;
		if (!BitTest(window->winGetStatus(), WIN_STATUS_ENABLED))
			return MSG_HANDLED;
		Int x, y, w, h;
		window->winGetScreenPosition(&x, &y);
		window->winGetSize(&w, &h);
		const Bool on = (Short)LOLONGTOSHORT(mData1) >= x + w / 2;
		if (window == theDsMixed)
			dsSetMixed(on);
		else if (on != GadgetCheckBoxIsChecked(window))
			GadgetCheckBoxSetChecked(window, on);
		return MSG_HANDLED;
	}

	/// a rule's window in the room's keys: the combos with a short list segmented, the long ones
	/// steppers, a check box Off and On, a label its capitals
	void styleRoomRule(GameWindow *window)
	{
		if (window == NULL)
			return;
		if (ruleKey(window, 0) < 0)
		{
			if (theRuleCount >= RULE_CONTROLS)
				return;
			theRules[theRuleCount++] = window;
		}
		if (BitTest(window->winGetStyle(), GWS_CHECK_BOX))
		{
			window->winSetDrawFunc(drawRuleSwitch);
			window->winSetInputFunc(ruleSwitchInput);
			return;
		}
		if (BitTest(window->winGetStyle(), GWS_STATIC_TEXT))
		{
			window->winSetDrawFunc(drawRuleLabelWindow);
			return;
		}
		if (!BitTest(window->winGetStyle(), GWS_COMBO_BOX))
			return;
		// the field and the caret stay, hidden, so the combo keeps its pick, its list and its messages
		GameWindow *parts[] = { GadgetComboBoxGetEditBox(window), GadgetComboBoxGetDropDownButton(window) };
		for (Int p = 0; p < (Int)ARRAY_SIZE(parts); ++p)
			if (parts[p] && !parts[p]->winIsHidden())
				parts[p]->winHide(TRUE);
		AsciiString name = TheNameKeyGenerator->keyToName((NameKeyType)window->winGetWindowId());
		const Bool segmented = name.endsWith(":ComboBoxGameSpeed") || name.endsWith(":ComboBoxSuperweapons") || name.endsWith(":ComboBoxIncomeSharing")
			|| name.endsWith(":ComboBoxDirectStrikeTeams") || name.endsWith(":ComboBoxKothTarget") || name.endsWith(":ComboBoxKothTime");
		if (name.endsWith(":ComboBoxSuperweapons"))
			theRuleSuperweapons = window;
		else if (name.endsWith(":ComboBoxIncomeSharing"))
			theRuleIncome = window;
		else if (name.endsWith(":ComboBoxPeaceTime"))
			theRulePeace = window;
		window->winSetDrawFunc(segmented ? drawRuleSegments : drawRuleStepper);
		window->winSetInputFunc(ruleComboInput);
	}

	/// a rule's cell: its label in the band over its keys (a check box draws its own), RULE_BAND tall
	const Int RULE_BAND = 22, RULE_BOX = 48, RULE_ROW = RULE_BAND + RULE_BOX + 12, RULE_CELL_GAP = 16;
	GameWindow *roomWindow(const char *layoutFilename, const char *name);
	void placeRuleCell(const char *label, const char *control, Int left, Int top, Int right)
	{
		if (theRoomLayout == NULL)
			return;
		if (label)
			roomPlace(roomWindow(theRoomLayout, label), left, top, right, top + RULE_BAND);
		roomPlace(roomWindow(theRoomLayout, control), left, top + RULE_BAND, right, top + RULE_BAND + RULE_BOX);
	}

	/// the Art of Defense room keeps game speed alone of the classic rules (FitLobbyRoomMap parks the rest): across
	/// the column's first row, its difficulty across the second
	void placeAodRules(void)
	{
		const Int top = 542;
		const Int rowPitch = 74;
		placeRuleCell("LabelGameSpeed", "ComboBoxGameSpeed", ROOM_COLUMN_LEFT, top, ROOM_RIGHT);
		placeRuleCell("LabelAodLevel", "ComboBoxAodLevel", ROOM_COLUMN_LEFT, top + rowPitch, ROOM_RIGHT);
	}

	/// the difficulty shows in an Art of Defense room alone, the host's to change; every refresh asks, and places the
	/// room's rules, since a room that never fits its map preview (a headless one, a joiner's before the map is in)
	/// never reached placeAodRules through FitLobbyRoomMap and left the row on its cloned place over game speed
	void aodLevelParts(void)
	{
		const Bool aod = theRoomGame != NULL && IsAodMap(theRoomGame->getMap());
		GameWindow *own[] = { theAodLevelLabel, theAodLevel };
		for (Int i = 0; i < (Int)ARRAY_SIZE(own); ++i)
			if (own[i] && own[i]->winIsHidden() == aod)
				own[i]->winHide(!aod);
		if (!aod)
			return;
		placeAodRules();
		if (theAodLevel && (BitTest(theAodLevel->winGetStatus(), WIN_STATUS_ENABLED) != 0) != roomHost())
			theAodLevel->winEnable(roomHost());
	}

	/// two to a row from 542: game speed and cash, the two hill rules, superweapons and income sharing, the unit
	/// limit and Extreme AI; FitKothRoom pins what is parked
	void placeKothRules(void)
	{
		static const char *const rules[8][2] = { { "LabelGameSpeed", "ComboBoxGameSpeed" }, { "StartingCashLabel", "ComboBoxStartingCash" },
			{ "LabelKothTarget", "ComboBoxKothTarget" }, { "LabelKothTime", "ComboBoxKothTime" },
			{ "LabelSuperweapons", "ComboBoxSuperweapons" }, { "LabelIncomeSharing", "ComboBoxIncomeSharing" },
			{ "LabelUnitLimit", "ComboBoxUnitLimit" }, { NULL, "CheckBoxExtremeAI" } };
		const Int top = 542;
		const Int rowPitch = 74;
		const Int split = ROOM_COLUMN_LEFT + (ROOM_RIGHT - ROOM_COLUMN_LEFT - RULE_CELL_GAP) / 2;
		// core 4 KotH/DM rules stay in the right column above always-visible chat; the remaining 4 stay in RulesModal
		for (Int r = 0; r < 4; ++r)
			placeRuleCell(rules[r][0], rules[r][1], r % 2 == 0 ? ROOM_COLUMN_LEFT : split + RULE_CELL_GAP, top + (r / 2) * rowPitch,
				r % 2 == 0 ? split : ROOM_RIGHT);
	}

	/// the hill rules show in a King of the Hill room alone, the host's to change; the rules FitKothRoom pins are
	/// parked and the map is the mode's, so no Select Map and no presets.  A Deathmatch room shows the same rows with
	/// its own figures and keeps Select Map: any map plays
	void kothRoomParts(void)
	{
		const Bool deathmatch = roomDeathmatch();
		const Bool koth = roomKoth() || deathmatch;
		GameWindow *own[] = { theKothTargetLabel, theKothTarget, theKothTimeLabel, theKothTime };
		for (Int i = 0; i < (Int)ARRAY_SIZE(own); ++i)
			if (own[i] && own[i]->winIsHidden() == koth)
				own[i]->winHide(!koth);
		if (!koth || theRoomLayout == NULL)
			return;
		fillKothRules(deathmatch);
		if (!deathmatch && theRoomSelectMap && !theRoomSelectMap->winIsHidden())
			theRoomSelectMap->winHide(TRUE);
		if (theRoomPresets && !theRoomPresets->winIsHidden())
			theRoomPresets->winHide(TRUE);
		static const char *const pinned[] = { "LabelPeaceTime", "ComboBoxPeaceTime", "LabelSupplyPileLimit", "ComboBoxSupplyPileLimit",
			"LabelTechRespawn", "ComboBoxTechRespawn", "CheckBoxProRules", "CheckBoxDayNight", "CheckBoxSupplyRegrow", "CheckBoxAISurrender", "CheckBoxFearlessAI", "CheckBoxCaptain",
			"CheckBoxSmallMap" };
		for (Int i = 0; i < (Int)ARRAY_SIZE(pinned); ++i)
			roomPark(roomWindow(theRoomLayout, pinned[i]));
		placeKothRules();
		for (Int i = 1; i < (Int)ARRAY_SIZE(own); i += 2)
			if (own[i] && (BitTest(own[i]->winGetStatus(), WIN_STATUS_ENABLED) != 0) != roomHost())
				own[i]->winEnable(roomHost());
	}

	/* What a Direct Strike room shows of the classic one, on every refresh.  Its map is the mode's island: no
		 Select Map, no presets.  Its rules are what the steel lobby offered: game speed across the column's first
		 row, the team size and Mixed under it; the rules FitDirectStrikeRoom pins and the ones it leaves alone (cash,
		 superweapons) stay off it, as they did.  A seat's
		 team is its seat's, so the team boxes read only; a player moves by an open seat's row, a team's head or
		 the map's start spots.  Any other room keeps the two Direct Strike rules hidden. */
	void directStrikeRoomParts(void)
	{
		const Bool ds = roomDirectStrike();
		GameWindow *own[] = { theDsTeamsLabel, theDsTeams, theDsMixed };
		for (Int i = 0; i < (Int)ARRAY_SIZE(own); ++i)
			if (own[i] && own[i]->winIsHidden() == ds)
				own[i]->winHide(!ds);
		if (!ds || theRoomLayout == NULL)
			return;
		const Bool host = roomHost();
		GameWindow *keys[] = { theDsTeams, theDsMixed };
		for (Int i = 0; i < (Int)ARRAY_SIZE(keys); ++i)
			if (keys[i] && BitTest(keys[i]->winGetStatus(), WIN_STATUS_ENABLED) != host)
				keys[i]->winEnable(host);
		if (theRoomSelectMap && !theRoomSelectMap->winIsHidden())
			theRoomSelectMap->winHide(TRUE);
		if (theRoomPresets && !theRoomPresets->winIsHidden())
			theRoomPresets->winHide(TRUE);
		static const char *const off[] = { "StartingCashLabel", "ComboBoxStartingCash", "LabelSuperweapons", "ComboBoxSuperweapons",
			"LabelIncomeSharing", "ComboBoxIncomeSharing", "LabelPeaceTime", "ComboBoxPeaceTime", "LabelSupplyPileLimit",
			"ComboBoxSupplyPileLimit", "LabelTechRespawn", "ComboBoxTechRespawn", "LabelUnitLimit", "ComboBoxUnitLimit", "CheckBoxProRules", "CheckBoxDayNight",
			"CheckBoxSupplyRegrow", "CheckBoxExtremeAI", "CheckBoxAISurrender", "CheckBoxFearlessAI", "CheckBoxCaptain", "CheckBoxSmallMap" };
		for (Int i = 0; i < (Int)ARRAY_SIZE(off); ++i)
			roomPark(roomWindow(theRoomLayout, off[i]));
		const Int top = 542;
		const Int split = ROOM_COLUMN_LEFT + (ROOM_RIGHT - ROOM_COLUMN_LEFT - RULE_CELL_GAP) / 2;
		placeRuleCell("LabelGameSpeed", "ComboBoxGameSpeed", ROOM_COLUMN_LEFT, top, ROOM_RIGHT);
		placeRuleCell("LabelDirectStrikeTeams", "ComboBoxDirectStrikeTeams", ROOM_COLUMN_LEFT, top + RULE_ROW, split);
		placeRuleCell(NULL, "CheckBoxDirectStrikeMixed", split + RULE_CELL_GAP, top + RULE_ROW, ROOM_RIGHT);
		for (Int row = 0; row < theRoomRowCount; ++row)
			if (theRoomRows[row].team && BitTest(theRoomRows[row].team->winGetStatus(), WIN_STATUS_ENABLED))
				theRoomRows[row].team->winEnable(FALSE);
		const UnicodeString island = TheGameText->fetch("GUI:DirectStrikeMap");
		if (theRoomMapName && GadgetStaticTextGetText(theRoomMapName) != island)
			GadgetStaticTextSetText(theRoomMapName, island);
	}

	/// the skirmish room's PRESET field in the header: a combo's look over the presets key
	void drawRoomPresetField(GameWindow *window, WinInstanceData *instData)
	{
		Int x, y, w, h;
		window->winGetScreenPosition(&x, &y);
		window->winGetSize(&w, &h);
		const Bool enabled = BitTest(window->winGetStatus(), WIN_STATUS_ENABLED);
		const Bool hovered = enabled && BitTest(instData->getState(), WIN_STATE_HILITED);
		TheDisplay->drawFillRect(x, y, w, h, GameMakeColor(0, 0, 0, 120));
		TheDisplay->drawOpenRect(x, y, w, h, 1.0f, hovered ? UIStyle::EDGE_LIT : UIStyle::FRAME);
		const Int caretWidth = h;
		IRegion2D caret;
		caret.lo.x = x + w - caretWidth;
		caret.lo.y = y;
		caret.hi.x = x + w;
		caret.hi.y = y + h;
		UIStyle::caretBlock(caret, hovered);
		DisplayString *words = instData->getTextDisplayString();
		if (words && words->getTextLength())
		{
			GameFont *body = LobbyMenuFont(UIStyle::MENU_TEXT_BODY);
			if (words->getFont() != body)
				words->setFont(body);
			const Int inset = roomPx(10);
			Int tw, th;
			words->getSize(&tw, &th);
			words->draw(x + inset, y + (h - th) / 2, enabled ? UIStyle::INK : UIStyle::MUTED, GameMakeColor(0, 0, 0, 160));
		}
	}

	/// a record or presets box over the room: frame A on its glass
	void drawRoomBox(GameWindow *window, WinInstanceData *)
	{
		Int x, y, w, h;
		window->winGetScreenPosition(&x, &y);
		window->winGetSize(&w, &h);
		IRegion2D box;
		box.lo.x = x;
		box.lo.y = y;
		box.hi.x = x + w;
		box.hi.y = y + h;
		UIStyle::glass(box, 220);
		UIStyle::frameA(box);
	}

	// ---- two-layer rules modal, quick rule presets, and active non-default badges ----
	enum { RULE_PRESET_COUNT = 4 };
	GameWindow *theRoomMoreRules = NULL;
	GameWindow *theRoomRulesVeil = NULL;
	GameWindow *theRoomRulesModal = NULL;
	GameWindow *theRoomRulesClose = NULL;
	GameWindow *theRoomRulePresets[RULE_PRESET_COUNT] = { NULL, NULL, NULL, NULL };
	NameKeyType theRoomMoreRulesID = NAMEKEY_INVALID;
	NameKeyType theRoomRulesCloseID = NAMEKEY_INVALID;
	NameKeyType theRoomRulePresetIDs[RULE_PRESET_COUNT] = { NAMEKEY_INVALID, NAMEKEY_INVALID, NAMEKEY_INVALID, NAMEKEY_INVALID };

	Int activeRulePreset(void)
	{
		if (theRoomGame == NULL)
			return -1;
		const UnsignedInt cash = theRoomGame->getStartingCash().countMoney();
		const Int sw = theRoomGame->getSuperweaponRestriction();
		const Int peace = theRoomKind == ROOM_SKIRMISH ? 0 : theRoomGame->getPeaceTime();
		const Bool pro = theRoomKind == ROOM_SKIRMISH ? FALSE : theRoomGame->getProRules();
		const Bool common = theRoomGame->getSupplyPileLimit() == 0
			&& theRoomGame->getTechRespawn() == 0
			&& theRoomGame->getIncomeSharing() == 0
			&& theRoomGame->getUnitLimit() == 0
			&& theRoomGame->getSupplyRegrow()
			&& !theRoomGame->getExtremeAI()
			&& theRoomGame->getAISurrender()
			&& !theRoomGame->getFearlessAI();
		if (!common)
			return -1;
		if (cash == 10000 && sw == SUPERWEAPONS_ALLOW && peace == 0 && !pro && !theRoomGame->getDayNight())
			return 0;
		if (cash == 25000 && sw == SUPERWEAPONS_ALLOW && (theRoomKind == ROOM_SKIRMISH || peace == 10) && !pro && !theRoomGame->getDayNight())
			return 1;
		if (cash == 10000 && sw == SUPERWEAPONS_LIMIT && peace == 0 && (theRoomKind == ROOM_SKIRMISH || pro) && !theRoomGame->getDayNight())
			return 2;
		if (cash == 50000 && sw == SUPERWEAPONS_ALLOW && peace == 0 && !pro && theRoomGame->getDayNight())
			return 3;
		return -1;
	}

	void refreshRulePresetHighlight(void)
	{
		const Int active = activeRulePreset();
		for (Int i = 0; i < RULE_PRESET_COUNT; ++i)
			if (theRoomRulePresets[i])
				UIStyle::setMenuKey(theRoomRulePresets[i], i == active);
	}

	void showRulesModal(Bool show)
	{
		if (theRoomRulesModal == NULL || theRoomRulesVeil == NULL)
			return;
		if (show)
		{
			theRoomRulesVeil->winBringToTop();
			theRoomRulesModal->winBringToTop();
			const Bool host = roomHost();
			for (Int i = 0; i < RULE_PRESET_COUNT; ++i)
				if (theRoomRulePresets[i])
					theRoomRulePresets[i]->winEnable(host);
			refreshRulePresetHighlight();
		}
		theRoomRulesVeil->winHide(!show);
		theRoomRulesModal->winHide(!show);
	}

	WindowMsgHandledType rulesVeilInput(GameWindow *, UnsignedInt msg, WindowMsgData, WindowMsgData)
	{
		if (msg == GWM_LEFT_DOWN || msg == GWM_RIGHT_DOWN)
			showRulesModal(FALSE);
		return MSG_HANDLED;
	}

	UnicodeString ruleComboPickedText(const char *name);

	void drawRulesModal(GameWindow *window, WinInstanceData *instData)
	{
		drawRoomBox(window, instData);
		refreshRulePresetHighlight();
		// lit header rule under title, foot rule above Close, and 3 category column heads
		roomFill(392, 238, 1528, 240, UIStyle::withAlpha(UIStyle::EDGE_LIT, 170));
		roomFill(392, 796, 1528, 797, UIStyle::withAlpha(UIStyle::FRAME, 130));
		// live core-rules summary beside the 4 preset buttons so preset changes are immediately visible
		if (theRoomGame != NULL)
		{
			UnicodeString summary;
			const UnicodeString cash = ruleComboPickedText("ComboBoxStartingCash");
			const UnicodeString speed = ruleComboPickedText("ComboBoxGameSpeed");
			const UnicodeString sw = ruleComboPickedText("ComboBoxSuperweapons");
			const UnicodeString peace = theRoomKind != ROOM_SKIRMISH ? ruleComboPickedText("ComboBoxPeaceTime") : UnicodeString::TheEmptyString;
			if (!speed.isEmpty())
				summary.concat(speed);
			if (!cash.isEmpty())
			{
				if (!summary.isEmpty()) summary.concat(u"  \u00B7  ");
				summary.concat(cash);
			}
			if (!sw.isEmpty())
			{
				if (!summary.isEmpty()) summary.concat(u"  \u00B7  ");
				summary.concat(sw);
			}
			if (!peace.isEmpty())
			{
				if (!summary.isEmpty()) summary.concat(u"  \u00B7  ");
				summary.concat(peace);
			}
			if (!summary.isEmpty())
			{
				GameFont *hintFont = LobbyMenuFont(UIStyle::MENU_TEXT_HINT, FALSE);
				roomDraw(TEXT_BADGES + BADGE_MAX - 1, UIStyle::fitText(summary, hintFont, roomPx(376)), hintFont, 1524, 271, UIStyle::MUTED, 2);
			}
		}
		GameFont *catFont = LobbyMenuFont(UIStyle::MENU_TEXT_LABEL, TRUE);
		static const char *const cats[3] = { "GUI:RoomRulesCatEconomy", "GUI:RoomRulesCatCombat", "GUI:RoomRulesCatAI" };
		static const Int catX[3] = { 392, 780, 1168 };
		for (Int c = 0; c < 3; ++c)
		{
			UIStyle::columnHeadAt(roomText(TEXT_RULES_CAT + c, TheGameText->fetch(cats[c]), catFont),
				roomX(catX[c]), roomY(316, catX[c]), UIStyle::ACTIVE);
			roomFill(catX[c], 328, catX[c] + 352, 329, UIStyle::withAlpha(UIStyle::FRAME, 140));
		}
	}

	void setRuleComboPos(const char *name, Int pos)
	{
		if (theRoomLayout == NULL)
			return;
		GameWindow *box = roomWindow(theRoomLayout, name);
		if (box == NULL || !BitTest(box->winGetStatus(), WIN_STATUS_ENABLED))
			return;
		const Int count = GadgetComboBoxGetLength(box);
		if (pos < 0 || pos >= count)
			return;
		Int cur = -1;
		GadgetComboBoxGetSelectedPos(box, &cur);
		if (cur != pos)
			GadgetComboBoxSetSelectedPos(box, pos, FALSE);
	}

	void setRuleComboByData(const char *name, intptr_t data)
	{
		if (theRoomLayout == NULL)
			return;
		GameWindow *box = roomWindow(theRoomLayout, name);
		if (box == NULL || !BitTest(box->winGetStatus(), WIN_STATUS_ENABLED))
			return;
		const Int count = GadgetComboBoxGetLength(box);
		for (Int i = 0; i < count; ++i)
		{
			if ((intptr_t)GadgetComboBoxGetItemData(box, i) == data)
			{
				setRuleComboPos(name, i);
				return;
			}
		}
	}

	void setRuleCheck(const char *name, Bool on)
	{
		if (theRoomLayout == NULL)
			return;
		GameWindow *cb = roomWindow(theRoomLayout, name);
		if (cb == NULL || !BitTest(cb->winGetStatus(), WIN_STATUS_ENABLED))
			return;
		// GadgetCheckBoxSetChecked already dispatches GBM_SELECTED to its owner
		if (GadgetCheckBoxIsChecked(cb) != on)
			GadgetCheckBoxSetChecked(cb, on);
	}

	void applyRulePreset(Int preset)
	{
		if (!roomHost() || theRoomLayout == NULL)
			return;
		// 0: Standard, 1: No Rush 10m ($25k), 2: Pro ($10k, 1 SW, Pro Rules), 3: 50k Chaos ($50k, Day/Night)
		setRuleComboByData("ComboBoxGameSpeed", 100);
		setRuleComboByData("ComboBoxSupplyPileLimit", 0);
		setRuleComboByData("ComboBoxTechRespawn", 0);
		setRuleComboByData("ComboBoxIncomeSharing", 0);
		setRuleComboByData("ComboBoxUnitLimit", 0);
		setRuleCheck("CheckBoxSupplyRegrow", TRUE);
		setRuleCheck("CheckBoxDayNight", preset == 3);
		setRuleCheck("CheckBoxExtremeAI", FALSE);
		setRuleCheck("CheckBoxAISurrender", TRUE);
		setRuleCheck("CheckBoxFearlessAI", FALSE);
		setRuleCheck("CheckBoxProRules", preset == 2);
		if (preset == 0)
		{
			setRuleComboByData("ComboBoxStartingCash", 10000);
			setRuleComboByData("ComboBoxSuperweapons", SUPERWEAPONS_ALLOW);
			setRuleComboByData("ComboBoxPeaceTime", 0);
		}
		else if (preset == 1)
		{
			setRuleComboByData("ComboBoxStartingCash", 25000);
			setRuleComboByData("ComboBoxSuperweapons", SUPERWEAPONS_ALLOW);
			setRuleComboByData("ComboBoxPeaceTime", 10);
		}
		else if (preset == 2)
		{
			setRuleComboByData("ComboBoxStartingCash", 10000);
			setRuleComboByData("ComboBoxSuperweapons", SUPERWEAPONS_LIMIT);
			setRuleComboByData("ComboBoxPeaceTime", 0);
		}
		else if (preset == 3)
		{
			setRuleComboByData("ComboBoxStartingCash", 50000);
			setRuleComboByData("ComboBoxSuperweapons", SUPERWEAPONS_ALLOW);
			setRuleComboByData("ComboBoxPeaceTime", 0);
		}
		refreshRulePresetHighlight();
	}

	UnicodeString ruleComboPickedText(const char *name)
	{
		if (theRoomLayout == NULL)
			return UnicodeString::TheEmptyString;
		GameWindow *box = roomWindow(theRoomLayout, name);
		if (box == NULL)
			return UnicodeString::TheEmptyString;
		return GadgetComboBoxGetText(box);
	}

	void drawActiveRuleBadges(void)
	{
		if (theRoomGame == NULL)
			return;
		UnicodeString badges[BADGE_MAX];
		Int count = 0;
		auto pushBadge = [&](const UnicodeString &text) {
			if (count < BADGE_MAX && !text.isEmpty())
				badges[count++] = text;
		};
		auto pushFormatted = [&](const char *key, const UnicodeString &val) {
			if (count >= BADGE_MAX || val.isEmpty())
				return;
			UnicodeString out;
			out.format(TheGameText->fetch(key).str(), val.str());
			badges[count++] = out;
		};

		if (theRoomGame->getSupplyPileLimit() > 0)
			pushFormatted("GUI:RuleBadgeSupply", ruleComboPickedText("ComboBoxSupplyPileLimit"));
		if (!theRoomGame->getSupplyRegrow())
			pushBadge(TheGameText->fetch("GUI:RuleBadgeNoRegrow"));
		if (theRoomGame->getTechRespawn() > 0)
			pushFormatted("GUI:RuleBadgeTech", ruleComboPickedText("ComboBoxTechRespawn"));
		if (theRoomGame->getIncomeSharing() > 0)
			pushFormatted("GUI:RuleBadgeIncome", ruleComboPickedText("ComboBoxIncomeSharing"));
		if (theRoomGame->getUnitLimit() > 0)
			pushFormatted("GUI:RuleBadgeUnitLimit", ruleComboPickedText("ComboBoxUnitLimit"));
		if (theRoomGame->getDayNight())
			pushBadge(TheGameText->fetch("GUI:RuleBadgeDayNight"));
		if (theRoomGame->getExtremeAI())
			pushBadge(TheGameText->fetch("GUI:RuleBadgeExtremeAI"));
		if (!theRoomGame->getAISurrender())
			pushBadge(TheGameText->fetch("GUI:RuleBadgeNoSurrender"));
		if (theRoomGame->getFearlessAI())
			pushBadge(TheGameText->fetch("GUI:RuleBadgeFearlessAI"));
		if (theRoomKind != ROOM_SKIRMISH && theRoomGame->getProRules())
			pushBadge(TheGameText->fetch("GUI:RuleBadgeProRules"));

		if (count == 0)
			return;

		GameFont *font = LobbyMenuFont(UIStyle::MENU_TEXT_LABEL, FALSE);
		const IRegion2D strip = LobbyRoomRect(ROOM_COLUMN_LEFT, 690, ROOM_RIGHT, 716);
		const Int padX = max(4, roomPx(8)), gapX = max(3, roomPx(6));
		const Int chipH = max(16, strip.hi.y - strip.lo.y);
		const Int maxRows = theRoomKind == ROOM_SKIRMISH ? 2 : 1;
		Int curX = strip.lo.x, curY = strip.lo.y, row = 0;
		for (Int i = 0; i < count; ++i)
		{
			DisplayString *s = roomText(TEXT_BADGES + i, badges[i], font);
			if (s == NULL)
				continue;
			Int tw = 0, th = 0;
			s->getSize(&tw, &th);
			const Int chipW = tw + 2 * padX;
			if (curX + chipW > strip.hi.x && curX > strip.lo.x)
			{
				if (++row >= maxRows)
				{
					// show "+N" overflow pill on remaining badges
					UnicodeString more;
					more.format(u"+%d", count - i);
					DisplayString *ms = roomText(TEXT_BADGES + BADGE_MAX - 1, more, font);
					if (ms)
					{
						Int mw = 0, mh = 0;
						ms->getSize(&mw, &mh);
						const Int mW = mw + 2 * padX;
						const Int mX = min(curX, strip.hi.x - mW);
						TheDisplay->drawFillRect(mX, curY, mW, chipH, GameMakeColor(0, 0, 0, 170));
						TheDisplay->drawOpenRect(mX, curY, mW, chipH, 1.0f, UIStyle::EDGE_LIT);
						ms->draw(mX + padX, curY + (chipH - mh) / 2, UIStyle::EDGE_LIT, GameMakeColor(0, 0, 0, 160));
					}
					break;
				}
				curX = strip.lo.x;
				curY += chipH + max(3, roomPx(6));
			}
			const Int drawW = min(chipW, strip.hi.x - curX);
			TheDisplay->drawFillRect(curX, curY, drawW, chipH, GameMakeColor(0, 0, 0, 160));
			TheDisplay->drawOpenRect(curX, curY, drawW, chipH, 1.0f, UIStyle::EDGE);
			s->draw(curX + padX, curY + (chipH - th) / 2, UIStyle::INK, GameMakeColor(0, 0, 0, 160));
			curX += drawW + gapX;
		}
	}

	/// RULES and CHAT: the open one is the disabled one (showLobbySettings), drawn lit; CHAT closed
	/// counts the lines it has not shown
	void drawRoomTab(GameWindow *window, WinInstanceData *instData)
	{
		Int x, y, w, h;
		window->winGetScreenPosition(&x, &y);
		window->winGetSize(&w, &h);
		IRegion2D box;
		box.lo.x = x;
		box.lo.y = y;
		box.hi.x = x + w;
		box.hi.y = y + h;
		const Bool open = !BitTest(window->winGetStatus(), WIN_STATUS_ENABLED);
		DisplayString *label = instData->getTextDisplayString();
		// the chat's own tab while the chat is closed counts the lines that came since it was open
		Int unread = 0;
		if (theRoomChat && window == theLobbyOtherTab && theRoomChat->winIsHidden() && label && !open)
			unread = max(0, GadgetListBoxGetNumEntries(theRoomChat) - theRoomChatSeen);
		if (theRoomChat && !theRoomChat->winIsHidden())
			theRoomChatSeen = GadgetListBoxGetNumEntries(theRoomChat);
		UIStyle::menuTab(box, label, open, !open && BitTest(instData->getState(), WIN_STATE_HILITED), unread);
	}

	void drawRoomChevrons(Int x, Int middle, Bool up)
	{
		const Int size = roomPx(8);
		const Int cx = roomX(x), cy = roomY(middle, x);
		const Real line = (Real)max(1, roomPx(2));
		for (Int i = 0; i < 2; ++i)
		{
			const Int left = cx + i * (size + roomPx(3));
			const Int tip = up ? cy - size / 2 : cy + size / 2;
			const Int base = up ? cy + size / 2 : cy - size / 2;
			TheDisplay->drawLine(left, base, left + size / 2, tip, line, UIStyle::EDGE_LIT);
			TheDisplay->drawLine(left + size / 2, tip, left + size, base, line, UIStyle::EDGE_LIT);
		}
	}

	UnicodeString roomCountText(const char *key, Int count)
	{
		UnicodeString words;
		words.format(TheGameText->fetch(key).str(), count);
		return words;
	}

	/// a group's head: TEAM n or the no-team words, the seat count, a faint rule
	void drawRoomHead(Int index, const LobbyRoomItem &item, Int top)
	{
		const Int middle = top + item.height / 2 + 2;
		UnicodeString name;
		if (item.group >= 0)
			name = roomCountText("GUI:RoomTeam", item.group + 1);
		else if (IsAodMap(theRoomGame->getMap()) || roomCoop())
			name = TheGameText->fetch("GUI:RoomAodTeam");	// every seat plays together, a co-op room's on one country
		else
			name = TheGameText->fetch(item.group == LOBBY_GROUP_ALONE ? "GUI:RoomNoTeam" : "GUI:RoomNoTeamYet");
		GameFont *label = LobbyMenuFont(UIStyle::MENU_TEXT_LABEL, TRUE);
		const Int nameX = ROOM_LEFT + 8;
		const Int nameLeft = roomX(nameX);
		const Int nameW = roomDraw(TEXT_GROUPS + 2 * index, name, label, nameX, middle, UIStyle::INK);
		const UnicodeString seats = roomCountText(item.count == 1 ? "GUI:RoomSeat" : "GUI:RoomSeats", item.count);
		const Int seatsX = nameLeft + nameW + roomPx(14);
		DisplayString *s = roomText(TEXT_GROUPS + 2 * index + 1, seats, label);
		Int w, h;
		s->getSize(&w, &h);
		s->draw(seatsX, roomY(middle) - h / 2, UIStyle::MUTED, GameMakeColor(0, 0, 0, 160));
		const Int ruleX = seatsX + w + roomPx(16);
		// a One Flag team's head holds the team's boxes from the army's column: the rule stops short of them
		const Int ruleEnd = roomCaptain() && item.group >= 0 ? roomX(460 - 16) : roomX(ROOM_CELLS_RIGHT);
		TheDisplay->drawFillRect(ruleX, roomY(middle), max(0, ruleEnd - ruleX), 1, UIStyle::withAlpha(UIStyle::FRAME, 110));
	}

	/* A seat's row, one line of boxes whatever sits there, its gaps on the 8 px grid down the whole list:
		 every box 40 tall from +8 (16 to the next row's, 48 across a team's head), all in body type; a
		 computer's level and its personality side by side in the player cell; the portrait at the row's
		 left, the online ping light in its corner.  Board pixels at 1080. */
	const Int ROW_BOX_TOP = 8, ROW_BOX_HEIGHT = 40;
	const Int ROW_PORTRAIT_LEFT = 96, ROW_PORTRAIT_SIZE = 44;
	const Int ROOM_PLAYER_LEFT = 152, ROOM_PLAYER_RIGHT = 444;
	const Int ROOM_LEVEL_RIGHT = 292;	///< a computer's level; its personality from 8 after it to the cell's right
	const Int AOD_ROW_COLOUR_LEFT = 912;	///< the Art of Defense row: army to 16 before it, colour from it to the row's right

	/// a seat's row: its wash, the slot's number, the army's portrait or an open seat's empty frame
	void drawRoomSeat(Int index, const LobbyRoomItem &item, Int top)
	{
		const GameSlot *slot = roomSlot(item.slot);
		if (slot == NULL)
			return;
		const Bool network = theRoomKind != ROOM_SKIRMISH;
		const Bool local = item.slot == theRoomGame->getLocalSlotNum();
		const Bool ready = network && slot->isHuman() && item.slot != 0 && slot->isAccepted();
		IRegion2D row = LobbyRoomRect(ROOM_LEFT, top + 3, ROOM_SEAT_COLUMN_RIGHT - 24, top + item.height - 3);
		if (ready)
			TheDisplay->drawFillRect(row.lo.x, row.lo.y, row.hi.x - row.lo.x, row.hi.y - row.lo.y, GameMakeColor(22, 74, 40, 150));
		const Bool moved = item.slot == theRoomMoved && Clock_Milliseconds() < theRoomMovedUntil;
		UIStyle::menuRow(row, local ? UIStyle::ROW_LOCAL : moved ? UIStyle::ROW_HOVER : UIStyle::ROW_PLAIN, index % 2 == 1);

		const Int middle = top + item.height / 2;
		UnicodeString number;
		number.format(u"%d", item.slot + 1);
		const Int key = TEXT_ROWS + TEXT_ROW_KEYS * (item.slot % MAX_SLOTS);
		roomDraw(key + TEXT_ROW_NUMBER, number, LobbyMenuFont(UIStyle::MENU_TEXT_BODY), ROOM_LEFT + 17, middle, UIStyle::MUTED, 1);

		// the portrait, sized to the row (44 normal, 34 compact occupied, 26 compact empty)
		const Int portraitSize = item.height <= 36 ? 26 : item.height <= 44 ? 34 : (Int)ROW_PORTRAIT_SIZE;
		const Int portraitLeft = ROW_PORTRAIT_LEFT + (ROW_PORTRAIT_SIZE - portraitSize) / 2;
		const IRegion2D picture = LobbyRoomRect(portraitLeft, middle - portraitSize / 2,
			portraitLeft + portraitSize, middle + portraitSize / 2);
		const Int pw = picture.hi.x - picture.lo.x, ph = picture.hi.y - picture.lo.y;
		if (!slot->isOccupied())
		{
			const Color dash = UIStyle::withAlpha(UIStyle::FRAME, slot->isOpen() ? 200 : 90);
			const Int on = max(2, roomPx(4)), period = on + max(2, roomPx(4));
			for (Int d = 0; d < pw; d += period)
			{
				TheDisplay->drawFillRect(picture.lo.x + d, picture.lo.y, min(on, pw - d), 1, dash);
				TheDisplay->drawFillRect(picture.lo.x + d, picture.hi.y - 1, min(on, pw - d), 1, dash);
			}
			for (Int d = 0; d < ph; d += period)
			{
				TheDisplay->drawFillRect(picture.lo.x, picture.lo.y + d, 1, min(on, ph - d), dash);
				TheDisplay->drawFillRect(picture.hi.x - 1, picture.lo.y + d, 1, min(on, ph - d), dash);
			}
			return;
		}
		const Int pick = slot->getPlayerTemplate();
		const PlayerTemplate *army = pick >= 0 && pick < ThePlayerTemplateStore->getPlayerTemplateCount()
			? ThePlayerTemplateStore->getNthPlayerTemplate(pick) : NULL;
		const Image *portrait = army ? UIStyle::factionPortrait(army) : NULL;
		TheDisplay->drawFillRect(picture.lo.x, picture.lo.y, pw, ph, GameMakeColor(0, 0, 0, 170));
		if (portrait)
			UIStyle::coverImage(portrait, picture.lo.x, picture.lo.y, pw, ph);
		else
		{
			TheDisplay->drawOpenRect(picture.lo.x, picture.lo.y, pw, ph, 1.0f, UIStyle::FRAME);
			roomDraw(key + TEXT_ROW_UNKNOWN, UnicodeString(u"?"), LobbyMenuFont(UIStyle::MENU_TEXT_ROW_FIGURE),
				ROW_PORTRAIT_LEFT + ROW_PORTRAIT_SIZE / 2, middle - 1, UIStyle::INK, 1);
		}
		const Int stripe = max(2, roomPx(3));
		TheDisplay->drawFillRect(picture.lo.x, picture.hi.y - stripe, pw, stripe, LobbySeatColor(slot));
		// a network player's state stands in his name's box (drawRoomField)
	}

	// ---- the Apocalypse room's own parts (README-apocalypse-room.md) ----

	GameWindow *roomWindow(const char *layoutFilename, const char *name);

	Bool roomApocalypse(void)
	{
		return theRoomGame != NULL && IsApocalypseMap(theRoomGame->getMap());
	}

	/// the seats an Apocalypse room lists: the player alone in a skirmish, four in a network room
	Int apocRoomSeats(void)
	{
		return theRoomKind == ROOM_SKIRMISH ? (Int)APOCALYPSE_SKIRMISH_SEATS : (Int)APOCALYPSE_SEATS;
	}

	/// words from a screen x, centred on board y; their width on screen
	Int roomDrawAt(Int key, const UnicodeString &text, GameFont *font, Int screenX, Int middle, Color color)
	{
		DisplayString *s = roomText(key, text, font);
		if (s == NULL || text.isEmpty())
			return 0;
		Int w, h;
		s->getSize(&w, &h);
		s->draw(screenX, roomY(middle) - h / 2, color, GameMakeColor(0, 0, 0, 160));
		return w;
	}

	Int roomTextWidth(Int key, const UnicodeString &text, GameFont *font)
	{
		DisplayString *s = roomText(key, text, font);
		Int w = 0, h = 0;
		if (s && !text.isEmpty())
			s->getSize(&w, &h);
		return w;
	}

	void roomFrame(Int l, Int t, Int r, Int b, Color color)
	{
		const IRegion2D box = LobbyRoomRect(l, t, r, b);
		TheDisplay->drawOpenRect(box.lo.x, box.lo.y, max(1, box.hi.x - box.lo.x), max(1, box.hi.y - box.lo.y), 1.0f, color);
	}

	/// the seats the waves size for: humans and computers, the watchers left out
	Int apocSeated(void)
	{
		Int seated = 0;
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			const GameSlot *slot = theRoomGame->getConstSlot(i);
			if (slot && slot->isOccupied() && slot->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER)
				++seated;
		}
		return seated;
	}

	/// game seconds as the room's speed plays them on the wall, m:ss
	UnicodeString apocClock(Int gameSeconds)
	{
		Int speed = theRoomGame->getGameSpeedPercent();
		if (speed <= 0)
			speed = theRoomGame->getDefaultGameSpeedPercent();
		const Int wall = ApocalypseWallSeconds(gameSeconds, speed);
		UnicodeString clock;
		clock.format(u"%d:%02d", wall / 60, wall % 60);
		return clock;
	}

	/// a roster row's name as the game's strings give it, its template's name without one
	UnicodeString apocKindName(Int kind)
	{
		const ApocalypseKind &row = Apocalypse_kind(kind);
		const ThingTemplate *thing = TheThingFactory ? TheThingFactory->findTemplate(AsciiString(row.name), FALSE) : NULL;
		if (thing && !thing->getDisplayName().isEmpty())
			return thing->getDisplayName();
		UnicodeString name;
		name.translate(AsciiString(row.name));
		return name;
	}

	/// capitals tracked as the designs set them (14 px labels at 1.2), from a screen x, centred on board y; their width
	Int apocCaps(const UnicodeString &text, Int screenX, Int middle, Color color, Int px1080 = UIStyle::MENU_TEXT_LABEL,
		Real tracking = UIStyle::MENU_LABEL_TRACKING)
	{
		if (text.isEmpty())
			return 0;
		GameFont *font = LobbyMenuFont(px1080, TRUE);
		const Int h = TheWindowManager->winFontHeight(font);
		return UIStyle::drawTracked(text, font, screenX, roomY(middle) - h / 2, color, tracking);
	}

	Int apocCapsWidth(const UnicodeString &text, Int px1080 = UIStyle::MENU_TEXT_LABEL, Real tracking = UIStyle::MENU_LABEL_TRACKING)
	{
		return text.isEmpty() ? 0 : UIStyle::trackedWidth(text, LobbyMenuFont(px1080, TRUE), tracking);
	}

	/// a section's mark: the short lit bar before its head
	void apocMark(Int middle, Int height)
	{
		roomFill(ROOM_LEFT + 6, middle - height / 2, ROOM_LEFT + 9, middle + height / 2, UIStyle::EDGE);
	}

	/// SURVIVORS n / 4, then what the seats change, right-aligned on the rows' edge
	void drawApocalypseHead(Int top)
	{
		const Int middle = top + LOBBY_ROW_HEAD / 2 + 2;
		const Int key = TEXT_APOCALYPSE + APOC_HEAD;
		GameFont *note = LobbyMenuFont(UIStyle::MENU_TEXT_HINT);
		const Int seated = apocSeated();
		apocMark(middle, 16);
		const Int nameW = apocCaps(TheGameText->fetch("GUI:ApocalypseSurvivors"), roomX(ROOM_LEFT + 24), middle, UIStyle::INK);
		UnicodeString count;
		count.format(u"%d / %d", seated, apocRoomSeats());
		const Int countX = roomX(ROOM_LEFT + 24) + nameW + roomPx(12);
		const Int countW = roomDrawAt(key + 1, count, LobbyMenuFont(UIStyle::MENU_TEXT_BODY), countX, middle, UIStyle::INK);
		const Int health = Apocalypse_bossHealthPercent(max(1, seated));
		UnicodeString times;
		times.format(u"\x00D7%d.%d", health / 100, (health % 100) / 10);
		const UnicodeString words[3] = { TheGameText->fetch("GUI:ApocalypseAllied"), TheGameText->fetch("GUI:ApocalypseWaves"),
			TheGameText->fetch("GUI:ApocalypseBossHealth") };
		const UnicodeString notes[3] = { TheGameText->fetch("GUI:ApocalypseAlliedNote"),
			roomCountText("GUI:ApocalypseWavesNote", max(1, seated)), times };
		Int x = roomX(APOC_RIGHT);
		for (Int f = 2; f >= 0; --f)
		{
			x -= roomTextWidth(key + 3 + 2 * f, notes[f], note);
			roomDrawAt(key + 3 + 2 * f, notes[f], note, x, middle, UIStyle::INK);
			x -= roomPx(8) + apocCapsWidth(words[f]);
			apocCaps(words[f], x, middle, UIStyle::MUTED);
			x -= roomPx(26);
		}
		const Int ruleX = countX + countW + roomPx(16);
		if (x > ruleX)
			TheDisplay->drawFillRect(ruleX, roomY(middle), x - ruleX, 1, UIStyle::withAlpha(UIStyle::FRAME, 110));
	}

	/// THE NIGHTS: one day to scale, then nights 1 to 9 and the twelfth on, each with its clock, the
	/// kinds it adds and its boss; the skirmish room, with no chat, names every kind
	void drawApocalypseNights(Bool named)
	{
		const Int key = TEXT_APOCALYPSE;
		GameFont *hint = LobbyMenuFont(UIStyle::MENU_TEXT_HINT);
		GameFont *figure = LobbyMenuFont(UIStyle::MENU_TEXT_ROW_FIGURE);
		const Int span = APOC_RIGHT - 2 - APOC_CELL_LEFT;

		// the head, the speed every clock here is read at, the Blood Moon's key at the right
		const Int headMiddle = APOC_NIGHTS_TOP + 15;
		apocMark(headMiddle, 22);
		const Int headW = apocCaps(TheGameText->fetch("GUI:ApocalypseNights"), roomX(ROOM_LEFT + 16), headMiddle, UIStyle::INK, 20, 2.4f);
		Int speed = theRoomGame->getGameSpeedPercent();
		if (speed <= 0)
			speed = theRoomGame->getDefaultGameSpeedPercent();
		UnicodeString clockAt;
		clockAt.format(TheGameText->fetch("GUI:ApocalypseClockAt").str(), GameSpeedText(speed).str());
		roomDrawAt(key + APOC_NIGHTS + 1, clockAt, hint, roomX(ROOM_LEFT + 16) + headW + roomPx(14), headMiddle, UIStyle::MUTED);
		Int x = roomX(APOC_RIGHT);
		const UnicodeString moonNote = TheGameText->fetch("GUI:ApocalypseBloodMoonNote");
		const UnicodeString moon = TheGameText->fetch("GUI:ApocalypseBloodMoon");
		x -= roomTextWidth(key + APOC_NIGHTS + 3, moonNote, hint);
		roomDrawAt(key + APOC_NIGHTS + 3, moonNote, hint, x, headMiddle, UIStyle::MUTED);
		x -= roomPx(10) + apocCapsWidth(moon);
		apocCaps(moon, x, headMiddle, APOC_BLOOD_TEXT);
		const Int dash = roomPx(16);
		x -= roomPx(12) + dash;
		TheDisplay->drawFillRect(x, roomY(headMiddle), dash, max(1, roomPx(2)), APOC_BLOOD_TEXT);

		// one day to scale, the first wave's tick on it
		const Int dayMiddle = (APOC_DAY_TOP + APOC_DAY_BOTTOM) / 2;
		apocCaps(TheGameText->fetch("GUI:ApocalypseOneDay"), roomX(ROOM_LEFT), dayMiddle, UIStyle::MUTED);
		static const Int seconds[APOCALYPSE_PHASES] = { APOCALYPSE_DAY_SECONDS, APOCALYPSE_DUSK_SECONDS, APOCALYPSE_NIGHT_SECONDS, APOCALYPSE_DAWN_SECONDS };
		static const char *const phases[APOCALYPSE_PHASES] = { "GUI:ApocalypseDay", "GUI:ApocalypseDusk", "GUI:ApocalypseNight", "GUI:ApocalypseDawn" };
		const Color fills[APOCALYPSE_PHASES] = { GameMakeColor(96, 84, 44, 190), GameMakeColor(112, 52, 34, 200),
			GameMakeColor(22, 28, 64, 220), GameMakeColor(64, 70, 86, 190) };
		const Int cycle = seconds[0] + seconds[1] + seconds[2] + seconds[3];
		Int at = 0;
		for (Int p = 0; p < APOCALYPSE_PHASES; ++p)
		{
			const Int l = APOC_CELL_LEFT + span * at / cycle;
			at += seconds[p];
			const Int r = APOC_CELL_LEFT + span * at / cycle;
			roomFill(l, APOC_DAY_TOP, r, APOC_DAY_BOTTOM, fills[p]);
			apocCaps(TheGameText->fetch(phases[p]), roomX(l + 8), APOC_DAY_TOP + 11, UIStyle::INK);
			roomDraw(key + APOC_DAY + 5 + p, apocClock(seconds[p]), hint, l + 8, APOC_DAY_TOP + 29, UIStyle::INK);
		}
		const Int tick = APOC_CELL_LEFT + span * APOCALYPSE_FIRST_WAVE_SECONDS / cycle;
		roomFill(tick, APOC_DAY_TOP - 2, tick + 2, APOC_DAY_BOTTOM + 2, UIStyle::INK);
		apocCaps(TheGameText->fetch("GUI:ApocalypseFirstWave"), roomX(tick + 8), APOC_DAY_TOP + 11, UIStyle::INK);
		roomDraw(key + APOC_DAY + 10, apocClock(APOCALYPSE_FIRST_WAVE_SECONDS), hint, tick + 8, APOC_DAY_TOP + 29, UIStyle::INK);

		// the table: a row's word at the left, a night a cell; the skirmish room, with no chat, names
		// every kind in a column under its night (README-apocalypse-room.md)
		const Int nightMiddle = APOC_TABLE_TOP + (named ? 17 : 15);
		const Int fallsMiddle = APOC_TABLE_TOP + (named ? 50 : 42);
		const Int deadMiddle = APOC_TABLE_TOP + (named ? 110 : 66);
		const Int bossMiddle = APOC_TABLE_TOP + (named ? 78 : 90);
		const Int tableTop = APOC_TABLE_TOP - 4;
		const Int tableBottom = named ? LOBBY_SEATS_BOTTOM : APOC_TABLE_TOP + 104;
		static const char *const rows[4] = { "GUI:ApocalypseNight", "GUI:ApocalypseFallsAt", "GUI:ApocalypseNewDead", "GUI:ApocalypseBoss" };
		const Int rowMiddles[4] = { nightMiddle, fallsMiddle, deadMiddle, bossMiddle };
		for (Int r = 0; r < 4; ++r)
			apocCaps(TheGameText->fetch(rows[r]), roomX(ROOM_LEFT), rowMiddles[r], UIStyle::MUTED);
		Int walker[1] = { APOCALYPSE_KIND_WALKER };
		if (named && ApocalypseNewKindsOfNight(0, walker, 1) > 0)
		{
			// day one sends the walker alone, under the row's word
			apocCaps(TheGameText->fetch("GUI:ApocalypseDayOne"), roomX(ROOM_LEFT), deadMiddle + 27, UIStyle::MUTED);
			roomDraw(key + APOC_LABELS + 5, UIStyle::fitName(apocKindName(walker[0]), hint, roomPx(APOC_CELL_LEFT - ROOM_LEFT - 8)), hint,
				ROOM_LEFT, deadMiddle + 48, UIStyle::INK);
		}
		const UnicodeString none(u"\x2013");
		for (Int i = 0; i < APOC_NIGHT_CELLS; ++i)
		{
			const Bool tail = i == APOC_NIGHT_CELLS - 1;
			const Int night = tail ? (Int)APOCALYPSE_BOSS_PAIR_NIGHT : i + 1;
			const Int l = APOC_CELL_LEFT + span * i / APOC_NIGHT_CELLS;
			const Int r = APOC_CELL_LEFT + span * (i + 1) / APOC_NIGHT_CELLS;
			const Int textX = l + 10;
			const Int cellW = roomPx(r - l - 14);
			if (night % APOCALYPSE_BLOOD_MOON_EVERY == 0)
			{
				roomFill(l + 1, tableTop, r - 1, tableBottom, UIStyle::withAlpha(APOC_BLOOD, 44));
				roomFill(l + 1, tableTop, r - 1, tableTop + 2, APOC_BLOOD);
			}
			if (i > 0)
				roomFill(l, tableTop, l + 1, tableBottom, UIStyle::withAlpha(UIStyle::FRAME, 90));
			UnicodeString number;
			if (tail)
				number.format(u"%d, %d\x2026", night, night + APOCALYPSE_BLOOD_MOON_EVERY);	// every Blood Moon from the pair on
			else
				number.format(u"%d", night);
			roomDraw(key + APOC_CELLS + i, number, figure, textX, nightMiddle, UIStyle::INK);
			roomDraw(key + APOC_CELLS + 10 + i, apocClock(ApocalypseNightFallsAt(night)), hint, textX, fallsMiddle, UIStyle::INK);
			Int kinds[8];
			const Int count = ApocalypseNewKindsOfNight(night, kinds, (Int)ARRAY_SIZE(kinds));
			if (count == 0)
				roomDraw(key + APOC_CELLS + 20 + i, none, hint, textX, deadMiddle, UIStyle::MUTED);
			else if (named)
			{
				for (Int k = 0; k < min(count, 6); ++k)
					roomDraw(key + APOC_NAMES + 6 * i + k, UIStyle::fitName(apocKindName(kinds[k]), hint, cellW), hint, textX,
						deadMiddle + 26 * k, UIStyle::INK);
			}
			else
				roomDraw(key + APOC_CELLS + 20 + i, count == 1 ? TheGameText->fetch("GUI:ApocalypseKind") : roomCountText("GUI:ApocalypseKinds", count),
					hint, textX, deadMiddle, UIStyle::INK);
			Int bosses[2];
			const Int bossCount = Apocalypse_bossesOfNight((UnsignedInt)night, 0, bosses);
			if (bossCount > 0)
				roomDraw(key + APOC_CELLS + 30 + i, bossCount > 1 ? TheGameText->fetch("GUI:ApocalypseBossPair")
					: UIStyle::fitName(apocKindName(bosses[0]), hint, cellW), hint, textX, bossMiddle, APOC_BLOOD_TEXT);
		}
	}

	/// the generated map's facts beside its preview, and what its marks mean
	void drawApocalypseMapFacts(const MapMetaData *md)
	{
		const Int key = TEXT_APOCALYPSE + APOC_MAP;
		GameFont *hint = LobbyMenuFont(UIStyle::MENU_TEXT_HINT);
		const Int left = ROOM_COLUMN_LEFT + 348;
		const Int starts = md ? md->m_numPlayers : apocSeated();
		UnicodeString facts = TheGameText->fetch("GUI:ApocalypseRandom");
		facts.concat(UIStyle::HEADER_JOINER);
		facts.concat(starts == 1 ? TheGameText->fetch("GUI:ApocalypseStart") : roomCountText("GUI:ApocalypseStarts", starts));
		roomDraw(key, facts, hint, left, 201, UIStyle::MUTED);
		roomDraw(key + 1, TheGameText->fetch("GUI:ApocalypseNewEveryMatch"), hint, left, 223, UIStyle::MUTED);
		// the key: a start in its seat's ring, the basin's floor, the wilderness, the fog's red edge
		static const char *const lines[4] = { "GUI:ApocalypseKeyStart", "GUI:ApocalypseKeyBasin", "GUI:ApocalypseKeyWild", "GUI:ApocalypseKeyFog" };
		const Color marks[4] = { GameMakeColor(40, 150, 64, 255), GameMakeColor(112, 104, 96, 255), GameMakeColor(206, 186, 146, 255), APOC_BLOOD };
		const Int mark = roomPx(16);
		for (Int i = 0; i < 4; ++i)
		{
			const Int middle = 274 + 32 * i;
			const Int mx = roomX(left + 2), my = roomY(middle) - mark / 2;
			TheDisplay->drawFillRect(mx, my, mark, mark, marks[i]);
			TheDisplay->drawOpenRect(mx, my, mark, mark, 1.0f, GameMakeColor(0, 0, 0, 200));
			roomDraw(key + 2 + i, UIStyle::fitKey(lines[i], hint, roomPx(ROOM_RIGHT - left - 28)), hint, left + 28, middle, UIStyle::INK);
		}
	}

	/// what the mode pins, read only: eight pairs, two to a line
	void drawApocalypseModeSet(void)
	{
		const Int key = TEXT_APOCALYPSE + APOC_MODE;
		GameFont *hint = LobbyMenuFont(UIStyle::MENU_TEXT_HINT);
		apocCaps(TheGameText->fetch("GUI:ApocalypseModeSet"), roomX(ROOM_COLUMN_LEFT + 2), APOC_MODE_TOP + 11, UIStyle::MUTED);
		roomFill(ROOM_COLUMN_LEFT, APOC_MODE_TOP + 26, ROOM_RIGHT, APOC_MODE_TOP + 27, UIStyle::withAlpha(UIStyle::FRAME, 150));
		static const char *const names[8] = { "GUI:ApocalypseDifficulty", "GUI:ApocalypseTeams", "GUI:DayNight", "GUI:PeaceTimeLabel",
			"GUI:UnitLimit", "GUI:SupplyPileLimit", "GUI:TechRespawn", "GUI:ProRules" };
		static const char *const values[8] = { "GUI:ApocalypseAdapts", "GUI:ApocalypseAllAllied", "GUI:ApocalypseItsOwn", "GUI:ApocalypseNone",
			"GUI:ApocalypseOff", "GUI:SupplyPileLimitOff", "GUI:TechRespawnOff", "GUI:ApocalypseOff" };
		// two columns 259 wide with a gap of 24: the word at a column's left, its value against its right
		const Int columnW = 259;
		for (Int i = 0; i < 8; ++i)
		{
			const Int l = ROOM_COLUMN_LEFT + (i % 2) * (columnW + 24);
			const Int middle = APOC_MODE_TOP + 47 + 28 * (i / 2);
			const UnicodeString value = UIStyle::fitKey(values[i], hint, roomPx(columnW / 2));
			const Int valueW = roomDraw(key + 2 + 2 * i, value, hint, l + columnW, middle, UIStyle::INK, 2);
			roomDraw(key + 1 + 2 * i, UIStyle::fitKey(names[i], hint, roomPx(columnW) - valueW - roomPx(12)), hint, l, middle, UIStyle::MUTED);
		}
	}

	/// the preview with the fog ring's deadly red round its edge
	void drawRoomMap(GameWindow *window, WinInstanceData *instData)
	{
		if (theRoomMapDraw)
			theRoomMapDraw(window, instData);
		if (!roomApocalypse())
			return;
		Int x, y, w, h;
		window->winGetScreenPosition(&x, &y);
		window->winGetSize(&w, &h);
		const Int band = max(4, roomPx(16));
		const Int step = max(1, band / 4);
		for (Int i = 0; i < 4; ++i)
		{
			const Color red = UIStyle::withAlpha(APOC_BLOOD, 150 - 35 * i);
			const Int in = i * step;
			TheDisplay->drawFillRect(x + in, y + in, max(1, w - 2 * in), step, red);
			TheDisplay->drawFillRect(x + in, y + h - in - step, max(1, w - 2 * in), step, red);
			TheDisplay->drawFillRect(x + in, y + in + step, step, max(1, h - 2 * in - 2 * step), red);
			TheDisplay->drawFillRect(x + w - in - step, y + in + step, step, max(1, h - 2 * in - 2 * step), red);
		}
	}

	/// the windows where the Apocalypse room's design puts them: the rules the mode pins and the map's
	/// choice parked (SET BY THE MODE says them), the four the host sets from the RULES head down, the
	/// chat always open under the nights in a network room, no tabs
	void placeApocalypseRoom(void)
	{
		if (theRoomLayout == NULL)
			return;
		static const char *const pinned[] = { "LabelPeaceTime", "ComboBoxPeaceTime", "LabelSupplyPileLimit", "ComboBoxSupplyPileLimit",
			"LabelTechRespawn", "ComboBoxTechRespawn", "LabelUnitLimit", "ComboBoxUnitLimit", "CheckBoxProRules", "CheckBoxDayNight", "CheckBoxSupplyRegrow", "CheckBoxExtremeAI", "CheckBoxAISurrender", "CheckBoxFearlessAI", "CheckBoxCaptain", "CheckBoxSmallMap", "TabLobbySettings", "TabChat" };
		for (Int i = 0; i < (Int)ARRAY_SIZE(pinned); ++i)
			roomPark(roomWindow(theRoomLayout, pinned[i]));
		roomPark(theRoomSelectMap);
		roomPark(theRoomPresets);
		/* The preview square at the column's left, the mode's name and the map's facts beside it.  The
			 generated basin is square, while the room's map fit reads the shape of the shipped map the
			 generator borrows its look from (a wide one stretched the basin to twice its width). */
		roomPlace(theRoomMap, ROOM_COLUMN_LEFT, LOBBY_SEATS_TOP, ROOM_COLUMN_LEFT + 324, LOBBY_SEATS_TOP + 324);
		roomPlace(theRoomMapName, ROOM_COLUMN_LEFT + 348, LOBBY_SEATS_TOP, ROOM_RIGHT, LOBBY_SEATS_TOP + 30);
		const UnicodeString mode = TheGameText->fetch("GUI:ApocalypseLower");
		if (theRoomMapName && GadgetStaticTextGetText(theRoomMapName).compare(mode) != 0)
			GadgetStaticTextSetText(theRoomMapName, mode);

		static const char *const rules[4][2] = { { "LabelGameSpeed", "ComboBoxGameSpeed" }, { "StartingCashLabel", "ComboBoxStartingCash" },
			{ "LabelSuperweapons", "ComboBoxSuperweapons" }, { "LabelIncomeSharing", "ComboBoxIncomeSharing" } };
		// two to a row as the room's other rules stand
		const Int half = (ROOM_RIGHT - ROOM_COLUMN_LEFT - RULE_CELL_GAP) / 2;
		const Int split = ROOM_COLUMN_LEFT + half;
		Bool moved = FALSE;
		for (Int r = 0; r < (Int)ARRAY_SIZE(rules); ++r)
		{
			const Int top = APOC_RULES_TOP + (r / 2) * RULE_ROW;
			const Int left = r % 2 == 0 ? ROOM_COLUMN_LEFT : split + RULE_CELL_GAP;
			const Int right = r % 2 == 0 ? split : ROOM_RIGHT;
			GameWindow *control = roomWindow(theRoomLayout, rules[r][1]);
			Int was = 0, wasY = 0;
			if (control)
				control->winGetScreenPosition(&was, &wasY);
			placeRuleCell(rules[r][0], rules[r][1], left, top, right);
			Int now = 0, nowY = 0;
			if (control)
				control->winGetScreenPosition(&now, &nowY);
			moved = moved || nowY != wasY;
		}
		// the rules page ends over SET BY THE MODE, which the room draws under it and the page's glass dimmed
		GameWindow *page = roomWindow(theRoomLayout, "PageLobbySettings");
		if (page)
		{
			Int was = 0, wasH = 0;
			page->winGetSize(&was, &wasH);
			roomPlace(page, ROOM_COLUMN_LEFT, APOC_RULES_TOP, ROOM_RIGHT, APOC_MODE_TOP - 14);
			Int now = 0, nowH = 0;
			page->winGetSize(&now, &nowH);
			moved = moved || nowH != wasH;
			if (page->winIsHidden())
				page->winHide(FALSE);
		}
		if (moved && theRoomParent)
			SnapLobbyRulesLists(theRoomParent, theRoomLayout);	// the lists end on the rows where they now stand

		if (theRoomChat == NULL)
			return;
		// the chat box 60,784 to 1270,952: its lines, then the line to write in and SEND 8 in from its edges
		const Int entryTop = LOBBY_SEATS_BOTTOM - 8 - 38;
		roomPlace(theRoomChat, ROOM_LEFT + 8, APOC_CHAT_TOP + 6, APOC_RIGHT - 8, entryTop - 8);
		GameWindow *entry = roomWindow(theRoomLayout, "TextEntryChat");
		GameWindow *send = roomWindow(theRoomLayout, "ButtonEmote");
		roomPlace(entry, ROOM_LEFT + 8, entryTop, APOC_RIGHT - 8 - 122 - 8, entryTop + 38);
		roomPlace(send, APOC_RIGHT - 8 - 122, entryTop, APOC_RIGHT - 8, entryTop + 38);
		GameWindow *shown[] = { theRoomChat, entry, send };
		for (Int i = 0; i < (Int)ARRAY_SIZE(shown); ++i)
			if (shown[i] && shown[i]->winIsHidden())
				shown[i]->winHide(FALSE);
	}

	/// the room's own look, on its container under every window it holds
	void drawRoom(GameWindow *window, WinInstanceData *)
	{
		if (theRoomGame == NULL)
			return;
		const IRegion2D panel = LobbyRoomRect(UIStyle::MENU_PANEL_LEFT, UIStyle::MENU_PANEL_TOP, UIStyle::MENU_PANEL_RIGHT, UIStyle::MENU_PANEL_BOTTOM);
		UIStyle::glass(panel, 168);
		UIStyle::frameA(panel);
		const Bool seatsHidden = roomSeatsHidden();

		// the title, the map and the format after it, the header's tenant at the right
		UnicodeString title = theRoomTitle ? GadgetStaticTextGetText(theRoomTitle) : UnicodeString::TheEmptyString;
		title = UIStyle::capitals(title);
		UnicodeString subtitle;
		const MapMetaData *md = TheMapCache ? TheMapCache->findMap(theRoomGame->getMap()) : NULL;
		const Bool apocalypse = roomApocalypse();
		if (apocalypse)
		{
			// the mode's name in the title and its version quiet at the subtitle's head, as the design sets
			// them; then the Create Game card's two lines
			title = UIStyle::capitals(TheGameText->fetch("GUI:Apocalypse"));
			subtitle = TheGameText->fetch("GUI:ApocalypseVersion");
			subtitle.concat(u"   ");
			subtitle.concat(TheGameText->fetch("GUI:GameModeApocalypseFact"));
			subtitle.concat(UIStyle::HEADER_JOINER);
			subtitle.concat(TheGameText->fetch("GUI:GameModeApocalypseSeats"));
		}
		else if (roomDirectStrike())
		{
			// the mode in the title and its version at the subtitle's head, as in an Apocalypse room; the island,
			// then the format
			title = UIStyle::capitals(TheGameText->fetch("GUI:DirectStrike"));
			subtitle = TheGameText->fetch("GUI:DirectStrikeVersion");
			subtitle.concat(u"   ");
			subtitle.concat(TheGameText->fetch("GUI:DirectStrikeMap"));
		}
		else if (IsAodMap(theRoomGame->getMap()))
		{
			// as an Apocalypse room: the mode in the title, its version quiet at the subtitle's head, then the card's lines
			title = UIStyle::capitals(TheGameText->fetch("GUI:RandomMapAod"));
			subtitle = TheGameText->fetch("GUI:AodVersion");
			subtitle.concat(u"   ");
			subtitle.concat(TheGameText->fetch("GUI:GameModeAodFact"));
			subtitle.concat(UIStyle::HEADER_JOINER);
			subtitle.concat(TheGameText->fetch("GUI:GameModeAodSeats"));
		}
		else if (roomCoop())
		{
			// the mode in the title, the mission after it ("USA 2, Hard"); both seats are one country, so no format
			title = UIStyle::capitals(TheGameText->fetch("GUI:LobbyModeCoop"));
			subtitle = CoopMissionLabel(theRoomGame->getCoopKind(), theRoomGame->getCoopCampaign(), theRoomGame->getCoopMission(),
				theRoomGame->getCoopDifficulty(), theRoomGame->getCoopGeneral());
		}
		else if (md)
			subtitle = md->m_displayName;
		if (!apocalypse && !IsAodMap(theRoomGame->getMap()) && !roomCoop())	// every Art of Defense seat plays together: no "1 v 1"
		{
			// the format: each team's seated count, a player with no team on his own
			Int sizes[MAX_SLOTS], teams[MAX_SLOTS], groups = 0;
			for (Int i = 0; i < MAX_SLOTS; ++i)
			{
				const GameSlot *slot = theRoomGame->getConstSlot(i);
				if (slot == NULL || !slot->isOccupied() || slot->getPlayerTemplate() == PLAYERTEMPLATE_OBSERVER)
					continue;
				Int g = 0;
				while (slot->getTeamNumber() >= 0 && g < groups && teams[g] != slot->getTeamNumber())
					++g;
				if (slot->getTeamNumber() < 0 || g == groups)
				{
					teams[groups] = slot->getTeamNumber();
					sizes[groups++] = 0;
					g = groups - 1;
				}
				++sizes[g];
			}
			std::sort(sizes, sizes + groups);
			UnicodeString format;
			for (Int g = 0; g < groups; ++g)
			{
				UnicodeString one;
				one.format(u"%d", sizes[g]);
				if (g > 0)
				{
					// the string file trims a value's spaces, so the joiner's are the code's
					format.concat(u" ");
					format.concat(TheGameText->fetch("GUI:RoomVersus"));
					format.concat(u" ");
				}
				format.concat(one);
			}
			if (groups > 1)
			{
				if (!subtitle.isEmpty())
					subtitle.concat(UIStyle::HEADER_JOINER);
				subtitle.concat(format);
			}
		}
		UIStyle::menuHeader(roomText(TEXT_TITLE, title, LobbyMenuFont(UIStyle::MENU_TEXT_TITLE, TRUE)),
			roomText(TEXT_SUBTITLE, subtitle, LobbyMenuFont(UIStyle::MENU_TEXT_BODY)));
		GameFont *label = LobbyMenuFont(UIStyle::MENU_TEXT_LABEL, TRUE);
		if (theRoomKind == ROOM_SKIRMISH)
		{
			if (theRoomPresets && !theRoomPresets->winIsHidden() && !apocalypse)
				roomDraw(TEXT_TENANT, TheGameText->fetch("GUI:RoomPreset"), label, 1486, 71, UIStyle::MUTED, 2);
		}
		else
		{
			const GameSlot *host = theRoomGame->getConstSlot(0);
			Int taken = 0, open = 0;
			for (Int i = 0; i < MAX_SLOTS; ++i)
			{
				const GameSlot *slot = theRoomGame->getConstSlot(i);
				if (slot && slot->isOccupied())
					++taken;
				if (slot && (slot->isOccupied() || slot->isOpen()))
					++open;
			}
			UnicodeString seats;
			seats.format(TheGameText->fetch("GUI:RoomSeatsTaken").str(), taken, open);
			GameFont *keyFont = LobbyMenuFont(UIStyle::MENU_TEXT_KEY);
			const Color hostInk = theRoomGame->amIHost() ? UIStyle::GOLD : UIStyle::INK;
			roomDraw(TEXT_TENANT, TheGameText->fetch("GUI:RoomHost"), label, 1440, 59, UIStyle::MUTED);
			if (host && host->isHuman())
				roomDraw(TEXT_TENANT_NAME, UIStyle::fitName(host->getName(), keyFont, roomPx(240)), keyFont, 1440, 82, hostInk);
			roomDraw(TEXT_TENANT_SEATS, seats, LobbyMenuFont(UIStyle::MENU_TEXT_BODY), ROOM_RIGHT, 82, UIStyle::MUTED, 2);
		}

		// the column heads and the rule under them
		static const char *const heads[] = { "GUI:RoomPlayer", "GUI:RoomArmy", "GUI:RoomColour", "GUI:RoomTeamHead", "GUI:RoomHandicap", "GUI:RoomMap" };
		static const Int headX[] = { ROOM_PLAYER_LEFT + 2, 462, 798, 994, 1122, ROOM_COLUMN_LEFT + 2 };
		// the Apocalypse room has no team column (the director allies every seat); its army and colour grow
		static const char *const apocalypseHeads[] = { "GUI:RoomPlayer", "GUI:RoomArmy", "GUI:RoomColour", "GUI:RoomHandicap", "GUI:RoomMap" };
		static const Int apocalypseHeadX[] = { ROOM_PLAYER_LEFT + 2, 462, 874, 1122, ROOM_COLUMN_LEFT + 2 };
		// the Direct Strike room has no handicap column; its army and colour grow the same way
		static const char *const directStrikeHeads[] = { "GUI:RoomPlayer", "GUI:RoomArmy", "GUI:RoomColour", "GUI:RoomTeamHead", "GUI:RoomMap" };
		// the Art of Defense room has neither: one team at full health (FitAodRoom)
		static const char *const aodHeads[] = { "GUI:RoomPlayer", "GUI:RoomArmy", "GUI:RoomColour", "GUI:RoomMap" };
		static const Int aodHeadX[] = { ROOM_PLAYER_LEFT + 2, 462, AOD_ROW_COLOUR_LEFT + 2, ROOM_COLUMN_LEFT + 2 };
		const Bool directStrike = roomDirectStrike();
		const Bool aod = IsAodMap(theRoomGame->getMap());
		const char *const *headKeys = aod ? aodHeads : apocalypse ? apocalypseHeads : directStrike ? directStrikeHeads : heads;
		const Int *headAt = aod ? aodHeadX : apocalypse || directStrike ? apocalypseHeadX : headX;
		const Int headCount = aod ? (Int)ARRAY_SIZE(aodHeads) : apocalypse || directStrike ? (Int)ARRAY_SIZE(apocalypseHeads) : (Int)ARRAY_SIZE(heads);
		// a map picker over the seats has the seat column to itself
		for (Int h = seatsHidden ? headCount - 1 : 0; h < headCount; ++h)
		{
			// MAP heads the right column's section in its green, as RULES does under it
			UIStyle::columnHeadAt(roomText(TEXT_HEADS + h, TheGameText->fetch(headKeys[h]), label), roomX(headAt[h]), roomY(137, headAt[h]),
				h == headCount - 1 ? UIStyle::ACTIVE : UIStyle::INK);
		}
		roomFill(ROOM_COLUMN_LEFT, 152, ROOM_RIGHT, 153, UIStyle::withAlpha(UIStyle::FRAME, 150));

		// the seats as the plan lays them, the strips and the track
		Int seatIndex = 0, headIndex = 0;
		if (!seatsHidden)
			roomFill(ROOM_LEFT, 152, ROOM_CELLS_RIGHT, 153, UIStyle::withAlpha(UIStyle::FRAME, 150));
		for (Int i = 0; i < (seatsHidden ? 0 : theRoomPlan.itemCount); ++i)
		{
			const LobbyRoomItem &item = theRoomPlan.items[i];
			const Int top = LOBBY_SEATS_TOP + item.top;
			if (item.head && apocalypse)
				drawApocalypseHead(top);
			else if (item.head)
				drawRoomHead(min(headIndex++, (Int)(TEXT_ROWS - TEXT_GROUPS) / 2 - 1), item, top);
			else
			{
				drawRoomSeat(seatIndex++, item, top);
				const GameSlot *slot = roomSlot(item.slot);
				if (directStrike && slot && slot->isOpen() && theRoomGame->getLocalSlotNum() >= 0 && theRoomGame->getLocalSlotNum() < DSLOBBY_SEATS)
				{
					// an open seat the player may take says so, lit under the pointer; a press on the row takes it
					Int seatOf[MAX_SLOTS], slotAt[DSLOBBY_SEATS];
					DirectStrikeSeats(theRoomGame, seatOf, slotAt);
					const Int at = item.slot < DSLOBBY_SEATS ? seatOf[item.slot] : -1;
					if (at >= 0 && DirectStrikeCanTakeSeat(theRoomGame, theRoomGame->getLocalSlotNum(), at))
					{
						const MouseIO *mouse = TheMouse ? TheMouse->getMouseStatus() : NULL;
						const Bool over = mouse && dsMoveAt(mouse->pos.x, mouse->pos.y) == at;
						const Color ink = over ? UIStyle::EDGE_LIT : UIStyle::MUTED;
						roomDraw(TEXT_DS_TAKE + at, TheGameText->fetch("GUI:DirectStrikeTakeSeat"), label, 470, top + item.height / 2, ink);
					}
				}
				if (apocalypse && slot && !slot->isOccupied())
				{
					// an open seat says what it adds; its empty frame is drawRoomSeat's, as in every room
					const Int middle = top + item.height / 2;
					if (slot->isOpen())
						roomDraw(TEXT_APOCALYPSE + APOC_OPEN_SEAT + item.slot % 4, roomCountText("GUI:ApocalypseOpenSeat", APOCALYPSE_WAVE_PER_SEAT),
							LobbyMenuFont(UIStyle::MENU_TEXT_HINT), 470, middle, UIStyle::MUTED);
				}
			}
		}
		if (apocalypse && !seatsHidden)
		{
			drawApocalypseNights(theRoomChat == NULL);
			if (theRoomChat)
				roomFrame(ROOM_LEFT, APOC_CHAT_TOP, APOC_RIGHT, LOBBY_SEATS_BOTTOM, UIStyle::withAlpha(UIStyle::FRAME, 160));
		}
		if (apocalypse)
			drawApocalypseModeSet();
		const Int seatsBottom = roomSeatsBottom();
		if (theRoomPlan.above > 0 && !seatsHidden)
		{
			drawRoomChevrons(ROOM_LEFT + 12, LOBBY_SEATS_TOP + 13, TRUE);
			roomDraw(TEXT_STRIPS, roomCountText(theRoomPlan.above == 1 ? "GUI:RoomSeatAbove" : "GUI:RoomSeatsAbove", theRoomPlan.above), label, ROOM_LEFT + 44, LOBBY_SEATS_TOP + 13, UIStyle::EDGE_LIT);
		}
		if (theRoomPlan.below > 0 && !seatsHidden)
		{
			// the rows under the window fade out over its foot
			for (Int step = 0; step < 7; ++step)
				roomFill(ROOM_LEFT, seatsBottom - 54 + 4 * step, ROOM_CELLS_RIGHT, seatsBottom - 50 + 4 * step, GameMakeColor(0, 0, 0, 12 * step));
			drawRoomChevrons(ROOM_LEFT + 12, seatsBottom - 13, FALSE);
			roomDraw(TEXT_STRIPS + 1, roomCountText(theRoomPlan.below == 1 ? "GUI:RoomSeatBelow" : "GUI:RoomSeatsBelow", theRoomPlan.below), label, ROOM_LEFT + 44, seatsBottom - 13, UIStyle::EDGE_LIT);
		}
		if (theRoomPlan.maxScroll > 0 && theRoomPlan.orderCount > 0 && !seatsHidden)
		{
			const Int span = seatsBottom - LOBBY_SEATS_TOP;
			const Int shown = theRoomPlan.orderCount - theRoomPlan.above - theRoomPlan.below;
			const Int thumbTop = LOBBY_SEATS_TOP + span * theRoomPlan.above / theRoomPlan.orderCount;
			const Int thumbBottom = thumbTop + max(24, span * shown / theRoomPlan.orderCount);
			roomFill(1286, LOBBY_SEATS_TOP, 1288, seatsBottom, UIStyle::withAlpha(UIStyle::FRAME, 160));
			roomFill(1282, thumbTop, 1292, thumbBottom, UIStyle::withAlpha(UIStyle::EDGE, 200));
			const IRegion2D thumb = LobbyRoomRect(1282, thumbTop, 1292, thumbBottom);
			UIStyle::litLine(thumb.lo.x, thumb.lo.y, thumb.hi.x - thumb.lo.x, 1, UIStyle::EDGE_LIT);
			UIStyle::litLine(thumb.lo.x, thumb.hi.y - 1, thumb.hi.x - thumb.lo.x, 1, UIStyle::EDGE_LIT);
			roomFill(1284, (thumbTop + thumbBottom) / 2 - 3, 1290, (thumbTop + thumbBottom) / 2 - 2, UIStyle::EDGE_LIT);
			roomFill(1284, (thumbTop + thumbBottom) / 2 + 2, 1290, (thumbTop + thumbBottom) / 2 + 3, UIStyle::EDGE_LIT);
		}

		// the map's facts under its name; a joiner reads who picks it.  A map picker over the room says
		// its own map's words in that band, and its legend and hint in the foot
		if (apocalypse)
			drawApocalypseMapFacts(md);
		// an Art of Defense map is made for the humans seated, so its count would only repeat the seat rows
		else if (md && theRoomMapName && !theSeatsUnderPicker && !IsAodMap(theRoomGame->getMap()))
		{
			Int x, y, w, h;
			theRoomMapName->winGetScreenPosition(&x, &y);
			theRoomMapName->winGetSize(&w, &h);
			UnicodeString players;
			players.format(TheGameText->fetch("GUI:RoomMapPlayers").str(), (Int)md->m_numPlayers);
			DisplayString *s = roomText(TEXT_MAP, players, LobbyMenuFont(UIStyle::MENU_TEXT_HINT));
			Int sw, sh;
			s->getSize(&sw, &sh);
			s->draw(x, y + h + roomPx(2), UIStyle::MUTED, GameMakeColor(0, 0, 0, 160));
		}
		if (theRoomSelectMap && theRoomSelectMap->winIsHidden() && !apocalypse && !theSeatsUnderPicker && !IsAodMap(theRoomGame->getMap()) && !directStrike)
		{
			Int x, y, w, h;
			theRoomSelectMap->winGetScreenPosition(&x, &y);
			theRoomSelectMap->winGetSize(&w, &h);
			DisplayString *s = roomText(TEXT_MAP + 1, TheGameText->fetch("GUI:RoomHostPicksMap"), LobbyMenuFont(UIStyle::MENU_TEXT_HINT));
			Int sw, sh;
			s->getSize(&sw, &sh);
			s->draw(x + w - sw, y + (h - sh) / 2, UIStyle::MUTED, GameMakeColor(0, 0, 0, 160));
		}
		// RULES header in every room (chat is always visible under the core rules + badges)
		UIStyle::columnHeadAt(roomText(TEXT_MAP + 2, TheGameText->fetch("GUI:RoomRules"), label), roomX(ROOM_COLUMN_LEFT + 2), roomY(517), UIStyle::ACTIVE);
		roomFill(ROOM_COLUMN_LEFT, 536, ROOM_RIGHT, 537, UIStyle::withAlpha(UIStyle::FRAME, 150));
		const Bool hasMoreRules = !apocalypse && !directStrike && !aod && !roomCoop();
		if (theRoomMoreRules && theRoomMoreRules->winIsHidden() == hasMoreRules)
			theRoomMoreRules->winHide(!hasMoreRules);
		if (hasMoreRules)
			drawActiveRuleBadges();
		if (theRoomKind != ROOM_SKIRMISH && !apocalypse && theRoomChat && !theRoomChat->winIsHidden())
			roomFrame(ROOM_COLUMN_LEFT, 724, ROOM_RIGHT, LOBBY_SEATS_BOTTOM, UIStyle::withAlpha(UIStyle::FRAME, 160));

		// the foot: its rule, then the record (skirmish) or who is ready (network) beside the keys
		roomFill(ROOM_LEFT, 962, ROOM_RIGHT, 963, UIStyle::withAlpha(UIStyle::FRAME, 110));
		GameFont *figure = LobbyMenuFont(UIStyle::MENU_TEXT_ROW_FIGURE);
		if (apocalypse)
		{
			// Apocalypse never counts a win or a loss (ScoreScreen.cpp); the foot says what it counts instead,
			// after the second key (the rows say who is ready)
			GameFont *hint = LobbyMenuFont(UIStyle::MENU_TEXT_HINT);
			roomDraw(TEXT_APOCALYPSE + APOC_FOOT, UIStyle::fitKey("GUI:ApocalypseScore", hint, roomPx(ROOM_COLUMN_LEFT - 20 - 580)), hint,
				580, 1002, UIStyle::MUTED);
		}
		else if (theSeatsUnderPicker)
		{
			// the map picker's legend and hint take the foot (MapPicker.cpp)
		}
		else if (theRoomKind == ROOM_SKIRMISH)
		{
			static const char *const words[] = { "GUI:RoomWins", "GUI:RoomLosses", "GUI:RoomStreak", "GUI:RoomBestStreak" };
			static const Int at[] = { 588, 765, 940, 1116 };
			for (Int i = 0; i < 4; ++i)
			{
				if (theRoomStats[i] == NULL)
					continue;
				const Int w = roomDraw(TEXT_FOOT + 2 * i, GadgetStaticTextGetText(theRoomStats[i]), figure, at[i], 1002, UIStyle::INK);
				DisplayString *s = roomText(TEXT_FOOT + 2 * i + 1, TheGameText->fetch(words[i]), label);
				Int sw, sh;
				s->getSize(&sw, &sh);
				const IRegion2D spot = LobbyRoomRect(at[i], 1002, at[i], 1002);
				s->draw(spot.lo.x + w + roomPx(10), spot.lo.y - sh / 2, UIStyle::MUTED, GameMakeColor(0, 0, 0, 160));
			}
		}
		else
		{
			// the foot counts the joiners alone
			Int humans = 0, ready = 0;
			for (Int i = 1; i < MAX_SLOTS; ++i)
			{
				const GameSlot *slot = theRoomGame->getConstSlot(i);
				if (slot && slot->isHuman())
				{
					++humans;
					ready += i == 0 || slot->isAccepted() ? 1 : 0;
				}
			}
			UnicodeString count;
			count.format(u"%d / %d", ready, humans);
			const Int w = roomDraw(TEXT_FOOT, count, figure, 588, 1002, UIStyle::INK);
			DisplayString *s = roomText(TEXT_FOOT + 1, TheGameText->fetch("GUI:RoomPlayersReady"), label);
			Int sw, sh;
			s->getSize(&sw, &sh);
			const IRegion2D spot = LobbyRoomRect(588, 1002, 588, 1002);
			s->draw(spot.lo.x + w + roomPx(12), spot.lo.y - sh / 2, UIStyle::MUTED, GameMakeColor(0, 0, 0, 160));
			// a One Flag room that cannot start says why beside Start, which is off until it can (LobbyRoomUpdate)
			const char *refusal = roomCaptain() ? theRoomGame->captainStartRefusal() : NULL;
			if (refusal != NULL && theRoomStart != NULL)
			{
				Int startX, startY;
				theRoomStart->winGetScreenPosition(&startX, &startY);
				DisplayString *why = roomText(TEXT_FOOT + 10, TheGameText->fetch(refusal), label);
				Int ww, wh;
				why->getSize(&ww, &wh);
				why->draw(startX - roomPx(24) - ww, spot.lo.y - wh / 2, UIStyle::INK, GameMakeColor(0, 0, 0, 160));
			}
		}
	}

	/// a seat's row's windows round its top, one line: a computer's level beside its personality, a
	/// player's name (a network player's rating and state inside its box), an open or closed seat's one box
	void placeRoomRow(Int row, Int seat, Int top, Int height = LOBBY_ROW_SEAT)
	{
		const GameSlot *slot = roomSlot(seat);
		RoomRow &w = theRoomRows[row];
		if (slot == NULL)
			return;
		const Bool seated = slot->isOccupied();
		// a takeover seat ("Human" on a skirmish seat past the first) counts as AI to the lobby but has no
		// AI and no personality (UpdateAIPersonaComboBoxes hides it): it is laid out as a player's row
		const Bool computer = slot->isAI() && !slot->isTakeover();
		const Bool apocalypse = roomApocalypse();
		const Int deskBoxH = height <= 36 ? 26 : height <= 44 ? 32 : (Int)ROW_BOX_HEIGHT;
		const Int deskBoxTop = (height - deskBoxH) / 2;
		const Int boxTop = top + deskBoxTop, boxBottom = boxTop + deskBoxH;
		roomFont(w.player, UIStyle::MENU_TEXT_BODY);
		if (!seated)
		{
			roomPlace(w.player, ROOM_PLAYER_LEFT, boxTop, ROOM_PLAYER_RIGHT, boxBottom);
			GameWindow *rest[] = { w.persona, w.army, w.colour, w.team, w.handicap };
			for (Int i = 0; i < (Int)ARRAY_SIZE(rest); ++i)
				roomPark(rest[i]);
			return;
		}
		// a Direct Strike computer has a level and no personality, as the steel lobby offered it
		const Bool directStrike = roomDirectStrike();
		if (computer && !directStrike)
		{
			roomPlace(w.player, ROOM_PLAYER_LEFT, boxTop, ROOM_LEVEL_RIGHT, boxBottom);
			roomPlace(w.persona, ROOM_LEVEL_RIGHT + 8, boxTop, ROOM_PLAYER_RIGHT, boxBottom);
		}
		else
		{
			roomPlace(w.player, ROOM_PLAYER_LEFT, boxTop, ROOM_PLAYER_RIGHT, boxBottom);
			roomPark(w.persona);
		}
		roomFont(w.persona, UIStyle::MENU_TEXT_HINT);
		if (roomCoop())
		{
			// the mission's country is both seats' army, colour and team: no box for any of them
			GameWindow *none[] = { w.army, w.colour, w.team, w.handicap };
			for (Int i = 0; i < (Int)ARRAY_SIZE(none); ++i)
				roomPark(none[i]);
			return;
		}
		if (apocalypse)
		{
			// no team box: the director allies every seat whatever it says (README-apocalypse-room.md, A)
			roomPlace(w.army, 460, boxTop, 856, boxBottom);
			roomPlace(w.colour, 872, boxTop, 1104, boxBottom);
			roomPark(w.team);
			roomPlace(w.handicap, 1120, boxTop, 1262, boxBottom);
			return;
		}
		if (IsAodMap(theRoomGame->getMap()))
		{
			// no team and no handicap box: one team at full health (FitAodRoom); army and colour share the row
			roomPlace(w.army, 460, boxTop, AOD_ROW_COLOUR_LEFT - 16, boxBottom);
			roomPlace(w.colour, AOD_ROW_COLOUR_LEFT, boxTop, 1262, boxBottom);
			roomPark(w.team);
			roomPark(w.handicap);
			return;
		}
		if (directStrike)
		{
			// no handicap: the mode never offered one; the team box reads the seat's team (directStrikeRoomParts)
			roomPlace(w.army, 460, boxTop, 856, boxBottom);
			roomPlace(w.colour, 872, boxTop, 1104, boxBottom);
			roomPlace(w.team, 1120, boxTop, 1262, boxBottom);
			roomPark(w.handicap);
			return;
		}
		roomPlace(w.team, 992, boxTop, 1104, boxBottom);
		if (roomCaptainTeamed(slot))
		{
			// the team's head carries them (placeCaptainHeads)
			roomPark(w.army);
			roomPark(w.colour);
			roomPark(w.handicap);
			return;
		}
		roomPlace(w.army, 460, boxTop, 780, boxBottom);
		roomPlace(w.colour, 796, boxTop, 976, boxBottom);
		roomPlace(w.handicap, 1120, boxTop, 1262, boxBottom);
	}

	/// a One Flag team's army, colour and handicap on its head's line: its first seat's boxes, which only that
	/// seat may change (the host copies them to the team, CaptainSyncTeam)
	void placeCaptainHeads(void)
	{
		if (!roomCaptain())
			return;
		for (Int i = 0; i < theRoomPlan.itemCount; ++i)
		{
			const LobbyRoomItem &item = theRoomPlan.items[i];
			if (!item.head || item.group < 0)
				continue;
			const Int owner = roomCaptainOwner(item.group);
			const Int row = owner >= 0 ? theSeatRow[owner] : -1;
			if (row < 0 || row >= theRoomRowCount)
				continue;
			RoomRow &w = theRoomRows[row];
			const Int boxTop = LOBBY_SEATS_TOP + item.top + ROW_BOX_TOP, boxBottom = boxTop + ROW_BOX_HEIGHT;
			roomPlace(w.army, 460, boxTop, 780, boxBottom);
			roomPlace(w.colour, 796, boxTop, 976, boxBottom);
			roomPlace(w.handicap, 1120, boxTop, 1262, boxBottom);
		}
	}

	void parkRoomRow(Int row)
	{
		RoomRow &w = theRoomRows[row];
		GameWindow *all[] = { w.player, w.persona, w.army, w.colour, w.team, w.handicap };
		for (Int i = 0; i < (Int)ARRAY_SIZE(all); ++i)
			roomPark(all[i]);
	}

	/// the order, the window, the binding and the rows' places from the game as it stands
	void roomRefresh(void)
	{
		theRoomDirty = FALSE;
		if (theRoomGame == NULL || theRoomParent == NULL || theRoomRowCount == 0)
			return;
		/* Every seat of the 32 is listed, closed ones too, in every room, so a closed seat
			 opens from its own row (the owner's order of 2026-12-19).  The list once stopped at
			 the map's starts in skirmish and at the layout's eight rows in a network room.  A room with no binder
			 lists its rows: the Direct Strike skirmish room, whose six seats are its own rows. */
		Int count = theRoomBinder ? (Int)MAX_SLOTS : theRoomRowCount;
		/* The Apocalypse room lists its seats always, four in a network room and the player's own alone in
			 the skirmish room.  Its skirmish map is made for the seats taken, so the count above (the last seat
			 not closed, or the map's starts) dropped a seat closed at the end of the four off the list, and
			 nothing could open it again: its row was parked and the walker's picks on it went nowhere. */
		if (IsApocalypseMap(theRoomGame->getMap()))
			count = min(theRoomRowCount, apocRoomSeats());
		// an Art of Defense map counts the waves' start among its players: the room lists its own seats only
		if (IsAodMap(theRoomGame->getMap()))
			count = min(theRoomRowCount, theRoomKind == ROOM_SKIRMISH ? (Int)AOD_SKIRMISH_SEATS : (Int)AOD_SEATS);
		// a Direct Strike room has six seats, closed or not; the slots past them are closed (FitDirectStrikeRoom)
		const Bool directStrike = roomDirectStrike();
		if (directStrike)
			count = min(theRoomRowCount, (Int)DSLOBBY_SEATS);
		// a co-op room seats the mission's two commanders, whatever the mission map's starts say
		if (roomCoop())
			count = min(theRoomRowCount, (Int)COOP_SEATS);
		hideAodRoomParts();
		aodLevelParts();
		kothRoomParts();
		directStrikeRoomParts();
		coopRoomParts();
		Bool listOpen = FALSE;
		for (Int row = 0; row < theRoomRowCount; ++row)
			listOpen = listOpen || roomComboOpen(theRoomRows[row].team);
		LobbySeatState seats[MAX_SLOTS];
		Int moved = -1, movedCount = 0;
		theRoomHeld = FALSE;
		for (Int i = 0; i < count; ++i)
		{
			const GameSlot *slot = theRoomGame->getConstSlot(i);
			const Int team = slot ? slot->getTeamNumber() : -1;
			if (theRoomSortTeam[i] != team)
			{
				if (listOpen && theRoomSortTeam[i] != ROOM_SORT_UNSET)
					theRoomHeld = TRUE;		// the seat goes to its new group when the list closes
				else
				{
					if (theRoomSortTeam[i] != ROOM_SORT_UNSET)
					{
						moved = i;
						++movedCount;
					}
					theRoomSortTeam[i] = team;
				}
			}
			seats[i].team = theRoomSortTeam[i];
			seats[i].seated = slot && slot->isOccupied();
		}
		// a joiner reads who picks the map where Select Map would be (drawRoom); an Art of Defense room has none
		const Bool aodRoom = IsAodMap(theRoomGame->getMap()) || directStrike || roomCoop();
		if (theRoomSelectMap && theRoomKind != ROOM_SKIRMISH && theRoomSelectMap->winIsHidden() != (aodRoom || !theRoomGame->amIHost()))
			theRoomSelectMap->winHide(aodRoom || !theRoomGame->amIHost());
		const Int height = roomSeatsBottom() - LOBBY_SEATS_TOP;
		// the skirmish room's first row is the local seat's, wherever it shows
		const Int mostShown = theRoomBinder ? theRoomRowCount - 1 : theRoomRowCount;
		// One seat's team change is followed and lit; a preset or a host's options that move many are not
		if (movedCount != 1)
			moved = -1;
		const Bool apocalypse = IsApocalypseMap(theRoomGame->getMap());
		const Int teamHeadHeight = roomCaptain() ? (Int)LOBBY_ROW_SEAT : (Int)LOBBY_ROW_HEAD;
		const Bool compact = count > 8;
		if (apocalypse)
		{
			// four seats in seat order under the survivors' head: there are no teams to group by
			ApocalypsePlanRoom(count, mostShown, theRoomPlan);
			moved = -1;
			placeApocalypseRoom();
		}
		else if (IsAodMap(theRoomGame->getMap()))
		{
			// one team (FitAodRoom): the seats in seat order under one head that counts the players seated
			ApocalypsePlanRoom(count, mostShown, theRoomPlan, AOD_SEATS);
			theRoomPlan.items[0].count = roomHumans(theRoomGame);
			moved = -1;
		}
		else if (directStrike)
		{
			// the two teams in seat order, open and closed seats under their team's head too: the plan is made
			// over the seats and read back as the slots that show at them (DirectStrikeSeats)
			Int seatOf[MAX_SLOTS], slotAt[DSLOBBY_SEATS];
			DirectStrikeSeats(theRoomGame, seatOf, slotAt);
			LobbySeatState bySeat[DSLOBBY_SEATS];
			for (Int at = 0; at < count; ++at)
			{
				const GameSlot *slot = theRoomGame->getConstSlot(slotAt[at]);
				bySeat[at].team = DirectStrikeLobby_team(at);
				bySeat[at].seated = slot && slot->isOccupied();
			}
			LobbyPlanRoom(bySeat, count, 0, height, mostShown, theRoomPlan);
			for (Int k = 0; k < theRoomPlan.orderCount; ++k)
				theRoomPlan.order[k] = slotAt[theRoomPlan.order[k]];
			for (Int i = 0; i < theRoomPlan.itemCount; ++i)
				if (!theRoomPlan.items[i].head)
					theRoomPlan.items[i].slot = slotAt[theRoomPlan.items[i].slot];
		}
		else
			LobbyPlanRoom(seats, count, theRoomScroll, height, mostShown, theRoomPlan, teamHeadHeight, compact);
		if (moved >= 0)
		{
			Bool shown = FALSE;
			for (Int i = 0; i < theRoomPlan.itemCount; ++i)
				shown = shown || (!theRoomPlan.items[i].head && theRoomPlan.items[i].slot == moved);
			if (!shown)
			{
				// the window follows the seat to its new group
				for (Int k = 0; k < theRoomPlan.orderCount; ++k)
					if (theRoomPlan.order[k] == moved)
						LobbyPlanRoom(seats, count, k, height, mostShown, theRoomPlan, teamHeadHeight, compact);
			}
			theRoomMoved = moved;
			theRoomMovedUntil = Clock_Milliseconds() + 1000;
		}
		theRoomScroll = theRoomPlan.scroll;

		if (theRoomBinder)
		{
			Int visible[MAX_SLOTS], n = 0;
			for (Int i = 0; i < theRoomPlan.itemCount; ++i)
				if (!theRoomPlan.items[i].head)
					visible[n++] = theRoomPlan.items[i].slot;
			Bool same = n == theRoomBoundCount;
			for (Int i = 0; same && i < n; ++i)
				same = visible[i] == theRoomBound[i];
			if (!same)
			{
				for (Int i = 0; i < n; ++i)
					theRoomBound[i] = visible[i];
				theRoomBoundCount = n;
				theRoomBinder(visible, n);
			}
		}

		Bool placed[MAX_SLOTS];
		for (Int row = 0; row < MAX_SLOTS; ++row)
			placed[row] = FALSE;
		for (Int i = 0; i < theRoomPlan.itemCount; ++i)
		{
			const LobbyRoomItem &item = theRoomPlan.items[i];
			if (item.head)
				continue;
			const Int row = theSeatRow[item.slot];
			if (row < 0 || row >= theRoomRowCount)
				continue;
			placeRoomRow(row, item.slot, LOBBY_SEATS_TOP + item.top, item.height);
			placed[row] = TRUE;
		}
		for (Int row = 0; row < theRoomRowCount; ++row)
			if (!placed[row])
				parkRoomRow(row);
		placeCaptainHeads();
	}

	GameWindow *roomWindow(const char *layoutFilename, const char *name)
	{
		AsciiString full;
		full.format("%s:%s", layoutFilename, name);
		return TheWindowManager->winGetWindowFromId(theRoomParent, NAMEKEY(full));
	}

	void initRoomLook(GameWindow *parent, const char *layoutFilename)
	{
		theRoomParent = parent;
		theSeatsUnderPicker = FALSE;
		theRoomKind = strcmp(layoutFilename, "SkirmishGameOptionsMenu.wnd") == 0 ? ROOM_SKIRMISH : ROOM_LAN;
		static const char *const containers[] = { "SubParent", "GadgetParent" };
		theRoomContainer = roomWindow(layoutFilename, containers[theRoomKind - ROOM_SKIRMISH]);
		theRoomTitle = roomWindow(layoutFilename, "StaticTextTitle");
		theRoomLayout = layoutFilename;
		theRoomMap = roomWindow(layoutFilename, "MapWindow");
		// the Apocalypse room's fog edge goes over the preview; a second init finds the map hooked already
		if (theRoomMap && theRoomMap->winGetDrawFunc() != drawRoomMap)
		{
			theRoomMapDraw = theRoomMap->winGetDrawFunc();
			theRoomMap->winSetDrawFunc(drawRoomMap);
		}
		theRoomMapName = roomWindow(layoutFilename, "TextEntryMapDisplay");
		theRoomSelectMap = roomWindow(layoutFilename, "ButtonSelectMap");
		theRoomStart = roomWindow(layoutFilename, "ButtonStart");
		theRoomStartLocked = FALSE;
		// the skirmish room's is a field in the header, a network room's a key in the foot (the host's alone)
		theRoomPresets = roomWindow(layoutFilename, "ButtonPresets");
		static const char *const stats[] = { "StaticTextWinsValue", "StaticTextLossesValue", "StaticTextStreakValue", "StaticTextBestStreakValue" };
		for (Int i = 0; i < 4; ++i)
			theRoomStats[i] = theRoomKind == ROOM_SKIRMISH ? roomWindow(layoutFilename, stats[i]) : NULL;
		theRoomGame = NULL;
		theRoomScroll = 0;
		theRoomHeld = FALSE;
		theRoomDirty = FALSE;
		theRoomMoved = -1;
		theRoomBoundCount = -1;
		theRoomBinder = NULL;
		theRoomChat = NULL;
		theRoomChatSeen = 0;
		theRoomPlan.itemCount = 0;
		theRoomPlan.orderCount = 0;
		theRoomPlan.maxScroll = 0;
		theRoomPlan.above = theRoomPlan.below = 0;
		for (Int i = 0; i < MAX_SLOTS; ++i)
			theRoomSortTeam[i] = ROOM_SORT_UNSET;

		// the rows the layout has, each row's windows by its number
		theRoomRowCount = 0;
		while (theRoomRowCount < MAX_SLOTS && findSeatWindow(parent, layoutFilename, "ComboBoxColor", theRoomRowCount))
		{
			const Int row = theRoomRowCount++;
			RoomRow &w = theRoomRows[row];
			w.player = findSeatWindow(parent, layoutFilename, "ComboBoxPlayer", row);
			if (theRoomKind == ROOM_SKIRMISH && row == 0)
				w.player = roomWindow(layoutFilename, "TextEntryPlayerName");
			w.persona = findSeatWindow(parent, layoutFilename, "ComboBoxAIPersona", row);
			w.army = findSeatWindow(parent, layoutFilename, "ComboBoxPlayerTemplate", row);
			w.colour = findSeatWindow(parent, layoutFilename, "ComboBoxColor", row);
			w.team = findSeatWindow(parent, layoutFilename, "ComboBoxTeam", row);
			w.handicap = findSeatWindow(parent, layoutFilename, "ComboBoxHandicap", row);
			GameWindow *combos[] = { w.persona, w.army, w.colour, w.team, w.handicap };
			for (Int c = 0; c < (Int)ARRAY_SIZE(combos); ++c)
				styleRoomCombo(combos[c], combos[c] == w.persona ? UIStyle::MENU_TEXT_HINT : UIStyle::MENU_TEXT_BODY);
			if (w.player && BitTest(w.player->winGetStyle(), GWS_COMBO_BOX))
				styleRoomCombo(w.player, UIStyle::MENU_TEXT_BODY);
			else if (w.player)
			{
				w.player->winSetDrawFunc(drawRoomNameEntry);
				roomFont(w.player, UIStyle::MENU_TEXT_BODY);
			}
			// a seat's list opens over the seats around it, as far as the seat column goes
			GameWindow *lists[] = { w.player, w.persona, w.army, w.colour, w.team, w.handicap };
			for (Int c = 0; c < (Int)ARRAY_SIZE(lists); ++c)
				if (lists[c] && BitTest(lists[c]->winGetStyle(), GWS_COMBO_BOX))
					GadgetComboBoxSetDropDownPitch(lists[c], 1, roomPx(300), roomPx(300));
		}
		if (theRoomContainer)
			theRoomContainer->winSetDrawFunc(drawRoom);
		if (theRoomTitle && !theRoomTitle->winIsHidden())
			theRoomTitle->winHide(TRUE);

		// the rules: every combo and check box on PageLobbySettings and inside RulesModal as keys
		theRuleCount = 0;
		theRuleSuperweapons = theRuleIncome = theRulePeace = NULL;
		if (GameWindow *page = roomWindow(layoutFilename, "PageLobbySettings"))
			for (GameWindow *child = page->winGetChild(); child; child = child->winGetNext())
				styleRoomRule(child);
		theRoomMoreRules = roomWindow(layoutFilename, "ButtonMoreRules");
		theRoomRulesVeil = roomWindow(layoutFilename, "RulesVeil");
		theRoomRulesModal = roomWindow(layoutFilename, "RulesModal");
		theRoomRulesClose = roomWindow(layoutFilename, "ButtonRulesClose");
		theRoomMoreRulesID = theRoomMoreRules ? (NameKeyType)theRoomMoreRules->winGetWindowId() : NAMEKEY_INVALID;
		theRoomRulesCloseID = theRoomRulesClose ? (NameKeyType)theRoomRulesClose->winGetWindowId() : NAMEKEY_INVALID;
		for (Int i = 0; i < RULE_PRESET_COUNT; ++i)
		{
			AsciiString pname;
			pname.format("ButtonRulePreset%d", i);
			theRoomRulePresets[i] = roomWindow(layoutFilename, pname.str());
			theRoomRulePresetIDs[i] = theRoomRulePresets[i] ? (NameKeyType)theRoomRulePresets[i]->winGetWindowId() : NAMEKEY_INVALID;
			UIStyle::setMenuKey(theRoomRulePresets[i], FALSE);
		}
		UIStyle::setMenuKey(theRoomMoreRules, FALSE);
		UIStyle::setMenuKey(theRoomRulesClose, FALSE);
		if (theRoomRulesVeil)
		{
			theRoomRulesVeil->winSetInputFunc(rulesVeilInput);
			theRoomRulesVeil->winHide(TRUE);
		}
		if (theRoomRulesModal)
		{
			theRoomRulesModal->winSetDrawFunc(drawRulesModal);
			theRoomRulesModal->winSetSystemFunc(PassMessagesToParentSystem);
			theRoomRulesModal->winHide(TRUE);
			GameWindow *titleWin = roomWindow(layoutFilename, "StaticTextRulesTitle");
			for (GameWindow *child = theRoomRulesModal->winGetChild(); child; child = child->winGetNext())
			{
				if (child == titleWin || child == theRoomRulesClose)
					continue;
				Bool isPreset = FALSE;
				for (Int p = 0; p < RULE_PRESET_COUNT; ++p)
					if (child == theRoomRulePresets[p])
						isPreset = TRUE;
				if (!isPreset)
					styleRoomRule(child);
			}
		}
		// the Direct Strike rules: the team size's three keys, n v n with n as the item's data
		theDsTeamsLabel = roomWindow(layoutFilename, "LabelDirectStrikeTeams");
		theDsTeams = roomWindow(layoutFilename, "ComboBoxDirectStrikeTeams");
		theDsMixed = roomWindow(layoutFilename, "CheckBoxDirectStrikeMixed");
		if (theDsTeams)
		{
			GadgetComboBoxReset(theDsTeams);
			for (Int size = 1; size <= DSLOBBY_ROWS; ++size)
			{
				UnicodeString words;
				words.format(TheGameText->fetch("GUI:DirectStrikeTeamSize").str(), size, size);
				GadgetComboBoxSetItemData(theDsTeams, GadgetComboBoxAddEntry(theDsTeams, words, UIStyle::INK), (void *)(intptr_t)size);
			}
		}
		// the Art of Defense difficulty: the AI ladder's seven names, item n the level n
		theAodLevelLabel = roomWindow(layoutFilename, "LabelAodLevel");
		theAodLevel = roomWindow(layoutFilename, "ComboBoxAodLevel");
		if (theAodLevel)
		{
			GadgetComboBoxReset(theAodLevel);
			for (Int level = 0; level < AOD_LEVEL_COUNT; ++level)
				GadgetComboBoxSetItemData(theAodLevel, GadgetComboBoxAddEntry(theAodLevel, TheGameText->fetch(AodLevelNameKey(level)), UIStyle::INK), (void *)(intptr_t)level);
			aodLevelParts();
		}
		// the hill's two rules: the targets as figures, the limits as Unlimited and minutes, item n choice n
		theKothTargetLabel = roomWindow(layoutFilename, "LabelKothTarget");
		theKothTarget = roomWindow(layoutFilename, "ComboBoxKothTarget");
		theKothTimeLabel = roomWindow(layoutFilename, "LabelKothTime");
		theKothTime = roomWindow(layoutFilename, "ComboBoxKothTime");
		theKothRowsFilled = -1;
		if (theKothTarget && theKothTime)
		{
			fillKothRules(roomDeathmatch());
			kothRoomParts();
		}
		roomFont(theRoomMapName, UIStyle::MENU_TEXT_ROW_FIGURE);

		// the keys: Play / Start the one lit, the rest outlined; the presets key is the header's field
		static const char *const keys[] = { "ButtonBack", "ButtonRecord", "ButtonCommunicator", "ButtonSelectMap", "ButtonEmote",
			"ButtonRecordClose", "ButtonPresetsClose", "ButtonPresetLoad", "ButtonPresetSave", "ButtonPresetClear", "ButtonPresets" };
		for (Int k = 0; k < (Int)ARRAY_SIZE(keys); ++k)
			UIStyle::setMenuKey(roomWindow(layoutFilename, keys[k]), FALSE);
		UIStyle::setMenuKey(roomWindow(layoutFilename, "ButtonStart"), TRUE);
		if (theRoomPresets && theRoomKind == ROOM_SKIRMISH)
			theRoomPresets->winSetDrawFunc(drawRoomPresetField);
		static const char *const boxes[] = { "RecordPopover", "PresetPopover" };
		for (Int b = 0; b < (Int)ARRAY_SIZE(boxes); ++b)
			if (GameWindow *box = roomWindow(layoutFilename, boxes[b]))
				box->winSetDrawFunc(drawRoomBox);

		// the chat's tabs sized to their words, its lines and the line to write in body type
		static const char *const chats[] = { "ListboxChatWindowLanGame", "ListboxChatWindowGameSpyGameSetup" };
		for (Int c = 0; c < (Int)ARRAY_SIZE(chats) && theRoomChat == NULL; ++c)
			theRoomChat = roomWindow(layoutFilename, chats[c]);
		roomFont(theRoomChat, UIStyle::MENU_TEXT_HINT);
		roomFont(roomWindow(layoutFilename, "TextEntryChat"), UIStyle::MENU_TEXT_HINT);
		Int tabLeft = ROOM_COLUMN_LEFT;
		static const char *const tabs[] = { "TabLobbySettings", "TabChat" };
		for (Int t = 0; t < (Int)ARRAY_SIZE(tabs); ++t)
		{
			GameWindow *tab = roomWindow(layoutFilename, tabs[t]);
			if (tab == NULL)
				continue;
			tab->winSetDrawFunc(drawRoomTab);
			DisplayString *words = roomText(TEXT_TAB + 1 + t, tab->winGetText(), LobbyMenuFont(UIStyle::MENU_TEXT_LABEL + 2, TRUE));
			Int w, h;
			words->getSize(&w, &h);
			const Int width = REAL_TO_INT(w / UIStyle::boardFit(TheDisplay->getWidth(), TheDisplay->getHeight()).scale) + 36 + 28;
			roomPlace(tab, tabLeft, 506, tabLeft + width, 536);
			tabLeft += width + 8;
		}
	}

	void shutdownRoomLook(void)
	{
		for (Int i = 0; i < TEXT_COUNT; ++i)
		{
			if (theRoomTexts[i])
				TheDisplayStringManager->freeDisplayString(theRoomTexts[i]);
			theRoomTexts[i] = NULL;
		}
		theRoomParent = theRoomContainer = theRoomTitle = theRoomMap = theRoomMapName = theRoomSelectMap = theRoomPresets = NULL;
		theRoomStart = NULL;
		theRoomStartLocked = FALSE;
		theRoomChat = NULL;
		theRoomLayout = NULL;
		theRoomMoreRules = theRoomRulesVeil = theRoomRulesModal = theRoomRulesClose = NULL;
		theRoomMoreRulesID = theRoomRulesCloseID = NAMEKEY_INVALID;
		for (Int i = 0; i < RULE_PRESET_COUNT; ++i)
		{
			theRoomRulePresets[i] = NULL;
			theRoomRulePresetIDs[i] = NAMEKEY_INVALID;
		}
		theRuleCount = 0;
		theRuleSuperweapons = theRuleIncome = theRulePeace = NULL;
		theDsTeams = theDsTeamsLabel = theDsMixed = NULL;
		theAodLevel = theAodLevelLabel = NULL;
		theKothTarget = theKothTargetLabel = theKothTime = theKothTimeLabel = NULL;
		theKothRowsFilled = -1;
		for (Int i = 0; i < 4; ++i)
			theRoomStats[i] = NULL;
		theRoomRowCount = 0;
		theRoomGame = NULL;
		theRoomBinder = NULL;
		theRoomKind = ROOM_NONE;
	}
}

Bool LobbyRulesModalIsOpen(void)
{
	return theRoomRulesModal != NULL && !theRoomRulesModal->winIsHidden();
}

void LobbyRulesModalClose(void)
{
	showRulesModal(FALSE);
}

Bool LobbyRulesModalHandleButton(NameKeyType controlID)
{
	if (controlID == NAMEKEY_INVALID)
		return FALSE;
	if (controlID == theRoomMoreRulesID)
	{
		showRulesModal(!LobbyRulesModalIsOpen());
		return TRUE;
	}
	if (controlID == theRoomRulesCloseID)
	{
		showRulesModal(FALSE);
		return TRUE;
	}
	for (Int i = 0; i < RULE_PRESET_COUNT; ++i)
	{
		if (controlID == theRoomRulePresetIDs[i])
		{
			applyRulePreset(i);
			return TRUE;
		}
	}
	return FALSE;
}

void SetLobbyRowBinder(LobbyRowBinder binder)
{
	theRoomBinder = binder;
	theRoomBoundCount = -1;
}

void LobbySeatRows::reset(void)
{
	m_arrays = 0;
	m_rows = 0;
	for (Int i = 0; i < MAX_SLOTS; ++i)
		m_rowSeat[i] = -1;
}

void LobbySeatRows::add(GameWindow *windows[], NameKeyType ids[])
{
	if (m_arrays >= MAX_ARRAYS || windows == NULL)
		return;
	m_windows[m_arrays] = windows;
	m_ids[m_arrays] = ids;
	++m_arrays;
}

void LobbySeatRows::capture(void)
{
	m_rows = 0;
	while (m_arrays > 0 && m_rows < MAX_SLOTS && m_windows[0][m_rows] != NULL)
		++m_rows;
	for (Int a = 0; a < m_arrays; ++a)
		for (Int row = 0; row < m_rows; ++row)
		{
			m_rowWindows[a][row] = m_windows[a][row];
			m_rowIds[a][row] = m_ids[a] ? m_ids[a][row] : NAMEKEY_INVALID;
		}
	for (Int row = 0; row < MAX_SLOTS; ++row)
		m_rowSeat[row] = row < m_rows ? row : -1;
}

Bool LobbySeatRows::bind(const Int seats[], Int count)
{
	if (m_rows <= 0)
		return FALSE;
	Int want[MAX_SLOTS];
	Bool own = TRUE;
	for (Int i = 0; i < count; ++i)
		own = own && seats[i] >= 0 && seats[i] < m_rows;
	for (Int row = 0; row < MAX_SLOTS; ++row)
		want[row] = row < m_rows ? (own ? row : -1) : -1;
	if (!own)
		for (Int i = 0; i < count && i < m_rows; ++i)
			want[i] = seats[i];
	Bool same = TRUE;
	for (Int row = 0; row < m_rows && same; ++row)
		same = want[row] == m_rowSeat[row];
	if (same)
		return FALSE;

	Int seatRow[MAX_SLOTS];
	for (Int seat = 0; seat < MAX_SLOTS; ++seat)
	{
		seatRow[seat] = -1;
		for (Int a = 0; a < m_arrays; ++a)
		{
			m_windows[a][seat] = NULL;
			if (m_ids[a])
				m_ids[a][seat] = NAMEKEY_INVALID;
		}
	}
	for (Int row = 0; row < m_rows; ++row)
	{
		// a list left open over a row that now shows another seat would pick for that seat
		for (Int a = 0; a < m_arrays; ++a)
			if (m_rowWindows[a][row] && BitTest(m_rowWindows[a][row]->winGetStyle(), GWS_COMBO_BOX))
				GadgetComboBoxHideList(m_rowWindows[a][row]);
		m_rowSeat[row] = want[row];
		const Int seat = want[row];
		if (seat < 0 || seat >= MAX_SLOTS)
			continue;
		seatRow[seat] = row;
		for (Int a = 0; a < m_arrays; ++a)
		{
			m_windows[a][seat] = m_rowWindows[a][row];
			if (m_ids[a])
				m_ids[a][seat] = m_rowIds[a][row];
		}
	}
	SetLobbySeatRows(seatRow);
	return TRUE;
}

// In groups by seats, smallest first; the list heads each group with its count.
static const Int PRESET_HARD = SLOT_BRUTAL_AI;							// the rung the menu calls Hard
static const Int PRESET_BRUTAL = AILevelAboveHardRating[0];	// the first above it
static const Int PRESET_MIX[] = { SLOT_EASY_AI, SLOT_MED_AI, PRESET_HARD, PRESET_BRUTAL };
static const LobbyPreset theLobbyPresets[] =
{
	{ "GUI:SkirmishPreset7v1",         { 1, 7 },                    FALSE, PRESET_HARD,   PRESET_HARD },
	{ "GUI:SkirmishPreset4v4",         { 4, 4 },                    FALSE, SLOT_MED_AI,   SLOT_MED_AI },
	{ "GUI:SkirmishPresetFFA8",        { 8 },                       TRUE,  LOBBY_PRESET_MIXED, LOBBY_PRESET_MIXED },
	{ "GUI:SkirmishPreset2x4",         { 2, 2, 2, 2 },              FALSE, SLOT_MED_AI,   SLOT_MED_AI },

	{ "GUI:SkirmishPreset11v1",        { 1, 11 },                   FALSE, PRESET_HARD,   PRESET_HARD },
	{ "GUI:SkirmishPreset6v6",         { 6, 6 },                    FALSE, PRESET_HARD,   PRESET_HARD },
	{ "GUI:SkirmishPresetFFA12",       { 12 },                      TRUE,  LOBBY_PRESET_MIXED, LOBBY_PRESET_MIXED },
	{ "GUI:SkirmishPreset3x4",         { 4, 4, 4 },                 FALSE, SLOT_MED_AI,   SLOT_MED_AI },

	{ "GUI:SkirmishPreset15v1",        { 1, 15 },                   FALSE, PRESET_HARD,   PRESET_HARD },
	{ "GUI:SkirmishPreset8v8",         { 8, 8 },                    FALSE, PRESET_HARD,   PRESET_HARD },
	{ "GUI:SkirmishPresetFFA16",       { 16 },                      TRUE,  LOBBY_PRESET_MIXED, LOBBY_PRESET_MIXED },
	{ "GUI:SkirmishPreset4x4",         { 4, 4, 4, 4 },              FALSE, SLOT_MED_AI,   SLOT_MED_AI },

	{ "GUI:SkirmishPreset23v1",        { 1, 23 },                   FALSE, PRESET_HARD,   PRESET_HARD },
	{ "GUI:SkirmishPreset12v12",       { 12, 12 },                  FALSE, PRESET_HARD,   PRESET_HARD },
	{ "GUI:SkirmishPresetFFA24",       { 24 },                      TRUE,  LOBBY_PRESET_MIXED, LOBBY_PRESET_MIXED },
	{ "GUI:SkirmishPreset3x8",         { 8, 8, 8 },                 FALSE, SLOT_MED_AI,   SLOT_MED_AI },

	{ "GUI:SkirmishPreset31v1",        { 1, 31 },                   FALSE, PRESET_HARD,   PRESET_HARD },
	{ "GUI:SkirmishPreset16v16",       { 16, 16 },                  FALSE, PRESET_HARD,   PRESET_HARD },
	{ "GUI:SkirmishPreset16v16Brutal", { 16, 16 },                  FALSE, PRESET_BRUTAL, PRESET_BRUTAL },
	{ "GUI:SkirmishPresetFFA32",       { 32 },                      TRUE,  LOBBY_PRESET_MIXED, LOBBY_PRESET_MIXED },
	{ "GUI:SkirmishPreset4Teams",      { 8, 8, 8, 8 },              FALSE, SLOT_MED_AI,   SLOT_MED_AI },
	{ "GUI:SkirmishPreset8Teams",      { 4, 4, 4, 4, 4, 4, 4, 4 },  FALSE, LOBBY_PRESET_MIXED, LOBBY_PRESET_MIXED },
	{ "GUI:SkirmishPresetLastStand",   { 2, 30 },                   FALSE, PRESET_HARD,   PRESET_HARD },
	{ "GUI:SkirmishPreset4v28",        { 4, 28 },                   FALSE, SLOT_MED_AI,   SLOT_EASY_AI },
	{ "GUI:SkirmishPreset3Way",        { 11, 11, 10 },              FALSE, SLOT_MED_AI,   SLOT_MED_AI },
};

Int LobbyPresetCount(void)
{
	return (Int)ARRAY_SIZE(theLobbyPresets);
}

const LobbyPreset &LobbyPresetAt(Int index)
{
	return theLobbyPresets[max(0, min(index, LobbyPresetCount() - 1))];
}

Int LobbyPresetSeats(const LobbyPreset &preset)
{
	Int seats = 0;
	for (Int team = 0; team < LOBBY_PRESET_MAX_TEAMS; ++team)
		seats += preset.teams[team];
	return seats;
}

void LobbyAddPresetRows(GameWindow *listBox, Int humans)
{
	if (listBox == NULL)
		return;
	const Color color = listBox->winGetEnabledTextColor();
	Int group = 0;
	for (Int i = 0; i < LobbyPresetCount(); ++i)
	{
		const Int seats = LobbyPresetSeats(theLobbyPresets[i]);
		if (seats != group)
		{
			group = seats;
			UnicodeString heading;
			heading.format(TheGameText->fetch("GUI:SkirmishPresetGroup"), seats);
			const Int row = GadgetListBoxAddEntryText(listBox, heading, UIStyle::ACTIVE, -1, 0);
			GadgetListBoxSetItemData(listBox, (void *)(intptr_t)-1, row);
		}
		const Bool fits = seats >= humans;
		UnicodeString line(u"    ");
		line.concat(TheGameText->fetch(theLobbyPresets[i].label));
		const Int row = GadgetListBoxAddEntryText(listBox, line, fits ? color : UIStyle::MUTED, -1, 0);
		GadgetListBoxSetItemData(listBox, (void *)(intptr_t)(fits ? i : -1), row);
	}
}

/// a seat with nobody in it given the pick, or its share of the mix, in the team named
static void fillSeat(GameInfo *game, Int seat, Int pick, Int team)
{
	GameSlot *slot = game->getSlot(seat);
	SlotApplyPick(slot, pick == LOBBY_PRESET_MIXED ? PRESET_MIX[seat % ARRAY_SIZE(PRESET_MIX)] : pick);
	slot->setTeamNumber(team);		// a new state takes the seat's team away
}

void LobbyFillSeats(GameInfo *game, Int pick)
{
	for (Int seat = 0; seat < MAX_SLOTS; ++seat)
	{
		const GameSlot *slot = game->getConstSlot(seat);
		if (!slot->isHuman() && !slot->isWatching() && slot->getState() != SLOT_CLOSED)
			fillSeat(game, seat, pick, slot->getTeamNumber());
	}
}

Int RoomSeatCount(const GameInfo *game)
{
	Int seats = 0;
	for (Int seat = 0; seat < MAX_SLOTS; ++seat)
		seats += game->getConstSlot(seat)->getState() != SLOT_CLOSED && !game->getConstSlot(seat)->isWatching() ? 1 : 0;
	return seats;
}

Int RoomHumanCount(const GameInfo *game)
{
	Int humans = 0;
	for (Int seat = 0; seat < MAX_SLOTS; ++seat)
		humans += game->getConstSlot(seat)->isHuman() && !game->getConstSlot(seat)->isWatching() ? 1 : 0;
	return humans;
}

Bool LobbyApplyPreset(GameInfo *game, const LobbyPreset &preset)
{
	if (game == NULL)
		return FALSE;
	// the preset's places in order, each its team (-1 in a free-for-all)
	Int placeTeam[MAX_SLOTS], places = 0;
	for (Int team = 0; team < LOBBY_PRESET_MAX_TEAMS && preset.teams[team] > 0; ++team)
		for (Int n = 0; n < preset.teams[team] && places < MAX_SLOTS; ++n)
			placeTeam[places++] = preset.freeForAll ? -1 : team;
	if (RoomHumanCount(game) > places)
		return FALSE;

	// the humans first, in seat order, on the first places; nothing else of theirs changes
	Int place = 0;
	for (Int seat = 0; seat < MAX_SLOTS; ++seat)
	{
		GameSlot *slot = game->getSlot(seat);
		if (slot && slot->isHuman() && !slot->isWatching())
			slot->setTeamNumber(placeTeam[place++]);
	}
	// then every other seat in seat order, a computer while places are left, closed after
	for (Int seat = 0; seat < MAX_SLOTS; ++seat)
	{
		GameSlot *slot = game->getSlot(seat);
		if (slot == NULL || slot->isHuman())
			continue;
		if (place >= places)
		{
			slot->setState(SLOT_CLOSED);
			continue;
		}
		const Int team = placeTeam[place++];
		fillSeat(game, seat, team == 0 && !preset.freeForAll ? preset.allies : preset.enemies, team);
		slot->setPlayerTemplate(PLAYERTEMPLATE_RANDOM);
		slot->setColor(-1);
		slot->setStartPos(-1);
		slot->setHandicap(HANDICAP_FULL);
	}
	return TRUE;
}

/// as many teams, the last ones a seat larger where it does not come out even; one team is everyone alone
static LobbyPreset evenShape(Int seats, Int teams)
{
	LobbyPreset shape = { NULL, {}, teams == 1, SLOT_OPEN, SLOT_OPEN };
	for (Int team = 0; team < teams; ++team)
		shape.teams[team] = seats / teams + (team >= teams - seats % teams ? 1 : 0);
	return shape;
}

std::vector<LobbyPreset> RoomShapes(Int seats)
{
	const LobbyPreset oneAgainstAll = { NULL, { 1, seats - 1 }, FALSE, SLOT_OPEN, SLOT_OPEN };
	std::vector<LobbyPreset> shapes(1, evenShape(seats, 2));
	for (Int teams = 3; teams <= LOBBY_PRESET_MAX_TEAMS; ++teams)
		if (seats % teams == 0 && seats > teams)
			shapes.push_back(evenShape(seats, teams));
	shapes.push_back(oneAgainstAll);
	if (seats > 2)		// two alone are one against one
		shapes.push_back(evenShape(seats, 1));
	shapes.insert(shapes.end(), std::begin(theLobbyPresets), std::end(theLobbyPresets));
	std::vector<LobbyPreset> found;
	for (size_t i = 0; i < shapes.size(); ++i)
	{
		Bool known = LobbyPresetSeats(shapes[i]) != seats;
		for (size_t k = 0; k < found.size(); ++k)
			known = known || std::equal(std::begin(shapes[i].teams), std::end(shapes[i].teams), std::begin(found[k].teams));
		if (!known)
			found.push_back(shapes[i]);
	}
	// how far its biggest team is over its smallest; a free-for-all is one entry, and last
	const auto unevenness = []( const LobbyPreset &shape )
	{
		const Int *const end = std::find(std::begin(shape.teams), std::end(shape.teams), 0);
		return shape.freeForAll ? (Int)MAX_SLOTS : *std::max_element(std::begin(shape.teams), end) - *std::min_element(std::begin(shape.teams), end);
	};
	std::stable_sort(found.begin(), found.end(), [ unevenness ]( const LobbyPreset &a, const LobbyPreset &b ) {
		return unevenness(a) < unevenness(b);
	});
	return found;
}

void RoomSetSeats(GameInfo *game, Int count, Int filling)
{
	enum { ALONE = -1 };
	std::map<Int, Int> sizes;		// of the teams, whoever is alone in none
	for (Int seat = 0; seat < MAX_SLOTS; ++seat)
	{
		const GameSlot *slot = game->getConstSlot(seat);
		if (slot->getState() != SLOT_CLOSED && slot->getTeamNumber() != ALONE)
			++sizes[slot->getTeamNumber()];
	}
	const auto isSmaller = []( const std::pair<const Int, Int> &a, const std::pair<const Int, Int> &b ) { return a.second < b.second; };
	Int seats = RoomSeatCount(game);
	for (Int seat = 0; seat < MAX_SLOTS && seats < count; ++seat)
	{
		const GameSlot *slot = game->getConstSlot(seat);
		if (slot->getState() != SLOT_CLOSED && !(slot->isOpen() && slot->isWatching()))
			continue;
		const Int team = sizes.size() < 2 ? (Int)ALONE : std::min_element(sizes.begin(), sizes.end(), isSmaller)->first;
		fillSeat(game, seat, filling, team);
		if (team != ALONE)
			++sizes[team];
		++seats;
	}
	for (; seats > count; --seats)
	{
		Int leaving = -1;
		std::pair<Bool, Int> best;		// an empty seat before a computer's, then the largest team's, then the last
		for (Int seat = 0; seat < MAX_SLOTS; ++seat)
		{
			const GameSlot *slot = game->getConstSlot(seat);
			if (slot->isHuman() || slot->isWatching() || slot->getState() == SLOT_CLOSED)
				continue;
			const std::pair<Bool, Int> rank(slot->isOpen(), slot->getTeamNumber() == ALONE ? 1 : sizes[slot->getTeamNumber()]);
			if (leaving >= 0 && rank < best)
				continue;
			leaving = seat;
			best = rank;
		}
		if (leaving < 0)
			return;
		const Int team = game->getConstSlot(leaving)->getTeamNumber();
		if (team != ALONE)
			--sizes[team];
		game->getSlot(leaving)->setState(SLOT_CLOSED);
	}
}

void RoomSeatToTeam(GameInfo *game, Int seat, Int team)
{
	GameSlot *mover = game->getSlot(seat);
	const Int from = mover->getTeamNumber();
	for (Int i = 0; i < MAX_SLOTS && from != team; ++i)
	{
		GameSlot *other = game->getSlot(i);
		if (!other->isOpen() || other->isWatching() || other->getTeamNumber() != team)
			continue;
		other->setTeamNumber(from);
		break;
	}
	mover->setTeamNumber(team);
}

void LobbyRoomUpdate(void)
{
	if (theRoomParent == NULL)
		return;
	Bool listOpen = FALSE;
	for (Int row = 0; row < theRoomRowCount; ++row)
		listOpen = listOpen || roomComboOpen(theRoomRows[row].team);
	if (theRoomDirty || (theRoomHeld && !listOpen))
		roomRefresh();
	// the host's Start stays off while a One Flag room cannot start; the foot says why (drawRoom)
	const Bool lock = theRoomStart != NULL && roomCaptain() && theRoomGame->amIHost() && theRoomGame->captainStartRefusal() != NULL;
	if (lock)
	{
		if (BitTest(theRoomStart->winGetStatus(), WIN_STATUS_ENABLED))
			theRoomStart->winEnable(FALSE);
		theRoomStartLocked = TRUE;
	}
	else if (theRoomStartLocked)
	{
		theRoomStart->winEnable(TRUE);
		theRoomStartLocked = FALSE;
	}
}

/// the board pixels between the pointer and the top of the seat track's thumb while it is dragged, -1 when not
static Int theRoomThumbGrip = -1;

Bool LobbyRoomInput(UnsignedInt msg, UnsignedIntPtr mData1)
{
	const Bool dragging = theRoomThumbGrip >= 0;
	if (msg == GWM_LEFT_UP || msg == GWM_LEFT_DRAG)
	{
		// the thumb's drag: the press that took it made the room the window the pointer is held by, so
		// the moves and the release come here wherever the pointer goes
		if (!dragging)
			return FALSE;
		if (msg == GWM_LEFT_UP)
		{
			theRoomThumbGrip = -1;
			return TRUE;
		}
	}
	// a Direct Strike room's open seat row or the other team's head takes the player there
	if (msg == GWM_LEFT_DOWN && !dragging && theRoomParent != NULL)
	{
		const Int at = dsMoveAt((Short)LOLONGTOSHORT(mData1), (Short)HILONGTOSHORT(mData1));
		if (at >= 0)
		{
			dsMoveTo(at);
			return TRUE;
		}
	}
	if (theRoomParent == NULL || theRoomGame == NULL || theRoomPlan.maxScroll == 0 || roomSeatsHidden())
	{
		theRoomThumbGrip = -1;
		return dragging;
	}
	const Int mouseX = (Short)LOLONGTOSHORT(mData1), mouseY = (Short)HILONGTOSHORT(mData1);
	const Int boardY = roomBoardYOfScreen(mouseY);
	const Int seatsBottom = roomSeatsBottom();
	const Int span = seatsBottom - LOBBY_SEATS_TOP;
	const Int count = max(1, theRoomPlan.orderCount);
	const Int thumbTop = LOBBY_SEATS_TOP + span * theRoomPlan.above / count;
	if (msg == GWM_LEFT_DRAG)
	{
		// the seat whose share of the track the thumb's top stands on is the first one shown
		const Int top = boardY - theRoomThumbGrip;
		const Int seat = max(0, min(theRoomPlan.maxScroll, (Int)((top - LOBBY_SEATS_TOP) * count + span / 2) / span));
		if (seat != theRoomScroll)
		{
			TheWindowManager->winSetLoneWindow(NULL);
			theRoomScroll = seat;
			roomRefresh();
		}
		return TRUE;
	}
	const IRegion2D seats = LobbyRoomRect(ROOM_LEFT, LOBBY_SEATS_TOP, ROOM_SEAT_COLUMN_RIGHT, seatsBottom);
	if (mouseX < seats.lo.x || mouseX >= seats.hi.x || mouseY < seats.lo.y || mouseY >= seats.hi.y)
		return FALSE;
	if (msg == GWM_LEFT_DOWN && mouseX >= LobbyRoomRect(1276, 0, 1276, 0).lo.x)
	{
		// a press on the thumb takes it; the drag moves it a seat at a time
		const Int shown = max(1, theRoomPlan.orderCount - theRoomPlan.above - theRoomPlan.below);
		const Int thumbBottom = thumbTop + max(24, span * shown / count);
		if (boardY >= thumbTop && boardY < thumbBottom)
		{
			theRoomThumbGrip = boardY - thumbTop;
			return TRUE;
		}
	}
	Int step = 0;
	if (msg == GWM_WHEEL_UP || msg == GWM_WHEEL_DOWN)
		step = msg == GWM_WHEEL_UP ? -1 : 1;
	else if (msg == GWM_LEFT_DOWN)
	{
		// a strip moves a seat; the track a window's worth above or below its thumb
		const Int shown = max(1, theRoomPlan.orderCount - theRoomPlan.above - theRoomPlan.below);
		const IRegion2D above = LobbyRoomRect(ROOM_LEFT, LOBBY_SEATS_TOP, ROOM_CELLS_RIGHT, LOBBY_SEATS_TOP + LOBBY_ROW_STRIP);
		const IRegion2D below = LobbyRoomRect(ROOM_LEFT, seatsBottom - LOBBY_ROW_STRIP, ROOM_CELLS_RIGHT, seatsBottom);
		if (theRoomPlan.above > 0 && mouseY < above.hi.y && mouseX < above.hi.x)
			step = -1;
		else if (theRoomPlan.below > 0 && mouseY >= below.lo.y && mouseX < below.hi.x)
			step = 1;
		else if (mouseX >= LobbyRoomRect(1276, 0, 1276, 0).lo.x)
			step = boardY < thumbTop ? -shown : shown;
	}
	if (step == 0)
		return FALSE;
	// an open list goes with the scroll: its box moves to another seat's row or off the board
	TheWindowManager->winSetLoneWindow(NULL);
	theRoomScroll = max(0, min(theRoomPlan.maxScroll, theRoomScroll + step));
	roomRefresh();
	return TRUE;
}

void FitLobbyRoomMap(GameWindow *mapWindow, const MapMetaData *map)
{
	// a map picker's preview stands where the room's does, by the same rule
	if (MapPickerFitPreview(mapWindow, map))
		return;
	if (mapWindow == NULL || mapWindow != theRoomMap)
		return;
	if (roomApocalypse())
	{
		placeApocalypseRoom();	// its square preview, whatever shipped map the generator borrowed its look from
		return;
	}
	if (theRoomGame != NULL && IsAodMap(theRoomGame->getMap()))
		placeAodRules();
	Real ratio = 542.0f / 278.0f;
	if (map)
	{
		const Real w = map->m_extent.hi.x - map->m_extent.lo.x;
		const Real h = map->m_extent.hi.y - map->m_extent.lo.y;
		if (w > 0.0f && h > 0.0f)
			ratio = w / h;
	}
	if (ratio >= 1.3f)
	{
		// wide: the column's width at its own shape, at most 278 tall, the name under it
		const Int height = min(278, REAL_TO_INT(542.0f / ratio + 0.5f));
		roomPlace(mapWindow, ROOM_COLUMN_LEFT, LOBBY_SEATS_TOP, ROOM_RIGHT, LOBBY_SEATS_TOP + height);
		roomPlace(theRoomMapName, ROOM_COLUMN_LEFT, 448, ROOM_RIGHT - 208, 478);
		roomPlace(theRoomSelectMap, ROOM_RIGHT - 200, 448, ROOM_RIGHT, 494);
	}
	else
	{
		// squarer: 324 tall at the left, its name and Select Map beside it
		const Int width = min(324, REAL_TO_INT(324.0f * ratio + 0.5f));
		roomPlace(mapWindow, ROOM_COLUMN_LEFT, LOBBY_SEATS_TOP, ROOM_COLUMN_LEFT + width, LOBBY_SEATS_TOP + 324);
		// two lines for a long name beside the picture, Select Map under it on the same left edge, 24
		// from the 324 square (they stood 2 apart, 1662 and 1660)
		roomPlace(theRoomMapName, ROOM_COLUMN_LEFT + 348, LOBBY_SEATS_TOP, ROOM_RIGHT, LOBBY_SEATS_TOP + 64);
		roomPlace(theRoomSelectMap, ROOM_COLUMN_LEFT + 348, LOBBY_SEATS_TOP + 278, ROOM_RIGHT, LOBBY_SEATS_TOP + 324);
	}
	hideAodRoomParts();
	aodLevelParts();
	kothRoomParts();
	directStrikeRoomParts();
	coopRoomParts();
}

void InitLobbySeatVisuals(GameWindow *parent, const char *layoutFilename)
{
	theRoomThumbGrip = -1;
	resetSeatRows();
	initRoomLook(parent, layoutFilename);
	GameWindow **const windows[] = { theSeatCard, theSeatBar, theSeatSwatch, theSeatTeam };
	const char *const names[] = { "SeatCard", "SeatBar", "SeatSwatch", "SeatTeam" };
	for (Int kind = 0; kind < (Int)ARRAY_SIZE(names); ++kind)
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			AsciiString name;
			name.format("%s:%s%d", layoutFilename, names[kind], i);
			windows[kind][i] = TheWindowManager->winGetWindowFromId(parent, NAMEKEY(name));
		}
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		if (theSeatSwatch[i])
			theSeatSwatch[i]->winSetDrawFunc(drawSwatch);
		if (theSeatTeam[i])
			theSeatTeam[i]->winSetDrawFunc(drawSwatch);
	}
	theSeatsShowReady = strcmp(layoutFilename, "SkirmishGameOptionsMenu.wnd") != 0;
}

// A rules row is 38 pixels at 1080 and a list row 23, so four entries used to end halfway down the
// third box under the open one.  Each box's list now grows to whole rows, down to the page's foot;
// a list with no room left below (the page's last boxes) opens upwards over the rows above, so none
// spills onto the Play button.  The pitch is the smallest gap
// between two boxes' tops, so a layout that moves the rows takes it along.
void SnapLobbyRulesLists(GameWindow *parent, const char *layoutFilename)
{
	AsciiString name;
	name.format("%s:PageLobbySettings", layoutFilename);
	GameWindow *page = TheWindowManager->winGetWindowFromId(parent, NAMEKEY(name));
	if (!page)
		return;	// a layout from before the rules page

	Int x, pageTop, width, pageHeight;
	page->winGetScreenPosition(&x, &pageTop);
	page->winGetSize(&width, &pageHeight);

	Int pitch = 0;
	for (GameWindow *box = page->winGetChild(); box; box = box->winGetNext())
	{
		if (!BitTest(box->winGetStyle(), GWS_COMBO_BOX))
			continue;
		Int top, otherTop;
		box->winGetScreenPosition(&x, &top);
		for (GameWindow *other = page->winGetChild(); other; other = other->winGetNext())
		{
			if (!BitTest(other->winGetStyle(), GWS_COMBO_BOX))
				continue;
			other->winGetScreenPosition(&x, &otherTop);
			if (otherTop > top && (pitch == 0 || otherTop - top < pitch))
				pitch = otherTop - top;
		}
	}
	if (pitch == 0)
		return;	// one box, no rows to end on

	for (GameWindow *box = page->winGetChild(); box; box = box->winGetNext())
	{
		if (!BitTest(box->winGetStyle(), GWS_COMBO_BOX))
			continue;
		Int top, height;
		box->winGetScreenPosition(&x, &top);
		box->winGetSize(&width, &height);
		GadgetComboBoxSetDropDownPitch(box, pitch, pageTop + pageHeight - (top + height), top - pageTop);
	}
}

void ShutdownLobbySeatVisuals(void)
{
	LobbyStartModalHide();
	shutdownRoomLook();
	for (Int i = 0; i < MAX_SLOTS; ++i)
		theSeatCard[i] = theSeatBar[i] = theSeatSwatch[i] = theSeatTeam[i] = NULL;
	resetSeatRows();
}

void ForgetLobbyRoomGame(const GameInfo *game)
{
	if (theRoomGame != game)
		return;
	DEBUG_LOG(("ForgetLobbyRoomGame - the room still held the game being deleted, dropped\n"));
	theRoomGame = NULL;
}

static void showColor(GameWindow *window, Color color)
{
	if (window)
		window->winSetEnabledColor(0, color);
}

void UpdateLobbySeatVisuals(GameInfo *myGame)
{
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const GameSlot *slot = myGame->getConstSlot(i);
		const Bool occupied = slot->isOccupied();
		const Color color = LobbySeatColor(slot);
		const Int row = theSeatRow[i];
		if (row < 0)
			continue;
		showColor(theSeatBar[row], color);
		showColor(theSeatSwatch[row], color);
		showColor(theSeatTeam[row], occupied ? LobbyTeamColor(slot->getTeamNumber()) : theSeatEmptyColor);

		if (theSeatCard[row] == NULL || !theSeatsShowReady)
			continue;
		// the host always sits in the first seat of a network room and is never asked to ready up
		const Bool host = i == 0 && slot->isHuman();
		const Bool ready = slot->isHuman() && !host && slot->isAccepted();
		theSeatCard[row]->winSetEnabledColor(0, ready ? theCardReadyColor : UIStyle::PANEL);
		theSeatCard[row]->winSetEnabledBorderColor(0, host ? UIStyle::GOLD : UIStyle::FRAME);
	}
	// the room's order, window and rows from the slots as they now stand
	theRoomGame = myGame;
	roomRefresh();
}

// -----------------------------------------------------------------------------

//  -----------------------------------------------------------------------------------------
// The slot list displaying function
//-------------------------------------------------------------------------------------------------
void UpdateSlotList( GameInfo *myGame, GameWindow *comboPlayer[],
										GameWindow *comboColor[], GameWindow *comboPlayerTemplate[],
										GameWindow *comboTeam[], GameWindow *buttonAccept[], 
										GameWindow *buttonStart, GameWindow *buttonMapStartPosition[] )
{
	if(!AreSlotListUpdatesEnabled())
		return;
	//LANGameInfo *myGame = TheLAN->GetMyGame();

	const MapMetaData *mapData = TheMapCache->findMap( myGame->getMap() );
	Bool willTransfer = TRUE;
	if (mapData)
	{
		willTransfer = !mapData->m_isOfficial;
	}
	else
	{
		willTransfer = WouldMapTransfer(myGame->getMap());
	}

	if (myGame)
	{
		for( int i =0; i < MAX_SLOTS; i++ )
		{
			GameSlot * slot = myGame->getSlot(i);
			// if i'm host, enable the controls for AI
			if(myGame->amIHost() && slot && slot->isAI())
			{
				EnableAcceptControls(TRUE, myGame, comboPlayer, comboColor, comboPlayerTemplate,
					comboTeam, buttonAccept, buttonStart, buttonMapStartPosition, i);
			}
			else if (slot && myGame->getLocalSlotNum() == i)
			{
				if(slot->isAccepted() && !myGame->amIHost())
				{
					EnableAcceptControls(FALSE, myGame, comboPlayer, comboColor, comboPlayerTemplate,
						comboTeam, buttonAccept, buttonStart, buttonMapStartPosition);
				}
				else
				{
					if (slot->hasMap()) {
						EnableAcceptControls(TRUE, myGame, comboPlayer, comboColor, comboPlayerTemplate,
							comboTeam, buttonAccept, buttonStart, buttonMapStartPosition);
					}
					else
					{
						EnableAcceptControls(willTransfer, myGame, comboPlayer, comboColor, comboPlayerTemplate,
							comboTeam, buttonAccept, buttonStart, buttonMapStartPosition);
					}
				}
				
			}
			else if(myGame->amIHost())
			{
				EnableAcceptControls(FALSE, myGame, comboPlayer, comboColor, comboPlayerTemplate,
					comboTeam, buttonAccept, buttonStart, buttonMapStartPosition, i);
			}
			if(slot && slot->isHuman())
			{
				UnicodeString newName = slot->getName();
				UnicodeString oldName = GadgetComboBoxGetText(comboPlayer[i]);
				if (comboPlayer[i] && newName.compare(oldName))
				{
					GadgetComboBoxSetText(comboPlayer[i], newName);
				}
				if(i!= 0 && buttonAccept && buttonAccept[i])
				{
					buttonAccept[i]->winHide(FALSE);
				//Color In the little accepted boxes
					if(slot->isAccepted())
					{
						if(BitTest(buttonAccept[i]->winGetStatus(), WIN_STATUS_IMAGE	))
							buttonAccept[i]->winEnable(TRUE);
						else
							GadgetButtonSetEnabledColor(buttonAccept[i], acceptTrueColor );
					}
					else
					{
						if(BitTest(buttonAccept[i]->winGetStatus(), WIN_STATUS_IMAGE	))
							buttonAccept[i]->winEnable(FALSE);
						else
							GadgetButtonSetEnabledColor(buttonAccept[i], acceptFalseColor );
					}
				}
			}
			else
			{				
				/* The LAN and online menus fill this box in SlotState order and count on position ==
					 state; the skirmish one has an extra entry and tags every line with its state, so
					 ask the box first and fall back to the plain state when no line claims it. */
				Int pos = slot->getState();
				for (Int item = 0; comboPlayer[i] && item < GadgetComboBoxGetLength(comboPlayer[i]); ++item)
				{
					if ((Int)(intptr_t)GadgetComboBoxGetItemData(comboPlayer[i], item) == SlotPickOf(slot))
					{
						pos = item;
						break;
					}
				}
				GadgetComboBoxSetSelectedPos(comboPlayer[i], pos, TRUE);
        if( buttonAccept &&  buttonAccept[i] )
				  buttonAccept[i]->winHide(TRUE);
			}
/*
			if (myGame->getLocalSlotNum() == i && i!=0)
			{
				if (comboPlayer[i])
					comboPlayer[i]->winEnable( TRUE );
			}
			else*/ if (!myGame->amIHost())
			{
				if (comboPlayer[i])
					comboPlayer[i]->winEnable( FALSE );
			}
			//if( i == myGame->getLocalSlotNum())
      if((comboColor[i] != NULL) && BitTest(comboColor[i]->winGetStatus(), WIN_STATUS_ENABLED))
				PopulateColorComboBox(i, comboColor, myGame, myGame->getConstSlot(i)->getPlayerTemplate() == PLAYERTEMPLATE_OBSERVER);
			Int max, idx;
			if (comboColor[i] != NULL) {
				max = GadgetComboBoxGetLength(comboColor[i]);
				for (idx=0; idx<max; ++idx)
				{
					Int color = (Int)(intptr_t)GadgetComboBoxGetItemData(comboColor[i], idx);
					if (color == slot->getColor())
					{
						GadgetComboBoxSetSelectedPos(comboColor[i], idx, TRUE);
						break;
					}
				}
			}

			if (comboTeam[i] != NULL) {
				max = GadgetComboBoxGetLength(comboTeam[i]);
				for (idx=0; idx<max; ++idx)
				{
					Int team = (Int)(intptr_t)GadgetComboBoxGetItemData(comboTeam[i], idx);
					if (team == slot->getTeamNumber())
					{
						GadgetComboBoxSetSelectedPos(comboTeam[i], idx, TRUE);
						break;
					}
				}
			}

			if (comboPlayerTemplate[i] != NULL) {
				max = GadgetComboBoxGetLength(comboPlayerTemplate[i]);
				for (idx=0; idx<max; ++idx)
				{
					Int playerTemplate = (Int)(intptr_t)GadgetComboBoxGetItemData(comboPlayerTemplate[i], idx);
					if (playerTemplate == slot->getPlayerTemplate())
					{
						GadgetComboBoxSetSelectedPos(comboPlayerTemplate[i], idx, TRUE);
						break;
					}
				}
			}
		}
	}
}

// -----------------------------------------------------------------------------
// LobbyChangeLog: diffs GameInfo rules & slots locally so every player sees
// lobby changes announced in chat in their own language.
// -----------------------------------------------------------------------------

static UnicodeString lobbyMapDisplayName( const AsciiString &mapName )
{
	if (IsDirectStrikeMap( mapName ))
		return TheGameText->fetch( "GUI:DirectStrikeMap" );
	if (IsApocalypseMap( mapName ))
		return ModeNameWithVersion( "GUI:ApocalypseLower", "GUI:ApocalypseVersion" );
	if (IsAodMap( mapName ))
		return ModeNameWithVersion( "GUI:RandomMapAod", "GUI:AodVersion" );
	if (IsKothMap( mapName ))
		return ModeNameWithVersion( "GUI:RandomMapKoth", "GUI:KothVersion" );
	// its cached name carries a number of players the room has since left behind
	if (isGeneratedMapPath( mapName ))
		return TheGameText->fetch( "GUI:RandomMapName" );
	if (TheMapCache)
	{
		const MapMetaData *md = TheMapCache->findMap( mapName );
		if (md && !md->m_displayName.isEmpty())
			return md->m_displayName;
	}
	AsciiString leaf = mapName;
	const char *slash = leaf.reverseFind( '\\' );
	if (!slash)
		slash = leaf.reverseFind( '/' );
	if (slash)
		leaf = slash + 1;
	UnicodeString out;
	out.translate( leaf );
	return out;
}

static UnicodeString lobbyFactionName( Int templateIdx )
{
	if (templateIdx == PLAYERTEMPLATE_RANDOM)
		return TheGameText->fetch( "GUI:Random" );
	if (templateIdx == PLAYERTEMPLATE_OBSERVER)
		return TheGameText->fetch( "GUI:Observer" );
	if (ThePlayerTemplateStore && templateIdx >= 0 && templateIdx < ThePlayerTemplateStore->getPlayerTemplateCount())
	{
		const PlayerTemplate *pt = ThePlayerTemplateStore->getNthPlayerTemplate( templateIdx );
		if (pt)
			return pt->getDisplayName();
	}
	return TheGameText->fetch( "GUI:Random" );
}

static UnicodeString lobbyColorName( Int colorIdx )
{
	if (colorIdx < 0)
		return TheGameText->fetch( "GUI:Random" );
	if (TheMultiplayerSettings)
	{
		MultiplayerColorDefinition *def = TheMultiplayerSettings->getColor( colorIdx );
		if (def && !def->getTooltipName().isEmpty())
			return TheGameText->fetch( def->getTooltipName().str() );
	}
	return TheGameText->fetch( "GUI:Random" );
}

static UnicodeString lobbySlotActorName( Int slotIndex, Int pick, const UnicodeString &humanName )
{
	if (pick == SLOT_PLAYER && !humanName.isEmpty())
		return humanName;
	const UnicodeString label = (pick > SLOT_TAKEOVER)
		? SlotStateName( SLOT_BRUTAL_AI, pick )
		: SlotStateName( (SlotState)pick );
	UnicodeString out;
	out.format( u"%ls (#%d)", label.str(), slotIndex + 1 );
	return out;
}

static UnicodeString lobbyUnitLimitName( Int limit )
{
	if (limit == 0)
		return TheGameText->fetch( "GUI:UnitLimitOff" );
	if (limit == UNIT_LIMIT_AUTO)
		return TheGameText->fetch( "GUI:UnitLimitAuto" );
	UnicodeString out;
	out.format( TheGameText->fetch( "GUI:UnitLimitFormat" ), limit );
	return out;
}

LobbyChangeLog::LobbyChangeLog( void )
{
	reset();
}

void LobbyChangeLog::reset( void )
{
	m_initialized = FALSE;
	m_mapName.clear();
	m_startingCash = 0;
	m_superweapons = 0;
	m_oldFactionsOnly = FALSE;
	m_peaceTime = 0;
	m_unitLimit = 0;
	m_proRules = FALSE;
	m_incomeSharing = 0;
	m_techRespawn = 0;
	m_supplyPileLimit = 0;
	m_dayNight = FALSE;
	m_supplyRegrow = TRUE;
	m_extremeAI = FALSE;
	m_aiSurrender = TRUE;
	m_fearlessAI = FALSE;
	m_autoTunneling = TRUE;
	m_unitRepeat = TRUE;
	m_lateIncomeCap = FALSE;
	m_captain = FALSE;
	m_smallMap = FALSE;
	m_directStrikeMixed = FALSE;
	m_aodLevel = 0;
	m_gameSpeedPercent = 100;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		m_slots[i].pick = SLOT_OPEN;
		m_slots[i].name.clear();
		m_slots[i].color = -1;
		m_slots[i].faction = PLAYERTEMPLATE_RANDOM;
		m_slots[i].team = -1;
		m_slots[i].handicap = 100;
	}
}

void LobbyChangeLog::diffAndUpdate( const GameInfo *game, std::vector<UnicodeString> &outLines )
{
	if (!game || !TheGameText)
		return;

	const AsciiString curMap = game->getMap();
	const Int curCash = (Int)game->getStartingCash().countMoney();
	const UnsignedShort curSW = game->getSuperweaponRestriction();
	const Bool curOldFactions = game->oldFactionsOnly();
	const Int curPeace = game->getPeaceTime();
	const Int curUnitLimit = game->getUnitLimit();
	const Bool curProRules = game->getProRules();
	const Int curIncomeSharing = game->getIncomeSharing();
	const Int curTechRespawn = game->getTechRespawn();
	const Int curSupplyPile = game->getSupplyPileLimit();
	const Bool curDayNight = game->getDayNight();
	const Bool curSupplyRegrow = game->getSupplyRegrow();
	const Bool curExtremeAI = game->getExtremeAI();
	const Bool curAISurrender = game->getAISurrender();
	const Bool curFearlessAI = game->getFearlessAI();
	const Bool curAutoTunneling = game->getAutoTunneling();
	const Bool curUnitRepeat = game->getUnitRepeat();
	const Bool curLateIncomeCap = game->getLateIncomeCap();
	const Bool curCheats = game->getCheats();
	const Bool curCaptain = game->getCaptain();
	const Bool curSmallMap = game->getSmallMap();
	const Bool curDSMixed = game->getDirectStrikeMixed();
	const Int curAodLevel = game->getAodLevel();
	const Int curSpeed = game->getGameSpeedPercent();

	SlotSnap curSlots[MAX_SLOTS];
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const GameSlot *s = game->getConstSlot( i );
		if (s)
		{
			curSlots[i].pick = SlotPickOf( s );
			curSlots[i].name = s->isHuman() ? s->getName() : UnicodeString::TheEmptyString;
			curSlots[i].color = s->getColor();
			curSlots[i].faction = s->getPlayerTemplate();
			curSlots[i].team = s->getTeamNumber();
			curSlots[i].handicap = s->getHandicap();
		}
		else
		{
			curSlots[i].pick = SLOT_CLOSED;
			curSlots[i].name.clear();
			curSlots[i].color = -1;
			curSlots[i].faction = PLAYERTEMPLATE_RANDOM;
			curSlots[i].team = -1;
			curSlots[i].handicap = 100;
		}
	}

	if (m_initialized)
	{
		const UnicodeString onStr = TheGameText->fetch( "GUI:LobbyOptionOn" );
		const UnicodeString offStr = TheGameText->fetch( "GUI:LobbyOptionOff" );
		UnicodeString line;

		const Bool mapChanged = (curMap.compareNoCase( m_mapName ) != 0 && !curMap.isEmpty());
		if (mapChanged)
		{
			line.format( TheGameText->fetch( "GUI:LobbyChangeMap" ), lobbyMapDisplayName( curMap ).str() );
			outLines.push_back( line );
		}
		if (curSpeed != m_gameSpeedPercent)
		{
			line.format( TheGameText->fetch( "GUI:LobbyChangeSpeed" ), GameSpeedText( curSpeed ).str() );
			outLines.push_back( line );
		}
		if (curCash != m_startingCash)
		{
			line.format( TheGameText->fetch( "GUI:LobbyChangeCash" ), curCash );
			outLines.push_back( line );
		}
		if (curSW != m_superweapons)
		{
			line.format( TheGameText->fetch( "GUI:LobbyChangeSuperweapons" ), TheGameText->fetch( SuperweaponCaption( curSW ) ).str() );
			outLines.push_back( line );
		}
		if (curUnitLimit != m_unitLimit)
		{
			line.format( TheGameText->fetch( "GUI:LobbyChangeUnitLimit" ), lobbyUnitLimitName( curUnitLimit ).str() );
			outLines.push_back( line );
		}
		if (curOldFactions != m_oldFactionsOnly)
		{
			line.format( TheGameText->fetch( "GUI:LobbyChangeToggle" ), TheGameText->fetch( "GUI:LimitArmies" ).str(), (curOldFactions ? onStr : offStr).str() );
			outLines.push_back( line );
		}
		if (curProRules != m_proRules)
		{
			line.format( TheGameText->fetch( "GUI:LobbyChangeToggle" ), TheGameText->fetch( "GUI:ProRules" ).str(), (curProRules ? onStr : offStr).str() );
			outLines.push_back( line );
		}
		if (curDayNight != m_dayNight)
		{
			line.format( TheGameText->fetch( "GUI:LobbyChangeToggle" ), TheGameText->fetch( "GUI:DayNight" ).str(), (curDayNight ? onStr : offStr).str() );
			outLines.push_back( line );
		}
		if (curSupplyRegrow != m_supplyRegrow)
		{
			line.format( TheGameText->fetch( "GUI:LobbyChangeToggle" ), TheGameText->fetch( "GUI:SupplyRegrow" ).str(), (curSupplyRegrow ? onStr : offStr).str() );
			outLines.push_back( line );
		}
		if (curExtremeAI != m_extremeAI)
		{
			line.format( TheGameText->fetch( "GUI:LobbyChangeToggle" ), TheGameText->fetch( "GUI:ExtremeAI" ).str(), (curExtremeAI ? onStr : offStr).str() );
			outLines.push_back( line );
		}
		if (curAISurrender != m_aiSurrender)
		{
			line.format( TheGameText->fetch( "GUI:LobbyChangeToggle" ), TheGameText->fetch( "GUI:AISurrender" ).str(), (curAISurrender ? onStr : offStr).str() );
			outLines.push_back( line );
		}
		if (curFearlessAI != m_fearlessAI)
		{
			line.format( TheGameText->fetch( "GUI:LobbyChangeToggle" ), TheGameText->fetch( "GUI:FearlessAI" ).str(), (curFearlessAI ? onStr : offStr).str() );
			outLines.push_back( line );
		}
		if (curAutoTunneling != m_autoTunneling)
		{
			line.format( TheGameText->fetch( "GUI:LobbyChangeToggle" ), TheGameText->fetch( "GUI:AutoTunneling" ).str(), (curAutoTunneling ? onStr : offStr).str() );
			outLines.push_back( line );
		}
		if (curUnitRepeat != m_unitRepeat)
		{
			line.format( TheGameText->fetch( "GUI:LobbyChangeToggle" ), TheGameText->fetch( "GUI:UnitRepeat" ).str(), (curUnitRepeat ? onStr : offStr).str() );
			outLines.push_back( line );
		}
		if (curLateIncomeCap != m_lateIncomeCap)
		{
			line.format( TheGameText->fetch( "GUI:LobbyChangeToggle" ), TheGameText->fetch( "GUI:LateIncomeCap" ).str(), (curLateIncomeCap ? onStr : offStr).str() );
			outLines.push_back( line );
		}
		if (curCheats != m_cheats)
		{
			line.format( TheGameText->fetch( "GUI:LobbyChangeToggle" ), TheGameText->fetch( "GUI:CheatPanelTitle" ).str(), (curCheats ? onStr : offStr).str() );
			outLines.push_back( line );
		}
		if (curCaptain != m_captain)
		{
			line.format( TheGameText->fetch( "GUI:LobbyChangeToggle" ), TheGameText->fetch( "GUI:Captain" ).str(), (curCaptain ? onStr : offStr).str() );
			outLines.push_back( line );
		}
		if (curSmallMap != m_smallMap)
		{
			line.format( TheGameText->fetch( "GUI:LobbyChangeToggle" ), TheGameText->fetch( "GUI:SmallMap" ).str(), (curSmallMap ? onStr : offStr).str() );
			outLines.push_back( line );
		}
		if (curDSMixed != m_directStrikeMixed)
		{
			line.format( TheGameText->fetch( "GUI:LobbyChangeToggle" ), TheGameText->fetch( "GUI:DirectStrikeMixed" ).str(), (curDSMixed ? onStr : offStr).str() );
			outLines.push_back( line );
		}
		if (curPeace != m_peaceTime)
		{
			UnicodeString val = offStr;
			if (curPeace > 0)
				val.format( TheGameText->fetch( "GUI:LobbyChangeMinutes" ), curPeace );
			line.format( TheGameText->fetch( "GUI:LobbyChangePeaceTime" ), val.str() );
			outLines.push_back( line );
		}
		if (curIncomeSharing != m_incomeSharing)
		{
			line.format( TheGameText->fetch( "GUI:LobbyChangeIncomeSharing" ), TheGameText->fetch( IncomeSharingCaption( curIncomeSharing ) ).str() );
			outLines.push_back( line );
		}
		if (curTechRespawn != m_techRespawn)
		{
			UnicodeString val = offStr;
			if (curTechRespawn > 0)
				val.format( TheGameText->fetch( "GUI:LobbyChangeMinutes" ), curTechRespawn );
			line.format( TheGameText->fetch( "GUI:LobbyChangeTechRespawn" ), val.str() );
			outLines.push_back( line );
		}
		if (curSupplyPile != m_supplyPileLimit)
		{
			UnicodeString val = offStr;
			if (curSupplyPile > 0)
				val.format( u"%d", curSupplyPile );
			line.format( TheGameText->fetch( "GUI:LobbyChangeSupplyPile" ), val.str() );
			outLines.push_back( line );
		}
		if (curAodLevel != m_aodLevel)
		{
			line.format( TheGameText->fetch( "GUI:LobbyChangeAodLevel" ), TheGameText->fetch( AodLevelNameKey( curAodLevel ) ).str() );
			outLines.push_back( line );
		}

		// a preset or a big map changes most seats at once: one counted line then, not one a seat
		const Int SEAT_LINES_BEFORE_COUNT = 4;
		std::vector<UnicodeString> seatLines;
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			const SlotSnap &prev = m_slots[i];
			const SlotSnap &curr = curSlots[i];
			const Bool prevHuman = (prev.pick == SLOT_PLAYER);
			const Bool currHuman = (curr.pick == SLOT_PLAYER);
			const Bool currOccupied = currHuman || curr.pick >= SLOT_EASY_AI;

			if (prev.pick != curr.pick)
			{
				const Bool emptyResize = mapChanged
					&& (prev.pick == SLOT_OPEN || prev.pick == SLOT_CLOSED)
					&& (curr.pick == SLOT_OPEN || curr.pick == SLOT_CLOSED);
				if (!prevHuman && !currHuman && !emptyResize)
				{
					const UnicodeString stateLabel = (curr.pick > SLOT_TAKEOVER)
						? SlotStateName( SLOT_BRUTAL_AI, curr.pick )
						: SlotStateName( (SlotState)curr.pick );
					line.format( TheGameText->fetch( "GUI:LobbyChangeSlot" ), i + 1, stateLabel.str() );
					seatLines.push_back( line );
				}
				continue;
			}

			if (!currOccupied)
				continue;
			if (currHuman && prev.name.compare( curr.name ) != 0)
				continue;

			const UnicodeString actor = lobbySlotActorName( i, curr.pick, curr.name );
			if (curr.faction != prev.faction)
			{
				line.format( TheGameText->fetch( "GUI:LobbyChangeFaction" ), actor.str(), lobbyFactionName( curr.faction ).str() );
				outLines.push_back( line );
			}
			if (curr.color != prev.color && curr.faction != PLAYERTEMPLATE_OBSERVER)
			{
				line.format( TheGameText->fetch( "GUI:LobbyChangeColor" ), actor.str(), lobbyColorName( curr.color ).str() );
				outLines.push_back( line );
			}
			if (curr.team != prev.team && curr.faction != PLAYERTEMPLATE_OBSERVER)
			{
				if (curr.team >= 0)
					line.format( TheGameText->fetch( "GUI:LobbyChangeTeam" ), actor.str(), curr.team + 1 );
				else
					line.format( TheGameText->fetch( "GUI:LobbyChangeTeamNone" ), actor.str() );
				outLines.push_back( line );
			}
			if (curr.handicap != prev.handicap && curr.faction != PLAYERTEMPLATE_OBSERVER)
			{
				line.format( TheGameText->fetch( "GUI:LobbyChangeHandicap" ), actor.str(), curr.handicap );
				outLines.push_back( line );
			}
		}
		if ((Int)seatLines.size() > SEAT_LINES_BEFORE_COUNT)
		{
			line.format( TheGameText->fetch( "GUI:LobbyChangeSeats" ), (Int)seatLines.size() );
			outLines.push_back( line );
		}
		else
			outLines.insert( outLines.end(), seatLines.begin(), seatLines.end() );
	}

	m_initialized = TRUE;
	m_mapName = curMap;
	m_startingCash = curCash;
	m_superweapons = curSW;
	m_oldFactionsOnly = curOldFactions;
	m_peaceTime = curPeace;
	m_unitLimit = curUnitLimit;
	m_proRules = curProRules;
	m_incomeSharing = curIncomeSharing;
	m_techRespawn = curTechRespawn;
	m_supplyPileLimit = curSupplyPile;
	m_dayNight = curDayNight;
	m_supplyRegrow = curSupplyRegrow;
	m_extremeAI = curExtremeAI;
	m_aiSurrender = curAISurrender;
	m_fearlessAI = curFearlessAI;
	m_autoTunneling = curAutoTunneling;
	m_unitRepeat = curUnitRepeat;
	m_lateIncomeCap = curLateIncomeCap;
	m_cheats = curCheats;
	m_captain = curCaptain;
	m_smallMap = curSmallMap;
	m_directStrikeMixed = curDSMixed;
	m_aodLevel = curAodLevel;
	m_gameSpeedPercent = curSpeed;
	for (Int i = 0; i < MAX_SLOTS; ++i)
		m_slots[i] = curSlots[i];
}

// -----------------------------------------------------------------------------
// Pre-start 5-second lobby countdown modal (shared by LAN and Online rooms)
// -----------------------------------------------------------------------------

namespace
{
	const Int LOBBY_START_BOX_HEIGHT = 344;
	const Int LOBBY_START_NUM_PX = 72;
	const Int LOBBY_START_BAR_H = 6;
	const Int LOBBY_START_BAR_OFFSET = 148;
	const Int LOBBY_START_NUM_CENTER_OFFSET = 76;
	const Int LOBBY_START_FOOT_MID = 44;
	const Int LOBBY_START_DEFAULT_SEC = 5;
	const Int LOBBY_START_TEXT_SLOTS = 4;
	const UnsignedInt LOBBY_START_SEC_MS = 1000;
	const Color LOBBY_START_SHADOW = GameMakeColor( 0, 0, 0, 160 );

	GameWindow *s_startModalWin = NULL;
	Int s_startModalSec = 0;
	Int s_startModalTotalSec = LOBBY_START_DEFAULT_SEC;
	UnsignedInt s_startModalTickMs = 0;
	void (*s_startModalCancel)(void) = NULL;
	IRegion2D s_startModalCancelRect = { {0, 0}, {0, 0} };
	Bool s_startModalCancelDown = FALSE;
	Bool s_startModalEscDown = FALSE;
	DisplayString *s_startModalStr[LOBBY_START_TEXT_SLOTS] = { NULL, NULL, NULL, NULL };

	DisplayString *startModalText( Int idx, const UnicodeString &text, GameFont *font )
	{
		if (!s_startModalStr[idx])
			s_startModalStr[idx] = TheDisplayStringManager->newDisplayString();
		s_startModalStr[idx]->setFont( font );
		s_startModalStr[idx]->setText( text );
		return s_startModalStr[idx];
	}

	void freeStartModalStrings( void )
	{
		for (Int i = 0; i < LOBBY_START_TEXT_SLOTS; ++i)
		{
			if (s_startModalStr[i] && TheDisplayStringManager)
				TheDisplayStringManager->freeDisplayString( s_startModalStr[i] );
			s_startModalStr[i] = NULL;
		}
	}

	Bool pointInRegion( Int x, Int y, const IRegion2D &r )
	{
		return x >= r.lo.x && x <= r.hi.x && y >= r.lo.y && y <= r.hi.y;
	}

	void drawLobbyStartModal( GameWindow *, WinInstanceData * )
	{
		if (!TheDisplay || !TheGameText || !TheDisplayStringManager)
			return;

		const IRegion2D box1080 = UIStyle::boxRect1080( UIStyle::BOX_MENU, LOBBY_START_BOX_HEIGHT, FALSE );
		const IRegion2D box = UIStyle::boardRect( box1080.lo.x, box1080.lo.y, box1080.hi.x, box1080.hi.y );
		const Int boxW = box.hi.x - box.lo.x;
		const Int pad = UIStyle::px( (Real)UIStyle::BOX_PAD );
		const Int headBottom = box.lo.y + UIStyle::px( (Real)UIStyle::BOX_HEAD );

		DisplayString *title = startModalText( 0, UIStyle::capitals( TheGameText->fetch( "GUI:LobbyStartTitle" ) ),
			LobbyMenuFont( UIStyle::MENU_TEXT_BOX_TITLE, TRUE ) );
		UIStyle::boxShell( box, title, FALSE );

		UnicodeString numText;
		numText.format( u"%d", max( 0, s_startModalSec ) );
		DisplayString *num = startModalText( 1, numText, LobbyMenuFont( LOBBY_START_NUM_PX, TRUE ) );
		Int nw = 0, nh = 0;
		num->getSize( &nw, &nh );
		const Int numMidY = headBottom + UIStyle::px( (Real)LOBBY_START_NUM_CENTER_OFFSET );
		num->draw( box.lo.x + (boxW - nw) / 2, numMidY - nh / 2, UIStyle::INK, LOBBY_START_SHADOW );

		const Int barX = box.lo.x + pad;
		const Int barY = headBottom + UIStyle::px( (Real)LOBBY_START_BAR_OFFSET );
		const Int barW = boxW - pad * 2;
		const Int barH = max( 2, UIStyle::px( (Real)LOBBY_START_BAR_H ) );
		TheDisplay->drawFillRect( barX, barY, barW, barH, UIStyle::withAlpha( UIStyle::FRAME, 70 ) );
		TheDisplay->drawOpenRect( barX, barY, barW, barH, 1.0f, UIStyle::withAlpha( UIStyle::FRAME, 160 ) );

		Real frac = 0.0f;
		if (s_startModalTotalSec > 0 && s_startModalSec > 0)
		{
			const UnsignedInt elapsedMs = Clock_Milliseconds() - s_startModalTickMs;
			const Real subSec = min( 1.0f, (Real)elapsedMs / (Real)LOBBY_START_SEC_MS );
			const Real remSec = max( 0.0f, (Real)s_startModalSec - subSec );
			frac = max( 0.0f, min( 1.0f, remSec / (Real)s_startModalTotalSec ) );
		}
		const Int fillW = (Int)( (Real)barW * frac + 0.5f );
		if (fillW > 0)
			UIStyle::litLine( barX, barY, fillW, barH, UIStyle::EDGE_LIT );

		UIStyle::boxFootRule( box );

		DisplayString *hint = startModalText( 2, TheGameText->fetch( "GUI:HintEscCancel" ),
			LobbyMenuFont( UIStyle::MENU_TEXT_HINT ) );
		Int hw = 0, hh = 0;
		hint->getSize( &hw, &hh );
		const Int footMidY = box.hi.y - UIStyle::px( (Real)LOBBY_START_FOOT_MID );
		hint->draw( box.lo.x + pad, footMidY - hh / 2, UIStyle::MUTED, LOBBY_START_SHADOW );

		const IRegion2D key1080 = UIStyle::boxKeyRect1080( box1080, 0 );
		const IRegion2D keyBox = UIStyle::boardRect( key1080.lo.x, key1080.lo.y, key1080.hi.x, key1080.hi.y );
		s_startModalCancelRect = keyBox;

		Bool hovered = FALSE;
		if (TheMouse)
		{
			const MouseIO *mio = TheMouse->getMouseStatus();
			if (mio && pointInRegion( mio->pos.x, mio->pos.y, keyBox ))
				hovered = TRUE;
		}
		const UIStyle::KeyState keyState = (s_startModalCancelDown && hovered)
			? UIStyle::KEY_PRESSED
			: (hovered ? UIStyle::KEY_HOVER : UIStyle::KEY_NORMAL);
		DisplayString *cancelTxt = startModalText( 3, UIStyle::capitals( TheGameText->fetch( "GUI:Cancel" ) ),
			LobbyMenuFont( UIStyle::MENU_TEXT_KEY, TRUE ) );
		UIStyle::menuKey( keyBox, cancelTxt, keyState, FALSE );
	}

	WindowMsgHandledType inputLobbyStartModal( GameWindow *, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
	{
		if (msg == GWM_LEFT_DOWN)
		{
			const Int mx = (Int)(mData1 & 0xFFFF);
			const Int my = (Int)((mData1 >> 16) & 0xFFFF);
			s_startModalCancelDown = pointInRegion( mx, my, s_startModalCancelRect );
			return MSG_HANDLED;
		}
		if (msg == GWM_LEFT_UP)
		{
			const Int mx = (Int)(mData1 & 0xFFFF);
			const Int my = (Int)((mData1 >> 16) & 0xFFFF);
			const Bool wasDown = s_startModalCancelDown;
			s_startModalCancelDown = FALSE;
			if (wasDown && pointInRegion( mx, my, s_startModalCancelRect ))
			{
				void (*cb)(void) = s_startModalCancel;
				if (cb)
					cb();
			}
			return MSG_HANDLED;
		}
		if (msg == GWM_CHAR)
		{
			const UnsignedByte key = (UnsignedByte)mData1;
			const UnsignedByte state = (UnsignedByte)mData2;
			if (key == KEY_ESC)
			{
				if (BitTest( state, KEY_STATE_DOWN ))
				{
					s_startModalEscDown = TRUE;
				}
				else if (BitTest( state, KEY_STATE_UP ) && s_startModalEscDown)
				{
					s_startModalEscDown = FALSE;
					void (*cb)(void) = s_startModalCancel;
					if (cb)
						cb();
				}
			}
			return MSG_HANDLED;
		}
		return MSG_HANDLED;
	}
}

void LobbyStartModalShow( Int seconds, void (*onCancel)(void) )
{
	if (!TheWindowManager || !TheDisplay)
		return;
	if (seconds <= 0)
	{
		LobbyStartModalHide();
		return;
	}
	if (!s_startModalWin || seconds > s_startModalTotalSec)
		s_startModalTotalSec = max( 1, seconds );
	if (!s_startModalWin || seconds != s_startModalSec)
		s_startModalTickMs = Clock_Milliseconds();
	s_startModalSec = seconds;
	s_startModalCancel = onCancel;
	if (!s_startModalWin)
	{
		s_startModalCancelDown = FALSE;
		s_startModalEscDown = FALSE;
		s_startModalWin = TheWindowManager->winCreate( NULL, WIN_STATUS_ENABLED,
			0, 0, (Int)TheDisplay->getWidth(), (Int)TheDisplay->getHeight(), NULL, NULL );
		if (!s_startModalWin)
			return;
		s_startModalWin->winSetDrawFunc( drawLobbyStartModal );
		s_startModalWin->winSetInputFunc( inputLobbyStartModal );
		TheWindowManager->winSetModal( s_startModalWin );
		TheWindowManager->winSetFocus( s_startModalWin );
	}
}

void LobbyStartModalHide( void )
{
	s_startModalSec = 0;
	s_startModalTotalSec = LOBBY_START_DEFAULT_SEC;
	s_startModalTickMs = 0;
	s_startModalCancel = NULL;
	s_startModalCancelDown = FALSE;
	s_startModalEscDown = FALSE;
	freeStartModalStrings();
	if (s_startModalWin && TheWindowManager)
	{
		GameWindow *w = s_startModalWin;
		s_startModalWin = NULL;
		TheWindowManager->winUnsetModal( w );
		TheWindowManager->winDestroy( w );
	}
	else
	{
		s_startModalWin = NULL;
	}
}

Bool LobbyStartModalIsOpen( void )
{
	return s_startModalWin != NULL;
}

// -----------------------------------------------------------------------------

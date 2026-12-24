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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: GUIUtil.h //////////////////////////////////////////////////////
// Author: Matthew D. Campbell, Sept 2002

#pragma once

#ifndef __GUIUTIL_H__
#define __GUIUTIL_H__

#include <vector>
#include "Common/AsciiString.h"
#include "Common/NameKeyGenerator.h"		// NameKeyType, which LobbyTabClicked takes
#include "Common/UnicodeString.h"
#include "GameNetwork/NetworkDefs.h"		// MAX_SLOTS, which the room plan holds

class GameWindow;
class GameFont;
class DisplayString;
class GameInfo;
class GameSlot;
class MapMetaData;

// Hides the named windows of a room while a popup (a map list) lies over them; showing brings back
// only the ones the last hide took down, so a box hidden for its own reason stays hidden.
void ShowUnderlyingGUIElements( Bool show, const char *layoutFilename, const char *parentName,
															 const char **gadgetsToHide, const char **perPlayerGadgetsToHide );

// Every seat a lobby can offer - Open, Closed and the six rungs of the AI ladder - in one list,
// each entry tagged with the SlotState it stands for.  allowTakeover adds the empty seat you
// take over in game, which only the skirmish lobby offers.  allowComputers FALSE leaves the ladder out
// (an Apocalypse room: Open, Closed and players only)
void PopulatePlayerSlotComboBox(GameWindow *comboBox, Int color, Bool allowTakeover, Bool allowComputers = TRUE);
void PopulateColorComboBox(Int comboBox, GameWindow *comboArray[], GameInfo *myGame, Bool isObserver = FALSE);
void PopulatePlayerTemplateComboBox(Int comboBox, GameWindow *comboArray[], GameInfo *myGame, Bool allowObservers);
void PopulateTeamComboBox(Int comboBox, GameWindow *comboArray[], GameInfo *myGame, Bool isObserver = FALSE,
													Int numTeams = MAX_SLOTS/2, Int selectedPos = 0);
void PopulateStartingCashComboBox(GameWindow *comboBox, GameInfo *myGame);

// The peace time rungs both network lobbies offer, from one list so they cannot drift apart.
// UpdatePeaceTimeComboBox puts the box back on whatever the host last sent and greys it out when
// nobody may touch it - a client, or any lobby with a computer player in it, which has no peace
// time.  PeaceTimeFromComboBox reads the minutes back out of the entry the user picked.
void PopulatePeaceTimeComboBox(GameWindow *comboBox, GameInfo *myGame, Bool hostMayEdit);
void UpdatePeaceTimeComboBox(GameWindow *comboBox, GameInfo *myGame, Bool hostMayEdit);
Int PeaceTimeFromComboBox(GameWindow *comboBox);

// The superweapon rule, which the host picks and which travels in the options string as SR.  EA
// shipped it as one number for everybody, the cap on how many of each superweapon a player may have
// standing; it is a mode now, because one number cannot be fair to the USA Superweapon General,
// whose three superweapons are what he pays for a weaker everything else with.  SuperweaponBuildCap
// in Player.h turns a mode into that player's cap.
enum
{
	SUPERWEAPONS_ALLOW = 0,
	SUPERWEAPONS_LIMIT = 1,
	SUPERWEAPONS_NONE  = 2
};

// What each mode leaves a player, per superweapon type.  Allow leaves no cap at all, and under No
// everybody but the Superweapon General is barred outright.
enum
{
	SUPERWEAPONS_LIMIT_GENERAL = 4,
	SUPERWEAPONS_LIMIT_OTHERS  = 1,
	SUPERWEAPONS_NONE_GENERAL  = 1
};

void PopulateSuperweaponComboBox(GameWindow *comboBox, GameInfo *myGame, Bool hostMayEdit);
void UpdateSuperweaponComboBox(GameWindow *comboBox, GameInfo *myGame, Bool hostMayEdit);
Int SuperweaponRestrictionFromComboBox(GameWindow *comboBox);
// The dropdown's string label for a mode, the first entry's for a mode it does not have.  The load
// board's facts box words the rule with it.
const char *SuperweaponCaption(Int restriction);

// The unit limit dropdown, travelling in the options string as UL (0 off, 1 auto 840/players, or fixed cap).
void PopulateUnitLimitComboBox(GameWindow *comboBox, GameInfo *myGame, Bool hostMayEdit);
void UpdateUnitLimitComboBox(GameWindow *comboBox, GameInfo *myGame, Bool hostMayEdit);
Int UnitLimitFromComboBox(GameWindow *comboBox);
// The Pro Rules check box, the same thing for PR.
void UpdateProRulesCheckBox(GameWindow *checkBox, GameInfo *myGame, Bool hostMayEdit);
// The day and night box, the same thing for DN.
void UpdateDayNightCheckBox(GameWindow *checkBox, GameInfo *myGame, Bool hostMayEdit);
void UpdateSupplyRegrowCheckBox(GameWindow *checkBox, GameInfo *myGame, Bool hostMayEdit);
// The Extreme AI box: the computer players' bonus income, off by default.
void UpdateExtremeAICheckBox(GameWindow *checkBox, GameInfo *myGame, Bool hostMayEdit);
// The AI Surrender box: computer players may concede when beaten, on by default.
void UpdateAISurrenderCheckBox(GameWindow *checkBox, GameInfo *myGame, Bool hostMayEdit);
// The Fearless AI box: every computer sends its whole army without pause, off by default.
void UpdateFearlessAICheckBox(GameWindow *checkBox, GameInfo *myGame, Bool hostMayEdit);
// The Small Map box (SM, SMALL-MAP-MODE.md): a builder each, no supply, a Tiny map.
// The host copies a Captain seat's army, colour and start to its teammates; TRUE when a seat changed.
// The All form syncs every team to its first seat, for One Flag turned on or a seat changing team.
Bool CaptainSyncTeam(GameInfo *game, Int fromSlot);
Bool CaptainSyncAllTeams(GameInfo *game);

// The income sharing dropdown, one entry per IncomeSharing in GameInfo.h, travelling as IS.
void PopulateIncomeSharingComboBox(GameWindow *comboBox, GameInfo *myGame, Bool hostMayEdit);
void UpdateIncomeSharingComboBox(GameWindow *comboBox, GameInfo *myGame, Bool hostMayEdit);
Int IncomeSharingFromComboBox(GameWindow *comboBox);
// The dropdown's string label for an IncomeSharing, Off's for one out of range.
const char *IncomeSharingCaption(Int incomeSharing);

// The tech building respawn dropdown, minutes in each entry's item data, travelling as TR.
void PopulateTechRespawnComboBox(GameWindow *comboBox, GameInfo *myGame, Bool hostMayEdit);
void UpdateTechRespawnComboBox(GameWindow *comboBox, GameInfo *myGame, Bool hostMayEdit);
Int TechRespawnFromComboBox(GameWindow *comboBox);

// The supply pile limit dropdown, players in each entry's item data, travelling as PL.
void PopulateSupplyPileLimitComboBox(GameWindow *comboBox, GameInfo *myGame, Bool hostMayEdit);
void UpdateSupplyPileLimitComboBox(GameWindow *comboBox, GameInfo *myGame, Bool hostMayEdit);
Int SupplyPileLimitFromComboBox(GameWindow *comboBox);

// The LAN and custom online rooms' game speed dropdown, a percent of retail in each entry's item data,
// travelling as SP when it is not the room kind's own; no selection reads as that default.
void PopulateGameSpeedComboBox(GameWindow *comboBox, GameInfo *myGame, Bool hostMayEdit);
void UpdateGameSpeedComboBox(GameWindow *comboBox, GameInfo *myGame, Bool hostMayEdit);
Int GameSpeedFromComboBox(GameWindow *comboBox, GameInfo *myGame);
UnicodeString GameSpeedText(Int percent);	///< 1.0x, 1.25x, 1.5x, 2.0x
// Quick Match's and Play vs AI's preferred speed: the same list, the player's own pick
void PopulatePlayerGameSpeedComboBox(GameWindow *comboBox, Int percent);
Int PlayerGameSpeedFromComboBox(GameWindow *comboBox, Int fallback);

/* The same rules as data, for the room's side bar (GameClient/RoomPanel.h), which draws them itself.  A rule is a
	 tick or a pick from RoomRuleChoices; setting one changes the game alone, and the room sends its options after. */
enum RoomRule
{
	ROOM_RULE_CASH, ROOM_RULE_INCOME, ROOM_RULE_PILE, ROOM_RULE_TECH, ROOM_RULE_REGROW, ROOM_RULE_DAY_NIGHT,
	ROOM_RULE_SPEED, ROOM_RULE_SUPERWEAPONS, ROOM_RULE_PEACE, ROOM_RULE_UNITS, ROOM_RULE_PRO, ROOM_RULE_ORIGINAL_ARMIES, ROOM_RULE_STATS,
	ROOM_RULE_EXTREME_AI, ROOM_RULE_SURRENDER, ROOM_RULE_FEARLESS,
	ROOM_RULE_TEAM_SIZE, ROOM_RULE_MIXED, ROOM_RULE_AOD_LEVEL, ROOM_RULE_POINTS, ROOM_RULE_MINUTES,
	ROOM_RULES
};
const char *RoomRuleLabel( const GameInfo *game, RoomRule rule );
Bool RoomRuleIsTick( RoomRule rule );
Int RoomRuleValue( const GameInfo *game, RoomRule rule );
/// the host may change it now: the armies and the record are fixed when the room is made, and computers have no peace
Bool RoomRuleMayChange( const GameInfo *game, RoomRule rule );
void RoomRuleSet( GameInfo *game, RoomRule rule, Int value );
std::vector<Int> RoomRuleChoices( const GameInfo *game, RoomRule rule );
/// a value in the word or two a room has for it
UnicodeString RoomRuleWords( RoomRule rule, Int value );
/// the rules a room of this game's mode leaves to its host, in the order they are shown; a skirmish has none of those
/// made for people playing each other, and no preset that is about one
std::vector<RoomRule> RoomRulesOfMode( const GameInfo *game );
enum RoomPreset { ROOM_PRESET_STANDARD, ROOM_PRESET_PRO, ROOM_PRESET_NO_RUSH, ROOM_PRESET_CHAOS, ROOM_PRESETS };
/// none in a Deathmatch, whose rules are its own
Bool RoomPresetIsThere( const GameInfo *game, RoomPreset preset );
Bool RoomPresetIsOn( const GameInfo *game, RoomPreset preset );
void RoomPresetSet( GameInfo *game, RoomPreset preset );

/// the armies a seat of this game may play, retail's first, as player templates; Random and the observer are not among them
std::vector<Int> RoomArmies( const GameInfo *game );
/// the same a mod at a time, the game's own (-1) first
struct RoomModArmies
{
	Int mod;
	std::vector<Int> armies;
};
std::vector<RoomModArmies> RoomArmiesByMod( const GameInfo *game );
/// a loaded mod's name, "Zero Hour" for the game's own armies
UnicodeString RoomModName( Int mod );
/// an army's name as a room's list has it: its side's, after its mod's
UnicodeString RoomArmyName( Int playerTemplate );
/// the same without its mod's, for a list that shows one mod's armies
UnicodeString RoomArmyOwnName( Int playerTemplate );

// The lobby's own tab strip: one page of host settings, and the window that page covers - the chat
// log in the two network lobbies, the map info list in the skirmish one.  All three screens share
// these because only one lobby is ever up, and because a tab strip written three times drifts.
// InitLobbyTabs finds the windows and opens on the chat log; LobbyTabClicked answers TRUE when the
// click was one of the two tabs and it has already switched pages.
void InitLobbyTabs(GameWindow *parent, const char *layoutFilename,
									 const char *otherTabName, const char *otherWindowName);
Bool LobbyTabClicked(NameKeyType controlID);
void ShutdownLobbyTabs(void);

/// Categorized "All Rules" modal and quick rule presets shared by Skirmish, LAN and Online rooms.
Bool LobbyRulesModalHandleButton(NameKeyType controlID);
Bool LobbyRulesModalIsOpen(void);
void LobbyRulesModalClose(void);

// The personality column: one combo box a seat, one entry per personality aiPersonalityOffered keeps,
// in enum order with the value as item data, shown only on a computer player's seat and changed only by the host; on any
// other seat UpdateAIPersonaComboBoxes widens the player box over the empty column.  The
// layout in a stale Run/Window may not have the column, so a box that is not there stays NULL and
// its seat plays Normal.  HandleAIPersonaSelection answers TRUE when the click was one of the boxes
// and changed its slot, so a network lobby knows to send the options round.
void InitAIPersonaComboBoxes(GameWindow *parent, const char *layoutFilename,
														 GameWindow *comboPersona[], NameKeyType comboPersonaID[]);
void UpdateAIPersonaComboBoxes(GameInfo *myGame, GameWindow *comboPersona[]);
Bool HandleAIPersonaSelection(GameInfo *myGame, GameWindow *comboPersona[], NameKeyType comboPersonaID[],
															NameKeyType controlID);

// The handicap column: one combo box a seat, 100 down to 10 percent with the value as item data.
// Whoever may change a seat's team may change its handicap, so UpdateHandicapComboBoxes, called after
// UpdateSlotList, copies the team box's enabled state.  HandleHandicapSelection answers the new
// percent when the click was one of the boxes and is a change, 0 otherwise.  The host's pick goes into
// the slot, unless the options string has no room for it; a guest's waits for the host's slot list.
void InitHandicapComboBoxes(GameWindow *parent, const char *layoutFilename,
														GameWindow *comboHandicap[], NameKeyType comboHandicapID[]);
void UpdateHandicapComboBoxes(GameInfo *myGame, GameWindow *comboHandicap[], GameWindow *comboTeam[]);
Int HandleHandicapSelection(GameInfo *myGame, GameWindow *comboHandicap[], NameKeyType comboHandicapID[],
														NameKeyType controlID);

// What a seat row shows beside its combo boxes: a bar and a swatch in the seat's colour, a swatch in
// the team's colour (both framed like the check boxes), and in the network rooms a green card for
// a player who is ready and a gold edge round the host's.  All of it is drawn from the slot on every
// update and none of it takes input.  A layout without the windows (a stale Run/Window) leaves them
// NULL and the room looks as it did.
void InitLobbySeatVisuals(GameWindow *parent, const char *layoutFilename);
// Every combo box on the room's rules page opens a list that ends on the foot of a rules row below
// it, the rows' pitch read from the boxes themselves; none shows a box cut in half under it.
void SnapLobbyRulesLists(GameWindow *parent, const char *layoutFilename);
void UpdateLobbySeatVisuals(GameInfo *myGame);
void ShutdownLobbySeatVisuals(void);
// A game being deleted: the room stops drawing it. A LAN host leaving deletes the guest's game while
// the room is still on screen, sliding out, and the room's next frame read freed memory.
void ForgetLobbyRoomGame(const GameInfo *game);
// Which of the layout's seat rows shows each seat, -1 for a seat on no row. Every room's rows are its
// seats in order (the init calls above set that); the skirmish room scrolls more seats than it has
// rows over them and says here which row now shows which seat, for the card, bar and swatch windows
// and the personality column's widths. seatRow has MAX_SLOTS entries.
void SetLobbySeatRows(const Int seatRow[]);
// Team 0 to 3 (shown as 1 to 4) each have a colour none of the players can pick; no team is the
// empty seat's slate.  The map's start spots wear
// them too.
Color LobbyTeamColor(Int team);
Color LobbySeatColor(const GameSlot *slot);
// Black or white, whichever has the higher WCAG contrast on this fill.
Color LobbyTextColorOn(Color fill);
// A taken start spot over EA's PlayerStart drawn in this rectangle: its middle in the colour and its
// ring as EA drew it.  The room's spot buttons and the load screen's map both draw it.
void LobbyStartSpotFill(Int x, Int y, Int width, Int height, Color fill);
// A seat's colour or team swatch as the room draws it: the rules page's empty check box with the
// colour inside its hole.  The score screen's team bands draw it too.
void LobbySwatchFill(Int x, Int y, Int width, Int height, Color fill);
// The map pickers' Official / Unofficial radio buttons drawn as UIStyle tabs: the open one's label
// ACTIVE, a disabled one's MUTED.  The pickers' init sets it as both buttons' draw function.
void DrawMapListTab(GameWindow *window, class WinInstanceData *instData);
// The pickers' third tab, Random: a map type and a size.  The preview shows the shipped map the type
// names, as the Official tab would; the generated map is made on Accept, with a fresh seed, for the
// players seated then.  The picker's init calls RandomMapTabInit after filling its list (filling it
// moves the preview), its system callback offers every message to RandomMapTabHandle first, and
// Accept takes RandomMapTabMap(), which stages that map, whenever that is not empty.  allowed FALSE greys the tab out (a ranked
// online room plays official maps only).  A room seating more than SHIPPED_MAP_MAX_PLAYERS on a
// generated map opens on the tab; its picker lists only the maps with a start spot for every seat.
// RandomMapTabShutdown forgets the windows.
void RandomMapTabInit(const char *layoutFilename, GameWindow *parent, GameWindow *preview,
										GameWindow *startSpots[], const GameInfo *game, Bool allowed);
Bool RandomMapTabHandle(UnsignedInt msg, UnsignedIntPtr mData1, UnsignedIntPtr mData2);
AsciiString RandomMapTabMap(void);
void RandomMapTabShutdown(void);
// A generated map is for the players in the room, humans and AI, observers left out.  The host's
// room calls this every frame and again on Start: when the seat count no longer matches the map,
// the same seed, template and size are staged for the new count and become the room's map, CRC,
// size and start spots, so joiners rebuild it from the name.  TRUE when the map changed; the room
// then repaints and sends its options.
Bool FitRandomMapToRoom(GameInfo *game);
/// a generated map as a room picks one: its RandomMapSize, and its kind, one of RoomRandomKinds (empty lets the
/// generator choose).  The pickers' Random tab and the room's side bar remember one pick between them
struct RoomRandomPick
{
	Int size;
	AsciiString kind;
};
RoomRandomPick RoomRandomPickRemembered(void);
void RememberRoomRandomPick(const RoomRandomPick &pick);
std::vector<AsciiString> RoomRandomKinds(void);
const char *RoomRandomKindLabel(const AsciiString &kind);
/// a kind's sample map, for its preview; empty for a kind without one
AsciiString RoomRandomKindSample(const AsciiString &kind);
/// a new map of that size and kind for everybody seated, set as the room's; FALSE, the room as it was, when none could be made
Bool SetRoomRandomMap(GameInfo *game, Int size, const AsciiString &kind);
// Small Map's room (SM, SMALL-MAP-MODE.md): any map but a generated Tiny one gives way to a new Tiny map
// for the seats.  TRUE when the map changed, the same as FitRandomMapToRoom.
Bool FitSmallMapRoom(GameInfo *game);
/// The most start positions a shipped or user map has: WorldBuilder places eight.
enum { SHIPPED_MAP_MAX_PLAYERS = 8 };
// A room seating more than eight plays a map with a start spot for every seat: a custom map with
// that many, or a generated one. When its map has too few, the Random tab's remembered choice
// (RandomMap.ini) is staged for them and becomes the room's map, as FitRandomMapToRoom does; TRUE
// when the map changed. Only the skirmish room seats that many. whenTooSmall does the same at eight
// or fewer (a preset's eight on a four-player map); a map that holds them is kept.
Bool GenerateMapForCrowdedRoom(GameInfo *game, Bool whenTooSmall = FALSE);

// Direct Strike, the Direct Strike director's mode, in a staging room.  The mode is the map: a room whose
// map is a generated lane map ("-randommap <seed> [players] lane", RMG_v<n>_<seed>_<n>p_..._lane, or
// _lanea1b12 for a room whose seats leave a gap) is a Direct Strike room on every machine, so nothing new
// travels in the options string and a joiner, a replay and the game list all read the mode off the map's
// name.  There is no map choice: the host stages a fresh lane map from a new seed (SetDirectStrikeMap),
// the skirmish room on Start and a network room when it opens, and the seed reaches the other seats in
// the name.  The map has a build plot for each seat filled and none for the rest, so the host makes it
// again from the same seed whenever the seats change (FitRandomMapToRoom); the seats are in the name.
Bool IsDirectStrikeMap(const AsciiString &map);
// a lane map from a seed off the clock for the room's filled seats, staged, in the map cache and the
// game's, CRC and size with it
Bool SetDirectStrikeMap(GameInfo *game);
// The seats under the mode's rules, for a host to call before it shows or sends the slot list.  The
// seat is the place: seats 1, 3 and 5 are team 1, 2, 4 and 6 team 2, and seat n is start n, which is
// how the director pairs starts with teams.  A player sits where his start says (he moves by asking
// for another start, the rooms' own start spot path), every other seated slot takes the seat it was
// shown at (DirectStrikeSeats) as its start, and the team follows the seat.  Seats past six are
// closed, the observer becomes Random, and the rules that
// mean nothing here (unit limit, peace time, income sharing, the tech and supply rules, Pro Rules) go
// off.  TRUE when it changed anything, so a network host sends the options again.
Bool FitDirectStrikeRoom(GameInfo *game);
// which of the first six slots shows at which seat, DirectStrikeLobby_seats over the slot list: the
// same answer on every machine of the room
void DirectStrikeSeats(const GameInfo *game, Int seatOf[], Int slotAt[]);
// TRUE when the player in `slot` may move to `seat`: a seat of the six whose slot is open or holds a
// computer.  DirectStrikeTakeSeat moves him: an open seat's start becomes his, a computer there swaps
// starts with him.  The host and a skirmish take a seat with it, and the host takes a joiner's request
// ("StartPos=") with it, so a seat closed or taken by a human meanwhile is refused.  TRUE when it moved
Bool DirectStrikeCanTakeSeat(const GameInfo *game, Int slot, Int seat);
Bool DirectStrikeTakeSeat(GameInfo *game, Int slot, Int seat);
// The room itself is the classic one (InitLobbySeatVisuals and the room look): two teams of three in
// seat order, the island in the map column, game speed, the team size and Mixed as its rules.
enum
{
	APOCALYPSE_SEATS = 4,					///< a network room's co-op seats: RMG_APOC_SEATS_MOST, which clampSettings holds the map to
	APOCALYPSE_SKIRMISH_SEATS = 1,		///< the skirmish room's: the player alone (the owner, 2026-11-27)
};
// Apocalypse in the skirmish room: like Direct Strike the map's name carries the mode
// (ApocalypseDirector wakes on its waypoints), so nothing travels in the options string.  A fresh
// Apocalypse map for the room's seats, staged, in the cache and the game's, CRC and size with it
Bool SetApocalypseMap(GameInfo *game, Bool allSeats = FALSE);	// allSeats: four starts, so a network room opens four seats
// No computer seats (the owner, 2026-11-27): one becomes Open within the room's seats and Closed past
// them, as does any empty seat past them; the seated players on starts 1..n in seat order (the day
// waves' first front faces start 1), and the rules that mean nothing in a co-op survival off.  seats is
// APOCALYPSE_SEATS for a network room, APOCALYPSE_SKIRMISH_SEATS for the skirmish room; TRUE when it
// changed anything
Bool FitApocalypseRoom(GameInfo *game, Int seats = APOCALYPSE_SEATS);
// the SlotState FitApocalypseRoom gives seat `seat` of a room of `seats` that holds SlotState `state`
Int ApocalypseSeatState(Int seat, Int seats, Int state);
// a generated Apocalypse map ("rmg_v<n>_<seed>_<n>p_<cells>c_apocalypse"), by its name or its folder's,
// '\' or '/' paths alike: how a joiner, a game list and a network room know the mode
Bool IsApocalypseMap(const AsciiString &map);
// A generated Art of Defense map (its name's "_aod" tail). Humans only (the owner, 2026-11-28): a room on
// one has no computer seats, FitRandomMapToRoom opens any it finds, and the map is built for the humans.
Bool IsAodMap(const AsciiString &map);
// A generated King of the Hill map (its name's "_koth" tail): a classic room on it, teams and computers as any,
// the map made again for the seats (FitRandomMapToRoom), its two rules the room's (KothDirector.h).
// SetKothMap stages a fresh one for the room's seats, or for eight starts with allSeats (a network room)
Bool IsKothMap(const AsciiString &map);
Bool SetKothMap(GameInfo *game, Bool allSeats = FALSE);
// the rules a King of the Hill room hides go to their plain values; TRUE when it changed anything
Bool FitKothRoom(GameInfo *game);
// A Deathmatch room (DeathmatchDirector.h) is a classic room whose game has a kill target: any map, the target and
// limit in the hill rules' rows.  The rules it hides go plain and the two are clamped to the room's choices; nothing
// off a Deathmatch.  TRUE when it changed anything
Bool FitDeathmatchRoom(GameInfo *game);
// the string key of an Art of Defense difficulty's name, the AI ladder's word (AOD_LEVEL_*, AodDirector.h)
const char *AodLevelNameKey(Int level);
// The Art of Defense mode (the owner, 2026-11-28: a mode button and a room of its own, like Direct Strike):
// up to six humans, the player alone in the skirmish room.  SetAodMap stages a fresh generated map for the
// room's humans, or for six starts with allSeats so a network room opens six seats (FitRandomMapToRoom makes
// it again for the humans seated).  FitAodRoom opens computer seats and closes the seats past `seats`, as
// FitApocalypseRoom does, and puts every seated player on AOD_ROOM_TEAM at full health; TRUE when it changed anything
enum { AOD_SEATS = 6, AOD_SKIRMISH_SEATS = 1, AOD_ROOM_TEAM = 0 };
Bool SetAodMap(GameInfo *game, Bool allSeats = FALSE);
Bool FitAodRoom(GameInfo *game, Int seats = AOD_SEATS);
// An Apocalypse room shows its four seats only: every window of the layout's seat rows from this row on
// hidden.  A room calls it after each slot list repaint, which would show them again
void HideLobbySeatRowsFrom(GameWindow *parent, const char *layoutFilename, Int firstHiddenRow);
// The Apocalypse room's figures (MENU-REDESIGN.md package 3b, README-apocalypse-room.md), read from the
// director's constants and roster so the room never says what the match does not do.  Game seconds from
// the start to the fall of night `night` (from 1): day and dusk, then a whole cycle a night
Int ApocalypseNightFallsAt(Int night);
/// game seconds as the clock on the wall reads them at that game speed percent (150 plays them 1.5x)
Int ApocalypseWallSeconds(Int gameSeconds, Int speedPercent);
/// the roster rows a roll may draw that first come on night `night` (0 for day one), in roster order,
/// at most `most` into kinds; how many there are.  Bosses and what only a brood leaves are not rolled
Int ApocalypseNewKindsOfNight(Int night, Int kinds[], Int most);

// The Classic room in the menu language (docs/plans/MENU-REDESIGN.md package 3a in the wrapper, the
// design README-classic-room.md).  The three rooms keep their layouts' windows; InitLobbySeatVisuals
// gives them frame A, the heads, the drawn rows and the menu's keys, and UpdateLobbySeatVisuals lays
// the seat rows out from a team-grouped order: one head a team, teams from the fewest seats to the
// most (seated players with no team first, open and closed seats with no team last), a scroll past
// what the seat column holds, every row the same size at 32 seats as at 8.  A team change takes its
// row to its new group only once the team list has closed.  Everything at 1080, in board pixels.
enum
{
	LOBBY_ROW_SEAT = 56,				///< every seat's row, seated, open or closed: one line of 40 tall boxes, 16 between rows
	LOBBY_ROW_SEAT_COMPACT = 42,		///< compact occupied row for 10+ seat rooms (desktop)
	LOBBY_ROW_EMPTY_COMPACT = 34,		///< compact open/closed row for 10+ seat rooms (desktop)
	LOBBY_ROW_HEAD = 32,				///< a team's head: a multiple of 8, so the rows' boxes stay on the grid across it (34 left 50 between them)
	LOBBY_ROW_HEAD_COMPACT = 28,		///< compact team head for 10+ seat rooms (desktop)
	LOBBY_ROW_STRIP = 26,				///< "n SEATS ABOVE" or "BELOW" at the window's edge
	LOBBY_SEATS_TOP = 160,
	LOBBY_SEATS_BOTTOM = 952,
	LOBBY_GROUP_ALONE = -1,			///< seated players with no team, under NO TEAM, EACH ALONE
	LOBBY_GROUP_UNSEATED = -2		///< open and closed seats with no team, under NO TEAM YET
};
struct LobbySeatState
{
	Int team;			///< the team the order sorts the seat by, -1 for none
	Bool seated;	///< a human or a computer sits there
};
struct LobbyRoomItem
{
	Bool head;		///< a team's head; else a seat's row
	Int group;		///< the team, or LOBBY_GROUP_ALONE / LOBBY_GROUP_UNSEATED
	Int slot;			///< the seat a row shows, -1 for a head
	Int count;		///< the seats in the group, for a head
	Int top;			///< from the window's top
	Int height;
};
struct LobbyRoomPlan
{
	LobbyRoomItem items[ 2 * MAX_SLOTS ];
	Int itemCount;
	Int order[ MAX_SLOTS ];		///< every seat, in the order the room shows them
	Int orderCount;
	Int scroll;								///< the first seat shown, an index into order
	Int maxScroll;
	Int above, below;					///< seats past the window's top and foot
};
/// the seats of count slots in the room's order: groups as above, slots in order inside a group;
/// group[] is each ordered seat's group
void LobbyOrderSeats( const LobbySeatState seats[], Int count, Int order[], Int group[] );
/// the window of that order from scroll (clamped) in height pixels, at most mostShown rows: the first
/// seat's head always (a group the window cuts repeats it), whole rows only, a strip for what is past
/// either edge.  A team's head is teamHeadHeight tall: a One Flag room's carries the team's boxes on a seat's line
void LobbyPlanRoom( const LobbySeatState seats[], Int count, Int scroll, Int height, Int mostShown, LobbyRoomPlan &plan,
	Int teamHeadHeight = LOBBY_ROW_HEAD, Bool compact = FALSE );
/// the Apocalypse room's window instead: the survivors' head, then `count` seats in seat order, every
/// row a seated row's height (an open seat says what it adds), at most mostShown and `seats`, no scroll.
/// The Art of Defense room takes it too with its six seats: one team, no groups to sort by
void ApocalypsePlanRoom( Int count, Int mostShown, LobbyRoomPlan &plan, Int seats = APOCALYPSE_SEATS );
/// a plan whose every seat shows, in height pixels: each seat's row grown by the same amount, at most
/// grow, and the list stood at the top, what is left under it.  A plan that scrolls is left as it is
void LobbyGrowRoomPlan( LobbyRoomPlan &plan, Int height, Int grow );
/// Every room has fewer rows than seats: the plan hands its binder the seats the window shows (seat 0
/// first when shown), and the room points its rows at them and repaints them.  A Direct Strike skirmish
/// room sets none and lists its six seats on their own rows.
typedef void (*LobbyRowBinder)( const Int seats[], Int count );
void SetLobbyRowBinder( LobbyRowBinder binder );

/** A network room's rows over its 32 seats (the skirmish room keeps its own table).  The menu hands in its
	per-seat window arrays, the first one deciding which rows the layout has, and bind points each seat's
	entries at the row that shows it and NULLs the rest, so every slot loop and handler keeps going by seat
	and a row's message reaches the seat it shows.  While every seat shown has a row of its own number the
	rows stay on their own seats, as the eight-row rooms always had them. */
class LobbySeatRows
{
public:
	enum { MAX_ARRAYS = 12 };
	LobbySeatRows( void ) { reset(); }
	void reset( void );
	/// a per-seat array of windows and its ids (NULL for none); the first one added counts the rows
	void add( GameWindow *windows[], NameKeyType ids[] = NULL );
	/// the rows the layout has, read from the arrays as the menu filled them by seat number
	void capture( void );
	/// the window shows these seats: TRUE when a row now shows another seat (its lists closed first)
	Bool bind( const Int seats[], Int count );
	Int rowCount( void ) const { return m_rows; }
	Int seatOf( Int row ) const { return row >= 0 && row < m_rows ? m_rowSeat[ row ] : -1; }
private:
	GameWindow **m_windows[ MAX_ARRAYS ];
	NameKeyType *m_ids[ MAX_ARRAYS ];
	GameWindow *m_rowWindows[ MAX_ARRAYS ][ MAX_SLOTS ];
	NameKeyType m_rowIds[ MAX_ARRAYS ][ MAX_SLOTS ];
	Int m_arrays;
	Int m_rows;
	Int m_rowSeat[ MAX_SLOTS ];
};

/** The big games in one pick, the skirmish room's and the network rooms' one list (SkirmishGameOptionsMenu,
	LanGameOptionsMenu, RoomPanel's Players page).  Seats a team in order; a free-for-all is one entry. */
enum { LOBBY_PRESET_MIXED = -1, LOBBY_PRESET_MAX_TEAMS = 8 };
struct LobbyPreset
{
	const char *label;
	Int teams[ LOBBY_PRESET_MAX_TEAMS ];
	Bool freeForAll;
	Int allies;			///< the first team's computers' pick (SlotApplyPick), or LOBBY_PRESET_MIXED
	Int enemies;
};
Int LobbyPresetCount( void );
const LobbyPreset &LobbyPresetAt( Int index );
Int LobbyPresetSeats( const LobbyPreset &preset );
/// the presets under a heading a seat count, item data the preset's index; one with fewer seats than
/// humans greyed out with item data -1, as a heading's
void LobbyAddPresetRows( GameWindow *listBox, Int humans );
/// the room's humans keep their seats and take the preset's first places, team by team in seat order;
/// the other places go to the other seats in seat order as computers at the preset's level, on a random
/// army and colour; every seat left over closes.  FALSE, and nothing changed, when the room has more
/// humans than the preset seats
Bool LobbyApplyPreset( GameInfo *game, const LobbyPreset &preset );
/// every seat without a player that is not closed takes the pick (SlotApplyPick, or LOBBY_PRESET_MIXED) and keeps its team
void LobbyFillSeats( GameInfo *game, Int pick );
/// the ways a room of that many seats divides, the evenest first and everyone alone last: those presets' teams, a
/// shape once, and for a room under eight its own
std::vector<LobbyPreset> RoomShapes( Int seats );
/// the seat onto a team.  An empty seat there takes the team it came from, so a room's teams keep their sizes
void RoomSeatToTeam( GameInfo *game, Int seat, Int team );
/// The room's map at its own shape in the right column: a wide map 542 wide and at most 278 tall
/// with its name under it, a squarer one 324 tall at the left with its name beside it.  Only the
/// room's own map window moves; a picker's passes through.  positionStartSpots calls it first.
void FitLobbyRoomMap( GameWindow *mapWindow, const MapMetaData *map );
/// a room's Update: lays the rows out again when a held team change or a scroll is owed
void LobbyRoomUpdate( void );
/// a room's Input: the wheel over the seats and a click on a strip or the track scroll them, a press
/// on the track's thumb drags it (the room passes its GWM_LEFT_DRAG and GWM_LEFT_UP too); TRUE when
/// it took the message
Bool LobbyRoomInput( UnsignedInt msg, UnsignedIntPtr mData1 );

// The phone's room (GUIUtil.cpp, "The phone's room"): with the touch flag on and a room's Touch master
// loaded, the room and its pickers draw through a lens from the 1920x1080 design onto a 2400x1080
// touch board.  With it off these are UIStyle's boardRect, pxOn and menuFont.
/// the lens is on: a touch room is up
Bool LobbyRoomTouch( void );
/// the lenses: the room's (seat rows 56 to 131), the map picker's over the seat column (its grid at one
/// scale both ways) and the army picker's over the whole room
enum { LOBBY_LENS_ROOM, LOBBY_LENS_PICKER, LOBBY_LENS_PANEL };
/// a 1080 design rectangle on screen, through that lens when the lens is on
IRegion2D LobbyLensRect( Int lens, Int left, Int top, Int right, Int bottom );
/// a screen point back to the 1080 design through that lens
void LobbyLensUnmap( Int lens, Int screenX, Int screenY, Int *x, Int *y );
/// LobbyLensRect through the room's lens
IRegion2D LobbyRoomRect( Int left, Int top, Int right, Int bottom );
/// a rectangle of the 2400x1080 touch board on screen, as the window loader fits a touch master
IRegion2D LobbyTouchRect( Int left, Int top, Int right, Int bottom );
/// a design length (a padding, a line) on screen
Int LobbyRoomPx( Real at1080 );
/// a touch board length on screen
Int LobbyTouchPx( Int touchLength );
/// a menu font at a 1080 size; the spec's dp sizes while the lens is on
GameFont *LobbyMenuFont( Int px1080, Bool bold = FALSE );
/// UIStyle::menuHeader; with the lens on, the title from touchLeft on the touch board's top bar
void LobbyMenuHeader( DisplayString *title, DisplayString *subtitle, Int touchLeft );

// The touch room's seat sheet (the owner's 2026-12-04 decision): a seat's row shows its name, army and
// colour; a tap on it opens a sheet over the whole safe area with the row's own boxes in it, so every
// pick still goes through the room's handlers.  BACK, Escape or the phone's Back close it.
/// the boxes a seat's sheet can hold, in the order it lays them out
enum { LOBBY_SHEET_PLAYER, LOBBY_SHEET_PERSONA, LOBBY_SHEET_ARMY, LOBBY_SHEET_COLOUR, LOBBY_SHEET_TEAM,
	LOBBY_SHEET_HANDICAP, LOBBY_SHEET_FIELDS };
/// the room's mode, as far as a seat's boxes go: Apocalypse has no team, Art of Defense neither team nor
/// handicap, Direct Strike no handicap
enum { LOBBY_SEATS_CLASSIC, LOBBY_SEATS_APOCALYPSE, LOBBY_SEATS_AOD, LOBBY_SEATS_DIRECT_STRIKE };
/// which boxes a seat's sheet holds, LOBBY_SHEET_* in order into fields; their count
Int LobbySeatSheetFields( Bool seated, Bool persona, Int mode, Int fields[ LOBBY_SHEET_FIELDS ] );
/// field index's label band and box in a sheet's body: two a line, band then box tall, gap between
void LobbySeatSheetSpot( const IRegion2D &body, Int index, Int gap, Int band, Int box, IRegion2D *label, IRegion2D *field );
/// the same for a sheet of count fields as it is drawn: an odd count's first field across the whole body,
/// the lines spread evenly down the body's height (never closer than gap), so no sheet leaves an empty half
void LobbySeatSheetPlace( const IRegion2D &body, Int index, Int count, Int gap, Int band, Int box, IRegion2D *label, IRegion2D *field );
/// Escape or the phone's Back while a seat sheet is open: closes it on the key's release; TRUE when a
/// sheet was open, so the room's own Escape (leaving the room) is not run
Bool LobbySeatSheetEscape( Bool released );

// The mode a host's room is for, the Create Game and Host buttons' question.  Set by the lobby that
// asked, read by the room it opens: LAN spends it at room init, online keeps it while hosting
// (OnlinePeer's game.host and the options it holds back until the mode's map is staged).
// One Flag (CP=1, CAPTAIN-MODE.md) and Nomad (SM=1, SMALL-MAP-MODE.md) are classic rooms whose game has the
// option set; the server hears "classic".
enum HostGameMode { HOST_MODE_CLASSIC = 0, HOST_MODE_DIRECT_STRIKE, HOST_MODE_APOCALYPSE, HOST_MODE_AOD, HOST_MODE_COOP,
	HOST_MODE_ONE_FLAG, HOST_MODE_NOMAD, HOST_MODE_KOTH, HOST_MODE_DEATHMATCH };
extern Int TheHostGameMode;

// Co-op missions (COOP-MISSIONS.md): two humans share the mission's one country.  The missions page, online or
// offline, fills TheCoopPick and hosts a HOST_MODE_COOP room, out of the custom games and their list; that
// room's init spends the pick into its game (GameInfo::setCoop) on the mission's map.
// kind is GameInfo's: 1 a campaign mission, 2 a Challenge.
enum { COOP_SEATS = 2 };
struct CoopPick
{
	Int kind;							///< 0 none, 1 campaign, 2 Challenge
	AsciiString campaign;	///< the campaign's name in Campaign.ini ("USA", "GEN_GLA", "CHALLENGE_3")
	Int mission;					///< its index in the campaign, from 0
	Int difficulty;				///< GameDifficulty
	Int general;					///< a Challenge's general (ChallengeGenerals' index), else -1
};
extern CoopPick TheCoopPick;
/* A co-op win's NEXT MISSION on the score screen: both players on the missions page, the host hosting TheCoopPick
	 (already the next mission) and asking its partner again (invite{mate}), the partner taking that host's
	 invite.  until 0: none; it lapses, so a partner who pressed Exit leaves the host waiting alone in its room,
	 free to ask anyone. */
struct CoopContinue
{
	Bool host;
	AsciiString hostNick;		///< whose invite the partner takes
	UnsignedInt until;			///< Clock_Milliseconds deadline
};
extern CoopContinue TheCoopContinue;
enum { COOP_CONTINUE_MS = 60000 };
Bool CoopContinueLive( void );		///< the deadline not passed; clears it once it has
/// the partner's side: the host's next-mission invite, which the missions page takes by itself
Bool IsCoopContinueInvite( const AsciiString &mode, const AsciiString &nick );
/// what a co-op room says it plays: "USA 3, Hard", a Challenge's general by name
UnicodeString CoopMissionLabel( Int kind, const AsciiString &campaign, Int mission, Int difficulty, Int general );
// The mode question, a box in the menu language (GameModeBox.wnd's windows, drawn by code): three
// cards, Classic lit as Enter's, and Cancel, which answers nothing.  `modsOnly` TRUE is the old Mods
// buttons' question without the Classic card; FALSE asks all three, Create Game's.  `solo` words it
// for Solo Play (its facts count the computer seats).  `online` leaves out what the server cannot list
// yet (King of the Hill).  The answer gets the HostGameMode picked
void AskGameMode(void (*answer)(Int mode), Bool modsOnly = TRUE, Bool solo = FALSE, Bool online = FALSE);
/// one of that question's cards, for the online pages
struct GameModeCard
{
	Int mode;						///< HostGameMode
	const char *kind;		///< the game server's word for it
	const char *nameKey, *lineKey, *seatsKey;
};
/// the cards the server hosts, in the question's order
std::vector<GameModeCard> GameModesHosted(void);
/// the online pages' game of the day: those in turn, one a day since 1970
GameModeCard GameModeOfDay(Int day);
/// a HostGameMode's card with the seats it has offline, Classic's for a mode without one
GameModeCard GameModeSolo(Int mode);
/// the name of the mode a server's word names, NULL for one with no card
const char *GameModeNameKey(const AsciiString &kind);
/// a mode's painting over the box, or the emblem drawn for it without one
void DrawGameModePicture(Int mode, const IRegion2D &box);
/// a mode's name with its version tag after it ("Direct Strike v1.0"): the name's key, then the one key
/// that holds the version for every place the mode is named; the bare name when that key is missing or empty
UnicodeString ModeNameWithVersion(const char *nameKey, const char *versionKey);

void EnableSlotListUpdates( Bool val );
Bool AreSlotListUpdatesEnabled( void );

void UpdateSlotList( GameInfo *myGame, GameWindow *comboPlayer[],
										GameWindow *comboColor[], GameWindow *comboPlayerTemplate[],
										GameWindow *comboTeam[], GameWindow *buttonAccept[], 
										GameWindow *buttonStart, GameWindow *buttonMapStartPosition[] );

void EnableAcceptControls(Bool Enabled, GameInfo *myGame, GameWindow *comboPlayer[],
										GameWindow *comboColor[], GameWindow *comboPlayerTemplate[],
										GameWindow *comboTeam[], GameWindow *buttonAccept[], GameWindow *buttonStart,
										GameWindow *buttonMapStartPosition[], Int slotNum = -1);

// Tracks the last seen lobby state and emits locally translated system chat lines whenever a rule,
// map, or seat changes.  The first call after reset() seeds the baseline silently.
class LobbyChangeLog
{
public:
	LobbyChangeLog( void );
	void reset( void );
	void diffAndUpdate( const GameInfo *game, std::vector<UnicodeString> &outLines );

private:
	struct SlotSnap
	{
		Int pick;
		UnicodeString name;
		Int color;
		Int faction;
		Int team;
		Int handicap;
	};

	Bool m_initialized;
	AsciiString m_mapName;
	Int m_startingCash;
	UnsignedShort m_superweapons;
	Bool m_oldFactionsOnly;
	Int m_peaceTime;
	Int m_unitLimit;
	Bool m_proRules;
	Int m_incomeSharing;
	Int m_techRespawn;
	Int m_supplyPileLimit;
	Bool m_dayNight;
	Bool m_supplyRegrow;
	Bool m_extremeAI;
	Bool m_aiSurrender;
	Bool m_fearlessAI;
	Bool m_captain;
	Bool m_smallMap;
	Bool m_directStrikeMixed;
	Int m_aodLevel;
	Int m_gameSpeedPercent;
	SlotSnap m_slots[MAX_SLOTS];
};

// Pre-start 5-second countdown modal shared by LAN and Online staging rooms, with a Cancel button.
void LobbyStartModalShow( Int seconds, void (*onCancel)(void) );
void LobbyStartModalHide( void );
Bool LobbyStartModalIsOpen( void );

#endif // __GUIUTIL_H__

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

// FILE: SoloSkirmish.cpp /////////////////////////////////////////////////////////////////////////
//
// The offline game's Skirmish page (SoloShell.h): the six modes, the match's map and rules or how its mode goes, and
// the room's bar, on a match kept by SkirmishRoom.h.  The room panel owns the pane and calls drawRoomPage for what
// stands beside its bar, so its own cards open over it.  The presets and his record take the middle's place.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/BattleHonors.h"
#include "Common/SkirmishBattleHonors.h"
#include "GameClient/Display.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/GameText.h"
#include "GameClient/LoadScreen.h"
#include "GameClient/MapEditor.h"
#include "GameClient/MapUtil.h"
#include "GameClient/MessageBox.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/OnlineProfilePage.h"
#include "GameClient/RoomPanel.h"
#include "GameClient/ShellHooks.h"
#include "GameClient/SkirmishRoom.h"
#include "GameClient/SoloShell.h"
#include "GameClient/WindowLayout.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/GUIUtil.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/RoomPicks.h"
#include "GameNetwork/GameSpy/LobbyUtils.h"

enum { LEFT = 60, LEFT_END = 420, MIDDLE = 440, MIDDLE_END = 1410, TOP = 130, FOOT = 1028, GAP = 12, PAD = 16, HEAD = 22 };
enum { MAP_FOOT = 598, RULES_TOP = MAP_FOOT + GAP };

static const Int MODES[] = { HOST_MODE_CLASSIC, HOST_MODE_DIRECT_STRIKE, HOST_MODE_KOTH, HOST_MODE_DEATHMATCH, HOST_MODE_APOCALYPSE, HOST_MODE_AOD };

enum Middle { MIDDLE_ROOM, MIDDLE_PRESETS, MIDDLE_RECORD };
static Middle s_middle = MIDDLE_ROOM;

static const Int MEDAL_LEVELS[] = { SLOT_EASY_AI, SLOT_MED_AI, SLOT_BRUTAL_AI };
static struct
{
	AsciiString map;								///< whose medals these are
	Int beaten[ ARRAY_SIZE( MEDAL_LEVELS ) ];		///< the most computers of that level he beat on it at once
} s_medals;
static struct SkirmishRecord		// named on purpose: see SoloHome.cpp's s_record
{
	Int wins, losses, streak, bestStreak;
	std::vector<SkirmishHonor> honors;
} s_record;

//-------------------------------------------------------------------------------------------------
// The room.
//-------------------------------------------------------------------------------------------------

/// the mode makes a map of its own for every match: its painting stands where the others have the map
static Bool makesMap( void )
{
	const Int mode = SkirmishRoomMode();
	return mode != HOST_MODE_CLASSIC && mode != HOST_MODE_DEATHMATCH;
}

static Bool hasPresets( void )
{
	const Int mode = SkirmishRoomMode();
	return mode == HOST_MODE_CLASSIC || mode == HOST_MODE_DIRECT_STRIKE || mode == HOST_MODE_DEATHMATCH;
}

static Bool isPlayedAlone( void )
{
	const Int mode = SkirmishRoomMode();
	return mode == HOST_MODE_APOCALYPSE || mode == HOST_MODE_AOD;
}

static RoomPanelFacts readFacts( void )
{
	const Int mode = SkirmishRoomMode();
	const UnicodeString modeName = LobbyModeName( mode );
	RoomPanelFacts facts;
	facts.game = TheSkirmishGameInfo;
	facts.isSkirmish = TRUE;
	facts.name = makesMap() ? modeName : homeMapName( TheSkirmishGameInfo->getMap() );
	facts.mode = makesMap() ? TheGameText->fetch( "GUI:ApocalypseNewEveryMatch" ) : modeName;
	facts.hostMode = mode;
	facts.hosting = facts.seatOpen = facts.keyLive = TRUE;
	facts.hasPresets = hasPresets();
	facts.goLine = isPlayedAlone() ? TheGameText->fetch( "GUI:MissionAlone" )
		: homeJoined( facts.name, RoomRuleWords( ROOM_RULE_SPEED, RoomRuleValue( TheSkirmishGameInfo, ROOM_RULE_SPEED ) ) );
	return facts;
}

static void readMedals( void )
{
	const AsciiString map = TheSkirmishGameInfo->getMap();
	if (map == s_medals.map)
		return;
	const SkirmishBattleHonors honors;
	s_medals.map = map;
	for (size_t i = 0; i < ARRAY_SIZE( MEDAL_LEVELS ); ++i)
		s_medals.beaten[ i ] = honors.getEnduranceMedal( map, MEDAL_LEVELS[ i ] );
}

static void readRecord( void )
{
	const SkirmishBattleHonors honors;
	s_record.wins = honors.getWins();
	s_record.losses = honors.getLosses();
	s_record.streak = honors.getWinStreak();
	s_record.bestStreak = honors.getBestWinStreak();
	s_record.honors = SkirmishHonors( honors );
}

//-------------------------------------------------------------------------------------------------
// The presses.
//-------------------------------------------------------------------------------------------------

static void changed( Bool )
{
	// the match is this copy's alone: nobody has to hear of it
}

static void pressStart( void )
{
	SkirmishRoomStart();
}

static void pressPresets( void )
{
	s_middle = s_middle == MIDDLE_PRESETS ? MIDDLE_ROOM : MIDDLE_PRESETS;
}

static void pressMode( Int mode )
{
	s_middle = MIDDLE_ROOM;
	if (mode == SkirmishRoomMode())
		return;
	SkirmishRoomKeep();
	SkirmishRoomSetMode( mode );
	SkirmishRoomOpen();
	roomPanelTick( readFacts() );		// a mode's map takes a second or two to make, and this is the picture that stands meanwhile
}

static void pressRecord( Int )
{
	readRecord();
	s_middle = MIDDLE_RECORD;
}

static void pressReset( Int )
{
	SkirmishBattleHonors honors;
	honors.clear();
	honors.write();
	s_medals.map.clear();
	readRecord();
}

static void pressBack( Int )
{
	s_middle = MIDDLE_ROOM;
}

static void pressOwnLoad( Int slot )
{
	if (SkirmishPresetLoad( slot ))
		s_middle = MIDDLE_ROOM;
}

static void pressOwnSave( Int slot )
{
	SkirmishPresetSave( slot );
}

static void pressOwnClear( Int slot )
{
	SkirmishPresetClear( slot );
}

static void pressPreset( Int preset )
{
	if (SkirmishPresetApply( LobbyPresetAt( preset ) ))
		s_middle = MIDDLE_ROOM;
}

static Bool escapePage( void )
{
	if (roomPanelEscape())
		return TRUE;
	const Bool wasOpen = s_middle != MIDDLE_ROOM;
	s_middle = MIDDLE_ROOM;
	return wasOpen;
}

//-------------------------------------------------------------------------------------------------
// What stands beside the bar.
//-------------------------------------------------------------------------------------------------

static void drawModes( const OnlineBoard &board )
{
	enum { CARD_GAP = 10, FADE = 84, FADE_TO = 225, DIMMED = 97, WORDS = LEFT + 18, WORDS_ROOM = 324, NAME_UP = 42, SEATS_UP = 18, LIT = 4 };
	const Real pitch = (Real)( FOOT - TOP + CARD_GAP ) / ARRAY_SIZE( MODES );
	for (size_t i = 0; i < ARRAY_SIZE( MODES ); ++i)
	{
		const GameModeCard card = GameModeSolo( MODES[ i ] );
		const Bool isPicked = MODES[ i ] == SkirmishRoomMode();
		const Real top = TOP + i * pitch, foot = top + pitch - CARD_GAP;
		const IRegion2D box = board.at( LEFT, top, LEFT_END, foot );
		DrawGameModePicture( MODES[ i ], box );
		if (!isPicked && !homeHovered( board.pane, box ))
			homeFill( box, GameMakeColor( 0, 0, 0, DIMMED ) );
		homeFade( board.at( LEFT, foot - FADE, LEFT_END, foot ), 0, FADE_TO, FALSE );
		const Color edge = isPicked ? UIStyle::ACTIVE : homeHovered( board.pane, box ) ? UIStyle::EDGE_LIT : UIStyle::FRAME;
		homeEdge( box, edge );
		if (isPicked)
		{
			homeEdge( board.at( LEFT + 1, top + 1, LEFT_END - 1, foot - 1 ), edge );
			const IRegion2D lit = board.at( LEFT, top, LEFT + LIT, foot );
			UIStyle::litLine( lit.lo.x, lit.lo.y, lit.hi.x - lit.lo.x, lit.hi.y - lit.lo.y, UIStyle::ACTIVE );
		}
		board.words( WORDS, foot - NAME_UP, TheGameText->fetch( card.nameKey ), UIStyle::MENU_TEXT_KEY, isPicked ? UIStyle::ACTIVE : UIStyle::INK, TRUE, HOME_LEFT, WORDS_ROOM );
		board.capitals( WORDS, foot - SEATS_UP, TheGameText->fetch( card.seatsKey ), UIStyle::INK, HOME_LEFT, WORDS_ROOM );
		homeCell( board.pane, box, pressMode, MODES[ i ] );
	}
}

/// what he has beaten on this map, against the fields the game gives a medal for; it opens his whole record
static void drawMedals( const OnlineBoard &board )
{
	enum { MEDALS_LEFT = 778, MEDALS_HEAD = 942, LINE = 956, CELLS = 968, CELLS_FOOT = 1012, CELL_GAP = 10, STAR_IN = 24, STAR_SIZE = 24, WORDS_IN = 44, WORDS_AIR = 8,
		GROUND = 150 };
	static const char *const LABELS[] = { "GUI:MapMedalEasy", "GUI:MapMedalMedium", "GUI:MapMedalHard", "GUI:MapMedalHardMax" };
	const MapMetaData *map = TheMapCache->findMap( TheSkirmishGameInfo->getMap() );
	const Int full = map ? map->m_numPlayers - 1 : 0, hardest = s_medals.beaten[ ARRAY_SIZE( MEDAL_LEVELS ) - 1 ];
	const Real right = MIDDLE_END - PAD, pitch = ( right - MEDALS_LEFT + CELL_GAP ) / ARRAY_SIZE( LABELS );
	board.head( MEDALS_LEFT, MEDALS_HEAD, "GUI:SoloWonOnMap" );
	board.chevron( right, MEDALS_HEAD );
	board.across( MEDALS_LEFT, LINE, right );
	for (size_t i = 0; i < ARRAY_SIZE( LABELS ); ++i)
	{
		const Bool isLast = i == ARRAY_SIZE( MEDAL_LEVELS );
		const Bool isWon = isLast ? full > 0 && hardest >= full : s_medals.beaten[ i ] > 0;
		UnicodeString words = TheGameText->fetch( LABELS[ i ] );
		if (isLast)
			words.format( TheGameText->fetch( LABELS[ i ] ), full );
		const Real left = MEDALS_LEFT + i * pitch, middle = ( CELLS + CELLS_FOOT ) / 2.0f;
		const IRegion2D cell = board.at( left, CELLS, left + pitch - CELL_GAP, CELLS_FOOT );
		homeFill( cell, GameMakeColor( 0, 0, 0, GROUND ) );
		homeEdge( cell, UIStyle::FRAME );
		const ICoord2D star = board.at( left + STAR_IN, middle, left + STAR_IN, middle ).lo;
		homeIcon( "Leader", star.x, star.y, STAR_SIZE, isWon ? UIStyle::INK : UIStyle::FRAME );
		board.words( left + WORDS_IN, middle, words, HOME_TAB_TEXT, isWon ? UIStyle::INK : UIStyle::MUTED, TRUE, HOME_LEFT,
			pitch - CELL_GAP - WORDS_IN - WORDS_AIR );
	}
	homeCell( board.pane, board.at( MEDALS_LEFT, MEDALS_HEAD - HEAD, right, CELLS_FOOT ), pressRecord );
}

/// the map editor, on the map he has picked or on an empty one
static void pressEditor( Int isNew )
{
	SkirmishRoomKeep();
	if (!MapEditor_open( isNew ? AsciiString::TheEmptyString : TheSkirmishGameInfo->getMap() ))
		MessageBoxOk( TheGameText->fetch( "GUI:MapEditor" ), TheGameText->fetch( "GUI:MapEditNotOpened" ), NULL );
}

static void drawEditorKeys( const OnlineBoard &board )
{
	enum { NEW_LEFT = 562, EDIT_LEFT = 710, KEY_WIDE = 140, KEY_TOP = TOP + 12, KEY_FOOT = KEY_TOP + 34 };
	homeKey( board.pane, board.at( NEW_LEFT, KEY_TOP, NEW_LEFT + KEY_WIDE, KEY_FOOT ), TheGameText->fetch( "GUI:MapEditNew" ), pressEditor, TRUE );
	homeKey( board.pane, board.at( EDIT_LEFT, KEY_TOP, EDIT_LEFT + KEY_WIDE, KEY_FOOT ), TheGameText->fetch( "GUI:MapEditEdit" ), pressEditor, FALSE );
}

static void drawMapAndRules( const OnlineBoard &board )
{
	const IRegion2D maps = board.at( MIDDLE, TOP, MIDDLE_END, MAP_FOOT ), rules = board.at( MIDDLE, RULES_TOP, MIDDLE_END, FOOT );
	homeBox( maps );
	board.head( MIDDLE + PAD, TOP + HEAD, "GUI:RoomMap" );
	drawEditorKeys( board );
	roomPanelMaps( maps );
	homeBox( rules );
	board.head( MIDDLE + PAD, RULES_TOP + HEAD, "GUI:RoomRules" );
	roomPanelRules( rules );
	if (SkirmishRoomMode() == HOST_MODE_CLASSIC)		// a Deathmatch's own rules stand there
		drawMedals( board );
}

/// three lines on how a mode is played
static UnicodeString howItGoes( Int line )
{
	static const char *const AOD[] = { "GUI:SoloAodLives", "GUI:SoloAodPay", "GUI:SoloAodBoss" };
	static const char *const KOTH[] = { "GUI:SoloKothTake", "GUI:SoloKothScore", "GUI:SoloKothWin" };
	switch (SkirmishRoomMode())
	{
		case HOST_MODE_AOD:
			return TheGameText->fetch( AOD[ line ] );
		case HOST_MODE_KOTH:
			return TheGameText->fetch( KOTH[ line ] );
		default:
			return LoadScreenTip( SkirmishRoomMode() == HOST_MODE_DIRECT_STRIKE ? "GUI:LoadTipDirectStrike" : "GUI:LoadTipApocalypse", line + 1 );
	}
}

/// a mode that makes its own map: its painting, how it goes and the few rules it leaves him, three to a row
static void drawMode( const OnlineBoard &board )
{
	enum { PAINTING_FOOT = 676, FADE = 200, FADE_TO = 235, NAME_UP = 78, FACT_UP = 36, WORDS_IN = 28, WORDS_ROOM = 914 };
	enum { LINES = 3, LINES_AT = 76, LINE_PITCH = 52, FIGURE_IN = 34, LINE_IN = 64, LINE_ROOM = 880 };
	enum { RULE_UP = 82, ROWS_UP = 58, ROW_PITCH = 42, ACROSS = 3, COLUMN_GAP = 28, COLUMN = ( MIDDLE_END - MIDDLE - 2 * PAD - ( ACROSS - 1 ) * COLUMN_GAP ) / ACROSS };
	std::vector<RoomRule> columns[ ACROSS ];
	Int rules = 0;
	for (RoomRule rule : RoomRulesOfMode( TheSkirmishGameInfo ))
		if (rule != ROOM_RULE_AOD_LEVEL)		// the bar has it
			columns[ rules++ % ACROSS ].push_back( rule );
	const Int lift = ( (Int)columns[ 0 ].size() - 1 ) * ROW_PITCH, painted = PAINTING_FOOT - lift, told = painted + GAP;

	const GameModeCard card = GameModeSolo( SkirmishRoomMode() );
	const IRegion2D painting = board.at( MIDDLE, TOP, MIDDLE_END, painted );
	DrawGameModePicture( card.mode, painting );
	homeFade( board.at( MIDDLE, painted - FADE, MIDDLE_END, painted ), 0, FADE_TO, FALSE );
	homeEdge( painting, UIStyle::FRAME );
	board.title( MIDDLE + WORDS_IN, painted - NAME_UP, TheGameText->fetch( card.nameKey ), WORDS_ROOM );
	board.words( MIDDLE + WORDS_IN, painted - FACT_UP, TheGameText->fetch( card.lineKey ), UIStyle::MENU_TEXT_KEY, UIStyle::INK, FALSE, HOME_LEFT, WORDS_ROOM );

	const IRegion2D box = board.at( MIDDLE, told, MIDDLE_END, FOOT );
	homeBox( box );
	board.head( MIDDLE + PAD, told + HEAD, "GUI:SoloHowItGoes" );
	for (Int line = 0; line < LINES; ++line)
	{
		const Int middle = told + LINES_AT + line * LINE_PITCH;
		board.words( MIDDLE + FIGURE_IN, middle, OnlineWords::number( line + 1 ), UIStyle::MENU_TEXT_ROW_FIGURE, UIStyle::ACTIVE, TRUE, HOME_CENTRE );
		board.words( MIDDLE + LINE_IN, middle, howItGoes( line ), UIStyle::MENU_TEXT_BODY, UIStyle::INK, FALSE, HOME_LEFT, LINE_ROOM );
	}
	board.across( MIDDLE + PAD, FOOT - RULE_UP - lift, MIDDLE_END - PAD );
	for (Int column = 0; column < ACROSS; ++column)
		roomPanelRuleRows( box, columns[ column ], (Real)( PAD + column * ( COLUMN + COLUMN_GAP ) ), COLUMN, (Real)( FOOT - ROWS_UP - lift - told ), ROW_PITCH );
}

/// a card over the whole middle, with a key back to the room
static void drawMiddleCard( const OnlineBoard &board, const char *title )
{
	enum { BACK_WIDE = 34, BACK_TOP = 6 };
	homeBox( board.at( MIDDLE, TOP, MIDDLE_END, FOOT ) );
	board.head( MIDDLE + PAD, TOP + HEAD, title );
	const IRegion2D back = board.at( MIDDLE_END - PAD - BACK_WIDE, TOP + BACK_TOP, MIDDLE_END - PAD, TOP + BACK_TOP + BACK_WIDE );
	homeMark( back, HOME_MARK_NO, homeHovered( board.pane, back ) ? UIStyle::EDGE_LIT : UIStyle::MUTED );
	homeCell( board.pane, back, pressBack );
}

static void drawRowGround( const OnlineBoard &board, const IRegion2D &row )
{
	enum { GROUND = 120 };
	homeFill( row, GameMakeColor( 0, 0, 0, GROUND ) );
	if (homeHovered( board.pane, row ))
		UIStyle::menuRow( row, UIStyle::ROW_HOVER );
}

/// his own four over the game's list
static void drawPresets( const OnlineBoard &board )
{
	enum { OWN_HEAD = 184, OWN_ROWS = 204, OWN_PITCH = 50, OWN_TALL = 42, ROW_LEFT = MIDDLE + PAD, ROW_RIGHT = MIDDLE_END - PAD, WORDS_IN = 14, OWN_ROOM = 510,
		KEY_WIDE = 120, KEY_PITCH = 130, KEY_IN = 4 };
	enum { LIST_TOP = 430, LIST_PITCH = 38, ROW_TALL = 32, COLUMNS = 2, COLUMN_GAP = 20, COLUMN_WIDE = ( ROW_RIGHT - ROW_LEFT - COLUMN_GAP ) / COLUMNS };
	drawMiddleCard( board, "GUI:LobbyPresets" );
	board.capitals( ROW_LEFT, OWN_HEAD, TheGameText->fetch( "GUI:SkirmishPresetCustomGroup" ), UIStyle::ACTIVE );
	for (Int slot = 0; slot < SKIRMISH_OWN_PRESETS; ++slot)
	{
		const Bool isFull = SkirmishPresetPlayers( slot ) > 0;
		const Int top = OWN_ROWS + slot * OWN_PITCH, foot = top + OWN_TALL;
		const IRegion2D row = board.at( ROW_LEFT, top, ROW_RIGHT, foot );
		drawRowGround( board, row );
		homeCell( board.pane, row, isFull ? pressOwnLoad : pressOwnSave, slot );
		board.words( ROW_LEFT + WORDS_IN, ( top + foot ) / 2, SkirmishPresetWords( slot ), UIStyle::MENU_TEXT_BODY, isFull ? UIStyle::INK : UIStyle::MUTED, FALSE, HOME_LEFT,
			isFull ? OWN_ROOM : ROW_RIGHT - ROW_LEFT - 2 * WORDS_IN );
		if (!isFull)
			continue;
		const struct { const char *label; HomePress press; } keys[] = { { "GUI:SkirmishPresetLoad", pressOwnLoad }, { "GUI:SkirmishPresetSave", pressOwnSave },
			{ "GUI:SkirmishPresetClear", pressOwnClear } };
		for (size_t key = 0; key < ARRAY_SIZE( keys ); ++key)
		{
			const Int right = ROW_RIGHT - KEY_IN - (Int)( ARRAY_SIZE( keys ) - 1 - key ) * KEY_PITCH;
			homeKey( board.pane, board.at( right - KEY_WIDE, top + KEY_IN, right, foot - KEY_IN ), TheGameText->fetch( keys[ key ].label ), keys[ key ].press, slot );
		}
	}

	// the game's under a head for every size, in two columns; a head goes with what it is over
	const Int lastOfColumn = ( FOOT - PAD - LIST_TOP ) / LIST_PITCH;
	Int column = 0, line = 0, group = 0;
	for (Int preset = 0; preset < LobbyPresetCount(); ++preset)
	{
		const LobbyPreset &each = LobbyPresetAt( preset );
		const Int seats = LobbyPresetSeats( each );
		const Bool isNewSize = seats != group;
		if (line + ( isNewSize ? 1 : 0 ) >= lastOfColumn)
		{
			++column;
			line = 0;
		}
		const Int left = ROW_LEFT + column * ( COLUMN_WIDE + COLUMN_GAP );
		if (isNewSize)
		{
			group = seats;
			UnicodeString words;
			words.format( TheGameText->fetch( "GUI:SkirmishPresetGroup" ), seats );
			board.capitals( left, LIST_TOP + line * LIST_PITCH + ROW_TALL / 2, words, UIStyle::ACTIVE );
			++line;
		}
		const Int top = LIST_TOP + line * LIST_PITCH;
		const IRegion2D row = board.at( left, top, left + COLUMN_WIDE, top + ROW_TALL );
		drawRowGround( board, row );
		board.words( left + WORDS_IN, top + ROW_TALL / 2, TheGameText->fetch( each.label ), UIStyle::MENU_TEXT_HINT, UIStyle::INK, FALSE, HOME_LEFT, COLUMN_WIDE - 2 * WORDS_IN );
		homeCell( board.pane, row, pressPreset, preset );
		++line;
	}
}

/// his whole record against the computer, and the key that forgets it
static void drawRecord( const OnlineBoard &board )
{
	enum { FIGURES = 210, LABELS = 244, FIGURE_PITCH = 236, LINE = 280, HONORS = 320, ACROSS = 6, PITCH = ( MIDDLE_END - MIDDLE ) / ACROSS, HONOR = 104, ROW_PITCH = 150,
		KEY_WIDE = 260, KEY_TALL = 40 };
	static const Color NOT_HELD = GameMakeColor( 80, 80, 80, 255 );
	static const Color HELD = GameMakeColor( 255, 255, 255, 255 );
	drawMiddleCard( board, "GUI:LobbyRecord" );
	const struct { const char *label; Int value; } figures[] = { { "GUI:RoomWins", s_record.wins }, { "GUI:RoomLosses", s_record.losses }, { "GUI:RoomStreak", s_record.streak },
		{ "GUI:RoomBestStreak", s_record.bestStreak } };
	for (size_t i = 0; i < ARRAY_SIZE( figures ); ++i)
	{
		const Real left = MIDDLE + PAD + (Real)i * FIGURE_PITCH;
		board.words( left, FIGURES, OnlineWords::number( figures[ i ].value ), UIStyle::MENU_TEXT_TITLE, UIStyle::INK, TRUE );
		board.capitals( left, LABELS, TheGameText->fetch( figures[ i ].label ), UIStyle::MUTED, HOME_LEFT, FIGURE_PITCH - PAD );
	}
	board.across( MIDDLE + PAD, LINE, MIDDLE_END - PAD );
	for (size_t i = 0; i < s_record.honors.size(); ++i)
	{
		const SkirmishHonor &honor = s_record.honors[ i ];
		const Real left = MIDDLE + ( i % ACROSS + 0.5f ) * PITCH - HONOR / 2.0f, top = HONORS + (Real)( i / ACROSS ) * ROW_PITCH;
		const IRegion2D box = board.at( left, top, left + HONOR, top + HONOR );
		if (honor.image)
			TheDisplay->drawImage( honor.image, box.lo.x, box.lo.y, box.hi.x, box.hi.y, honor.isHeld ? HELD : NOT_HELD );
		if (homeHovered( board.pane, box ))
			BattleHonorShowTooltip( honor.isHeld ? honor.honor : honor.honor | BATTLE_HONOR_NOT_GAINED, honor.extra );
	}
	homeRedKey( board.pane, board.at( MIDDLE + PAD, FOOT - PAD - KEY_TALL, MIDDLE + PAD + KEY_WIDE, FOOT - PAD ), TheGameText->fetch( "GUI:ResetHonors" ),
		UnicodeString::TheEmptyString, FALSE, pressReset );
}

static void drawRoomPage( GameWindow *pane )
{
	OnlineBoard board;
	board.pane = pane;
	board.zero = board.sight = homeRect( 0, 0, MIDDLE_END, FOOT );
	drawModes( board );
	switch (s_middle)
	{
		case MIDDLE_PRESETS:
			drawPresets( board );
			break;
		case MIDDLE_RECORD:
			drawRecord( board );
			break;
		default:
			if (makesMap())
				drawMode( board );
			else
				drawMapAndRules( board );
	}
}

static void drawGround( GameWindow *pane, WinInstanceData * )
{
	homePaneBegin( pane );
	homeStandOn( TRUE );
	homeHead( FALSE );
	homeStandOn( FALSE );
}

//-------------------------------------------------------------------------------------------------
// The layout.
//-------------------------------------------------------------------------------------------------

static RoomPanelActions panelActions( void )
{
	RoomPanelActions actions = {};		// he hosts it, and nobody else sits in it: no wishes, no kicks and no accounts
	actions.changed = changed;
	actions.go = pressStart;
	actions.leave = pressPresets;
	actions.page = drawRoomPage;
	return actions;
}

void SoloSkirmishInit( WindowLayout *layout, void * )
{
	static const RoomPanelActions ACTIONS = panelActions();
	SkirmishRoomOpen();
	s_middle = MIDDLE_ROOM;
	s_medals.map.clear();

	SoloPage page = {};
	page.master = "SkirmishGameOptionsMenu.wnd";
	page.parent = "SkirmishGameOptionsMenuParent";
	page.tab = UIStyle::SOLO_TAB_SKIRMISH;
	page.draw = drawGround;
	page.escape = escapePage;
	soloOpen( layout, page );
	roomPanelOpen( soloParent(), &ACTIONS );
}

void SoloSkirmishUpdate( WindowLayout *layout, void * )
{
	if (TheGameLogic->isInShellGame() && TheGameLogic->getFrame() == 1)
		SignalUIInteraction( SHELL_SCRIPT_HOOK_SKIRMISH_ENTERED_FROM_GAME );
	if (!soloTick( layout ) || TheSkirmishGameInfo == NULL || TheSkirmishGameInfo->isGameInProgress())
		return;
	// a ninth player on a map with too few start spots takes the room to a generated one, which then follows the seats
	if (!GenerateMapForCrowdedRoom( TheSkirmishGameInfo ))
		RoomFitMode( TheSkirmishGameInfo );
	readMedals();
	roomPanelTick( readFacts() );
}

void SoloSkirmishShutdown( WindowLayout *layout, void * )
{
	SignalUIInteraction( SHELL_SCRIPT_HOOK_SKIRMISH_CLOSED );
	roomPanelClose();
	if (TheSkirmishGameInfo && !TheSkirmishGameInfo->isGameInProgress())		// one that began goes on without its page
	{
		SkirmishRoomKeep();
		SkirmishRoomLeave();
	}
	soloClose( layout );
}

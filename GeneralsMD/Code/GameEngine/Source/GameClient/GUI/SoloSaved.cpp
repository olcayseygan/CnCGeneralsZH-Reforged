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

// FILE: SoloSaved.cpp ////////////////////////////////////////////////////////////////////////////
//
// The offline game's Saved page (SoloShell.h): the saved games and the replays on two shelves, the picked one's facts
// beside them, and what can be done with it.  What the files say and what is done with them is PopupSaveLoad.cpp's and
// ReplayMenu.cpp's, which the match's own boxes share.  The online game's Replays tab is this page with the replays' shelf
// alone and its watch key in PLAY's place; the player stays signed in while one plays, and it ends back on the tab.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include <algorithm>
#include <vector>

#include "Common/GameState.h"
#include "Common/PlayerTemplate.h"
#include "GameClient/CampaignManager.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/MessageBox.h"
#include "GameClient/MissionsPage.h"
#include "GameClient/Mouse.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/OnlinePlay.h"
#include "GameClient/OnlineProfilePage.h"
#include "GameClient/Shell.h"
#include "GameClient/SinglePlayerParts.h"
#include "GameClient/SoloShell.h"
#include "GameClient/WindowLayout.h"
#include "GameNetwork/GUIUtil.h"

enum { LEFT = 60, LEFT_END = 420, MIDDLE = 440, MIDDLE_END = 1410, TOP = 130, FOOT = 1028, COUNT_AFTER = 14 };
enum { LIST_TOP = 176, ROW_PITCH = 78, ROW_TALL = 72, ROWS_SHOWN = 11, ROWS_OVER_CHAT = 10, LIST_END = MIDDLE_END - 14, TRACK = MIDDLE_END - 4 };
enum { KEYS_FOOT = 932, KEYS_TALL = 36 };

enum Shelf { SHELF_SAVES, SHELF_REPLAYS, SHELVES };
enum { FILTER_ALL, FILTER_ALONE, FILTER_OTHER, FILTERS };		///< a save's are its missions and its skirmishes, a replay's single and multiplayer

struct SavedRow
{
	AsciiString file;
	UnicodeString title, line, length;
	Int age;					///< in seconds
	Int filter;				///< the one but FILTER_ALL it answers
	Bool isOlder;			///< another build wrote it
	Bool needsMods;		///< it was made under mods this game does not run

	Bool isShut( void ) const { return isOlder || needsMods; }
};

static std::vector<AvailableGameInfo> s_saves;
static std::vector<ReplayRowInfo> s_replays;
static std::vector<SavedRow> s_rows[ SHELVES ];		///< a line each of those two
static Shelf s_shelf = SHELF_SAVES;								///< these last as long as the game, so a replay ends where it was picked
static Int s_filter = FILTER_ALL;
static AsciiString s_picked[ SHELVES ];						///< by its file
static std::vector<Int> s_shown;									///< the open shelf's rows the filter and the search leave
static Int s_firstRow = 0, s_firstSeat = 0;
static GameWindow *s_search = NULL;
static Bool s_isOnline = FALSE;										///< the page is the online game's Replays tab
static Bool s_isWatchingOnline = FALSE;						///< a replay started there plays, and the page opens as that tab again after it

//-------------------------------------------------------------------------------------------------
// The files.
//-------------------------------------------------------------------------------------------------

static UnicodeString lengthOf( const AvailableGameInfo &save )
{
	SaveGameExtras extras;
	if (!GameState_saveExtras( save.filename, extras ) || extras.frames == 0)
		return UnicodeString::TheEmptyString;
	const Int perSecond = save.saveGameInfo.framesPerSecond > 0 ? save.saveGameInfo.framesPerSecond : LOGICFRAMES_PER_SECOND;
	return SinglePlayerParts::lengthText( (Int)( extras.frames / perSecond ) );
}

static UnicodeString kindOf( const SaveGameInfo &save )
{
	return TheGameText->fetch( save.saveFileType == SAVE_FILE_TYPE_MISSION ? "GUI:SPKindMissionStart" : "GUI:SPKindSaved" );
}

/// its mission's title, empty for a skirmish
static UnicodeString missionTitleOf( const SaveGameInfo &save )
{
	Campaign *campaign = FindSaveCampaign( save );
	UnicodeString title;
	const Image *art;
	if (campaign)
		missionFace( campaign, save.missionNumber, title, art );
	return title;
}

static SavedRow rowOf( const AvailableGameInfo &save )
{
	const SaveGameInfo &info = save.saveGameInfo;
	const UnicodeString mission = missionTitleOf( info );
	SavedRow row;
	row.file = save.filename;
	row.title = SaveGameName( info );
	row.line = homeJoined( soloSaveLine( info ), kindOf( info ) );
	if (!mission.isEmpty() && mission.compare( row.title ) != 0)
		row.line = homeJoined( mission, row.line );
	row.length = lengthOf( save );
	row.age = SaveGameAge( info );
	row.filter = info.campaignSide.isEmpty() ? FILTER_OTHER : FILTER_ALONE;
	row.needsMods = SaveGameNeedsMods( info );
	row.isOlder = !row.needsMods && !info.isLoadable();
	return row;
}

static UnicodeString teamsOf( const ReplayRowInfo &replay )
{
	std::vector<Int> teams;
	for (size_t i = 0; i < replay.seats.size(); ++i)
		teams.push_back( replay.seats[ i ].team );
	return soloTeams( teams );
}

static SavedRow rowOf( const ReplayRowInfo &replay )
{
	const UnicodeString map = homeMapName( replay.mapName );		// without the seats its own name counts
	SavedRow row;
	row.file = replay.file;
	row.title = replay.title.compare( replay.map ) == 0 ? map : replay.title;
	row.line = homeJoined( teamsOf( replay ), TheGameText->fetch( replay.multiplayer ? "GUI:SPMultiplayer" : "GUI:SPSinglePlayer" ) );
	if (row.title.compare( map ) != 0)
		row.line = homeJoined( map, row.line );
	row.length = SinglePlayerParts::lengthText( replay.seconds );
	row.age = replay.age;
	row.filter = replay.multiplayer ? FILTER_OTHER : FILTER_ALONE;
	row.isOlder = replay.older;
	row.needsMods = FALSE;
	return row;
}

static bool byTeam( const ReplaySeatInfo &first, const ReplaySeatInfo &second )
{
	return first.team < second.team;
}

/// after the filter, the search or the files changed
static void gatherShown( void )
{
	const UnicodeString typed = GadgetTextEntryGetText( s_search );
	const std::vector<SavedRow> &rows = s_rows[ s_shelf ];
	s_shown.clear();
	for (Int i = 0; i < (Int)rows.size(); ++i)
	{
		const Bool isFiltered = s_filter != FILTER_ALL && rows[ i ].filter != s_filter;
		if (!isFiltered && ( homeSearchFinds( rows[ i ].title, typed ) || homeSearchFinds( rows[ i ].line, typed ) ))
			s_shown.push_back( i );
	}
	s_firstRow = 0;
}

static void readFiles( void )
{
	s_saves = TheGameState->listSaveGames();
	s_replays = ReadReplays();
	for (Int shelf = 0; shelf < SHELVES; ++shelf)
		s_rows[ shelf ].clear();
	for (size_t i = 0; i < s_saves.size(); ++i)
		s_rows[ SHELF_SAVES ].push_back( rowOf( s_saves[ i ] ) );
	for (size_t i = 0; i < s_replays.size(); ++i)
	{
		std::stable_sort( s_replays[ i ].seats.begin(), s_replays[ i ].seats.end(), byTeam );
		s_rows[ SHELF_REPLAYS ].push_back( rowOf( s_replays[ i ] ) );
	}
	gatherShown();
}

/// where the picked one stands among the shown, the first when it is not there, -1 for an empty list
static Int pickedPlace( void )
{
	for (Int place = 0; place < (Int)s_shown.size(); ++place)
		if (s_rows[ s_shelf ][ s_shown[ place ] ].file == s_picked[ s_shelf ])
			return place;
	return s_shown.empty() ? -1 : 0;
}

/// into both files' lists
static Int pickedIndex( void )
{
	const Int place = pickedPlace();
	return place < 0 ? -1 : s_shown[ place ];
}

//-------------------------------------------------------------------------------------------------
// The presses.
//-------------------------------------------------------------------------------------------------

void soloShowReplays( void )
{
	s_shelf = SHELF_REPLAYS;
	s_filter = FILTER_ALL;
}

static void pressFilter( Int index )
{
	s_shelf = (Shelf)( index / FILTERS );
	s_filter = index % FILTERS;
	s_firstSeat = 0;
	gatherShown();
}

/// the chat room is left as for a match (onlinePlayDetach), and the connection stays
static void leaveForReplay( void )
{
	s_isWatchingOnline = TRUE;
	onlinePlayLaunching( TRUE );
	TheShell->hideShell();
}

static void watchOnline( Int index )
{
	PlayReplay( s_replays[ index ].file, leaveForReplay );
}

static void pressGo( Int )
{
	const Int index = pickedIndex();
	if (s_isOnline)
	{
		// a match found while a replay plays would start without him
		if (!onlinePlayBusy() && onlinePlaySearch().isEmpty())
			onlinePlayStart( watchOnline, index );
		return;
	}
	if (s_shelf == SHELF_REPLAYS)
	{
		PlayReplay( s_replays[ index ].file, []( void ) { TheShell->hideShell(); } );
		return;
	}
	const AvailableGameInfo save = s_saves[ index ];		// the page and its list go before the save is read
	LoadSaveFromShell( save );
}

/// a double click goes on with it
static void pressRow( Int index )
{
	s_picked[ s_shelf ] = s_rows[ s_shelf ][ index ].file;
	s_firstSeat = 0;
	if (homePressedTwice( index ))
		pressGo( 0 );
}

/// the next one takes its place in the list and in the bar
static void deletePicked( void )
{
	const Int place = pickedPlace(), first = s_firstRow;
	const AsciiString file = s_rows[ s_shelf ][ s_shown[ place ] ].file;
	if (s_shelf == SHELF_REPLAYS)
		DeleteReplay( file );
	else
		DeleteSaveGame( file );
	readFiles();
	s_firstRow = first;
	if (!s_shown.empty())
		s_picked[ s_shelf ] = s_rows[ s_shelf ][ s_shown[ min( place, (Int)s_shown.size() - 1 ) ] ].file;
}

/// No is lit, so Enter never deletes
static void pressDelete( Int )
{
	s_picked[ s_shelf ] = s_rows[ s_shelf ][ pickedIndex() ].file;
	if (s_shelf == SHELF_REPLAYS)
		MessageBoxYesNo( TheGameText->fetch( "GUI:DeleteFile" ), TheGameText->fetch( "GUI:AreYouSureDelete" ), deletePicked, NULL, MSG_BOX_NO );
	else
		MessageBoxYesNo( TheGameText->fetch( "GUI:DeleteGame" ), TheGameText->fetch( "GUI:ConfirmDelete" ), deletePicked, NULL, MSG_BOX_NO );
}

static void copyPicked( void )
{
	CopyReplayToDesktop( s_picked[ SHELF_REPLAYS ] );
}

static void pressCopy( Int )
{
	s_picked[ SHELF_REPLAYS ] = s_replays[ pickedIndex() ].file;
	MessageBoxYesNo( TheGameText->fetch( "GUI:CopyReplay" ), TheGameText->fetch( "GUI:AreYouSureCopy" ), copyPicked, NULL );
}

static Bool escapePage( void )
{
	if (GadgetTextEntryGetText( s_search ).isEmpty())
		return FALSE;
	GadgetTextEntrySetText( s_search, UnicodeString::TheEmptyString );
	gatherShown();
	return TRUE;
}

static WindowMsgHandledType pageSystem( GameWindow *, UnsignedInt msg, WindowMsgData, WindowMsgData )
{
	switch (msg)
	{
		case GEM_UPDATE_TEXT:
			gatherShown();
			return MSG_HANDLED;
		case GEM_EDIT_DONE:
		case GWM_INPUT_FOCUS:
			return MSG_HANDLED;		// the field alone takes the keyboard
		default:
			return MSG_IGNORED;
	}
}

//-------------------------------------------------------------------------------------------------
// The shelves and the list.
//-------------------------------------------------------------------------------------------------

static Int countOf( Int shelf, Int filter )
{
	const std::vector<SavedRow> &rows = s_rows[ shelf ];
	return filter == FILTER_ALL ? (Int)rows.size()
		: (Int)std::count_if( rows.begin(), rows.end(), [ filter ]( const SavedRow &row ) { return row.filter == filter; } );
}

static const char *const SHELF_NAMES[ SHELVES ] = { "GUI:SoloSavedGames", "GUI:SPReplays" };

static void drawShelf( const OnlineBoard &board, Int shelf, Real top )
{
	enum { PICTURE = 118, SHADE = 30, SHADE_DARK = 230, UNLIT = 115, NAME = 92, INSET = 18, NAME_ROOM = 250, FILTERS_AT = 126, PITCH = 52, TALL = 46, WORDS_ROOM = 260,
		PICKED = 90, GROUND = 130 };
	static const char *const FILTER_NAMES[ SHELVES ][ FILTERS ] = { { "GUI:LobbyFilterAll", "GUI:OnlineHubMissions", "GUI:SPSkirmish" },
		{ "GUI:LobbyFilterAll", "GUI:SPSinglePlayer", "GUI:SPMultiplayer" } };
	const Bool isOpen = shelf == s_shelf;
	const IRegion2D picture = board.at( LEFT, top, LEFT_END, top + PICTURE );
	if (shelf == SHELF_SAVES)
		homePortrait( TheMappedImageCollection->findImageByName( "MissionLoad_China" ), picture );
	else
		DrawGameModePicture( HOST_MODE_CLASSIC, picture );
	if (!isOpen)
		homeFill( picture, GameMakeColor( 0, 0, 0, UNLIT ) );
	homeFade( board.at( LEFT, top + SHADE, LEFT_END, top + PICTURE ), 0, SHADE_DARK, FALSE );
	homeEdge( picture, isOpen ? UIStyle::ACTIVE : homeHovered( board.pane, picture ) ? UIStyle::EDGE_LIT : UIStyle::FRAME );
	board.words( LEFT + INSET, top + NAME, TheGameText->fetch( SHELF_NAMES[ shelf ] ), UIStyle::MENU_TEXT_ROW_FIGURE, UIStyle::INK, TRUE, HOME_LEFT, NAME_ROOM );
	board.words( LEFT_END - INSET, top + NAME, OnlineWords::number( countOf( shelf, FILTER_ALL ) ), UIStyle::MENU_TEXT_ROW_FIGURE, UIStyle::INK, TRUE, HOME_RIGHT );
	homeCell( board.pane, picture, pressFilter, shelf * FILTERS );

	for (Int filter = 0; filter < FILTERS; ++filter)
	{
		const Real rowTop = top + FILTERS_AT + filter * PITCH;
		const IRegion2D row = board.at( LEFT, rowTop, LEFT_END, rowTop + TALL );
		const Bool isPicked = isOpen && filter == s_filter;
		homeFill( row, isPicked ? UIStyle::withAlpha( UIStyle::EDGE, PICKED ) : GameMakeColor( 0, 0, 0, GROUND ) );
		homeEdge( row, isPicked ? UIStyle::ACTIVE : homeHovered( board.pane, row ) ? UIStyle::EDGE_LIT : UIStyle::FRAME );
		board.words( LEFT + INSET, rowTop + TALL / 2, TheGameText->fetch( FILTER_NAMES[ shelf ][ filter ] ), UIStyle::MENU_TEXT_BODY, isPicked ? UIStyle::ACTIVE : UIStyle::INK, FALSE,
			HOME_LEFT, WORDS_ROOM );
		board.words( LEFT_END - INSET, rowTop + TALL / 2, OnlineWords::number( countOf( shelf, filter ) ), UIStyle::MENU_TEXT_BODY, UIStyle::INK, TRUE, HOME_RIGHT );
		homeCell( board.pane, row, pressFilter, shelf * FILTERS + filter );
	}
}

/// NULL for a map without a preview
static const Image *pictureOf( Int index )
{
	return s_shelf == SHELF_SAVES ? soloSavePicture( s_saves[ index ] ) : homeMapPicture( s_replays[ index ].mapName );
}

static void drawRow( const OnlineBoard &board, Int index, Real top, Bool isPicked )
{
	enum { ART_LEFT = MIDDLE + 8, ART_IN = 4, ART = 64, WORDS = MIDDLE + 92, WORDS_ROOM = 480, TITLE_UP = 13, LINE_DOWN = 14, TAG = 1060, TAG_IN = 6, TAG_UP = 10, LENGTH = 1236,
		AGE = LIST_END - 14, AGE_ROOM = 140, STRIPE = 4, PICKED = 70, GROUND = 120 };
	const SavedRow &line = s_rows[ s_shelf ][ index ];
	const IRegion2D row = board.at( MIDDLE, top, LIST_END, top + ROW_TALL );
	const Real middle = top + ROW_TALL / 2;
	const Color ink = line.isShut() ? UIStyle::MUTED : UIStyle::INK;
	homeFill( row, GameMakeColor( 0, 0, 0, GROUND ) );
	if (isPicked)
	{
		homeFill( row, UIStyle::withAlpha( UIStyle::EDGE, PICKED ) );
		homeEdge( row, UIStyle::ACTIVE );
		UIStyle::litLine( row.lo.x, row.lo.y, homePx( (Real)STRIPE ), row.hi.y - row.lo.y, UIStyle::ACTIVE );
	}
	else if (homeHovered( board.pane, row ))
		UIStyle::menuRow( row, UIStyle::ROW_HOVER );
	homeCell( board.pane, row, pressRow, index );

	board.picture( pictureOf( index ), ART_LEFT, top + ART_IN, ART_LEFT + ART, top + ART_IN + ART, line.isShut() ? 0.55f : 1.0f );
	board.words( WORDS, middle - TITLE_UP, line.title, UIStyle::MENU_TEXT_BODY, ink, TRUE, HOME_LEFT, WORDS_ROOM );
	board.words( WORDS, middle + LINE_DOWN, line.line, UIStyle::MENU_TEXT_HINT, UIStyle::MUTED, FALSE, HOME_LEFT, WORDS_ROOM );
	if (line.isShut())
	{
		const Real wide = board.capitals( TAG + TAG_IN, middle, TheGameText->fetch( line.needsMods ? "GUI:SPNeedsMods" : "GUI:SPOlder" ) );
		homeEdge( board.at( TAG, middle - TAG_UP, TAG + wide + 2 * TAG_IN, middle + TAG_UP ), UIStyle::FRAME );
	}
	board.words( LENGTH, middle, line.length, UIStyle::MENU_TEXT_BODY, ink, TRUE, HOME_RIGHT );
	board.words( AGE, middle, homeAge( line.age ), UIStyle::MENU_TEXT_HINT, UIStyle::MUTED, FALSE, HOME_RIGHT, AGE_ROOM );
	const IRegion2D age = board.at( AGE - AGE_ROOM, top, LIST_END, top + ROW_TALL );
	if (homeHovered( board.pane, age ))
		TheMouse->setCursorTooltip( s_shelf == SHELF_SAVES ? SaveGameWhen( s_saves[ index ].saveGameInfo ) : s_replays[ index ].recorded );
}

static void turnRowsTo( Int first )
{
	s_firstRow = first;
}

static IRegion2D searchField( const OnlineBoard &board )
{
	enum { FIELD_LEFT = 1130, FIELD_FOOT = 166 };
	return board.at( FIELD_LEFT, TOP, MIDDLE_END, FIELD_FOOT );
}

static void drawList( const OnlineBoard &board )
{
	enum { HEAD = 148 };
	const Real head = board.head( MIDDLE, HEAD, SHELF_NAMES[ s_shelf ] );
	const Int all = (Int)s_shown.size(), picked = pickedPlace();
	board.words( MIDDLE + head + COUNT_AFTER, HEAD, OnlineWords::number( all ), UIStyle::MENU_TEXT_HINT, UIStyle::INK, TRUE );
	homeSearchField( searchField( board ), s_search );
	if (all == 0)
		board.words( MIDDLE, LIST_TOP + ROW_TALL / 2, TheGameText->fetch( s_shelf == SHELF_SAVES ? "GUI:SPNoSaves" : "GUI:OnlineProfileNoGames" ), UIStyle::MENU_TEXT_BODY,
			UIStyle::MUTED );
	const Int shown = s_isOnline ? ROWS_OVER_CHAT : ROWS_SHOWN;
	s_firstRow = max( 0, min( s_firstRow, all - shown ) );
	const Int end = min( all, s_firstRow + shown );
	for (Int place = s_firstRow; place < end; ++place)
		drawRow( board, s_shown[ place ], (Real)( LIST_TOP + ( place - s_firstRow ) * ROW_PITCH ), place == picked );
	if (all > shown)
		homeScrollBar( board.at( TRACK, LIST_TOP, MIDDLE_END, (Real)( LIST_TOP + shown * ROW_PITCH - ( ROW_PITCH - ROW_TALL ) ) ), s_firstRow, end, all, board.pane, turnRowsTo );
}

//-------------------------------------------------------------------------------------------------
// The picked one's bar.
//-------------------------------------------------------------------------------------------------

struct Fact
{
	const char *label;
	UnicodeString value;
};

static void drawFacts( const OnlineBoard &board, const Fact *facts, Int count )
{
	enum { FACTS = 336, ACROSS = 204, DOWN = 54, VALUE = 24, ROOM = 196 };
	for (Int i = 0; i < count; ++i)
	{
		const Real x = PLAY_LEFT + i % 2 * ACROSS, y = FACTS + i / 2 * DOWN;
		board.capitals( x, y, TheGameText->fetch( facts[ i ].label ), UIStyle::MUTED, HOME_LEFT, ROOM );
		board.words( x, y + VALUE, facts[ i ].value, UIStyle::MENU_TEXT_BODY, UIStyle::INK, FALSE, HOME_LEFT, ROOM );
	}
}

static void drawSaveFacts( const OnlineBoard &board, const AvailableGameInfo &save, const SavedRow &row )
{
	const SaveGameInfo &info = save.saveGameInfo;
	Campaign *campaign = FindSaveCampaign( info );
	std::vector<Fact> facts;
	facts.push_back( { "GUI:SPSaved", homeAge( row.age ) } );
	facts.push_back( { "GUI:SPPlayedFor", row.length } );
	SaveGameExtras extras;
	if (campaign && GameState_saveExtras( save.filename, extras ))
	{
		UnicodeString mission;
		mission.format( u"%d / %d", info.missionNumber + 1, missionCount( campaign ) );
		facts.push_back( { "GUI:SPMission", mission } );
		facts.push_back( { "GUI:SPDifficulty", TheGameText->fetch( extras.difficulty == DIFFICULTY_EASY ? "GUI:Easy" : extras.difficulty == DIFFICULTY_HARD ? "GUI:Hard" : "GUI:Medium" ) } );
	}
	facts.push_back( { "GUI:SPKind", kindOf( info ) } );
	facts.push_back( { "GUI:SPLoads", SaveGameLoads( info ) } );
	if (info.gameSpeedPercent() > 0)
		facts.push_back( { "GUI:SPSpeed", SinglePlayerParts::speedText( info.gameSpeedPercent() ) } );
	drawFacts( board, &facts[ 0 ], (Int)facts.size() );
}

static void drawReplayFacts( const OnlineBoard &board, const ReplayRowInfo &replay, const SavedRow &row )
{
	const Fact facts[] = { { "GUI:SPLength", row.length }, { "GUI:SPSpeed", SinglePlayerParts::speedText( replay.speedPercent ) },
		{ "GUI:SPEnded", TheGameText->fetch( replay.desync ? "GUI:SPOutOfSync" : replay.quitEarly ? "GUI:SPQuitEarly" : "GUI:SPPlayedOut" ) }, { "GUI:SPVersion", replay.version } };
	drawFacts( board, facts, ARRAY_SIZE( facts ) );
}

static void drawSeat( const OnlineBoard &board, const ReplaySeatInfo &seat, Real top )
{
	enum { TALL = 38, STRIPE = 5, FACE = 8, FACE_END = 48, NAME = 58, NAME_ROOM = 108, ARMY = 172, ARMY_ROOM = 150, TEAM_IN = 10, TEAM_ROOM = 62, LEFT_ROOM = 120, GROUND = 150 };
	const Real middle = top + TALL / 2;
	homeFill( board.at( PLAY_LEFT, top, PLAY_RIGHT, top + TALL ), GameMakeColor( 0, 0, 0, GROUND ) );
	homeFill( board.at( PLAY_LEFT, top, PLAY_LEFT + STRIPE, top + TALL ), seat.colour );
	const AsciiString army = seat.army ? seat.army->getName() : AsciiString::TheEmptyString;
	homePortrait( seat.army ? homeArmyPicture( army ) : NULL, board.at( PLAY_LEFT + FACE, top + 1, PLAY_LEFT + FACE_END, top + TALL - 1 ) );
	board.words( PLAY_LEFT + NAME, middle, seat.shown, HOME_TAB_TEXT, seat.recorder ? UIStyle::GOLD : UIStyle::INK, TRUE, HOME_LEFT, NAME_ROOM );
	UnicodeString team;
	if (seat.team >= 0)
		team.format( TheGameText->fetch( "GUI:SPTeam" ), seat.team + 1 );
	if (seat.left)
		team = team.isEmpty() ? TheGameText->fetch( "GUI:SPLeft" ) : homeJoined( TheGameText->fetch( "GUI:SPLeft" ), team );
	const Real wide = board.words( PLAY_RIGHT - TEAM_IN, middle, team, UIStyle::MENU_TEXT_LABEL, UIStyle::MUTED, FALSE, HOME_RIGHT, seat.left ? LEFT_ROOM : TEAM_ROOM );
	board.words( PLAY_LEFT + ARMY, middle, homeArmyName( army ), UIStyle::MENU_TEXT_LABEL, UIStyle::INK, FALSE, HOME_LEFT,
		min( (Real)ARMY_ROOM, PLAY_RIGHT - PLAY_LEFT - ARMY - 2 * TEAM_IN - wide ) );
}

static void turnSeatsTo( Int first )
{
	s_firstSeat = first;
}

/// where Delete and Copy end: online the search line or LEAVE MATCH may stand between them and PLAY
static Int keysFoot( void )
{
	return s_isOnline ? min( (Int)KEYS_FOOT, onlinePlayColumnFoot() ) : (Int)KEYS_FOOT;
}

static void drawSeats( const OnlineBoard &board, const std::vector<ReplaySeatInfo> &seats )
{
	enum { HEAD = 462, ROWS = 480, PITCH = 42, TRACK_AFTER = 5, TRACK_WIDE = 4, AFTER = 10 };
	const Int shown = ( keysFoot() - KEYS_TALL - ROWS ) / PITCH;
	const Real head = board.head( PLAY_LEFT, HEAD, "GUI:SPPlayers" );
	const Int all = (Int)seats.size();
	board.words( PLAY_LEFT + head + AFTER, HEAD, OnlineWords::number( all ), UIStyle::MENU_TEXT_HINT, UIStyle::INK, TRUE );
	s_firstSeat = max( 0, min( s_firstSeat, all - shown ) );
	const Int end = min( all, s_firstSeat + shown );
	for (Int i = s_firstSeat; i < end; ++i)
		drawSeat( board, seats[ i ], (Real)( ROWS + ( i - s_firstSeat ) * PITCH ) );
	if (all > shown)
		homeScrollBar( board.at( PLAY_RIGHT + TRACK_AFTER, ROWS, PLAY_RIGHT + TRACK_AFTER + TRACK_WIDE, (Real)( ROWS + shown * PITCH ) ), s_firstSeat, end, all, board.pane, turnSeatsTo );
}

static void drawKeys( const OnlineBoard &board, const SavedRow &row )
{
	enum { GAP = 8, HALF = ( PLAY_RIGHT - PLAY_LEFT - GAP ) / 2 };
	const Real foot = (Real)keysFoot(), top = foot - KEYS_TALL;
	const UnicodeString remove = UIStyle::capitals( TheGameText->fetch( "GUI:SPDelete" ) );
	if (s_shelf == SHELF_SAVES)
	{
		homeKey( board.pane, board.at( PLAY_LEFT, top, PLAY_RIGHT, foot ), remove, pressDelete, 0, TRUE, UIStyle::MENU_TEXT_HINT );
		homeMainKey( board.pane, homePlayBox(), UIStyle::capitals( TheGameText->fetch( "GUI:LoadGame" ) ), row.title, pressGo, !row.isShut(), !row.isShut(),
			UIStyle::MENU_TEXT_BOX_TITLE );
		return;
	}
	homeKey( board.pane, board.at( PLAY_LEFT, top, PLAY_LEFT + HALF, foot ), remove, pressDelete, 0, TRUE, UIStyle::MENU_TEXT_HINT );
	homeKey( board.pane, board.at( PLAY_RIGHT - HALF, top, PLAY_RIGHT, foot ), UIStyle::capitals( TheGameText->fetch( "GUI:SPCopyToDesktop" ) ), pressCopy, 0, TRUE,
		UIStyle::MENU_TEXT_HINT );
	if (s_isOnline)
		return;		// PLAY's place is OnlinePlay.cpp's (setOnlineKey)
	homeMainKey( board.pane, homePlayBox(), UIStyle::capitals( TheGameText->fetch( "GUI:SPWatchReplay" ) ), homeJoined( row.title, row.length ), pressGo, TRUE, TRUE,
		UIStyle::MENU_TEXT_BOX_TITLE );
}

static void drawBar( const OnlineBoard &board )
{
	enum { CAPTION = 132, TITLE = 262, LINE = 292, ROOM = PLAY_RIGHT - PLAY_LEFT };
	const Int index = pickedIndex();
	homeStandingBar( board.pane, index < 0 ? NULL : pictureOf( index ), HOST_MODE_CLASSIC );
	board.capitals( PLAY_LEFT, CAPTION, TheGameText->fetch( s_shelf == SHELF_SAVES ? "GUI:LoadSavedGame" : "GUI:LoadModeReplay" ), UIStyle::INK, HOME_LEFT, ROOM );
	if (index < 0)
		return;
	const SavedRow &row = s_rows[ s_shelf ][ index ];
	board.title( PLAY_LEFT, TITLE, row.title, ROOM, s_shelf == SHELF_SAVES ? UIStyle::MENU_TEXT_KEY : UIStyle::MENU_TEXT_BOX_TITLE );
	if (s_shelf == SHELF_SAVES)
	{
		const SaveGameInfo &save = s_saves[ index ].saveGameInfo;
		const UnicodeString mission = missionTitleOf( save );
		board.words( PLAY_LEFT, LINE, mission.isEmpty() || mission.compare( row.title ) == 0 ? SaveGameCampaign( save ) : mission, HOME_TAB_TEXT, UIStyle::INK, FALSE, HOME_LEFT, ROOM );
		drawSaveFacts( board, s_saves[ index ], row );
	}
	else
	{
		const ReplayRowInfo &replay = s_replays[ index ];
		board.words( PLAY_LEFT, LINE, homeJoined( teamsOf( replay ), homeAge( row.age ) ), HOME_TAB_TEXT, UIStyle::INK, FALSE, HOME_LEFT, ROOM );
		drawReplayFacts( board, replay, row );
		drawSeats( board, replay.seats );
	}
	drawKeys( board, row );
}

//-------------------------------------------------------------------------------------------------
// The page.
//-------------------------------------------------------------------------------------------------

static OnlineBoard boardOf( GameWindow *pane )
{
	OnlineBoard board;
	board.pane = pane;
	board.zero = board.sight = homeRect( 0, 0, MIDDLE_END, FOOT );
	return board;
}

static void drawPage( GameWindow *pane, WinInstanceData * )
{
	enum { SECOND_SHELF = 432 };
	homePaneBegin( pane );
	homeStandOn( TRUE );
	homeHead( FALSE );
	const OnlineBoard board = boardOf( pane );
	if (!s_isOnline)
		drawShelf( board, SHELF_SAVES, TOP );
	drawShelf( board, SHELF_REPLAYS, s_isOnline ? TOP : SECOND_SHELF );
	drawList( board );
	drawBar( board );
	homeStandOn( FALSE );
}

/// the players over the bar, the list anywhere else
static void turn( Int lines )
{
	homeStandOn( TRUE );
	const Int bar = homeRect( HOME_BAR_LEFT, 0, HOME_BAR_LEFT, 0 ).lo.x;
	homeStandOn( FALSE );
	Int &first = TheMouse->getMouseStatus()->pos.x >= bar ? s_firstSeat : s_firstRow;
	first += lines;
}

/// the watch key in PLAY's place, which RECONNECT, a room or a running search take before it
static void setOnlineKey( void )
{
	const Int index = pickedIndex();
	OnlinePlayKey key;
	key.words = UIStyle::capitals( TheGameText->fetch( "GUI:SPWatchReplay" ) );
	key.live = index >= 0;
	key.press = pressGo;
	if (key.live)
	{
		const SavedRow &row = s_rows[ SHELF_REPLAYS ][ index ];
		key.line = homeJoined( row.title, row.length );
	}
	onlinePlaySetKey( &key );
}

void SoloSavedInit( WindowLayout *layout, void * )
{
	// after a replay nobody asked for a tab: the shell opens its top page again
	const UIStyle::OnlineTab asked = UIStyle::onlineTabAsked();
	s_isOnline = asked == UIStyle::ONLINE_TAB_REPLAYS || ( s_isWatchingOnline && asked == UIStyle::ONLINE_TAB_NONE );
	s_isWatchingOnline = FALSE;
	if (s_isOnline && s_shelf != SHELF_REPLAYS)
		soloShowReplays();

	SoloPage page = {};
	page.master = "SaveLoad.wnd";
	page.parent = "SaveLoadParent";
	page.tab = s_isOnline ? UIStyle::ONLINE_TAB_REPLAYS : UIStyle::SOLO_TAB_SAVED;
	page.draw = drawPage;
	page.wheel = turn;
	page.system = pageSystem;
	page.escape = escapePage;
	GameWindow *pane = soloOpen( layout, page );

	enum { MOST_TYPED = 40 };
	s_search = homeMakeEntry( pane, "SaveLoad.wnd:Search", pane );
	homeStandOn( TRUE );
	homeSearchEntry( s_search, searchField( boardOf( pane ) ), TheGameText->fetch( "GUI:SoloSearch" ), MOST_TYPED );
	homeStandOn( FALSE );
	s_firstSeat = 0;
	readFiles();
	if (s_isOnline)
		setOnlineKey();
}

void SoloSavedUpdate( WindowLayout *layout, void * )
{
	if (soloTick( layout ) && s_isOnline)
		setOnlineKey();
}

void SoloSavedShutdown( WindowLayout *layout, void * )
{
	soloClose( layout );
	s_search = NULL;
}

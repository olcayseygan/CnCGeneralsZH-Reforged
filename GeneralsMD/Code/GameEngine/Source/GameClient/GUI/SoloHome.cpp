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

// FILE: SoloHome.cpp /////////////////////////////////////////////////////////////////////////////
//
// The offline game's home (SoloShell.h): what he has done to the computer and his last games at the left, and the three
// things he can go on with at the right, over the menu battle he picked.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include <algorithm>

#include "Common/GameState.h"
#include "Common/MissionRecord.h"
#include "Common/Recorder.h"
#include "Common/SkirmishBattleHonors.h"
#include "Common/SkirmishPreferences.h"
#include "GameClient/CampaignManager.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/GameText.h"
#include "GameClient/MissionsPage.h"
#include "GameClient/NameBox.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/OnlineProfilePage.h"
#include "GameClient/Shell.h"
#include "GameClient/SinglePlayerParts.h"
#include "GameClient/SoloShell.h"
#include "GameClient/WindowLayout.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/GUIUtil.h"
#include "GameNetwork/GameSpy/MainMenuUtils.h"
#include "GameNetwork/LANAPI.h"

enum { LEFT = 60, LEFT_END = 420, TOP = 130, FOOT = 1028, RIGHT = 1460, RIGHT_WIDE = 400, PAD = 16 };
enum { GAMES = 8 };

struct WayOn
{
	UnicodeString kind, title, line, key;
	Int age;											///< seconds since, -1 for never
	const Image *art;
	Int mode;											///< a HostGameMode's painting in place of art, -1 for none
	Bool isNewest;
	HomePress press;

	WayOn() : age( -1 ), art( NULL ), mode( -1 ), isNewest( FALSE ), press( NULL ) {}
};

static UnicodeString s_name;
/* Named on purpose, as SoloSkirmish.cpp's is: MSVC names an unnamed struct after its variable, so two
	 s_records shared one destructor and quitting ran a vector's over this army. */
static struct HomeRecord
{
	Int wins, losses, streak, bestStreak;
	AsciiString army;							///< his last, empty before the first match
} s_record;
static std::vector<ReplayRowInfo> s_games;
static std::vector<AvailableGameInfo> s_saves;
static WayOn s_skirmish, s_missions;

//-------------------------------------------------------------------------------------------------
// What a match is called.
//-------------------------------------------------------------------------------------------------

UnicodeString soloTeams( const std::vector<Int> &teamOfSeat )
{
	enum { A_DUEL = 2 };
	std::vector<Int> teams = teamOfSeat;
	teams.erase( std::remove( teams.begin(), teams.end(), -1 ), teams.end() );
	std::sort( teams.begin(), teams.end() );
	if (teamOfSeat.size() > A_DUEL && std::adjacent_find( teams.begin(), teams.end() ) == teams.end())		// no two share a team
		return TheGameText->fetch( "GUI:RoomAlone" );
	char text[ 64 ];
	SinglePlayerLayout::teamsText( teamOfSeat, text, sizeof( text ) );
	std::replace( text, text + strlen( text ), 'v', '-' );
	UnicodeString words;
	words.translate( AsciiString( text ) );
	return words;
}

UnicodeString soloTeamsOf( const GameInfo &game )
{
	std::vector<Int> teams;
	for (Int i = 0; i < MAX_SLOTS; ++i)
		if (game.getConstSlot( i )->isOccupied())
			teams.push_back( game.getConstSlot( i )->getTeamNumber() );
	return soloTeams( teams );
}

UnicodeString soloOpponents( const GameInfo &game )
{
	const Int mine = game.getConstSlot( 0 )->getTeamNumber();
	UnicodeString level;
	for (Int i = 1; i < MAX_SLOTS; ++i)
	{
		const GameSlot &seat = *game.getConstSlot( i );
		if (!seat.isAI() || ( mine >= 0 && seat.getTeamNumber() == mine ))
			continue;
		const UnicodeString name = SlotStateName( seat.getState(), seat.getAIRating() );
		if (!level.isEmpty() && level.compare( name ) != 0)
			return TheGameText->fetch( "GUI:SoloMixed" );
		level = name;
	}
	return level;
}

const Image *soloSavePicture( const AvailableGameInfo &save )
{
	Campaign *campaign = TheCampaignManager->findCampaign( save.saveGameInfo.campaignSide );
	UnicodeString title;
	const Image *art = NULL;
	if (campaign && missionFace( campaign, save.saveGameInfo.missionNumber, title, art ))
		return art;
	SaveGameExtras extras;
	return GameState_saveExtras( save.filename, extras ) ? homeMapPicture( extras.pristineMap ) : NULL;
}

static UnicodeString campaignLine( Campaign *campaign, Int mission )
{
	UnicodeString progress;
	progress.format( u"%d / %d", mission + 1, missionCount( campaign ) );
	return homeJoined( CampaignShownName( campaign ), progress );
}

UnicodeString soloSaveLine( const SaveGameInfo &save )
{
	Campaign *campaign = TheCampaignManager->findCampaign( save.campaignSide );
	return campaign ? campaignLine( campaign, save.missionNumber ) : CampaignShownName( NULL );
}

//-------------------------------------------------------------------------------------------------
// The presses.
//-------------------------------------------------------------------------------------------------

static void goSkirmish( Int )
{
	soloGo( UIStyle::SOLO_TAB_SKIRMISH );
}

static void goMissions( Int )
{
	soloGo( UIStyle::SOLO_TAB_MISSIONS );
}

static void goReplays( Int )
{
	soloShowReplays();
	soloGo( UIStyle::SOLO_TAB_SAVED );
}

static void loadNewest( Int )
{
	LoadSaveFromShell( s_saves.front() );
}

static void playGame( Int index )
{
	PlayReplay( s_games[ index ].file, []( void ) { TheShell->hideShell(); } );
}

static void saveName( const UnicodeString &name )
{
	SkirmishPreferences::noteUserName( name );
	s_name = name;
	nameBoxClose();
}

static void pressPencil( Int )
{
	NameBox box;
	box.page = soloParent();
	box.name = s_name;
	box.most = g_lanPlayerNameLength;
	box.save = saveName;
	nameBoxOpen( box );
}

//-------------------------------------------------------------------------------------------------
// What the files say, read as the page opens.
//-------------------------------------------------------------------------------------------------

AsciiString soloLastArmy( void )
{
	// the honors keep a side, the army's name without its "Faction"
	const AsciiString side = SkirmishBattleHonors().getLastGeneral();
	AsciiString army;
	if (!side.isEmpty())
		army.format( "Faction%s", side.str() );
	return army;
}

static void readRecord( void )
{
	const SkirmishBattleHonors honors;
	s_record.wins = honors.getWins();
	s_record.losses = honors.getLosses();
	s_record.streak = honors.getWinStreak();
	s_record.bestStreak = honors.getBestWinStreak();
	s_record.army = soloLastArmy();
}

static WayOn readSkirmish( void )
{
	SkirmishPreferences prefs;
	const Int mode = prefs.getLastMode();
	const GameModeCard card = GameModeSolo( mode );
	WayOn way;
	way.kind = TheGameText->fetch( "GUI:Skirmish" );
	way.title = TheGameText->fetch( card.nameKey );
	way.line = TheGameText->fetch( card.seatsKey );
	way.mode = mode;
	way.press = goSkirmish;
	if (prefs.getLastPlayed() > 0)
		way.age = (Int)time( NULL ) - prefs.getLastPlayed();
	ReplayGameInfo room;
	if (!ParseAsciiStringToGameInfo( &room, prefs.getAsciiString( SkirmishPreferences::slotListKey( mode ), AsciiString::TheEmptyString ) ))
		return way;
	if (mode == HOST_MODE_CLASSIC)
		way.title = homeMapName( room.getMap() );
	const UnicodeString opponents = soloOpponents( room );
	if (!opponents.isEmpty())
		way.line = homeJoined( soloTeamsOf( room ), opponents );
	return way;
}

static WayOn readMissions( void )
{
	static const char *const FIRST_CAMPAIGN = "usa";
	const MissionRecord record;
	WayOn way;
	way.kind = TheGameText->fetch( "GUI:OnlineHubMissions" );
	way.press = goMissions;
	Campaign *campaign = TheCampaignManager->findCampaign( record.getLastCampaign() );
	if (campaign == NULL)
		campaign = TheCampaignManager->findCampaign( FIRST_CAMPAIGN );
	else
		way.age = (Int)time( NULL ) - record.getLastPlayed();
	if (campaign == NULL)
		return way;
	const Int count = missionCount( campaign ), next = min( MissionRecord::firstToWin( record.getBest( campaign->m_name ), count ), count - 1 );
	if (!missionFace( campaign, next, way.title, way.art ))
		way.title = CampaignShownName( campaign );
	way.line = campaignLine( campaign, next );
	return way;
}

//-------------------------------------------------------------------------------------------------
// The page.
//-------------------------------------------------------------------------------------------------

static OnlineBoard boardAt( GameWindow *pane, Int left, Int right )
{
	OnlineBoard board;
	board.pane = pane;
	board.zero = board.sight = homeRect( left, 0, right, FOOT );
	return board;
}

static void drawRecord( const OnlineBoard &board )
{
	enum { CARD_FOOT = 322, FACE_LEFT = 76, FACE_TOP = 146, FACE = 86, WORDS = 180, ROOM = 224, NAME_ROOM = 180, NAME = 162, ARMY = 192, SHARE = 218, RULE = 244,
		FIGURES = 266, FIGURE_PITCH = 34, HALF = 160, FIGURE_RIGHT = 42, LABEL = 52, LABEL_ROOM = 106, PENCIL = 17, PENCIL_IN = 20 };
	const IRegion2D card = board.at( LEFT, TOP, LEFT_END, CARD_FOOT );
	homeBox( card );
	UIStyle::menuRow( card, UIStyle::ROW_LOCAL );
	board.picture( homeArmyPicture( s_record.army ), FACE_LEFT, FACE_TOP, FACE_LEFT + FACE, FACE_TOP + FACE );

	const Real wide = board.title( WORDS, NAME, s_name, NAME_ROOM, UIStyle::MENU_TEXT_BOX_TITLE );
	const IRegion2D pencil = board.at( WORDS + wide + PENCIL_IN - PENCIL, NAME - PENCIL, WORDS + wide + PENCIL_IN + PENCIL, NAME + PENCIL );
	homeIcon( "Pencil", ( pencil.lo.x + pencil.hi.x ) / 2, ( pencil.lo.y + pencil.hi.y ) / 2, PENCIL, homeHovered( board.pane, pencil ) ? UIStyle::EDGE_LIT : UIStyle::MUTED );
	homeCell( board.pane, pencil, pressPencil );
	board.words( WORDS, ARMY, homeArmyName( s_record.army ), UIStyle::MENU_TEXT_BODY, UIStyle::INK, FALSE, HOME_LEFT, ROOM );
	const Int games = s_record.wins + s_record.losses;
	const UnicodeString against = TheGameText->fetch( "GUI:SoloAgainstAI" );
	board.words( WORDS, SHARE, games > 0 ? homeJoined( homePercent( s_record.wins, games ), against ) : against, UIStyle::MENU_TEXT_HINT, UIStyle::MUTED, FALSE, HOME_LEFT, ROOM );

	board.across( FACE_LEFT, RULE, LEFT_END - PAD );
	const struct { const char *label; Int value; } figures[] = { { "GUI:RoomWins", s_record.wins }, { "GUI:RoomLosses", s_record.losses },
		{ "GUI:RoomStreak", s_record.streak }, { "GUI:RoomBestStreak", s_record.bestStreak } };
	for (Int i = 0; i < (Int)ARRAY_SIZE( figures ); ++i)
	{
		const Int left = FACE_LEFT + i % 2 * HALF, middle = FIGURES + i / 2 * FIGURE_PITCH;
		UnicodeString value;
		value.format( u"%d", figures[ i ].value );
		board.words( left + FIGURE_RIGHT, middle, value, UIStyle::MENU_TEXT_ROW_FIGURE, UIStyle::INK, TRUE, HOME_RIGHT );
		board.capitals( left + LABEL, middle + 1, TheGameText->fetch( figures[ i ].label ), UIStyle::MUTED, HOME_LEFT, LABEL_ROOM );
	}
}

static void drawGames( const OnlineBoard &board )
{
	enum { CARD_TOP = 334, HEAD = 356, ROWS = 376, PITCH = 74, TALL = 68, ROW_LEFT = 68, ROW_RIGHT = 412, FACE_IN = 4, FACE = 60, WORDS = 146, NAME = 22, LINE = 47,
		ROOM = 226, RIGHT_IN = 404, AGE_ROOM = 120, AGE_GAP = 10, ICON = 392, ICON_SIZE = 20, KEY_TOP = 980, KEY_FOOT = 1020, GROUND = 120 };
	homeBox( board.at( LEFT, CARD_TOP, LEFT_END, FOOT ) );
	board.head( LEFT + PAD, HEAD, "GUI:SoloLastGames" );
	if (s_games.empty())
		board.words( LEFT + PAD, ROWS + PITCH / 2, TheGameText->fetch( "GUI:OnlineProfileNoGames" ), UIStyle::MENU_TEXT_BODY, UIStyle::MUTED );
	for (Int i = 0; i < (Int)s_games.size(); ++i)
	{
		const ReplayRowInfo &game = s_games[ i ];
		const Int top = ROWS + i * PITCH;
		const IRegion2D row = board.at( ROW_LEFT, top, ROW_RIGHT, top + TALL );
		const Bool isPointed = homeHovered( board.pane, row );
		homeFill( row, GameMakeColor( 0, 0, 0, GROUND ) );
		if (isPointed)
			UIStyle::menuRow( row, UIStyle::ROW_HOVER );
		board.picture( homeMapPicture( game.mapName ), ROW_LEFT + FACE_IN, top + FACE_IN, ROW_LEFT + FACE_IN + FACE, top + FACE_IN + FACE );
		board.words( WORDS, top + NAME, game.title, UIStyle::MENU_TEXT_BODY, UIStyle::INK, TRUE, HOME_LEFT, ROOM );
		std::vector<Int> teams;
		for (size_t seat = 0; seat < game.seats.size(); ++seat)
			teams.push_back( game.seats[ seat ].team );
		const Real age = board.words( RIGHT_IN, top + LINE, homeAge( game.age ), UIStyle::MENU_TEXT_LABEL, UIStyle::MUTED, FALSE, HOME_RIGHT, AGE_ROOM );
		board.words( WORDS, top + LINE, homeJoined( soloTeams( teams ), SinglePlayerParts::lengthText( game.seconds ) ), UIStyle::MENU_TEXT_HINT, UIStyle::INK, FALSE,
			HOME_LEFT, RIGHT_IN - age - AGE_GAP - WORDS );
		const IRegion2D icon = board.at( ICON, top + NAME, ICON, top + NAME );
		homeIcon( "Replay", icon.lo.x, icon.lo.y, ICON_SIZE, isPointed ? UIStyle::ACTIVE : UIStyle::MUTED );
		homeCell( board.pane, row, playGame, i );
	}
	homeKey( board.pane, board.at( ROW_LEFT, KEY_TOP, ROW_RIGHT, KEY_FOOT ), UIStyle::capitals( TheGameText->fetch( "GUI:SoloAllReplays" ) ), goReplays, 0, TRUE,
		HOME_TAB_TEXT );
}

static void drawWay( const OnlineBoard &board, Int place, const WayOn &way )
{
	enum { TALL = 262, GAP = 10, HEAD_SHADE = 60, HEAD_DARK = 190, FOOT_SHADE = 150, FOOT_DARK = 235, HEAD = 22, TITLE_UP = 58, LINE_UP = 28, LINE_ROOM = 250,
		KEY_LEFT = 118, KEY_RIGHT = 12, KEY_UP = 46, AGE_ROOM = 130 };
	const Int top = TOP + place * ( TALL + GAP ), foot = top + TALL;
	const IRegion2D card = board.at( 0, top, RIGHT_WIDE, foot );
	const Color edge = way.isNewest ? UIStyle::ACTIVE : homeHovered( board.pane, card ) ? UIStyle::EDGE_LIT : UIStyle::FRAME;
	if (way.mode >= 0)
		DrawGameModePicture( way.mode, card );
	else
		board.picture( way.art, 0, top, RIGHT_WIDE, foot );
	homeFade( board.at( 0, foot - FOOT_SHADE, RIGHT_WIDE, foot ), 0, FOOT_DARK, FALSE );
	homeFade( board.at( 0, top, RIGHT_WIDE, top + HEAD_SHADE ), HEAD_DARK, 0, FALSE );
	homeEdge( card, edge );
	if (way.isNewest)
		homeEdge( board.at( 1, top + 1, RIGHT_WIDE - 1, foot - 1 ), edge );
	board.capitals( PAD, top + HEAD, way.kind, UIStyle::INK, HOME_LEFT, RIGHT_WIDE - 2 * PAD - AGE_ROOM );
	if (way.age >= 0)
		board.words( RIGHT_WIDE - PAD, top + HEAD, homeAge( way.age ), UIStyle::MENU_TEXT_HINT, UIStyle::INK, FALSE, HOME_RIGHT, AGE_ROOM );
	board.words( PAD, foot - TITLE_UP, way.title, UIStyle::MENU_TEXT_KEY, UIStyle::INK, TRUE, HOME_LEFT, RIGHT_WIDE - 2 * PAD );
	board.words( PAD, foot - LINE_UP, way.line, UIStyle::MENU_TEXT_HINT, UIStyle::INK, FALSE, HOME_LEFT, LINE_ROOM );
	homeCell( board.pane, card, way.press );
	homeKey( board.pane, board.at( RIGHT_WIDE - KEY_LEFT, foot - KEY_UP, RIGHT_WIDE - KEY_RIGHT, foot - KEY_RIGHT ), UIStyle::capitals( way.key ), way.press );
}

static void drawWaysOn( const OnlineBoard &board )
{
	const UnicodeString play = TheGameText->fetch( "GUI:OnlineHubPlay" );
	s_skirmish.key = s_missions.key = play;
	drawWay( board, 0, s_skirmish );
	drawWay( board, 1, s_missions );
	if (s_saves.empty())
	{
		homeMainKey( board.pane, homePlayBox(), play, s_skirmish.kind, goSkirmish, TRUE, TRUE, UIStyle::MENU_TEXT_BOX_TITLE );
		return;
	}
	const AvailableGameInfo &newest = s_saves.front();
	WayOn save;
	save.kind = TheGameText->fetch( "GUI:LoadSavedGame" );
	save.title = SaveGameName( newest.saveGameInfo );
	save.line = soloSaveLine( newest.saveGameInfo );
	save.key = TheGameText->fetch( "GUI:Load" );
	save.age = SaveGameAge( newest.saveGameInfo );
	save.art = soloSavePicture( newest );
	save.isNewest = TRUE;
	save.press = loadNewest;
	drawWay( board, 2, save );
	homeMainKey( board.pane, homePlayBox(), UIStyle::capitals( TheGameText->fetch( "GUI:SoloContinue" ) ), save.title, loadNewest, TRUE, TRUE,
		UIStyle::MENU_TEXT_BOX_TITLE );
}

static void drawPage( GameWindow *pane, WinInstanceData * )
{
	homePaneBegin( pane );
	homeHead( TRUE );
	const OnlineBoard left = boardAt( pane, 0, LEFT_END );
	drawRecord( left );
	drawGames( left );
	drawWaysOn( boardAt( pane, RIGHT, RIGHT + RIGHT_WIDE ) );
}

void SoloHomeInit( WindowLayout *layout, void * )
{
	s_name = SkirmishPreferences().getUserName();
	readRecord();
	s_skirmish = readSkirmish();
	s_missions = readMissions();
	s_games = ReadReplays( GAMES );
	s_saves = TheGameState->listSaveGames();

	SoloPage page = {};
	page.master = "MainMenu.wnd";
	page.parent = "MainMenuParent";
	page.tab = UIStyle::SOLO_TAB_HOME;
	page.draw = drawPage;
	soloOpen( layout, page );
	MainMenuOpened( layout, soloParent() );
}

void SoloHomeUpdate( WindowLayout *layout, void *userData )
{
	if (TheGameLogic->isInGame() && !TheGameLogic->isInShellGame())
		return;
	MainMenuUpdate( layout, userData );
	soloTick( layout );
}

void SoloHomeShutdown( WindowLayout *layout, void * )
{
	CancelPatchCheckCallback();
	soloClose( layout );
}

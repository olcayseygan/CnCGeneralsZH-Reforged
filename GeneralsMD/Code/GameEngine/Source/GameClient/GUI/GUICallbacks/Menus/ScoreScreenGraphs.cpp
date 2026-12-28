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

// FILE: ScoreScreenGraphs.cpp ////////////////////////////////////////////////////////////////////
//
// The score screen's whole content after any match, a mission or a replay, in the menu language:
// frame A round the board, the verdict as the title with the match's facts after it, three tabs at
// the header's right, the lit rule and under it the teams' share of the match's score
// (MENU-REDESIGN.md package 13, experiments/proofs/2026-11-24/spirit/c-bridge/README-end3.md).
//
// Summary stands the teams in two wings.  One to four a team are cards (the army's picture, the
// name, the army value over the match, the figures); more are lines; several teams are bands over
// their lines; a free for all is a list of places.  The foot holds the map with every start, what
// stood out of the match (or the chat after a network match, or the online rating card), and the
// key row.  Graphs is one chart of a series picked from a row of chips, drawn as one line a player
// or as each player's share of the whole, or as LEAD, how far one of two teams is ahead in army value
// and income.  The superweapons, powers, promotions and defeats stand over it as pictures at their
// time, two teams' on two sides.  Hover the plot for the players at that minute, the most first; hover
// a legend row to pick its line out, click it to hide it.  Build order sets two players side by side, a
// row a minute, what each built in it as pictures with their time and count; faces over a crowded side
// pick whose order it shows, and the foot says who had each key building first.  Its other view puts
// everybody's pictures on a time axis that folds the stretches where nobody built.  A match nobody
// built in has no such tab.
//
// Gold is the local player and nothing else: his name, his row's light, his ring on the map, his line
// on a chart, his frames on the build order.  A winner reads VICTORY in green; a column's best is cyan.
//
// Everything is drawn here from TheMatchHistory, the score keepers and the lobby's slots; the
// decisions that need no window are in ScoreScreenLayout.h and EndScreenLayout.h, where tests walk
// every team split.  The panel is made in code over the retail layout, whose own table ScoreScreen.cpp
// hides.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/MatchHistory.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/ScoreKeeper.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/CampaignManager.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/EndScreenLayout.h"
#include "GameClient/EndScreenPages.h"
#include "GameClient/EndScreenSteps.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/MapUtil.h"
#include "GameClient/MissionsPage.h"
#include "GameClient/Mouse.h"
#include "GameClient/ObserverCamera.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/ScoreScreenLayout.h"
#include "GameClient/ScoreScreenVerdict.h"
#include "GameClient/UIStyle.h"
#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "GameLogic/ApocalypseDirector.h"
#include "GameLogic/AodDirector.h"
#include "GameLogic/KothDirector.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/VictoryConditions.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/GUIUtil.h"
#include "GameNetwork/Online/OnlineQueues.h"

#include <algorithm>
#include <vector>

enum GraphTab
{
	TAB_SUMMARY,
	TAB_GRAPHS,
	TAB_BUILD_ORDER,
	TAB_COUNT
};

static const char *const theTabLabels[ TAB_COUNT ] = { "GUI:GraphSummary", "GUI:GraphGraphs", "GUI:GraphBuildOrder" };

/// what the Graphs tab can draw, in the order of its chips
enum ChartSeries
{
	CHART_ARMY_VALUE,
	CHART_INCOME,
	CHART_EARNED,
	CHART_CASH,
	CHART_UNITS,
	CHART_BUILDINGS,
	CHART_POWER,
	CHART_VALUE_DESTROYED,
	CHART_UNITS_LOST,
	CHART_COUNT
};

static const char *const theChartLabels[ CHART_COUNT ] =
{
	"GUI:HudStatArmy", "GUI:HudStatIncome", "GUI:GraphEarned", "GUI:HudStatCash", "GUI:SummaryUnits",
	"GUI:GraphBuildings", "GUI:HudStatPower", "GUI:GraphValueDestroyed", "GUI:GraphUnitsLost"
};

/// the recorded series each chart reads; income is worked out from the money earned
static const MatchSeries theChartSeries[ CHART_COUNT ] =
{
	MATCH_SERIES_ARMY_VALUE, MATCH_SERIES_EARNED, MATCH_SERIES_EARNED, MATCH_SERIES_BANK, MATCH_SERIES_ARMY,
	MATCH_SERIES_BUILDINGS, MATCH_SERIES_POWER, MATCH_SERIES_VALUE_DESTROYED, MATCH_SERIES_LOST
};

/// the standings' columns under four group heads, EndScreen::summaryColumns's order
enum SummaryColumn
{
	COL_SCORE,
	COL_UNITS_BUILT,
	COL_UNITS_LOST,
	COL_UNITS_DESTROYED,
	COL_BUILDINGS_BUILT,
	COL_BUILDINGS_LOST,
	COL_BUILDINGS_DESTROYED,
	COL_EARNED,
	COL_SPENT,
	COL_COUNT
};

static const char *const theColumnLabels[ COL_COUNT ] =
{
	NULL, "GUI:SummaryUnitsBuilt", "GUI:SummaryLost", "GUI:SummaryDestroyed",
	"GUI:SummaryBuildingsBuilt", "GUI:SummaryLost", "GUI:SummaryDestroyed",
	"GUI:SummaryEarned", "GUI:SummarySpent"
};

enum { GROUP_COUNT = 4 };

static const char *const theGroupLabels[ GROUP_COUNT ] = { "GUI:SummaryScore", "GUI:SummaryUnits", "GUI:GraphBuildings", "GUI:SummaryMoney" };

static const Int theColumnGroup[ COL_COUNT ] = { 0, 1, 1, 1, 2, 2, 2, 3, 3 };

/// whether the most (TRUE) or the fewest (FALSE) is a column's best; a lone best is set in cyan
static const Bool theColumnMostIsBest[ COL_COUNT ] = { TRUE, TRUE, FALSE, TRUE, TRUE, FALSE, TRUE, TRUE, TRUE };

static const char *const theEventLabels[ MATCH_EVENT_TYPE_COUNT ] =
{
	"GUI:GraphSuperweaponBuilt", "GUI:GraphSuperweaponFired", "GUI:GraphGeneralPower", "GUI:GraphPromotion", "GUI:SummaryDefeated"
};

/// which event's picture a crowd of them shows, lowest first
static const Int theEventRank[ MATCH_EVENT_TYPE_COUNT ] = { 2, 1, 3, 4, 0 };

/// how the Graphs tab draws: the picked series as lines or shares, or one team's lead over the other
enum ChartView
{
	VIEW_LINES,
	VIEW_SHARE,
	VIEW_LEAD,
	VIEW_COUNT
};

static const char *const theViewLabels[ VIEW_COUNT ] = { "GUI:GraphLines", "GUI:GraphShare", "GUI:GraphLead" };

/// what the Build order tab shows: two players a row a minute, or everybody on one time axis
enum BuildView
{
	BUILD_MINUTES,
	BUILD_TOGETHER,
	BUILD_VIEW_COUNT
};

static const char *const theBuildViewLabels[ BUILD_VIEW_COUNT ] = { "GUI:BuildOrderMinutes", "GUI:BuildOrderTogether" };

/// the buildings the Build order's foot times, in the order a base gets them
struct BuildMilestone
{
	const char *label;
	KindOfType building;
};

static const BuildMilestone theMilestones[] =
{
	{ "GUI:BuildOrderSupply", KINDOF_FS_SUPPLY_CENTER },
	{ "GUI:BuildOrderFactory", KINDOF_FS_WARFACTORY },
	{ "GUI:BuildOrderAirfield", KINDOF_FS_AIRFIELD },
	{ "GUI:BuildOrderTech", KINDOF_FS_ADVANCED_TECH },
	{ "GUI:BuildOrderSuperweapon", KINDOF_FS_SUPERWEAPON }
};

/// what a player starts the match with is made on its first frame, and is no part of his order
static const UnsignedInt STARTING_FRAME = 1;

/// the two series LEAD draws, on one zero
static const Int theLeadCharts[] = { CHART_ARMY_VALUE, CHART_INCOME };

/// the lobby's start spot against its map preview (SkirmishGameOptionsMenu.wnd), as the load screen keeps it
static const Int LOBBY_START_SPOT = 28;
static const Int LOBBY_MAP_PREVIEW = 410;
/// numbered rings on the map up to this many players; past it a dot each
static const Int MAP_RINGS_MOST = 8;

/// the 0:00 to 5:00 opening the build order lights, and the lane gap between its pictures
static const UnsignedInt OPENING_FRAMES = 5 * 60 * LOGICFRAMES_PER_SECOND;

/// U+2026, U+00B7, U+00D7 and U+2013 by number: a u"" literal is read in the machine's code page by MSVC
static const WideChar SCORE_ELLIPSIS[] = { 0x2026, 0 };
static const WideChar SCORE_DOT[] = { u' ', 0x00B7, u' ', 0 };
static const WideChar SCORE_TIMES[] = { 0x00D7, 0 };
static const WideChar SCORE_NEVER[] = { 0x2013, 0 };

/// the colours the design adds to the language's: the local player's chart line and a dark keyline
static const Color LOCAL_LINE = GameMakeColor( 255, 246, 214, 255 );
static const Color KEYLINE = GameMakeColor( 0, 0, 0, 160 );
static const Color LIGHT_KEY = GameMakeColor( 220, 224, 236, 255 );
static const Color MARK_FILL = GameMakeColor( 6, 8, 12, 230 );
/// the two teams of a match, the local player's in the menu's blue
static const Color OURS = GameMakeColor( 128, 149, 234, 255 );
static const Color THEIRS = GameMakeColor( 255, 104, 72, 255 );
static const Color MVP_GOLD = GameMakeColor( 255, 212, 102, 255 );

/// up to this many players the step's rows come one after another; more come close together and stand longer
static const Int UNCROWDED_MOST = 8;

/// LEAD's gridlines, both sides of zero together
static const Int LEAD_LINES_MOST = 8;
/// the crosshair's card at 1080: its padding, its players' stripe, and the lead card's own
static const Real CARD_INSET = 14.0f;
static const Real CARD_STRIPE = 5.0f;
static const Real LEAD_CARD_INSET = 18.0f;
static const Real LEAD_CARD_GAP = 17.0f;
/// a legend row this tall has the large name and value; a face smaller than LEGEND_FACE_LEAST is left out
static const Real LEGEND_LARGE_FROM = 56.0f;
static const Real LEGEND_FACE_LEAST = 24.0f;

enum FootShows
{
	FOOT_NONE = -1,
	FOOT_HIGHLIGHTS,
	FOOT_CHAT,
	FOOT_CARD
};

struct GraphPlayer
{
	Int index;					///< the player's index, or -1 for a campaign's side, which has numbers and no lines
	Player *player;			///< read while the screen is set up only
	Int slot;						///< the lobby seat, -1 outside a lobby match
	UnicodeString name;	///< numbered where two seats share one: "Hard AI (2)"
	AsciiString nick;		///< the online nick his seat carried, for his zerohour.gg badges; empty for a computer or a replay
	UnicodeString side;
	const Image *icon;
	const Image *portrait;	///< the army's Command Center, the card's picture
	Color color;
	Color nameColor;		///< the colour lifted where it is too dark to read as words
	Bool winner;
	Bool disconnected;
	Bool local;					///< the player at this machine, the one gold marks
	UnsignedInt fell;		///< the frame he was eliminated on, SCORE_STILL_STANDING if never
	Int team;						///< his team in s_order
	Int stats[ COL_COUNT ];
	Bool isComputer;
	Int points;													///< the hill's or the kills where those win the match, -1 where it is won by the last one standing
	const PlayerTemplate *army;
	const ThingTemplate *favourite;	///< the unit he built most of, a key into s_builtThings; NULL for none
	Int favouriteCount;
};

/// a player's zerohour.gg badges after his name (UIStyle::drawBadges), in the panel's pixels: client drawing alone
struct GraphBadges
{
	AsciiString nick;
	Int x;
	Int middle;
	Int size;
};

/// words on the panel; tracked capitals keep their words and are drawn letter by letter
struct GraphText
{
	DisplayString *text;
	UnicodeString words;
	GameFont *font;
	Real tracking;
	Int x;
	Int y;
	Color color;
};

struct GraphTipLine
{
	UnicodeString text;
	Color color;
};

/** A box: a fill, a frame, a picture, an event picture on a chart or a build in the build order; the
	* last two carry a tooltip. */
struct GraphMark
{
	IRegion2D box;
	const Image *image;
	Int alpha;						///< the picture's
	Bool covers;					///< the picture keeps its shape and its overflow is cut (UIStyle::coverImage)
	Color edge;
	Real edgeWidth;
	Color fill;
	std::vector< GraphTipLine > tip;
	std::vector< Int > moments;		///< a chart event's true times on the plot
};

struct GraphLine
{
	Int owner;						///< the player's index, -1 for a line of nobody's own
	Color color;
	Real width;
	Bool dashed;
	Bool cross;						///< he fell where the line stops
	Bool local;						///< the local player's: white-gold inside a gold edge
	std::vector< ICoord2D > points;
};

/// a filled rectangle that belongs to a player: a share band's column, or a team divider (owner -1)
struct GraphBand
{
	Int owner;
	Color color;
	IRegion2D box;
};

struct GraphRule
{
	IRegion2D line;
	Color color;
	Real width;
};

/// a line with its soft light: the header rule, a team's bar, the share line
struct GraphLit
{
	IRegion2D box;
	Color color;
};

/// a row and its state: the local player's gold, a white lift and a cyan edge under the pointer
struct GraphRow
{
	IRegion2D box;
	Bool local;
	Bool zebra;
	Bool hovers;
};

/// a start spot on the map
struct GraphSpot
{
	ICoord2D pos;
	Color color;
	DisplayString *number;		///< NULL past MAP_RINGS_MOST players: a dot
	Bool dimmed;							///< he was defeated
	Bool local;
};

enum GraphHitKind
{
	HIT_TAB,
	HIT_CHART,
	HIT_VIEW,
	HIT_BUILD_VIEW,
	HIT_FIRSTS,
	HIT_BUILDER,
	HIT_BUILD_SCROLL,
	HIT_LEGEND,
	HIT_CHAT
};

/// something the mouse can click: a tab, a chip, a toggle drawn as a chip, a legend row, a face over the
/// build order, its scroll bar or the chat key
struct GraphHit
{
	IRegion2D box;
	GraphHitKind kind;
	Int value;
	Bool open;
	DisplayString *label;		///< NULL for a legend row, which is drawn with the rows
};

/// the chart's whole height, the event pictures included, for the crosshair; no samples while no chart is up
struct GraphPlot
{
	IRegion2D box;
	std::vector< Int > sampleX;
};

/// a row of the crosshair's card: a player's value, or on LEAD a team's lead in one series
struct GraphCardRow
{
	const Image *portrait;
	Color stripe;
	Color tint;							///< the team's, 0 where no two teams met
	Color ink;
	DisplayString *name;
	DisplayString *series;	///< LEAD's alone
	DisplayString *value;
};

/// the Summary's columns on the board
struct GraphColumns
{
	Int left[ COL_COUNT ];
	Int right[ COL_COUNT ];
	Bool dense;
};

/** The match's history as the screen opened.  TheMatchHistory itself is reset and filled again by
	* whatever map runs next (the shell's) while this screen can still be up, so a tab picked late read
	* that map's first seconds as one flat sample. */
static MatchHistory s_history;
static GameWindow *s_panel = NULL;
static Int s_tab = TAB_SUMMARY;
static Int s_buildView = BUILD_MINUTES;
static Bool s_firstsOnly[ BUILD_VIEW_COUNT ] = { FALSE, TRUE };	///< by minutes repeats are a count, together they would bury the rest
static const Int NOBODY_PICKED = -1;
static Int s_builder[ EndScreen::BUILDERS ] = { NOBODY_PICKED, NOBODY_PICKED };	///< the player index picked for each side
static Int s_buildScroll = 0;				///< the first line of pictures shown, of every minute's
static Int s_buildScrollMost = 0;		///< and its last value, 0 where every minute fits
static Int s_chart = CHART_ARMY_VALUE;
static Int s_view = VIEW_LINES;
static Bool s_hidden[ MAX_PLAYER_COUNT ];
static std::vector< GraphPlayer > s_players;
static std::vector< ScoreTeam > s_order;		///< teams in standings order, members as indexes into s_players
static std::vector< Int > s_teamNumber;			///< the number a team is called by, per s_order entry
static std::vector< Color > s_teamColor;		///< its swatch: the lobby team's colour, or the no-team slate
static Bool s_banded = FALSE;								///< every team carries a band (ScoreScreen_banded)
static Bool s_freeForAll = FALSE;
static Bool s_prepared = FALSE;
static Bool s_anyWinner = FALSE;
static Bool s_campaign = FALSE;
static Bool s_apocalypse = FALSE;		///< an Apocalypse match: no winner, every verdict a time held
static Bool s_watching = FALSE;			///< a replay, an observer or nobody at this machine
static std::vector< GraphText > s_texts;
static std::vector< GraphBadges > s_badges;
static std::vector< GraphMark > s_marks;
static std::vector< IRegion2D > s_crosses;		///< defeats, struck over their pictures
static std::vector< GraphLine > s_lines;
static std::vector< GraphBand > s_bands;
static std::vector< GraphBand > s_dividers;		///< the ink lines between teams, over the bands
static std::vector< GraphRule > s_rules;
static std::vector< GraphLit > s_lit;
static std::vector< GraphRow > s_rows;
static std::vector< GraphSpot > s_spots;
static std::vector< GraphHit > s_hits;
static GraphPlot s_plot;
static UnicodeString s_mapName;						///< the match's map, or the mission's title
static UnicodeString s_format;						///< "4v4", "Free for all (5)", or empty
static const char *s_subtitleKey = NULL;	///< -online: the words round the format and the length (ScoreScreenGraphsSubtitle)
static UnicodeString s_plainMission;			///< a co-op mission's name: the page is its verdict and name alone (ScoreScreenGraphsPlain)
static UnicodeString s_verdict;						///< VICTORY, DEFEAT, TEAM 2 WINS, NO WINNER, SURVIVED 24:10
/// whether that verdict is the local player's own, won or lost
enum MatchOutcome { OUTCOME_NONE, OUTCOME_WON, OUTCOME_LOST };
static MatchOutcome s_outcome = OUTCOME_NONE;
static const Image *s_photograph = NULL;	///< retail's score screen picture, behind the page (ScoreScreenGraphsPhotograph)
static const Image *s_mapImage = NULL;
static Bool s_mapIsPainting = FALSE;			///< a mission's picture stands in the map's place, in its own shape
static Bool s_mapShown = FALSE;
static IRegion2D s_mapBox;
static IRegion2D s_mapDrawn;
static std::vector< DisplayString * > s_tipText;
static std::vector< GraphCardRow > s_cardRows;
static DisplayString *s_cardClock = NULL;
static Int s_tipKey = -1;									///< the mark whose tip is made, or CARD_KEY and the sample of the crosshair's card
static const Int CARD_KEY = 1000000;
static Int s_keys = 1;										///< the keys ScoreScreen.cpp stood on the key row
static Bool s_chatAvailable = FALSE;			///< a network match's chat, which the foot can show
static Bool s_cardAvailable = FALSE;			///< -online: the rating card, which the foot shows first
static Int s_foot = FOOT_HIGHLIGHTS;
static Real s_footArea[ 4 ] = { 0.0f, 0.0f, 0.0f, 0.0f };
static Bool s_hasXpStrip = FALSE;				///< -online: the match brought XP, and its strip stands in the foot
static Real s_xpStripArea[ 4 ] = { 0.0f, 0.0f, 0.0f, 0.0f };
static Int s_mvp = -1;										///< his place in s_players, -1 for a match without one
static const IRegion2D EMPTY_BOX = { { 0, 0 }, { 0, 0 } };
static IRegion2D s_ribbon = EMPTY_BOX;		///< where his ribbon hangs, in the panel's pixels: empty on a page without it

/// the Summary as one of the end screen's steps (EndScreenSteps.h): neither tabs nor foot, and it fills as it goes
static Bool s_isStep = FALSE;
static Real s_stepSeconds = 0.0f;
static Real s_lowered = 0.0f;							///< how far under its place on the board a line is laid

// the faces, every one Arial at a size given at 1080 (UIStyle::menuFont)
static GameFont *s_fTitle = NULL;			///< 40 bold: the verdict, a free for all's place
static GameFont *s_fFigure = NULL;		///< 40: a team's score
static GameFont *s_fFacts = NULL;			///< 20: the facts after the title, a highlight's name
static GameFont *s_fTeam = NULL;			///< 22 bold: TEAM n in its head
static GameFont *s_fName = NULL;			///< 24: a card's name and its lead figure
static GameFont *s_fNameTall = NULL;	///< 28: the same on a card over 200 tall
static GameFont *s_fLead = NULL;			///< 20: a line's lead figure
static GameFont *s_fBody = NULL;			///< 18: names on lines, figures, facts
static GameFont *s_fBodyBold = NULL;	///< 18 bold: place numbers, PLACES a-b
static GameFont *s_fSub = NULL;				///< 16: the general, peak, the speed and money facts
static GameFont *s_fBand = NULL;			///< 17 bold: TEAM n in a band
static GameFont *s_fCaps = NULL;			///< 14 bold: column words, chips' and the verdict's capitals
static GameFont *s_fSmall = NULL;			///< 14: axis labels, the general on a line
static GameFont *s_fHighlight = NULL;	///< 15 bold: a highlight's label
static GameFont *s_fHighlightBig = NULL;	///< 26: a highlight's name in the wide foot

/// the clear room a column head keeps from the column at its left
static const Int HEAD_GAP = 6;

//-------------------------------------------------------------------------------------------------
/** A 1920x1080 board length or point as the panel's own pixels.  The panel stands on frame A's
	* rectangle, 32,28 to 1888,1052. */
static Int lx( Real board )
{
	return UIStyle::px( board - (Real)EndScreen::PANEL_LEFT );
}
static Int ly( Real board )
{
	return UIStyle::px( board + s_lowered - (Real)EndScreen::PANEL_TOP );
}
static Int ll( Real length )
{
	return UIStyle::px( length );
}
/// a width on the screen as a length on the board
static Real bw( Int screen )
{
	return (Real)screen * 1000.0f / (Real)max( UIStyle::px( 1000.0f ), 1 );
}

/// the menu's Arial at a size written for the 1080 board
static GameFont *boardFont( Int px1080, Bool bold = FALSE )
{
	return UIStyle::menuFont( px1080, bold );
}

static void pickFonts( void )
{
	s_fTitle = boardFont( UIStyle::MENU_TEXT_TITLE, TRUE );
	s_fFigure = boardFont( UIStyle::MENU_TEXT_TEAM_FIGURE );
	s_fFacts = boardFont( 20 );
	s_fTeam = boardFont( 22, TRUE );
	s_fName = boardFont( UIStyle::MENU_TEXT_ROW_FIGURE );
	s_fNameTall = boardFont( 28 );
	s_fLead = boardFont( 20 );
	s_fBody = boardFont( UIStyle::MENU_TEXT_BODY );
	s_fBodyBold = boardFont( UIStyle::MENU_TEXT_BODY, TRUE );
	s_fSub = boardFont( 16 );
	s_fBand = boardFont( 17, TRUE );
	s_fCaps = boardFont( UIStyle::MENU_TEXT_LABEL, TRUE );
	s_fSmall = boardFont( UIStyle::MENU_TEXT_LABEL );
	s_fHighlight = boardFont( 15, TRUE );
	s_fHighlightBig = boardFont( 26 );
}

static UnicodeString clockText( UnsignedInt frame )
{
	const UnsignedInt seconds = frame / LOGICFRAMES_PER_SECOND;
	UnicodeString text;
	if( seconds >= 3600 )
		text.format( u"%d:%02d:%02d", seconds / 3600, seconds / 60 % 60, seconds % 60 );
	else
		text.format( u"%d:%02d", seconds / 60, seconds % 60 );
	return text;
}

static UnicodeString moneyText( Int value )
{
	UnicodeString money( u"$" );
	money.concat( UIStyle::grouped( value ) );
	return money;
}

static UnicodeString fetchText( const char *label )
{
	return TheGameText->fetch( label );
}

static DisplayString *newText( const UnicodeString &text, GameFont *font )
{
	DisplayString *string = TheDisplayStringManager->newDisplayString();
	string->setFont( font );
	string->setText( text );
	return string;
}

static void freeText( DisplayString *&string )
{
	if( string )
		TheDisplayStringManager->freeDisplayString( string );
	string = NULL;
}

static Int textWidth( DisplayString *string )
{
	Int width, height;
	string->getSize( &width, &height );
	return width;
}

static Int measure( const UnicodeString &text, GameFont *font )
{
	DisplayString *string = newText( text, font );
	const Int width = textWidth( string );
	TheDisplayStringManager->freeDisplayString( string );
	return width;
}

/** text as it fits widest pixels in font: whole, or as many of its first characters as fit with an
	* ellipsis after them (ObserverCamera_fitCount), spaces before the ellipsis dropped.  A skirmish
	* name read from the preferences, or the machine's own name standing in for one, has no length cap. */
static UnicodeString fittedText( const UnicodeString &text, GameFont *font, Int widest )
{
	if( text.isEmpty() )
		return text;
	DisplayString *string = newText( text, font );
	std::vector< Int > prefixWidths( text.getLength() + 1, 0 );
	for( Int count = 1; count <= text.getLength(); count++ )
		prefixWidths[ count ] = string->getWidth( count );
	string->setText( UnicodeString( SCORE_ELLIPSIS ) );
	// never past the first letter, whatever the room
	const Int kept = max( ObserverCamera_fitCount( prefixWidths, textWidth( string ), widest ), 1 );
	TheDisplayStringManager->freeDisplayString( string );
	if( kept >= text.getLength() )
		return text;
	UnicodeString cut = text;
	while( cut.getLength() > kept || ( cut.getLength() > 1 && cut.getCharAt( cut.getLength() - 1 ) == u' ' ) )
		cut.removeLastChar();
	cut.concat( SCORE_ELLIPSIS );
	return cut;
}

/** A label (never a player's name) as it fits widest: whole, its short form, abbreviated by the
	* language's rule, or at last cut with an ellipsis (UIStyle::fitText). */
static UnicodeString fittedLabel( const UnicodeString &text, GameFont *font, Int widest )
{
	return UIStyle::fitText( text, font, max( widest, 1 ) );
}

/** Text in the panel's own pixels, its middle at middle.  align: 0 puts x at the text's left, 1 at
	* its middle, 2 at its right.  Returns the text's width. */
static Int addText( const UnicodeString &text, GameFont *font, Int x, Int middle, Color color, Int align = 0 )
{
	if( text.isEmpty() )
		return 0;
	GraphText entry;
	entry.text = newText( text, font );
	entry.font = font;
	entry.tracking = 0.0f;
	Int width, height;
	entry.text->getSize( &width, &height );
	entry.x = x - width * align / 2;
	entry.y = middle - height / 2;
	entry.color = color;
	s_texts.push_back( entry );
	return width;
}

/// addText at a board point
static Int putText( const UnicodeString &text, GameFont *font, Real x, Real middle, Color color, Int align = 0 )
{
	return addText( text, font, lx( x ), ly( middle ), color, align );
}

/// a player's name in the panel's own pixels, his clan and tag smaller and grey (homeName); returns its width
static Int addName( const UnicodeString &name, GameFont *font, Int x, Int middle, Color color, Int widest )
{
	const HomeNamePieces shown = homeNamePieces( name, font, max( widest, 1 ) );
	Int at = x;
	at += addText( shown.clan, shown.quiet, at, middle + shown.drop, UIStyle::MUTED ) + shown.afterClan;
	at += addText( shown.name, font, at, middle, color ) + shown.beforeTag;
	addText( shown.tag, shown.quiet, at, middle + shown.drop, UIStyle::MUTED );
	return shown.width;
}

/// addName at a board point
static Int putName( const UnicodeString &name, GameFont *font, Real x, Real middle, Color color, Int widest )
{
	return addName( name, font, lx( x ), ly( middle ), color, widest );
}

/// letter-spaced capitals at a board point (UIStyle::drawTracked), tracking at 1080
static Int putTracked( const UnicodeString &text, GameFont *font, Real x, Real middle, Color color, Real tracking, Int align = 0 )
{
	if( text.isEmpty() )
		return 0;
	GraphText entry;
	entry.text = NULL;
	entry.words = text;
	entry.font = font;
	entry.tracking = tracking;
	const Int width = UIStyle::trackedWidth( text, font, tracking );
	entry.x = lx( x ) - width * align / 2;
	entry.y = ly( middle ) - font->height / 2;
	entry.color = color;
	s_texts.push_back( entry );
	return width;
}

static void addRule( Int x0, Int y0, Int x1, Int y1, Color color, Real width = 1.0f )
{
	GraphRule rule;
	rule.line.lo.x = x0;
	rule.line.lo.y = y0;
	rule.line.hi.x = x1;
	rule.line.hi.y = y1;
	rule.color = color;
	rule.width = width;
	s_rules.push_back( rule );
}

static void putRule( Real x0, Real y0, Real x1, Real y1, Color color )
{
	addRule( lx( x0 ), ly( y0 ), lx( x1 ), ly( y1 ), color );
}

static GraphMark newMark( Int x, Int y, Int width, Int height, Color fill, Color edge )
{
	GraphMark mark;
	mark.box.lo.x = x;
	mark.box.lo.y = y;
	mark.box.hi.x = x + width;
	mark.box.hi.y = y + height;
	mark.image = NULL;
	mark.alpha = 255;
	mark.edge = edge;
	mark.edgeWidth = 1.0f;
	mark.fill = fill;
	mark.covers = FALSE;
	return mark;
}

/// a thin whole line; a chart changes what its own needs
static GraphLine newLine( Int owner, Color color )
{
	GraphLine graph;
	graph.owner = owner;
	graph.color = color;
	graph.width = 2.0f;
	graph.dashed = FALSE;
	graph.cross = FALSE;
	graph.local = FALSE;
	return graph;
}

static void addPoint( GraphLine &graph, Int x, Int y )
{
	ICoord2D point;
	point.x = x;
	point.y = y;
	graph.points.push_back( point );
}

/// a filled rectangle in the panel's pixels
static void addFill( Int x, Int y, Int width, Int height, Color fill )
{
	if( width > 0 && height > 0 )
		s_marks.push_back( newMark( x, y, width, height, fill, 0 ) );
}

/// and on the board, never thinner than a pixel
static void putFill( Real x0, Real y0, Real x1, Real y1, Color fill )
{
	addFill( lx( x0 ), ly( y0 ), max( lx( x1 ) - lx( x0 ), 1 ), max( ly( y1 ) - ly( y0 ), 1 ), fill );
}

static void putLit( Real x0, Real y0, Real x1, Real y1, Color color )
{
	GraphLit lit;
	lit.box.lo.x = lx( x0 );
	lit.box.lo.y = ly( y0 );
	lit.box.hi.x = max( lx( x1 ), lit.box.lo.x + 1 );
	lit.box.hi.y = max( ly( y1 ), lit.box.lo.y + 1 );
	lit.color = color;
	s_lit.push_back( lit );
}

static void putRow( Real x0, Real y0, Real x1, Real y1, Bool local, Bool zebra, Bool hovers = TRUE )
{
	GraphRow row;
	row.box.lo.x = lx( x0 );
	row.box.lo.y = ly( y0 );
	row.box.hi.x = lx( x1 );
	row.box.hi.y = ly( y1 );
	row.local = local;
	row.zebra = zebra;
	row.hovers = hovers;
	s_rows.push_back( row );
}

/// a picture in a board rectangle
static void putImage( const Image *image, Real x0, Real y0, Real x1, Real y1 )
{
	if( image == NULL )
		return;
	GraphMark mark = newMark( lx( x0 ), ly( y0 ), lx( x1 ) - lx( x0 ), ly( y1 ) - ly( y0 ), 0, 0 );
	mark.image = image;
	s_marks.push_back( mark );
}

/// the gap between a name and the badges after it, in the panel's pixels
static Int badgeGap( void )
{
	return max( ll( 6.0f ), 2 );
}

/** The room a player's zerohour.gg badges take after his name in font when the name has room pixels, the
	* gap before them included: 0 for none (offline, a computer, a replay), and 0 when they would leave the
	* name less than half its room. */
static Int badgeRoom( const GraphPlayer &player, GameFont *font, Int room )
{
	if( player.nick.isEmpty() || font == NULL )
		return 0;
	const Int width = UIStyle::badgesWidth( player.nick, font->height );
	const Int needs = width > 0 ? width + badgeGap() : 0;
	return needs > 0 && room - needs >= room / 2 ? needs : 0;
}

/// the badges after a name whose right end is at x, their middle at middle, as high as font's letters, in the panel's pixels
static void addBadges( const GraphPlayer &player, GameFont *font, Int x, Int middle )
{
	GraphBadges badges;
	badges.nick = player.nick;
	badges.x = x + badgeGap();
	badges.middle = middle;
	badges.size = font->height;
	s_badges.push_back( badges );
}

/// the sorted column's caret: a small down triangle, its right at right, in the panel's pixels
static void addCaret( Int right, Int middle )
{
	const Int size = max( ll( 8.0f ), 4 );
	const Int x = right - size;
	const Int y = middle - size / 4;
	for( Int row = 0; row < size / 2; row++ )
		addFill( x + row, y + row, size - 2 * row, 1, UIStyle::ACTIVE );
}

static void addTip( GraphMark &mark, const UnicodeString &text, Color color )
{
	GraphTipLine line;
	line.text = text;
	line.color = color;
	mark.tip.push_back( line );
}

/** A chip or a tab the mouse can click, its label centred, in the panel's pixels; returns its right
	* edge.  font is the face menuTab draws its label in. */
static Int addHit( GraphHitKind kind, Int value, Bool open, const UnicodeString &label, GameFont *font, Int x, Int y, Int width, Int height )
{
	GraphHit hit;
	hit.kind = kind;
	hit.value = value;
	hit.open = open;
	hit.label = newText( label, font );
	hit.box.lo.x = x;
	hit.box.lo.y = y;
	hit.box.hi.x = x + width;
	hit.box.hi.y = y + height;
	s_hits.push_back( hit );
	return hit.box.hi.x;
}

/// the face UIStyle::menuTab sets on its label
static GameFont *tabFont( void )
{
	return boardFont( UIStyle::MENU_TEXT_LABEL + 2, TRUE );
}

static const GraphPlayer *playerFor( Int index )
{
	for( size_t each = 0; each < s_players.size(); each++ )
	{
		if( s_players[ each ].index == index )
			return &s_players[ each ];
	}
	return NULL;
}

/** The players with lines, in standings order; a campaign's side rows have none. */
static std::vector< const GraphPlayer * > chartedPlayers( void )
{
	std::vector< const GraphPlayer * > players;
	for( size_t t = 0; t < s_order.size(); t++ )
	{
		for( size_t m = 0; m < s_order[ t ].members.size(); m++ )
		{
			const GraphPlayer &player = s_players[ s_order[ t ].members[ m ] ];
			if( player.index >= 0 )
				players.push_back( &player );
		}
	}
	return players;
}

/** The cameo a power is fired from; the picture lives on its command button.  InGameUI's
	* powerButton asks the same question for the superweapon timers. */
static const CommandButton *powerButton( const SpecialPowerTemplate *power )
{
	for( const CommandButton *button = TheControlBar->getCommandButtons(); button; button = button->getNext() )
	{
		if( button->getSpecialPowerTemplate() == power && button->getButtonImage() )
			return button;
	}
	return NULL;
}

/** A build's cameo: its own, or else the one on the button that builds it (the Angry Mob has none
	* of its own). */
static const Image *buildImage( const ThingTemplate *thing )
{
	if( thing->getButtonImage() )
		return thing->getButtonImage();
	for( const CommandButton *button = TheControlBar->getCommandButtons(); button; button = button->getNext() )
	{
		if( button->getThingTemplate() == thing && button->getButtonImage() )
			return button->getButtonImage();
	}
	return NULL;
}

/// an upgrade's cameo, on the button that buys it where it has none of its own
static const Image *upgradeImage( const UpgradeTemplate *upgrade )
{
	if( upgrade->getButtonImage() )
		return upgrade->getButtonImage();
	for( const CommandButton *button = TheControlBar->getCommandButtons(); button; button = button->getNext() )
	{
		if( button->getUpgradeTemplate() == upgrade && button->getButtonImage() )
			return button->getButtonImage();
	}
	return NULL;
}

/// whether anybody built anything: a map that hands out an army, or a sandbox, has no order to show
static Bool hasBuildOrder( void )
{
	const std::vector< const GraphPlayer * > players = chartedPlayers();
	for( size_t each = 0; each < players.size(); each++ )
	{
		const std::vector< MatchBuild > &builds = s_history.getBuilds( players[ each ]->index );
		for( size_t b = 0; b < builds.size(); b++ )
		{
			if( builds[ b ].thing && builds[ b ].frame > STARTING_FRAME )
				return TRUE;
		}
	}
	return FALSE;
}

static UnicodeString withoutHotkey( UnicodeString text )
{
	UnicodeString plain;
	for( const WideChar *c = text.str(); *c; c++ )
	{
		if( *c != u'&' )
			plain.concat( *c );
	}
	return plain;
}

static Int minuteStep( UnsignedInt frames, Int most )
{
	static const Int steps[] = { 1, 2, 5, 10, 15, 20, 30, 60 };
	const Int minutes = frames / ( 60 * LOGICFRAMES_PER_SECOND ) + 1;
	for( Int each = 0; each < ARRAY_SIZE( steps ); each++ )
	{
		if( minutes / steps[ each ] <= most )
			return steps[ each ];
	}
	return 120;
}

/** The frame the match ended on, read once in ScoreScreenGraphsInit (ScoreScreen_endFrame).  It used
	* to be read again at every layout, and a tab picked after the match was torn down under the open
	* screen read the logic's frame as 0. */
static UnsignedInt s_endFrame = 1;

static UnsignedInt matchEndFrame( void )
{
	return s_endFrame;
}

static Int s_aodSurvived = -1;		///< an Art of Defense match: the waves every seat held alike; -1 for any other
static EndHeld s_held;						///< its result step or an Apocalypse match's, read while their directors stand

/// "Survived 24:10": to the fall, or to the match's end for one still standing; "Waves survived: 23" in Art of Defense
static UnicodeString survivedText( UnsignedInt fell )
{
	UnicodeString text;
	if( s_aodSurvived >= 0 )
		text.format( fetchText( "GUI:AodSurvived" ), s_aodSurvived );
	else
		text.format( fetchText( "GUI:ApocalypseSurvived" ), clockText( fell != SCORE_STILL_STANDING ? fell : matchEndFrame() ).str() );
	return text;
}

/** The charts' time axis ends where the header's length does. */
static UnsignedInt historyEnd( void )
{
	return s_endFrame;
}

/** The samples a chart shows: those up to the match's end, the victory window after it dropped;
	* worked out with the end frame in ScoreScreenGraphsInit. */
static Int s_shownSamples = 0;

static Int shownSamples( void )
{
	return s_shownSamples;
}

/// what the page shows of a structure or a unit
struct BuiltThing
{
	const Image *image;			///< its cameo, NULL where the data has none
	UnicodeString name;
	KindOfMaskType kinds;
	AsciiString voice;			///< what it says when it is picked
};

/** Every template in s_history, read as the screen opened.  One a map.ini changed or added is deleted when the
	* engine resets, and this screen stays up past that: from then on a template is a key into this and nothing else. */
static std::map< const ThingTemplate *, BuiltThing > s_builtThings;

static void readBuiltThing( const ThingTemplate *thing )
{
	if( thing == NULL || s_builtThings.count( thing ) )
		return;
	BuiltThing &built = s_builtThings[ thing ];
	built.image = buildImage( thing );
	built.name = thing->getDisplayName();
	built.kinds = thing->getKindOfMask();
	built.voice = thing->getVoiceSelect()->getEventName();
}

static const BuiltThing &builtThing( const ThingTemplate *thing )
{
	return s_builtThings.find( thing )->second;
}

/** Reads the match's end and the samples shown once, while the match is still there to read. */
static void readMatchEnd( void )
{
	s_history = TheMatchHistory;
	const MatchHistory &history = s_history;
	s_builtThings.clear();
	for( Int player = 0; player < MAX_PLAYER_COUNT; player++ )
	{
		const std::vector< MatchBuild > &builds = history.getBuilds( player );
		for( size_t each = 0; each < builds.size(); each++ )
			readBuiltThing( builds[ each ].thing );
	}
	for( size_t each = 0; each < history.getEvents().size(); each++ )
		readBuiltThing( history.getEvents()[ each ].thing );
	std::vector< UnsignedInt > frames( history.getSampleCount(), 0 );
	for( Int sample = 0; sample < history.getSampleCount(); sample++ )
		frames[ sample ] = history.getSampleFrame( sample );
	const UnsignedInt decided = TheVictoryConditions ? TheVictoryConditions->getEndFrame() : 0;
	s_endFrame = ScoreScreen_endFrame( decided, TheGameLogic->getFrame(), frames.empty() ? 0 : frames.back() );
	s_shownSamples = ScoreScreen_shownSamples( frames, s_endFrame );
}

/// whether a colour is too dark to read on the panel, so a stripe of it gets a light keyline
static Bool tooDark( Color color )
{
	return UIStyle::readable( color ) != color;
}

/// a player's name as it stands alone: gold for the local player, white for anyone else
static Color nameInk( const GraphPlayer &player )
{
	if( player.local )
		return UIStyle::GOLD;
	return player.disconnected ? UIStyle::MUTED : UIStyle::INK;
}

/// the colour a team shows: the menu's blue and red where two teams met, the local player's blue; else its
/// lobby colour, a player alone his own
static Color teamInk( Int t )
{
	if( s_banded && s_order.size() == 2 )
	{
		Int ours = 0;
		for( size_t each = 0; each < s_order[ 1 ].members.size(); each++ )
		{
			if( s_players[ s_order[ 1 ].members[ each ] ].local )
				ours = 1;
		}
		return t == ours ? OURS : THEIRS;
	}
	if( s_order[ t ].members.size() == 1 )
		return s_players[ s_order[ t ].members[ 0 ] ].color;
	return s_teamColor[ t ];
}

//-------------------------------------------------------------------------------------------------
static void clearTip( void )
{
	for( size_t each = 0; each < s_tipText.size(); each++ )
		TheDisplayStringManager->freeDisplayString( s_tipText[ each ] );
	s_tipText.clear();
	for( size_t each = 0; each < s_cardRows.size(); each++ )
	{
		freeText( s_cardRows[ each ].name );
		freeText( s_cardRows[ each ].series );
		freeText( s_cardRows[ each ].value );
	}
	s_cardRows.clear();
	freeText( s_cardClock );
	s_tipKey = -1;
}

static void clearContent( void )
{
	for( size_t each = 0; each < s_texts.size(); each++ )
		freeText( s_texts[ each ].text );
	s_texts.clear();
	s_badges.clear();
	s_marks.clear();
	s_crosses.clear();
	for( size_t each = 0; each < s_hits.size(); each++ )
		freeText( s_hits[ each ].label );
	s_hits.clear();
	for( size_t each = 0; each < s_spots.size(); each++ )
		freeText( s_spots[ each ].number );
	s_spots.clear();
	s_lines.clear();
	s_bands.clear();
	s_dividers.clear();
	s_rules.clear();
	s_lit.clear();
	s_rows.clear();
	s_plot.sampleX.clear();
	s_mapShown = FALSE;
	s_ribbon = EMPTY_BOX;
	clearTip();
}

//-------------------------------------------------------------------------------------------------
/** Teams, order, verdicts and the header's format, once the players are all in. */
static void prepareStandings( void )
{
	if( s_prepared )
		return;
	s_prepared = TRUE;

	// teams: two players who both call each other ALLIES, as the observer rack decides it
	const Int count = (Int)s_players.size();
	std::vector< Bool > allied( count * count, FALSE );
	for( Int a = 0; a < count; a++ )
	{
		for( Int b = 0; b < count; b++ )
		{
			const Player *pa = s_players[ a ].player;
			const Player *pb = s_players[ b ].player;
			allied[ a * count + b ] = a != b && pa && pb && pa->getRelationship( pb->getDefaultTeam() ) == ALLIES;
		}
	}
	const std::vector< Int > team = ScoreScreen_teamsFromAllies( count, allied );

	s_anyWinner = FALSE;
	std::vector< ScoreSeat > seats( count );
	for( Int a = 0; a < count; a++ )
	{
		GraphPlayer &player = s_players[ a ];
		player.team = team[ a ];
		s_anyWinner = s_anyWinner || player.winner;
		seats[ a ].team = player.team;
		seats[ a ].score = player.stats[ COL_SCORE ];
		seats[ a ].winner = player.winner;
		seats[ a ].fell = player.fell;
	}
	// a campaign keeps its rows as ScoreScreen gathers them: the player, then his allies, then the enemy,
	// all in one wing
	if( s_campaign )
	{
		s_order.clear();
		ScoreTeam rows;
		rows.team = 0;
		for( Int a = 0; a < count; a++ )
		{
			s_players[ a ].team = 0;
			rows.members.push_back( a );
		}
		if( count > 0 )
			s_order.push_back( rows );
	}
	else
		s_order = ScoreScreen_order( seats );
	s_banded = !s_campaign && ScoreScreen_banded( s_order );

	// two seats of one name (eight "Hard AI") are numbered in standings order: "Hard AI (2)"
	std::vector< GraphPlayer * > listed;
	std::vector< UnicodeString > names;
	for( size_t t = 0; t < s_order.size(); t++ )
	{
		for( size_t m = 0; m < s_order[ t ].members.size(); m++ )
		{
			listed.push_back( &s_players[ s_order[ t ].members[ m ] ] );
			names.push_back( listed.back()->name );
		}
	}
	const std::vector< Int > repeat = ScoreScreen_nameRepeats( names );
	for( size_t each = 0; each < listed.size(); each++ )
	{
		if( repeat[ each ] > 1 )
		{
			UnicodeString number;
			number.format( u" (%d)", repeat[ each ] );
			listed[ each ]->name.concat( number );
		}
	}

	// a team is called by its lobby number and wears its lobby colour where its members share one;
	// any other (a player alone, allies made in the match) takes the lowest number no lobby team
	// has, on the room's no-team slate; numbered in seat order, as the load board numbers them
	std::vector< Int > sharedLobbyTeam( s_order.size(), -1 );
	std::vector< Int > firstSlot( s_order.size(), 0 );
	for( size_t t = 0; t < s_order.size(); t++ )
	{
		Int number = -1;
		Bool shared = TRUE;
		Int first = MAX_SLOTS + (Int)s_players.size();
		for( size_t m = 0; m < s_order[ t ].members.size(); m++ )
		{
			const GraphPlayer &player = s_players[ s_order[ t ].members[ m ] ];
			const GameSlot *slot = TheGameInfo && player.slot >= 0 ? TheGameInfo->getConstSlot( player.slot ) : NULL;
			const Int lobbyTeam = slot ? slot->getTeamNumber() : -1;
			if( m == 0 )
				number = lobbyTeam;
			else if( lobbyTeam != number )
				shared = FALSE;
			first = min( first, player.slot >= 0 ? player.slot : MAX_SLOTS + s_order[ t ].members[ m ] );
		}
		if( shared )
			sharedLobbyTeam[ t ] = number;
		firstSlot[ t ] = first;
	}
	s_teamNumber = ScoreScreen_teamNumbers( sharedLobbyTeam, firstSlot, MAX_SLOTS + 1 );
	s_teamColor.assign( s_order.size(), LobbyTeamColor( -1 ) );
	for( size_t t = 0; t < s_order.size(); t++ )
	{
		if( sharedLobbyTeam[ t ] >= 0 && s_teamNumber[ t ] == sharedLobbyTeam[ t ] + 1 )
			s_teamColor[ t ] = LobbyTeamColor( sharedLobbyTeam[ t ] );
	}

	// the format the header and the map's foot name
	s_format.clear();
	s_freeForAll = FALSE;
	if( !s_campaign && !s_order.empty() )
	{
		const std::string format = ScoreScreen_format( s_order, &s_freeForAll );
		if( s_freeForAll )
		{
			UnicodeString players;
			players.format( u" (%d)", count );
			s_format = fetchText( "GUI:LoadFreeForAll" );
			s_format.concat( players );
		}
		else
			s_format.translate( AsciiString( format.c_str() ) );
	}

	// the title: the local player's own verdict, or who won for anyone watching
	const Player *local = ThePlayerList->getLocalPlayer();
	s_watching = TheGameLogic->isInReplayGame() || local == NULL || local->isPlayerObserver();
	UnicodeString verdict;
	s_outcome = OUTCOME_NONE;
	// a mission, live or replayed, is the player's own win or loss; a match played here and not won,
	// left before anyone won included, is a defeat, as the stats upload counts it
	if( s_campaign )
		s_outcome = TheCampaignManager->isVictorious() ? OUTCOME_WON : OUTCOME_LOST;
	// a co-op mission is the mission's own win, which both seats share; its country is no allied victory
	else if( TheGameLogic->isCoopMission() )
		s_outcome = TheGameLogic->isCoopMissionWon() ? OUTCOME_WON : OUTCOME_LOST;
	else if( s_apocalypse )
	{
		// nobody wins Apocalypse (the owner, 2026-11-23): the verdict is how long the local seat held, or the
		// last seat for anyone watching
		UnsignedInt fell = SCORE_STILL_STANDING;
		for( Int a = 0; a < count; a++ )
			if( !s_watching && s_players[ a ].player == local )
				fell = s_players[ a ].fell;
		verdict = survivedText( fell );
	}
	else if( !s_watching )
		s_outcome = TheVictoryConditions->isLocalAlliedVictory() ? OUTCOME_WON : OUTCOME_LOST;
	else if( s_anyWinner && !s_order.empty() )
	{
		const ScoreTeam &first = s_order[ 0 ];
		if( first.members.size() >= 2 )
			verdict.format( fetchText( "GUI:ScoreTeamWins" ), s_teamNumber[ 0 ] );
		else
			verdict.format( fetchText( "GUI:ScorePlayerWins" ), s_players[ first.members[ 0 ] ].name.str() );
	}
	if( s_outcome != OUTCOME_NONE )
		verdict = fetchText( s_outcome == OUTCOME_WON ? "GUI:Victory" : "GUI:Defeat" );
	if( verdict.isEmpty() )
		verdict = fetchText( "GUI:ScoreNoWinner" );
	s_verdict = UIStyle::capitals( verdict );
	AsciiString said;
	said.translate( s_verdict );
	DEBUG_LOG(("SCORE verdict=%s rows=%d\n", said.str(), count));

	// the players are read no more
	for( Int a = 0; a < count; a++ )
		s_players[ a ].player = NULL;
}

/** What a team head, a band or a lone row says beside its name, and in which colour; FALSE for
	* nothing (a match left before anyone won). */
static Bool verdictFor( Bool winner, Bool disconnected, UnsignedInt fell, UnicodeString &label, Color &color )
{
	color = UIStyle::MUTED;
	// Apocalypse: no winner and no defeat, every seat or team carries how long it held
	if( s_apocalypse && !disconnected )
	{
		label = survivedText( fell );
		return TRUE;
	}
	if( !s_anyWinner && !s_campaign )
		return FALSE;
	if( winner )
	{
		label = fetchText( "GUI:Victory" );
		color = UIStyle::ACTIVE;
		return TRUE;
	}
	if( disconnected )
	{
		label = fetchText( "GUI:SummaryDisconnected" );
		return TRUE;
	}
	label = fetchText( "GUI:Defeat" );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** The last sample a player's line reaches: the one at or before his fall. */
static Int lastSampleOf( const GraphPlayer &player )
{
	const MatchHistory &history = s_history;
	Int last = shownSamples() - 1;
	while( last > 0 && player.fell != SCORE_STILL_STANDING && history.getSampleFrame( last ) > player.fell )
		last--;
	return last;
}

/** A chart's values for one player at every sample, 0 after the sample he fell on: the one rule
	* the lines, the share bands and the crosshair's tooltip all read. */
static std::vector< Int > chartValues( Int chart, const GraphPlayer &player )
{
	const MatchHistory &history = s_history;
	const Int count = history.getSampleCount();
	std::vector< Int > values( count, 0 );
	for( Int sample = 0; sample < count; sample++ )
		values[ sample ] = history.getValue( sample, player.index, theChartSeries[ chart ] );
	if( chart == CHART_INCOME )
	{
		std::vector< UnsignedInt > frames( count, 0 );
		for( Int sample = 0; sample < count; sample++ )
			frames[ sample ] = history.getSampleFrame( sample );
		values = ScoreScreen_incomePerMinute( frames, values, 30 * LOGICFRAMES_PER_SECOND, 60 * LOGICFRAMES_PER_SECOND );
	}
	for( Int sample = lastSampleOf( player ) + 1; sample < count; sample++ )
		values[ sample ] = 0;
	return values;
}

/// a player's army value at its peak over the match
static Int armyPeak( const GraphPlayer &player )
{
	if( player.index < 0 || !s_history.wasSampled( player.index ) )
		return 0;
	Int peak = 0;
	const Int last = shownSamples() - 1;
	for( Int sample = 0; sample <= last; sample++ )
		peak = max( peak, s_history.getValue( sample, player.index, MATCH_SERIES_ARMY_VALUE ) );
	return peak;
}

/// a player's team as an index into s_order
static Int teamRow( const GraphPlayer &player )
{
	size_t t = 0;
	while( t + 1 < s_order.size() && s_order[ t ].team != player.team )
		t++;
	return (Int)t;
}

/// what a team goes by on the chart: TEAM n, or its one player's name where no team has two
static UnicodeString teamLabel( Int t )
{
	if( !s_banded )
		return s_players[ s_order[ t ].members[ 0 ] ].name;
	UnicodeString name;
	name.format( fetchText( "GUI:LoadTeam" ), s_teamNumber[ t ] );
	return UIStyle::capitals( name );
}

/// the teams with lines, in the legend's order; where they are two the chart sets them against each other
static std::vector< Int > chartedTeams( void )
{
	std::vector< Int > teams;
	const std::vector< const GraphPlayer * > players = chartedPlayers();
	for( size_t each = 0; each < players.size(); each++ )
	{
		const Int t = teamRow( *players[ each ] );
		if( teams.empty() || teams.back() != t )
			teams.push_back( t );
	}
	return teams;
}

/// a team's members' values summed at every sample, those hidden in the legend left out
static std::vector< Int > teamValues( Int chart, Int t )
{
	std::vector< Int > sums( s_history.getSampleCount(), 0 );
	const std::vector< const GraphPlayer * > players = chartedPlayers();
	for( size_t each = 0; each < players.size(); each++ )
	{
		if( teamRow( *players[ each ] ) != t || s_hidden[ players[ each ]->index ] )
			continue;
		const std::vector< Int > values = chartValues( chart, *players[ each ] );
		for( size_t sample = 0; sample < sums.size(); sample++ )
			sums[ sample ] += values[ sample ];
	}
	return sums;
}

/// how far the first of two teams leads the second at every sample, negative where the second does
static std::vector< Int > leadValues( Int chart )
{
	const std::vector< Int > teams = chartedTeams();
	std::vector< Int > lead = teamValues( chart, teams[ 0 ] );
	const std::vector< Int > other = teamValues( chart, teams[ 1 ] );
	for( size_t sample = 0; sample < lead.size(); sample++ )
		lead[ sample ] -= other[ sample ];
	return lead;
}

static void addPortrait( const GraphPlayer &player, Int x, Int y, Int width, Int height, Bool dimmed )
{
	GraphMark mark = newMark( x, y, width, height, 0, 0 );
	mark.image = player.portrait ? player.portrait : player.icon;
	mark.covers = TRUE;
	s_marks.push_back( mark );
	if( dimmed )
		addFill( x, y, width, height, UIStyle::withAlpha( UIStyle::GROUND, 120 ) );
}

/// a promotion's star
static void addStar( Int x, Int y, Int size )
{
	GraphMark mark = newMark( x, y, size, size, 0, 0 );
	mark.image = TheMappedImageCollection->findImageByName( "ReforgedChatStar" );
	s_marks.push_back( mark );
}

/// a defeat's cross
static void addCross( Int x, Int y, Int width, Int height )
{
	IRegion2D cross;
	cross.lo.x = x;
	cross.lo.y = y;
	cross.hi.x = x + width;
	cross.hi.y = y + height;
	s_crosses.push_back( cross );
}

/// an event as the lanes show it
struct ShownEvent
{
	const MatchEvent *event;
	const GraphPlayer *player;
	Int moment;		///< its true time on the plot
	Int left;			///< its picture, kept inside the plot
};

/// what happened, in words: "12:40  Kestrel  Superweapon fired: Particle Cannon"
static UnicodeString eventText( const ShownEvent &shown, const CommandButton *button )
{
	const MatchEvent &event = *shown.event;
	UnicodeString what;
	switch( event.type )
	{
		case MATCH_EVENT_SUPERWEAPON_BUILT:
			what = builtThing( event.thing ).name;
			break;
		case MATCH_EVENT_SUPERWEAPON_FIRED:
			what = button ? withoutHotkey( TheGameText->fetch( button->getTextLabel() ) ) : builtThing( event.thing ).name;
			break;
		case MATCH_EVENT_POWER:
			what = button ? withoutHotkey( TheGameText->fetch( button->getTextLabel() ) ) : UnicodeString( u"?" );
			break;
		case MATCH_EVENT_RANK:
			what.format( fetchText( "GUI:GraphRank" ).str(), event.rank );
			break;
	}
	UnicodeString text;
	text.format( u"%s  %s  %s", clockText( event.frame ).str(), shown.player->name.str(), fetchText( theEventLabels[ event.type ] ).str() );
	if( !what.isEmpty() )
	{
		text.concat( u": " );
		text.concat( what );
	}
	return text;
}

/** One picture in the lanes at x, y: the weightiest of the events it holds in its player's colour, a cameo, a
	* star and the rank, or his general's face crossed out, and "+n" for the others; its hover names them all. */
static void addEventPicture( const std::vector< const ShownEvent * > &held, Int x, Int y, Int width, Int height )
{
	const ShownEvent *top = held[ 0 ];
	for( size_t each = 1; each < held.size(); each++ )
	{
		if( theEventRank[ held[ each ]->event->type ] < theEventRank[ top->event->type ] )
			top = held[ each ];
	}
	GraphMark mark = newMark( x, y, width, height, MARK_FILL, top->player->local ? UIStyle::GOLD : top->player->nameColor );
	mark.edgeWidth = 2.0f;
	for( size_t each = 0; each < held.size(); each++ )
	{
		const CommandButton *button = held[ each ]->event->power ? powerButton( held[ each ]->event->power ) : NULL;
		addTip( mark, eventText( *held[ each ], button ), nameInk( *held[ each ]->player ) );
		mark.moments.push_back( held[ each ]->moment );
		if( held[ each ] == top )
			mark.image = button ? button->getButtonImage() : top->event->thing ? builtThing( top->event->thing ).image : NULL;
	}
	if( top->event->type == MATCH_EVENT_DEFEATED )
	{
		mark.image = top->player->portrait ? top->player->portrait : top->player->icon;
		mark.covers = TRUE;
		addCross( x + width / 4, y + height / 5, width / 2, height * 3 / 5 );
	}
	s_marks.push_back( mark );
	if( top->event->type == MATCH_EVENT_RANK )
	{
		const Int star = height / 2 + 1;
		addStar( x + width / 8, y + ( height - star ) / 2, star );
		if( held.size() == 1 )		// the others' count stands where the rank does
		{
			UnicodeString rank;
			rank.format( u"%d", top->event->rank );
			addText( rank, tabFont(), x + width * 28 / EndScreen::EVENT_WIDTH, y + height / 2, UIStyle::INK, 1 );
		}
	}
	if( held.size() > 1 )
	{
		UnicodeString others;
		others.format( u"+%d", (Int)held.size() - 1 );
		const Int othersWidth = measure( others, s_fCaps );
		addFill( x + width - othersWidth - 4, y + height - s_fCaps->height, othersWidth + 3, s_fCaps->height - 1, UIStyle::withAlpha( UIStyle::GROUND, 220 ) );
		addText( others, s_fCaps, x + width - 3, y + height - s_fCaps->height / 2 - 1, UIStyle::INK, 2 );
	}
}

/** The event pictures of team t (an index into s_order), or of everyone with t -1: levels down from edge, or
	* up from it with rising, each at its true time.  Returns the height the levels in use take. */
static Int layoutEvents( Int t, Int edge, Bool rising, Int plotLeft, Int plotRight )
{
	using namespace EndScreen;
	const Int width = ll( (Real)EVENT_WIDTH ), height = ll( (Real)EVENT_HEIGHT ), gap = max( ll( (Real)EVENT_GAP ), 2 );
	const UnsignedInt end = historyEnd();
	const std::vector< MatchEvent > &events = s_history.getEvents();
	std::vector< ShownEvent > shown;
	std::vector< Int > lefts;
	for( size_t each = 0; each < events.size(); each++ )
	{
		ShownEvent entry;
		entry.event = &events[ each ];
		entry.player = playerFor( events[ each ].player );
		if( entry.player == NULL || s_hidden[ entry.player->index ] || events[ each ].frame > end || ( t >= 0 && teamRow( *entry.player ) != t ) )
			continue;
		entry.moment = plotLeft + (Int)( (Real)events[ each ].frame / end * ( plotRight - plotLeft ) );
		entry.left = max( min( entry.moment - width / 2, plotRight - width ), plotLeft );
		shown.push_back( entry );
		lefts.push_back( entry.left );
	}
	const std::vector< EventPlace > places = placeEvents( lefts, width + gap, EVENT_LEVELS );
	Int levels = 1;
	for( size_t each = 0; each < shown.size(); each++ )
	{
		levels = max( levels, places[ each ].level + 1 );
		if( places[ each ].holder != (Int)each )
			continue;
		std::vector< const ShownEvent * > held;
		for( size_t other = each; other < shown.size(); other++ )
		{
			if( places[ other ].holder == (Int)each )
				held.push_back( &shown[ other ] );
		}
		const Int down = places[ each ].level * ( height + gap );
		addEventPicture( held, shown[ each ].left, rising ? edge - down - height : edge + down, width, height );
	}
	if( t >= 0 && s_banded )
		addText( fittedLabel( teamLabel( t ), s_fCaps, plotLeft - lx( (Real)INSET_LEFT ) - 4 ), s_fCaps, lx( (Real)INSET_LEFT ), rising ? edge - height / 2 : edge + height / 2,
			UIStyle::readable( teamInk( t ) ) );
	return levels * ( height + gap );
}

/** The chart left of the legend: the event pictures over the plot, and under it for the second of two teams;
	* between them a line a player, every player's share of the whole as bands ordered by team, or on LEAD one
	* team's lead over the other; up to the frame the match was decided on. */
static void layoutChart( Int legend )
{
	using namespace EndScreen;
	const MatchHistory &history = s_history;
	const Int count = shownSamples();
	const std::vector< const GraphPlayer * > players = chartedPlayers();
	const std::vector< Int > teams = chartedTeams();
	std::vector< std::vector< Int > > values( players.size() );
	std::vector< Int > armyLead, incomeLead;

	// the lines over and under zero and what one is worth: five of a series' own step, a fifth of the whole, or
	// the two leads' steps on one grid
	LeadScale grid;
	grid.below = 0;
	grid.incomeStep = 0;
	if( s_view == VIEW_LEAD )
	{
		armyLead = leadValues( CHART_ARMY_VALUE );
		incomeLead = leadValues( CHART_INCOME );
		const auto army = std::minmax_element( armyLead.begin(), armyLead.begin() + count );
		const auto income = std::minmax_element( incomeLead.begin(), incomeLead.begin() + count );
		grid = leadScale( max( *army.second, 0 ), max( -*army.first, 0 ), max( *income.second, 0 ), max( -*income.first, 0 ), LEAD_LINES_MOST );
	}
	else
	{
		Int most = 0;
		for( size_t each = 0; each < players.size(); each++ )
		{
			values[ each ] = chartValues( s_chart, *players[ each ] );
			if( !s_hidden[ players[ each ]->index ] )
				most = max( most, *std::max_element( values[ each ].begin(), values[ each ].begin() + count ) );
		}
		grid.armyStep = s_view == VIEW_SHARE ? 20 : niceStep( max( most, 5 ) / 5 );
		grid.above = s_view == VIEW_SHARE ? 5 : ( max( most, 1 ) + grid.armyStep - 1 ) / grid.armyStep;
	}
	const Int lines = grid.above + grid.below;
	std::vector< UnicodeString > labels, rates;
	Int labelWidth = 0, rateWidth = 0;
	for( Int line = -grid.below; line <= grid.above; line++ )
	{
		labels.push_back( s_view == VIEW_SHARE ? UIStyle::percentText( line * grid.armyStep ) : UIStyle::grouped( abs( line ) * grid.armyStep ) );
		labelWidth = max( labelWidth, measure( labels.back(), s_fSmall ) );
		if( grid.incomeStep == 0 )
			continue;
		UnicodeString rate;
		rate.format( fetchText( "GUI:GraphPerMinute" ), UIStyle::grouped( abs( line ) * grid.incomeStep ).str() );
		rates.push_back( rate );
		rateWidth = max( rateWidth, measure( rate, s_fSmall ) );
	}

	const Int labelGap = ll( 8.0f );
	const Int areaTop = ly( (Real)PLOT_TOP ), axisY = ly( (Real)PLOT_BOTTOM );
	const Int plotLeft = lx( (Real)INSET_LEFT ) + max( ll( (Real)AXIS_ROOM ), labelWidth + labelGap );
	const Int plotRight = rates.empty() ? lx( (Real)( legend - PLOT_LEGEND_GAP ) ) : lx( (Real)legend ) - rateWidth - labelGap * 2;
	const Int plotWidth = max( plotRight - plotLeft, 1 );
	const Bool facing = teams.size() == 2;
	const Int over = areaTop + ll( (Real)EVENTS_DROP );
	const Int plotTop = over + layoutEvents( facing ? teams[ 0 ] : -1, over, FALSE, plotLeft, plotRight ) + ll( (Real)EVENTS_OVER_PLOT );
	Int plotBottom = axisY;
	if( facing )
	{
		const Int under = axisY - ll( (Real)EVENTS_RISE );
		plotBottom = under - layoutEvents( teams[ 1 ], under, TRUE, plotLeft, plotRight ) - ll( (Real)EVENTS_UNDER_PLOT );
	}
	const Int plotHeight = max( plotBottom - plotTop, 1 );
	const Real linePitch = (Real)plotHeight / lines;
	const Int zero = plotBottom - REAL_TO_INT( linePitch * grid.below );

	for( size_t each = 0; each < labels.size(); each++ )
	{
		const Int line = (Int)each - grid.below;
		const Int y = zero - REAL_TO_INT( linePitch * line );
		addRule( plotLeft, y, plotRight, y, line == 0 ? UIStyle::FRAME : UIStyle::GRID, line == 0 && grid.below > 0 ? 2.0f : 1.0f );
		addText( labels[ each ], s_fSmall, plotLeft - labelGap, y, UIStyle::MUTED, 2 );
		if( !rates.empty() )
			addText( line == 0 ? labels[ each ] : rates[ each ], s_fSmall, plotRight + labelGap, y, UIStyle::MUTED );
	}

	const UnsignedInt end = historyEnd();
	addRule( plotLeft, axisY, plotRight, axisY, UIStyle::FRAME );
	const Int minutes = minuteStep( end, 10 );
	for( UnsignedInt frame = 0; frame <= end; frame += minutes * 60 * LOGICFRAMES_PER_SECOND )
	{
		const Int x = plotLeft + (Int)( (Real)frame / end * plotWidth );
		addRule( x, axisY, x, axisY + ll( 6.0f ), UIStyle::FRAME );
		addText( clockText( frame ), s_fSmall, x, axisY + ll( 17.0f ), UIStyle::MUTED, frame == 0 ? 0 : 1 );
	}

	s_plot.box.lo.x = plotLeft;
	s_plot.box.lo.y = areaTop;
	s_plot.box.hi.x = plotRight + 1;
	s_plot.box.hi.y = axisY;
	for( Int sample = 0; sample < count; sample++ )
		s_plot.sampleX.push_back( plotLeft + (Int)( (Real)history.getSampleFrame( sample ) / end * plotWidth ) );

	if( s_view == VIEW_LINES )
	{
		for( size_t each = 0; each < players.size(); each++ )
		{
			const GraphPlayer &player = *players[ each ];
			if( s_hidden[ player.index ] || !history.wasSampled( player.index ) )
				continue;
			GraphLine graph = newLine( player.index, player.nameColor );		// readable on the panel
			graph.cross = player.fell != SCORE_STILL_STANDING;
			graph.local = player.local;
			const Int last = lastSampleOf( player );
			for( Int sample = 0; sample <= last; sample++ )
				addPoint( graph, s_plot.sampleX[ sample ], zero - REAL_TO_INT( linePitch * values[ each ][ sample ] / grid.armyStep ) );
			s_lines.push_back( graph );
		}
	}
	else if( s_view == VIEW_LEAD )
	{
		GraphLine army = newLine( -1, UIStyle::INK ), income = newLine( -1, UIStyle::INK );
		army.width = 3.0f;
		income.dashed = TRUE;
		for( Int sample = 0; sample < count; sample++ )
		{
			addPoint( army, s_plot.sampleX[ sample ], zero - REAL_TO_INT( linePitch * armyLead[ sample ] / grid.armyStep ) );
			addPoint( income, s_plot.sampleX[ sample ], zero - REAL_TO_INT( linePitch * incomeLead[ sample ] / grid.incomeStep ) );
		}
		// what lies between the army's line and zero in the colour of the side ahead, a rectangle every few
		// pixels as the share's bands are
		const Int column = max( ll( 2.0f ), 1 );
		Int sample = 0;
		for( Int x = plotLeft; x < plotRight; x += column )
		{
			while( sample + 2 < count && army.points[ sample + 1 ].x <= x )
				sample++;
			const ICoord2D &from = army.points[ sample ], &to = army.points[ min( sample + 1, count - 1 ) ];
			if( x >= to.x && sample + 2 >= count )
				break;
			const Int y = from.y + ( to.y - from.y ) * ( x - from.x ) / max( to.x - from.x, 1 );
			GraphBand band;
			band.owner = -1;
			band.color = UIStyle::withAlpha( UIStyle::readable( teamInk( teams[ y <= zero ? 0 : 1 ] ) ), 120 );
			band.box.lo.x = x;
			band.box.lo.y = min( y, zero );
			band.box.hi.x = min( x + column, plotRight );
			band.box.hi.y = max( y, zero );
			if( band.box.hi.y > band.box.lo.y )
				s_bands.push_back( band );
		}
		s_lines.push_back( income );
		s_lines.push_back( army );
	}
	else
	{
		// ponytail: a column of rectangles every few pixels, since the display draws no polygon; about
		// 4,000 small fills for eight players at 1080, fine for a menu
		const Int column = max( ll( 3.0f ), 2 );
		for( Int x = plotLeft; x < plotRight; x += column )
		{
			const Real frame = (Real)( x - plotLeft ) / plotWidth * end;
			Int sample = 0;
			while( sample + 1 < count && history.getSampleFrame( sample + 1 ) <= frame )
				sample++;
			const Int next = min( sample + 1, count - 1 );
			const Real span = (Real)history.getSampleFrame( next ) - (Real)history.getSampleFrame( sample );
			const Real along = span > 0.0f ? ( frame - history.getSampleFrame( sample ) ) / span : 0.0f;
			std::vector< Real > at( players.size(), 0.0f );
			Real total = 0.0f;
			for( size_t each = 0; each < players.size(); each++ )
			{
				if( s_hidden[ players[ each ]->index ] || !history.wasSampled( players[ each ]->index ) )
					continue;
				const Real a = (Real)values[ each ][ sample ];
				const Real b = (Real)values[ each ][ next ];
				at[ each ] = max( 0.0f, a + ( b - a ) * min( max( along, 0.0f ), 1.0f ) );
				total += at[ each ];
			}
			if( total <= 0.0f )
				continue;
			// see-through bands in the readable colours, a 2 px white line where one team gives way to the
			// next, and a 3 px gold top edge on the local player's band
			const Int width = min( column, plotRight - x );
			Real below = 0.0f;
			for( size_t each = 0; each < players.size(); each++ )
			{
				const Int top = plotTop + (Int)( below / total * plotHeight );
				below += at[ each ];
				const Int bottom = plotTop + (Int)( below / total * plotHeight );
				if( bottom > top )
				{
					GraphBand band;
					band.owner = players[ each ]->index;
					band.color = UIStyle::withAlpha( players[ each ]->nameColor, 120 );
					band.box.lo.x = x;
					band.box.lo.y = top;
					band.box.hi.x = x + width;
					band.box.hi.y = bottom;
					s_bands.push_back( band );
					if( players[ each ]->local )
					{
						GraphBand edge;
						edge.owner = -1;
						edge.color = UIStyle::GOLD;
						edge.box.lo.x = x;
						edge.box.lo.y = top;
						edge.box.hi.x = x + width;
						edge.box.hi.y = min( top + max( ll( 3.0f ), 2 ), bottom );
						s_dividers.push_back( edge );
					}
				}
				size_t later = each + 1;
				while( later < players.size() && at[ later ] <= 0.0f )
					later++;
				if( later < players.size() && players[ later ]->team != players[ each ]->team && bottom > plotTop && bottom < plotBottom )
				{
					GraphBand divider;
					divider.owner = -1;
					divider.color = UIStyle::INK;
					divider.box.lo.x = x;
					divider.box.lo.y = bottom - 1;
					divider.box.hi.x = x + width;
					divider.box.hi.y = bottom + 1;
					s_dividers.push_back( divider );
				}
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
// The header, on every page
//-------------------------------------------------------------------------------------------------
static void layoutHeader( void )
{
	using namespace EndScreen;
	const Real titleMiddle = ( TITLE_TOP + TITLE_BOTTOM ) * 0.5f;
	const Int titleWidth = putTracked( s_verdict, s_fTitle, INSET_LEFT, titleMiddle, UIStyle::INK, UIStyle::MENU_TEXT_TITLE * 0.12f );

	// the tabs, right-aligned to the inset at the title row; the build order's is the last
	const Int tabs = s_isStep ? 0 : hasBuildOrder() ? TAB_COUNT : TAB_BUILD_ORDER;
	const Real tabsLeft = INSET_RIGHT - tabs * TAB_WIDTH - ( tabs - 1 ) * TAB_GAP;
	for( Int tab = 0; tab < tabs; tab++ )
	{
		const Real x0 = tabsLeft + tab * ( TAB_WIDTH + TAB_GAP );
		const UnicodeString label = fittedLabel( UIStyle::capitals( fetchText( theTabLabels[ tab ] ) ), tabFont(), ll( TAB_WIDTH - 16 ) );
		addHit( HIT_TAB, tab, tab == s_tab, label, tabFont(), lx( x0 ), ly( TABS_TOP ), ll( TAB_WIDTH ), ll( TAB_HEIGHT ) );
	}

	// the facts after the title: the map, the format and the length, or the online words round them
	Real x = INSET_LEFT + bw( titleWidth ) + 24.0f;
	UnicodeString facts = s_mapName;
	if( s_subtitleKey && !s_campaign && !s_order.empty() )
	{
		UnicodeString online;
		online.format( fetchText( s_subtitleKey ), s_format.str(), clockText( matchEndFrame() ).str() );
		facts.concat( SCORE_DOT );
		facts.concat( online );
	}
	else
	{
		if( !s_format.isEmpty() )
		{
			facts.concat( SCORE_DOT );
			facts.concat( s_format );
		}
		facts.concat( SCORE_DOT );
		facts.concat( clockText( matchEndFrame() ) );
	}
	// a free for all the local player played: his place, large, in gold, after the facts
	Int place = 0;
	if( s_freeForAll && !s_watching )
	{
		for( size_t t = 0; t < s_order.size() && place == 0; t++ )
			if( s_players[ s_order[ t ].members[ 0 ] ].local )
				place = (Int)t + 1;
	}
	const Real placeRoom = place > 0 ? 200.0f : 0.0f;
	const Int factsWidth = putText( fittedLabel( facts, s_fFacts, ll( tabsLeft - 24.0f - x - placeRoom ) ), s_fFacts, x, titleMiddle + 2.0f, UIStyle::MUTED );
	if( place > 0 )
	{
		x += bw( factsWidth ) + 36.0f;
		x += bw( putTracked( UIStyle::capitals( fetchText( "GUI:ScorePlace" ) ), s_fCaps, x, titleMiddle + 2.0f, UIStyle::MUTED, 1.6f ) ) + 12.0f;
		UnicodeString number;
		number.format( u"%d", place );
		x += bw( putText( number, s_fTitle, x, titleMiddle, UIStyle::GOLD ) ) + 8.0f;
		UnicodeString of;
		of.format( u"/ %d", (Int)s_order.size() );
		putText( of, s_fFacts, x, titleMiddle + 2.0f, UIStyle::MUTED );
	}

	// the match's settings, right-aligned under the tabs: speed, starting money, watchers
	if( !s_campaign && !s_isStep )
	{
		std::vector< UnicodeString > labels, values;
		Int speed = 0;
		for( Int each = 0; each < PLAYER_GAME_SPEED_COUNT; each++ )
		{
			if( PLAYER_GAME_SPEED_PERCENTS[ each ] == GAME_SPEED_PERCENT )
				speed = each;
		}
		AsciiString speedLabel;
		speedLabel.format( "GUI:GameSpeedMissions%d", speed );
		labels.push_back( fetchText( "GUI:GameSpeed" ) );
		values.push_back( fetchText( speedLabel.str() ) );
		if( TheGameInfo )
		{
			const Money &cash = TheGameInfo->getStartingCash();
			labels.push_back( fetchText( "GUI:StartingMoney" ) );
			values.push_back( cash.isUnlimited() ? fetchText( "GUI:StartingMoneyUnlimited" ) : moneyText( (Int)cash.countMoney() ) );
			Int watchers = 0;
			for( Int slot = 0; slot < MAX_SLOTS; slot++ )
			{
				const GameSlot *seat = TheGameInfo->getConstSlot( slot );
				if( seat && seat->isOccupied() && seat->getPlayerTemplate() == PLAYERTEMPLATE_OBSERVER )
					watchers++;
			}
			if( watchers > 0 )
			{
				UnicodeString count;
				count.format( u"%d", watchers );
				labels.push_back( fetchText( "GUI:ScoreObservers" ) );
				values.push_back( count );
			}
		}
		Real right = INSET_RIGHT;
		const Real middle = ( FACTS_TOP + FACTS_BOTTOM ) * 0.5f;
		for( Int each = (Int)labels.size() - 1; each >= 0; each-- )
		{
			right -= bw( putText( values[ each ], s_fSub, right, middle, UIStyle::INK, 2 ) ) + 7.0f;
			right -= bw( putText( labels[ each ], s_fSub, right, middle, UIStyle::MUTED, 2 ) ) + 26.0f;
		}
	}

	// the lit rule, and the teams' share of the match's score as a line under it
	if( s_isStep )
		s_lowered = STEP_LOWERS_CONTENT;
	putLit( PANEL_LEFT + 2, RULE_Y, PANEL_RIGHT - 2, RULE_Y + 2, UIStyle::FRAME );
	if( s_campaign || s_order.empty() )
		return;
	std::vector< Int > score( s_order.size(), 0 );
	Int total = 0;
	for( size_t t = 0; t < s_order.size(); t++ )
	{
		for( size_t m = 0; m < s_order[ t ].members.size(); m++ )
			score[ t ] += max( s_players[ s_order[ t ].members[ m ] ].stats[ COL_SCORE ], 0 );
		total += score[ t ];
	}
	const Real x0 = PANEL_LEFT + 2, x1 = PANEL_RIGHT - 2;
	if( s_order.size() == 2 )
	{
		// two teams pull from their ends, a white tick at the middle
		const Real split = total > 0 ? x0 + ( x1 - x0 ) * score[ 0 ] / total : ( x0 + x1 ) * 0.5f;
		putLit( x0, SHARE_TOP, split, SHARE_BOTTOM, teamInk( 0 ) );
		putLit( split, SHARE_TOP, x1, SHARE_BOTTOM, teamInk( 1 ) );
		putFill( ( x0 + x1 ) * 0.5f, SHARE_TOP - 4, ( x0 + x1 ) * 0.5f + 1, SHARE_BOTTOM + 4, UIStyle::INK );
		return;
	}
	Real at = x0;
	for( size_t t = 0; t < s_order.size(); t++ )
	{
		const Real width = total > 0 ? ( x1 - x0 ) * score[ t ] / total : ( x1 - x0 ) / s_order.size();
		if( width >= 1.0f )
			putLit( at, SHARE_TOP, at + width - 1.0f, SHARE_BOTTOM, UIStyle::readable( teamInk( (Int)t ) ) );
		at += width;
	}
}

//-------------------------------------------------------------------------------------------------
// The Summary
//-------------------------------------------------------------------------------------------------
/// a column's figure as the table writes it
static UnicodeString figureText( Int col, Int value )
{
	return col == COL_EARNED || col == COL_SPENT ? moneyText( value ) : UIStyle::grouped( value );
}

/// how far a figure has run up to its value
static Real figuresShare( void )
{
	return s_isStep ? EndSteps_figuresAt( s_stepSeconds ) : 1.0f;
}

static Int runningFigure( Int value )
{
	return (Int)( (double)value * figuresShare() );
}

/// what has been laid so far, for a row to move what it lays after it
struct LaidCounts
{
	size_t texts, badges, marks, lines, rules, lit, rows;
};

static LaidCounts laidCounts( void )
{
	const LaidCounts laid = { s_texts.size(), s_badges.size(), s_marks.size(), s_lines.size(), s_rules.size(), s_lit.size(), s_rows.size() };
	return laid;
}

static void moveAcross( IRegion2D &box, Int across )
{
	box.lo.x += across;
	box.hi.x += across;
}

static Int alphaOf( Color color )
{
	UnsignedByte red, green, blue, alpha;
	GameGetColorComponents( color, &red, &green, &blue, &alpha );
	return alpha;
}

static void fade( Color &color, Real shown )
{
	color = UIStyle::withAlpha( color, REAL_TO_INT( alphaOf( color ) * shown ) );
}

/// a row on its way into the step's Summary: everything laid since `from` stands aside of its place and faint
static void bringRow( const LaidCounts &from, const EndRowMoment &now, Bool isRight )
{
	static const Real ASIDE = 260.0f, STANDS_FROM = 0.5f;
	const Int across = REAL_TO_INT( ll( ASIDE ) * now.aside ) * ( isRight ? 1 : -1 );
	for( size_t each = from.texts; each < s_texts.size(); each++ )
	{
		s_texts[ each ].x += across;
		fade( s_texts[ each ].color, now.shown );
	}
	for( size_t each = from.marks; each < s_marks.size(); each++ )
	{
		GraphMark &mark = s_marks[ each ];
		moveAcross( mark.box, across );
		fade( mark.fill, now.shown );
		fade( mark.edge, now.shown );
		mark.alpha = REAL_TO_INT( mark.alpha * now.shown );
	}
	for( size_t each = from.lines; each < s_lines.size(); each++ )
	{
		fade( s_lines[ each ].color, now.shown );
		for( size_t point = 0; point < s_lines[ each ].points.size(); point++ )
			s_lines[ each ].points[ point ].x += across;
	}
	for( size_t each = from.rules; each < s_rules.size(); each++ )
	{
		moveAcross( s_rules[ each ].line, across );
		fade( s_rules[ each ].color, now.shown );
	}
	for( size_t each = from.lit; each < s_lit.size(); each++ )
	{
		moveAcross( s_lit[ each ].box, across );
		fade( s_lit[ each ].color, now.shown );
	}
	for( size_t each = from.rows; each < s_rows.size(); each++ )
		moveAcross( s_rows[ each ].box, across );
	for( size_t each = from.badges; each < s_badges.size(); each++ )
		s_badges[ each ].x += across;
	// a badge and a row's ground have no alpha of their own
	if( now.shown < STANDS_FROM )
	{
		s_badges.resize( from.badges );
		s_rows.resize( from.rows );
	}
}

/// a row's moment in the step; on the finished page it stands
static EndRowMoment rowMoment( Int row, Bool isRight )
{
	const EndRowMoment stands = { 0.0f, 1.0f, 1.0f };
	return s_isStep ? EndSteps_rowAt( s_stepSeconds, row, isRight, (Int)s_players.size() > UNCROWDED_MOST ) : stands;
}

/** The columns of a wing ending at right, as wide as the heads and the figures of the whole table, so both
	* wings stand alike.  Every digit is one width, so a column's greatest value is its widest. */
static GraphColumns columnsFor( const EndScreen::SummaryPlan &plan, Real right, Bool dense, Real scoreLeft = 0.0f )
{
	const Bool summed = plan.totals || plan.kind == EndScreen::ROWS_BANDED;
	GraphColumns cols;
	cols.dense = dense;
	EndScreen::SummaryNeeds needs;
	for( Int col = 0; col < COL_COUNT; col++ )
	{
		Int most = 0, mostSum = 0;
		for( size_t t = 0; t < s_order.size(); t++ )
		{
			Int sum = 0;
			for( size_t m = 0; m < s_order[ t ].members.size(); m++ )
			{
				const Int value = s_players[ s_order[ t ].members[ m ] ].stats[ col ];
				most = max( most, value );
				sum += value;
			}
			mostSum = max( mostSum, sum );
		}
		Int widest = measure( figureText( col, most ), dense ? s_fSub : s_fBody );
		if( summed )
			widest = max( widest, measure( figureText( col, mostSum ), plan.totals ? s_fBody : s_fSub ) );
		needs.figure[ col ] = REAL_TO_INT_CEIL( bw( widest ) );
		needs.head[ col ] = theColumnLabels[ col ] ? REAL_TO_INT_CEIL( bw( measure( UIStyle::capitals( fetchText( theColumnLabels[ col ] ) ), s_fCaps ) ) ) : 0;
	}
	EndScreen::summaryColumns( (Int)right, dense, (Int)scoreLeft, needs, cols.left, cols.right );
	return cols;
}

/** A figure column's head as columnHeads draws it, its right edge at the column's right + 1, fitted as the
	* capitals it is drawn in: back to the column at its left (the score's, across a group) less
	* HEAD_GAP, so two heads never touch.  Fitted in mixed case, 1280x720 read "LOSTDESTROYED". */
static UnicodeString columnHead( const GraphColumns &cols, Int col )
{
	const Int leftEdge = col > 0 ? cols.right[ col - 1 ] : cols.left[ col ] - 9;
	return UIStyle::fitCapitals( theColumnLabels[ col ], s_fCaps, max( ll( (Real)( cols.right[ col ] - leftEdge - HEAD_GAP ) ), 1 ) );
}

/** The column heads in a band from y: a group's word over a hairline over its columns, each column's
	* word right over its figures, SCORE alone green with its caret, the sorted column. */
static void columnHeads( const GraphColumns &cols, Real y )
{
	for( Int group = 0; group < GROUP_COUNT; group++ )
	{
		Int first = COL_COUNT, last = 0;
		for( Int col = 0; col < COL_COUNT; col++ )
		{
			if( theColumnGroup[ col ] == group )
			{
				first = min( first, col );
				last = max( last, col );
			}
		}
		if( first == COL_COUNT )
			continue;
		const Int room = ll( (Real)( cols.right[ last ] - cols.left[ first ] ) );
		// the score's group alone is one column under its own green word
		if( group == theColumnGroup[ COL_SCORE ] )
		{
			const UnicodeString label = UIStyle::capitals( UIStyle::fitKey( theGroupLabels[ group ], s_fCaps, room ) );
			const Int width = putTracked( label, s_fCaps, cols.right[ first ], y + 28.0f, UIStyle::ACTIVE, 1.0f, 2 );
			addCaret( lx( cols.right[ first ] ) - width - ll( 6.0f ), ly( y + 28.0f ) );
			continue;
		}
		const UnicodeString label = UIStyle::capitals( UIStyle::fitKey( theGroupLabels[ group ], s_fCaps, room ) );
		putTracked( label, s_fCaps, ( cols.left[ first ] + cols.right[ last ] ) * 0.5f, y + 8.0f, UIStyle::INK, 1.0f, 1 );
		putRule( cols.left[ first ], y + 18.0f, cols.right[ last ], y + 18.0f, UIStyle::withAlpha( UIStyle::FRAME, 200 ) );
		for( Int col = first; col <= last; col++ )
		{
			if( theColumnLabels[ col ] == NULL )
				continue;
			putText( columnHead( cols, col ), s_fCaps, cols.right[ col ] + 1.0f, y + 29.0f, UIStyle::MUTED, 2 );
		}
	}
}

/// the row a column's best stands in, or -1 where two rows share it; with two players a best only
/// repeats who won, and money spent is no achievement, so neither is marked
static void columnBests( Int bestRow[ COL_COUNT ] )
{
	for( Int col = 0; col < COL_COUNT; col++ )
	{
		bestRow[ col ] = -1;
		if( s_players.size() < 3 || col == COL_SPENT || s_campaign )
			continue;
		Int best = 0;
		for( size_t each = 0; each < s_players.size(); each++ )
		{
			const Int value = s_players[ each ].stats[ col ];
			const Bool better = theColumnMostIsBest[ col ] ? value > best : value < best;
			if( each == 0 || better )
			{
				best = value;
				bestRow[ col ] = (Int)each;
			}
			else if( value == best )
				bestRow[ col ] = -1;
		}
	}
}

/** A row's figures, their middle at middle: the score in lead with a bar under it showing its share of
	* the match's best (bar < 0 for none), the rest in body.  best[ col ] lights a column's best in cyan
	* with a cyan bar under it. */
static void figures( const GraphColumns &cols, const Int values[ COL_COUNT ], const Bool best[ COL_COUNT ], Real middle,
	GameFont *lead, GameFont *body, Color ink, Real bar, Color barColor )
{
	for( Int col = 0; col < COL_COUNT; col++ )
	{
		GameFont *font = col == COL_SCORE ? lead : body;
		const Bool isLit = best[ col ] && ( !s_isStep || EndSteps_bestAt( s_stepSeconds, col ) > 0.0f );
		const Color color = isLit ? UIStyle::EDGE_LIT : ink;
		const UnicodeString text = figureText( col, values[ col ] );
		// a figure stands centred under its head, not at the head's right edge where a "3" reads as the next
		// column's ("4" 14 px right of BUILT's middle on the desktop); the score keeps its edge over its bar
		Int rightPx = lx( cols.right[ col ] );
		if( col != COL_SCORE && theColumnLabels[ col ] != NULL )
			rightPx = ScoreScreen_centredRight( lx( cols.right[ col ] + 1.0f ), measure( columnHead( cols, col ), s_fCaps ), measure( text, font ) );
		const Int width = addText( figureText( col, runningFigure( values[ col ] ) ), font, rightPx, ly( middle ), color, 2 );
		const Int under = ly( middle ) + font->height / 2 + 1;
		if( isLit )
			addFill( rightPx - width, under, width, max( ll( 2.0f ), 1 ), UIStyle::EDGE_LIT );
		if( col == COL_SCORE && bar >= 0.0f )
		{
			const Int left = lx( cols.left[ col ] );
			const Int full = lx( cols.right[ col ] ) - left;
			addFill( left, under + 1, max( (Int)( full * min( bar, 1.0f ) * figuresShare() ), 1 ), max( ll( 3.0f ), 2 ), isLit ? UIStyle::EDGE_LIT : barColor );
		}
	}
}

/// a player's stripe, a light keyline beside it when his colour is dark
static void playerStripe( Real x0, Real y0, Real x1, Real y1, Color color )
{
	putFill( x0, y0, x1, y1, color );
	if( tooDark( color ) )
		putFill( x0 - 1.0f, y0, x0, y1, LIGHT_KEY );
}

static Int bestScore( void )
{
	Int top = 1;
	for( size_t each = 0; each < s_players.size(); each++ )
		top = max( top, s_players[ each ].stats[ COL_SCORE ] );
	return top;
}

/** A two-team (or one-team) head from y: the team's lit bar, TEAM n and its verdict, its score at 40,
	* the column heads and the lit rule under them. */
static void teamHead( Int t, Real x0, Real x1, Real y, const GraphColumns &cols )
{
	const ScoreTeam &team = s_order[ t ];
	Bool winner = FALSE, disconnected = TRUE;
	UnsignedInt fell = 0;
	Int score = 0;
	for( size_t m = 0; m < team.members.size(); m++ )
	{
		const GraphPlayer &player = s_players[ team.members[ m ] ];
		winner = winner || player.winner;
		disconnected = disconnected && player.disconnected;
		fell = max( fell, player.fell );
		score += player.stats[ COL_SCORE ];
	}
	if( !s_campaign )
	{
		putLit( x0, y + 8.0f, x0 + 4.0f, y + 44.0f, teamInk( t ) );
		UnicodeString name;
		name.format( fetchText( "GUI:LoadTeam" ), s_teamNumber[ t ] );
		const Int nameWidth = putTracked( UIStyle::capitals( name ), s_fTeam, x0 + 16.0f, y + 26.0f, UIStyle::INK, 2.4f );
		UnicodeString verdict;
		Color color;
		if( verdictFor( winner, disconnected, fell, verdict, color ) )
			putTracked( UIStyle::capitals( verdict ), s_fCaps, x0 + 32.0f + bw( nameWidth ), y + 27.0f, color, 1.4f );
		putText( UIStyle::grouped( runningFigure( score ) ), s_fFigure, x1 - 8.0f, y + 26.0f, UIStyle::INK, 2 );
	}
	columnHeads( cols, y + 52.0f );
	putLit( x0, y + 92.0f, x1, y + 93.0f, UIStyle::FRAME );
}

/// a wing of several teams or places: its places beside the column heads, the lit rule under them
static void wingHead( Int first, Int last, Real x0, Real x1, Real y, const GraphColumns &cols )
{
	UnicodeString label;
	if( first == last )
		label.format( u"%s %d", UIStyle::capitals( fetchText( "GUI:ScorePlace" ) ).str(), first );
	else
		label.format( fetchText( "GUI:ScorePlaces" ), first, last );
	putTracked( UIStyle::capitals( label ), s_fBodyBold, x0 + 16.0f, y + 17.0f, UIStyle::INK, 2.0f );
	columnHeads( cols, y );
	putLit( x0, y + 40.0f, x1, y + 41.0f, UIStyle::FRAME );
}

/** A card's army chart: the player's army value over the match as a line on one scale with every other
	* card, with its minute labels when tall enough.  drawn is the part of the line that has come. */
static void cardChart( const GraphPlayer &player, Real x0, Real y0, Real x1, Real y1, Int top, Color color, Real drawn )
{
	const Int count = shownSamples();
	if( count < 2 || player.index < 0 || !s_history.wasSampled( player.index ) )
		return;
	const Bool axis = y1 - y0 >= 120.0f;
	const Real plotBottom = axis ? y1 - 18.0f : y1;
	const UnsignedInt end = historyEnd();
	const std::vector< Int > values = chartValues( CHART_ARMY_VALUE, player );
	putRule( x0, plotBottom, x1, plotBottom, UIStyle::GRID );
	GraphLine graph = newLine( -1, color );
	graph.cross = player.fell != SCORE_STILL_STANDING && drawn >= 1.0f;
	const Int last = REAL_TO_INT( lastSampleOf( player ) * drawn );
	for( Int sample = 0; sample <= last; sample++ )
		addPoint( graph, lx( x0 + ( x1 - x0 ) * (Real)s_history.getSampleFrame( sample ) / end ),
			ly( plotBottom - ( plotBottom - y0 ) * (Real)values[ sample ] / max( top, 1 ) ) );
	s_lines.push_back( graph );
	if( !axis )
		return;
	const Int minutes = end / ( 60 * LOGICFRAMES_PER_SECOND ) <= 30 ? 5 : 10;
	for( UnsignedInt frame = 0; frame <= end; frame += minutes * 60 * LOGICFRAMES_PER_SECOND )
	{
		const Real x = x0 + ( x1 - x0 ) * (Real)frame / end;
		putRule( x, plotBottom, x, plotBottom + 4.0f, UIStyle::withAlpha( UIStyle::INK, 60 ) );
		putText( clockText( frame ), s_fSmall, x, y1 - 7.0f, UIStyle::MUTED, frame == 0 ? 0 : ( x > x1 - 30.0f ? 2 : 1 ) );
	}
}

/// the MVP's ribbon with its middle at a board point
static void hangRibbon( Real x, Real middle, Real wide )
{
	static const Real TALL = 0.5f;
	s_ribbon.lo.x = lx( x - wide / 2 );
	s_ribbon.lo.y = ly( middle - wide * TALL / 2 );
	s_ribbon.hi.x = lx( x + wide / 2 );
	s_ribbon.hi.y = ly( middle + wide * TALL / 2 );
}

/// one to four a team: the army's picture, the name and the general, the army chart, the figures
static void cardRow( const GraphPlayer &player, Int row, Real x0, Real y0, Real x1, Real y1, const GraphColumns &cols,
	const Int bestRow[ COL_COUNT ], Int topScore, Int topArmy, Color teamColor, Real chartDrawn )
{
	putRow( x0, y0, x1, y1, player.local, FALSE );
	const Real h = y1 - y0;
	const Real pic = (Real)EndScreen::cardPicture( (Int)h );
	const Real pt = h - pic < 60.0f ? y0 + ( h - pic ) * 0.5f : y0 + 10.0f;
	const Real px0 = x0 + 12.0f;
	putFill( px0, pt, px0 + pic, pt + pic, UIStyle::CARD );
	putImage( player.portrait ? player.portrait : player.icon, px0, pt, px0 + pic, pt + pic );
	putFill( px0, pt + pic - 4.0f, px0 + pic, pt + pic, player.color );
	if( tooDark( player.color ) )
		putFill( px0, pt + pic - 5.0f, px0 + pic, pt + pic - 4.0f, LIGHT_KEY );
	if( row == s_mvp )
		hangRibbon( px0 + pic * 0.5f, pt + pic - 6.0f, pic * 1.3f );

	const Real tx = px0 + pic + 18.0f;
	const Real ny = y0 + 8.0f;
	GameFont *nameFont = h > 200.0f ? s_fNameTall : s_fName;
	Real right = x1 - 8.0f;
	if( player.index >= 0 )
	{
		UnicodeString peak;
		peak.format( fetchText( "GUI:GraphPeak" ), moneyText( armyPeak( player ) ).str() );
		right -= bw( putText( peak, s_fSub, right, ny + 19.0f, UIStyle::MUTED, 2 ) ) + 12.0f;
		right -= bw( putTracked( UIStyle::capitals( fetchText( "GUI:HudStatArmy" ) ), s_fCaps, right, ny + 20.0f, UIStyle::MUTED, 1.2f, 2 ) ) + 16.0f;
	}
	const Int nameRoom = ll( min( 320.0f, right - tx ) );
	const Int badges = badgeRoom( player, nameFont, nameRoom );
	const Int nameWidth = putName( player.name, nameFont, tx, ny + 17.0f, nameInk( player ), nameRoom - badges );
	if( badges > 0 )
		addBadges( player, nameFont, lx( tx ) + nameWidth, ly( ny + 17.0f ) );
	const Real sideLeft = tx + bw( nameWidth + badges ) + 12.0f;
	if( right - sideLeft > 40.0f )
		putText( player.disconnected ? fittedLabel( fetchText( "GUI:SummaryDisconnected" ), s_fSub, ll( right - sideLeft ) ) : fittedLabel( player.side, s_fSub, ll( right - sideLeft ) ),
			s_fSub, sideLeft, ny + 19.0f, UIStyle::MUTED );

	const Real chartTop = ny + 42.0f, chartBottom = y1 - 54.0f;
	if( chartBottom - chartTop >= 24.0f )
		cardChart( player, tx, chartTop, x1 - 8.0f, chartBottom, topArmy, player.local ? UIStyle::GOLD : UIStyle::readable( teamColor ), chartDrawn );

	Bool best[ COL_COUNT ];
	for( Int col = 0; col < COL_COUNT; col++ )
		best[ col ] = bestRow[ col ] == row;
	figures( cols, player.stats, best, y1 - 31.0f, h > 200.0f ? s_fNameTall : s_fName, s_fBody, UIStyle::INK,
		(Real)player.stats[ COL_SCORE ] / topScore, UIStyle::readable( teamColor ) );
}

/** Five a team and more, and every place: [place], stripe, name, general, the figures.  A winner's
	* place is green with a green edge light; the local player's gold, larger. */
static void lineRow( const GraphPlayer &player, Int row, Real x0, Real y0, Real x1, Real y1, const GraphColumns &cols,
	const Int bestRow[ COL_COUNT ], Int topScore, Int place, Bool winner, Bool zebra, Color teamColor )
{
	putRow( x0, y0, x1, y1, player.local, zebra );
	const Real middle = ( y0 + y1 ) * 0.5f;
	Real lead = 0.0f;
	if( place > 0 )
	{
		lead = 40.0f;
		if( winner && !player.local )
			putLit( x0, y0, x0 + 3.0f, y1, UIStyle::ACTIVE );
		UnicodeString number;
		number.format( u"%d", place );
		putText( number, player.local ? boardFont( UIStyle::MENU_TEXT_ROW_FIGURE, TRUE ) : s_fBodyBold, x0 + lead - 2.0f, middle,
			player.local ? UIStyle::GOLD : winner ? UIStyle::ACTIVE : UIStyle::MUTED, 2 );
	}
	playerStripe( x0 + lead + 8.0f, y0 + 7.0f, x0 + lead + 12.0f, y1 - 7.0f, player.color );
	Real nameLeft = x0 + lead + 22.0f;
	Bool best[ COL_COUNT ];
	for( Int col = 0; col < COL_COUNT; col++ )
		best[ col ] = bestRow[ col ] == row;
	const Real ribbon = row == s_mvp ? min( 2.0f * ( y1 - y0 ), 72.0f ) : 0.0f;
	const Real right = cols.left[ COL_SCORE ] - 6.0f - ( ribbon > 0.0f ? ribbon + 4.0f : 0.0f );
	// a name longer than its column takes the army's room, down to all of it
	static const Real NAME_GAP = 8.0f, NAME_COLUMN = 150.0f, NAME_COLUMN_WIDE = 320.0f;
	const Bool isAcross = x1 - x0 > EndScreen::WING_LEFT_X1 - EndScreen::WING_LEFT_X0;
	const Real column = x0 + ( isAcross ? NAME_COLUMN_WIDE : NAME_COLUMN ) + lead * 0.5f - NAME_GAP;
	const Int nameMost = ll( right - nameLeft );
	const Int nameRoom = max( ll( column - nameLeft ), homeNamePieces( player.name, s_fBody, nameMost ).width );
	const Int badges = badgeRoom( player, s_fBody, nameRoom );
	const Int nameWidth = putName( player.name, s_fBody, nameLeft, middle, nameInk( player ), nameRoom - badges );
	if( badges > 0 )
		addBadges( player, s_fBody, lx( nameLeft ) + nameWidth, ly( middle ) );
	const Real ax = max( column, nameLeft + bw( nameWidth + badges ) ) + NAME_GAP, sideRoom = right - ax;
	if( ribbon > 0.0f )
	{
		hangRibbon( right + 4.0f + ribbon * 0.5f, middle, ribbon );
		GraphMark frame = newMark( lx( x0 ), ly( y0 ), lx( x1 ) - lx( x0 ), ly( y1 ) - ly( y0 ), 0, MVP_GOLD );
		frame.edgeWidth = 2.0f;
		s_marks.push_back( frame );
	}
	static const Real LEAST_SIDE = 48.0f;			// less holds a letter or two of it
	if( sideRoom >= LEAST_SIDE )
	{
		if( player.disconnected )
			putText( fittedLabel( UIStyle::capitals( fetchText( "GUI:SummaryDisconnected" ) ), s_fCaps, ll( sideRoom ) ), s_fCaps, ax, middle, UIStyle::MUTED );
		else
			putText( fittedLabel( player.side, s_fSmall, ll( sideRoom ) ), s_fSmall, ax, middle, UIStyle::MUTED );
	}
	figures( cols, player.stats, best, middle, s_fLead, cols.dense ? s_fSub : s_fBody, UIStyle::INK, (Real)player.stats[ COL_SCORE ] / topScore,
		UIStyle::readable( teamColor ) );
}

/// a team of two or more inside a wing of several: its lit colour, its place, TEAM n, VICTORY, its sums
static void bandRow( Int t, Real x0, Real y0, Real x1, Real y1, const GraphColumns &cols )
{
	const ScoreTeam &team = s_order[ t ];
	const Real middle = ( y0 + y1 ) * 0.5f;
	Bool winner = FALSE, disconnected = TRUE;
	UnsignedInt fell = 0;
	Int sums[ COL_COUNT ] = { 0 };
	for( size_t m = 0; m < team.members.size(); m++ )
	{
		const GraphPlayer &player = s_players[ team.members[ m ] ];
		winner = winner || player.winner;
		disconnected = disconnected && player.disconnected;
		fell = max( fell, player.fell );
		for( Int col = 0; col < COL_COUNT; col++ )
			sums[ col ] += player.stats[ col ];
	}
	putFill( x0, y0, x1, y1, UIStyle::withAlpha( UIStyle::INK, 10 ) );
	putLit( x0, y0 + 3.0f, x0 + 4.0f, y1 - 3.0f, teamInk( t ) );
	UnicodeString place;
	place.format( u"%d", t + 1 );
	putText( place, s_fBodyBold, x0 + 36.0f, middle, winner ? UIStyle::ACTIVE : UIStyle::MUTED, 2 );
	UnicodeString name;
	name.format( fetchText( "GUI:LoadTeam" ), s_teamNumber[ t ] );
	const Int nameWidth = putTracked( UIStyle::capitals( name ), s_fBand, x0 + 46.0f, middle, UIStyle::INK, 1.8f );
	UnicodeString verdict;
	Color color;
	if( verdictFor( winner, disconnected, fell, verdict, color ) && ( winner || s_apocalypse ) )
		putTracked( UIStyle::capitals( verdict ), s_fCaps, x0 + 56.0f + bw( nameWidth ), middle, color, 1.4f );
	const Bool none[ COL_COUNT ] = { FALSE };
	figures( cols, sums, none, middle, s_fBody, s_fSub, UIStyle::MUTED, -1.0f, 0 );
}

/// two teams of more than one: the TOTAL line under a team
static void totalsRow( Int t, Real x0, Real x1, Real y, const GraphColumns &cols )
{
	const ScoreTeam &team = s_order[ t ];
	Int sums[ COL_COUNT ] = { 0 };
	for( size_t m = 0; m < team.members.size(); m++ )
		for( Int col = 0; col < COL_COUNT; col++ )
			sums[ col ] += s_players[ team.members[ m ] ].stats[ col ];
	putRule( x0, y, x1, y, UIStyle::withAlpha( UIStyle::FRAME, 140 ) );
	putTracked( UIStyle::capitals( fetchText( "GUI:ScoreTotal" ) ), s_fCaps, x0 + 16.0f, y + 18.0f, UIStyle::MUTED, 1.2f );
	const Bool none[ COL_COUNT ] = { FALSE };
	figures( cols, sums, none, y + 18.0f, s_fBody, s_fBody, UIStyle::MUTED, -1.0f, 0 );
}

/// what stands out of a match: the most enemy value destroyed, the top earner, the biggest army at its peak and
/// the first superweapon built
enum HighlightKind
{
	HIGHLIGHT_DESTROYED,
	HIGHLIGHT_EARNED,
	HIGHLIGHT_ARMY,
	HIGHLIGHT_SUPERWEAPON,
	HIGHLIGHT_COUNT
};

static const char *const theHighlightLabels[ HIGHLIGHT_COUNT ] =
{
	"GUI:ScoreHighlightDestroyed", "GUI:ScoreHighlightEarned", "GUI:ScoreHighlightArmy", "GUI:ScoreHighlightSuperweapon"
};

struct Highlight
{
	const GraphPlayer *player;		///< NULL where nobody has one
	Int value;
};

/// one of the three that are measured
static Int measuredHighlight( const GraphPlayer &player, Int kind )
{
	if( player.index < 0 || shownSamples() < 1 || !s_history.wasSampled( player.index ) )
		return 0;
	if( kind == HIGHLIGHT_DESTROYED )
		return s_history.getValue( shownSamples() - 1, player.index, MATCH_SERIES_VALUE_DESTROYED );
	return kind == HIGHLIGHT_EARNED ? player.stats[ COL_EARNED ] : armyPeak( player );
}

static std::vector< Highlight > matchHighlights( void )
{
	const Highlight none = { NULL, 0 };
	std::vector< Highlight > best( HIGHLIGHT_COUNT, none );
	for( size_t each = 0; each < s_players.size(); each++ )
	{
		for( Int kind = 0; kind < HIGHLIGHT_SUPERWEAPON; kind++ )
		{
			const Int value = measuredHighlight( s_players[ each ], kind );
			if( value > best[ kind ].value )
			{
				best[ kind ].value = value;
				best[ kind ].player = &s_players[ each ];
			}
		}
	}
	const std::vector< MatchEvent > &events = s_history.getEvents();
	for( size_t each = 0; each < events.size() && best[ HIGHLIGHT_SUPERWEAPON ].player == NULL; each++ )
	{
		if( events[ each ].type == MATCH_EVENT_SUPERWEAPON_BUILT && events[ each ].frame <= historyEnd() )
		{
			best[ HIGHLIGHT_SUPERWEAPON ].player = playerFor( events[ each ].player );
			best[ HIGHLIGHT_SUPERWEAPON ].value = (Int)events[ each ].frame;
		}
	}
	return best;
}

static UnicodeString highlightText( Int kind, Int value )
{
	static const char *const measured[ HIGHLIGHT_SUPERWEAPON ] =
	{
		"GUI:ScoreHighlightDestroyedValue", "GUI:ScoreHighlightEarnedValue", "GUI:ScoreHighlightArmyValue"
	};
	if( kind == HIGHLIGHT_SUPERWEAPON )
		return clockText( (UnsignedInt)value );
	UnicodeString text;
	text.format( fetchText( measured[ kind ] ), moneyText( value ).str() );
	return text;
}

/** The highlights, each left out where nobody has one.  The line foot lays them in a row, the wide foot
	* two by two with what they measured larger. */
static void layoutHighlights( Bool wide, Real x0, Real x1, Real y0, Real y1 )
{
	if( s_campaign || s_history.getSampleCount() == 0 )
		return;
	const std::vector< Highlight > best = matchHighlights();
	Int shown = 0;
	for( Int kind = 0; kind < HIGHLIGHT_COUNT; kind++ )
	{
		if( best[ kind ].player == NULL )
			continue;
		const GraphPlayer &holder = *best[ kind ].player;
		const UnicodeString value = highlightText( kind, best[ kind ].value );
		if( wide )
		{
			const Real cw = ( x1 - x0 ) * 0.5f, ch = ( y1 - y0 ) * 0.5f;
			const Real cx = x0 + ( shown % 2 ) * cw, cy = y0 + ( shown / 2 ) * ch;
			if( shown % 2 )
				putRule( cx - 14.0f, cy + 10.0f, cx - 14.0f, cy + ch - 10.0f, UIStyle::withAlpha( UIStyle::FRAME, 90 ) );
			if( shown >= 2 )
				putRule( x0, cy, x1, cy, UIStyle::withAlpha( UIStyle::FRAME, 90 ) );
			const Int room = ll( cw - 34.0f );
			putText( fittedLabel( fetchText( theHighlightLabels[ kind ] ), s_fHighlight, room ), s_fHighlight, cx + 10.0f, cy + 24.0f, UIStyle::MUTED );
			putName( holder.name, s_fHighlightBig, cx + 10.0f, cy + 54.0f, nameInk( holder ), room );
			putText( fittedLabel( value, s_fBody, room ), s_fBody, cx + 10.0f, cy + 86.0f, UIStyle::INK );
		}
		else
		{
			const Real cw = ( x1 - x0 ) / 4.0f;
			const Real cx = x0 + shown * cw;
			const Int room = ll( cw - 16.0f );
			putText( fittedLabel( fetchText( theHighlightLabels[ kind ] ), s_fHighlight, room ), s_fHighlight, cx, y0 + 22.0f, UIStyle::MUTED );
			putName( holder.name, s_fFacts, cx, y0 + 52.0f, nameInk( holder ), room );
			putText( fittedLabel( value, s_fSub, room ), s_fSub, cx, y0 + 82.0f, UIStyle::MUTED );
		}
		shown++;
	}
}

/** The map in a square at x, y: its own shape inside the square, every start the match used on it.
	* Up to MAP_RINGS_MOST players a numbered ring each, the local player's in gold; past it a dot in the
	* team's colour, the local player's ringed in gold. */
static void layoutMap( Real x, Real y, Real size )
{
	const MapMetaData *map = TheMapCache->findMap( TheGlobalData->m_mapName );
	s_mapShown = TRUE;
	Int mapWidth = ll( size ), mapHeight = ll( size );
	const Bool hasExtent = map && map->m_extent.width() > 0.0f && map->m_extent.height() > 0.0f;
	if( s_mapImage && ( s_mapIsPainting || hasExtent ) )
	{
		const Real aspect = s_mapIsPainting ? (Real)s_mapImage->getImageWidth() / s_mapImage->getImageHeight()
			: map->m_extent.width() / map->m_extent.height();
		if( aspect >= 1.0f )
			mapHeight = max( REAL_TO_INT( mapWidth / aspect ), 1 );
		else
			mapWidth = max( REAL_TO_INT( mapHeight * aspect ), 1 );
	}
	s_mapBox.lo.x = lx( x ) + ( ll( size ) - mapWidth ) / 2;
	s_mapBox.lo.y = ly( y ) + ( ll( size ) - mapHeight ) / 2;
	s_mapBox.hi.x = s_mapBox.lo.x + mapWidth;
	s_mapBox.hi.y = s_mapBox.lo.y + mapHeight;
	s_mapDrawn = s_mapBox;
	if( map == NULL || s_mapImage == NULL || s_mapIsPainting || !map->m_isMultiplayer || TheGameInfo == NULL )
		return;
	const Bool rings = (Int)s_players.size() <= MAP_RINGS_MOST;
	for( Int start = 0; start < map->m_numPlayers; start++ )
	{
		AsciiString waypoint;
		waypoint.format( "Player_%d_Start", start + 1 );
		WaypointMap::const_iterator it = map->m_waypoints.find( waypoint );
		if( it == map->m_waypoints.end() )
			continue;
		const Real across = ( it->second.x - map->m_extent.lo.x ) / map->m_extent.width();
		const Real down = 1.0f - ( it->second.y - map->m_extent.lo.y ) / map->m_extent.height();
		for( size_t each = 0; each < s_players.size(); each++ )
		{
			const GraphPlayer &player = s_players[ each ];
			const GameSlot *slot = player.slot >= 0 ? TheGameInfo->getConstSlot( player.slot ) : NULL;
			if( slot == NULL || slot->getStartPos() != start )
				continue;
			GraphSpot spot;
			spot.pos.x = s_mapDrawn.lo.x + REAL_TO_INT( across * ( s_mapDrawn.hi.x - s_mapDrawn.lo.x ) );
			spot.pos.y = s_mapDrawn.lo.y + REAL_TO_INT( down * ( s_mapDrawn.hi.y - s_mapDrawn.lo.y ) );
			// a ring wears the player's colour; past the rings a dot wears his team's
			spot.color = player.color;
			if( !rings && !s_freeForAll )
			{
				for( size_t t = 0; t < s_order.size(); t++ )
					if( s_order[ t ].team == player.team )
						spot.color = teamInk( (Int)t );
			}
			spot.number = NULL;
			if( rings )
			{
				AsciiString seat;
				seat.format( "NUMBER:%d", player.slot + 1 );
				spot.number = newText( TheGameText->fetch( seat ), s_fCaps );
			}
			spot.dimmed = s_anyWinner && !player.winner;
			spot.local = player.local;
			s_spots.push_back( spot );
		}
	}
}

/** The Summary's foot from top: the map with its name and format and the best-in-column key, the
	* middle (highlights, the chat or the rating card), and the chat key on the key row. */
static void layoutFoot( Int foot )
{
	using namespace EndScreen;
	const Real top = footTop( foot );
	putRule( INSET_LEFT, top, INSET_RIGHT, top, UIStyle::withAlpha( UIStyle::FRAME, 110 ) );
	const Real y = top + FOOT_PAD, y1 = FOOT_BOTTOM;
	const Real map = (Real)footMap( foot );
	layoutMap( INSET_LEFT, y, map );
	const Real mx = INSET_LEFT + map + 16.0f;
	const Bool wide = foot == FOOT_WIDE;
	const Real middleLeft = (Real)footMiddleLeft( foot );
	const Int room = ll( middleLeft - 16.0f - mx );
	putText( fittedLabel( s_mapName, wide ? s_fFacts : s_fBody, room ), wide ? s_fFacts : s_fBody, mx, y + ( wide ? 16.0f : 12.0f ), UIStyle::INK );
	putText( fittedLabel( s_format, s_fSmall, room ), s_fSmall, mx, y + ( wide ? 44.0f : 38.0f ), UIStyle::MUTED );
	if( !s_campaign && s_players.size() >= 3 )
	{
		putFill( mx, y1 - 15.0f, mx + 20.0f, y1 - 12.0f, UIStyle::EDGE_LIT );
		putText( fittedLabel( fetchText( "GUI:ScoreBestInColumn" ), s_fSmall, room - ll( 28.0f ) ), s_fSmall, mx + 28.0f, y1 - 13.0f, UIStyle::MUTED );
	}

	const Real middleRight = (Real)footMiddleRight( s_keys + ( s_chatAvailable ? 1 : 0 ), s_hasXpStrip );
	s_xpStripArea[ 0 ] = XP_STRIP_LEFT;
	s_xpStripArea[ 1 ] = (Real)xpStripTop( foot );
	s_xpStripArea[ 2 ] = INSET_RIGHT;
	s_xpStripArea[ 3 ] = (Real)xpStripBottom( foot );
	s_footArea[ 0 ] = middleLeft;
	s_footArea[ 1 ] = y;
	s_footArea[ 2 ] = middleRight;
	s_footArea[ 3 ] = y1;
	if( s_foot == FOOT_HIGHLIGHTS )
		layoutHighlights( wide, middleLeft, middleRight, y, y1 );
}

/** The chat key at the key row's next place left of ScoreScreen.cpp's keys; on every page, since the
	* chat lives on the Summary's foot. */
static void layoutChatKey( void )
{
	if( !s_chatAvailable )
		return;
	Int x0, x1;
	const Int top = EndScreen::KEYS_TOP, bottom = EndScreen::KEYS_BOTTOM;
	EndScreen::keyRect( s_keys, x0, x1, s_keys + 1 );
	GameFont *font = boardFont( UIStyle::MENU_TEXT_KEY, TRUE );
	addHit( HIT_CHAT, 0, s_tab == TAB_SUMMARY && s_foot == FOOT_CHAT,
		fittedLabel( UIStyle::capitals( fetchText( "GUI:ScoreChat" ) ), font, ll( (Real)( x1 - x0 - 16 ) ) ), font, lx( x0 ), ly( top ), ll( x1 - x0 ),
		ll( bottom - top ) );
}

static void layoutSummary( void )
{
	using namespace EndScreen;
	if( s_order.empty() )
		return;
	std::vector< Int > sizes;
	for( size_t t = 0; t < s_order.size(); t++ )
		sizes.push_back( (Int)s_order[ t ].members.size() );
	SummaryPlan plan = summaryPlan( sizes, s_freeForAll, s_isStep );
	if( s_campaign && plan.totals )
	{
		// a mission's rows are the player, his allies and the enemy: no total sums them
		plan.totals = FALSE;
		plan.rowHeight = min( plan.rowHeight + TOTALS / max( sizes[ 0 ], 1 ), plan.kind == ROWS_LINE ? LINE_ROW_MAX : 10000 );
	}

	Int bestRow[ COL_COUNT ];
	columnBests( bestRow );
	const Int topScore = bestScore();
	Int topArmy = 1;
	for( size_t each = 0; each < s_players.size(); each++ )
		topArmy = max( topArmy, armyPeak( s_players[ each ] ) );
	const Real wingX0[ 2 ] = { plan.single ? (Real)INSET_LEFT : (Real)WING_LEFT_X0, (Real)WING_RIGHT_X0 };
	const Real wingX1[ 2 ] = { plan.single ? (Real)INSET_RIGHT : (Real)WING_LEFT_X1, (Real)WING_RIGHT_X1 };

	if( plan.kind == ROWS_CARD || plan.kind == ROWS_LINE )
	{
		for( size_t t = 0; t < s_order.size(); t++ )
		{
			const ScoreTeam &team = s_order[ t ];
			const Real x0 = wingX0[ plan.wing[ t ] ], x1 = wingX1[ plan.wing[ t ] ];
			const Bool dense = (Int)team.members.size() >= DENSE_FROM;
			const Real pic = (Real)cardPicture( plan.rowHeight );
			const GraphColumns cols = plan.kind == ROWS_CARD ? columnsFor( plan, x1, FALSE, x0 + 12.0f + pic + 18.0f ) : columnsFor( plan, x1, dense );
			teamHead( (Int)t, x0, x1, CONTENT_TOP, cols );
			Real y = CONTENT_TOP + TEAM_HEAD;
			for( size_t m = 0; m < team.members.size(); m++ )
			{
				const Int row = team.members[ m ];
				const LaidCounts before = laidCounts();
				const EndRowMoment now = rowMoment( (Int)m, plan.wing[ t ] == 1 );
				if( plan.kind == ROWS_CARD )
					cardRow( s_players[ row ], row, x0, y, x1, y + plan.rowHeight, cols, bestRow, topScore, topArmy, teamInk( (Int)t ), now.chart );
				else
					lineRow( s_players[ row ], row, x0, y, x1, y + plan.rowHeight, cols, bestRow, topScore, 0, FALSE, ( m % 2 ) == 1, teamInk( (Int)t ) );
				bringRow( before, now, plan.wing[ t ] == 1 );
				y += plan.rowHeight;
			}
			if( plan.totals )
				totalsRow( (Int)t, x0, x1, y + 2.0f, cols );
		}
	}
	else
	{
		// several teams or a free for all: the wings read down the left, then the right
		Int place = 0;
		for( Int w = 0; w < 2; w++ )
		{
			const Real x0 = wingX0[ w ], x1 = wingX1[ w ];
			const GraphColumns cols = plan.single ? columnsFor( plan, x1, FALSE, x0 + ONE_WING_SCORE_LEFT ) : columnsFor( plan, x1, TRUE );
			Int first = 0, last = 0;
			for( size_t t = 0; t < s_order.size(); t++ )
			{
				if( plan.wing[ t ] != w )
					continue;
				const Int from = plan.kind == ROWS_PLACES ? place + 1 : (Int)t + 1;
				if( first == 0 )
					first = from;
				last = plan.kind == ROWS_PLACES ? place + (Int)s_order[ t ].members.size() : (Int)t + 1;
				if( plan.kind == ROWS_PLACES )
					place += (Int)s_order[ t ].members.size();
			}
			if( first == 0 )
				continue;
			wingHead( first, last, x0, x1, CONTENT_TOP, cols );
			Real y = CONTENT_TOP + WING_HEAD;
			Int shown = first, laidRows = 0;
			for( size_t t = 0; t < s_order.size(); t++ )
			{
				if( plan.wing[ t ] != w )
					continue;
				const ScoreTeam &team = s_order[ t ];
				const Bool band = plan.kind == ROWS_BANDED && bandedHasBand( (Int)team.members.size() );
				if( band )
				{
					const LaidCounts before = laidCounts();
					bandRow( (Int)t, x0, y, x1, y + plan.bandHeight - 2.0f, cols );
					bringRow( before, rowMoment( laidRows++, w == 1 ), w == 1 );
					y += plan.bandHeight;
				}
				for( size_t m = 0; m < team.members.size(); m++ )
				{
					const Int row = team.members[ m ];
					const GraphPlayer &player = s_players[ row ];
					// a free for all's place and a lone team's own: his team's place in the standings
					const Int rowPlace = band ? 0 : plan.kind == ROWS_PLACES ? shown : (Int)t + 1;
					const LaidCounts before = laidCounts();
					lineRow( player, row, x0, y, x1, y + plan.rowHeight, cols, bestRow, topScore, rowPlace, player.winner,
						plan.kind == ROWS_PLACES && ( shown % 2 ) == 0, teamInk( (Int)t ) );
					bringRow( before, rowMoment( laidRows++, w == 1 ), w == 1 );
					y += plan.rowHeight;
					shown++;
				}
			}
		}
	}
	if( !s_isStep )
		layoutFoot( plan.foot );
}

//-------------------------------------------------------------------------------------------------
// Graphs
//-------------------------------------------------------------------------------------------------
/// a legend team's head: its bar, its name, and its members' sum at the end, or on LEAD both series' sums under it
static void legendHead( Int chart, Int t, Int left, Int right, Int top, Int height )
{
	const Int pad = max( ll( 12.0f ), 4 );
	const Int middle = top + height / 2;
	GraphLit bar;
	bar.box.lo.x = left;
	bar.box.lo.y = top + height / 4;
	bar.box.hi.x = left + max( ll( 4.0f ), 2 );
	bar.box.hi.y = top + height * 3 / 4;
	bar.color = teamInk( t );
	s_lit.push_back( bar );
	const Int textLeft = left + ll( 16.0f );
	addText( fittedLabel( teamLabel( t ), s_fCaps, ( right - left ) / 2 ), s_fCaps, textLeft, middle, UIStyle::INK );
	const Int last = shownSamples() - 1;
	if( s_view != VIEW_LEAD )
	{
		addText( UIStyle::grouped( teamValues( chart, t )[ last ] ), s_fLead, right - pad, middle, UIStyle::MUTED, 2 );
		return;
	}
	const Int pitch = ll( (Real)EndScreen::LEGEND_FIGURE );
	for( Int each = 0; each < ARRAY_SIZE( theLeadCharts ); each++ )
	{
		const Int line = top + height + pitch * each + pitch / 2;
		const Int width = addText( UIStyle::grouped( teamValues( theLeadCharts[ each ], t )[ last ] ), boardFont( UIStyle::MENU_TEXT_ROW_FIGURE, TRUE ), right - pad, line,
			UIStyle::INK, 2 );
		addText( fittedLabel( fetchText( theChartLabels[ theLeadCharts[ each ] ] ), s_fBody, right - pad * 2 - width - textLeft ), s_fBody, textLeft, line, UIStyle::MUTED );
	}
}

/// a legend player's row: his general's face, his name, and his value at the end over his peak
static void legendRow( Int chart, const GraphPlayer &player, Int left, Int right, Int top, Int height )
{
	const Bool hidden = s_hidden[ player.index ];
	const Bool fallen = player.fell != SCORE_STILL_STANDING && !s_apocalypse;
	GraphRow row;
	row.box.lo.x = left;
	row.box.lo.y = top;
	row.box.hi.x = right;
	row.box.hi.y = top + height;
	row.local = player.local;
	row.zebra = FALSE;
	row.hovers = FALSE;		// the legend's hover is its picked look, drawn with the hits
	s_rows.push_back( row );
	GraphHit hit;
	hit.kind = HIT_LEGEND;
	hit.value = player.index;
	hit.open = !hidden;
	hit.label = NULL;
	hit.box = row.box;
	s_hits.push_back( hit );

	const Int pad = max( ll( 12.0f ), 4 );
	const Int inset = max( ll( 4.0f ), 2 );
	const Int face = height - inset * 2;
	const Int stripe = max( ll( 5.0f ), 2 );
	Int x = left + ll( 8.0f );
	addFill( x, top + inset, stripe, face, hidden ? UIStyle::withAlpha( player.nameColor, 70 ) : player.nameColor );
	x += stripe;
	if( face >= ll( LEGEND_FACE_LEAST ) )
	{
		addPortrait( player, x, top + inset, face, face, hidden || fallen );
		x += face;
	}
	x += pad;

	const Bool large = height >= ll( LEGEND_LARGE_FROM );
	GameFont *nameFont = large ? boardFont( 20, TRUE ) : s_fBody;
	const Bool twoLines = height >= nameFont->height + s_fSmall->height + ll( 8.0f );
	const Int middle = top + height / 2;
	const Int topLine = twoLines ? middle - s_fSmall->height / 2 - ll( 3.0f ) : middle;
	const std::vector< Int > values = chartValues( chart, player );
	const Int last = lastSampleOf( player );
	const Int valueWidth = addText( UIStyle::grouped( values[ last ] ), large ? boardFont( UIStyle::MENU_TEXT_ROW_FIGURE, TRUE ) : s_fBodyBold, right - pad, topLine,
		hidden ? UIStyle::MUTED : UIStyle::INK, 2 );
	const Int nameRoom = right - pad * 2 - valueWidth - x;
	const Int badges = badgeRoom( player, nameFont, nameRoom );
	const Int nameWidth = addName( player.name, nameFont, x, topLine, hidden ? UIStyle::MUTED : nameInk( player ), nameRoom - badges );
	if( badges > 0 )
		addBadges( player, nameFont, x + nameWidth, topLine );
	const UnicodeString defeated = UIStyle::capitals( fetchText( "GUI:SummaryDefeated" ) );
	if( fallen && nameWidth + badges + pad + measure( defeated, s_fCaps ) <= nameRoom )
		addText( defeated, s_fCaps, x + nameWidth + badges + pad, topLine, THEIRS );
	if( !twoLines )
		return;
	UnicodeString peak;
	peak.format( fetchText( "GUI:GraphPeak" ), UIStyle::grouped( *std::max_element( values.begin(), values.begin() + last + 1 ) ).str() );
	const Int under = middle + nameFont->height / 2 + ll( 3.0f );
	const Int peakWidth = addText( fittedLabel( peak, s_fSmall, ( right - x ) / 2 ), s_fSmall, right - pad, under, UIStyle::MUTED, 2 );
	addText( fittedLabel( player.side, s_fSmall, right - pad * 2 - peakWidth - x ), s_fSmall, x, under, UIStyle::MUTED );
}

/** The legend right of the plot, as tall as it: a band a team and a row a player; hover a row to pick his
	* line out, click it to hide it.  Two columns past sixteen players. */
static void layoutLegend( Int chart, Real left, Int columns )
{
	using namespace EndScreen;
	const std::vector< const GraphPlayer * > players = chartedPlayers();
	const Real columnWidth = ( (Real)INSET_RIGHT - left - ( columns - 1 ) * 20.0f ) / columns;
	const Int perColumn = ( (Int)players.size() + columns - 1 ) / columns;
	const Int figures = s_view == VIEW_LEAD ? ll( (Real)LEGEND_FIGURE ) * ARRAY_SIZE( theLeadCharts ) + ll( 8.0f ) : 0;
	for( Int c = 0; c < columns; c++ )
	{
		const Int from = c * perColumn, to = min( (Int)players.size(), from + perColumn );
		Int heads = 0, lastTeam = -1;
		for( Int each = from; each < to; each++ )
		{
			if( s_banded && players[ each ]->team != lastTeam )
				heads++;
			lastTeam = players[ each ]->team;
		}
		const Int top = ly( (Real)PLOT_TOP );
		const ScoreRowFit fit = ScoreScreen_fitRows( to - from, heads, ly( (Real)PLOT_BOTTOM ) - top - heads * figures, ll( (Real)LEGEND_ROW_MOST ), ll( (Real)LEGEND_HEAD ),
			max( ll( 22.0f ), s_fBody->height + 2 ), max( ll( 22.0f ), s_fCaps->height + 4 ) );
		const Int r0 = lx( left + c * ( columnWidth + 20.0f ) ), r1 = r0 + ll( columnWidth );
		Int y = top;
		lastTeam = -1;
		for( Int each = from; each < to; each++ )
		{
			const GraphPlayer &player = *players[ each ];
			if( s_banded && player.team != lastTeam )
			{
				legendHead( chart, teamRow( player ), r0, r1, y, fit.headPitch );
				y += fit.headPitch + figures;
			}
			lastTeam = player.team;
			legendRow( chart, player, r0, r1, y, fit.cardPitch - max( ll( 4.0f ), 2 ) );
			y += fit.cardPitch;
		}
	}
}

/// the foot's key: which of LEAD's lines is which, and the two pictures that are no cameo
static void layoutGraphKey( void )
{
	const Int middle = ly( ( EndScreen::KEYS_TOP + EndScreen::KEYS_BOTTOM ) * 0.5f );
	const Int gap = ll( 10.0f ), between = ll( 32.0f );
	Int x = lx( (Real)EndScreen::INSET_LEFT );
	if( s_view == VIEW_LEAD )
	{
		// the army value's line whole, the income's in dashes
		const Int line = ll( 40.0f ), dash = ll( 9.0f ), thick = max( ll( 3.0f ), 2 );
		addFill( x, middle - thick / 2, line, thick, UIStyle::INK );
		x += line + gap;
		x += addText( fetchText( theChartLabels[ CHART_ARMY_VALUE ] ), s_fBody, x, middle, UIStyle::INK ) + between;
		for( Int each = 0; each < 3; each++ )
			addFill( x + ( line - dash ) * each / 2, middle - thick / 2, dash, thick, UIStyle::INK );
		x += line + gap;
		x += addText( fetchText( theChartLabels[ CHART_INCOME ] ), s_fBody, x, middle, UIStyle::INK ) + between;
	}
	const Int mark = ll( 18.0f );
	addStar( x, middle - mark / 2, mark );
	x += mark + gap;
	x += addText( fetchText( theEventLabels[ MATCH_EVENT_RANK ] ), s_fBody, x, middle, UIStyle::INK ) + between;
	addCross( x, middle - mark / 2, mark, mark );
	x += mark + gap;
	addText( fetchText( theEventLabels[ MATCH_EVENT_DEFEATED ] ), s_fBody, x, middle, UIStyle::INK );
}

static void layoutGraphs( void )
{
	using namespace EndScreen;
	// how the chart is drawn at the row's right end, LEAD only where two teams met; the series as chips from its left
	const Int chipPad = ll( 16.0f );
	GameFont *font = tabFont();
	const Int chipTop = ly( CONTENT_TOP ), chipHeight = ll( CHIP_HEIGHT );
	Int viewsLeft = lx( INSET_RIGHT );
	for( Int view = chartedTeams().size() == 2 ? VIEW_LEAD : VIEW_SHARE; view >= 0; view-- )
	{
		const UnicodeString label = UIStyle::capitals( fetchText( theViewLabels[ view ] ) );
		const Int width = measure( label, font ) + chipPad * 2;
		addHit( HIT_VIEW, view, view == s_view, label, font, viewsLeft - width, chipTop, width, chipHeight );
		viewsLeft -= width + ll( 8.0f );
	}

	const Int room = viewsLeft - ll( 16.0f ) - lx( INSET_LEFT );
	Int whole = 0;
	for( Int chart = 0; chart < CHART_COUNT; chart++ )
		whole += measure( UIStyle::capitals( fetchText( theChartLabels[ chart ] ) ), font ) + chipPad * 2 + ll( 8.0f );
	// short of room every chip takes an even share, its words shortened by the language's rule
	const Int widest = whole > room ? room / CHART_COUNT - chipPad * 2 - ll( 8.0f ) : 100000;
	Int x = lx( INSET_LEFT );
	for( Int chart = 0; chart < CHART_COUNT; chart++ )
	{
		const UnicodeString label = UIStyle::capitals( UIStyle::fitKey( theChartLabels[ chart ], font, widest ) );
		x = addHit( HIT_CHART, chart, chart == s_chart && s_view != VIEW_LEAD, label, font, x, chipTop, measure( label, font ) + chipPad * 2, chipHeight ) + ll( 8.0f );
	}
	putRule( INSET_LEFT, PAGE_FOOT_RULE, INSET_RIGHT, PAGE_FOOT_RULE, UIStyle::withAlpha( UIStyle::FRAME, 110 ) );

	if( shownSamples() == 0 )
	{
		putText( fetchText( "GUI:GraphNoData" ), s_fBody, (Real)INSET_LEFT, (Real)( PLOT_TOP + EVENTS_DROP ), UIStyle::MUTED );
		return;
	}
	const Int charted = (Int)chartedPlayers().size();
	const Int legend = legendLeft( charted );
	layoutChart( legend );
	layoutLegend( s_view == VIEW_LEAD ? CHART_ARMY_VALUE : s_chart, (Real)legend, charted > 16 ? 2 : 1 );
	layoutGraphKey();
}

//-------------------------------------------------------------------------------------------------
// Build order
//-------------------------------------------------------------------------------------------------
struct ShownBuild
{
	UnsignedInt frame;
	const BuiltThing *thing;
};

/// what a player's track shows: every structure and the first of each unit, or the first of each structure too
static std::vector< ShownBuild > shownBuilds( const GraphPlayer &player )
{
	std::vector< ShownBuild > shown;
	std::vector< const BuiltThing * > seen;
	const std::vector< MatchBuild > &builds = s_history.getBuilds( player.index );
	for( size_t each = 0; each < builds.size(); each++ )
	{
		if( builds[ each ].thing == NULL )
			continue;
		const BuiltThing *thing = &builtThing( builds[ each ].thing );
		if( s_firstsOnly[ BUILD_TOGETHER ] || !thing->kinds.test( KINDOF_STRUCTURE ) )
		{
			if( std::find( seen.begin(), seen.end(), thing ) != seen.end() )
				continue;
			seen.push_back( thing );
		}
		// a picture says what was built; something with none says nothing, and gets left out
		if( thing->image == NULL )
			continue;
		ShownBuild build;
		build.frame = builds[ each ].frame;
		build.thing = thing;
		shown.push_back( build );
	}
	return shown;
}

/// a dashed upright line in the panel's pixels
static void addDashes( Int x, Int y0, Int y1, Color color )
{
	const Int dash = max( ll( 4.0f ), 2 );
	for( Int y = y0; y < y1; y += dash * 2 )
		addFill( x, y, 1, min( dash, y1 - y ), color );
}

/// two cyan slashes across the axis at x, the fold's and the opening's mark
static void addSlashes( Int x, Int middle )
{
	const Int rise = max( ll( 6.0f ), 3 ), gap = max( ll( 3.0f ), 2 );
	addRule( x - gap - rise / 2, middle + rise, x - gap + rise / 2, middle - rise, UIStyle::EDGE_LIT, 1.5f );
	addRule( x + gap - rise / 2, middle + rise, x + gap + rise / 2, middle - rise, UIStyle::EDGE_LIT, 1.5f );
}

/** One wing of the build order: a name block and a track a player, under a time axis of its own that
	* folds where nobody in the wing built. */
static void layoutBuildWing( const std::vector< const GraphPlayer * > &players, Real x0, Real x1, Bool tight,
	Real top = (Real)EndScreen::TRACKS_TOP, Real bottom = (Real)EndScreen::TRACKS_BOTTOM )
{
	using namespace EndScreen;
	if( players.empty() )
		return;
	const Int count = (Int)players.size();
	const Real block = tight ? (Real)NAME_BLOCK_TIGHT : (Real)NAME_BLOCK;
	const Int left = lx( x0 + block + 12.0f ), right = lx( x1 );
	const Int tracksTop = ly( top );
	Int heads = 0, lastTeam = -1;
	for( Int each = 0; each < count; each++ )
	{
		if( s_banded && players[ each ]->team != lastTeam )
			heads++;
		lastTeam = players[ each ]->team;
	}
	const Int available = ly( bottom ) - tracksTop;
	const Int roomy = available / max( count, 2 );
	const ScoreRowFit fit = ScoreScreen_fitRows( count, heads, available, min( roomy, ll( 160.0f ) ), ll( 28.0f ),
		max( ll( 30.0f ), s_fBody->height + 6 ), max( ll( 22.0f ), s_fCaps->height + 4 ) );
	const Int rowHeight = fit.cardPitch;
	const Int tracksBottom = tracksTop + fit.used;

	// the axis: every build shown keeps its room, the quiet stretches between fold
	std::vector< std::vector< ShownBuild > > builds( count );
	std::vector< UnsignedInt > frames;
	UnsignedInt lastBuild = 0;
	for( Int each = 0; each < count; each++ )
	{
		builds[ each ] = shownBuilds( *players[ each ] );
		for( size_t b = 0; b < builds[ each ].size(); b++ )
		{
			frames.push_back( builds[ each ][ b ].frame );
			lastBuild = max( lastBuild, builds[ each ][ b ].frame );
		}
	}
	const UnsignedInt fps = LOGICFRAMES_PER_SECOND;
	const UnsignedInt end = buildAxisEnd( lastBuild, fps, 30 );
	const Bool crowded = count >= 16;
	const std::vector< AxisStretch > axis = foldAxis( frames, end, ( crowded ? 12 : 20 ) * fps, ( crowded ? 24 : 40 ) * fps, ll( (Real)FOLD_PX ), left,
		right - left );
	const Int labelMiddle = tracksTop - s_fSmall->height / 2 - ll( 4.0f );

	// the opening lit faintly to 5:00, its end marked by two slashes and a dashed cyan line
	if( end > OPENING_FRAMES && axisKeeps( axis, OPENING_FRAMES ) )
	{
		const Int x5 = REAL_TO_INT( axisX( axis, OPENING_FRAMES ) );
		addFill( left, tracksTop, x5 - left, tracksBottom - tracksTop, UIStyle::withAlpha( UIStyle::INK, 6 ) );
		addSlashes( x5, labelMiddle + s_fSmall->height );
		addDashes( x5, tracksTop, tracksBottom, UIStyle::withAlpha( UIStyle::EDGE_LIT, 140 ) );
	}
	// ticks on every minute inside a stretch, labelled where 60 px apart; a stretch after a fold starts on
	// a white label, so the jump is read; the last tick says where the axis ends
	const UnsignedInt minute = 60 * fps;
	Int lastLabel = -1000000;
	const Int labelGap = ll( 60.0f );
	const Int endX = REAL_TO_INT( axisX( axis, end ) );
	// a fold's label runs right from its line and the end's runs left from its own
	const Int endGap = max( labelGap, measure( clockText( end ), s_fCaps ) * 2 + ll( 12.0f ) );
	for( size_t s = 0; s < axis.size(); s++ )
	{
		if( s > 0 )
		{
			// the fold: a dark band down the tracks between dashed cyan edges, two slashes on the axis
			const Int f0 = REAL_TO_INT( axis[ s - 1 ].x1 ), f1 = REAL_TO_INT( axis[ s ].x0 );
			addFill( f0, tracksTop, f1 - f0, tracksBottom - tracksTop, GameMakeColor( 0, 0, 0, 90 ) );
			addDashes( f0, tracksTop, tracksBottom, UIStyle::EDGE_LIT );
			addDashes( f1, tracksTop, tracksBottom, UIStyle::EDGE_LIT );
			addSlashes( ( f0 + f1 ) / 2, labelMiddle + s_fSmall->height );
			if( f1 - lastLabel >= labelGap && endX - f1 >= endGap )
			{
				addText( clockText( axis[ s ].from ), s_fCaps, f1, labelMiddle, UIStyle::INK, 0 );
				lastLabel = f1;
			}
		}
		for( UnsignedInt frame = ( axis[ s ].from + minute - 1 ) / minute * minute; frame <= axis[ s ].to; frame += minute )
		{
			const Int x = REAL_TO_INT( axisX( axis, frame ) );
			addRule( x, tracksTop, x, tracksBottom, UIStyle::GRID );
			if( frame == end || x - lastLabel < labelGap || endX - x < labelGap )
				continue;
			addText( clockText( frame ), s_fSmall, x, labelMiddle, UIStyle::MUTED, frame == 0 ? 0 : 1 );
			lastLabel = x;
		}
	}
	addText( clockText( end ), s_fCaps, endX, labelMiddle, UIStyle::INK, 2 );

	// the pictures at 1.36:1, up to 64 tall in up to five lanes, fewer where they would shrink too far
	const Int inner = rowHeight - ll( 8.0f );
	const Int lanes = max( 1, min( (Int)BUILD_LANES_MOST, inner / ( max( ll( 24.0f ), 12 ) + 3 ) ) );
	const Int icon = max( 8, min( ll( (Real)BUILD_PICTURE_MOST ), inner / lanes - 3 ) );
	const Int iconWidth = icon * 136 / 100;
	const Int stripe = max( ll( 4.0f ), 2 );
	const Int pad = max( ll( 8.0f ), 4 );
	const Int nameLeft = lx( x0 ) + pad + stripe + pad;
	const Int nameRoom = lx( x0 + block ) - nameLeft;
	Int y = tracksTop;
	lastTeam = -1;
	for( Int each = 0; each < count; each++ )
	{
		const GraphPlayer &player = *players[ each ];
		size_t t = 0;
		while( t < s_order.size() && s_order[ t ].team != player.team )
			t++;
		if( s_banded && player.team != lastTeam && t < s_order.size() )
		{
			const Int middle = y + fit.headPitch / 2;
			GraphLit bar;
			bar.box.lo.x = lx( x0 );
			bar.box.lo.y = y + fit.headPitch / 4;
			bar.box.hi.x = lx( x0 ) + stripe;
			bar.box.hi.y = y + fit.headPitch * 3 / 4;
			bar.color = teamInk( (Int)t );
			s_lit.push_back( bar );
			UnicodeString name;
			name.format( fetchText( "GUI:LoadTeam" ), s_teamNumber[ t ] );
			addText( fittedLabel( UIStyle::capitals( name ), s_fCaps, nameRoom ), s_fCaps, nameLeft, middle, UIStyle::INK );
			y += fit.headPitch;
		}
		lastTeam = player.team;

		const Int cardHeight = rowHeight - 4;
		const Int middle = y + cardHeight / 2;
		GraphRow row;
		row.box.lo.x = lx( x0 );
		row.box.lo.y = y;
		row.box.hi.x = right;
		row.box.hi.y = y + cardHeight;
		row.local = player.local;
		row.zebra = FALSE;
		row.hovers = TRUE;
		s_rows.push_back( row );
		addFill( lx( x0 ) + pad, y + ll( 6.0f ), stripe, cardHeight - 2 * ll( 6.0f ), player.color );
		const Bool tall = cardHeight >= ll( 140.0f );
		const Bool twoLines = cardHeight >= s_fBody->height + s_fSmall->height + ll( 6.0f );
		const Int nameMiddle = tall ? y + ll( 22.0f ) : twoLines ? middle - s_fSmall->height / 2 - 1 : middle;
		const Int badges = badgeRoom( player, s_fBody, nameRoom );
		const Int nameWidth = addName( player.name, s_fBody, nameLeft, nameMiddle, nameInk( player ), nameRoom - badges );
		if( badges > 0 )
			addBadges( player, s_fBody, nameLeft + nameWidth, nameMiddle );
		if( twoLines )
			addText( fittedLabel( player.side, s_fSmall, nameRoom ), s_fSmall, nameLeft, nameMiddle + s_fBody->height / 2 + s_fSmall->height / 2 + 2,
				UIStyle::MUTED );
		if( tall )
		{
			// what he built: units and structures, the figures large
			const Int units = player.stats[ COL_UNITS_BUILT ], structures = player.stats[ COL_BUILDINGS_BUILT ];
			const Int figureMiddle = y + cardHeight - ll( 40.0f );
			const Int unitsWidth = addText( UIStyle::grouped( units ), s_fName, nameLeft, figureMiddle, UIStyle::INK );
			addText( UIStyle::capitals( fetchText( "GUI:BuildOrderUnit" ) ), s_fCaps, nameLeft, figureMiddle + ll( 22.0f ), UIStyle::MUTED );
			const Int second = nameLeft + max( unitsWidth, measure( UIStyle::capitals( fetchText( "GUI:BuildOrderUnit" ) ), s_fCaps ) ) + ll( 24.0f );
			addText( UIStyle::grouped( structures ), s_fName, second, figureMiddle, UIStyle::INK );
			addText( UIStyle::capitals( fetchText( "GUI:BuildOrderStructure" ) ), s_fCaps, second, figureMiddle + ll( 22.0f ), UIStyle::MUTED );
		}
		addRule( left, y + cardHeight, right, y + cardHeight, UIStyle::GRID );

		// each at its true time: the first lane clear there, else over the lane that ends soonest
		std::vector< Int > laneRight( lanes, -iconWidth * 4 );
		const Int lanesTop = y + ( cardHeight - lanes * ( icon + 3 ) ) / 2;
		for( size_t b = 0; b < builds[ each ].size(); b++ )
		{
			const ShownBuild &build = builds[ each ][ b ];
			const Int centre = REAL_TO_INT( axisX( axis, build.frame ) );
			const Int x = max( left, min( centre - iconWidth / 2, right - iconWidth ) );
			const Int lane = buildLane( laneRight, x, iconWidth, 3 );
			const Bool structure = build.thing->kinds.test( KINDOF_STRUCTURE );
			GraphMark mark = newMark( x, lanesTop + lane * ( icon + 3 ), iconWidth, icon, UIStyle::CARD,
				structure ? UIStyle::MUTED : player.local ? UIStyle::GOLD : player.nameColor );
			mark.edgeWidth = structure ? 1.0f : 2.0f;
			mark.image = build.thing->image;
			UnicodeString tip;
			tip.format( u"%s  %s", clockText( build.frame ).str(), build.thing->name.str() );
			addTip( mark, tip, UIStyle::INK );
			s_marks.push_back( mark );
		}
		y += rowHeight;
	}
}

/** What a picture by the minute stands for.  Two things that look and read alike are one kind: a GLA
	* technical is three templates by the gun it drew, and a player built one thing. */
struct BuildKind
{
	const Image *image;					///< NULL where the data has none, as a mod's can: its name stands in the picture's place
	UnicodeString name;
	Bool isUpgrade;
};

static const Int NO_KIND = -1;

/// the kind of that look and name, added where new; NO_KIND for a thing with neither
static Int kindOf( std::vector< BuildKind > &kinds, const Image *image, const UnicodeString &name, Bool isUpgrade )
{
	if( image == NULL && name.isEmpty() )
		return NO_KIND;
	for( size_t each = 0; each < kinds.size(); each++ )
	{
		if( kinds[ each ].image == image && kinds[ each ].name == name )
			return (Int)each;
	}
	BuildKind kind;
	kind.image = image;
	kind.name = name;
	kind.isUpgrade = isUpgrade;
	kinds.push_back( kind );
	return (Int)kinds.size() - 1;
}

/// everything a player made after the match began, in made, and the kinds it numbers
static std::vector< BuildKind > playerBuilds( const GraphPlayer &player, std::vector< EndScreen::BuildMade > &made )
{
	std::vector< BuildKind > kinds;
	const std::vector< MatchBuild > &builds = s_history.getBuilds( player.index );
	for( size_t each = 0; each < builds.size(); each++ )
	{
		const MatchBuild &build = builds[ each ];
		if( build.frame <= STARTING_FRAME )
			continue;
		EndScreen::BuildMade entry;
		entry.frame = build.frame;
		entry.kind = NO_KIND;
		if( build.thing )
		{
			const BuiltThing &thing = builtThing( build.thing );
			entry.kind = kindOf( kinds, thing.image, thing.name, FALSE );
		}
		else
		{
			// one a map.ini added is gone with its map, and one no player is meant to see (what a general's
			// power hangs on a building, say) has no name
			const UpgradeTemplate *upgrade = TheUpgradeCenter->findUpgradeByKey( build.upgrade );
			if( upgrade && !upgrade->getDisplayNameLabel().isEmpty() )
			{
				Bool isNamed = FALSE;		// fetch reads a mod's own strings, which UIStyle::hasText does not
				const UnicodeString name = TheGameText->fetch( upgrade->getDisplayNameLabel(), &isNamed );
				if( isNamed )
					entry.kind = kindOf( kinds, upgradeImage( upgrade ), withoutHotkey( name ), TRUE );
			}
		}
		if( entry.kind != NO_KIND )
			made.push_back( entry );
	}
	return kinds;
}

/// the players each side of the minutes picks from: the Summary's wings, or the two halves of one team
static void buildSides( std::vector< const GraphPlayer * > sides[ EndScreen::BUILDERS ] )
{
	std::vector< Int > sizes;
	for( size_t t = 0; t < s_order.size(); t++ )
		sizes.push_back( (Int)s_order[ t ].members.size() );
	const EndScreen::SummaryPlan plan = EndScreen::summaryPlan( sizes, s_freeForAll );
	const std::vector< const GraphPlayer * > players = chartedPlayers();
	for( size_t each = 0; each < players.size(); each++ )
		sides[ plan.wing[ teamRow( *players[ each ] ) ] ].push_back( players[ each ] );
	if( sides[ 0 ].empty() )
		sides[ 0 ].swap( sides[ 1 ] );
	if( sides[ 1 ].empty() && sides[ 0 ].size() > 1 )
	{
		const size_t half = ( sides[ 0 ].size() + 1 ) / 2;
		sides[ 1 ].assign( sides[ 0 ].begin() + half, sides[ 0 ].end() );
		sides[ 0 ].resize( half );
	}
}

/// whose order a side shows: the player picked, else the one at this machine, else the side's best score
static const GraphPlayer *shownBuilder( const std::vector< const GraphPlayer * > &players, Int picked )
{
	const GraphPlayer *shown = players[ 0 ];
	for( size_t each = 0; each < players.size(); each++ )
	{
		const GraphPlayer *player = players[ each ];
		if( player->index == picked )
			return player;
		if( player->local || ( !shown->local && player->stats[ COL_SCORE ] > shown->stats[ COL_SCORE ] ) )
			shown = player;
	}
	return shown;
}

/// the faces of a side's players, a click on one showing his order; returns the board line under them
static Real layoutBuilderStrip( const std::vector< const GraphPlayer * > &players, const GraphPlayer *shown, Int side, Real left, Real top )
{
	using namespace EndScreen;
	const Int cell = builderCell( (Int)players.size() );
	const Bool isNamed = cell >= BUILDER_NAMED;
	const Real face = isNamed ? 48.0f : (Real)min( (Int)BUILDER_FACE, cell - BUILD_TILE_INSET );
	const Real width = isNamed ? (Real)( cell - BUILD_TILE_INSET ) : face;
	const Int stripe = max( ll( 5.0f ), 2 );
	for( Int each = 0; each < (Int)players.size(); each++ )
	{
		const GraphPlayer &player = *players[ each ];
		const Bool isShown = &player == shown;
		const Real x = left + each % BUILDERS_ACROSS * cell;
		const Real y = top + each / BUILDERS_ACROSS * ( face + BUILD_TILE_GAP );
		const Int x0 = lx( x ), y0 = ly( y ), wide = lx( x + width ) - x0, high = ly( y + face ) - y0;
		addFill( x0, y0, wide, high, UIStyle::withAlpha( UIStyle::FRAME, isShown ? 130 : 45 ) );
		addPortrait( player, x0, y0, lx( x + face ) - x0, high, !isShown );
		addFill( x0, y0 + high - stripe, wide, stripe, player.color );
		if( isNamed )
			addName( player.name, s_fBody, lx( x + face + 8.0f ), y0 + ( high - stripe ) / 2, isShown || player.local ? nameInk( player ) : UIStyle::MUTED,
				ll( width - face - 14.0f ) );
		GraphMark outline = newMark( x0, y0, wide, high, 0,
			isShown ? UIStyle::EDGE_LIT : player.local ? UIStyle::GOLD : UIStyle::withAlpha( UIStyle::TAB_EDGE, 150 ) );
		outline.edgeWidth = isShown ? 3.0f : player.local ? 2.0f : 1.0f;
		addTip( outline, player.name, nameInk( player ) );
		s_marks.push_back( outline );
		addHit( HIT_BUILDER, side * MAX_PLAYER_COUNT + player.index, isShown, UnicodeString::TheEmptyString, s_fSmall, x0, y0, wide, high );
	}
	const Int lines = ( (Int)players.size() + BUILDERS_ACROSS - 1 ) / BUILDERS_ACROSS;
	return top + lines * ( face + BUILD_TILE_GAP );
}

/// a player over his pictures: face, name and army, and what he made in figures
static void layoutBuilderHead( const GraphPlayer &player, Int upgrades, Real x0, Real x1, Real y )
{
	using namespace EndScreen;
	const Real foot = y + BUILDER_HEAD;
	putRow( x0, y, x1, foot, player.local, FALSE, FALSE );
	if( !player.local )
		putFill( x0, y, x1, foot, UIStyle::withAlpha( UIStyle::FRAME, 50 ) );
	putFill( x0, y, x0 + 6.0f, foot, player.color );
	const Real faceInset = ( BUILDER_HEAD - BUILDER_FACE ) * 0.5f;
	addPortrait( player, lx( x0 + 14.0f ), ly( y + faceInset ), ll( (Real)BUILDER_FACE ), ll( (Real)BUILDER_FACE ), FALSE );

	GameFont *large = boardFont( 28, TRUE );
	const struct { Int count; const char *label; } figures[] =
	{
		{ upgrades, "GUI:BuildOrderUpgrades" }, { player.stats[ COL_BUILDINGS_BUILT ], "GUI:BuildOrderBuildings" }, { player.stats[ COL_UNITS_BUILT ], "GUI:BuildOrderUnits" }
	};
	Int right = lx( x1 - 12.0f );
	for( Int each = 0; each < ARRAY_SIZE( figures ); each++ )
	{
		right -= addText( UIStyle::capitals( fetchText( figures[ each ].label ) ), tabFont(), right, ly( y + 34.0f ), UIStyle::MUTED, 2 ) + ll( 8.0f );
		right -= addText( UIStyle::grouped( figures[ each ].count ), large, right, ly( y + 32.0f ), UIStyle::INK, 2 ) + ll( 24.0f );
	}

	const Int nameLeft = lx( x0 + 84.0f );
	const Int nameRoom = right - nameLeft;
	const Int badges = badgeRoom( player, large, nameRoom );
	const Int nameWidth = addName( player.name, large, nameLeft, ly( y + 22.0f ), nameInk( player ), nameRoom - badges );
	if( badges > 0 )
		addBadges( player, large, nameLeft + nameWidth, ly( y + 22.0f ) );
	addText( fittedLabel( player.side, s_fBody, nameRoom ), s_fBody, nameLeft, ly( y + 49.0f ), UIStyle::MUTED );
}

static UnicodeString timesText( Int count )
{
	UnicodeString text( SCORE_TIMES );
	text.concat( UIStyle::grouped( count ) );
	return text;
}

/// one picture of a minute: the player's first of its kind bright, a repeat stepped back, the time and the count along its foot
static void addBuildTile( const BuildKind &kind, const EndScreen::BuildTile &tile, UnsignedInt frame, Int x, Int y, Int width, Int height )
{
	const Int inset = 2;		// what drawPanel keeps a picture off its edge
	const Int pad = max( ll( 6.0f ), 3 );
	const Int strip = max( ll( 21.0f ), s_fSub->height );
	const Color ink = tile.isFirst ? UIStyle::INK : UIStyle::MUTED;
	GraphMark mark = newMark( x, y, width, height, UIStyle::CARD, tile.isFirst ? UIStyle::INK : UIStyle::withAlpha( UIStyle::TAB_EDGE, 140 ) );
	mark.edgeWidth = tile.isFirst ? 2.0f : 1.0f;
	mark.image = kind.image;
	mark.covers = TRUE;
	UnicodeString tip;
	tip.format( u"%s  %s", clockText( frame ).str(), kind.name.str() );
	if( tile.count > 1 )
	{
		tip.concat( u"  " );
		tip.concat( timesText( tile.count ) );
	}
	addTip( mark, tip, UIStyle::INK );
	s_marks.push_back( mark );
	if( kind.image == NULL )
	{
		enum { NAME_LINES = 2 };
		std::vector< UnicodeString > lines;
		UIStyle::wrapFitted( kind.name, width - 2 * pad, NAME_LINES, TheGlobalData->m_textLanguage,
			[]( const UnicodeString &words, void *font ) { return measure( words, (GameFont *)font ); }, s_fHighlight, lines );
		const Int lineTop = y + ( height - strip - (Int)lines.size() * s_fHighlight->height ) / 2;
		for( size_t line = 0; line < lines.size(); line++ )
			addText( lines[ line ], s_fHighlight, x + width / 2, lineTop + (Int)line * s_fHighlight->height + s_fHighlight->height / 2, ink, 1 );
	}
	else if( !tile.isFirst )
		addFill( x + inset, y + inset, width - 2 * inset, height - 2 * inset, UIStyle::withAlpha( UIStyle::GROUND, 107 ) );
	addFill( x + inset, y + height - strip, width - 2 * inset, strip - inset, GameMakeColor( 0, 0, 0, 184 ) );
	const Int middle = y + height - strip / 2 - 1;
	addText( clockText( frame ), s_fSub, x + pad, middle, ink );
	if( tile.count > 1 )
		addText( timesText( tile.count ), s_fBand, x + width - pad, middle, UIStyle::INK, 2 );
}

/// the night or the wave a mode had reached by the end of a minute, 0 in a match without them
static Int stageBy( Int minute )
{
	const std::vector< MatchStage > &stages = s_history.getStages();
	Int number = 0;
	for( size_t each = 0; each < stages.size() && stages[ each ].frame < (UnsignedInt)( ( minute + 1 ) * 60 * LOGICFRAMES_PER_SECOND ); each++ )
		number = stages[ each ].number;
	return number;
}

/// the frame a player first had one of a milestone's buildings, a GLA fake left out; 0 for never
static UnsignedInt milestoneFrame( const GraphPlayer &player, KindOfType building )
{
	const std::vector< MatchBuild > &builds = s_history.getBuilds( player.index );
	for( size_t each = 0; each < builds.size(); each++ )
	{
		if( builds[ each ].frame <= STARTING_FRAME || builds[ each ].thing == NULL )
			continue;
		const KindOfMaskType &kinds = builtThing( builds[ each ].thing ).kinds;
		if( kinds.test( building ) && !kinds.test( KINDOF_FS_FAKE ) )
			return builds[ each ].frame;
	}
	return 0;
}

/// the foot: when each of the players shown had his key buildings, the earlier of two in cyan
static void layoutMilestones( const GraphPlayer *const shown[ EndScreen::BUILDERS ], Int sides )
{
	using namespace EndScreen;
	struct Milestone
	{
		const char *label;
		UnsignedInt frame[ BUILDERS ];
	};
	std::vector< Milestone > reached;
	for( Int each = 0; each < ARRAY_SIZE( theMilestones ); each++ )
	{
		Milestone milestone = { theMilestones[ each ].label, { 0, 0 } };
		for( Int side = 0; side < sides; side++ )
			milestone.frame[ side ] = milestoneFrame( *shown[ side ], theMilestones[ each ].building );
		if( milestone.frame[ 0 ] || milestone.frame[ 1 ] )
			reached.push_back( milestone );
	}
	if( reached.empty() )
		return;
	const Real room = (Real)( footMiddleRight( s_keys + ( s_chatAvailable ? 1 : 0 ) ) - INSET_LEFT );
	const Real pitch = min( (Real)MILESTONE_PITCH, room / reached.size() );
	GameFont *timeFont = boardFont( pitch < MILESTONE_PITCH ? 20 : 24, TRUE );
	const Real timeMiddle = KEYS_BOTTOM - 18.0f;
	for( size_t each = 0; each < reached.size(); each++ )
	{
		const Milestone &milestone = reached[ each ];
		const Real x = INSET_LEFT + each * pitch;
		putText( fittedLabel( UIStyle::capitals( fetchText( milestone.label ) ), s_fHighlight, ll( pitch - 12.0f ) ), s_fHighlight, x, KEYS_TOP + 7.0f, UIStyle::MUTED );
		for( Int side = 0; side < sides; side++ )
		{
			const UnsignedInt frame = milestone.frame[ side ], other = milestone.frame[ 1 - side ];
			const Bool isEarlier = sides > 1 && frame && ( other == 0 || frame < other );
			const Real left = x + side * pitch * 0.44f;
			putFill( left, timeMiddle - 12.0f, left + 5.0f, timeMiddle + 12.0f, shown[ side ]->color );
			putText( frame ? clockText( frame ) : UnicodeString( SCORE_NEVER ), timeFont, left + 11.0f, timeMiddle, isEarlier ? UIStyle::EDGE_LIT : UIStyle::INK );
		}
	}
}

/// two players side by side, a row a minute; one player alone takes the whole width
static void layoutBuildMinutes( void )
{
	using namespace EndScreen;
	std::vector< const GraphPlayer * > sides[ BUILDERS ];
	buildSides( sides );
	const Int shownSides = sides[ 1 ].empty() ? 1 : BUILDERS;
	const Real minutesLeft = shownSides == 1 ? (Real)INSET_LEFT : (Real)MINUTES_X0;
	const Real minutesRight = minutesLeft + ( MINUTES_X1 - MINUTES_X0 );
	const Real groundLeft[ BUILDERS ] = { shownSides == 1 ? minutesRight + MINUTES_GAP : (Real)INSET_LEFT, minutesRight + MINUTES_GAP };
	const Real groundRight[ BUILDERS ] = { shownSides == 1 ? (Real)INSET_RIGHT : minutesLeft - MINUTES_GAP, (Real)INSET_RIGHT };

	const Real stripTop = (Real)( CONTENT_TOP + CHIP_HEIGHT + BUILD_CHIPS_GAP );
	Real headTop = stripTop;
	const GraphPlayer *shown[ BUILDERS ] = { NULL, NULL };
	for( Int side = 0; side < shownSides; side++ )
	{
		shown[ side ] = shownBuilder( sides[ side ], s_builder[ side ] );
		if( sides[ side ].size() > 1 )
			headTop = max( headTop, layoutBuilderStrip( sides[ side ], shown[ side ], side, groundLeft[ side ], stripTop ) );
	}
	std::vector< BuildMade > made[ BUILDERS ];
	std::vector< BuildKind > kinds[ BUILDERS ];
	for( Int side = 0; side < shownSides; side++ )
	{
		kinds[ side ] = playerBuilds( *shown[ side ], made[ side ] );
		const Int upgrades = (Int)std::count_if( kinds[ side ].begin(), kinds[ side ].end(), []( const BuildKind &kind ) { return kind.isUpgrade; } );
		layoutBuilderHead( *shown[ side ], upgrades, groundLeft[ side ], groundRight[ side ], headTop );
	}
	layoutMilestones( shown, shownSides );

	const Real rowsTop = headTop + BUILDER_HEAD + 10.0f;
	const Int room = BUILD_ROWS_FOOT - (Int)rowsTop;
	const std::vector< BuildMinute > minutes = buildMinutes( made, 60 * LOGICFRAMES_PER_SECOND, s_firstsOnly[ BUILD_MINUTES ] );
	Int mostAtOnce = 1;
	for( size_t row = 0; row < minutes.size(); row++ )
	{
		for( Int side = 0; side < shownSides; side++ )
		{
			for( size_t each = 0; each < minutes[ row ].side[ side ].size(); each++ )
				mostAtOnce = max( mostAtOnce, minutes[ row ].side[ side ][ each ].count );
		}
	}
	const Real words = bw( measure( clockText( matchEndFrame() ), s_fSub ) + measure( timesText( mostAtOnce ), s_fBand ) );
	const BuildTileFit fit = fitBuildTiles( minutes, (Int)( groundRight[ 0 ] - groundLeft[ 0 ] ), room, REAL_TO_INT( words ) + 14 );
	s_buildScrollMost = buildScrollMost( fit, room );
	s_buildScroll = min( s_buildScroll, s_buildScrollMost );

	const Real rowGap = 3.0f;
	const char *stageLabel = s_aodSurvived >= 0 ? "GUI:ApocalypseHudWave" : "GUI:ApocalypseHudNight";
	const std::vector< BuildRowShown > page = buildPage( fit, s_buildScroll, room );
	Int linesShown = 0;
	Real y = rowsTop;
	for( size_t each = 0; each < page.size(); each++ )
	{
		const BuildRowShown &row = page[ each ];
		const BuildMinute &minute = minutes[ row.row ];
		const Real foot = y + buildRowHeight( fit, row.lines ) - rowGap;
		const Int shade = row.row % 2 ? 22 : 44;
		putFill( minutesLeft, y, minutesRight, foot, UIStyle::withAlpha( UIStyle::FRAME, shade * 2 ) );
		// a night or a wave stands under the first minute shown that it had come by
		const Int stage = stageBy( minute.minute );
		const Bool isNewStage = stage > ( row.row > 0 ? stageBy( minutes[ row.row - 1 ].minute ) : 0 );
		const Real middle = ( y + foot ) * 0.5f, minutesMiddle = ( minutesLeft + minutesRight ) * 0.5f;
		putText( clockText( minute.minute * 60 * LOGICFRAMES_PER_SECOND ), boardFont( 30, TRUE ), minutesMiddle, isNewStage ? middle - 10.0f : middle, UIStyle::INK, 1 );
		if( isNewStage )
		{
			UnicodeString words;
			words.format( fetchText( stageLabel ), stage );
			putText( fittedLabel( words, s_fCaps, ll( minutesRight - minutesLeft - 8.0f ) ), s_fCaps, minutesMiddle, middle + 18.0f, THEIRS, 1 );
		}
		for( Int side = 0; side < shownSides; side++ )
		{
			putFill( groundLeft[ side ], y, groundRight[ side ], foot, UIStyle::withAlpha( UIStyle::FRAME, shade ) );
			const std::vector< BuildTile > &tiles = minute.side[ side ];
			const Int first = row.firstLine * fit.across;
			const Int last = min( (Int)tiles.size(), first + row.lines * fit.across );
			for( Int t = first; t < last; t++ )
			{
				const BuildMade &build = made[ side ][ tiles[ t ].made ];
				const Real tileX = groundLeft[ side ] + BUILD_TILE_INSET + ( t - first ) % fit.across * ( fit.width + BUILD_TILE_GAP );
				const Real tileY = y + BUILD_TILE_GAP - rowGap * 0.5f + ( t - first ) / fit.across * ( fit.height + BUILD_TILE_GAP );
				addBuildTile( kinds[ side ][ build.kind ], tiles[ t ], build.frame, lx( tileX ), ly( tileY ), ll( (Real)fit.width ), ll( (Real)fit.height ) );
			}
		}
		linesShown += row.lines;
		y = foot + rowGap;
	}

	if( s_buildScrollMost > 0 )
	{
		const Real barLeft = INSET_RIGHT + 8.0f, barRight = barLeft + 8.0f, reach = 8.0f;
		const Real thumb = (Real)room * linesShown / buildLineCount( fit );
		const Real thumbTop = rowsTop + ( room - thumb ) * s_buildScroll / s_buildScrollMost;
		putFill( barLeft, rowsTop, barRight, rowsTop + room, UIStyle::withAlpha( UIStyle::FRAME, 130 ) );
		putFill( barLeft, thumbTop, barRight, thumbTop + thumb, UIStyle::TAB_EDGE );
		addHit( HIT_BUILD_SCROLL, 0, FALSE, UnicodeString::TheEmptyString, s_fSmall, lx( barLeft - reach ), ly( rowsTop ), ll( barRight - barLeft + 2.0f * reach ), ll( (Real)room ) );
	}
}

static void layoutBuildOrder( void )
{
	using namespace EndScreen;
	const std::vector< const GraphPlayer * > players = chartedPlayers();
	GameFont *font = tabFont();
	const Int chipPad = ll( 16.0f ), chipGap = ll( 8.0f ), chipTop = ly( CONTENT_TOP ), chipHeight = ll( CHIP_HEIGHT );
	Int chipLeft = lx( INSET_LEFT );
	for( Int view = 0; view < BUILD_VIEW_COUNT; view++ )
	{
		const UnicodeString label = UIStyle::capitals( fetchText( theBuildViewLabels[ view ] ) );
		chipLeft = addHit( HIT_BUILD_VIEW, view, view == s_buildView, label, font, chipLeft, chipTop, measure( label, font ) + chipPad * 2, chipHeight ) + chipGap;
	}
	const UnicodeString firsts = UIStyle::capitals( fetchText( "GUI:BuildOrderFirsts" ) );
	const Int firstsWidth = measure( firsts, font ) + chipPad * 2;
	addHit( HIT_FIRSTS, 0, s_firstsOnly[ s_buildView ], firsts, font, lx( INSET_RIGHT ) - firstsWidth, chipTop, firstsWidth, chipHeight );
	putRule( INSET_LEFT, PAGE_FOOT_RULE, INSET_RIGHT, PAGE_FOOT_RULE, UIStyle::withAlpha( UIStyle::FRAME, 110 ) );
	if( players.empty() )
		return;
	if( s_buildView == BUILD_MINUTES )
	{
		layoutBuildMinutes();
		return;
	}

	if( players.size() > 16 )
	{
		const size_t half = ( players.size() + 1 ) / 2;
		layoutBuildWing( std::vector< const GraphPlayer * >( players.begin(), players.begin() + half ), WING_LEFT_X0, WING_LEFT_X1, TRUE );
		layoutBuildWing( std::vector< const GraphPlayer * >( players.begin() + half, players.end() ), WING_RIGHT_X0, WING_RIGHT_X1, TRUE );
	}
	else
		layoutBuildWing( players, INSET_LEFT, INSET_RIGHT, FALSE );

	// the foot names the frames and the fold
	const Real middle = ( KEYS_TOP + KEYS_BOTTOM ) * 0.5f;
	Real x = INSET_LEFT;
	putFill( x, middle - 8.0f, x + 22.0f, middle + 8.0f, UIStyle::CARD );
	s_marks.back().edge = UIStyle::INK;
	s_marks.back().edgeWidth = 2.0f;
	x += 30.0f;
	x += bw( putText( fetchText( "GUI:BuildOrderUnit" ), s_fSmall, x, middle, UIStyle::MUTED ) ) + 24.0f;
	putFill( x, middle - 8.0f, x + 22.0f, middle + 8.0f, UIStyle::CARD );
	s_marks.back().edge = UIStyle::MUTED;
	x += 30.0f;
	x += bw( putText( fetchText( "GUI:BuildOrderStructure" ), s_fSmall, x, middle, UIStyle::MUTED ) ) + 24.0f;
	putFill( x, middle - 10.0f, x + 22.0f, middle + 10.0f, GameMakeColor( 0, 0, 0, 90 ) );
	addDashes( lx( x ), ly( middle - 10.0f ), ly( middle + 10.0f ), UIStyle::EDGE_LIT );
	addDashes( lx( x + 22.0f ), ly( middle - 10.0f ), ly( middle + 10.0f ), UIStyle::EDGE_LIT );
	x += 30.0f;
	putText( fittedLabel( fetchText( "GUI:BuildOrderFolded" ), s_fSmall, ll( (Real)EndScreen::footMiddleRight( s_keys + ( s_chatAvailable ? 1 : 0 ) ) - x ) ),
		s_fSmall, x, middle, UIStyle::MUTED );
}

//-------------------------------------------------------------------------------------------------
static void layoutPanel( void )
{
	clearContent();
	pickFonts();
	prepareStandings();
	if( !s_plainMission.isEmpty() )
	{
		// a co-op mission's end: the verdict and the mission in the middle, the keys under them, no table or graph
		using namespace EndScreen;
		const Real middle = ( PANEL_LEFT + PANEL_RIGHT ) * 0.5f;
		const Real centre = ( PANEL_TOP + KEYS_TOP ) * 0.5f;
		putTracked( s_verdict, boardFont( 72, TRUE ), middle, centre - 40.0f, UIStyle::INK, 72 * 0.12f, 1 );
		putText( s_plainMission, s_fTeam, middle, centre + 40.0f, UIStyle::MUTED, 1 );
		return;
	}
	if( s_isStep )
	{
		s_lowered = EndScreen::STEP_LOWERS_HEADER;
		layoutHeader();
		layoutSummary();
		s_lowered = 0.0f;
		return;
	}
	layoutHeader();
	if( s_tab == TAB_SUMMARY )
		layoutSummary();
	else if( s_tab == TAB_BUILD_ORDER )
		layoutBuildOrder();
	else
		layoutGraphs();
	layoutChatKey();
}

//-------------------------------------------------------------------------------------------------
static void drawBox( const GraphMark &mark, Int ox, Int oy )
{
	const IRegion2D &box = mark.box;
	const Int w = box.hi.x - box.lo.x;
	const Int h = box.hi.y - box.lo.y;
	if( mark.fill )
		TheDisplay->drawFillRect( ox + box.lo.x, oy + box.lo.y, w, h, mark.fill );
	if( mark.edge )
		TheDisplay->drawOpenRect( ox + box.lo.x, oy + box.lo.y, w, h, mark.edgeWidth, mark.edge );
}

static Bool isInside( const IRegion2D &box, Int ox, Int oy, Int x, Int y )
{
	return x >= ox + box.lo.x && x < ox + box.hi.x && y >= oy + box.lo.y && y < oy + box.hi.y;
}

static IRegion2D onScreen( const IRegion2D &box, Int ox, Int oy )
{
	IRegion2D r;
	r.lo.x = ox + box.lo.x;
	r.lo.y = oy + box.lo.y;
	r.hi.x = ox + box.hi.x;
	r.hi.y = oy + box.hi.y;
	return r;
}

/** A tooltip of lines under (or, near the panel's foot, over) the anchor; key names what it shows,
	* so its strings are made once while it stays.  Dark glass edged in EDGE, as the language's cards. */
static void drawTip( const std::vector< GraphTipLine > &lines, Int key, Int x, Int top, Int bottom, Int ox, Int oy, Int width, Int height )
{
	if( key != s_tipKey )
	{
		clearTip();
		for( size_t line = 0; line < lines.size(); line++ )
			s_tipText.push_back( newText( lines[ line ].text, s_fSub ) );
		s_tipKey = key;
	}
	const Int pad = max( ll( 10.0f ), 4 );
	Int wordsWidth = 0;
	const Int lineHeight = s_fSub->height + 4;
	for( size_t line = 0; line < s_tipText.size(); line++ )
		wordsWidth = max( wordsWidth, textWidth( s_tipText[ line ] ) );
	const Int w = wordsWidth + pad * 2;
	const Int h = (Int)s_tipText.size() * lineHeight + pad * 2;
	const Int tx = max( min( x, ox + width - w - 4 ), ox + 4 );
	const Int ty = bottom + 4 + h < oy + height ? bottom + 4 : max( top - h - 4, oy + 4 );
	TheDisplay->drawFillRect( tx, ty, w, h, GameMakeColor( 0, 0, 0, 230 ) );
	TheDisplay->drawOpenRect( tx, ty, w, h, 1.0f, UIStyle::EDGE );
	for( size_t line = 0; line < s_tipText.size(); line++ )
		s_tipText[ line ]->draw( tx + pad, ty + pad + (Int)line * lineHeight, lines[ line ].color, UIStyle::SHADOW );
}

/// the crosshair's card: a row's height, CARD_ROW or what the plot's area leaves that many rows
static Int cardRowHeight( Int rows )
{
	return min( ll( (Real)EndScreen::CARD_ROW ), ( s_plot.box.hi.y - s_plot.box.lo.y ) / max( rows, 1 ) );
}

/// a card row's face is a little wider than the row is tall
static Int cardPortraitWidth( Int rowHeight )
{
	return rowHeight + ll( 4.0f );
}

static Int cardNameLeft( Int rowHeight )
{
	return max( ll( CARD_STRIPE ), 2 ) + cardPortraitWidth( rowHeight ) + ll( 11.0f );
}

static Int cardWidth( void )
{
	return ll( (Real)( s_view == VIEW_LEAD ? EndScreen::LEAD_CARD_WIDTH : EndScreen::CARD_WIDTH ) );
}

/// LEAD's rows: how far the side ahead leads in each series at that sample
static void fillLeadCard( Int sample )
{
	const std::vector< Int > teams = chartedTeams();
	for( Int each = 0; each < ARRAY_SIZE( theLeadCharts ); each++ )
	{
		const Int lead = leadValues( theLeadCharts[ each ] )[ sample ];
		const Int t = teams[ lead >= 0 ? 0 : 1 ];
		UnicodeString value;
		value.format( lead != 0 ? u"+%s" : u"%s", UIStyle::grouped( abs( lead ) ).str() );
		GraphCardRow row;
		row.portrait = NULL;
		row.stripe = row.tint = UIStyle::readable( teamInk( t ) );
		row.ink = UIStyle::INK;
		row.value = newText( value, boardFont( 20, TRUE ) );
		row.name = newText( fittedText( teamLabel( t ), s_fCaps, ll( 110.0f ) ), s_fCaps );
		const Int room = cardWidth() - ll( LEAD_CARD_INSET * 2.0f + LEAD_CARD_GAP * 2.0f ) - textWidth( row.name ) - textWidth( row.value );
		row.series = newText( fittedLabel( fetchText( theChartLabels[ theLeadCharts[ each ] ] ), s_fBody, room ), s_fBody );
		s_cardRows.push_back( row );
	}
}

/// the players' rows, the most first: the value, or on SHARE his part of the whole
static void fillPlayerCard( Int sample )
{
	std::vector< std::pair< Int, const GraphPlayer * > > ranked;
	Int total = 0;
	const std::vector< const GraphPlayer * > players = chartedPlayers();
	for( size_t each = 0; each < players.size(); each++ )
	{
		if( s_hidden[ players[ each ]->index ] )
			continue;
		ranked.push_back( std::make_pair( max( chartValues( s_chart, *players[ each ] )[ sample ], 0 ), players[ each ] ) );
		total += ranked.back().first;
	}
	std::stable_sort( ranked.begin(), ranked.end(),
		[]( const std::pair< Int, const GraphPlayer * > &a, const std::pair< Int, const GraphPlayer * > &b ) { return a.first > b.first; } );
	const Bool facing = chartedTeams().size() == 2;
	const Int nameLeft = cardNameLeft( cardRowHeight( (Int)ranked.size() ) );
	for( size_t each = 0; each < ranked.size(); each++ )
	{
		const Int value = ranked[ each ].first;
		const GraphPlayer &player = *ranked[ each ].second;
		GraphCardRow row;
		row.portrait = player.portrait ? player.portrait : player.icon;
		row.stripe = player.nameColor;
		row.tint = facing ? UIStyle::readable( teamInk( teamRow( player ) ) ) : 0;
		row.ink = player.local ? UIStyle::GOLD : sample > lastSampleOf( player ) ? UIStyle::MUTED : UIStyle::INK;
		// 64 bits: a late match's earned money times 100 runs past an Int
		row.value = newText( s_view == VIEW_SHARE ? UIStyle::percentText( total > 0 ? (Int)( (Int64)value * 100 / total ) : 0 ) : UIStyle::grouped( value ), boardFont( 20, TRUE ) );
		GameFont *nameFont = player.local ? s_fBodyBold : s_fBody;
		row.name = newText( UIStyle::fitName( player.name, nameFont, cardWidth() - nameLeft - textWidth( row.value ) - ll( CARD_INSET * 2.0f ) ), nameFont );
		row.series = NULL;
		s_cardRows.push_back( row );
	}
}

/// a small filled diamond, a row at a time since the display draws no polygon
static void drawDiamond( Int x, Int y, Int reach, Color color )
{
	for( Int row = -reach; row <= reach; row++ )
	{
		const Int half = reach - abs( row );
		TheDisplay->drawFillRect( x - half, y + row, half * 2 + 1, 1, color );
	}
}

static Int nearestSample( Int x )
{
	Int nearest = 0;
	for( size_t each = 1; each < s_plot.sampleX.size(); each++ )
	{
		if( abs( s_plot.sampleX[ each ] - x ) < abs( s_plot.sampleX[ nearest ] - x ) )
			nearest = (Int)each;
	}
	return nearest;
}

static void drawMiddle( DisplayString *string, Int x, Int middle, Color color )
{
	Int width, height;
	string->getSize( &width, &height );
	string->draw( x, middle - height / 2, color, UIStyle::SHADOW );
}

/// the card's rows in a box whose top left is at left, top
static void drawCard( Int left, Int top )
{
	const Int pitch = cardRowHeight( (Int)s_cardRows.size() );
	const Int width = cardWidth(), height = pitch * (Int)s_cardRows.size();
	const Int stripe = max( ll( CARD_STRIPE ), 2 );
	TheDisplay->drawFillRect( left, top, width, height, UIStyle::withAlpha( UIStyle::GROUND, 245 ) );
	for( size_t each = 0; each < s_cardRows.size(); each++ )
	{
		const GraphCardRow &row = s_cardRows[ each ];
		const Int y = top + (Int)each * pitch;
		const Int middle = y + pitch / 2;
		if( row.tint )
			TheDisplay->drawFillRect( left, y, width, pitch - 1, UIStyle::withAlpha( row.tint, 70 ) );
		TheDisplay->drawFillRect( left, y, stripe, pitch - 1, row.stripe );
		if( row.series )
		{
			const Int nameLeft = left + ll( LEAD_CARD_INSET );
			drawMiddle( row.name, nameLeft, middle, row.ink );
			drawMiddle( row.series, nameLeft + textWidth( row.name ) + ll( LEAD_CARD_GAP ), middle, UIStyle::INK );
		}
		else
		{
			UIStyle::coverImage( row.portrait, left + stripe, y, cardPortraitWidth( pitch ), pitch - 1 );
			drawMiddle( row.name, left + cardNameLeft( pitch ), middle, row.ink );
		}
		drawMiddle( row.value, left + width - ll( CARD_INSET ) - textWidth( row.value ), middle, UIStyle::INK );
	}
	TheDisplay->drawOpenRect( left, top, width, height, 1.0f, UIStyle::EDGE_LIT );
}

/** The line at the sample under the pointer: its time in a chip on the plot's top edge, a diamond on every
	* line there, that moment's event pictures edged in white, and the card beside it. */
static void drawCrosshair( Int sample, Int ox, Int oy )
{
	using namespace EndScreen;
	if( s_tipKey != CARD_KEY + sample )
	{
		clearTip();
		s_tipKey = CARD_KEY + sample;
		s_cardClock = newText( clockText( s_history.getSampleFrame( sample ) ), tabFont() );
		if( s_view == VIEW_LEAD )
			fillLeadCard( sample );
		else
			fillPlayerCard( sample );
	}
	const Int at = s_plot.sampleX[ sample ];
	const Int x = ox + at;
	const Int top = oy + s_plot.box.lo.y, bottom = oy + s_plot.box.hi.y;
	const Int chipWidth = ll( (Real)TIME_CHIP_WIDTH ), chipHeight = ll( (Real)TIME_CHIP_HEIGHT );
	UIStyle::litLine( x, top + chipHeight, 1, bottom - top - chipHeight, UIStyle::EDGE_LIT );
	for( size_t each = 0; each < s_marks.size(); each++ )
	{
		const GraphMark &mark = s_marks[ each ];
		Bool isOfTheMoment = FALSE;
		for( size_t moment = 0; moment < mark.moments.size(); moment++ )
			isOfTheMoment = isOfTheMoment || abs( mark.moments[ moment ] - at ) <= ll( 8.0f );
		if( isOfTheMoment )
			TheDisplay->drawOpenRect( ox + mark.box.lo.x - 2, oy + mark.box.lo.y - 2, mark.box.hi.x - mark.box.lo.x + 4, mark.box.hi.y - mark.box.lo.y + 4, 2.0f, UIStyle::INK );
	}
	for( size_t each = 0; each < s_lines.size(); each++ )
	{
		if( sample < (Int)s_lines[ each ].points.size() )
			drawDiamond( x, oy + s_lines[ each ].points[ sample ].y, max( ll( s_view == VIEW_LEAD ? 6.0f : 5.0f ), 3 ), UIStyle::INK );
	}

	const Int chipLeft = min( x - chipWidth / 2, ox + s_plot.box.hi.x - chipWidth );
	TheDisplay->drawFillRect( chipLeft, top, chipWidth, chipHeight, UIStyle::withAlpha( UIStyle::GROUND, 240 ) );
	TheDisplay->drawOpenRect( chipLeft, top, chipWidth, chipHeight, 1.0f, UIStyle::EDGE_LIT );
	drawMiddle( s_cardClock, chipLeft + ( chipWidth - textWidth( s_cardClock ) ) / 2, top + chipHeight / 2, UIStyle::INK );

	if( s_cardRows.empty() )
		return;
	// the players' card right of the line, the lead's left of it, each on the other side where the plot ends too soon
	const Int width = cardWidth(), height = cardRowHeight( (Int)s_cardRows.size() ) * (Int)s_cardRows.size();
	const Int off = ll( (Real)CARD_OFF_LINE );
	const Bool fitsRight = x + off + width <= ox + s_plot.box.hi.x;
	const Bool fitsLeft = x - off - width >= ox + s_plot.box.lo.x;
	const Bool onRight = s_view == VIEW_LEAD ? !fitsLeft : fitsRight;
	drawCard( onRight ? x + off : x - off - width, ( top + bottom - height ) / 2 );
}

/// a line in dashes of one length along it, whatever its slope
static void drawDashes( const std::vector< ICoord2D > &points, Int ox, Int oy, Real width, Color color )
{
	const Real dash = (Real)max( ll( 12.0f ), 6 );
	const Real pitch = dash + (Real)max( ll( 8.0f ), 4 );
	Real walked = 0.0f;
	for( size_t point = 1; point < points.size(); point++ )
	{
		const Real fromX = (Real)( ox + points[ point - 1 ].x ), fromY = (Real)( oy + points[ point - 1 ].y );
		const Real runX = ox + points[ point ].x - fromX, runY = oy + points[ point ].y - fromY;
		const Real length = sqrtf( runX * runX + runY * runY );
		for( Real at = 0.0f; at < length; )
		{
			const Real phase = fmodf( walked + at, pitch );
			// a step is a pixel at the least, so rounding never leaves the walk standing on a dash's end
			const Real to = min( length, at + max( ( phase < dash ? dash : pitch ) - phase, 1.0f ) );
			if( phase < dash )
				TheDisplay->drawLine( REAL_TO_INT( fromX + runX * at / length ), REAL_TO_INT( fromY + runY * at / length ),
					REAL_TO_INT( fromX + runX * to / length ), REAL_TO_INT( fromY + runY * to / length ), width, color );
			at = to;
		}
		walked += length;
	}
}

static void drawLine( const GraphLine &graph, Int ox, Int oy, Int focus )
{
	const std::vector< ICoord2D > &points = graph.points;
	const Bool dim = focus >= 0 && graph.owner >= 0 && graph.owner != focus;
	const Bool picked = focus >= 0 && graph.owner == focus;
	for( Int pass = 0; pass < 2; pass++ )
	{
		Real width;
		Color color;
		if( dim )
		{
			if( pass == 0 )
				continue;
			width = 1.0f;
			color = UIStyle::withAlpha( graph.local ? UIStyle::GOLD : graph.color, 60 );
		}
		else if( graph.local )
		{
			// white-gold inside a gold edge, so a yellow player's line never reads as his
			width = pass == 0 ? 7.0f : 3.0f;
			color = pass == 0 ? UIStyle::GOLD : LOCAL_LINE;
		}
		else
		{
			width = graph.width + ( pass == 0 ? 2.0f : 0.0f ) + ( picked ? 1.0f : 0.0f );
			color = pass == 0 ? KEYLINE : graph.color;
		}
		if( graph.dashed )
			drawDashes( points, ox, oy, width, color );
		for( size_t point = 1; point < points.size() && !graph.dashed; point++ )
			TheDisplay->drawLine( ox + points[ point - 1 ].x, oy + points[ point - 1 ].y, ox + points[ point ].x, oy + points[ point ].y, width, color );
		if( pass == 1 && graph.cross && !points.empty() )
		{
			const Int arm = max( ll( 5.0f ), 3 );
			const Int cx = ox + points.back().x;
			const Int cy = oy + points.back().y;
			TheDisplay->drawLine( cx - arm, cy - arm, cx + arm, cy + arm, 2.0f, color );
			TheDisplay->drawLine( cx - arm, cy + arm, cx + arm, cy - arm, 2.0f, color );
		}
	}
}

static const Int PHOTO_DIM = 144;				///< the black over the photograph, for the figures to read on

static void drawPhotograph( const IRegion2D &panel )
{
	ScoreScreenVerdict_drawPhotograph( s_photograph, panel, 255 );
	TheDisplay->drawFillRect( panel.lo.x, panel.lo.y, panel.hi.x - panel.lo.x, panel.hi.y - panel.lo.y, GameMakeColor( 0, 0, 0, PHOTO_DIM ) );
	TheDisplay->staleBackdrop();
}

static void drawRibbon( Int ox, Int oy )
{
	const EndStampMoment lies = { 1.0f, 0.0f };
	const EndStampMoment now = s_isStep ? EndSteps_ribbonAt( s_stepSeconds ) : lies;
	if( s_ribbon.hi.x > s_ribbon.lo.x )
		EndScreenPages_ribbon( onScreen( s_ribbon, ox, oy ), now );
}

static void drawContent( Int ox, Int oy, Int width, Int height )
{
	static const ICoord2D NOWHERE = { -1, -1 };
	const ICoord2D mouse = s_isStep ? NOWHERE : TheMouse->getMouseStatus()->pos;
	for( size_t each = 0; each < s_rows.size(); each++ )
	{
		const GraphRow &row = s_rows[ each ];
		const Bool hovered = row.hovers && isInside( row.box, ox, oy, mouse.x, mouse.y );
		UIStyle::menuRow( onScreen( row.box, ox, oy ), row.local ? UIStyle::ROW_LOCAL : hovered ? UIStyle::ROW_HOVER : UIStyle::ROW_PLAIN, row.zebra );
	}
	for( size_t each = 0; each < s_lit.size(); each++ )
	{
		const IRegion2D &box = s_lit[ each ].box;
		UIStyle::litLine( ox + box.lo.x, oy + box.lo.y, box.hi.x - box.lo.x, box.hi.y - box.lo.y, s_lit[ each ].color );
	}

	Int focus = -1;				// the player whose legend row the mouse is on
	Int focusRow = -1;		// and that row
	for( size_t each = 0; each < s_hits.size(); each++ )
	{
		const GraphHit &hit = s_hits[ each ];
		const Bool hovered = isInside( hit.box, ox, oy, mouse.x, mouse.y );
		if( hit.kind == HIT_LEGEND )
		{
			if( hovered )
			{
				focusRow = (Int)each;
				if( hit.open && s_view != VIEW_LEAD )
					focus = hit.value;
			}
			continue;
		}
		if( hit.kind == HIT_BUILDER || hit.kind == HIT_BUILD_SCROLL )
			continue;		// drawn with the marks
		const IRegion2D box = onScreen( hit.box, ox, oy );
		if( hit.kind == HIT_CHAT )
		{
			const Bool down = hovered && TheMouse->getMouseStatus()->leftState != MBS_Up;
			UIStyle::menuKey( box, hit.label, hit.open || down ? UIStyle::KEY_PRESSED : hovered ? UIStyle::KEY_HOVER : UIStyle::KEY_NORMAL, FALSE );
		}
		else
			UIStyle::menuTab( box, hit.label, hit.open, hovered && !hit.open );
	}
	// the legend row under the pointer is the picked one: an EDGE wash in a cyan box
	if( focusRow >= 0 )
	{
		const IRegion2D box = onScreen( s_hits[ focusRow ].box, ox, oy );
		TheDisplay->drawFillRect( box.lo.x, box.lo.y, box.hi.x - box.lo.x, box.hi.y - box.lo.y, UIStyle::withAlpha( UIStyle::EDGE, 90 ) );
		TheDisplay->drawOpenRect( box.lo.x, box.lo.y, box.hi.x - box.lo.x, box.hi.y - box.lo.y, 1.0f, UIStyle::EDGE_LIT );
	}

	// the grid first, the share bands over it, the team lines over the bands
	for( size_t each = 0; each < s_rules.size(); each++ )
	{
		const GraphRule &rule = s_rules[ each ];
		TheDisplay->drawLine( ox + rule.line.lo.x, oy + rule.line.lo.y, ox + rule.line.hi.x, oy + rule.line.hi.y, rule.width, rule.color );
	}
	for( size_t each = 0; each < s_bands.size(); each++ )
	{
		const GraphBand &band = s_bands[ each ];
		const Color color = focus >= 0 && band.owner != focus ? UIStyle::withAlpha( band.color, 40 ) : band.color;
		TheDisplay->drawFillRect( ox + band.box.lo.x, oy + band.box.lo.y, band.box.hi.x - band.box.lo.x, band.box.hi.y - band.box.lo.y, color );
	}
	for( size_t each = 0; each < s_dividers.size(); each++ )
	{
		const IRegion2D &box = s_dividers[ each ].box;
		TheDisplay->drawFillRect( ox + box.lo.x, oy + box.lo.y, box.hi.x - box.lo.x, box.hi.y - box.lo.y, s_dividers[ each ].color );
	}

	Int hovered = -1;
	for( size_t each = 0; each < s_marks.size(); each++ )
	{
		if( !s_marks[ each ].tip.empty() && isInside( s_marks[ each ].box, ox, oy, mouse.x, mouse.y ) )
			hovered = (Int)each;
	}
	if( hovered >= 0 )
	{
		// a line through the plot at each moment the picture stands for
		const GraphMark &mark = s_marks[ hovered ];
		for( size_t each = 0; each < mark.moments.size(); each++ )
			TheDisplay->drawLine( ox + mark.moments[ each ], oy + s_plot.box.lo.y + ll( (Real)EndScreen::TIME_CHIP_HEIGHT ), ox + mark.moments[ each ], oy + s_plot.box.hi.y,
				1.0f, UIStyle::EDGE_LIT );
	}

	for( size_t each = 0; each < s_marks.size(); each++ )
	{
		const GraphMark &mark = s_marks[ each ];
		drawBox( mark, ox, oy );
		const Int inset = mark.edge ? 2 : 0;
		const Int left = ox + mark.box.lo.x + inset, top = oy + mark.box.lo.y + inset;
		const Int right = ox + mark.box.hi.x - inset, bottom = oy + mark.box.hi.y - inset;
		if( mark.image && mark.covers )
			UIStyle::coverImage( mark.image, left, top, right - left, bottom - top );
		else if( mark.image )
			TheDisplay->drawImage( mark.image, left, top, right, bottom, GameMakeColor( 255, 255, 255, mark.alpha ) );
	}
	for( size_t each = 0; each < s_crosses.size(); each++ )
	{
		const IRegion2D box = onScreen( s_crosses[ each ], ox, oy );
		const Real thick = (Real)max( ll( 4.0f ), 2 );
		TheDisplay->drawLine( box.lo.x, box.lo.y, box.hi.x, box.hi.y, thick, THEIRS );
		TheDisplay->drawLine( box.lo.x, box.hi.y, box.hi.x, box.lo.y, thick, THEIRS );
	}

	if( s_mapShown )
	{
		const Int mapWidth = s_mapBox.hi.x - s_mapBox.lo.x;
		const Int mapHeight = s_mapBox.hi.y - s_mapBox.lo.y;
		TheDisplay->drawFillRect( ox + s_mapBox.lo.x, oy + s_mapBox.lo.y, mapWidth, mapHeight, UIStyle::GROUND );
		if( s_mapImage )
			TheDisplay->drawImage( s_mapImage, ox + s_mapDrawn.lo.x, oy + s_mapDrawn.lo.y, ox + s_mapDrawn.hi.x, oy + s_mapDrawn.hi.y );
		TheDisplay->drawOpenRect( ox + s_mapBox.lo.x - 1, oy + s_mapBox.lo.y - 1, mapWidth + 2, mapHeight + 2, 1.0f, UIStyle::EDGE );
		const Int spot = max( max( mapWidth, mapHeight ) * LOBBY_START_SPOT / LOBBY_MAP_PREVIEW, ll( 16.0f ) );
		const Image *ring = TheMappedImageCollection->findImageByName( "PlayerStart" );
		const Image *goldRing = TheMappedImageCollection->findImageByName( "ReforgedLobbySpotRing" );
		const Int dot = max( ll( 4.0f ), 3 );
		for( size_t each = 0; each < s_spots.size(); each++ )
		{
			const GraphSpot &mark = s_spots[ each ];
			const Int cx = ox + mark.pos.x, cy = oy + mark.pos.y;
			const Color fill = mark.dimmed ? UIStyle::withAlpha( mark.color, 90 ) : mark.color;
			if( mark.number == NULL )
			{
				// past eight a dot in the team's colour; the local player's ringed in gold
				if( mark.local )
					TheDisplay->drawOpenRect( cx - dot, cy - dot, dot * 2, dot * 2, 1.0f, UIStyle::GOLD );
				TheDisplay->drawFillRect( cx - dot / 2, cy - dot / 2, dot, dot, fill );
				continue;
			}
			const Int x = cx - spot / 2;
			const Int y = cy - spot / 2;
			if( mark.local && goldRing )
			{
				const Int grow = max( ll( 4.0f ), 2 );
				TheDisplay->drawImage( goldRing, x - grow, y - grow, x + spot + grow, y + spot + grow, UIStyle::GOLD );
			}
			if( ring )
				TheDisplay->drawImage( ring, x, y, x + spot, y + spot );
			LobbyStartSpotFill( x, y, spot, spot, fill );
			Int w, h;
			mark.number->getSize( &w, &h );
			mark.number->draw( x + ( spot - w ) / 2, y + ( spot - h ) / 2, mark.dimmed ? UIStyle::MUTED : LobbyTextColorOn( mark.color ), 0 );
		}
	}

	for( size_t each = 0; each < s_lines.size(); each++ )
		drawLine( s_lines[ each ], ox, oy, focus );

	for( size_t each = 0; each < s_texts.size(); each++ )
	{
		const GraphText &text = s_texts[ each ];
		if( text.text )
			text.text->draw( ox + text.x, oy + text.y, text.color, UIStyle::SHADOW );
		else
			UIStyle::drawTracked( text.words, text.font, ox + text.x, oy + text.y, text.color, text.tracking );
	}
	for( size_t each = 0; each < s_badges.size(); each++ )
		UIStyle::drawBadges( s_badges[ each ].nick, ox + s_badges[ each ].x, oy + s_badges[ each ].middle, s_badges[ each ].size );
	drawRibbon( ox, oy );

	if( hovered >= 0 )
	{
		const GraphMark &mark = s_marks[ hovered ];
		TheDisplay->drawOpenRect( ox + mark.box.lo.x, oy + mark.box.lo.y, mark.box.hi.x - mark.box.lo.x, mark.box.hi.y - mark.box.lo.y, 1.0f, UIStyle::EDGE_LIT );
		drawTip( mark.tip, hovered, ox + mark.box.lo.x, oy + mark.box.lo.y, oy + mark.box.hi.y, ox, oy, width, height );
	}
	else if( !s_plot.sampleX.empty() && isInside( s_plot.box, ox, oy, mouse.x, mouse.y ) )
		drawCrosshair( nearestSample( mouse.x - ox ), ox, oy );
	else if( s_tipKey >= 0 )
		clearTip();
}

static void drawPanel( GameWindow *window, WinInstanceData *instData )
{
	if( s_isStep )
		return;
	Int ox, oy, width, height;
	window->winGetScreenPosition( &ox, &oy );
	window->winGetSize( &width, &height );
	IRegion2D panel;
	panel.lo.x = ox;
	panel.lo.y = oy;
	panel.hi.x = ox + width;
	panel.hi.y = oy + height;
	if( s_photograph )
		drawPhotograph( panel );
	else
		UIStyle::glass( panel );
	UIStyle::frameA( panel );
	drawContent( ox, oy, width, height );
}

static void layStep( Bool isStep )
{
	s_isStep = isStep;
	s_stepSeconds = 0.0f;
	layoutPanel();
}

static void drawStep( Real seconds )
{
	static const Real FILLED = 3.2f;			// the last column's best is lit
	static const Color UNDER = GameMakeColor( 4, 6, 20, 120 );
	using namespace EndScreen;
	const Bool wasFilled = s_stepSeconds >= FILLED;
	s_stepSeconds = seconds;
	if( !wasFilled )
		layoutPanel();
	const IRegion2D panel = UIStyle::boardRect( PANEL_LEFT, STEP_PANEL_TOP, PANEL_RIGHT, STEP_PANEL_BOTTOM );
	TheDisplay->drawFillRect( panel.lo.x, panel.lo.y, panel.hi.x - panel.lo.x, panel.hi.y - panel.lo.y, UNDER );
	UIStyle::frameA( panel );
	const IRegion2D whole = UIStyle::boardRect( PANEL_LEFT, PANEL_TOP, PANEL_RIGHT, PANEL_BOTTOM );
	drawContent( whole.lo.x, whole.lo.y, whole.hi.x - whole.lo.x, whole.hi.y - whole.lo.y );
}

static WindowMsgHandledType panelInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	if( msg == GWM_CHAR )
		return MSG_IGNORED;
	if( ( msg == GWM_WHEEL_UP || msg == GWM_WHEEL_DOWN ) && s_tab == TAB_BUILD_ORDER && s_buildView == BUILD_MINUTES )
	{
		const Int scroll = max( 0, min( s_buildScroll + ( msg == GWM_WHEEL_UP ? -1 : 1 ), s_buildScrollMost ) );
		if( scroll != s_buildScroll )
		{
			s_buildScroll = scroll;
			layoutPanel();
		}
		return MSG_HANDLED;
	}
	if( msg == GWM_LEFT_UP )
	{
		Int ox, oy;
		window->winGetScreenPosition( &ox, &oy );
		const Int x = (Int)( mData1 & 0xFFFF );
		const Int y = (Int)( ( mData1 >> 16 ) & 0xFFFF );
		for( size_t each = 0; each < s_hits.size(); each++ )
		{
			const GraphHit &hit = s_hits[ each ];
			if( !isInside( hit.box, ox, oy, x, y ) )
				continue;
			switch( hit.kind )
			{
				case HIT_TAB:
					s_tab = hit.value;
					break;
				case HIT_CHART:
					s_chart = hit.value;
					if( s_view == VIEW_LEAD )
						s_view = VIEW_LINES;
					break;
				case HIT_VIEW: s_view = hit.value; break;
				case HIT_BUILD_VIEW: s_buildView = hit.value; break;
				case HIT_FIRSTS:
					s_firstsOnly[ s_buildView ] = !s_firstsOnly[ s_buildView ];
					s_buildScroll = 0;
					break;
				case HIT_BUILDER:
					s_builder[ hit.value / MAX_PLAYER_COUNT ] = hit.value % MAX_PLAYER_COUNT;
					s_buildScroll = 0;
					break;
				case HIT_BUILD_SCROLL:
					s_buildScroll = ( y - oy - hit.box.lo.y ) * ( s_buildScrollMost + 1 ) / ( hit.box.hi.y - hit.box.lo.y );
					break;
				case HIT_LEGEND: s_hidden[ hit.value ] = !s_hidden[ hit.value ]; break;
				case HIT_CHAT:
					// the chat in the Summary's foot, or back to what it covered
					if( s_tab != TAB_SUMMARY )
						s_foot = FOOT_CHAT;
					else
						s_foot = s_foot == FOOT_CHAT ? ( s_cardAvailable ? FOOT_CARD : FOOT_HIGHLIGHTS ) : FOOT_CHAT;
					s_tab = TAB_SUMMARY;
					break;
			}
			layoutPanel();
			return MSG_HANDLED;
		}
	}
	return MSG_HANDLED;
}

/** The nights or the waves of a match that nobody wins, and what everybody did in it. */
static void readHeld( void )
{
	s_held = EndHeld();
	s_held.hasNights = s_aodSurvived < 0;
	s_held.painting = TheMappedImageCollection->findImageByName( s_held.hasNights ? "MatchModeApocalypse" : "MatchModeAod" );
	s_held.seconds = matchEndFrame() / LOGICFRAMES_PER_SECOND;
	if( !s_apocalypse )
		return;
	if( !s_held.hasNights )
	{
		s_held.count = s_aodSurvived;
		s_held.figures = { { "GUI:EndTimeHeld", s_held.seconds, END_FIGURE_TIME }, { "GUI:MvpUnits", (Int)TheAodDirector->getKills(), END_FIGURE_NUMBER },
			{ "GUI:EndUnitsLeaked", (Int)TheAodDirector->getLeaks(), END_FIGURE_NUMBER } };
		return;
	}
	// a day belongs to the night after it, which has not come yet
	const Int nights = (Int)TheApocalypseDirector->getCycle() + ( TheApocalypseDirector->getPhase() == APOCALYPSE_DAY ? 0 : 1 );
	s_held.count = max( nights, 1 );
	s_held.figures = { { "GUI:EndZombiesKilled", (Int)TheApocalypseDirector->getKills(), END_FIGURE_NUMBER },
		{ "GUI:LaneEndWaves", (Int)TheApocalypseDirector->getWave(), END_FIGURE_NUMBER },
		{ "GUI:EndBloodMoons", nights / APOCALYPSE_BLOOD_MOON_EVERY, END_FIGURE_NUMBER } };
}

//-------------------------------------------------------------------------------------------------
/** Makes the panel, hidden until ScoreScreenGraphsShow, on the layout's backdrop. */
void ScoreScreenGraphsInit( GameWindow *backdrop )
{
	s_players.clear();
	s_order.clear();
	s_teamNumber.clear();
	s_teamColor.clear();
	s_banded = FALSE;
	s_freeForAll = FALSE;
	s_prepared = FALSE;
	s_tab = TAB_SUMMARY;
	s_buildView = BUILD_MINUTES;
	s_firstsOnly[ BUILD_MINUTES ] = FALSE;
	s_firstsOnly[ BUILD_TOGETHER ] = TRUE;
	for( Int side = 0; side < EndScreen::BUILDERS; side++ )
		s_builder[ side ] = NOBODY_PICKED;
	s_buildScroll = s_buildScrollMost = 0;
	s_chart = CHART_ARMY_VALUE;
	s_view = VIEW_LINES;
	s_keys = 1;
	s_chatAvailable = s_cardAvailable = s_hasXpStrip = FALSE;
	s_foot = FOOT_HIGHLIGHTS;
	for( Int each = 0; each < MAX_PLAYER_COUNT; each++ )
		s_hidden[ each ] = FALSE;
	s_plot.sampleX.clear();
	pickFonts();
	s_campaign = FALSE;		// until ScoreScreenGraphsSinglePlayer says the rows are a mission's
	s_apocalypse = TheApocalypseDirector != NULL && TheApocalypseDirector->isActive();
	// Art of Defense has no winner either (the owner, 2026-11-28): every verdict is the waves the seats held
	s_aodSurvived = TheAodDirector != NULL && TheAodDirector->isActive() ? TheAodDirector->getWavesSurvived() : -1;
	s_apocalypse = s_apocalypse || s_aodSurvived >= 0;
	s_subtitleKey = NULL;
	s_plainMission.clear();
	s_photograph = NULL;
	s_mvp = -1;
	s_isStep = FALSE;
	readMatchEnd();
	readHeld();

	// the match's map names the page, as it named the load screen; a campaign mission's map has no
	// name of its own, so the mission's place or number does, as on its load screen
	const MapMetaData *map = TheMapCache->findMap( TheGlobalData->m_mapName );
	const Mission *mission = TheGameLogic->getGameMode() == GAME_SINGLE_PLAYER ? TheCampaignManager->getCurrentMission() : NULL;
	if( mission && !mission->m_locationNameLabel.isEmpty() )
		s_mapName = TheGameText->fetch( mission->m_locationNameLabel );
	else if( mission )
		s_mapName.format( TheGameText->fetch( "GUI:LoadMission" ), TheCampaignManager->getCurrentMissionNumber() + 1 );
	else if( map )
		s_mapName = map->m_displayName;
	else
		s_mapName.translate( TheGameState->getMapLeafName( TheGlobalData->m_mapName ) );
	s_mapImage = getMapPreviewImage( TheGlobalData->m_mapName );
	s_mapIsPainting = mission && missionFace( TheCampaignManager->getCurrentCampaign(), TheCampaignManager->getCurrentMissionNumber(), s_mapName, s_mapImage );

	// frame A's panel; the last of the backdrop's children, so the chat after a network match draws over
	// it and the hidden score table's windows give it the clicks
	Int backdropX, backdropY;
	backdrop->winGetScreenPosition( &backdropX, &backdropY );
	IRegion2D panel = UIStyle::boardRect( EndScreen::PANEL_LEFT, EndScreen::PANEL_TOP, EndScreen::PANEL_RIGHT, EndScreen::PANEL_BOTTOM );
	s_panel = TheWindowManager->winCreate( backdrop, WIN_STATUS_ENABLED | WIN_STATUS_HIDDEN, panel.lo.x - backdropX, panel.lo.y - backdropY,
		panel.hi.x - panel.lo.x, panel.hi.y - panel.lo.y, GameWinDefaultSystem );
	TheWindowManager->unlinkChildWindow( s_panel );
	TheWindowManager->addWindowToParentAtEnd( s_panel, backdrop );
	s_panel->winSetDrawFunc( drawPanel );
	s_panel->winSetInputFunc( panelInput );
}

/** The lobby seat a player sat in: the slot whose player name he carries, -1 outside a lobby. */
static Int slotOf( const Player *player )
{
	if( TheGameInfo == NULL )
		return -1;
	for( Int slot = 0; slot < MAX_SLOTS; slot++ )
	{
		AsciiString name;
		name.format( "player%d", slot );
		if( player->getPlayerNameKey() == TheNameKeyGenerator->nameToKey( name ) )
			return TheGameInfo->getConstSlot( slot ) ? slot : -1;
	}
	return -1;
}

void ScoreScreenGraphsAddPlayer( Player *player, const UnicodeString &name, Color color )
{
	ScoreKeeper *score = player->getScoreKeeper();
	const PlayerTemplate *side = player->getPlayerTemplate();
	const Player *local = ThePlayerList->getLocalPlayer();
	GraphPlayer entry;
	entry.index = player->getPlayerIndex();
	entry.player = player;
	entry.slot = slotOf( player );
	entry.name = name;
	entry.side = side ? side->getDisplayName() : UnicodeString::TheEmptyString;
	entry.icon = side ? side->getSideIconImage() : NULL;
	entry.portrait = side ? UIStyle::factionPortrait( side ) : NULL;
	entry.color = color;
	entry.nameColor = UIStyle::readable( color );
	// the single-player grab adds one player, the mission's own, whose win the campaign keeps
	entry.winner = s_campaign ? TheCampaignManager->isVictorious()
		: TheGameLogic->isCoopMission() && player->getPlayerType() == PLAYER_HUMAN ? TheGameLogic->isCoopMissionWon()
		: TheVictoryConditions->hasAchievedVictory( player );
	const GameSlot *slot = entry.slot >= 0 ? TheGameInfo->getConstSlot( entry.slot ) : NULL;
	entry.disconnected = slot && slot->disconnected();
	// the nick the room knew him by, which the online session's cards hold his badges under; a replay shows none
	if( slot && slot->isHuman() && !TheGameLogic->isInReplayGame() )
		entry.nick = OnlineNickBytes( slot->getName() );
	entry.local = player == local && !TheGameLogic->isInReplayGame() && !player->isPlayerObserver();
	const UnsignedInt fell = s_history.getDefeatFrame( entry.index );
	entry.fell = fell > 0 ? fell : SCORE_STILL_STANDING;
	entry.team = -1;
	entry.stats[ COL_SCORE ] = score->calculateScore();
	entry.stats[ COL_UNITS_BUILT ] = score->getTotalUnitsBuilt();
	entry.stats[ COL_UNITS_LOST ] = score->getTotalUnitsLost();
	entry.stats[ COL_UNITS_DESTROYED ] = score->getTotalUnitsDestroyed();
	entry.stats[ COL_BUILDINGS_BUILT ] = score->getTotalBuildingsBuilt();
	entry.stats[ COL_BUILDINGS_LOST ] = score->getTotalBuildingsLost();
	entry.stats[ COL_BUILDINGS_DESTROYED ] = score->getTotalBuildingsDestroyed();
	entry.stats[ COL_EARNED ] = score->getTotalMoneyEarned();
	entry.stats[ COL_SPENT ] = score->getTotalMoneySpent();
	entry.isComputer = player->getPlayerType() == PLAYER_COMPUTER;
	entry.points = TheKothDirector && TheKothDirector->isActive() ? TheKothDirector->playerScore( entry.index )
		: TheGameInfo && TheGameInfo->getDeathmatchTarget() > 0 ? entry.stats[ COL_UNITS_DESTROYED ] : -1;
	entry.army = side;
	entry.favourite = score->getMostBuiltUnit();
	entry.favouriteCount = entry.favourite ? score->getObjectsBuilt().find( entry.favourite )->second : 0;
	readBuiltThing( entry.favourite );
	AsciiString said;
	said.translate( name );
	DEBUG_LOG(("SCORE row name=%s winner=%d\n", said.str(), (Int)entry.winner));
	s_players.push_back( entry );
	s_prepared = FALSE;
}

/** The rows that follow come from the single-player grab, a mission live or replayed: the player,
	* then his allies and enemies a side a row, laid out as a campaign page. */
void ScoreScreenGraphsSinglePlayer( void )
{
	s_campaign = TRUE;
	s_prepared = FALSE;
}

/** A campaign's allies or enemies of one side, summed into one row; it has numbers and no lines. */
void ScoreScreenGraphsAddSide( const UnicodeString &name, Color color, Int score, Int unitsBuilt, Int unitsLost, Int unitsDestroyed,
	Int buildingsBuilt, Int buildingsLost, Int buildingsDestroyed, Int earned, Int spent )
{
	GraphPlayer entry;
	entry.index = -1;
	entry.player = NULL;
	entry.slot = -1;
	entry.name = name;
	entry.icon = NULL;
	entry.portrait = NULL;
	entry.color = color;
	entry.nameColor = UIStyle::readable( color );
	entry.winner = FALSE;
	entry.disconnected = FALSE;
	entry.local = FALSE;
	entry.fell = SCORE_STILL_STANDING;
	entry.team = -1;
	entry.stats[ COL_SCORE ] = score;
	entry.stats[ COL_UNITS_BUILT ] = unitsBuilt;
	entry.stats[ COL_UNITS_LOST ] = unitsLost;
	entry.stats[ COL_UNITS_DESTROYED ] = unitsDestroyed;
	entry.stats[ COL_BUILDINGS_BUILT ] = buildingsBuilt;
	entry.stats[ COL_BUILDINGS_LOST ] = buildingsLost;
	entry.stats[ COL_BUILDINGS_DESTROYED ] = buildingsDestroyed;
	entry.stats[ COL_EARNED ] = earned;
	entry.stats[ COL_SPENT ] = spent;
	entry.isComputer = FALSE;
	entry.points = -1;
	entry.army = NULL;
	entry.favourite = NULL;
	entry.favouriteCount = 0;
	s_players.push_back( entry );
	s_prepared = FALSE;
}

//-------------------------------------------------------------------------------------------------
// What the end screen's steps are told
//-------------------------------------------------------------------------------------------------
static Int secondsHeld( const GraphPlayer &player )
{
	return min( player.fell, matchEndFrame() ) / LOGICFRAMES_PER_SECOND;
}

static std::vector< EndSeat > matchSeats( void )
{
	std::vector< EndSeat > seats;
	for( size_t each = 0; each < s_players.size(); each++ )
	{
		const GraphPlayer &player = s_players[ each ];
		const Int foughtFor = player.points >= 0 ? player.points : measuredHighlight( player, HIGHLIGHT_DESTROYED );
		// Art of Defense's seats all fall together and have no enemy building to destroy
		const Int held = s_aodSurvived >= 0 ? foughtFor : s_apocalypse ? secondsHeld( player ) : player.stats[ COL_BUILDINGS_DESTROYED ];
		const EndSeat seat = { foughtFor, held, player.stats[ COL_EARNED ], armyPeak( player ), player.stats[ COL_SCORE ], player.index,
			player.winner || s_apocalypse };
		seats.push_back( seat );
	}
	return seats;
}

/// who sits here, NULL for one who only watches
static const GraphPlayer *localPlayer( void )
{
	for( size_t each = 0; each < s_players.size(); each++ )
	{
		if( s_players[ each ].local )
			return &s_players[ each ];
	}
	return NULL;
}

/// one who stood alone, or whom computers alone have beaten, has nobody to be the best of
static Bool hasNoRival( void )
{
	if( s_apocalypse )
		return s_players.size() < 2;
	const GraphPlayer *local = localPlayer();
	for( size_t each = 0; each < s_players.size(); each++ )
	{
		if( !s_players[ each ].local && !s_players[ each ].isComputer )
			return FALSE;
	}
	return local != NULL && !local->winner;
}

static std::vector< EndNoteCard > noteCards( void )
{
	const std::vector< Highlight > best = matchHighlights();
	std::vector< Int > holders;
	for( size_t kind = 0; kind < best.size(); kind++ )
		holders.push_back( best[ kind ].player ? (Int)( best[ kind ].player - &s_players[ 0 ] ) : -1 );
	const std::vector< EndNote > notes = EndSteps_notes( matchSeats(), s_mvp, holders );
	std::vector< EndNoteCard > cards;
	for( size_t each = 0; each < notes.size(); each++ )
	{
		const GraphPlayer &player = s_players[ notes[ each ].seat ];
		const Int kind = notes[ each ].heading;
		const Int value = best[ kind ].player == &player ? best[ kind ].value : measuredHighlight( player, kind );
		if( value == 0 )
			continue;
		const EndNoteCard card = { player.name, fetchText( theHighlightLabels[ kind ] ), highlightText( kind, value ),
			player.portrait ? player.portrait : player.icon, player.color, player.local };
		cards.push_back( card );
	}
	return cards;
}

static EndMvp mvpFacts( void )
{
	static const Int LEAST_EMBLEM = 180;
	const GraphPlayer &player = s_players[ s_mvp ];
	EndMvp mvp;
	mvp.name = player.name;
	mvp.army = player.side;
	mvp.general = UIStyle::gamesArmy( player.army );
	mvp.picture = UIStyle::armyPicture( player.army, LEAST_EMBLEM );
	mvp.isLocal = player.local;
	const EndFigure destroyed = { "GUI:GraphValueDestroyed", measuredHighlight( player, HIGHLIGHT_DESTROYED ), END_FIGURE_MONEY };
	const EndFigure units = { "GUI:MvpUnits", player.stats[ COL_UNITS_DESTROYED ], END_FIGURE_NUMBER };
	const EndFigure zombies = { "GUI:EndZombiesKilled", player.stats[ COL_UNITS_DESTROYED ], END_FIGURE_NUMBER };
	const EndFigure time = { "GUI:EndTimeHeld", secondsHeld( player ), END_FIGURE_TIME };
	const EndFigure earned = { "GUI:GraphEarned", player.stats[ COL_EARNED ], END_FIGURE_MONEY };
	if( s_apocalypse && s_held.hasNights )
		mvp.figures = { zombies, time, earned };
	else
		mvp.figures = { destroyed, units, earned };
	mvp.isDeadliest = FALSE;
	mvp.favourite = NULL;
	mvp.favouriteCount = player.favouriteCount;
	if( player.favourite )
	{
		const BuiltThing &built = builtThing( player.favourite );
		mvp.favourite = built.image;
		mvp.favouriteName = built.name;
		mvp.favouriteVoice = built.voice;
	}
	mvp.notes = noteCards();
	return mvp;
}

/// the film that begins on the photograph behind the verdict, for one of the game's own armies: a mod's stands before another picture
static AsciiString photographFilm( void )
{
	static const struct { const char *photograph, *film; } FILMS[] = {
		{ "America_ScoreScreen", "MvpOpeningUSA" }, { "China_ScoreScreen", "MvpOpeningChina" }, { "GLA_ScoreScreen", "MvpOpeningGLA" } };
	const GraphPlayer *local = localPlayer();
	const Bool isGames = local != NULL && UIStyle::gamesArmy( local->army ).isNotEmpty();
	for( size_t each = 0; s_photograph && isGames && each < ARRAY_SIZE( FILMS ); each++ )
	{
		if( s_photograph->getName() == FILMS[ each ].photograph )
			return FILMS[ each ].film;
	}
	return AsciiString::TheEmptyString;
}

static EndStepFacts stepFacts( void )
{
	EndStepFacts facts;
	facts.layScore = layStep;
	facts.drawScore = drawStep;
	facts.isHeld = s_apocalypse && !s_watching;
	facts.held = s_held;
	facts.held.isAlone = s_players.size() < 2;
	facts.held.mode = fetchText( s_held.hasNights ? "GUI:GameModeApocalypse" : "GUI:GameModeAod" );
	if( !facts.held.isAlone )
	{
		UnicodeString players;
		players.format( fetchText( "GUI:MapPlayersChip" ), (Int)s_players.size() );
		facts.held.mode.concat( u" \u00B7 " );
		facts.held.mode.concat( players );
	}
	facts.hasMvp = s_mvp >= 0;
	if( facts.hasMvp )
		facts.mvp = mvpFacts();
	facts.isCrowded = (Int)s_players.size() > UNCROWDED_MOST;
	facts.isWon = s_outcome == OUTCOME_WON;
	facts.photograph = s_photograph;
	if( facts.isWon )
		facts.film = photographFilm();
	return facts;
}

/** Lays the panel out and shows it.  keys is how many keys ScoreScreen.cpp stood on the key row (the
	* chat key goes next to them); chat says a network match's chat is there for the foot, card that the
	* online rating card is, which the foot shows first.  After a network match the chat is open. */
void ScoreScreenGraphsShow( GameWindow *screen, Int keys, Bool chat, Bool card )
{
	s_keys = max( keys, 1 );
	s_chatAvailable = chat;
	s_cardAvailable = card;
	s_foot = card ? FOOT_CARD : chat ? FOOT_CHAT : FOOT_HIGHLIGHTS;
	prepareStandings();
	s_mvp = s_campaign || hasNoRival() ? -1 : EndSteps_mvp( matchSeats() );
	layoutPanel();
	s_panel->winHide( FALSE );
	// where nobody wins, the steps' first says how long he held
	if( s_outcome != OUTCOME_NONE && !s_apocalypse && !TheGameLogic->isInReplayGame() )
		ScoreScreenVerdict_open( screen, s_verdict, s_outcome != OUTCOME_LOST, s_photograph );
	if( !s_campaign && s_plainMission.isEmpty() )
		EndScreenSteps_open( screen, stepFacts() );
}

/// what the foot's page shows in its middle (FootShows), FOOT_NONE on the other pages
Int ScoreScreenGraphsFootShows( void )
{
	return s_tab == TAB_SUMMARY ? s_foot : FOOT_NONE;
}

/// the foot's middle on the board: where the chat, the rating card or the "game saved" line stand
void ScoreScreenGraphsFootArea( Real &x0, Real &y0, Real &x1, Real &y1 )
{
	x0 = s_footArea[ 0 ];
	y0 = s_footArea[ 1 ];
	x1 = s_footArea[ 2 ];
	y1 = s_footArea[ 3 ];
}

/// -online: the server has said what the match brought, and the foot makes room for it
void ScoreScreenGraphsShowXpStrip( void )
{
	s_hasXpStrip = TRUE;
	layoutPanel();
}

/// where that strip stands on the board; FALSE while the open page has no foot
Bool ScoreScreenGraphsXpStripArea( Real &x0, Real &y0, Real &x1, Real &y1 )
{
	x0 = s_xpStripArea[ 0 ];
	y0 = s_xpStripArea[ 1 ];
	x1 = s_xpStripArea[ 2 ];
	y1 = s_xpStripArea[ 3 ];
	return s_tab == TAB_SUMMARY && s_plainMission.isEmpty();
}

/// TRUE while the Summary is the open page
Bool ScoreScreenGraphsSummaryOpen( void )
{
	return s_tab == TAB_SUMMARY;
}

/// -online: the header's facts as key words them, its two %ls the format and the length ("Ranked 1v1 ·
/// 14:32"); before the panel is shown.  The key is a literal and outlives the screen.
void ScoreScreenGraphsSubtitle( const char *key )
{
	s_subtitleKey = key;
	s_prepared = FALSE;
}

/// a co-op mission's end: the page shows the verdict and this name alone; before the panel is shown
void ScoreScreenGraphsPlain( const UnicodeString &mission )
{
	s_plainMission = mission;
}

/// retail's picture of the army the player fought with, which the page stands on; before the panel is shown
void ScoreScreenGraphsPhotograph( const Image *picture )
{
	s_photograph = picture;
}

void ScoreScreenGraphsShutdown( void )
{
	clearContent();
	TheWindowManager->winDestroy( s_panel );
	s_panel = NULL;
	s_players.clear();
	s_order.clear();
	s_prepared = FALSE;
	s_mapImage = NULL;
}

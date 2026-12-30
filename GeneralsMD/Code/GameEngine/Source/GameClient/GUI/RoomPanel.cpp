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

// FILE: RoomPanel.cpp ////////////////////////////////////////////////////////////////////////////
//
// A room's side bar and what opens beside it.  See RoomPanel.h.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include <algorithm>
#include <map>
#include <vector>

#include "Common/MultiplayerSettings.h"
#include "Common/PlayerTemplate.h"
#include "Common/RandomMapGenerator.h"
#include "GameClient/DirectStrikeLayout.h"
#include "GameClient/Display.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/MapDownloads.h"
#include "GameClient/MapPicker.h"
#include "GameClient/MapUtil.h"
#include "GameClient/MissionsPage.h"
#include "GameClient/Mouse.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/RoomPanel.h"
#include "GameClient/SoloShell.h"
#include "GameClient/UIStyle.h"
#include "GameLogic/AI.h"
#include "GameNetwork/GUIUtil.h"
#include "GameNetwork/RoomPicks.h"
#include "GameNetwork/GameSpy/LobbyUtils.h"
#include "GameNetwork/Online/OnlineQueues.h"
#include "Lib/Clock.h"

static const Int NO_TEAM = -1;
static const Int WATCHERS = -2;									///< the observers' group in the list of seats, no team of the room's

enum RoomOpened { OPENED_NOTHING, OPENED_SEAT, OPENED_PLAYERS, OPENED_MAP, OPENED_RULES };
/// the page's tabs, in the order of what they open
enum { ROOM_PAGE_PLAYERS, ROOM_PAGE_MAP, ROOM_PAGE_RULES, ROOM_PAGES };
/// the drop-down boxes; a rule's is COMBO_RULE and the rule
enum { COMBO_NONE = -1, COMBO_LEVEL, COMBO_PERSONA, COMBO_HANDICAP, COMBO_FOLDER, COMBO_RULE };
/// the maps' drop-down box, top to bottom: the map lists, then the random maps
enum { FOLDER_OFFICIAL = MAP_FOLDER_OFFICIAL, FOLDER_REFORGED = MAP_FOLDER_REFORGED, FOLDER_UNOFFICIAL = MAP_FOLDER_USER, FOLDER_RANDOM };

struct Choice
{
	Int value;
	UnicodeString words;
};
struct PlacedSeat
{
	Int seat;
	Real top;						///< in the list's column, at 1080
	Bool heads;					///< its team's name stands over it
};

static GameWindow *s_pane = NULL;
static GameWindow *s_search = NULL;							///< the maps' search field
static const RoomPanelActions *s_actions = NULL;
static RoomPanelFacts s_facts;
static UnsignedInt s_since = 0;									///< when the bar began to slide in
static RoomOpened s_opened = OPENED_NOTHING;
static Int s_openedSeat = -1;
static Int s_armyMod = -1;											///< whose armies a seat's card shows, -1 for the game's own
static Int s_firstSeat = 0;
static std::vector<PlacedSeat> s_placed;				///< the seats in sight, as they were drawn
static IRegion2D s_openedBox;										///< where the card or the page stands
static Int s_combo = COMBO_NONE;
static IRegion2D s_comboBox;										///< the open drop-down box's field
static IRegion2D s_choicesBox;									///< and its list
static Int s_firstChoice = 0;
static Int s_folder = FOLDER_OFFICIAL;
static Int s_firstTile = 0;											///< the first map in sight, the first of its row
static std::vector<AsciiString> s_maps;					///< the folder's maps the room fits on and the search finds
static std::vector<AsciiString> s_offers;				///< and the ones of the site's that would come with a download
static AsciiString s_mapsFor;										///< what the two were made for
static Int s_shelfFor = -1;											///< and the site's maps as they stood then
static AsciiString s_awaited;										///< a map he picked that is still on its way
static AsciiString s_awaitedOver;								///< and the room's own then: another one ends the wait
static IRegion2D s_mapsBox;											///< where the maps were drawn last, empty while they are not
static AsciiString s_mapSeen;										///< a skirmish's map a pass ago
static Int s_filling = SLOT_OPEN;								///< who takes the empty seats, while no seat is empty to say it
static Int s_countHeld = 0;											///< the players' slider while the button is down on it, 0 for not

RoomPanelFacts::RoomPanelFacts() : game( NULL ), isSkirmish( FALSE ), isListed( FALSE ), hostMode( HOST_MODE_CLASSIC ), serverPing( -1 ), locked( FALSE ), hosting( FALSE ),
	mayWatch( FALSE ), rulesFixed( FALSE ), seatOpen( FALSE ), keyLive( FALSE ), hasPresets( FALSE )
{
	std::fill( std::begin( seatPing ), std::end( seatPing ), -1 );
	std::fill( std::begin( seatFetch ), std::end( seatFetch ), -1 );
}

//-------------------------------------------------------------------------------------------------
// What the room is.
//-------------------------------------------------------------------------------------------------

/// the mode makes the map itself: there is none to pick
static Bool modeMakesMap( void )
{
	return LobbyMapMode( s_facts.game->getMap() ) != HOST_MODE_CLASSIC;
}

/// every rule is there to pick, on a page of its own; a mode's few stand on a card
static Bool rulesFillPage( void )
{
	return !modeMakesMap() && s_facts.game->getDeathmatchTarget() <= 0;
}

static Bool isDirectStrike( void )
{
	return IsDirectStrikeMap( s_facts.game->getMap() );
}

static Bool teamsAreFixed( void )
{
	const AsciiString map = s_facts.game->getMap();
	return isDirectStrike() || IsAodMap( map ) || IsApocalypseMap( map );
}

/// a skirmish may be played on a mission's map, by the player alone
static Bool isMissionMap( void )
{
	const MapMetaData *map = TheMapCache->findMap( s_facts.game->getMap() );
	return map != NULL && !map->m_isMultiplayer;
}

/// two players on a mission: its script sets the armies, the money and every rule, so there is nothing to pick
static Bool isCoop( void )
{
	return s_facts.game->getCoopKind() > 0;
}

/// the host divides the room anew: not where a mode or a rule fixes who plays
static Bool playersMayChange( void )
{
	if (s_facts.isSkirmish)
		return !teamsAreFixed() && !isMissionMap();
	return s_facts.hosting && rulesFillPage() && !isCoop() && !s_facts.game->getCaptain() && !s_facts.game->getSmallMap();
}

static Bool takesComputers( void )
{
	const AsciiString map = s_facts.game->getMap();
	return !IsAodMap( map ) && !IsApocalypseMap( map ) && !isMissionMap() && !s_facts.game->getSmallMap();
}

static const GameSlot &slotOf( Int seat )
{
	return *s_facts.game->getConstSlot( seat );
}

static Int mySeat( void )
{
	return s_facts.isListed ? -1 : s_facts.game->getLocalSlotNum();
}

/// the seats that are not closed, team by team, then the ones on none, then the observers' with the taken ones first
static std::vector<Int> seatsInOrder( std::vector<Int> &teamOf )
{
	Int seatOf[ MAX_SLOTS ], slotAt[ DSLOBBY_SEATS ];
	const Bool lanes = isDirectStrike();		// a lane's seat stands with its team whoever has it
	if (lanes)
		DirectStrikeSeats( s_facts.game, seatOf, slotAt );
	std::vector<Int> order;
	teamOf.assign( MAX_SLOTS, NO_TEAM );
	for (Int seat = 0; seat < MAX_SLOTS; ++seat)
	{
		if (slotOf( seat ).getState() == SLOT_CLOSED)
			continue;
		if (slotOf( seat ).isWatching())
			teamOf[ seat ] = WATCHERS;
		else
			teamOf[ seat ] = lanes && seatOf[ seat ] >= 0 ? DirectStrikeLobby_team( seatOf[ seat ] ) : slotOf( seat ).getTeamNumber();
		order.push_back( seat );
	}
	const auto placeOf = [ &teamOf ]( Int seat )
	{
		enum { AFTER_TEAMS = MAX_SLOTS, AFTER_PLAYERS, AFTER_OBSERVERS };
		if (teamOf[ seat ] == WATCHERS)
			return slotOf( seat ).isOpen() ? (Int)AFTER_OBSERVERS : (Int)AFTER_PLAYERS;
		return teamOf[ seat ] == NO_TEAM ? (Int)AFTER_TEAMS : teamOf[ seat ];
	};
	std::stable_sort( order.begin(), order.end(), [ &placeOf ]( Int a, Int b ) { return placeOf( a ) < placeOf( b ); } );
	return order;
}

static Int openSeatCount( void )
{
	return RoomSeatCount( s_facts.game );
}

/// that seat's card has something on it for this player
static Bool seatHasCard( Int seat )
{
	const GameSlot &slot = slotOf( seat );
	if (!slot.isOccupied())
		return FALSE;
	if (slot.isAI())
		return s_facts.hosting;
	return seat == mySeat() ? s_facts.seatOpen && !isCoop() : s_facts.hosting || s_actions->profile != NULL;
}

/// the seat as he sees it: grey and "Random" for no colour, a pool's armies for no army
static UnicodeString armyWords( Int playerTemplate )
{
	if (playerTemplate == PLAYERTEMPLATE_OBSERVER)
		return TheGameText->fetch( "GUI:Observer" );
	return playerTemplate >= 0 ? RoomArmyName( playerTemplate ) : TheGameText->fetch( "GUI:Random" );
}

static UnicodeString levelWords( Int pick )
{
	return pick > SLOT_TAKEOVER ? SlotStateName( SLOT_BRUTAL_AI, pick ) : SlotStateName( (SlotState)pick );
}

static UnicodeString personaWords( Int persona )
{
	AsciiString label;
	label.format( "GUI:AIPersona%s", aiPersonalityName( (AIPersonality)persona ) );
	return TheGameText->fetch( label );
}

static UnicodeString counted( const char *label, Int count )
{
	UnicodeString words;
	words.format( TheGameText->fetch( label ).str(), count );
	return words;
}

static UnicodeString plainNumber( Int number )
{
	UnicodeString words;
	words.format( u"%d", number );
	return words;
}

static UnicodeString joined( const UnicodeString &first, const WideChar *between, const UnicodeString &second )
{
	UnicodeString words = first;
	words.concat( between );
	words.concat( second );
	return words;
}

std::vector<RoomStartPick> RoomStartPicks( const GameInfo *game, Int spot )
{
	const Int me = game->getLocalSlotNum();
	const Bool hosting = game->amIHost();
	const auto isHis = [ game, me, hosting ]( Int seat )
	{
		return seat == me || ( hosting && game->getConstSlot( seat )->isAI() );
	};
	// the first of his seats from there on with no start of its own; a guest has only the one
	const auto nextWithout = [ game, me, hosting, isHis ]( Int from )
	{
		for (Int seat = from; hosting && seat < MAX_SLOTS; ++seat)
			if (isHis( seat ) && game->getConstSlot( seat )->getStartPos() == -1
				&& game->getConstSlot( seat )->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER)
				return seat;
		return -1;
	};
	std::vector<RoomStartPick> picks;
	for (Int seat = 0; seat < MAX_SLOTS; ++seat)
	{
		const GameSlot *slot = game->getConstSlot( seat );
		if (!slot->isOccupied() || slot->getStartPos() != spot)
			continue;
		if (!isHis( seat ))
			return picks;
		const RoomStartPick gone = { seat, -1 };
		picks.push_back( gone );
		const RoomStartPick taken = { nextWithout( seat + 1 ), spot };
		if (taken.seat >= 0)
			picks.push_back( taken );
		return picks;
	}
	RoomStartPick taken = { nextWithout( 0 ), spot };
	if (taken.seat < 0 && game->getConstSlot( me )->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER)
		taken.seat = me;
	for (Int seat = 0; hosting && taken.seat < 0 && seat < MAX_SLOTS; ++seat)
		if (game->getConstSlot( seat )->isAI())
			taken.seat = seat;
	if (taken.seat >= 0)
		picks.push_back( taken );
	return picks;
}

//-------------------------------------------------------------------------------------------------
// The picks.
//-------------------------------------------------------------------------------------------------

/// a pick that stands: a host's is everybody's now, a guest's is his host's to grant
static void tell( const char *field, Int value, Bool isAnew = TRUE )
{
	if (s_facts.hosting)
		s_actions->changed( isAnew );
	else
		s_actions->ask( field, value );
}

static void pickArmy( Int seat, Int playerTemplate )
{
	if (RoomPickArmy( s_facts.game, seat, playerTemplate ))
		tell( "PlayerTemplate", playerTemplate );
}

static void pickTeam( Int seat, Int team )
{
	if (RoomPickTeam( s_facts.game, seat, team ))
		tell( "Team", team );
}

static void pickStart( Int seat, Int spot )
{
	if (RoomPickStart( s_facts.game, seat, spot ))
		tell( "StartPos", spot );
}

static void pickOccupant( Int seat, Int pick )
{
	if (slotOf( seat ).isHuman())
		s_actions->kick( seat );
	if (RoomPickOccupant( s_facts.game, seat, pick ))
		s_actions->changed( TRUE );
}

//-------------------------------------------------------------------------------------------------
// Measures.  The bar is one column with what opens to its left.
//-------------------------------------------------------------------------------------------------

static const Int COLUMN = HOME_BAR_COLUMN;
static const Int PAD = 16;

struct Measures
{
	Int nameAt, modeAt, cellsTop, cellsFoot;				///< the first column, from its top
	Int listHead, listTop, listFoot;								///< the seats'
	Int leaveTop, leaveFoot;
	Int control, controlGap;												///< a key or a drop-down box, and what follows it
	Int armiesAcross, modArmiesAcross;							///< with no mod loaded, and beside the mods' tabs
	Int armyTall, colorTall, rulePitch, tileTall, tilePitch;
};

static const Measures &measures( void )
{
	static const Measures DESKTOP = { 112, 140, 162, 218, 240, 258, 776, 784, 820, 32, 12, 6, 8, 66, 28, 42, 96, 130 };
	return DESKTOP;
}

static Int xIn( const IRegion2D &box, Real x )
{
	return homeIn( box, x, 0, 0, 0 ).lo.x;
}

static Int yIn( const IRegion2D &box, Real y )
{
	return homeIn( box, 0, y, 0, 0 ).lo.y;
}

static Real widthOf( const IRegion2D &box )
{
	return homeUnits( box.hi.x - box.lo.x );
}

static Int middleOf( const IRegion2D &box )
{
	return ( box.lo.y + box.hi.y ) / 2;
}

static Int centreOf( const IRegion2D &box )
{
	return ( box.lo.x + box.hi.x ) / 2;
}

/// the bar's column at the screen's right edge
static IRegion2D columnBox( Int slide )
{
	enum { SCREEN_FOOT = 1080 };
	IRegion2D column = homeRect( PLAY_LEFT, HOME_BAR_TOP, PLAY_RIGHT, SCREEN_FOOT );
	column.lo.x += slide;
	column.hi.x += slide;
	return column;
}

//-------------------------------------------------------------------------------------------------
// Small parts.
//-------------------------------------------------------------------------------------------------

static void drawPickedEdge( const IRegion2D &at, Bool picked, Bool hovered, Color color = UIStyle::ACTIVE )
{
	homeEdge( at, picked ? color : hovered ? UIStyle::EDGE_LIT : UIStyle::FRAME );
	if (!picked)
		return;
	const IRegion2D inner = { { at.lo.x + 1, at.lo.y + 1 }, { at.hi.x - 1, at.hi.y - 1 } };
	homeEdge( inner, color );
}

static void drawMark( Int centre, Int middle, HomeMark mark, Color color, Real larger = 1.0f )
{
	const IRegion2D at = { { centre, middle }, { centre, middle } };
	homeMark( at, mark, color, larger );
}

/// a heading and a thin line after it to the box's right edge
static void drawRule( const IRegion2D &box, Real left, Real right, Real y )
{
	const IRegion2D line = homeIn( box, left, y, right, y );
	homeFill( { { line.lo.x, line.lo.y }, { line.hi.x, line.lo.y + 1 } }, UIStyle::FRAME );
}

static void drawArmy( Int playerTemplate, const IRegion2D &at )
{
	if (const Image *face = homeArmyPortrait( playerTemplate ))
		UIStyle::coverImage( face, at.lo.x, at.lo.y, at.hi.x - at.lo.x, at.hi.y - at.lo.y );
	else if (playerTemplate != PLAYERTEMPLATE_OBSERVER)
		homeWords( UnicodeString( u"?" ), homeFont( UIStyle::MENU_TEXT_KEY, TRUE ), centreOf( at ), middleOf( at ), UIStyle::MUTED, HOME_CENTRE );
}

static void fold( Int )
{
	s_actions->folded();
}

static void closeOpened( Int )
{
	s_opened = OPENED_NOTHING;
	s_combo = COMBO_NONE;
}

static Int folderNow( void )
{
	if (isGeneratedMapPath( s_facts.game->getMap() ))
		return FOLDER_RANDOM;
	if (isReforgedMapPath( s_facts.game->getMap() ))
		return FOLDER_REFORGED;
	const MapMetaData *map = TheMapCache->findMap( s_facts.game->getMap() );
	return map && !map->m_isOfficial ? FOLDER_UNOFFICIAL : FOLDER_OFFICIAL;
}

//-------------------------------------------------------------------------------------------------
// Maps on their way from the site.
//-------------------------------------------------------------------------------------------------

/// the map he picked that is still coming, or a guest's room's, NULL while there is nothing to wait for
static const MapDownload *comingMap( void )
{
	const MapDownload *map = MapDownloadOf( s_awaited.isEmpty() ? s_facts.game->getMap() : s_awaited );
	return map && map->state == MAP_COMING ? map : NULL;
}

static UnicodeString withPercent( const char *label, Int percent )
{
	UnicodeString words;
	words.format( TheGameText->fetch( label ).str(), UIStyle::percentText( percent ).str() );
	return words;
}

/// "0,5 MB", or "0,3 / 0,5 MB" while it comes
static UnicodeString sizeWords( Real megabytes, Int percent = -1 )
{
	UnicodeString size = UIStyle::tenthsText( megabytes ), words;
	if (percent >= 0)
		size = joined( UIStyle::tenthsText( megabytes * percent / 100.0f ), u" / ", size );
	words.format( TheGameText->fetch( "GUI:MapMegabytes" ).str(), size.str() );
	return words;
}

/// how far something is, along the foot of its box
static void drawFetchBar( const IRegion2D &box, Int percent, Real tall )
{
	const IRegion2D track = { { box.lo.x, box.hi.y - homePx( tall ) }, box.hi };
	homeFill( track, GameMakeColor( 0, 0, 0, 200 ) );
	homeFill( track, UIStyle::GRID );
	homeFill( { track.lo, { track.lo.x + ( track.hi.x - track.lo.x ) * percent / 100, track.hi.y } }, UIStyle::EDGE_LIT );
}

static void open( RoomOpened opened )
{
	closeOpened( 0 );
	s_opened = opened;
	if (s_facts.isSkirmish)
		return;		// its maps are always open
	s_firstTile = 0;
	s_folder = folderNow();
	if (s_search)
		GadgetTextEntrySetText( s_search, UnicodeString::TheEmptyString );
}

static void pressBeside( Int )
{
	if (!roomPanelEscape() && s_actions->folded)
		fold( 0 );
}

//-------------------------------------------------------------------------------------------------
// The drop-down boxes.  One list is open at a time, drawn after everything else.
//-------------------------------------------------------------------------------------------------

Bool RoomOffersTakeover( Bool skirmish, Bool computers, Bool directStrike )
{
	return skirmish && computers && !directStrike;
}

Bool RoomShowsPersona( const GameSlot &slot, Bool directStrike )
{
	return !directStrike && !slot.isTakeover();
}

static std::vector<Choice> choicesOf( Int combo )
{
	std::vector<Choice> choices;
	const auto add = [ &choices ]( Int value, const UnicodeString &words )
	{
		const Choice choice = { value, words };
		choices.push_back( choice );
	};
	switch (combo)
	{
		case COMBO_LEVEL:
			if (RoomOffersTakeover( s_facts.isSkirmish, takesComputers(), isDirectStrike() ))
				add( SLOT_TAKEOVER, levelWords( SLOT_TAKEOVER ) );
			add( SLOT_EASY_AI, levelWords( SLOT_EASY_AI ) );
			add( SLOT_MED_AI, levelWords( SLOT_MED_AI ) );
			add( SLOT_BRUTAL_AI, levelWords( SLOT_BRUTAL_AI ) );
			for (Int level = 0; level < AI_LEVELS_ABOVE_HARD; ++level)
				add( AILevelAboveHardRating[ level ], levelWords( AILevelAboveHardRating[ level ] ) );
			add( SLOT_CLOSED, levelWords( SLOT_CLOSED ) );
			break;
		case COMBO_PERSONA:
			for (Int persona = 0; persona < AIPERSONA_COUNT; ++persona)
				if (aiPersonalityOffered( (AIPersonality)persona ) == persona)
					add( persona, personaWords( persona ) );
			break;
		case COMBO_HANDICAP:
			for (Int percent = HANDICAP_FULL; percent >= HANDICAP_STEP; percent -= HANDICAP_STEP)
				add( percent, UIStyle::percentText( percent ) );
			break;
		case COMBO_FOLDER:
			add( FOLDER_OFFICIAL, TheGameText->fetch( "GUI:SystemMaps" ) );
			if (!s_facts.rulesFixed)		// a game for the record is played on the game's own maps
			{
				add( FOLDER_REFORGED, TheGameText->fetch( "GUI:ReforgedMaps" ) );
				add( FOLDER_UNOFFICIAL, TheGameText->fetch( "GUI:UserMaps" ) );
				add( FOLDER_RANDOM, TheGameText->fetch( "GUI:Random" ) );
			}
			break;
		default:
		{
			const RoomRule rule = (RoomRule)( combo - COMBO_RULE );
			const std::vector<Int> values = RoomRuleChoices( s_facts.game, rule );
			for (size_t i = 0; i < values.size(); ++i)
				add( values[ i ], RoomRuleWords( rule, values[ i ] ) );
			break;
		}
	}
	return choices;
}

static void pressChoice( Int index )
{
	const Int combo = s_combo;
	const Int value = choicesOf( combo )[ index ].value;
	s_combo = COMBO_NONE;
	switch (combo)
	{
		case COMBO_LEVEL:
			pickOccupant( s_openedSeat, value );
			break;
		case COMBO_PERSONA:
			if (RoomPickPersona( s_facts.game, s_openedSeat, value ))
				s_actions->changed( TRUE );
			break;
		case COMBO_HANDICAP:
			if (RoomPickHandicap( s_facts.game, s_openedSeat, value ))
				tell( "Handicap", value );
			break;
		case COMBO_FOLDER:
			s_folder = value;
			s_firstTile = 0;
			break;
		default:
			if (RoomRuleValue( s_facts.game, (RoomRule)( combo - COMBO_RULE ) ) == value)
				break;
			RoomRuleSet( s_facts.game, (RoomRule)( combo - COMBO_RULE ), value );
			s_actions->changed( TRUE );
			break;
	}
}

static void pressCombo( Int combo )
{
	s_combo = s_combo == combo ? (Int)COMBO_NONE : combo;
	s_firstChoice = 0;
}

static void drawCombo( const IRegion2D &at, Int combo, const UnicodeString &words, Bool live )
{
	enum { INDENT = 12 };
	const Bool hovered = live && homeHovered( s_pane, at );
	homeFill( at, GameMakeColor( 0, 0, 0, 170 ) );
	homeEdge( at, hovered || s_combo == combo ? UIStyle::EDGE_LIT : UIStyle::EDGE );
	Int right = at.hi.x;
	if (live)
	{
		const IRegion2D caret = { { at.hi.x - ( at.hi.y - at.lo.y ), at.lo.y }, at.hi };
		UIStyle::caretBlock( caret, hovered );
		right = caret.lo.x;
		homeCell( s_pane, at, pressCombo, combo );
	}
	const Int left = at.lo.x + homePx( (Real)INDENT );
	homeWords( words, homeFont( UIStyle::MENU_TEXT_HINT ), left, middleOf( at ), live ? UIStyle::INK : UIStyle::MUTED, HOME_LEFT, right - left - homePx( 6.0f ) );
	if (s_combo == combo)
		s_comboBox = at;
}

static void scrollChoices( Int first )
{
	s_firstChoice = first;
}

enum { OPENED_TOP = 18, OPENED_FOOT = 486 };		///< what opens beside the bar, from the bar's top, clear of the chat under it

/// a skirmish has no chat: what opens there may reach down to START's foot
static Int openedFoot( void )
{
	return s_facts.isSkirmish ? PLAY_BOTTOM - HOME_BAR_TOP : OPENED_FOOT;
}

/// the open box's list: under it, or over it where there is more room, as long as fits and then it scrolls.  The chat's
/// window stands over this one and would take the clicks of what hangs down to it
static void drawChoices( void )
{
	enum { INDENT = 12, BAR = 12 };
	const std::vector<Choice> choices = choicesOf( s_combo );
	const Int tall = homePx( (Real)measures().control ), all = (Int)choices.size();
	const IRegion2D pane = homeWindowBox( s_pane );
	const Int foot = yIn( pane, (Real)openedFoot() );
	const Int under = ( foot - s_comboBox.hi.y ) / tall, over = ( s_comboBox.lo.y - pane.lo.y ) / tall;
	const Int shown = min( all, max( under, over ) );
	s_firstChoice = max( 0, min( s_firstChoice, all - shown ) );
	s_choicesBox = s_comboBox;
	if (shown <= under)
	{
		s_choicesBox.lo.y = s_comboBox.hi.y;
		s_choicesBox.hi.y = s_comboBox.hi.y + shown * tall;
	}
	else
	{
		s_choicesBox.hi.y = s_comboBox.lo.y;
		s_choicesBox.lo.y = s_comboBox.lo.y - shown * tall;
	}
	homeFill( s_choicesBox, UIStyle::CARD );
	homeFill( s_choicesBox, UIStyle::CARD );
	for (Int i = 0; i < shown; ++i)
	{
		const Choice &choice = choices[ s_firstChoice + i ];
		const IRegion2D row = { { s_choicesBox.lo.x, s_choicesBox.lo.y + i * tall }, { s_choicesBox.hi.x, s_choicesBox.lo.y + ( i + 1 ) * tall } };
		const Bool hovered = homeHovered( s_pane, row );
		if (hovered)
			homeFill( row, UIStyle::withAlpha( UIStyle::EDGE, 110 ) );
		const Int left = row.lo.x + homePx( (Real)INDENT );
		homeWords( choice.words, homeFont( UIStyle::MENU_TEXT_HINT ), left, middleOf( row ), hovered ? UIStyle::ACTIVE : UIStyle::INK, HOME_LEFT,
			row.hi.x - left - homePx( (Real)BAR ) );
		homeCell( s_pane, row, pressChoice, s_firstChoice + i );
	}
	homeEdge( s_choicesBox, UIStyle::EDGE_LIT );
	if (shown < all)
	{
		const IRegion2D track = { { s_choicesBox.hi.x - homePx( 7.0f ), s_choicesBox.lo.y + homePx( 3.0f ) },
			{ s_choicesBox.hi.x - homePx( 3.0f ), s_choicesBox.hi.y - homePx( 3.0f ) } };
		homeScrollBar( track, s_firstChoice, s_firstChoice + shown, all, s_pane, scrollChoices );
	}
}

//-------------------------------------------------------------------------------------------------
// The bar: its head, the two cells and the seats.
//-------------------------------------------------------------------------------------------------

static void drawHead( const IRegion2D &column )
{
	enum { HEAD_AT = 20, WIDEST_NAME = 360, LOCK = 15, ALONE_LOWER = 30 };
	const Int lower = s_facts.isSkirmish && !takesComputers() ? ALONE_LOWER : 0;		// no cells follow
	const char *caption = s_facts.isSkirmish ? "GUI:Skirmish" : s_facts.isListed ? "GUI:LobbyPickedGame"
		: s_facts.server.isEmpty() ? "GUI:RoomLanGame" : "GUI:RoomWord";
	homeCapitals( TheGameText->fetch( caption ), column.lo.x, yIn( column, HEAD_AT ), UIStyle::INK );
	Int right = column.hi.x;
	GameFont *hint = homeFont( UIStyle::MENU_TEXT_HINT );
	if (s_facts.serverPing >= 0)
	{
		UnicodeString ping;
		ping.format( u"%d ms", s_facts.serverPing );
		right -= homeWords( ping, hint, right, yIn( column, HEAD_AT ), UIStyle::INK, HOME_RIGHT ) + homePx( 32.0f );
		homePingBars( right, yIn( column, HEAD_AT - 1 ), s_facts.serverPing );
		right -= homePx( 10.0f );
	}
	homeWords( s_facts.server, hint, right, yIn( column, HEAD_AT ), UIStyle::INK, HOME_RIGHT );

	const Int wide = homeWords( s_facts.name, homeFont( UIStyle::MENU_TEXT_BOX_TITLE, TRUE ), column.lo.x, yIn( column, (Real)measures().nameAt + lower ),
		UIStyle::INK, HOME_LEFT, homePx( (Real)WIDEST_NAME ), TRUE );
	if (s_facts.locked)
		homeLock( column.lo.x + wide + homePx( 18.0f ) - homePx( LOCK / 2.0f ), yIn( column, (Real)measures().nameAt - 2 ) );
	homeWords( s_facts.mode, homeFont( UIStyle::MENU_TEXT_BODY ), column.lo.x, yIn( column, (Real)measures().modeAt + lower ), UIStyle::INK, HOME_LEFT,
		column.hi.x - column.lo.x );
}

struct RoomCell
{
	Color tint;
	UnicodeString words, line;
	Bool opened;
	HomePress press;					///< NULL: nothing to open
	Bool pictured;
};

static void drawCell( const IRegion2D &at, const RoomCell &cell )
{
	enum { ART = 92, ART_FADE = 72, INDENT = 12, INDENT_MARKED = 28, MARK_AT = 13, WORDS_AT = 19, LINE_AT = 40 };
	const Bool hovered = cell.press && homeHovered( s_pane, at );
	homeFill( at, cell.tint );
	if (cell.pictured)
	{
		const AsciiString map = s_facts.game->getMap();
		IRegion2D art = { { at.hi.x - homePx( (Real)ART ), at.lo.y }, at.hi };
		const Image *preview = isGeneratedMapPath( map ) ? NULL : homeMapPicture( map );
		if (preview)
			UIStyle::coverImage( preview, art.lo.x, art.lo.y, art.hi.x - art.lo.x, art.hi.y - art.lo.y );
		else if (modeMakesMap())
			DrawGameModePicture( s_facts.hostMode, art );
		if (preview || modeMakesMap())
		{
			art.hi.x = art.lo.x + homePx( (Real)ART_FADE );
			homeFade( art, 255, 0, TRUE, cell.tint );
		}
	}
	if (cell.opened)
		homeFill( at, UIStyle::withAlpha( UIStyle::EDGE, 110 ) );
	homeEdge( at, cell.opened ? UIStyle::ACTIVE : hovered ? UIStyle::EDGE_LIT : UIStyle::FRAME );
	const Int left = xIn( at, cell.press ? (Real)INDENT_MARKED : (Real)INDENT ), room = at.hi.x - left - homePx( 6.0f );
	if (cell.press)
	{
		drawMark( xIn( at, MARK_AT ), middleOf( at ), HOME_MARK_BACK, cell.opened ? UIStyle::ACTIVE : UIStyle::INK );
		homeCell( s_pane, at, cell.press );
	}
	homeWords( cell.words, homeFont( HOME_TAB_TEXT, TRUE ), left, cell.line.isEmpty() ? middleOf( at ) : yIn( at, WORDS_AT ), UIStyle::INK, HOME_LEFT, room );
	homeWords( cell.line, homeFont( UIStyle::MENU_TEXT_LABEL ), left, yIn( at, LINE_AT ), UIStyle::INK, HOME_LEFT, room );
}

static void toggle( RoomOpened opened )
{
	const Bool wasOpen = s_opened == opened;
	closeOpened( 0 );
	if (!wasOpen)
		open( opened );
}

static void pressMap( Int )
{
	toggle( OPENED_MAP );
}

static void pressRules( Int )
{
	toggle( OPENED_RULES );
}

static UnicodeString ruleWords( RoomRule rule )
{
	return RoomRuleWords( rule, RoomRuleValue( s_facts.game, rule ) );
}

static const WideChar *const DOT = u" \u00B7 ";

static void modeRuleLines( UnicodeString &first, UnicodeString &second )
{
	const GameInfo *game = s_facts.game;
	const AsciiString map = game->getMap();
	if (isDirectStrike())
	{
		first = joined( ruleWords( ROOM_RULE_SPEED ), DOT, ruleWords( ROOM_RULE_TEAM_SIZE ) );
		second = game->getDirectStrikeMixed() ? TheGameText->fetch( "GUI:DirectStrikeMixed" ) : UnicodeString::TheEmptyString;
		return;
	}
	first = joined( ruleWords( ROOM_RULE_CASH ), DOT, ruleWords( ROOM_RULE_SPEED ) );
	if (IsAodMap( map ))
	{
		first = ruleWords( ROOM_RULE_SPEED );
		second = ruleWords( ROOM_RULE_AOD_LEVEL );
	}
	else if (IsKothMap( map ) || game->getDeathmatchTarget() > 0)
		second = RoomRuleValue( game, ROOM_RULE_MINUTES ) > 0 ? joined( ruleWords( ROOM_RULE_POINTS ), DOT, ruleWords( ROOM_RULE_MINUTES ) )
			: joined( TheGameText->fetch( RoomRuleLabel( game, ROOM_RULE_POINTS ) ), u" ", ruleWords( ROOM_RULE_POINTS ) );
	else if (game->getPeaceTime() > 0)
		second = counted( "GUI:PeaceTimeFormat", game->getPeaceTime() );
	else if (game->getSuperweaponRestriction() != SUPERWEAPONS_ALLOW)
		second = TheGameText->fetch( game->getSuperweaponRestriction() == SUPERWEAPONS_NONE ? "GUI:SuperweaponsNone" : "GUI:SuperweaponsLimit" );
	else
		second = TheGameText->fetch( game->getProRules() ? "GUI:ProRules" : "GUI:SuperweaponsAllow" );
}

/// the rules in two lines: what is played for and how fast, then what sets this room apart most, cheats before all
static void ruleLines( UnicodeString &first, UnicodeString &second )
{
	modeRuleLines( first, second );
	if (!s_facts.game->getCheats())
		return;
	const UnicodeString cheats = TheGameText->fetch( "GUI:CheatPanelTitle" );
	second = second.isEmpty() ? cheats : joined( cheats, DOT, second );
}

static void pressPlayers( Int )
{
	toggle( OPENED_PLAYERS );
}

static void drawCells( const IRegion2D &column )
{
	enum { GAP = 8 };
	const Real top = (Real)measures().cellsTop, foot = (Real)measures().cellsFoot, half = ( COLUMN - GAP ) / 2.0f;
	if (isCoop())		// a listed one's name is its mission already
	{
		const GameInfo *game = s_facts.game;
		RoomCell cell;
		cell.tint = GameMakeColor( 12, 26, 44, 255 );
		cell.words = CoopMissionLabel( game->getCoopKind(), game->getCoopCampaign(), game->getCoopMission(), game->getCoopDifficulty(), game->getCoopGeneral() );
		cell.opened = cell.pictured = FALSE;
		cell.press = NULL;
		if (!s_facts.isListed)
			drawCell( homeIn( column, 0, top, COLUMN, foot ), cell );
		return;
	}
	if (s_facts.isListed)		// nothing opens: the rules in a line
	{
		enum { LINE_AT = 18 };
		UnicodeString first, second;
		ruleLines( first, second );
		homeWords( second.isEmpty() ? first : joined( first, u" \u00B7 ", second ), homeFont( UIStyle::MENU_TEXT_HINT ), column.lo.x, yIn( column, top + LINE_AT ),
			UIStyle::MUTED, HOME_LEFT, column.hi.x - column.lo.x );
		return;
	}
	if (s_facts.isSkirmish)		// its map and rules stand beside the bar: who plays against whom, both on one page
	{
		RoomCell cell;
		cell.tint = GameMakeColor( 12, 26, 44, 255 );
		cell.words = soloTeamsOf( *s_facts.game );
		cell.line = TheGameText->fetch( "GUI:RoomTeams" );
		cell.opened = s_opened == OPENED_PLAYERS;
		cell.press = playersMayChange() ? pressPlayers : NULL;
		cell.pictured = FALSE;
		drawCell( homeIn( column, 0, top, half, foot ), cell );
		cell.tint = GameMakeColor( 14, 18, 34, 255 );
		cell.words = soloOpponents( *s_facts.game );
		cell.line = TheGameText->fetch( "GUI:SoloOpponents" );
		drawCell( homeIn( column, COLUMN - half, top, COLUMN, foot ), cell );
		return;
	}
	const Bool pick = !modeMakesMap();
	RoomCell map;
	map.tint = GameMakeColor( 12, 26, 44, 255 );
	map.words = isDirectStrike() ? TheGameText->fetch( "GUI:DirectStrikeMap" )
		: isGeneratedMapPath( s_facts.game->getMap() ) ? TheGameText->fetch( "GUI:RandomMapName" ) : homeMapName( s_facts.game->getMap() );
	map.line = counted( "GUI:RoomMapPlayers", openSeatCount() );
	map.opened = s_opened == OPENED_MAP;
	map.press = pick ? pressMap : NULL;
	map.pictured = TRUE;
	drawCell( homeIn( column, 0, top, half, foot ), map );
	RoomCell rules;
	rules.tint = GameMakeColor( 14, 18, 34, 255 );
	ruleLines( rules.words, rules.line );
	rules.opened = s_opened == OPENED_RULES;
	rules.press = pressRules;
	rules.pictured = FALSE;
	drawCell( homeIn( column, COLUMN - half, top, COLUMN, foot ), rules );
}

static void pressSeat( Int seat )
{
	if (s_opened == OPENED_SEAT && s_openedSeat != seat)
		closeOpened( 0 );
	toggle( OPENED_SEAT );
	s_openedSeat = seat;
	const Int army = slotOf( seat ).getPlayerTemplate();
	if (army >= 0)		// a seat with none leaves the card on the mod looked at last
		s_armyMod = ThePlayerTemplateStore->getNthPlayerTemplate( army )->getModIndex();
}

/// the local player onto an empty seat, which off a lane is into its team
static void pressSit( Int seat )
{
	if (slotOf( seat ).isWatching())
	{
		pickArmy( mySeat(), PLAYERTEMPLATE_OBSERVER );
		return;
	}
	if (isDirectStrike())
	{
		pickStart( mySeat(), RoomLaneOf( s_facts.game, seat ) );
		return;
	}
	const Int team = slotOf( seat ).getTeamNumber();		// before he plays again, which moves the empty seats
	if (slotOf( mySeat() ).isWatching())
		pickArmy( mySeat(), PLAYERTEMPLATE_RANDOM );
	pickTeam( mySeat(), team );
}

static void pressInvite( Int )
{
	s_actions->invite();
}

static void pressComputer( Int seat )
{
	pickOccupant( seat, SLOT_MED_AI );
}

enum { TEAM_HEAD = 24, SEAT_TALL = 42, SEAT_PITCH = 46, TEAM_GAP = 8 };

static void drawEmptySeat( const IRegion2D &row, Int seat )
{
	enum { PLUS_AT = 35, WORDS_AT = 68, KEY_IN = 7, INVITE_WIDE = 92, COMPUTER_WIDE = 94, KEY_GAP = 8 };
	const Bool watches = slotOf( seat ).isWatching(), isLane = isDirectStrike() && !watches;
	// a seat of the team he is in already would be the same seat to the rules, and so would another observer's
	const Bool takesMe = s_facts.seatOpen && ( watches != slotOf( mySeat() ).isWatching()
		|| ( !watches && ( isLane || slotOf( seat ).getTeamNumber() != slotOf( mySeat() ).getTeamNumber() ) ) );
	homeEdge( row, takesMe && homeHovered( s_pane, row ) ? UIStyle::EDGE_LIT : UIStyle::FRAME );
	drawMark( xIn( row, PLUS_AT ), middleOf( row ), HOME_MARK_PLUS, UIStyle::MUTED, 1.3f );
	if (takesMe)
		homeCell( s_pane, row, pressSit, seat );
	Real right = COLUMN - KEY_GAP;
	if (s_actions->invite)
	{
		homeKey( s_pane, homeIn( row, right - INVITE_WIDE, KEY_IN, right, SEAT_TALL - KEY_IN ), TheGameText->fetch( "GUI:FriendInvite" ), pressInvite, seat );
		right -= INVITE_WIDE + KEY_GAP;
	}
	if (s_facts.hosting && takesComputers() && !watches)
	{
		homeKey( s_pane, homeIn( row, right - COMPUTER_WIDE, KEY_IN, right, SEAT_TALL - KEY_IN ), TheGameText->fetch( "GUI:OnlineComputerLabel" ), pressComputer, seat );
		right -= COMPUTER_WIDE + KEY_GAP;
	}
	homeWords( TheGameText->fetch( isLane ? "GUI:DirectStrikePlotOpen" : "GUI:Open" ), homeFont( UIStyle::MENU_TEXT_BODY ), xIn( row, WORDS_AT ), middleOf( row ),
		UIStyle::MUTED, HOME_LEFT, xIn( row, right ) - xIn( row, WORDS_AT ) );
}

static void drawSeat( const IRegion2D &row, Int seat )
{
	enum { STRIPE = 5, FACE_LEFT = 8, FACE_RIGHT = 58, WORDS_AT = 68, NAME_AT = 14, ARMY_AT = 32, STAR_AT = 7, STAR_ROOM = 13, READY_IN = 18, BARS_IN = 62,
		NAME_CLEARS = 72, ARMY_CLEARS = 82, COMPUTER_CLEARS = 42 };
	static const Color READY = GameMakeColor( 62, 209, 46, 255 );
	static const WideChar *const WIDE_DOT = u"  \u00B7  ";
	const GameSlot &slot = slotOf( seat );
	homeFill( row, GameMakeColor( 0, 0, 0, 150 ) );
	if (!slot.isOccupied())
	{
		drawEmptySeat( row, seat );
		return;
	}
	const Bool opened = s_opened == OPENED_SEAT && s_openedSeat == seat, answers = seatHasCard( seat );
	if (opened)
		homeFill( row, UIStyle::withAlpha( UIStyle::EDGE, 110 ) );
	if (opened || ( answers && homeHovered( s_pane, row ) ))
		homeEdge( row, opened ? UIStyle::ACTIVE : UIStyle::EDGE_LIT );
	homeFill( { row.lo, { row.lo.x + homePx( (Real)STRIPE ), row.hi.y } }, homeSeatColor( slot.getColor() ) );
	const Int playerTemplate = isCoop() ? coopArmy( *s_facts.game ) : slot.getPlayerTemplate();
	drawArmy( playerTemplate, homeIn( row, FACE_LEFT, 1, FACE_RIGHT, SEAT_TALL - 1 ) );
	if (answers)
		homeCell( s_pane, row, pressSeat, seat );

	const Int middle = middleOf( row ), right = row.hi.x;
	Int left = xIn( row, WORDS_AT ), clears = COMPUTER_CLEARS;
	GameFont *body = homeFont( UIStyle::MENU_TEXT_BODY, TRUE );
	UnicodeString army = armyWords( playerTemplate );
	if (slot.isHuman())
	{
		clears = s_facts.isSkirmish || s_facts.isListed ? (Int)COMPUTER_CLEARS : (Int)NAME_CLEARS;
		const Int mark = right - homePx( (Real)READY_IN );
		if (s_facts.isSkirmish)
			drawMark( mark, middle, HOME_MARK_BACK, UIStyle::MUTED );
		else if (slot.isAccepted() && !s_facts.isListed)
			drawMark( mark, middle, HOME_MARK_YES, READY, 1.4f );
		else if (!s_facts.isListed)
			homeRing( mark, middle, homePx( 7.0f ), UIStyle::MUTED );
		if (s_facts.seatPing[ seat ] >= 0)
			homePingBars( right - homePx( (Real)BARS_IN ), middle - 1, s_facts.seatPing[ seat ] );
		if (seat == 0)
		{
			MapPickerDrawStar( left + homePx( (Real)STAR_AT ), yIn( row, NAME_AT - 1 ), homePx( 7.0f ), UIStyle::INK );
			left += homePx( (Real)( STAR_AT + STAR_ROOM ) );
		}
		homeName( OnlineNickBytes( slot.getName() ), UIStyle::MENU_TEXT_BODY, TRUE, left, yIn( row, NAME_AT ),
			seat == mySeat() ? UIStyle::GOLD : UIStyle::INK, HOME_LEFT, right - homePx( (Real)clears ) - left, UIStyle::MENU_TEXT_HINT );
	}
	else
	{
		homeWords( levelWords( SlotPickOf( &slot ) ), body, left, yIn( row, NAME_AT ), UIStyle::INK, HOME_LEFT, right - homePx( (Real)clears ) - left );
		if (RoomShowsPersona( slot, isDirectStrike() ))
			army = joined( army, WIDE_DOT, personaWords( slot.getAIPersonality() ) );
		if (s_facts.hosting)
			drawMark( right - homePx( (Real)READY_IN ), middle, HOME_MARK_BACK, UIStyle::MUTED );
	}
	if (slot.getHandicap() != HANDICAP_FULL)
		army = joined( UIStyle::percentText( slot.getHandicap() ), WIDE_DOT, army );
	const Int fetched = s_facts.seatFetch[ seat ];
	if (fetched >= 0)
	{
		enum { BAR_TALL = 3 };
		army = withPercent( "GUI:RoomMapDownloading", fetched );
		drawFetchBar( row, fetched, BAR_TALL );
	}
	left = xIn( row, WORDS_AT );
	homeWords( army, homeFont( UIStyle::MENU_TEXT_LABEL ), left, yIn( row, ARMY_AT ), fetched >= 0 ? UIStyle::EDGE_LIT : UIStyle::INK, HOME_LEFT,
		right - homePx( (Real)( slot.isHuman() ? ARMY_CLEARS : clears ) ) - left );
}

/// the seats from the first-th on that stand between top and foot
static std::vector<PlacedSeat> placeSeats( const std::vector<Int> &order, const std::vector<Int> &teamOf, Int first, Real top, Real foot )
{
	std::vector<PlacedSeat> placed;
	Real y = top;
	for (Int i = first; i < (Int)order.size(); ++i)
	{
		PlacedSeat at;
		at.seat = order[ i ];
		at.heads = i == first || teamOf[ order[ i ] ] != teamOf[ order[ i - 1 ] ];
		at.top = y + ( !at.heads ? 0 : i == first ? TEAM_HEAD : TEAM_GAP + TEAM_HEAD );
		if (at.top + SEAT_TALL > foot)
			break;
		placed.push_back( at );
		y = at.top + SEAT_PITCH;
	}
	return placed;
}

static void scrollSeats( Int first )
{
	s_firstSeat = first;
}

/// the players of the seats to play in, and who of everybody in the room is ready
static void drawPlayersHead( const IRegion2D &column )
{
	enum { MARK_AT = 6, WORDS_AFTER_MARK = 20, COUNT_AFTER = 10 };
	static const Color READY = GameMakeColor( 62, 209, 46, 255 );
	Int playing = 0, taken = 0, ready = 0;
	for (Int seat = 0; seat < MAX_SLOTS; ++seat)
	{
		playing += slotOf( seat ).isOccupied() && !slotOf( seat ).isWatching() ? 1 : 0;
		taken += slotOf( seat ).isOccupied() ? 1 : 0;
		ready += slotOf( seat ).isOccupied() && slotOf( seat ).isAccepted() ? 1 : 0;
	}
	const Real at = (Real)measures().listHead;
	const Int middle = yIn( column, at );
	Int left = column.lo.x;
	const Bool pick = playersMayChange();
	const IRegion2D head = homeIn( column, 0, at - 14, COLUMN / 2, at + 14 );
	const Bool lit = pick && ( s_opened == OPENED_PLAYERS || homeHovered( s_pane, head ) );
	if (pick)
	{
		drawMark( xIn( column, MARK_AT ), middle, HOME_MARK_BACK, UIStyle::ACTIVE );
		left += homePx( (Real)WORDS_AFTER_MARK );
		homeCell( s_pane, head, pressPlayers );
	}
	left += homeCapitals( TheGameText->fetch( "GUI:Players" ), left, middle, lit ? UIStyle::INK : UIStyle::ACTIVE );
	homeWords( joined( plainNumber( playing ), u" / ", plainNumber( openSeatCount() ) ), homeFont( UIStyle::MENU_TEXT_HINT, TRUE ), left + homePx( (Real)COUNT_AFTER ), middle, UIStyle::INK );
	if (s_facts.isSkirmish || s_facts.isListed)
		return;
	UnicodeString words;
	words.format( TheGameText->fetch( "GUI:ReadyCount" ).str(), ready, taken );
	homeWords( words, homeFont( UIStyle::MENU_TEXT_HINT ), column.hi.x, middle, ready == taken ? READY : UIStyle::MUTED, HOME_RIGHT );
}

static void drawSeats( const IRegion2D &column )
{
	enum { TEAM_WORDS_AT = 13, LINE_AFTER = 12, BELOW_TALL = 20, BELOW_AT = 9, BAR_LEFT = 408, BAR_RIGHT = 412 };
	const Measures &at = measures();
	std::vector<Int> teamOf;
	const std::vector<Int> order = seatsInOrder( teamOf );
	const Int all = (Int)order.size();
	drawPlayersHead( column );

	const Bool scrolls = (Int)placeSeats( order, teamOf, 0, (Real)at.listTop, (Real)at.listFoot ).size() < all;
	const Real foot = (Real)( scrolls ? at.listFoot - BELOW_TALL : at.listFoot );
	s_firstSeat = scrolls ? max( 0, min( s_firstSeat, all - 1 ) ) : 0;
	s_placed = placeSeats( order, teamOf, s_firstSeat, (Real)at.listTop, foot );
	// no emptiness under the last seat while others are above
	while (s_firstSeat > 0 && s_firstSeat + (Int)s_placed.size() == all)
	{
		const std::vector<PlacedSeat> higher = placeSeats( order, teamOf, s_firstSeat - 1, (Real)at.listTop, foot );
		if (s_firstSeat - 1 + (Int)higher.size() < all)
			break;
		--s_firstSeat;
		s_placed = higher;
	}

	Int alone = 0;
	for (size_t i = 0; i < order.size(); ++i)
		alone += teamOf[ order[ i ] ] == NO_TEAM ? 1 : 0;
	for (size_t i = 0; i < s_placed.size(); ++i)
	{
		const PlacedSeat &seat = s_placed[ i ];
		const Int team = teamOf[ seat.seat ];
		if (seat.heads)
		{
			const Real head = seat.top - TEAM_WORDS_AT;
			const UnicodeString words = team == WATCHERS ? TheGameText->fetch( "GUI:Observer" ) : team != NO_TEAM ? counted( "GUI:RoomTeam", team + 1 )
				: counted( alone == 1 ? "GUI:RoomSeat" : "GUI:RoomSeats", alone );
			const Int wide = homeCapitals( words, column.lo.x, yIn( column, head ), UIStyle::MUTED );
			drawRule( column, homeUnits( wide ) + LINE_AFTER, COLUMN, head );
		}
		drawSeat( homeIn( column, 0, seat.top, COLUMN, seat.top + SEAT_TALL ), seat.seat );
	}
	if (!scrolls)
		return;
	const Int end = s_firstSeat + (Int)s_placed.size();
	if (end < all)
		homeCapitals( counted( all - end == 1 ? "GUI:RoomSeatBelow" : "GUI:RoomSeatsBelow", all - end ), centreOf( column ), yIn( column, (Real)at.listFoot - BELOW_AT ), UIStyle::INK, HOME_CENTRE );
	homeScrollBar( homeIn( column, BAR_LEFT, (Real)at.listTop + TEAM_HEAD, BAR_RIGHT, (Real)at.listFoot ), s_firstSeat, end, all, s_pane, scrollSeats );
}

static void pressLeave( Int )
{
	s_actions->leave();
}

static void pressGo( Int )
{
	s_actions->go();
}

enum { GO_TEXT = 26, GO_BAR = 5 };

/// a skirmish waits for nobody but the map he picked
static void drawSkirmishFoot( const IRegion2D &column )
{
	if (s_facts.hasPresets)
		homeKey( s_pane, homeIn( column, 0, (Real)measures().leaveTop, COLUMN, (Real)measures().leaveFoot ), TheGameText->fetch( "GUI:LobbyPresetsButton" ),
			pressLeave, 0, TRUE, HOME_TAB_TEXT );
	const MapDownload *coming = s_awaited.isEmpty() ? NULL : comingMap();
	const Bool live = s_facts.keyLive && coming == NULL;
	homeMainKey( s_pane, homePlayBox(), TheGameText->fetch( "GUI:DirectStrikeStart" ),
		coming ? UIStyle::capitals( withPercent( "GUI:RoomMapDownloading", coming->percent ) ) : s_facts.goLine, pressGo, live, live, GO_TEXT );
	if (coming)
		drawFetchBar( homePlayBox(), coming->percent, GO_BAR );
}

/// the seat everybody waits for longest while its map comes, -1 with none
static Int slowestFetch( void )
{
	Int slowest = -1;
	for (Int seat = 0; seat < MAX_SLOTS; ++seat)
		if (slotOf( seat ).isHuman() && s_facts.seatFetch[ seat ] >= 0 && ( slowest < 0 || s_facts.seatFetch[ seat ] < s_facts.seatFetch[ slowest ] ))
			slowest = seat;
	return slowest;
}

static void drawFoot( const IRegion2D &column, Int slide )
{
	homeRedKey( s_pane, homeIn( column, 0, (Real)measures().leaveTop, COLUMN, (Real)measures().leaveFoot ),
		UIStyle::capitals( TheGameText->fetch( "GUI:RoomLeave" ) ), UnicodeString::TheEmptyString, TRUE, pressLeave );
	Int taken = 0, waited = 0;
	for (Int seat = 0; seat < MAX_SLOTS; ++seat)
	{
		taken += slotOf( seat ).isOccupied() ? 1 : 0;
		waited += slotOf( seat ).isHuman() && !slotOf( seat ).isAccepted() ? 1 : 0;
	}
	const Int mine = mySeat(), slowest = slowestFetch();
	const Int fetched = !s_awaited.isEmpty() && comingMap() ? comingMap()->percent : mine >= 0 ? s_facts.seatFetch[ mine ] : -1;
	const Bool live = s_facts.keyLive && fetched < 0;
	UnicodeString line;
	if (fetched >= 0)
		line = UIStyle::capitals( withPercent( "GUI:RoomMapDownloading", fetched ) );
	else if (s_facts.hosting && slowest >= 0)
		line.format( TheGameText->fetch( "GUI:RoomPlayerDownloading" ).str(), OnlineNickText( OnlineNickBytes( slotOf( slowest ).getName() ) ).str(),
			UIStyle::percentText( s_facts.seatFetch[ slowest ] ).str() );
	else if (!s_facts.hosting || waited == 0)
		line.format( TheGameText->fetch( "GUI:ReadyCount" ).str(), taken - waited, taken );
	else
		line = waited == 1 ? TheGameText->fetch( "GUI:DirectStrikeWaitingForOne" ) : counted( "GUI:DirectStrikeWaitingFor", waited );
	IRegion2D key = homePlayBox();
	key.lo.x += slide;
	key.hi.x += slide;
	homeMainKey( s_pane, key, TheGameText->fetch( s_facts.hosting ? "GUI:DirectStrikeStart" : "GUI:RoomReady" ), line, pressGo, live,
		live && ( !s_facts.hosting || waited == 0 ), GO_TEXT );
	if (fetched >= 0)
		drawFetchBar( key, fetched, GO_BAR );
}

//-------------------------------------------------------------------------------------------------
// What opens beside the bar.
//-------------------------------------------------------------------------------------------------

enum { CARD_WIDE = 420, SEAT_CARD_WIDE = 600, MOD_CARD_WIDE = 760, PAGE_WIDE = 990 };

/// a card that hangs on the bar's edge, its middle as near beside as the header and the chat let it.  The box its
/// content is laid in
static IRegion2D openedCard( Real wide, Real tall, Int beside )
{
	const IRegion2D pane = homeWindowBox( s_pane );
	const Int top = yIn( pane, OPENED_TOP ), foot = yIn( pane, (Real)openedFoot() ), high = homePx( tall );
	IRegion2D box;
	box.hi.x = homeRect( HOME_BAR_LEFT, 0, HOME_BAR_LEFT, 0 ).lo.x;
	box.lo.x = max( pane.lo.x + homePx( 8.0f ), box.hi.x - homePx( wide ) );
	box.lo.y = min( max( beside - high / 2, top ), foot - high );
	box.hi.y = box.lo.y + high;
	homeFill( box, UIStyle::CARD );
	homeFill( box, UIStyle::CARD );
	homeEdge( box, UIStyle::EDGE );
	homeCell( s_pane, box, NULL );
	return s_openedBox = box;
}

static void pressArmy( Int playerTemplate )
{
	pickArmy( s_openedSeat, playerTemplate );
}

/// a right click or a long press on an army: Random may land on it, or no longer
static void pressPool( Int playerTemplate )
{
	const Int bit = RandomPoolBit( playerTemplate );
	if (bit < 0)
		return;
	const Int now = slotOf( s_openedSeat ).getPlayerTemplate();
	RandomPool pool = DecodeRandomPool( IsRandomPlayerTemplate( now ) ? now : (Int)PLAYERTEMPLATE_RANDOM );
	pickArmy( s_openedSeat, EncodeRandomPool( pool.flip( bit ) ) );
}

static void pressArmyMod( Int mod )
{
	s_armyMod = mod;
}

enum { MOD_TABS_WIDE = 188 };		///< from the card's edge to the armies' box

/// one mod's armies at a time: their names down the card's side, where any number of them costs it no height
static void drawModTabs( const IRegion2D &card, const std::vector<RoomModArmies> &mods, Int openMod )
{
	enum { GAP = 4 };
	const Real room = homeUnits( card.hi.y - card.lo.y ) - 2 * PAD + GAP;
	const Real pitch = min( (Real)measures().control + GAP, room / mods.size() );
	Real top = PAD;
	for (const RoomModArmies &each : mods)
	{
		homeTab( s_pane, homeIn( card, PAD, top, MOD_TABS_WIDE, top + pitch - GAP ), RoomModName( each.mod ), each.mod == openMod, pressArmyMod, each.mod,
			HOME_TAB_TEXT );
		top += pitch;
	}
}

/// an observer plays again in an empty seat alone
static Bool mayPlay( Int seat )
{
	return !slotOf( seat ).isWatching() || !RoomMayBeWatched( s_facts.game ) || RoomOpenSeat( s_facts.game ) >= 0;
}

enum { ARMY_DOWN_GAP = 4 };

static void drawArmies( const IRegion2D &box, Real wide, const std::vector<Int> &armies, Int across, Int rows, Real armyTall, Real &y )
{
	enum { ACROSS_GAP = 6, HEAD_WIDE = 128 };
	const Int now = slotOf( s_openedSeat ).getPlayerTemplate();
	homeCapitals( TheGameText->fetch( "GUI:RoomArmy" ), xIn( box, PAD ), yIn( box, y + 8 ), UIStyle::MUTED );
	homeWords( armyWords( now ), homeFont( HOME_TAB_TEXT, TRUE ), xIn( box, PAD + wide ), yIn( box, y + 8 ), UIStyle::INK, HOME_RIGHT, homePx( wide - HEAD_WIDE ) );
	y += TEAM_HEAD;
	const Real pitch = ( wide + ACROSS_GAP ) / across;
	const Bool pooled = IsRandomPlayerTemplate( now ) && now != PLAYERTEMPLATE_RANDOM, live = mayPlay( s_openedSeat );
	const RandomPool pool = DecodeRandomPool( now );
	for (Int i = 0; i < (Int)armies.size(); ++i)
	{
		const Real left = PAD + i % across * pitch, top = y + i / across * ( armyTall + ARMY_DOWN_GAP );
		const IRegion2D cell = homeIn( box, left, top, left + pitch - ACROSS_GAP, top + armyTall );
		const Bool picked = armies[ i ] == now, hovered = live && homeHovered( s_pane, cell );
		const Int bit = RandomPoolBit( armies[ i ] );
		const Bool mayCome = pooled && bit >= 0 && pool[ bit ];
		drawArmy( armies[ i ], cell );
		if (!picked && !hovered && !mayCome)
			homeFill( cell, GameMakeColor( 0, 0, 0, pooled || !live ? 150 : 72 ) );
		drawPickedEdge( cell, picked || mayCome, hovered );
		if (hovered)
			TheMouse->setCursorTooltip( RoomArmyName( armies[ i ] ) );
		if (live)
			homeCell( s_pane, cell, pressArmy, armies[ i ], pressPool );
	}
	y += rows * ( armyTall + ARMY_DOWN_GAP ) + ARMY_DOWN_GAP;
}

static void pressColor( Int color )
{
	const Int picked = color == slotOf( s_openedSeat ).getColor() ? -1 : color;
	if (RoomPickColor( s_facts.game, s_openedSeat, picked ))
		tell( "Color", picked, FALSE );		// nobody has to be ready again for a colour
}

static void drawColors( const IRegion2D &box, Real wide, Real &y, Bool live )
{
	enum { ACROSS = 16, GAP = 4 };
	const Int tall = measures().colorTall, now = slotOf( s_openedSeat ).getColor(), colors = TheMultiplayerSettings->getNumColors();
	homeCapitals( TheGameText->fetch( "GUI:RoomColour" ), xIn( box, PAD ), yIn( box, y + 8 ), UIStyle::MUTED );
	homeWords( homeColorName( now ), homeFont( HOME_TAB_TEXT, TRUE ), xIn( box, PAD + wide ), yIn( box, y + 8 ), UIStyle::INK, HOME_RIGHT, homePx( 200.0f ) );
	y += TEAM_HEAD;
	const Real pitch = ( wide + GAP ) / ACROSS;
	for (Int color = 0; color < colors; ++color)
	{
		const Real left = PAD + color % ACROSS * pitch, top = y + color / ACROSS * ( tall + GAP );
		const IRegion2D cell = homeIn( box, left, top, left + pitch - GAP, top + tall );
		Bool worn = FALSE;
		for (Int seat = 0; seat < MAX_SLOTS; ++seat)
			worn = worn || ( seat != s_openedSeat && slotOf( seat ).isOccupied() && slotOf( seat ).getColor() == color );
		const Bool free = live && !worn, hovered = free && homeHovered( s_pane, cell );
		homeFill( cell, free ? homeSeatColor( color ) : UIStyle::withAlpha( homeSeatColor( color ), 90 ) );
		if (worn)
			TheDisplay->drawLine( cell.lo.x, cell.hi.y, cell.hi.x, cell.lo.y, max( 1.0f, homePx( 16.0f ) / 10.0f ), UIStyle::INK );
		drawPickedEdge( cell, color == now, hovered, UIStyle::INK );
		if (hovered)
			TheMouse->setCursorTooltip( homeColorName( color ) );
		if (free)
			homeCell( s_pane, cell, pressColor, color );
	}
	y += ( colors + ACROSS - 1 ) / ACROSS * ( tall + GAP ) + 8;
}

enum { TEAMS_BESIDE = 4, TEAMS_MOST = 16, TEAMS_UNDER = 24 };		///< up to four stand beside the heading, more under it

static Int teamChoices( void )
{
	return min( (Int)TEAMS_MOST, max( (Int)TEAMS_BESIDE, openSeatCount() / 2 ) );
}

static void pressTeam( Int team )
{
	pickTeam( s_openedSeat, team );
}

static Real teamsAndHandicapTall( void )
{
	const Measures &at = measures();
	const Real teams = teamsAreFixed() ? 0.0f : at.control + at.controlGap - 2.0f + ( teamChoices() > TEAMS_BESIDE ? TEAMS_UNDER : 0 );
	return isCoop() ? 0.0f : teams + at.control;
}

static void drawTeamsAndHandicap( const IRegion2D &box, Real wide, Real y, Bool live )
{
	enum { BESIDE_PITCH = 50, BESIDE_GAP = 6, UNDER_GAP = 4, HANDICAP_WIDE = 244 };
	const Measures &at = measures();
	const GameSlot &slot = slotOf( s_openedSeat );
	if (isCoop())
		return;
	if (!teamsAreFixed())
	{
		const Int teams = teamChoices();
		const Bool under = teams > TEAMS_BESIDE;
		homeCapitals( TheGameText->fetch( "GUI:RoomTeamHead" ), xIn( box, PAD ), yIn( box, y + ( under ? 8 : at.control / 2 ) ), UIStyle::MUTED );
		y += under ? TEAMS_UNDER : 0;
		const Real gap = under ? UNDER_GAP : BESIDE_GAP, pitch = under ? ( wide + gap ) / ( teams + 1 ) : (Real)BESIDE_PITCH;
		for (Int team = NO_TEAM; team < teams; ++team)
		{
			const Real left = PAD + wide + gap - ( teams - team ) * pitch;
			const IRegion2D cell = homeIn( box, left, y, left + pitch - gap, y + at.control );
			const Bool picked = team == slot.getTeamNumber(), hovered = live && homeHovered( s_pane, cell );
			homeFill( cell, GameMakeColor( 0, 0, 0, 150 ) );
			drawPickedEdge( cell, picked, hovered );
			homeWords( team == NO_TEAM ? UnicodeString( u"\u2013" ) : plainNumber( team + 1 ), homeFont( under ? UIStyle::MENU_TEXT_LABEL : (Int)HOME_TAB_TEXT, TRUE ),
				centreOf( cell ), middleOf( cell ), picked ? UIStyle::ACTIVE : live ? UIStyle::INK : UIStyle::MUTED, HOME_CENTRE );
			if (live)
				homeCell( s_pane, cell, pressTeam, team );
		}
		y += at.control + at.controlGap - 2;
	}
	homeCapitals( TheGameText->fetch( "GUI:RoomHandicap" ), xIn( box, PAD ), yIn( box, y + at.control / 2 ), UIStyle::MUTED );
	drawCombo( homeIn( box, PAD + wide - HANDICAP_WIDE, y, PAD + wide, y + at.control ), COMBO_HANDICAP, UIStyle::percentText( slot.getHandicap() ), TRUE );
}

/// my own seat's, or a computer's for the host
static void drawSeatCard( Int beside )
{
	const Measures &at = measures();
	const GameSlot &slot = slotOf( s_openedSeat );
	const Bool computer = slot.isAI(), watches = slot.getPlayerTemplate() == PLAYERTEMPLATE_OBSERVER;
	const Bool mayWatch = !computer && s_facts.mayWatch;
	std::vector<RoomModArmies> mods = RoomArmiesByMod( s_facts.game );
	if (computer)
	{
		// the Boss General has no computer player: no skirmish scripts and no build list, so his base would stand idle
		std::vector<Int> &armies = mods.front().armies;
		armies.erase( std::remove_if( armies.begin(), armies.end(), []( Int army ) {
			return IsLockedArmy( ThePlayerTemplateStore->getNthPlayerTemplate( army ), FALSE );
		} ), armies.end() );
	}
	const Bool modded = mods.size() > 1;
	const RoomModArmies *shown = &mods.front();
	Int most = 0;
	for (const RoomModArmies &each : mods)
	{
		if (each.mod == s_armyMod)
			shown = &each;
		most = max( most, (Int)each.armies.size() );
	}
	// as many rows as the largest mod needs, so the card stands still under the pointer from tab to tab
	const Int across = modded ? at.modArmiesAcross : at.armiesAcross, armyRows = ( most + across - 1 ) / across;
	const Int colorRows = ( TheMultiplayerSettings->getNumColors() + 15 ) / 16;
	const Real rest = 2 * PAD + ( computer ? at.control + at.controlGap : 0 ) + 2 * TEAM_HEAD + ARMY_DOWN_GAP
		+ at.control - 2 + at.controlGap + colorRows * ( at.colorTall + 4 ) + 8 + teamsAndHandicapTall();
	// a mod with many armies, over a room's chat, gets lower portraits rather than a card past its space
	const Real rowRoom = ( openedFoot() - OPENED_TOP - rest ) / armyRows - ARMY_DOWN_GAP;
	const Real armyTall = min( (Real)at.armyTall, rowRoom );
	IRegion2D box = openedCard( modded ? MOD_TABS_WIDE + MOD_CARD_WIDE : SEAT_CARD_WIDE, rest + armyRows * ( armyTall + ARMY_DOWN_GAP ), beside );
	if (modded)
	{
		drawModTabs( box, mods, shown->mod );
		box.lo.x = xIn( box, MOD_TABS_WIDE );
	}
	const Real wide = widthOf( box ) - 2 * PAD, half = PAD + wide / 2;
	Real y = PAD;
	if (computer)
	{
		const Bool hasPersona = RoomShowsPersona( slot, isDirectStrike() );
		drawCombo( homeIn( box, PAD, y, hasPersona ? half - 4 : PAD + wide, y + at.control ), COMBO_LEVEL, levelWords( SlotPickOf( &slot ) ), TRUE );
		if (hasPersona)
			drawCombo( homeIn( box, half + 4, y, PAD + wide, y + at.control ), COMBO_PERSONA, personaWords( slot.getAIPersonality() ), TRUE );
		y += at.control + at.controlGap;
	}
	drawArmies( box, wide, shown->armies, across, armyRows, armyTall, y );
	homeKey( s_pane, homeIn( box, PAD, y, mayWatch ? half - 4 : PAD + wide, y + at.control - 2 ), TheGameText->fetch( "GUI:QMRandomArmy" ), pressArmy, PLAYERTEMPLATE_RANDOM,
		mayPlay( s_openedSeat ) );
	if (mayWatch)
		homeKey( s_pane, homeIn( box, half + 4, y, PAD + wide, y + at.control - 2 ), TheGameText->fetch( "GUI:Observer" ), pressArmy, PLAYERTEMPLATE_OBSERVER );
	y += at.control - 2 + at.controlGap;
	drawColors( box, wide, y, !watches );
	drawTeamsAndHandicap( box, wide, y, !watches );
}

static void pressProfile( Int seat )
{
	s_actions->profile( seat );
}

static void pressMessage( Int seat )
{
	s_actions->message( seat );
}

static void pressBefriend( Int seat )
{
	s_actions->befriend( seat );
}

static void pressRemove( Int seat )
{
	closeOpened( 0 );
	pickOccupant( seat, SLOT_OPEN );
}

/// another player's: who he is, what the host may set, and the way out of the room
static void drawPlayerCard( Int beside )
{
	enum { GAP = 8, REMOVE_OVER = 14, KEYS = 3 };
	const Measures &at = measures();
	const Bool known = s_actions->profile != NULL;
	const Real keys = known ? at.control + REMOVE_OVER + 2.0f : 0.0f;
	const Real tall = 2 * PAD + ( s_facts.hosting ? keys + teamsAndHandicapTall() + REMOVE_OVER + at.control + 2 : (Real)at.control );
	const IRegion2D box = openedCard( CARD_WIDE, tall, beside );
	const Real wide = widthOf( box ) - 2 * PAD, third = ( wide + GAP ) / KEYS;
	if (known)
	{
		static const char *const WORDS[ KEYS ] = { "GUI:RoomProfile", "GUI:RoomMessage", "GUI:AddFriend" };
		static const HomePress PRESSES[ KEYS ] = { pressProfile, pressMessage, pressBefriend };
		for (Int i = 0; i < KEYS; ++i)
			homeKey( s_pane, homeIn( box, PAD + i * third, PAD, PAD + ( i + 1 ) * third - GAP, PAD + at.control ), TheGameText->fetch( WORDS[ i ] ), PRESSES[ i ], s_openedSeat );
	}
	if (!s_facts.hosting)
		return;
	drawTeamsAndHandicap( box, wide, PAD + keys, slotOf( s_openedSeat ).getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER );
	const Real top = PAD + keys + teamsAndHandicapTall() + REMOVE_OVER;
	homeRedKey( s_pane, homeIn( box, PAD, top, PAD + wide, top + at.control + 2 ), UIStyle::capitals( TheGameText->fetch( "GUI:RoomRemove" ) ),
		UnicodeString::TheEmptyString, TRUE, pressRemove, s_openedSeat );
}

//-------------------------------------------------------------------------------------------------
// The page: Players, Map, Rules.
//-------------------------------------------------------------------------------------------------

enum { PAGE_CONTENT = 62, TAB_WIDE = 128, TAB_PITCH = 134, TAB_TOP = 12 };
static const char *const PAGE_NAMES[ ROOM_PAGES ] = { "GUI:Players", "GUI:RoomMap", "GUI:RoomRules" };

/// a skirmish's map and rules are on its page already
static Bool pageIsThere( Int page )
{
	if (s_facts.isSkirmish && page != ROOM_PAGE_PLAYERS)
		return FALSE;
	return page == ROOM_PAGE_PLAYERS ? playersMayChange() : page == ROOM_PAGE_MAP ? !modeMakesMap() : rulesFillPage();
}

static void pressPage( Int page )
{
	open( (RoomOpened)( OPENED_PLAYERS + page ) );
}

static IRegion2D openedPage( void )
{
	const Real tall = OPENED_FOOT - OPENED_TOP;
	const IRegion2D box = openedCard( PAGE_WIDE, tall, 0 );
	Real x = PAD;
	for (Int page = 0; page < ROOM_PAGES; ++page)
	{
		if (!pageIsThere( page ))
			continue;
		homeTab( s_pane, homeIn( box, x, TAB_TOP, x + TAB_WIDE, TAB_TOP + measures().control + 2 ), UIStyle::capitals( TheGameText->fetch( PAGE_NAMES[ page ] ) ),
			s_opened == OPENED_PLAYERS + page, pressPage, page );
		x += TAB_PITCH;
	}
	return box;
}

enum { LEAST_SEATS = 2 };
static const Int FILLINGS[] = { SLOT_OPEN, SLOT_EASY_AI, SLOT_MED_AI, SLOT_BRUTAL_AI, 0, LOBBY_PRESET_MIXED };
enum { FILLING_COUNT = 6, FILLING_ABOVE_HARD = 4 };		///< the fifth is the first level over Hard, which is no constant

static Int fillingAt( Int index )
{
	return index == FILLING_ABOVE_HARD ? AILevelAboveHardRating[ 0 ] : FILLINGS[ index ];
}

static UnicodeString fillingWords( Int filling )
{
	return filling == SLOT_OPEN ? TheGameText->fetch( "GUI:RoomLeftOpen" ) : filling == LOBBY_PRESET_MIXED ? TheGameText->fetch( "GUI:RoomMixedAI" ) : levelWords( filling );
}

/// who has the seats no player took: open, one level, or a mix
static Int fillingNow( void )
{
	Bool known = FALSE;
	for (Int seat = 0; seat < MAX_SLOTS; ++seat)
	{
		if (slotOf( seat ).isHuman() || slotOf( seat ).isWatching() || slotOf( seat ).getState() == SLOT_CLOSED)
			continue;
		const Int pick = SlotPickOf( &slotOf( seat ) );
		if (known && pick != s_filling)
			return s_filling = LOBBY_PRESET_MIXED;
		s_filling = pick;
		known = TRUE;
	}
	return s_filling;
}

/// the shape the room has now, -1 for one the page does not offer
static Int shapeNow( const std::vector<LobbyPreset> &shapes )
{
	if (shapes.size() == 1)
		return 0;
	std::map<Int, Int> sizes;
	for (Int seat = 0; seat < MAX_SLOTS; ++seat)
		if (slotOf( seat ).getState() != SLOT_CLOSED && slotOf( seat ).getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER)
			++sizes[ slotOf( seat ).getTeamNumber() ];
	const Bool alone = sizes.size() == 1 && sizes.begin()->first == NO_TEAM;
	for (size_t i = 0; i < shapes.size(); ++i)
	{
		if (shapes[ i ].freeForAll != alone)
			continue;
		size_t team = 0;
		for (std::map<Int, Int>::const_iterator it = sizes.begin(); it != sizes.end() && team < LOBBY_PRESET_MAX_TEAMS; ++it, ++team)
			if (it->second != shapes[ i ].teams[ team ])
				break;
		if (team == sizes.size())
			return (Int)i;
	}
	return -1;
}

/// the seats are other ones: a generated map where the room's own has too few starts, and the maps from its size on
static void seatsChanged( void )
{
	GameInfo *game = s_facts.game;
	const MapMetaData *map = TheMapCache->findMap( game->getMap() );
	if (!isGeneratedMapPath( game->getMap() ) && ( map == NULL || map->m_numPlayers < openSeatCount() ))
		SetRoomRandomMap( game, RANDOM_MAP_SIZE_NORMAL, AsciiString::TheEmptyString );
	s_mapsFor.clear();
	s_actions->changed( TRUE );
}

/// a new seat stands open while another does, and else has what the others have
static void setCount( Int count )
{
	RoomSetSeats( s_facts.game, count, RoomOpenSeat( s_facts.game ) >= 0 ? (Int)SLOT_OPEN : fillingNow() );
	seatsChanged();
}

/// the slider under the pointer.  The room hears of it once the button is up (roomPanelTick): a guest is asked
/// whether he is ready after every change
static void slideCount( Int place )
{
	s_countHeld = max( RoomHumanCount( s_facts.game ), LEAST_SEATS + place );
}

static void pressShape( Int index )
{
	const Int filling = fillingNow();
	LobbyPreset shape = RoomShapes( openSeatCount() )[ index ];
	shape.allies = shape.enemies = filling;
	if (!LobbyApplyPreset( s_facts.game, shape ))
		return;
	s_filling = filling;
	seatsChanged();
}

static void pressFilling( Int index )
{
	s_filling = fillingAt( index );
	LobbyFillSeats( s_facts.game, s_filling );
	s_actions->changed( TRUE );
}

static UnicodeString shapeWords( const LobbyPreset &shape )
{
	if (shape.freeForAll)
		return TheGameText->fetch( "GUI:RoomAlone" );
	const Int teams = (Int)( std::find( std::begin( shape.teams ), std::end( shape.teams ), 0 ) - std::begin( shape.teams ) );
	UnicodeString words;
	if (teams > 3 && std::count( shape.teams, shape.teams + teams, shape.teams[ 0 ] ) == teams)
	{
		words.format( TheGameText->fetch( "GUI:RandomMapTeamLayout" ).str(), teams, shape.teams[ 0 ] );
		return words;
	}
	words = plainNumber( shape.teams[ 0 ] );
	for (Int team = 1; team < teams; ++team)
		words = joined( words, u" - ", plainNumber( shape.teams[ team ] ) );
	return words;
}

/// the teams as blocks of dots, four high, a dot a seat
static void drawShape( const IRegion2D &at, const LobbyPreset &shape, Bool picked, Int index )
{
	enum { DOWN = 4, DOTS_TOP = 14, WORDS_UP = 16, FEW_BLOCKS = 4 };
	static const Real DOT = 14.0f, DOT_GAP = 3.0f, BLOCK_GAP = 14.0f, MANY_BLOCKS_GAP = 8.0f;
	const Bool hovered = homeHovered( s_pane, at );
	homeFill( at, picked ? UIStyle::withAlpha( UIStyle::EDGE, 90 ) : GameMakeColor( 0, 0, 0, 150 ) );
	drawPickedEdge( at, picked, hovered );
	const Int blocks = (Int)( std::find( std::begin( shape.teams ), std::end( shape.teams ), 0 ) - std::begin( shape.teams ) );
	const Real gap = blocks > FEW_BLOCKS ? MANY_BLOCKS_GAP : BLOCK_GAP;
	Real wide = gap * ( blocks - 1 );
	for (Int team = 0; team < blocks; ++team)
		wide += ( shape.teams[ team ] + DOWN - 1 ) / DOWN * DOT;
	Real x = ( widthOf( at ) - wide ) / 2;
	for (Int team = 0; team < blocks; ++team)
	{
		for (Int seat = 0; seat < shape.teams[ team ]; ++seat)
		{
			const Real left = x + seat / DOWN * DOT, top = DOTS_TOP + seat % DOWN * DOT;
			const Int color = 1 + ( shape.freeForAll ? seat : team );		// the first is the host's red
			homeFill( homeIn( at, left, top, left + DOT - DOT_GAP, top + DOT - DOT_GAP ), homeSeatColor( color % TheMultiplayerSettings->getNumColors() ) );
		}
		x += ( shape.teams[ team ] + DOWN - 1 ) / DOWN * DOT + gap;
	}
	homeWords( shapeWords( shape ), homeFont( UIStyle::MENU_TEXT_HINT, picked ), centreOf( at ), at.hi.y - homePx( (Real)WORDS_UP ), picked ? UIStyle::ACTIVE : UIStyle::INK,
		HOME_CENTRE, at.hi.x - at.lo.x - homePx( 12.0f ) );
	homeCell( s_pane, at, pressShape, index );
}

/// how many, large, and a bar from two to the most a match has, dark up to the players already here
static void drawCountSlider( const IRegion2D &at, Int count )
{
	enum { NUMBER_WIDE = 52, LINE = 4, KNOB_WIDE = 14, TICK_TALL = 10, TICK_EVERY = 2, PLACES = MAX_MATCH_PLAYERS - LEAST_SEATS + 1 };
	homeWords( plainNumber( count ), homeFont( UIStyle::MENU_TEXT_BOX_TITLE, TRUE ), at.lo.x, middleOf( at ), UIStyle::INK, HOME_LEFT );
	const IRegion2D track = { { at.lo.x + homePx( (Real)NUMBER_WIDE ), at.lo.y }, at.hi };
	const Int middle = middleOf( track ), half = homePx( LINE / 2.0f );
	const auto placeOf = [ &track ]( Int seats )
	{
		return track.lo.x + ( track.hi.x - track.lo.x ) * ( 2 * ( seats - LEAST_SEATS ) + 1 ) / ( 2 * PLACES );
	};
	for (Int seats = LEAST_SEATS; seats <= MAX_MATCH_PLAYERS; seats += TICK_EVERY)
		homeFill( { { placeOf( seats ), middle - homePx( (Real)TICK_TALL ) }, { placeOf( seats ) + 1, middle + homePx( (Real)TICK_TALL ) } }, UIStyle::FRAME );
	homeFill( { { placeOf( LEAST_SEATS ), middle - half }, { placeOf( MAX_MATCH_PLAYERS ), middle + half } }, UIStyle::FRAME );
	homeFill( { { placeOf( max( (Int)LEAST_SEATS, RoomHumanCount( s_facts.game ) ) ), middle - half }, { placeOf( count ), middle + half } }, UIStyle::EDGE_LIT );
	const Int knob = homePx( KNOB_WIDE / 2.0f );
	const IRegion2D grip = { { placeOf( count ) - knob, track.lo.y + homePx( 4.0f ) }, { placeOf( count ) + knob, track.hi.y - homePx( 4.0f ) } };
	homeFill( grip, UIStyle::EDGE );
	homeEdge( grip, s_countHeld > 0 || homeHovered( s_pane, track ) ? UIStyle::ACTIVE : UIStyle::EDGE_LIT );
	homeTrack( track, 1, PLACES, s_pane, slideCount );
}

/// the host's three picks for the whole room: how many, in which teams, and who takes the empty seats
static void drawPlayersPage( void )
{
	enum { ACROSS = 4, GAP = 8, CARD_GAP = 10, CARD_TALL = 106, HEAD = 14, UNDER_CONTROL = 22 };
	const IRegion2D box = openedPage();
	const Measures &at = measures();
	const Real wide = widthOf( box ) - 2 * PAD;
	const Int seats = s_countHeld > 0 ? s_countHeld : openSeatCount();
	Real y = PAGE_CONTENT + 6;
	homeCapitals( TheGameText->fetch( "GUI:RoomHowMany" ), xIn( box, PAD ), yIn( box, y ), UIStyle::ACTIVE );
	drawCountSlider( homeIn( box, PAD, y + HEAD, PAD + wide, y + HEAD + at.control ), seats );
	y += HEAD + at.control + UNDER_CONTROL;
	homeCapitals( TheGameText->fetch( "GUI:RoomTeams" ), xIn( box, PAD ), yIn( box, y ), UIStyle::ACTIVE );
	const std::vector<LobbyPreset> shapes = RoomShapes( seats );
	const Int now = shapeNow( shapes );
	Real pitch = ( wide + CARD_GAP ) / ACROSS;
	for (Int i = 0; i < (Int)shapes.size(); ++i)
	{
		const Real left = PAD + i % ACROSS * pitch, top = y + HEAD + i / ACROSS * ( CARD_TALL + GAP );
		drawShape( homeIn( box, left, top, left + pitch - CARD_GAP, top + CARD_TALL ), shapes[ i ], i == now, i );
	}
	y += HEAD + 2 * ( CARD_TALL + GAP ) + 16;
	homeCapitals( TheGameText->fetch( "GUI:RoomEmptySeats" ), xIn( box, PAD ), yIn( box, y ), UIStyle::ACTIVE );
	const Int filling = fillingNow();
	pitch = ( wide + GAP ) / FILLING_COUNT;
	for (Int i = 0; i < FILLING_COUNT; ++i)
		homeTab( s_pane, homeIn( box, PAD + i * pitch, y + HEAD, PAD + ( i + 1 ) * pitch - GAP, y + HEAD + at.control ), fillingWords( fillingAt( i ) ),
			filling == fillingAt( i ), pressFilling, i, UIStyle::MENU_TEXT_HINT );
}

//-------------------------------------------------------------------------------------------------

/// the host's word on that rule counts: not on what was fixed when the room was made, nor on the record's rules
static Bool mayChange( RoomRule rule )
{
	return s_facts.hosting && RoomRuleMayChange( s_facts.game, rule ) && ( !s_facts.rulesFixed || rule == ROOM_RULE_CASH );
}

static void pressTick( Int rule )
{
	RoomRuleSet( s_facts.game, (RoomRule)rule, !RoomRuleValue( s_facts.game, (RoomRule)rule ) );
	s_actions->changed( TRUE );
}

/// how far apart the rows stand: closer than usual when the longest column would run out of its card
static Real rulePitchFor( Real room, size_t rows )
{
	return min( (Real)measures().rulePitch, room / max( rows, (size_t)1 ) );
}

void roomPanelRuleRows( const IRegion2D &box, const std::vector<RoomRule> &rules, Real left, Real wide, Real top, Real pitch )
{
	enum { TICK = 18, TICK_IN = 4, TICK_CLEARS = 30, COMBO_WIDE = 150, COMBO_CLEARS = 158 };
	const Measures &at = measures();
	for (size_t i = 0; i < rules.size(); ++i)
	{
		const RoomRule rule = rules[ i ];
		const Real y = top + i * pitch;
		const IRegion2D row = homeIn( box, left, y, left + wide, y + at.control );
		const Bool live = mayChange( rule ), tick = RoomRuleIsTick( rule );
		homeWords( TheGameText->fetch( RoomRuleLabel( s_facts.game, rule ) ), homeFont( UIStyle::MENU_TEXT_HINT ), row.lo.x, middleOf( row ),
			UIStyle::INK, HOME_LEFT, homePx( wide - ( tick ? TICK_CLEARS : COMBO_CLEARS ) ) );
		if (homeHovered( s_pane, row ))
			TheMouse->setCursorTooltip( RoomRuleHint( s_facts.game, rule ) );
		if (!tick)
		{
			drawCombo( homeIn( box, left + wide - COMBO_WIDE, y, left + wide, y + at.control ), COMBO_RULE + rule, ruleWords( rule ), live );
			continue;
		}
		const Real middle = y + at.control / 2.0f;
		const IRegion2D square = homeIn( box, left + wide - TICK, middle - TICK / 2, left + wide, middle + TICK / 2 );
		const IRegion2D lit = homeIn( square, TICK_IN, TICK_IN, TICK - TICK_IN, TICK - TICK_IN );
		homeFill( square, GameMakeColor( 0, 0, 0, 170 ) );
		homeEdge( square, live && homeHovered( s_pane, row ) ? UIStyle::EDGE_LIT : live ? UIStyle::EDGE : UIStyle::FRAME );
		if (RoomRuleValue( s_facts.game, rule ))
			homeFill( lit, live ? UIStyle::ACTIVE : UIStyle::MUTED );
		if (live)
			homeCell( s_pane, row, pressTick, rule );
	}
}

static void pressPreset( Int preset )
{
	RoomPresetSet( s_facts.game, (RoomPreset)preset );
	s_actions->changed( TRUE );
}

void roomPanelRules( const IRegion2D &box )
{
	enum { GAP = 28, HEAD_AT = 82, LINE_AT = 97, ROWS_AT = 112, PRESET_PITCH = 136, PRESET_GAP = 6, PRESET_AIR = 20, GROUPS = 3 };
	static const char *const HEADS[ GROUPS ] = { "GUI:RoomRulesCatEconomy", "GUI:RoomRulesCatCombat", "GUI:RoomRulesCatAI" };
	static const char *const PRESETS[ ROOM_PRESETS ] = { "GUI:RulePresetStandard", "GUI:RulePresetPro", "GUI:RulePresetNoRush", "GUI:RulePresetChaos" };
	const Real right = widthOf( box ) - PAD;
	Real presetRight = right;
	for (Int preset = ROOM_PRESETS; preset-- > 0 && s_facts.hosting && !s_facts.rulesFixed; )
	{
		if (!RoomPresetIsThere( s_facts.game, (RoomPreset)preset ))
			continue;
		const UnicodeString words = TheGameText->fetch( PRESETS[ preset ] );
		const Real wordsWide = homeUnits( homeWidth( words, homeFont( UIStyle::MENU_TEXT_LABEL, TRUE ) ) ) + PRESET_AIR;
		const Real left = presetRight - max( (Real)( PRESET_PITCH - PRESET_GAP ), wordsWide );
		homeTab( s_pane, homeIn( box, left, TAB_TOP, presetRight, TAB_TOP + measures().control + 2 ), words,
			RoomPresetIsOn( s_facts.game, (RoomPreset)preset ), pressPreset, preset, UIStyle::MENU_TEXT_LABEL );
		presetRight = left - PRESET_GAP;
	}
	std::vector<RoomRule> groups[ GROUPS ];
	const std::vector<RoomRule> rules = RoomRulesOfMode( s_facts.game );
	for (size_t i = 0; i < rules.size(); ++i)
	{
		const Bool isCombat = rules[ i ] <= ROOM_RULE_STATS || rules[ i ] == ROOM_RULE_POINTS || rules[ i ] == ROOM_RULE_MINUTES;
		groups[ rules[ i ] <= ROOM_RULE_DAY_NIGHT ? 0 : isCombat ? 1 : 2 ].push_back( rules[ i ] );
	}
	const Real wide = ( right - PAD - ( GROUPS - 1 ) * GAP ) / GROUPS;
	const Real pitch = rulePitchFor( homeUnits( box.hi.y - box.lo.y ) - ROWS_AT, max( groups[ 0 ].size(), max( groups[ 1 ].size(), groups[ 2 ].size() ) ) );
	for (Int group = 0; group < GROUPS; ++group)
	{
		const Real left = PAD + group * ( wide + GAP );
		homeCapitals( TheGameText->fetch( HEADS[ group ] ), xIn( box, left ), yIn( box, HEAD_AT ), UIStyle::ACTIVE );
		drawRule( box, left, left + wide, LINE_AT );
		roomPanelRuleRows( box, groups[ group ], left, wide, ROWS_AT, pitch );
	}
}

/// the few a mode leaves to its host
static void drawRulesCard( Int beside )
{
	enum { HEAD_AT = 22, LINE_AT = 36, ROWS_AT = 46, UNDER = 8 };
	const std::vector<RoomRule> rules = RoomRulesOfMode( s_facts.game );
	const IRegion2D box = openedCard( CARD_WIDE, ROWS_AT + (Real)rules.size() * measures().rulePitch + UNDER, beside );
	const Real wide = widthOf( box ) - 2 * PAD;
	homeCapitals( TheGameText->fetch( "GUI:RoomRules" ), xIn( box, PAD ), yIn( box, HEAD_AT ), UIStyle::ACTIVE );
	drawRule( box, PAD, PAD + wide, LINE_AT );
	roomPanelRuleRows( box, rules, PAD, wide, ROWS_AT, measures().rulePitch );
}

//-------------------------------------------------------------------------------------------------

Bool RoomSetMap( GameInfo *game, const AsciiString &path )
{
	const MapMetaData *map = TheMapCache->findMap( path ), *was = TheMapCache->findMap( game->getMap() );
	if (map == NULL || path.compareNoCase( game->getMap() ) == 0 || ( map->m_isMultiplayer && map->m_numPlayers < RoomHumanCount( game ) ))
		return FALSE;
	// a room with a seat for every start keeps it that way.  A host who asked for fewer has his number, as he has on a
	// generated map, whose starts follow the seats
	const Int seats = RoomSeatCount( game );
	const Bool isFull = was != NULL && was->m_numPlayers == seats && !isGeneratedMapPath( game->getMap() );
	if (map->m_isMultiplayer)
		RoomSetSeats( game, isFull ? map->m_numPlayers : min( seats, map->m_numPlayers ), SLOT_OPEN );
	game->setMap( path );
	game->getSlot( 0 )->setMapAvailability( TRUE );
	game->setMapCRC( map->m_CRC );
	game->setMapSize( map->m_filesize );
	game->resetStartSpots();
	for (Int seat = 0; !map->m_isMultiplayer && seat < MAX_SLOTS; ++seat)		// a mission's map has its own enemies
		if (game->getSlot( seat )->isAI())
			game->getSlot( seat )->setState( SLOT_OPEN );
	return TRUE;
}

static void setMap( const AsciiString &path )
{
	if (RoomSetMap( s_facts.game, path ))
		s_actions->changed( TRUE );
}

static void pressTile( Int index )
{
	s_awaited.clear();
	if (index >= 0)
	{
		const AsciiString path = s_maps[ index ];
		const MapDownload *listed = MapDownloadOf( path );
		if (listed && ( listed->state == MAP_OLD || listed->state == MAP_FAILED ))		// it is played as it is until the next version is here
			MapDownloadWant( path );
		setMap( path );
		return;
	}
	const RoomRandomPick pick = RoomRandomPickRemembered();
	if (!SetRoomRandomMap( s_facts.game, pick.size, pick.kind ))
		return;
	s_folder = FOLDER_RANDOM;
	s_actions->changed( TRUE );
}

/// one that is not here yet: the room takes it as it arrives
static void pressOffer( Int index )
{
	s_awaited = s_offers[ index ];
	s_awaitedOver = s_facts.game->getMap();
	MapDownloadWant( s_awaited );
}

static void pressAllOffers( Int )
{
	for (size_t i = 0; i < s_offers.size(); ++i)
	{
		const MapDownload *listed = MapDownloadOf( s_offers[ i ] );
		if (listed && listed->state != MAP_COMING)
			MapDownloadWant( s_offers[ i ] );
	}
}

static void pressRandom( const RoomRandomPick &pick )
{
	if (!SetRoomRandomMap( s_facts.game, pick.size, pick.kind ))
		return;
	RememberRoomRandomPick( pick );
	s_actions->changed( TRUE );
}

static void pressKind( Int index )
{
	RoomRandomPick pick = RoomRandomPickRemembered();
	pick.kind = RoomRandomKinds()[ index ];
	pressRandom( pick );
}

static void pressSize( Int size )
{
	RoomRandomPick pick = RoomRandomPickRemembered();
	pick.size = size;
	pressRandom( pick );
}

static void pressSpot( Int spot )
{
	const std::vector<RoomStartPick> picks = RoomStartPicks( s_facts.game, spot );
	for (size_t i = 0; i < picks.size(); ++i)
		pickStart( picks[ i ].seat, picks[ i ].spot );
}

/// a right click: his seat gives the spot up and nobody takes it
static void pressSpotAway( Int spot )
{
	const std::vector<RoomStartPick> picks = RoomStartPicks( s_facts.game, spot );
	if (!picks.empty() && picks[ 0 ].spot < 0)
		pickStart( picks[ 0 ].seat, picks[ 0 ].spot );
}

/// along the large map's foot while a version of it comes
static void drawComing( const IRegion2D &at, const MapDownload &map )
{
	enum { STRIP = 58, WORDS_UP = 36, SIDE = 14, BAR_UP = 13, BAR_TALL = 6 };
	const Real wide = widthOf( at ), tall = homeUnits( at.hi.y - at.lo.y );
	homeFill( homeIn( at, 0, tall - STRIP, wide, tall ), GameMakeColor( 0, 0, 0, 215 ) );
	const Int middle = yIn( at, tall - WORDS_UP );
	homeCapitals( TheGameText->fetch( "GUI:MapDownloading" ), xIn( at, SIDE ), middle, UIStyle::EDGE_LIT );
	homeWords( joined( sizeWords( map.megabytes, map.percent ), u" \u00B7 ", UIStyle::percentText( map.percent ) ), homeFont( UIStyle::MENU_TEXT_HINT ),
		xIn( at, wide - SIDE ), middle, UIStyle::INK, HOME_RIGHT );
	drawFetchBar( homeIn( at, SIDE, tall - STRIP, wide - SIDE, tall - BAR_UP ), map.percent, BAR_TALL );
	homeEdge( at, UIStyle::FRAME );
}

/// a map of the site's that is not here: its picture is all there is to show
static void drawListedMap( const IRegion2D &at, const MapDownload &map )
{
	homeFill( at, GameMakeColor( 0, 0, 0, 200 ) );
	if (const Image *preview = homeMapPicture( map.path ))
		UIStyle::coverImage( preview, at.lo.x, at.lo.y, at.hi.x - at.lo.x, at.hi.y - at.lo.y );
	homeEdge( at, UIStyle::FRAME );
	if (map.state == MAP_COMING)
		drawComing( at, map );
}

/// the preview in the map's own shape; a start somebody took wears his colour
static void drawLargeMap( const IRegion2D &at )
{
	enum { RIM = 19, DISC = 16, BRIGHT = 330 };
	const GameInfo *game = s_facts.game;
	const MapDownload *listed = MapDownloadOf( s_awaited.isEmpty() ? game->getMap() : s_awaited );
	if (listed && TheMapCache->find( listed->path ) == TheMapCache->end())
	{
		drawListedMap( at, *listed );
		return;
	}
	const MapMetaData *map = TheMapCache->findMap( game->getMap() );
	homeFill( at, GameMakeColor( 0, 0, 0, 200 ) );
	if (map == NULL)
	{
		homeEdge( at, UIStyle::FRAME );
		homeWords( homeMapName( game->getMap() ), homeFont( UIStyle::MENU_TEXT_BODY ), centreOf( at ), middleOf( at ), UIStyle::MUTED, HOME_CENTRE, at.hi.x - at.lo.x );
		return;
	}
	const Real across = map->m_extent.hi.x - map->m_extent.lo.x, down = map->m_extent.hi.y - map->m_extent.lo.y;
	const Real scale = min( ( at.hi.x - at.lo.x ) / across, ( at.hi.y - at.lo.y ) / down );
	const Int wide = REAL_TO_INT( across * scale ), tall = REAL_TO_INT( down * scale );
	const Int left = centreOf( at ) - wide / 2, top = middleOf( at ) - tall / 2;
	if (const Image *preview = homeMapPicture( game->getMap() ))
		TheDisplay->drawImage( preview, left, top, left + wide, top + tall );
	homeEdge( at, UIStyle::FRAME );
	const Bool answers = s_facts.seatOpen || s_facts.hosting;
	for (Int spot = 0; spot < map->m_numPlayers; ++spot)
	{
		AsciiString name;
		name.format( "Player_%d_Start", spot + 1 );
		const WaypointMap::const_iterator start = map->m_waypoints.find( name );
		if (start == map->m_waypoints.end())
			continue;
		Int taker = -1;
		for (Int seat = 0; seat < MAX_SLOTS; ++seat)
			if (slotOf( seat ).isOccupied() && slotOf( seat ).getStartPos() == spot)
				taker = seat;
		const Int x = left + REAL_TO_INT( ( start->second.x - map->m_extent.lo.x ) * scale );
		const Int y = top + tall - REAL_TO_INT( ( start->second.y - map->m_extent.lo.y ) * scale );
		const Color color = taker < 0 ? UIStyle::CARD : homeSeatColor( slotOf( taker ).getColor() );
		UnsignedByte red, green, blue, alpha;
		GameGetColorComponents( color, &red, &green, &blue, &alpha );
		const Int rim = homePx( (Real)RIM );
		const IRegion2D disc = { { x - rim, y - rim }, { x + rim, y + rim } };
		const Bool hovered = answers && homeHovered( s_pane, disc );
		homeDisc( x, y, rim, hovered ? UIStyle::EDGE_LIT : GameMakeColor( 0, 0, 0, 255 ) );
		homeDisc( x, y, homePx( (Real)DISC ), GameMakeColor( red, green, blue, 255 ) );
		homeWords( plainNumber( spot + 1 ), homeFont( HOME_TAB_TEXT, TRUE ), x, y,
			taker >= 0 && red + green + blue > BRIGHT ? GameMakeColor( 0, 0, 0, 255 ) : UIStyle::INK, HOME_CENTRE );
		if (hovered && taker >= 0)
			TheMouse->setCursorTooltip( slotOf( taker ).isHuman() ? slotOf( taker ).getName() : levelWords( SlotPickOf( &slotOf( taker ) ) ) );
		if (answers)
			homeCell( s_pane, disc, pressSpot, spot, pressSpotAway );
	}
	if (listed && listed->state == MAP_COMING)
		drawComing( at, *listed );
}

/// a map nobody has seen yet: how large, and how many start on it
static void drawUnseenMap( const IRegion2D &at )
{
	enum { SIZES_ACROSS = 3, SIZES_DOWN = ( RANDOM_MAP_SIZE_COUNT + SIZES_ACROSS - 1 ) / SIZES_ACROSS, SIZE_GAP = 6, HEAD_UP = 8 };
	const Real control = (Real)measures().control, wide = widthOf( at ), tall = homeUnits( at.hi.y - at.lo.y );
	const Real sizesTop = tall - SIZES_DOWN * ( control + SIZE_GAP ), headAt = sizesTop - 2 * HEAD_UP;
	const IRegion2D unseen = homeIn( at, 0, 0, wide, s_facts.hosting ? headAt - 20 : tall );
	homeFill( unseen, GameMakeColor( 0, 0, 0, 200 ) );
	homeEdge( unseen, UIStyle::FRAME );
	homeWords( UnicodeString( u"?" ), homeFont( UIStyle::MENU_TEXT_TITLE, TRUE ), centreOf( unseen ), middleOf( unseen ) - homePx( 20.0f ), UIStyle::INK, HOME_CENTRE );
	homeWords( counted( "GUI:RandomMapSpots", openSeatCount() ), homeFont( UIStyle::MENU_TEXT_BODY ), centreOf( unseen ), middleOf( unseen ) + homePx( 28.0f ), UIStyle::MUTED, HOME_CENTRE );
	if (!s_facts.hosting)
		return;
	homeCapitals( TheGameText->fetch( "GUI:RandomMapSize" ), at.lo.x, yIn( at, headAt ), UIStyle::ACTIVE );
	const Int now = RoomRandomPickRemembered().size;
	const Real pitch = ( wide + SIZE_GAP ) / SIZES_ACROSS;
	for (Int size = 0; size < RANDOM_MAP_SIZE_COUNT; ++size)
	{
		const Real left = size % SIZES_ACROSS * pitch, top = sizesTop + size / SIZES_ACROSS * ( control + SIZE_GAP );
		homeTab( s_pane, homeIn( at, left, top, left + pitch - SIZE_GAP, top + control ), TheGameText->fetch( RandomMapSizeLabel( size ) ), size == now, pressSize, size, UIStyle::MENU_TEXT_HINT );
	}
}

/// players: how many the map is made for, on its corner, 0 for none to tell
static void drawTile( const IRegion2D &at, const UnicodeString &words, const Image *picture, Bool picked, HomePress press, Int index, Int players = 0 )
{
	enum { WORDS_UNDER = 14, PLAYERS_WIDE = 24, PLAYERS_TALL = 20 };
	const Bool hovered = homeHovered( s_pane, at );
	homeFill( at, GameMakeColor( 0, 0, 0, 150 ) );
	if (picture)
	{
		UIStyle::coverImage( picture, at.lo.x, at.lo.y, at.hi.x - at.lo.x, at.hi.y - at.lo.y );
		if (!picked && !hovered)
			homeFill( at, GameMakeColor( 0, 0, 0, 38 ) );
	}
	else
		homeWords( UnicodeString( u"?" ), homeFont( UIStyle::MENU_TEXT_BOX_TITLE, TRUE ), centreOf( at ), middleOf( at ), UIStyle::INK, HOME_CENTRE );
	if (players > 0)
	{
		const IRegion2D corner = homeIn( at, 0, 0, PLAYERS_WIDE, PLAYERS_TALL );
		homeFill( corner, GameMakeColor( 0, 0, 0, 200 ) );
		homeWords( plainNumber( players ), homeFont( UIStyle::MENU_TEXT_LABEL, TRUE ), centreOf( corner ), middleOf( corner ), UIStyle::INK, HOME_CENTRE );
	}
	drawPickedEdge( at, picked, hovered );
	homeWords( words, homeFont( UIStyle::MENU_TEXT_LABEL, picked ), centreOf( at ), at.hi.y + homePx( (Real)WORDS_UNDER ), picked ? UIStyle::ACTIVE : UIStyle::INK, HOME_CENTRE,
		at.hi.x - at.lo.x + homePx( 4.0f ) );
	homeCell( s_pane, at, press, index );
}

/// over the tile of a map the site has another version of, or one that is not here at all: how much of it came, the
/// mark that fetches it, and the size under its name
static void drawTileDownload( const IRegion2D &at, const MapDownload &map, Bool isHere )
{
	enum { SIZE_UNDER = 32, BAR_TALL = 5, MARK = 17, BADGE_TALL = 19, BADGE_SIDE = 6 };
	const Bool isComing = map.state == MAP_COMING;
	if (isHere && !isComing)
	{
		if (map.state == MAP_HERE)
			return;
		const UnicodeString words = TheGameText->fetch( "GUI:MapNewVersion" );
		GameFont *font = homeFont( UIStyle::MENU_TEXT_LABEL, TRUE );
		const Int wide = min( at.hi.x - at.lo.x, homeWidth( words, font ) + 2 * homePx( (Real)BADGE_SIDE ) );
		const IRegion2D badge = { { at.hi.x - wide, at.hi.y - homePx( (Real)BADGE_TALL ) }, at.hi };
		homeFill( badge, GameMakeColor( 0, 0, 0, 225 ) );
		homeEdge( badge, UIStyle::EDGE_LIT );
		homeWords( words, font, centreOf( badge ), middleOf( badge ), UIStyle::EDGE_LIT, HOME_CENTRE, wide - homePx( 4.0f ) );
		return;
	}
	const Bool isLit = MapDownloadsOnline() && homeHovered( s_pane, at );
	const IRegion2D inner = { { at.lo.x + 1, at.lo.y + 1 }, { at.hi.x - 1, at.hi.y - 1 } };
	homeFill( inner, GameMakeColor( 0, 0, 0, isComing || isLit ? 110 : MapDownloadsOnline() ? 150 : 190 ) );
	if (isComing)
	{
		homeWords( UIStyle::percentText( map.percent ), homeFont( UIStyle::MENU_TEXT_BODY, TRUE ), centreOf( at ), middleOf( at ), UIStyle::INK, HOME_CENTRE );
		drawFetchBar( inner, map.percent, BAR_TALL );
	}
	else if (MapDownloadsOnline())
	{
		const Int x = centreOf( at ), y = middleOf( at ), half = homePx( (Real)MARK );
		const Color color = map.state == MAP_FAILED ? HOME_RED : UIStyle::EDGE_LIT;
		const IRegion2D box = { { x - half, y - half }, { x + half, y + half } };
		homeFill( box, GameMakeColor( 0, 0, 0, 170 ) );
		homeEdge( box, color );
		const Int up = homePx( 8.0f ), tip = homePx( 4.0f ), side = homePx( 5.0f ), foot = homePx( 9.0f );
		homeStroke( { { x, y - up }, { x, y + tip } }, 2.0f, color );
		homeStroke( { { x - side, y - tip / 2 }, { x, y + tip }, { x + side, y - tip / 2 } }, 2.0f, color );
		homeStroke( { { x - side - 1, y + foot }, { x + side + 1, y + foot } }, 2.0f, color );
	}
	if (!isHere)
		homeWords( sizeWords( map.megabytes, isComing ? map.percent : -1 ), homeFont( UIStyle::MENU_TEXT_LABEL ), centreOf( at ), at.hi.y + homePx( (Real)SIZE_UNDER ),
			UIStyle::MUTED, HOME_CENTRE );
}

enum { LARGE_MAP = 392, LIST_LEFT = 428, FOLDER_WIDE = 194, TILES_ACROSS = 4, TILE_GAP = 8, TILES_BAR = 14 };

/// how many play on it at most, 0 for a map that has none to count, a mission's
static Int playersOf( const AsciiString &path )
{
	const MapDownload *listed = MapDownloadOf( path );
	if (listed && TheMapCache->find( listed->path ) == TheMapCache->end())
		return min( listed->players, MAX_MATCH_PLAYERS );
	const MapMetaData *map = TheMapCache->findMap( path );
	return map && map->m_isMultiplayer ? min( map->m_numPlayers, MAX_MATCH_PLAYERS ) : 0;
}

/// the folder's maps with a start for every player here, whose name holds what was typed, the smallest first.  With
/// nothing typed the first in sight are those for as many as the room seats
static void gatherMaps( void )
{
	const UnicodeString typed = s_search ? GadgetTextEntryGetText( s_search ) : UnicodeString::TheEmptyString;
	const Int humans = RoomHumanCount( s_facts.game );
	AsciiString made, ascii;
	ascii.translate( typed );
	made.format( "%d %d %s", s_folder, humans, ascii.str() );
	const Bool isAsBefore = made == s_mapsFor;
	if (isAsBefore && s_shelfFor == MapDownloadsShelf())
		return;
	s_mapsFor = made;
	s_shelfFor = MapDownloadsShelf();
	s_maps.clear();
	s_offers.clear();
	if (s_folder == FOLDER_REFORGED)
		for (const AsciiString &offer : MapsToDownload( max( (Int)LEAST_SEATS, humans ) ))
			if (homeSearchFinds( homeMapName( offer ), typed ))
				s_offers.push_back( offer );
	std::vector<AsciiString> offered = mapsOffered( (MapFolder)s_folder, max( (Int)LEAST_SEATS, humans ) );
	if (s_facts.isSkirmish && s_folder == FOLDER_UNOFFICIAL)
	{
		const std::vector<AsciiString> missions = mapsOffered( MAP_FOLDER_USER, 0, FALSE );
		offered.insert( offered.end(), missions.begin(), missions.end() );
	}
	for (size_t i = 0; i < offered.size(); ++i)
		if (homeSearchFinds( homeMapName( offered[ i ] ), typed ))
			s_maps.push_back( offered[ i ] );
	if (isAsBefore)		// a map more or less of the site's: the list stays where he has it
		return;
	const Int seats = openSeatCount();
	size_t first = 0;
	while (typed.isEmpty() && s_folder != FOLDER_REFORGED && first < s_maps.size() && playersOf( s_maps[ first ] ) > 0 && playersOf( s_maps[ first ] ) < seats)
		++first;
	s_firstTile = (Int)first;
}

static void scrollTiles( Int row )
{
	s_firstTile = row * TILES_ACROSS;
}

/// a line of the Reforged list, which scrolls line by line
struct TileLine
{
	enum Kind { HERE_HEAD, HERE, OFFERS_HEAD, OFFERS } kind;
	Int first;					///< of its tiles
	Real tall;
};

static std::vector<TileLine> tileLines( void )
{
	enum { HEAD = 28, HEAD_AFTER_TILES = 44, SIZE_LINE = 18 };
	const Real pitch = (Real)measures().tilePitch;
	std::vector<TileLine> lines;
	if (!s_offers.empty() && !s_maps.empty())		// with one kind alone the list says which itself
		lines.push_back( { TileLine::HERE_HEAD, 0, HEAD } );
	for (Int first = 0; first < (Int)s_maps.size(); first += TILES_ACROSS)
		lines.push_back( { TileLine::HERE, first, pitch } );
	if (!s_offers.empty())
		lines.push_back( { TileLine::OFFERS_HEAD, 0, s_maps.empty() ? (Real)HEAD : (Real)HEAD_AFTER_TILES } );
	for (Int first = 0; first < (Int)s_offers.size(); first += TILES_ACROSS)
		lines.push_back( { TileLine::OFFERS, first, pitch + SIZE_LINE } );
	return lines;
}

/// "DOWNLOADED 3", a line, and for the others the key that fetches them all
static void drawTileHead( const IRegion2D &box, Real right, Real foot, const TileLine &line )
{
	enum { UP = 18, COUNT_AFTER = 8, LINE_AFTER = 12, KEY_SIDE = 12, KEY_HALF = 13, KEY_GAP = 8, KEY_TEXT = 13 };
	const Bool isOffers = line.kind == TileLine::OFFERS_HEAD, isOnline = MapDownloadsOnline();
	const Int middle = yIn( box, foot - UP );
	Int left = xIn( box, LIST_LEFT );
	left += homeCapitals( TheGameText->fetch( isOffers ? "GUI:MapsToDownload" : "GUI:MapsHere" ), left, middle,
		!isOffers ? UIStyle::ACTIVE : isOnline ? UIStyle::EDGE_LIT : UIStyle::MUTED ) + homePx( (Real)COUNT_AFTER );
	left += homeWords( plainNumber( (Int)( isOffers ? s_offers : s_maps ).size() ), homeFont( UIStyle::MENU_TEXT_HINT, TRUE ), left, middle, UIStyle::INK );
	Real end = right - TILES_BAR;
	if (isOffers && !isOnline)
		end -= homeUnits( homeWords( TheGameText->fetch( "GUI:MapsOffline" ), homeFont( UIStyle::MENU_TEXT_LABEL ), xIn( box, end ), middle, UIStyle::MUTED, HOME_RIGHT ) ) + KEY_GAP;
	else if (isOffers)
	{
		Real megabytes = 0.0f;
		for (size_t i = 0; i < s_offers.size(); ++i)
			if (const MapDownload *listed = MapDownloadOf( s_offers[ i ] ))
				megabytes += listed->state != MAP_COMING ? listed->megabytes : 0.0f;
		if (megabytes > 0.0f)
		{
			UnicodeString words;
			words.format( TheGameText->fetch( "GUI:MapsDownloadAll" ).str(), sizeWords( megabytes ).str() );
			const Real wide = homeUnits( homeWidth( words, homeFont( KEY_TEXT, TRUE ) ) ) + 2 * KEY_SIDE;
			homeKey( s_pane, homeIn( box, end - wide, foot - UP - KEY_HALF, end, foot - UP + KEY_HALF ), words, pressAllOffers, 0, TRUE, KEY_TEXT );
			end -= wide + KEY_GAP;
		}
	}
	drawRule( box, homeUnits( left - box.lo.x ) + LINE_AFTER, end, foot - UP );
}

/// the site's maps: the ones that are here, then the ones a press brings
static void drawReforgedTiles( const IRegion2D &box, Real right )
{
	MapDownloadsRefresh();		// new ones may be up since the game started, and the way there may be back
	const std::vector<TileLine> lines = tileLines();
	const Real room = homeUnits( box.hi.y - box.lo.y ) - PAGE_CONTENT + ( measures().tilePitch - measures().tileTall ) / 2;
	const Int all = (Int)lines.size();
	Int last = all;				// the first line from which everything down to the end is in sight
	for (Real tall = 0.0f; last > 0 && tall + lines[ last - 1 ].tall <= room; --last)
		tall += lines[ last - 1 ].tall;
	const Int first = max( 0, min( s_firstTile / TILES_ACROSS, min( last, all - 1 ) ) );
	s_firstTile = first * TILES_ACROSS;
	const Real pitch = ( right - TILES_BAR - LIST_LEFT + TILE_GAP ) / TILES_ACROSS;
	Real top = PAGE_CONTENT;
	Int end = first;
	for (; end < all && ( end == first || top - PAGE_CONTENT + lines[ end ].tall <= room ); top += lines[ end++ ].tall)
	{
		const TileLine &line = lines[ end ];
		if (line.kind == TileLine::HERE_HEAD || line.kind == TileLine::OFFERS_HEAD)
		{
			drawTileHead( box, right, top + line.tall, line );
			continue;
		}
		const Bool isHere = line.kind == TileLine::HERE;
		const std::vector<AsciiString> &maps = isHere ? s_maps : s_offers;
		const AsciiString picked = s_awaited.isEmpty() ? s_facts.game->getMap() : s_awaited;
		for (Int i = line.first; i < min( line.first + TILES_ACROSS, (Int)maps.size() ); ++i)
		{
			const Real left = LIST_LEFT + ( i - line.first ) * pitch;
			const IRegion2D tile = homeIn( box, left, top, left + pitch - TILE_GAP, top + measures().tileTall );
			drawTile( tile, homeMapName( maps[ i ] ), homeMapPicture( maps[ i ] ), maps[ i ].compareNoCase( picked ) == 0, isHere ? pressTile : pressOffer, i,
				playersOf( maps[ i ] ) );
			if (const MapDownload *listed = MapDownloadOf( maps[ i ] ))
				drawTileDownload( tile, *listed, isHere );
		}
	}
	if (first > 0 || end < all)
		homeScrollBar( homeIn( box, right - 4, PAGE_CONTENT, right, PAGE_CONTENT + room - TILE_GAP ), first, end, all, s_pane, scrollTiles );
}

/// "?" for a random one first, then the maps; a page's fill of whole rows
static void drawMapTiles( const IRegion2D &box, Real right )
{
	const Measures &at = measures();
	gatherMaps();
	if (s_folder == FOLDER_REFORGED && !( s_maps.empty() && s_offers.empty() ))
	{
		drawReforgedTiles( box, right );
		return;
	}
	const Bool random = !s_facts.rulesFixed && s_folder != FOLDER_REFORGED && s_mapsFor.endsWith( " " );		// nothing typed
	const Int extra = random ? 1 : 0, all = (Int)s_maps.size() + extra, rows = ( all + TILES_ACROSS - 1 ) / TILES_ACROSS;
	const Int shown = max( 1, (Int)( ( homeUnits( box.hi.y - box.lo.y ) - PAGE_CONTENT + ( at.tilePitch - at.tileTall ) / 2 ) / at.tilePitch ) );
	const Int firstRow = max( 0, min( s_firstTile / TILES_ACROSS, rows - shown ) );
	s_firstTile = firstRow * TILES_ACROSS;
	const Real pitch = ( right - TILES_BAR - LIST_LEFT + TILE_GAP ) / TILES_ACROSS;
	if (all == 0)
		homeWords( TheGameText->fetch( "GUI:RoomNoMaps" ), homeFont( UIStyle::MENU_TEXT_BODY ), xIn( box, ( LIST_LEFT + right ) / 2 ),
			yIn( box, PAGE_CONTENT + (Real)at.tileTall / 2 ), UIStyle::MUTED, HOME_CENTRE );
	for (Int i = s_firstTile; i < min( all, ( firstRow + shown ) * TILES_ACROSS ); ++i)
	{
		const Real left = LIST_LEFT + i % TILES_ACROSS * pitch, top = PAGE_CONTENT + (Real)( i / TILES_ACROSS - firstRow ) * at.tilePitch;
		const IRegion2D tile = homeIn( box, left, top, left + pitch - TILE_GAP, top + at.tileTall );
		if (i < extra)
			drawTile( tile, TheGameText->fetch( "GUI:LoadRandomMap" ), NULL, FALSE, pressTile, -1 );
		else
			drawTile( tile, homeMapName( s_maps[ i - extra ] ), homeMapPicture( s_maps[ i - extra ] ), s_maps[ i - extra ].compareNoCase( s_facts.game->getMap() ) == 0, pressTile, i - extra,
				playersOf( s_maps[ i - extra ] ) );
	}
	if (rows > shown)
		homeScrollBar( homeIn( box, right - 4, PAGE_CONTENT, right, PAGE_CONTENT + (Real)shown * at.tilePitch - TILE_GAP ), firstRow, firstRow + shown, rows, s_pane, scrollTiles );
}

static IRegion2D searchBox( const IRegion2D &box )
{
	return homeIn( box, LIST_LEFT + FOLDER_WIDE + 10, TAB_TOP, widthOf( box ) - PAD, TAB_TOP + measures().control + 2 );
}

/// the field takes words: the maps are in sight and nothing lies over them
static Bool searches( void )
{
	return s_mapsBox.hi.x > s_mapsBox.lo.x && s_opened == ( s_facts.isSkirmish ? OPENED_NOTHING : OPENED_MAP ) && s_facts.hosting
		&& s_folder != FOLDER_RANDOM && s_combo == COMBO_NONE;
}

/// the map large with who starts where, and for the host every map with room for his seats
void roomPanelMaps( const IRegion2D &box )
{
	s_mapsBox = box;
	const Real right = widthOf( box ) - PAD, foot = homeUnits( box.hi.y - box.lo.y ) - PAD + 2;
	const IRegion2D large = homeIn( box, PAD, PAGE_CONTENT, PAD + LARGE_MAP, foot );
	const Bool made = isGeneratedMapPath( s_facts.game->getMap() );
	if (made)
		drawUnseenMap( large );
	else
		drawLargeMap( large );
	if (!s_facts.hosting)
	{
		homeWords( made ? TheGameText->fetch( "GUI:RandomMapName" ) : homeMapName( s_facts.game->getMap() ), homeFont( UIStyle::MENU_TEXT_BOX_TITLE, TRUE ), xIn( box, LIST_LEFT ),
			yIn( box, PAGE_CONTENT + 14 ), UIStyle::INK, HOME_LEFT, homePx( right - LIST_LEFT ), TRUE );
		homeWords( counted( "GUI:RoomMapPlayers", openSeatCount() ), homeFont( UIStyle::MENU_TEXT_BODY ), xIn( box, LIST_LEFT ), yIn( box, PAGE_CONTENT + 42 ), UIStyle::MUTED );
		return;
	}
	const std::vector<Choice> folders = choicesOf( COMBO_FOLDER );
	drawCombo( homeIn( box, LIST_LEFT, TAB_TOP, LIST_LEFT + FOLDER_WIDE, TAB_TOP + measures().control + 2 ), COMBO_FOLDER,
		folders[ min( s_folder, (Int)folders.size() - 1 ) ].words, TRUE );
	if (s_folder != FOLDER_RANDOM)
	{
		const IRegion2D field = searchBox( box );
		homeSearchField( field, s_search );
		if (s_search->winIsHidden())		// or it would lie over what is open
		{
			enum { ENTRY_INSET = 7 };		// pixels, as OnlineHome.cpp's drawHomeEntry has them
			const UnicodeString typed = GadgetTextEntryGetText( s_search );
			const Int left = homeSearchWords( field ).lo.x + ENTRY_INSET;
			homeWords( typed.isEmpty() ? TheGameText->fetch( "GUI:RoomFindMap" ) : typed, homeFont( UIStyle::MENU_TEXT_BODY ), left, middleOf( field ),
				typed.isEmpty() ? UIStyle::MUTED : UIStyle::INK, HOME_LEFT, field.hi.x - ENTRY_INSET - left, TRUE );
		}
		drawMapTiles( box, right );
		return;
	}
	const AsciiString now = RoomRandomPickRemembered().kind;
	const std::vector<AsciiString> kinds = RoomRandomKinds();
	const Real pitch = ( right - TILES_BAR - LIST_LEFT + TILE_GAP ) / TILES_ACROSS;
	for (Int i = 0; i < (Int)kinds.size(); ++i)
	{
		const Real left = LIST_LEFT + i % TILES_ACROSS * pitch, top = PAGE_CONTENT + (Real)( i / TILES_ACROSS ) * measures().tilePitch;
		const AsciiString sample = RoomRandomKindSample( kinds[ i ] );
		drawTile( homeIn( box, left, top, left + pitch - TILE_GAP, top + measures().tileTall ), TheGameText->fetch( RoomRandomKindLabel( kinds[ i ] ) ),
			sample.isEmpty() ? NULL : homeMapPicture( sample ), made && kinds[ i ] == now, pressKind, i );
	}
}

//-------------------------------------------------------------------------------------------------
// The pane.
//-------------------------------------------------------------------------------------------------

static void drawOpened( const IRegion2D &column )
{
	const Real cells = ( measures().cellsTop + measures().cellsFoot ) / 2.0f;
	switch (s_opened)
	{
		case OPENED_SEAT:
		{
			Int beside = yIn( column, (Real)measures().listTop );
			for (size_t i = 0; i < s_placed.size(); ++i)
				if (s_placed[ i ].seat == s_openedSeat)
					beside = yIn( column, s_placed[ i ].top + SEAT_TALL / 2 );
			if (s_openedSeat == mySeat() || slotOf( s_openedSeat ).isAI())
				drawSeatCard( beside );
			else
				drawPlayerCard( beside );
			break;
		}
		case OPENED_PLAYERS:
			drawPlayersPage();
			break;
		case OPENED_MAP:
			roomPanelMaps( openedPage() );
			break;
		case OPENED_RULES:
			if (rulesFillPage())
				roomPanelRules( openedPage() );
			else
				drawRulesCard( yIn( column, cells ) );
			break;
		default:
			break;
	}
}

static void pressLevel( Int level )
{
	RoomRuleSet( s_facts.game, ROOM_RULE_AOD_LEVEL, level );
	s_actions->changed( TRUE );
}

/// a mode for one player has no seats to list: his own, and how hard an Art of Defense is, which matters most there
static void drawAlone( const IRegion2D &column )
{
	enum { TOP = 220, TABS_AFTER = 18, TAB_TALL = 50, LEVEL_PITCH = 58, SEAT_AFTER = 20 };
	Real y = TOP;
	if (IsAodMap( s_facts.game->getMap() ))
	{
		homeCapitals( TheGameText->fetch( RoomRuleLabel( s_facts.game, ROOM_RULE_AOD_LEVEL ) ), column.lo.x, yIn( column, y ), UIStyle::ACTIVE );
		y += TABS_AFTER;
		const Int now = RoomRuleValue( s_facts.game, ROOM_RULE_AOD_LEVEL );
		const std::vector<Int> levels = RoomRuleChoices( s_facts.game, ROOM_RULE_AOD_LEVEL );
		for (size_t i = 0; i < levels.size(); ++i, y += LEVEL_PITCH)
			homeTab( s_pane, homeIn( column, 0, y, COLUMN, y + TAB_TALL ), RoomRuleWords( ROOM_RULE_AOD_LEVEL, levels[ i ] ), levels[ i ] == now, pressLevel, levels[ i ],
				UIStyle::MENU_TEXT_BODY );
		y += SEAT_AFTER;
	}
	const PlacedSeat mine = { mySeat(), y, FALSE };
	s_placed.assign( 1, mine );
	drawSeat( homeIn( column, 0, y, COLUMN, y + SEAT_TALL ), mine.seat );
}

/// under all the bar draws: while something is open beside it, a click on the bar's empty places closes that
static void closeFromBar( GameWindow *window, const IRegion2D &bar )
{
	if (s_opened != OPENED_NOTHING || s_combo != COMBO_NONE)
		homeCell( window, bar, closeOpened );
}

/// the page, the bar at its right, and what opens over the page
static void drawSkirmish( GameWindow *window )
{
	homeStandOn( TRUE );
	const IRegion2D pane = homePaneBegin( window );
	homeCell( window, pane, s_combo != COMBO_NONE ? closeOpened : NULL );		// under all the page draws: a click on nothing closes a list
	s_actions->page( window );

	const AsciiString map = s_awaited.isEmpty() ? s_facts.game->getMap() : s_awaited;
	homeStandingBar( window, isGeneratedMapPath( map ) ? NULL : homeMapPicture( map ), s_facts.hostMode );
	const Int barLeft = homeRect( HOME_BAR_LEFT, 0, HOME_BAR_LEFT, 0 ).lo.x;
	closeFromBar( window, { { barLeft, pane.lo.y }, pane.hi } );
	const IRegion2D column = columnBox( 0 );
	drawHead( column );
	if (takesComputers())
	{
		drawCells( column );
		drawSeats( column );
	}
	else
		drawAlone( column );
	drawSkirmishFoot( column );
	if (s_opened != OPENED_NOTHING)
	{
		enum { PAGE_DARKER = 150 };		// as homeBarGround's behind an online room
		const IRegion2D page = { pane.lo, { barLeft, pane.hi.y } };
		homeFill( page, GameMakeColor( 0, 0, 0, PAGE_DARKER ) );
		homeCell( window, page, closeOpened );
		drawOpened( column );
	}
	if (s_combo != COMBO_NONE)
		drawChoices();
	homeStandOn( FALSE );
}

static void drawRoom( GameWindow *window, WinInstanceData *instData )
{
	if (s_facts.game == NULL)
		return;
	s_mapsBox.lo = s_mapsBox.hi = ICoord2D();
	if (s_facts.isSkirmish)
	{
		drawSkirmish( window );
		return;
	}
	enum { HEAD_FADE = 48 };
	Int slide;
	const IRegion2D bar = homeBarGround( window, s_facts.hostMode, s_since, pressBeside, slide );
	closeFromBar( window, bar );
	IRegion2D shade = bar;
	shade.lo.x += homePx( 2.0f );
	shade.hi.y = shade.lo.y + homePx( (Real)HEAD_FADE );
	homeFade( shade, 220, 0, FALSE );
	const IRegion2D column = columnBox( slide );
	drawHead( column );
	drawCells( column );
	drawSeats( column );
	drawFoot( column, slide );
	if (s_actions->folded)
		homeBarFold( window, bar, fold );
	drawOpened( column );
	if (s_combo != COMBO_NONE)
		drawChoices();
}

void roomPanelListed( GameWindow *pane, const RoomPanelFacts &facts )
{
	static const RoomPanelActions NOTHING = {};
	if (s_pane)		// the room itself is there
		return;
	s_pane = pane;
	s_actions = &NOTHING;
	s_facts = facts;
	s_opened = OPENED_NOTHING;
	const IRegion2D column = columnBox( 0 );
	drawHead( column );
	drawCells( column );
	drawSeats( column );
	s_pane = NULL;
	s_facts.game = NULL;
}

void roomPanelTurnListed( Int lines )
{
	s_firstSeat = max( 0, s_firstSeat + lines );
}

/// the wheel moves the list under the pointer
static void scroll( Int lines )
{
	const ICoord2D mouse = TheMouse->getMouseStatus()->pos;
	const auto over = [ &mouse ]( const IRegion2D &box )
	{
		return mouse.x >= box.lo.x && mouse.x < box.hi.x && mouse.y >= box.lo.y && mouse.y < box.hi.y;
	};
	if (s_combo != COMBO_NONE)
		s_firstChoice += over( s_choicesBox ) ? lines : 0;
	else if (s_facts.isSkirmish ? s_opened == OPENED_NOTHING && over( s_mapsBox ) : s_opened != OPENED_NOTHING && over( s_openedBox ))
		s_firstTile = max( 0, s_firstTile + lines * TILES_ACROSS );
	else
		s_firstSeat = max( 0, s_firstSeat + lines );
}

static WindowMsgHandledType roomSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	if (msg != GWM_DESTROY)
		return msg == GWM_INPUT_FOCUS ? MSG_HANDLED : MSG_IGNORED;		// the search field alone takes the keyboard
	if (window == s_pane)
	{
		s_pane = s_search = NULL;
		s_facts.game = NULL;
	}
	return MSG_HANDLED;
}

void roomPanelOpen( GameWindow *parent, const RoomPanelActions *actions )
{
	s_actions = actions;
	s_since = Clock_Milliseconds();
	s_firstSeat = 0;
	s_opened = OPENED_NOTHING;
	s_combo = COMBO_NONE;
	s_countHeld = 0;
	s_mapSeen.clear();
	s_mapsFor.clear();
	s_awaited.clear();
	s_facts.game = NULL;		// nothing is drawn before the first tick
	s_pane = homeMakePane( parent, "RoomPanel.wnd:Room", roomSystem, drawRoom, scroll );
	s_search = homeMakeEntry( s_pane, "RoomPanel.wnd:Search", s_pane );
	s_search->winHide( TRUE );
}

void roomPanelClose( void )
{
	if (s_pane)
		TheWindowManager->winDestroy( s_pane );
	s_pane = s_search = NULL;
	s_awaited.clear();
	s_facts.game = NULL;
}

Bool roomPanelIsOpen( void )
{
	return s_pane != NULL;
}

/// the map he picked is here, and the room takes it; or it never will be, or he has another one now
static void tickAwaited( void )
{
	if (s_awaited.isEmpty())
		return;
	const AsciiString path = s_awaited;
	const MapDownload *listed = MapDownloadOf( path );
	const Bool isHere = TheMapCache->find( path ) != TheMapCache->end(), isWaited = s_facts.hosting && s_facts.game->getMap() == s_awaitedOver;
	if (isWaited && !isHere && listed && listed->state == MAP_COMING)
		return;
	s_awaited.clear();
	if (isWaited && isHere)
		setMap( path );
}

void roomPanelTick( const RoomPanelFacts &facts )
{
	if (s_pane == NULL)
		return;
	s_facts = facts;
	tickAwaited();
	homeStandOn( s_facts.isSkirmish );
	const IRegion2D pane = homeBarPane();
	s_pane->winSetPosition( pane.lo.x, pane.lo.y );
	s_pane->winSetSize( pane.hi.x - pane.lo.x, pane.hi.y - pane.lo.y );
	if (s_facts.isSkirmish && s_facts.game->getMap() != s_mapSeen)		// a preset's or another mode's map brings its folder
	{
		s_mapSeen = s_facts.game->getMap();
		s_folder = folderNow();
	}
	if (s_countHeld > 0 && TheMouse->getMouseStatus()->leftState == MBS_Up)
	{
		const Int count = s_countHeld;
		s_countHeld = 0;
		if (playersMayChange() && count != openSeatCount())
			setCount( count );
	}

	// what stood open for something the room no longer has
	const Bool gone = s_opened == OPENED_SEAT ? !seatHasCard( s_openedSeat )
		: ( s_opened == OPENED_PLAYERS || s_opened == OPENED_MAP ) && !pageIsThere( s_opened - OPENED_PLAYERS );
	if (gone)
		closeOpened( 0 );

	enum { MOST_TYPED = 40 };
	const Bool shown = searches();
	if (s_search->winIsHidden() == shown)
		s_search->winHide( !shown );
	if (shown)
		homeSearchEntry( s_search, searchBox( s_mapsBox ), TheGameText->fetch( "GUI:RoomFindMap" ), MOST_TYPED );
	homeStandOn( FALSE );
}

const AsciiString &roomPanelAwaited( void )
{
	return s_awaited;
}

Bool roomPanelEscape( void )
{
	if (s_pane == NULL || ( s_combo == COMBO_NONE && s_opened == OPENED_NOTHING ))
		return FALSE;
	if (s_combo != COMBO_NONE)
		s_combo = COMBO_NONE;
	else
		closeOpened( 0 );
	return TRUE;
}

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

// FILE: SoloUnits.cpp ////////////////////////////////////////////////////////////////////////////
//
// The Units page (SoloShell.h), the offline game's and the online one's: every unit the three sides' armies train and
// every building they put up in one grid, and a page for the one he presses, with the unit alive in the middle, what it
// does and what it needs.  Its names, figures and upgrades are its build button's card (BuildCard.h), its abilities the
// buttons of its own command bar.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include <algorithm>
#include <vector>

#include "Common/PlayerTemplate.h"
#include "Common/ProductionPrerequisite.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/BuildCard.h"
#include "GameClient/ControlBar.h"
#include "GameClient/ControlBarScheme.h"
#include "GameClient/Display.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/Mouse.h"
#include "GameClient/OnlineHead.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/OnlineProfilePage.h"
#include "GameClient/Shell.h"
#include "GameClient/SoloShell.h"
#include "GameClient/UnitCustomize.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/Online/OnlineUnits.h"
#include "Lib/Clock.h"

enum { LEFT = 60, RIGHT = 1860, PER_ROW = 4 };			///< a side's cards in a row

// ponytail: a mod's fourth side has no column; give the sides the armies' own list when a mod with one is asked for
enum { SIDES = 3 };
static const struct { const char *units, *army, *logo; } SIDE[ SIDES ] = { { "America", "FactionAmerica", "SAFactionLogo96_US" },
	{ "China", "FactionChina", "SNFactionLogo96_China" }, { "GLA", "FactionGLA", "SUFactionLogo96_GLA" } };

enum UnitClass { CLASS_INFANTRY, CLASS_VEHICLE, CLASS_AIRCRAFT, CLASS_BUILDING, UNIT_CLASSES };
static const struct { const char *icon, *words; } CLASS[ UNIT_CLASSES ] = { { "Infantry", "GUI:UnitInfantry" }, { "Vehicle", "GUI:UnitVehicles" },
	{ "Aircraft", "GUI:UnitAircraft" }, { "Building", "GUI:UnitBuildings" } };

struct ShownUnit
{
	const CommandButton *button;			///< one that trains it
	const ThingTemplate *thing;
	const Image *portrait;
	UnicodeString name;
	UnicodeString baseName;						///< of the unit it is a general's version of, empty for none
	AsciiString army;										///< the side's own, or the general whose version it is
	Int side;
	UnitClass unitClass;
};
/// an ability or an upgrade on the unit's page
struct Skill
{
	const CommandButton *button;			///< NULL for a general's talent, which nothing sells
	const Image *picture;
	UnicodeString name, gains;
};
struct Need
{
	const Image *picture;
	UnicodeString name;
};

static std::vector<ShownUnit> s_units;							///< side by side, infantry first and aircraft last
static Int s_rows = 0;															///< of the side with the most
static Bool s_isOnline = FALSE;											///< the page is the online game's Units tab
static GameWindow *s_search = NULL;
static Int s_class = UNIT_CLASSES;									///< the one the grid is lit for, UNIT_CLASSES for all
static Int s_firstRow = 0;
static Int s_pointedUnit = -1;											///< under the pointer in the grid, and since when
static UnsignedInt s_pointedSince = 0;

static Int s_unit = -1;															///< whose page is open, -1 for the grid
static Bool s_hasStage = FALSE;											///< it stands alive on that page
static BuildCard s_card;
static std::vector<Skill> s_abilities, s_upgrades;
static std::vector<Need> s_needs;
static OnlineUnitRecord s_record;

//-------------------------------------------------------------------------------------------------
// The units.
//-------------------------------------------------------------------------------------------------

/// NULL where no button with a name trains or builds it
static const CommandButton *buttonTraining( const AsciiString &unit )
{
	for (const CommandButton *button = TheControlBar->getCommandButtons(); button; button = button->getNext())
	{
		const ThingTemplate *trained = button->getThingTemplate();
		const GUICommandType command = button->getCommandType();
		if ((command == GUI_COMMAND_UNIT_BUILD || command == GUI_COMMAND_DOZER_CONSTRUCT) && trained && trained->getName() == unit
				&& button->getTextLabel().isNotEmpty())
			return button;
	}
	return NULL;
}

static Int sideOf( const ThingTemplate *thing )
{
	Int side = 0;
	while (side < SIDES && !thing->getDefaultOwningSide().startsWith( SIDE[ side ].units ))
		++side;
	return side;
}

/// the general who alone has it, as the Tank General has the Emperor, or the side's own army
static AsciiString armyOf( const ThingTemplate *thing, Int side )
{
	for (Int i = 0; i < ThePlayerTemplateStore->getPlayerTemplateCount(); ++i)
	{
		const PlayerTemplate *army = ThePlayerTemplateStore->getNthPlayerTemplate( i );
		if (army->isPlayableSide() && army->getSide() == thing->getDefaultOwningSide())
			return army->getName();
	}
	return SIDE[ side ].army;
}

static Bool isGenerals( const ShownUnit &unit )
{
	return unit.army != SIDE[ unit.side ].army;
}

static UnitClass classOf( const ThingTemplate *thing )
{
	if (thing->isKindOf( KINDOF_STRUCTURE ))
		return CLASS_BUILDING;
	return thing->isKindOf( KINDOF_AIRCRAFT ) ? CLASS_AIRCRAFT : thing->isKindOf( KINDOF_INFANTRY ) ? CLASS_INFANTRY : CLASS_VEHICLE;
}

static bool isShownBefore( const ShownUnit &a, const ShownUnit &b )
{
	return a.side != b.side ? a.side < b.side : a.unitClass < b.unitClass;
}

static Bool isGathered( Int side, const UnicodeString &name )
{
	return std::any_of( s_units.begin(), s_units.end(), [ side, &name ]( const ShownUnit &unit ) { return unit.side == side && unit.name == name; } );
}

/// FALSE where no side's button makes it, or it is a decoy
static Bool describeUnit( const AsciiString &name, ShownUnit &unit )
{
	unit.button = buttonTraining( name );
	if (unit.button == NULL || unit.button->getThingTemplate()->isKindOf( KINDOF_FS_FAKE ))
		return FALSE;		// the GLA's decoys are no building of their own to look at
	unit.thing = unit.button->getThingTemplate();
	unit.side = sideOf( unit.thing );
	if (unit.side == SIDES)
		return FALSE;
	unit.army = armyOf( unit.thing, unit.side );
	unit.name = ControlBar_withoutHotkey( TheGameText->fetch( unit.button->getTextLabel() ) );
	const ThingTemplate *built = BuildCard_builtAs( unit.thing );
	unit.portrait = built->getSelectedPortraitImage() ? built->getSelectedPortraitImage() : unit.button->getButtonImage();
	unit.unitClass = classOf( built );
	return TRUE;
}

/** A general's version has a card of its own under another name, as the King Raptor has, or in another model, as
	* the Air Force's Comanche has: that one's card says whose it is.  A building that only flies the general's flag
	* has none. */
static void gatherVersion( const OnlineUnitVersion &version, const UnicodeString &baseName )
{
	ShownUnit unit;
	if (!describeUnit( version.unit, unit ))
		return;
	unit.army = version.army;
	unit.baseName = baseName;
	Bool hasName = FALSE;		// the Air Force's Battle Drone has a label with no words behind it
	TheGameText->fetch( unit.button->getTextLabel(), &hasName );
	if (!hasName || unit.name == baseName)
	{
		if (unit.unitClass == CLASS_BUILDING || TheDisplay->isDrawnAlike( version.unit, version.base ))
			return;
		unit.name = homeJoined( baseName, homeArmyName( version.army ) );
	}
	if (!isGathered( unit.side, unit.name ))
		s_units.push_back( unit );
}

static void gatherUnits( void )
{
	std::vector<OnlineUnitVersion> versions;
	OnlineVersionsOfEveryArmy( versions );
	std::vector<AsciiString> trained, structures;
	OnlineUnitsOfEveryArmy( trained );
	OnlineUnitsOfEveryArmy( structures, TRUE );
	trained.insert( trained.end(), structures.begin(), structures.end() );
	s_units.clear();
	for (size_t i = 0; i < trained.size(); ++i)
	{
		ShownUnit unit;
		if (!describeUnit( trained[ i ], unit ) || isGathered( unit.side, unit.name ))
			continue;
		s_units.push_back( unit );
		for (size_t each = 0; each < versions.size(); ++each)
			if (versions[ each ].base == trained[ i ])
				gatherVersion( versions[ each ], unit.name );
	}
	std::stable_sort( s_units.begin(), s_units.end(), isShownBefore );
	Int most = 0;
	for (Int side = 0; side < SIDES; ++side)
		most = max( most, (Int)std::count_if( s_units.begin(), s_units.end(), [ side ]( const ShownUnit &unit ) { return unit.side == side; } ) );
	s_rows = ( most + PER_ROW - 1 ) / PER_ROW;
	DEBUG_LOG(( "UNITS GRID: %d cards, %d of them a general's\n", (Int)s_units.size(), (Int)std::count_if( s_units.begin(), s_units.end(), isGenerals ) ));
}

static Bool isAbility( GUICommandType command )
{
	switch (command)
	{
		case GUI_COMMAND_FIRE_WEAPON:
		case GUI_COMMAND_SPECIAL_POWER:
		case GUI_COMMAND_HACK_INTERNET:
		case GUI_COMMAND_COMBATDROP:
		case GUI_COMMAND_SWITCH_WEAPON:
		case GUICOMMANDMODE_HIJACK_VEHICLE:
		case GUICOMMANDMODE_CONVERT_TO_CARBOMB:
		case GUICOMMANDMODE_SABOTAGE_BUILDING:
			return TRUE;
		default:
			return FALSE;
	}
}

static Skill skillOf( const CommandButton *button )
{
	const Skill skill = { button, button->getButtonImage(), ControlBar_withoutHotkey( TheGameText->fetch( button->getTextLabel() ) ), UnicodeString::TheEmptyString };
	return skill;
}

static Bool isListed( const std::vector<Skill> &skills, const UpgradeTemplate *upgrade )
{
	return std::any_of( skills.begin(), skills.end(),
		[ upgrade ]( const Skill &skill ) { return skill.button && skill.button->getUpgradeTemplate() == upgrade; } );
}

/// what its own command bar can do, and the upgrades: those that change its figures, then what only it can buy
static void gatherSkills( const ThingTemplate *thing )
{
	s_abilities.clear();
	s_upgrades.clear();
	for (size_t i = 0; i < s_card.rows.size(); ++i)
	{
		const BuildCard::Row &row = s_card.rows[ i ];
		const Skill skill = { row.button, row.picture, row.name, row.better };
		s_upgrades.push_back( skill );
	}
	const CommandSet *bar = TheControlBar->findCommandSet( BuildCard_builtAs( thing )->friend_getCommandSetString() );
	for (Int i = 0; bar && i < MAX_COMMANDS_PER_SET; ++i)
	{
		const CommandButton *button = bar->getCommandButton( i );
		if (button == NULL || button->getButtonImage() == NULL || button->getTextLabel().isEmpty())
			continue;
		const UpgradeTemplate *upgrade = button->getUpgradeTemplate();
		if (isAbility( button->getCommandType() ))
			s_abilities.push_back( skillOf( button ) );
		else if (button->getCommandType() == GUI_COMMAND_OBJECT_UPGRADE && upgrade && upgrade->calcCostToBuild( NULL ) > 0 && !isListed( s_upgrades, upgrade ))
			s_upgrades.push_back( skillOf( button ) );		// a free one is a switch: the Worker's page of false buildings
	}
}

static const CommandButton *buttonTeaching( ScienceType science )
{
	for (const CommandButton *button = TheControlBar->getCommandButtons(); button; button = button->getNext())
	{
		const ScienceVec &taught = button->getScienceVec();
		if (button->getCommandType() == GUI_COMMAND_PURCHASE_SCIENCE && std::find( taught.begin(), taught.end(), science ) != taught.end())
			return button;
	}
	return NULL;
}

static void gatherNeeds( const ThingTemplate *thing )
{
	s_needs.clear();
	for (Int i = 0; i < thing->getPrereqCount(); ++i)
	{
		const ProductionPrerequisite *prerequisite = thing->getNthPrereq( i );
		const ThingTemplate *building = NULL;
		if (prerequisite->getAllPossibleBuildFacilityTemplates( &building, 1 ) > 0 && building)
		{
			const Need need = { building->getSelectedPortraitImage(), building->getDisplayName() };
			s_needs.push_back( need );
		}
		const ScienceVec &sciences = prerequisite->getSciencePrereqs();
		for (size_t each = 0; each < sciences.size(); ++each)
		{
			const CommandButton *button = buttonTeaching( sciences[ each ] );
			if (button == NULL)
				continue;
			const Skill skill = skillOf( button );
			const Need need = { skill.picture, skill.name };
			s_needs.push_back( need );
		}
	}
}

//-------------------------------------------------------------------------------------------------
// From the grid to a unit and back.
//-------------------------------------------------------------------------------------------------

static void closeStage( void )
{
	TheDisplay->closeUnitStage();
	TheShell->hideBackground( FALSE );
	s_hasStage = FALSE;
}

static void openStage( void )
{
	if (s_units[ s_unit ].unitClass == CLASS_BUILDING)
	{
		closeStage();		// a building stands still in the page itself (drawStill)
		return;
	}
	homeSetStage( HOME_STAGE_UNIT );
	s_hasStage = unitCustomizeIsOpen() ? unitCustomizeOpenStage() : TheDisplay->openUnitStage( s_units[ s_unit ].thing->getName(), unitCustomizeLoadout() );
	TheShell->hideBackground( s_hasStage );
}

static void showUnit( Int index )
{
	s_unit = index;
	const ShownUnit &unit = s_units[ index ];
	const AsciiString name = unit.thing->getName();
	s_card = BuildCard();
	BuildCard_putUnit( s_card, unit.button );
	gatherSkills( unit.thing );
	gatherNeeds( unit.thing );
	s_record = s_isOnline ? OnlineUnits().getRecord( name ) : OnlineUnitRecord();
	unitCustomizeSetUnit( name, unit.name, unit.baseName );
	openStage();
	s_search->winHide( TRUE );
	TheWindowManager->winSetFocus( soloParent() );
	DEBUG_LOG(( "UNITS PAGE %s: %d abilities, %d upgrades, %d needs, stage %d, skins %d\n", name.str(), (Int)s_abilities.size(), (Int)s_upgrades.size(), (Int)s_needs.size(), s_hasStage,
		unitCustomizeHasSkins() ));
}

static void showGrid( void )
{
	s_unit = -1;
	unitCustomizeClose();
	closeStage();
	s_search->winHide( FALSE );
}

static void pressCustomize( Int slot )
{
	unitCustomizeOpen( slot );
	openStage();
}

static void pressOverview( Int )
{
	unitCustomizeClose();
	openStage();
}

/// the unit's own pages and the units before and after it; the grid leaves the row to the tab
static Bool fillHeadRow( OnlineHeadRow &row )
{
	if (s_unit < 0)
		return FALSE;
	if (unitCustomizeHasSkins())
	{
		row.links.push_back( OnlineHeadLink( TheGameText->fetch( "GUI:UnitOverview" ), pressOverview, 0, !unitCustomizeIsOpen() ) );
		row.links.push_back( OnlineHeadLink( TheGameText->fetch( "GUI:UnitCustomize" ), pressCustomize, 0, unitCustomizeIsOpen() ) );
	}
	const Int all = (Int)s_units.size(), before = ( s_unit + all - 1 ) % all, after = ( s_unit + 1 ) % all;
	row.before = OnlineHeadLink( s_units[ before ].name, showUnit, before, FALSE );
	row.after = OnlineHeadLink( s_units[ after ].name, showUnit, after, FALSE );
	return TRUE;
}

static Bool escapePage( void )
{
	if (unitCustomizeIsOpen())
	{
		pressOverview( 0 );
		return TRUE;
	}
	if (s_unit >= 0)
	{
		showGrid();
		return TRUE;
	}
	if (s_class == UNIT_CLASSES && GadgetTextEntryGetText( s_search ).isEmpty())
		return FALSE;
	s_class = UNIT_CLASSES;
	GadgetTextEntrySetText( s_search, UnicodeString::TheEmptyString );
	return TRUE;
}

static WindowMsgHandledType pageSystem( GameWindow *, UnsignedInt msg, WindowMsgData, WindowMsgData )
{
	switch (msg)
	{
		case GEM_UPDATE_TEXT:
		case GEM_EDIT_DONE:
		case GWM_INPUT_FOCUS:
			return MSG_HANDLED;		// the field alone takes the keyboard, and the grid reads it as it draws
		default:
			return MSG_IGNORED;
	}
}

//-------------------------------------------------------------------------------------------------
// The grid.
//-------------------------------------------------------------------------------------------------
enum { SIDE_PITCH = 608, SIDE_WIDE = 584, CARD_WIDE = 140, CARD_TALL = 122, CARD_GAP = 8, GRID_TOP = 190, ROWS_SHOWN = 5 };
enum { FILTER_TOP = 880, FILTER_TALL = 40, SEARCH_WIDE = 300 };

static IRegion2D searchField( const OnlineBoard &board )
{
	return board.at( LEFT, FILTER_TOP, LEFT + SEARCH_WIDE, FILTER_TOP + FILTER_TALL );
}

static Bool isLit( const ShownUnit &unit, const UnicodeString &typed )
{
	return ( s_class == UNIT_CLASSES || s_class == unit.unitClass ) && homeSearchFinds( unit.name, typed );
}

static void drawLogo( const OnlineBoard &board, Int side, Real left, Real middle, Real size )
{
	const IRegion2D at = board.at( left, middle - size / 2, left + size, middle + size / 2 );
	if (const Image *logo = TheMappedImageCollection->findImageByName( SIDE[ side ].logo ))
		TheDisplay->drawImage( logo, at.lo.x, at.lo.y, at.hi.x, at.hi.y );
}

static void drawClassIcon( const OnlineBoard &board, UnitClass unitClass, Real x, Real middle, Int size )
{
	const ICoord2D centre = board.at( x, middle, x, middle ).lo;
	homeIcon( CLASS[ unitClass ].icon, centre.x, centre.y, size, UIStyle::INK );
}

/// the class on a dark square, legible over any picture
static void drawClassMark( const OnlineBoard &board, UnitClass unitClass, Real left, Real top )
{
	enum { SQUARE = 26, ICON = 18, DARK = 190 };
	homeFill( board.at( left, top, left + SQUARE, top + SQUARE ), GameMakeColor( 0, 0, 0, DARK ) );
	drawClassIcon( board, unitClass, left + SQUARE / 2, top + SQUARE / 2, ICON );
}

/// whose it is, under the picture: his unit often has the same one as everybody's
static void drawGeneral( const OnlineBoard &board, const ShownUnit &unit, Real left, Real foot )
{
	enum { TALL = 22, DARK = 190, PAD = 6 };
	homeFill( board.at( left + 1, foot - TALL, left + CARD_WIDE - 1, foot - 1 ), GameMakeColor( 0, 0, 0, DARK ) );
	board.words( left + CARD_WIDE / 2, foot - TALL / 2, homeArmyName( unit.army ), UIStyle::MENU_TEXT_LABEL, UIStyle::INK, FALSE, HOME_CENTRE, CARD_WIDE - 2 * PAD );
}

static void drawSideHead( const OnlineBoard &board, Int side )
{
	enum { MIDDLE = 150, LOGO = 36, WORDS_AFTER = 46, RULE = 172 };
	const Real left = LEFT + side * SIDE_PITCH;
	drawLogo( board, side, left, MIDDLE, LOGO );
	board.words( left + WORDS_AFTER, MIDDLE, UIStyle::capitals( homeArmyName( SIDE[ side ].army ) ), UIStyle::MENU_TEXT_KEY, UIStyle::INK, TRUE );
	board.across( left, RULE, left + SIDE_WIDE );
}

/// the pointed card over its neighbours, growing out of its place
static void drawPointed( const OnlineBoard &board, const ShownUnit &unit, Real left, Real top )
{
	enum { GROWS_FOR = 90, NAME_TALL = 34, NAME_DARK = 215, NAME_PAD = 8 };
	static const Real LARGEST = 1.6f;
	const Real grown = min( 1.0f, (Real)( Clock_Milliseconds() - s_pointedSince ) / GROWS_FOR );
	const Real across = CARD_WIDE * ( LARGEST - 1.0f ) * grown / 2, down = CARD_TALL * ( LARGEST - 1.0f ) * grown / 2;
	const Real middle = min( max( left + CARD_WIDE / 2.0f, LEFT + CARD_WIDE / 2.0f + across ), RIGHT - CARD_WIDE / 2.0f - across );
	left = middle - CARD_WIDE / 2.0f - across;
	const Real right = middle + CARD_WIDE / 2.0f + across, foot = top + CARD_TALL + down;
	top -= down;
	board.picture( unit.portrait, left, top, right, foot, 1.0f, UIStyle::EDGE_LIT, TRUE );
	homeFill( board.at( left + 2, foot - NAME_TALL, right - 2, foot - 2 ), GameMakeColor( 0, 0, 0, NAME_DARK ) );
	const Real room = right - left - 2 * NAME_PAD;
	Int size = UIStyle::MENU_TEXT_BODY;
	while (size > UIStyle::MENU_TEXT_LABEL && homeWidth( unit.name, homeFont( size, TRUE ) ) > homePx( room ))
		--size;
	board.words( middle, foot - NAME_TALL / 2, unit.name, size, UIStyle::INK, TRUE, HOME_CENTRE, room );
	drawClassMark( board, unit.unitClass, left + 2, top + 2 );
}

static void pressClass( Int unitClass )
{
	s_class = s_class == unitClass ? UNIT_CLASSES : unitClass;
}

/// where the next one may start
static Real drawClassKey( const OnlineBoard &board, Int unitClass, Real left )
{
	enum { ICON_IN = 24, ICON = 20, WORDS_IN = 44, PAD = 18, GAP = 8, PICKED = 90, GROUND = 170 };
	const UnicodeString words = TheGameText->fetch( CLASS[ unitClass ].words );
	const Real right = left + WORDS_IN + homeUnits( homeWidth( words, homeFont( UIStyle::MENU_TEXT_BODY ) ) ) + PAD, middle = FILTER_TOP + FILTER_TALL / 2;
	const IRegion2D at = board.at( left, FILTER_TOP, right, FILTER_TOP + FILTER_TALL );
	const Bool isPicked = s_class == unitClass;
	homeFill( at, isPicked ? UIStyle::withAlpha( UIStyle::EDGE, PICKED ) : GameMakeColor( 0, 0, 0, GROUND ) );
	homeEdge( at, isPicked ? UIStyle::ACTIVE : homeHovered( board.pane, at ) ? UIStyle::EDGE_LIT : UIStyle::FRAME );
	drawClassIcon( board, (UnitClass)unitClass, left + ICON_IN, middle, ICON );
	board.words( left + WORDS_IN, middle, words, UIStyle::MENU_TEXT_BODY );
	homeCell( board.pane, at, pressClass, unitClass );
	return right + GAP;
}

static void turnRowsTo( Int first )
{
	s_firstRow = first;
}

static void drawGrid( const OnlineBoard &board )
{
	enum { TRACK = RIGHT + 6, TRACK_WIDE = 4, KEYS_AFTER = 16 };
	static const Real UNLIT = 0.22f;
	const UnicodeString typed = GadgetTextEntryGetText( s_search );
	Int inSide = 0, pointed = -1;
	Real pointedLeft = 0.0f, pointedTop = 0.0f;
	s_firstRow = max( 0, min( s_firstRow, s_rows - ROWS_SHOWN ) );
	for (Int side = 0; side < SIDES; ++side)
		drawSideHead( board, side );
	for (size_t i = 0; i < s_units.size(); ++i)
	{
		const ShownUnit &unit = s_units[ i ];
		inSide = i > 0 && s_units[ i - 1 ].side == unit.side ? inSide + 1 : 0;
		const Int row = inSide / PER_ROW - s_firstRow;
		if (row < 0 || row >= ROWS_SHOWN)
			continue;
		const Real left = LEFT + unit.side * SIDE_PITCH + inSide % PER_ROW * ( CARD_WIDE + CARD_GAP ), top = GRID_TOP + row * ( CARD_TALL + CARD_GAP );
		const Bool isLitCard = isLit( unit, typed );
		board.picture( unit.portrait, left, top, left + CARD_WIDE, top + CARD_TALL, isLitCard ? 1.0f : UNLIT );
		if (!isLitCard)
			continue;
		drawClassMark( board, unit.unitClass, left + 1, top + 1 );
		if (isGenerals( unit ))
			drawGeneral( board, unit, left, top + CARD_TALL );
		const IRegion2D at = board.at( left, top, left + CARD_WIDE, top + CARD_TALL );
		homeCell( board.pane, at, showUnit, (Int)i );
		if (homeHovered( board.pane, at ))
		{
			pointed = (Int)i;
			pointedLeft = left;
			pointedTop = top;
		}
	}
	if (s_rows > ROWS_SHOWN)
		homeScrollBar( board.at( TRACK, GRID_TOP, TRACK + TRACK_WIDE, GRID_TOP + ROWS_SHOWN * ( CARD_TALL + CARD_GAP ) - CARD_GAP ), s_firstRow,
			s_firstRow + ROWS_SHOWN, s_rows, board.pane, turnRowsTo );

	homeSearchField( searchField( board ), s_search );
	Real left = LEFT + SEARCH_WIDE + KEYS_AFTER;
	for (Int unitClass = 0; unitClass < UNIT_CLASSES; ++unitClass)
		left = drawClassKey( board, unitClass, left );

	if (pointed != s_pointedUnit)
	{
		s_pointedUnit = pointed;
		s_pointedSince = Clock_Milliseconds();
	}
	if (pointed >= 0)
		drawPointed( board, s_units[ pointed ], pointedLeft, pointedTop );
}

//-------------------------------------------------------------------------------------------------
// A unit's page.
//-------------------------------------------------------------------------------------------------
enum { WORDS_LEFT = 72, WORDS_ROOM = 600, WORDS_LINE = 25, WORDS_MOST = 4, LABEL_GAP = 7 };
enum { PANEL = 1500, PANEL_TOP = 150, PANEL_IN = 20, PANEL_HEAD = 24, PANEL_GAP = 12 };

/// the skill under the pointer, and where its card may stand
struct PointedSkill
{
	const Skill *skill;
	Real left, foot;
};

/// "Strong vs." in green, "Weak vs." in red, as the build card has them
static Color inkOf( BuildCard::Ink ink )
{
	return ink == BuildCard::INK_GOOD ? UIStyle::ACTIVE : ink == BuildCard::INK_BAD ? HOME_RED : UIStyle::INK;
}

static Real labelWide( const BuildCard::Words &words )
{
	return words.label.isEmpty() ? 0.0f : homeUnits( homeWidth( words.label, homeFont( UIStyle::MENU_TEXT_BODY, TRUE ) ) ) + LABEL_GAP;
}

static const std::vector<UnicodeString> &linesOf( const BuildCard::Words &words, Real room )
{
	return homeLines( words.text, homeFont( UIStyle::MENU_TEXT_BODY ), homePx( room - labelWide( words ) ), WORDS_MOST );
}

static Real wordsTall( const std::vector<BuildCard::Words> &words, Real room )
{
	size_t lines = 0;
	for (size_t i = 0; i < words.size(); ++i)
		lines += linesOf( words[ i ], room ).size();
	return (Real)( lines * WORDS_LINE );
}

static void drawWords( const OnlineBoard &board, const std::vector<BuildCard::Words> &words, Real left, Real top, Real room )
{
	Real middle = top + WORDS_LINE / 2.0f;
	for (size_t i = 0; i < words.size(); ++i)
	{
		const Color ink = inkOf( words[ i ].ink );
		if (!words[ i ].label.isEmpty())
			board.words( left, middle, words[ i ].label, UIStyle::MENU_TEXT_BODY, ink, TRUE );
		const std::vector<UnicodeString> &lines = linesOf( words[ i ], room );
		for (size_t line = 0; line < lines.size(); ++line, middle += WORDS_LINE)
			board.words( left + labelWide( words[ i ] ), middle, lines[ line ], UIStyle::MENU_TEXT_BODY, words[ i ].label.isEmpty() ? ink : UIStyle::INK );
	}
}

static void drawUnitGround( void )
{
	enum { WORDS_FROM = 560, WORDS_END = 1050, WORDS_DARK = 205, PANELS_FROM = 1380, PANELS_DARK = 190, FOOT_FROM = 800, FOOT_DARK = 225 };
	const Int left = UIStyle::MENU_PANEL_LEFT, right = UIStyle::MENU_PANEL_RIGHT, foot = UIStyle::MENU_PANEL_BOTTOM;
	homeFill( homeRect( left, UIStyle::MENU_HEADER_RULE, WORDS_FROM, foot ), GameMakeColor( 0, 0, 0, WORDS_DARK ) );
	homeFade( homeRect( WORDS_FROM, UIStyle::MENU_HEADER_RULE, WORDS_END, foot ), WORDS_DARK, 0, TRUE );
	homeFade( homeRect( PANELS_FROM, UIStyle::MENU_HEADER_RULE, right, foot ), 0, PANELS_DARK, TRUE );
	homeFade( homeRect( left, FOOT_FROM, right, foot ), 0, FOOT_DARK, FALSE );
	homeHeadFrame();
}

/// for a building, its model turning slowly, and for a unit without art of its own, the Angry Mob, its portrait
static void drawStill( const OnlineBoard &board, const ShownUnit &unit )
{
	enum { STILL_LEFT = 760, STILL_TOP = 250, STILL_RIGHT = 1410, STILL_FOOT = 770, TURN_MS = 24000 };
	static const Color HOUSE = GameMakeColor( 0x2a, 0x6e, 0xd8, 0xff );
	homeHead( FALSE );
	if (unit.unitClass != CLASS_BUILDING)
	{
		board.picture( unit.portrait, STILL_LEFT, STILL_TOP, STILL_RIGHT, STILL_FOOT );
		return;
	}
	drawUnitGround();
	const IRegion2D at = board.at( STILL_LEFT, STILL_TOP, STILL_RIGHT, STILL_FOOT );
	TheDisplay->drawModelPreview( unit.thing->getName(), 0, HOUSE, at.lo.x, at.lo.y, at.hi.x - at.lo.x, at.hi.y - at.lo.y,
		(Real)( Clock_Milliseconds() % TURN_MS ) / TURN_MS, FALSE );
}

static void drawName( const OnlineBoard &board, const ShownUnit &unit )
{
	enum { MIDDLE = 196, LARGEST = 64, SMALLEST = 40, SIZE_STEP = 4, ROOM = 820, LINE = 253, LOGO = 34, LOGO_GAP = 10, GAP = 26, ICON = 22 };
	const UnicodeString name = UIStyle::capitals( unit.name );
	Int size = LARGEST;
	while (size > SMALLEST && homeWidth( name, homeFont( size, TRUE ) ) > homePx( (Real)ROOM ))
		size -= SIZE_STEP;
	board.words( WORDS_LEFT, MIDDLE, name, size, UIStyle::INK, TRUE, HOME_LEFT, ROOM );

	drawLogo( board, unit.side, WORDS_LEFT, LINE, LOGO );
	Real x = WORDS_LEFT + LOGO + LOGO_GAP;
	x += board.words( x, LINE, homeArmyName( unit.army ), UIStyle::MENU_TEXT_KEY ) + GAP;
	drawClassIcon( board, unit.unitClass, x + ICON / 2, LINE, ICON );
	x += ICON + GAP;
	UnicodeString cost;
	cost.format( u"$%ls", s_card.cost.str() );
	x += board.words( x, LINE, cost, UIStyle::MENU_TEXT_KEY, UIStyle::INK, TRUE ) + GAP;
	board.words( x, LINE, s_card.time, UIStyle::MENU_TEXT_KEY, UIStyle::MUTED );
}

/// the next block's top
static Real drawSkills( const OnlineBoard &board, const char *title, const std::vector<Skill> &skills, Real top, PointedSkill &pointed )
{
	enum { SKILL_WIDE = 82, SKILL_TALL = 66, SKILL_PITCH = 90, IN_ROW = 7, ROW_PITCH = 74, HEAD = 8, PICTURES = 24, AFTER = 20 };
	if (skills.empty())
		return top;
	board.head( WORDS_LEFT, top + HEAD, title );
	for (size_t i = 0; i < skills.size(); ++i)
	{
		const Real left = WORDS_LEFT + (Int)i % IN_ROW * SKILL_PITCH, up = top + PICTURES + (Int)i / IN_ROW * ROW_PITCH;
		const Bool isPointed = homeHovered( board.pane, board.at( left, up, left + SKILL_WIDE, up + SKILL_TALL ) );
		board.picture( skills[ i ].picture, left, up, left + SKILL_WIDE, up + SKILL_TALL, 1.0f, isPointed ? UIStyle::EDGE_LIT : UIStyle::FRAME, isPointed );
		if (isPointed)
		{
			pointed.skill = &skills[ i ];
			pointed.left = left;
			pointed.foot = up + SKILL_TALL;
		}
	}
	const Int rows = ( (Int)skills.size() + IN_ROW - 1 ) / IN_ROW;
	return top + PICTURES + rows * ROW_PITCH + AFTER;
}

static void drawSkillCard( const OnlineBoard &board, const PointedSkill &pointed )
{
	enum { WIDE = 440, SIDE_PAD = 16, TITLE_TALL = 42, TITLE_LIT = 90, BODY_PAD = 12, UNDER = 8, GROUND = 246 };
	const Skill &skill = *pointed.skill;
	BuildCard card;
	if (skill.button && skill.button->getDescriptionLabel().isNotEmpty())
		BuildCard_describe( card, TheGameText->fetch( skill.button->getDescriptionLabel() ), 0, TRUE );
	if (!skill.gains.isEmpty())
	{
		const BuildCard::Words gains = { UnicodeString::TheEmptyString, skill.gains, BuildCard::INK_GOOD };
		card.words.push_back( gains );
	}
	const Real room = WIDE - 2 * SIDE_PAD, top = pointed.foot + UNDER, left = pointed.left, right = left + WIDE, title = top + TITLE_TALL / 2;
	const Real foot = top + TITLE_TALL + ( card.words.empty() ? 0.0f : 2 * BODY_PAD + wordsTall( card.words, room ) );
	const IRegion2D box = board.at( left, top, right, foot );
	homeFill( box, GameMakeColor( 6, 9, 16, GROUND ) );
	homeFill( board.at( left, top, right, top + TITLE_TALL ), UIStyle::withAlpha( UIStyle::FRAME, TITLE_LIT ) );
	homeEdge( box, UIStyle::EDGE_LIT );
	const UpgradeTemplate *upgrade = skill.button ? skill.button->getUpgradeTemplate() : NULL;
	Real price = 0.0f;
	if (upgrade)
	{
		UnicodeString dollars;
		dollars.format( u"$%ls", UIStyle::grouped( upgrade->calcCostToBuild( NULL ) ).str() );
		price = board.words( right - SIDE_PAD, title, dollars, UIStyle::MENU_TEXT_BODY, UIStyle::INK, TRUE, HOME_RIGHT ) + SIDE_PAD;
	}
	board.words( left + SIDE_PAD, title, skill.name, UIStyle::MENU_TEXT_KEY, UIStyle::INK, TRUE, HOME_LEFT, room - price );
	drawWords( board, card.words, left + SIDE_PAD, top + TITLE_TALL + BODY_PAD, room );
}

/// what the upgrades would make of a figure stands after it in green, as the build card has it
static void drawFigure( const OnlineBoard &board, const BuildCard::Figure &figure, Real left, Real right, Real middle )
{
	enum { GAP = 8, LABEL_LIT = 190 };
	Real x = right;
	if (!figure.better.isEmpty())
		x -= board.words( x, middle, figure.better, UIStyle::MENU_TEXT_BODY, UIStyle::ACTIVE, TRUE, HOME_RIGHT ) + GAP;
	x -= board.words( x, middle, figure.value, UIStyle::MENU_TEXT_KEY, UIStyle::INK, TRUE, HOME_RIGHT ) + GAP;
	board.words( left, middle, figure.label, UIStyle::MENU_TEXT_HINT, UIStyle::withAlpha( UIStyle::INK, LABEL_LIT ), FALSE, HOME_LEFT, x - left );
}

static void drawFigures( const OnlineBoard &board, const ShownUnit &unit, Real top )
{
	enum { HEAD = 8, RULE = 24, FIRST = 48, PITCH = 34, GAP = 32 };
	std::vector<BuildCard::Figure> defence, mobility;
	for (size_t i = 0; i < s_card.body.size(); ++i)
		( s_card.body[ i ].icon == ControlBarTooltipImages::ICON_SPEED ? mobility : defence ).push_back( s_card.body[ i ] );
	const Int sight = REAL_TO_INT( BuildCard_builtAs( unit.thing )->friend_calcVisionRange() );
	const BuildCard::Figure seen = { ControlBarTooltipImages::ICON_RANGE, TheGameText->fetch( "GUI:UnitSight" ), UIStyle::grouped( sight ), UnicodeString::TheEmptyString };
	mobility.push_back( seen );

	const struct { const char *title; const std::vector<BuildCard::Figure> &figures; Real wide; } COLUMNS[] = { { "GUI:UnitAttack", s_card.weapon, 226.0f },
		{ "GUI:UnitDefence", defence, 196.0f }, { "GUI:UnitMobility", mobility, 140.0f } };
	Real left = WORDS_LEFT;
	for (size_t column = 0; column < ARRAY_SIZE( COLUMNS ); ++column)
	{
		const std::vector<BuildCard::Figure> &figures = COLUMNS[ column ].figures;
		if (figures.empty())
			continue;		// unarmed
		const Real right = left + COLUMNS[ column ].wide;
		board.head( left, top + HEAD, COLUMNS[ column ].title );
		board.across( left, top + RULE, right );
		for (size_t i = 0; i < figures.size(); ++i)
			drawFigure( board, figures[ i ], left, right, top + FIRST + i * PITCH );
		left = right + GAP;
	}
}

/// what he did with it online; the next panel's top
static Real drawRecord( const OnlineBoard &board, Real top )
{
	enum { TALL = 180, COLUMN = 170, FIRST = 62, PITCH = 58, LABEL_DOWN = 24, FIGURE = 28 };
	if (s_record.games == 0)
		return top;
	board.block( PANEL, top, RIGHT, top + TALL );
	board.head( PANEL + PANEL_IN, top + PANEL_HEAD, "GUI:UnitRecord" );
	const struct { const char *label; UnicodeString value; } FIGURES[] = { { "GUI:OnlineGamesLabel", OnlineWords::number( s_record.games ) },
		{ "GUI:OnlineWinRateLabel", homePercent( s_record.wins, s_record.games ) }, { "GUI:SummaryUnitsBuilt", OnlineWords::number( s_record.built ) },
		{ "GUI:SummaryLost", OnlineWords::number( s_record.lost ) } };
	for (Int i = 0; i < (Int)ARRAY_SIZE( FIGURES ); ++i)
	{
		const Real x = PANEL + PANEL_IN + i % 2 * COLUMN, middle = top + FIRST + i / 2 * PITCH;
		board.words( x, middle, FIGURES[ i ].value, FIGURE, UIStyle::INK, TRUE );
		board.words( x, middle + LABEL_DOWN, TheGameText->fetch( FIGURES[ i ].label ), UIStyle::MENU_TEXT_HINT, UIStyle::MUTED, FALSE, HOME_LEFT, COLUMN - PANEL_IN );
	}
	return top + TALL + PANEL_GAP;
}

static void drawNeeds( const OnlineBoard &board, Real top )
{
	enum { NEED_WIDE = 101, NEED_TALL = 81, NEED_GAP = 8, IN_ROW = 3, PICTURES = 44 };
	if (s_needs.empty())
		return;
	const Int rows = ( (Int)s_needs.size() + IN_ROW - 1 ) / IN_ROW;
	board.block( PANEL, top, RIGHT, top + PICTURES + rows * ( NEED_TALL + NEED_GAP ) - NEED_GAP + PANEL_IN );
	board.head( PANEL + PANEL_IN, top + PANEL_HEAD, "GUI:UnitNeeds" );
	for (size_t i = 0; i < s_needs.size(); ++i)
	{
		const Real left = PANEL + PANEL_IN + (Int)i % IN_ROW * ( NEED_WIDE + NEED_GAP ), up = top + PICTURES + (Int)i / IN_ROW * ( NEED_TALL + NEED_GAP );
		const Bool isPointed = homeHovered( board.pane, board.at( left, up, left + NEED_WIDE, up + NEED_TALL ) );
		board.picture( s_needs[ i ].picture, left, up, left + NEED_WIDE, up + NEED_TALL, 1.0f, isPointed ? UIStyle::EDGE_LIT : UIStyle::FRAME );
		if (isPointed)
			TheMouse->setCursorTooltip( s_needs[ i ].name );
	}
}

static void drawUnit( const OnlineBoard &board )
{
	enum { WORDS_TOP = 280, WORDS_AFTER = 18 };
	const ShownUnit &unit = s_units[ s_unit ];
	if (s_hasStage)
		drawUnitGround();
	else
		drawStill( board, unit );
	drawName( board, unit );
	drawWords( board, s_card.words, WORDS_LEFT, WORDS_TOP, WORDS_ROOM );
	PointedSkill pointed = {};
	Real top = WORDS_TOP + wordsTall( s_card.words, WORDS_ROOM ) + WORDS_AFTER;
	top = drawSkills( board, "GUI:LaneAbilities", s_abilities, top, pointed );
	top = drawSkills( board, "GUI:LaneUpgrades", s_upgrades, top, pointed );
	drawFigures( board, unit, top );
	const Real panelsTop = unitCustomizeHasSkins() ? unitCustomizePanel( board, PANEL, PANEL_TOP, RIGHT, pressCustomize ) : (Real)PANEL_TOP;
	drawNeeds( board, drawRecord( board, panelsTop ) );
	if (pointed.skill)
		drawSkillCard( board, pointed );
}

//-------------------------------------------------------------------------------------------------
// The page.
//-------------------------------------------------------------------------------------------------

static OnlineBoard boardOf( GameWindow *pane )
{
	OnlineBoard board;
	board.pane = pane;
	board.zero = homeRect( 0, 0, 0, 0 );
	board.sight = homeWindowBox( pane );
	return board;
}

static void drawPage( GameWindow *pane, WinInstanceData * )
{
	homePaneBegin( pane );
	homeStandOn( TRUE );
	const OnlineBoard board = boardOf( pane );
	if (s_unit < 0)
	{
		homeHead( FALSE );
		drawGrid( board );
	}
	else if (unitCustomizeIsOpen())
		unitCustomizeDraw( board, pressOverview );
	else
		drawUnit( board );
	homeStandOn( FALSE );
}

static void turnRows( Int lines )
{
	s_firstRow += lines;
}

void SoloUnitsInit( WindowLayout *layout, void * )
{
	// after a match nobody asked for a tab: the shell opens its top page again
	const UIStyle::OnlineTab asked = UIStyle::onlineTabAsked();
	s_isOnline = asked == UIStyle::ONLINE_TAB_UNITS || ( asked == UIStyle::ONLINE_TAB_NONE && s_isOnline && TheGameSpyInfo );
	gatherUnits();
	s_unit = s_pointedUnit = -1;
	s_class = UNIT_CLASSES;
	s_firstRow = 0;

	SoloPage page = {};
	page.master = "SoloUnits.wnd";
	page.parent = "SoloUnitsParent";
	page.tab = s_isOnline ? UIStyle::ONLINE_TAB_UNITS : UIStyle::SOLO_TAB_UNITS;
	page.draw = drawPage;
	page.wheel = turnRows;
	page.system = pageSystem;
	page.escape = escapePage;
	page.headRow = fillHeadRow;
	GameWindow *pane = soloOpen( layout, page );

	enum { MOST_TYPED = 40 };
	s_search = homeMakeEntry( pane, "SoloUnits.wnd:Search", pane );
	homeStandOn( TRUE );
	homeSearchEntry( s_search, searchField( boardOf( pane ) ), TheGameText->fetch( "GUI:SoloSearch" ), MOST_TYPED );
	homeStandOn( FALSE );
	unitCustomizeBegin();
}

void SoloUnitsUpdate( WindowLayout *layout, void * )
{
	soloTick( layout );
	unitCustomizeTick();
}

void SoloUnitsShutdown( WindowLayout *layout, void * )
{
	unitCustomizeEnd();
	closeStage();		// before the next page, which may open its own
	soloClose( layout );
	s_search = NULL;
}

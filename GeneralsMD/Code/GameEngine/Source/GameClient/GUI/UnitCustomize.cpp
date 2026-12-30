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

// What a unit wears, see UnitCustomize.h.  Every length is one of the 1920x1080 drawing's, on the menu board.

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include <algorithm>
#include <vector>

#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/GameText.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/Image.h"
#include "GameClient/Mouse.h"
#include "GameClient/OnlineHead.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/OnlineProfilePage.h"
#include "GameClient/UnitCustomize.h"
#include "GameNetwork/GameSpy/MainMenuUtils.h"
#include "GameNetwork/Online/OnlineQueues.h"
#include "Lib/Clock.h"

const Image *skinEffectPicture( Int id )
{
	AsciiString picture;
	picture.format( "ReforgedEffect%d", id );
	return TheMappedImageCollection->findImageByName( picture );
}

UnicodeString skinSlotName( TankSkinSlot slot, const CommandButton *ability )
{
	if (ability)
		return UIStyle::capitals( ControlBar_withoutHotkey( TheGameText->fetch( ability->getTextLabel() ) ) );
	static const char *const LABELS[ TANK_SKIN_SLOTS ] = { "GUI:UnitSlotLook", "GUI:UnitSlotEngine", "GUI:UnitSlotLook",
		"GUI:UnitSlotSteam", "GUI:UnitSlotFire", "GUI:UnitSlotEffect" };		// TankSkinSlot; an ability's slot goes by the ability
	return TheGameText->fetch( LABELS[ slot ] );
}

/// one of the unit's slots that has skins
struct WornSlot
{
	TankSkinSlot slot;
	AsciiString unit;				///< what the skins' table calls whose slot it is
	std::vector<Int> ids;			///< the default first, as 0
	const CommandButton *ability;		///< the one an ability slot dresses, NULL for the others

	UnicodeString name( void ) const { return skinSlotName( slot, ability ); }
};

static AsciiString s_template;								///< whose model stands there
static Bool s_isBuilding = FALSE;							///< it has no stage, so the page shows the effect's picture
static UnicodeString s_name;
static UnicodeString s_baseName;							///< of the unit it is a general's version of, empty for none
static std::vector<WornSlot> s_slots;
static Bool s_isOpen = FALSE;
static size_t s_slot = 0;
static Int s_shown = 0;												///< the card on the stage
static Bool s_hasOwned = TRUE, s_hasLocked = TRUE;		///< which cards the grid has
static SkinLoadout s_loadout = 0;
static Bool s_isUnsaved = FALSE;
static UnsignedInt s_changedAt = 0;

//-------------------------------------------------------------------------------------------------
// What he owns and wears.
//-------------------------------------------------------------------------------------------------

struct SkinsAnswer
{
	OnlineSkinsState state;
	SkinLoadout owned;
	AsciiString error;

	Bool isSignedOut( void ) const { return error == "signedout"; }
};

static SkinsAnswer skinsAnswer( void )
{
	SkinsAnswer answer;
	answer.state = OnlineGetSkins( answer.owned, answer.error );
	return answer;
}

static Bool isOwned( Int id )
{
	return id == 0 || ( skinsAnswer().owned & TankSkin_alone( id ) ) != 0;
}

static Int wornIn( const WornSlot &slot )
{
	return TankSkin_worn( s_loadout, slot.unit, slot.slot );
}

static void save( void )
{
	OnlineSaveSkins( s_loadout );
	s_isUnsaved = FALSE;
	DEBUG_LOG(( "UNIT CUSTOMIZE save wear=%s\n", TankSkin_slotField( s_loadout ).str() ));
}

void unitCustomizeBegin( void )
{
	s_isOpen = FALSE;
	s_loadout = TankSkin_localLoadout();
	OnlineRequestSkins();		// a code redeemed on the site since the sign-in
}

void unitCustomizeEnd( void )
{
	if (s_isUnsaved)
		save();
	s_isOpen = FALSE;
	TheDisplay->freeModelPreviews();		// nothing of the models stays for a match that follows
}

void unitCustomizeTick( void )
{
	enum { SAVE_AFTER = 700 };			// one save for a row of presses
	if (skinsAnswer().state == ONLINE_SKINS_WAITING)
		return;
	if (!s_isUnsaved)
		s_loadout = TankSkin_localLoadout();		// what the site holds, a refused save's too
	else if (Clock_Milliseconds() - s_changedAt >= SAVE_AFTER)
		save();
}

SkinLoadout unitCustomizeLoadout( void )
{
	return s_loadout;
}

//-------------------------------------------------------------------------------------------------
// The unit and its slots.
//-------------------------------------------------------------------------------------------------

static void openSlot( Int slot )
{
	s_slot = slot;
	s_shown = wornIn( s_slots[ slot ] );
}

void unitCustomizeSetUnit( const AsciiString &templateName, const UnicodeString &name, const UnicodeString &baseName )
{
	s_template = templateName;
	s_name = UIStyle::capitals( name );
	s_baseName = baseName;
	std::vector<AsciiString> units;
	TheDisplay->getSkinUnits( templateName, units );
	const ThingTemplate *thing = TheThingFactory->findTemplate( templateName, FALSE );
	s_isBuilding = thing && thing->isKindOf( KINDOF_STRUCTURE );
	s_slots.clear();
	for (Int slot = 0; slot < TANK_SKIN_SLOTS; ++slot)
	{
		// one fire skin burns on every building, whatever else the table calls it
		const Bool isEveryBuildings = s_isBuilding && slot == TANK_SKIN_FIRE;
		for (const AsciiString &unit : isEveryBuildings ? std::vector<AsciiString>( 1, "Buildings" ) : units)
		{
			WornSlot worn;
			worn.slot = (TankSkinSlot)slot;
			worn.unit = unit;
			TankSkin_ofUnit( worn.unit, worn.slot, worn.ids );
			if (worn.ids.empty())
				continue;
			worn.ability = TheControlBar->findCommandButton( TankSkin_abilityButton( worn.ids[ 0 ] ) );
			worn.ids.insert( worn.ids.begin(), 0 );
			s_slots.push_back( worn );
		}
	}
	s_isOpen = s_isOpen && unitCustomizeHasSkins();
	if (s_isOpen)
		openSlot( 0 );
}

Bool unitCustomizeHasSkins( void )
{
	return !s_slots.empty();
}

Bool unitCustomizeIsOpen( void )
{
	return s_isOpen;
}

void unitCustomizeOpen( Int slot )
{
	s_isOpen = TRUE;
	openSlot( slot );
}

void unitCustomizeClose( void )
{
	s_isOpen = FALSE;
}

/// from behind where it is the engines he looks at, and firing where it is an ability
Bool unitCustomizeOpenStage( void )
{
	if (s_isBuilding)
		return FALSE;
	const WornSlot &open = s_slots[ s_slot ];
	homeSetStage( HOME_STAGE_CUSTOMIZE );
	return TheDisplay->openUnitStage( s_template, TankSkin_wearing( s_loadout, open.unit, open.slot, s_shown ), open.slot );
}

static void pressSlot( Int slot )
{
	openSlot( slot );
	unitCustomizeOpenStage();
}

static void pressCard( Int id )
{
	s_shown = id;
	if (isOwned( id ) && wornIn( s_slots[ s_slot ] ) != id)
	{
		s_loadout = TankSkin_wearing( s_loadout, s_slots[ s_slot ].unit, s_slots[ s_slot ].slot, id );
		s_isUnsaved = TRUE;
		s_changedAt = Clock_Milliseconds();
	}
	unitCustomizeOpenStage();
}

static void pressSignIn( Int )
{
	StartPatchCheck();
}

/// to where the locked one on the stage is got
static void pressEarn( Int )
{
	const char *const DROP = "SKIN:EarnedDrop";
	if (TankSkin_passLevel( s_shown ) > 0)
		onlineHeadPress( UIStyle::ONLINE_TAB_PASS );
	else if (TankSkin_earnedBy( s_shown ) == DROP)
		onlineHeadPress( UIStyle::ONLINE_TAB_HOME );
	else if (OnlineGetAccountUrl().isNotEmpty())
		OnlineOpenURL( OnlineGetAccountUrl().str() );
}

//-------------------------------------------------------------------------------------------------
// The pieces.
//-------------------------------------------------------------------------------------------------
enum { TEXT_NAME = 40, TEXT_SLOT = UIStyle::MENU_TEXT_KEY, TEXT_CARD = UIStyle::MENU_TEXT_BODY, TEXT_STATE = UIStyle::MENU_TEXT_HINT };

static UnicodeString skinName( Int id )
{
	AsciiString unit, unitLabel, label;
	TankSkin_describe( id, unit, unitLabel, label );
	return UIStyle::capitals( TheGameText->fetch( label.isEmpty() ? "GUI:OnlineSkinsDefault" : label.str() ) );
}

/// "LEVEL 40", "MATCH DROP"
static UnicodeString earnedWords( Int id )
{
	const Int level = TankSkin_passLevel( id );
	const AsciiString earned = TankSkin_earnedBy( id );
	return level > 0 ? UIStyle::capitals( OnlineWords::sayNumber( "GUI:OnlineLevelValue", level ) )
		: TheGameText->fetch( earned.isEmpty() ? "GUI:OnlineSkinsOpenSite" : earned.str() );
}

/// a look is its model alive in the card, and so is the plain card of an effect nobody took a picture of without a skin; an engine's
/// flame and any other effect are a picture taken of it (Tools/engine_effect_art.py, building_effect_art.py, skin_effect_art.py),
/// with an ability's own button in the corner
static void drawSkin( const OnlineBoard &board, const WornSlot &slot, Int id, Real left, Real top, Real right, Real bottom, Bool isLit )
{
	static const Color GROUND = GameMakeColor( 0x09, 0x0b, 0x13, 0xff ), HOUSE = GameMakeColor( 0x2a, 0x6e, 0xd8, 0xff );
	static const Real TURN = 0.06f;			// the front quarter toward the eye, so the side and the roof show
	static const Real UNLIT = 0.45f;
	const char *const HAULING = "CARRYING";		// the Worker's crate, which his stance hides
	AsciiString plain;
	plain.format( "ReforgedEffect%s", slot.unit.str() );
	const Image *effect = slot.slot == TANK_SKIN_LOOK ? NULL : id ? skinEffectPicture( id ) : TheMappedImageCollection->findImageByName( plain );
	if (effect)
		board.picture( effect, left, top, right, bottom, isLit ? 1.0f : UNLIT );
	else
	{
		const IRegion2D at = board.at( left, top, right, bottom );
		homeFill( at, GROUND );
		TheDisplay->drawModelPreview( s_template, slot.slot == TANK_SKIN_LOOK ? id : 0, HOUSE, at.lo.x, at.lo.y, at.hi.x - at.lo.x, at.hi.y - at.lo.y,
			TURN, !isLit, slot.unit == "Worker" ? HAULING : NULL );
	}
	if (slot.ability == NULL)
		return;
	static const Real ICON_SHARE = 0.36f, ICON_TALL = 0.8f;			// of the picture's width, and an EA button's 60 by 48
	const Real wide = ICON_SHARE * ( right - left ), above = bottom - ICON_TALL * wide;
	board.picture( ControlBar_abilityImage( slot.ability, id ), left, above, left + wide, bottom, isLit ? 1.0f : UNLIT );
	homeEdge( board.at( left, above, left + wide, bottom ), UIStyle::FRAME );
}

static Color edgeOf( const OnlineBoard &board, const IRegion2D &at, Bool isPicked, Color plain = UIStyle::FRAME )
{
	return isPicked || homeHovered( board.pane, at ) ? UIStyle::EDGE_LIT : plain;
}

/// a skin's frame is its rarity's color, the default's is every card's
static Color frameOf( Int id )
{
	return id == 0 ? UIStyle::FRAME : TankSkin_frame( id );
}

Real unitCustomizePanel( const OnlineBoard &board, Real left, Real top, Real right, void (*open)( Int slot ) )
{
	enum { PAD = 20, HEAD = 24, PICTURES = 44, WIDE = 101, TALL = 81, GAP = 8, KEY_AFTER = 14, KEY_TALL = 44, AFTER = 12 };
	const Real key = top + PICTURES + TALL + KEY_AFTER, foot = key + KEY_TALL + PAD;
	board.block( left, top, right, foot );
	board.head( left + PAD, top + HEAD, "GUI:UnitEquipped" );
	// a Command Center has more slots than fit at full size: they shrink together to stay in the block
	const Real slots = (Real)s_slots.size(), row = slots * ( WIDE + GAP ) - GAP, room = right - left - 2 * PAD;
	const Real fit = row > room ? ( room - ( slots - 1 ) * GAP ) / ( slots * WIDE ) : 1.0f;
	const Real wide = fit * WIDE, tall = fit * TALL;
	for (size_t i = 0; i < s_slots.size(); ++i)
	{
		const Int worn = wornIn( s_slots[ i ] );
		const Real x = left + PAD + i * ( wide + GAP ), y = top + PICTURES + ( TALL - tall ) / 2;
		const IRegion2D at = board.at( x, y, x + wide, y + tall );
		drawSkin( board, s_slots[ i ], worn, x, y, x + wide, y + tall, TRUE );
		homeEdge( at, edgeOf( board, at, FALSE, frameOf( worn ) ) );
		homeCell( board.pane, at, open, (Int)i );
		if (homeHovered( board.pane, at ))
			TheMouse->setCursorTooltip( skinName( worn ) );
	}
	homeKey( board.pane, board.at( left + PAD, key, right - PAD, key + KEY_TALL ), TheGameText->fetch( "GUI:UnitCustomize" ), open, 0, TRUE,
		UIStyle::MENU_TEXT_KEY );
	return foot + AFTER;
}

//-------------------------------------------------------------------------------------------------
// The page: the stage at the left, the slots, and the open one's cards.
//-------------------------------------------------------------------------------------------------
enum { WORDS_LEFT = 72, SLOTS_LEFT = 860, SLOTS_RIGHT = 1110, CARDS_LEFT = 1126, RIGHT = 1860, TITLE = 150, TOP = 192 };

static void drawGround( void )
{
	enum { DARK_FROM = 760, DARK_WHOLE = 940, DARK = 215, FOOT_FROM = 720, FOOT_DARK = 225 };
	const Int foot = UIStyle::MENU_PANEL_BOTTOM;
	homeFade( homeRect( UIStyle::MENU_PANEL_LEFT, FOOT_FROM, UIStyle::MENU_PANEL_RIGHT, foot ), 0, FOOT_DARK, FALSE );
	homeFade( homeRect( DARK_FROM, UIStyle::MENU_HEADER_RULE, DARK_WHOLE, foot ), 0, DARK, TRUE );
	homeFill( homeRect( DARK_WHOLE, UIStyle::MENU_HEADER_RULE, UIStyle::MENU_PANEL_RIGHT, foot ), GameMakeColor( 0, 0, 0, DARK ) );
	homeHeadFrame();
}

static void drawTitle( const OnlineBoard &board, void (*close)( Int ) )
{
	enum { SIZE = 30, GAP = 14, CROSS = 36, RULE = 176 };
	static const Real CROSS_LARGER = 1.6f;
	const Real x = SLOTS_LEFT + board.words( SLOTS_LEFT, TITLE, s_name, SIZE, UIStyle::INK, TRUE ) + GAP;
	const UnicodeString slotName = s_slots[ s_slot ].name();
	if (slotName != s_name)			// the Particle Cannon's power has the building's own name
		board.words( x, TITLE, slotName, SIZE, UIStyle::MUTED, TRUE );
	const IRegion2D cross = board.at( RIGHT - CROSS, TITLE - CROSS / 2, RIGHT, TITLE + CROSS / 2 );
	homeMark( cross, HOME_MARK_NO, homeHovered( board.pane, cross ) ? UIStyle::INK : UIStyle::MUTED, CROSS_LARGER );
	homeCell( board.pane, cross, close );
	board.across( SLOTS_LEFT, RULE, RIGHT );
}

static void drawSlots( const OnlineBoard &board )
{
	enum { TALL = 92, PITCH = 100, PAD = 10, SIDE = 72, WORDS = 96, NAME = 34, NAME_LINES = 2, LINE = 22, COUNT = 26, LIT = 70, HOVER = 18,
		EDGE_WIDE = 3, ARROW_IN = 16, ARROW = 8 };
	const Int room = homePx( SLOTS_RIGHT - 2 * ARROW_IN - SLOTS_LEFT - WORDS );
	for (size_t i = 0; i < s_slots.size(); ++i)
	{
		const Real top = TOP + i * PITCH;
		const IRegion2D row = board.at( SLOTS_LEFT, top, SLOTS_RIGHT, top + TALL );
		const Bool isPicked = i == s_slot;
		homeFill( row, isPicked ? UIStyle::withAlpha( UIStyle::EDGE, LIT ) : GameMakeColor( 255, 255, 255, homeHovered( board.pane, row ) ? HOVER : 0 ) );
		if (isPicked)
		{
			homeFill( board.at( SLOTS_LEFT, top, SLOTS_LEFT + EDGE_WIDE, top + TALL ), UIStyle::EDGE_LIT );
			homeMark( board.at( SLOTS_RIGHT - ARROW_IN - ARROW, top, SLOTS_RIGHT - ARROW_IN + ARROW, top + TALL ), HOME_MARK_CLOSED, UIStyle::INK );
		}
		const Real left = SLOTS_LEFT + PAD, up = top + PAD;
		const Int worn = wornIn( s_slots[ i ] );
		drawSkin( board, s_slots[ i ], worn, left, up, left + SIDE, up + SIDE, TRUE );
		homeEdge( board.at( left, up, left + SIDE, up + SIDE ), frameOf( worn ) );
		const std::vector<UnicodeString> &name = homeLines( s_slots[ i ].name(), homeFont( TEXT_SLOT, TRUE ), room, NAME_LINES );
		const Real first = top + NAME - ( (Int)name.size() - 1 ) * LINE / 2, last = first + ( (Int)name.size() - 1 ) * LINE;
		for (size_t line = 0; line < name.size(); ++line)
			board.words( SLOTS_LEFT + WORDS, first + line * LINE, name[ line ], TEXT_SLOT, UIStyle::INK, TRUE );
		board.words( SLOTS_LEFT + WORDS, last + COUNT, OnlineWords::number( (Int)s_slots[ i ].ids.size() ), TEXT_CARD, UIStyle::MUTED );
		homeCell( board.pane, row, pressSlot, (Int)i );
	}
}

static void pressOwned( Int )
{
	s_hasOwned = !s_hasOwned;
}

static void pressLocked( Int )
{
	s_hasLocked = !s_hasLocked;
}

/// where the next one may start
static Real drawFilter( const OnlineBoard &board, Real left, const char *label, Int count, Bool isOn, HomePress press )
{
	enum { SIDE = 22, MIDDLE = TOP + 12, GAP = 10, AFTER = 36, GROUND = 170 };
	UnicodeString words;
	words.format( u"%ls (%d)", TheGameText->fetch( label ).str(), count );
	const Real end = left + SIDE + GAP + homeUnits( homeWidth( words, homeFont( TEXT_CARD ) ) );
	const IRegion2D box = board.at( left, MIDDLE - SIDE / 2, left + SIDE, MIDDLE + SIDE / 2 ), all = board.at( left, MIDDLE - SIDE / 2, end, MIDDLE + SIDE / 2 );
	homeFill( box, GameMakeColor( 0, 0, 0, GROUND ) );
	homeEdge( box, edgeOf( board, all, isOn ) );
	if (isOn)
		homeMark( box, HOME_MARK_YES, UIStyle::ACTIVE );
	board.words( left + SIDE + GAP, MIDDLE, words, TEXT_CARD, isOn ? UIStyle::INK : UIStyle::MUTED );
	homeCell( board.pane, all, press );
	return end + AFTER;
}

static void drawCard( const OnlineBoard &board, const WornSlot &slot, Int id, Real left, Real top, Real wide )
{
	enum { TALL = 206, PICTURE = 150, NAME = 168, STATE = 190, PAD = 12, GROUND = 170, SHOWN = 60, LOCK_IN = 24, LOCK_DOWN = 20, MARK_DOWN = 10,
		TINT = 90, RING_OUT = 4 };
	const Bool isMine = isOwned( id ), isWorn = wornIn( slot ) == id, isShown = s_shown == id;
	const Real right = left + wide, foot = top + TALL;
	const IRegion2D at = board.at( left, top, right, foot );
	const Color frame = frameOf( id );
	homeFill( at, isShown ? UIStyle::withAlpha( UIStyle::EDGE, SHOWN ) : GameMakeColor( 0, 0, 0, GROUND ) );
	if (id)
		homeFade( board.at( left, top + PICTURE, right, foot ), TINT, 0, FALSE, frame );
	drawSkin( board, slot, id, left, top, right, top + PICTURE, isMine );
	if (isWorn)
		board.tick( right - MARK_DOWN, top + MARK_DOWN );
	else if (!isMine)
	{
		const ICoord2D lock = board.at( right - LOCK_IN, top + LOCK_DOWN, 0, 0 ).lo;
		homeLock( lock.x, lock.y );
	}
	const Real room = wide - 2 * PAD;
	const UnicodeString name = skinName( id );
	// a long name is written smaller before it is shortened
	const Int nameSize = homeUnits( homeWidth( name, homeFont( TEXT_CARD, TRUE ) ) ) > room ? TEXT_STATE : TEXT_CARD;
	board.words( left + PAD, top + NAME, name, nameSize, isMine ? UIStyle::INK : UIStyle::MUTED, TRUE, HOME_LEFT, room );
	const UnicodeString state = isWorn ? TheGameText->fetch( "GUI:UnitEquipped" ) : isMine ? UIStyle::capitals( TheGameText->fetch( "GUI:OnlineSkinsOwned" ) )
		: earnedWords( id );
	board.words( left + PAD, top + STATE, state, TEXT_STATE, isWorn ? UIStyle::ACTIVE : UIStyle::MUTED, FALSE, HOME_LEFT, room );
	homeEdge( at, frame );
	homeEdge( board.at( left + 1, top + 1, right - 1, foot - 1 ), frame );
	if (isShown || homeHovered( board.pane, at ))
		homeEdge( board.at( left - RING_OUT, top - RING_OUT, right + RING_OUT, foot + RING_OUT ), isShown ? UIStyle::EDGE_LIT : UIStyle::FRAME );
	homeCell( board.pane, at, pressCard, id );
}

static void drawCards( const OnlineBoard &board )
{
	// ponytail: three rows of cards fit, and no unit has more than five in a slot; homeScrollBar when one has over twelve
	enum { FIRST = 240, IN_ROW = 4, GAP = 12, ROW_PITCH = 218, SHARED_MIDDLE = TOP + 12 };
	const WornSlot &open = s_slots[ s_slot ];
	const Int owned = (Int)std::count_if( open.ids.begin(), open.ids.end(), isOwned );
	const Real locked = drawFilter( board, CARDS_LEFT, "GUI:OnlineSkinsOwned", owned, s_hasOwned, pressOwned );
	const Real filtered = drawFilter( board, locked, "GUI:OnlineSkinsFilterLocked", (Int)open.ids.size() - owned, s_hasLocked, pressLocked );
	if (!s_baseName.isEmpty())
	{
		UnicodeString shared;
		shared.format( TheGameText->fetch( "GUI:UnitSkinsShared" ), s_baseName.str() );
		board.words( RIGHT, SHARED_MIDDLE, shared, TEXT_CARD, UIStyle::MUTED, FALSE, HOME_RIGHT, RIGHT - filtered );
	}
	const Real wide = ( RIGHT - CARDS_LEFT - ( IN_ROW - 1 ) * GAP ) / (Real)IN_ROW;
	Int place = 0;
	for (size_t i = 0; i < open.ids.size(); ++i)
	{
		if (!( isOwned( open.ids[ i ] ) ? s_hasOwned : s_hasLocked ))
			continue;
		drawCard( board, open, open.ids[ i ], CARDS_LEFT + place % IN_ROW * ( wide + GAP ), FIRST + place / IN_ROW * ROW_PITCH, wide );
		++place;
	}
}

/// NULL while nothing went wrong with the last save
static const char *failureLabel( const SkinsAnswer &answer )
{
	return answer.state != ONLINE_SKINS_FAILED || answer.isSignedOut() ? NULL
		: answer.error == "throttled" ? "GUI:OnlineSkinsThrottled"
		: answer.error == "unavailable" ? "GUI:OnlineSkinsUnavailable"
		: "GUI:OnlineSkinsRefused";		// not_owned, two_for_unit, unknown: the site's view changed under us
}

/// under the unit: the card on the stage by name, and what becomes of it
static void drawShown( const OnlineBoard &board )
{
	enum { NAME = 832, STATE = 878, KEY_TOP = 860, KEY_TALL = 44, KEY_WIDE = 320, RARITY = 794, FAILURE = 764, MARK = 20, MARK_ROOM = 30, ROOM = 680 };
	const SkinsAnswer answer = skinsAnswer();
	if (const char *failure = failureLabel( answer ))
		board.words( WORDS_LEFT, FAILURE, TheGameText->fetch( failure ), TEXT_CARD, HOME_RED, FALSE, HOME_LEFT, ROOM );
	if (s_shown)
		board.words( WORDS_LEFT, RARITY, TheGameText->fetch( TankSkin_rarityLabel( TankSkin_rarity( s_shown ) ) ), TEXT_SLOT, frameOf( s_shown ), TRUE );
	board.words( WORDS_LEFT, NAME, skinName( s_shown ), TEXT_NAME, UIStyle::INK, TRUE, HOME_LEFT, ROOM );
	const IRegion2D key = board.at( WORDS_LEFT, KEY_TOP, WORDS_LEFT + KEY_WIDE, KEY_TOP + KEY_TALL );
	if (isOwned( s_shown ))
	{
		homeMark( board.at( WORDS_LEFT, STATE - MARK / 2, WORDS_LEFT + MARK, STATE + MARK / 2 ), HOME_MARK_YES, UIStyle::ACTIVE );
		board.words( WORDS_LEFT + MARK_ROOM, STATE, TheGameText->fetch( "GUI:UnitEquipped" ), TEXT_SLOT, UIStyle::ACTIVE, TRUE );
	}
	else if (answer.isSignedOut())
		homeKey( board.pane, key, TheGameText->fetch( "GUI:OnlineSignIn" ), pressSignIn, 0, TRUE, TEXT_SLOT );
	else
		homeKey( board.pane, key, TankSkin_passLevel( s_shown ) > 0
			? homeJoined( UIStyle::capitals( TheGameText->fetch( "GUI:OnlineTabPass" ) ), earnedWords( s_shown ) ) : earnedWords( s_shown ), pressEarn, 0, TRUE, TEXT_SLOT );
}

void unitCustomizeDraw( const OnlineBoard &board, void (*close)( Int ) )
{
	drawGround();
	drawTitle( board, close );
	if (s_isBuilding)		// where a unit's stage stands
	{
		enum { LEFT_EDGE = 72, TOP_EDGE = 230, RIGHT_EDGE = 800, FOOT = 740 };
		WornSlot effect = s_slots[ s_slot ];
		effect.ability = NULL;		// the button's 60 by 48 would be blown up to a corner this size
		drawSkin( board, effect, s_shown, LEFT_EDGE, TOP_EDGE, RIGHT_EDGE, FOOT, TRUE );
	}
	drawSlots( board );
	drawCards( board );
	drawShown( board );
}

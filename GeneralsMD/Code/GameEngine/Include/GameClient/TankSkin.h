// Cosmetic unit skins, an online player's account entitlement.  Each skin has a fixed small id, the
// one zerohour.gg uses, and dresses one slot of one unit: its look, its engines' effect, or an ability's
// (Data\INI\SkinsReforged.ini, outside the INI checksum).  A player's loadout is a set of ids, at most one
// a unit and slot, fed in by TankSkin_setLocalLoadout;
// in an online room it rides his seat (GameSlot::getSkins, a ",K1.2.3" field in the slot string) and
// every machine in the match, and the replay, draws his units in it.  Drawing only: no logic decision,
// no INI checksum and no model checksum reads any of it.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.
#pragma once

#ifndef __TANKSKIN_H__
#define __TANKSKIN_H__

#include <bitset>
#include <vector>

#include "Lib/BaseType.h"
#include "Common/AsciiString.h"
#include "Common/ModelState.h"
#include "Common/Upgrade.h"
#include "GameClient/Color.h"
#include "GameClient/SkinMark.h"
#include "GameClient/SkinScreen.h"

class Object;

/** The online server's MAX_SKIN_ID too, and what our hello says as skinMax: a server gives a build only the ids it can read.
	* Builds to v6 read 63 of them, dotted, and nothing at all of a slot field with an id past that. */
// ponytail: owned and worn ids go as plain numbers in one ONLINE_MAX_LINE; a table past this needs them shorter first
enum { TANK_SKIN_V6_MAX_ID = 63, TANK_SKIN_MAX_ID = 1023 };
/// A loadout: bit n set for skin id n.
typedef std::bitset<TANK_SKIN_MAX_ID + 1> SkinLoadout;

/** What a skin changes on its unit, the INI's Slot; a unit wears one skin in each.  Steam and Fire are buildings',
	* Effect is what the unit shoots, lights, leaves behind it and goes up in. */
enum TankSkinSlot { TANK_SKIN_LOOK, TANK_SKIN_ENGINE, TANK_SKIN_ABILITY, TANK_SKIN_STEAM, TANK_SKIN_FIRE, TANK_SKIN_EFFECT, TANK_SKIN_SLOTS };

/// the skin id in this loadout that dresses this model in that slot (case ignored), 0 for none
Int TankSkin_forModel( SkinLoadout loadout, const char *modelName, TankSkinSlot slot = TANK_SKIN_LOOK );

/// the loadout of that one skin, none for 0
SkinLoadout TankSkin_alone( Int id );
/// the slot skin `id` goes in, the look for an id the table lacks
TankSkinSlot TankSkin_slot( Int id );
/// the table's skins for one slot of a unit, in id order
void TankSkin_ofUnit( const AsciiString &unit, TankSkinSlot slot, std::vector<Int> &ids );
/** What the table calls the units whose skins the menu has on that object's page, in id order: those that name the object or
	* dress one of the models it stands in there.  A command center has its general's powers beside its own. */
void TankSkin_unitsOnPageOf( const AsciiString &object, const std::vector<AsciiString> &models, std::vector<AsciiString> &units );
/// the one of them this loadout has, 0 for none
Int TankSkin_worn( SkinLoadout loadout, const AsciiString &unit, TankSkinSlot slot );
/// the loadout with skin `id` in that slot in the place of what the unit wore there; 0 takes that off
SkinLoadout TankSkin_wearing( SkinLoadout loadout, const AsciiString &unit, TankSkinSlot slot, Int id );

/** The sheet skin `id` draws in place of `sheet` (extension and case ignored), NULL for none.  A Texture
	* line that names this model wins over one that names none: the Emperor draws the Overlord's sheet, laid
	* out another way. */
const char *TankSkin_replacementSheet( Int id, const char *sheet, const char *modelName = NULL );

/** The model skin `id` draws in place of `modelName` (ModelSwap, case ignored), NULL for none.  It moves on the
	* same skeleton and has the same parts; the unit's bones are always read off its own model. */
const char *TankSkin_replacementModel( Int id, const char *modelName );

/** ",K1.2.3" for a loadout, nothing for an empty one.  With an id past v6's in it, ",KX" and the whole of it in hexadecimal
	* where that is shorter: a hundred dotted ids a seat would not fit the server's options string. */
AsciiString TankSkin_slotField( SkinLoadout loadout );
/// back from either; NULL, empty, anything else and ids past TANK_SKIN_MAX_ID read as nothing
SkinLoadout TankSkin_fromSlotField( const char *field );

/** The one way in for this player's own loadout, the ids his zerohour.gg account wears, which the
	* online server sends in auth.ok ("1 2 3", any of space, comma or dot between).  Ids past
	* TANK_SKIN_MAX_ID are dropped, and so is a second skin for a slot already dressed; an id the table
	* lacks is kept and dresses nothing.  Safe from the online session's thread.  Returns what it kept. */
SkinLoadout TankSkin_setLocalLoadout( const char *ids );
SkinLoadout TankSkin_localLoadout( void );

/** Whose skins this machine draws, the options' ShownSkins row (GlobalData m_shownSkins); the others of the match never
	* know.  Strings: GUI:ShownSkins, GUI:ShownSkins0..3, OPTIONTIP:ShownSkins. */
enum { SHOWN_SKINS_EVERYONES, SHOWN_SKINS_TEAMS, SHOWN_SKINS_MINE, SHOWN_SKINS_NONE, SHOWN_SKINS_COUNT };
/// who wears a skin to the one who sees it, in the order ShownSkins leaves them out
enum SkinWearer { SKIN_WEARER_OTHER, SKIN_WEARER_TEAMMATE, SKIN_WEARER_SELF };
Bool TankSkin_isShown( SkinWearer wearer );
/** Works out whose skins TankSkin_ofPlayer keeps back, once a pass on the main thread: the seat this machine plays, or
	* the recorder's in a replay, is the one who sees.  Somebody who only watches takes nobody's side, so every player is a
	* teammate to him.  TRUE when a player's skins came or went. */
Bool TankSkin_updateShown( void );
/// the local loadout as this player's own screen, cards and radar wear it: none with skins off
SkinLoadout TankSkin_localShown( void );

/** The loadout the seat behind this player index wore; none outside a lobby game, for an AI seat,
	* the neutral player and -1, nor for a player whose skins the options hide here.  An index rather than a Player,
	* so the render's overlap window can ask with Drawable::getObjectForDraw's copy and touch nothing the tick is changing. */
SkinLoadout TankSkin_ofPlayer( Int playerIndex );

/** The player whose skins this machine sees on obj: its controller, or for a disguised unit (the Bomb
	* Truck) the player it is disguised as when the local player is no ally of the controller, the rule
	* StealthUpdate::changeVisualDisguise colours it by.  -1 with no object or controller.  Reads the
	* logic: call it outside the render's overlap window, as the sync point's ObjectForDraw walk does. */
Int TankSkin_seenPlayerIndex( const Object *obj );

/// forget every table entry, for a test that loads its own
void TankSkin_clearTable( void );

/** Skin `id` as the menus list it: the unit it dresses (the loadout's one-a-unit key), and the
	* string table labels of that unit and of the skin (UnitLabel and Label, empty when the INI gives
	* none).  FALSE for an id the table lacks. */
Bool TankSkin_describe( Int id, AsciiString &unit, AsciiString &unitLabel, AsciiString &label );

/** The string table label saying how an account comes to own skin `id` (Earned: a code, a supporter
	* grade, a badge); empty for an id the table lacks or one that names none. */
AsciiString TankSkin_earnedBy( Int id );

/// the battle pass level that gives skin `id` (PassLevel), 0 for one earned another way
Int TankSkin_passLevel( Int id );

/// how rare a skin is, the commonest first (the INI's SkinRarity lines): its card stands in that color
enum TankSkinRarity { TANK_SKIN_COMMON, TANK_SKIN_UNCOMMON, TANK_SKIN_RARE, TANK_SKIN_MYTHICAL, TANK_SKIN_LEGENDARY, TANK_SKIN_IMMORTAL,
	TANK_SKIN_RARITIES };
/// common for an id the table lacks or one no line names
TankSkinRarity TankSkin_rarity( Int id );
AsciiString TankSkin_rarityLabel( TankSkinRarity rarity );
Color TankSkin_rarityColor( TankSkinRarity rarity );
Color TankSkin_frame( Int id );		///< its rarity's

/** What a Lamp or a Burn waits for: all of the model conditions named, none of the ones with a '!' before them, with
	* TANK_SKIN_LOW a unit near the ground, what it has to be at (the Doing bits by name), and the player's upgrades named
	* (Upgrade_...). */
struct TankSkinWhen
{
	/// what a unit or a building is at without a model condition of its own: one going up and one being sold share theirs
	enum Doing : UnsignedInt { NOTHING = 0, REARMING = 1, REBUILDING = 2, UNDER_CONSTRUCTION = 4, SELLING = 8, REPAIRING = 16, UNPOWERED = 32,
		PLACING = 64 };

	ModelConditionFlags on, off;
	UpgradeMaskType researched;
	Real ceiling;												///< the height above the ground it goes out at
	UnsignedInt atWork;									///< Doing bits

	Bool holds( const ModelConditionFlags &conditions, Real height, const UpgradeMaskType &completed, UnsignedInt doing ) const
	{
		return height <= ceiling && ( atWork & ~doing ) == 0 && conditions.testSetAndClear( on, off )
			&& completed.testSetAndClear( researched, UpgradeMaskType() );
	}
};
extern const char *const TANK_SKIN_LOW;

/** A point a skin lights: a glow card riding a bone of the model, in the Reforged look only.  A NightGlow is lit
	* while the unit shows its NIGHT condition, a Lamp by day too, on its own beat and while its conditions hold. */
struct TankSkinGlow
{
	AsciiString bone;										///< the skeleton's bone as written; an '_' may stand for a space in its name
	AsciiString spacedBone;							///< the same name with every '_' a space, tried when the first misses
	Bool teamColor;											///< the wearer's team colour in place of red, green and blue
	Real red, green, blue;							///< 0 to 1
	Real size;													///< the card's width in world units
	Real offsetX, offsetY, offsetZ;			///< from the bone along its own axes, world units
	Real period;												///< a lamp's beat in seconds, 0 for one that stays lit
	Real litShare;											///< how much of each beat it is lit for, 0 to 1
	Real phase;													///< where in its beat it starts, 0 to 1: lamps that light one after the other
	TankSkinWhen when;
};
/// how much of its size a lamp has at that time, 0 while it is dark: it swells and dies away inside its share of the beat
Real TankSkin_lampLight( const TankSkinGlow &lamp, UnsignedInt milliseconds );

/// how many night glows skin `id` lights, 0 for none or an id the table lacks
Int TankSkin_nightGlowCount( Int id );
/// night glow `index` of skin `id`, NULL past the count
const TankSkinGlow *TankSkin_nightGlow( Int id, Int index );

/// a particle system an engine skin burns on a bone for as long as the unit flies, afterburner or not (Trail)
struct TankSkinTrail
{
	AsciiString bone;
	AsciiString particles;
};
/// skin `id`'s trails, none for an id the table lacks
const std::vector<TankSkinTrail> &TankSkin_trails( Int id );
/** A bone of a skin's own model that turns by itself around its x axis: round and round (Spin), or to and fro
	* (Swing).  Only the picture moves, on the drawing's clock. */
struct TankSkinMotion
{
	AsciiString bone;
	Real reach;													///< how far a swing goes to each side in radians, 0 for a spin
	Real rate;													///< a spin's turn, or a swing's phase, in radians a second
};
/// skin `id`'s moving bones, none for an id the table lacks
const std::vector<TankSkinMotion> &TankSkin_motions( Int id );
/// how far that bone is turned at that time, in radians
Real TankSkin_motionAngle( const TankSkinMotion &motion, UnsignedInt milliseconds );
/// the model's parts skin `id` hides, its own painted flame (Hide)
const std::vector<AsciiString> &TankSkin_hiddenParts( Int id );
/// the particle system skin `id` lights in the place of that one (Particle), NULL for none
const char *TankSkin_replacementParticles( Int id, const AsciiString &particles, UnsignedInt turn = 0 );

/// a particle system an effect skin burns on its unit while the conditions hold (Burn)
struct TankSkinBurn
{
	AsciiString bone;										///< a bone of the model, or one of the places below
	AsciiString particles;
	Coord3D offset;											///< from there along the model's axes
	TankSkinWhen when;
};
/** a Burn's places for a unit or a building without a bone there: its middle on the ground, a flat box as wide as it, there and on its
	* top, and the point its offset gives in halves of its length and its width and in its height (1 0 1, the front edge of the roof) */
extern const char *const TANK_SKIN_PLACE_GROUND;
extern const char *const TANK_SKIN_PLACE_FOOTPRINT;
extern const char *const TANK_SKIN_PLACE_ROOF;
extern const char *const TANK_SKIN_PLACE_HULL;
/// skin `id`'s burns, none for an id the table lacks
const std::vector<TankSkinBurn> &TankSkin_burns( Int id );
/// bit n set for burn n whose conditions these are, that high above the ground and with those upgrades of the player's
UnsignedInt TankSkin_burnsLit( Int id, const ModelConditionFlags &conditions, Real height, const UpgradeMaskType &completed, UnsignedInt doing );
/// the effect skins for all of the player's in the loadout that have a Burn or a Lamp: those show on every building of his
void TankSkin_burningOnAll( SkinLoadout loadout, std::vector<Int> &ids );
/// skin `id`'s lamps, none for an id the table lacks
const std::vector<TankSkinGlow> &TankSkin_lamps( Int id );

/// what an effect skin lays over the whole of its unit, or of every building of the player's, while the conditions hold (Cover)
struct TankSkinCover
{
	Int look;														///< SkinCoverLook
	Real seconds;												///< how long it takes, 0 for as long as the building, selling or repairing it waits for does
	Real rest;													///< how long it is off before it starts again, 0 for one that stays as it ended
	Color color;												///< 0 for the player's own
	TankSkinWhen when;
};
/** The cover in this loadout for that object, what it does being asked before how it looks; NULL for none.  A building
	* without power takes only a cover that waits for that, so the game's own look of it stays under the others. */
const TankSkinCover *TankSkin_coverOn( SkinLoadout loadout, const AsciiString &name, Bool isBuilding, const ModelConditionFlags &conditions,
	Real height, const UpgradeMaskType &completed, UnsignedInt doing );

/// where on the ground a skin's Mark lies, by the names in MARK_NAMES
enum TankSkinMarkPlace
{
	TANK_SKIN_MARK_RING,						///< under each unit the player has selected
	TANK_SKIN_MARK_RALLY,						///< at the selected building's rally point
	TANK_SKIN_MARK_TO_RALLY,				///< one after the other from the building's door to it
	TANK_SKIN_MARK_DOOR,						///< before that door, facing the rally point
	TANK_SKIN_MARK_TAKEN,						///< round a building the player is capturing
	TANK_SKIN_MARK_PLACING,					///< along the edges of the structure that rides the cursor
	TANK_SKIN_MARK_AREA,						///< over the ground the player's gunship circles and shoots at, while it does
};
struct TankSkinMark
{
	Int place;
	SkinMarkLook look;
	Real step;													///< world units between two on the way to the rally point
	Real lag;														///< seconds each of those is behind the one before
	Bool replacesRing;									///< the game's own selection ring stays away
	TankSkinWhen when;									///< of the unit under a RING
};
/// the marks this loadout has at that place
void TankSkin_marksAt( SkinLoadout loadout, TankSkinMarkPlace place, std::vector<const TankSkinMark *> &marks );

/// a picture on the ground in the place of the unit's own shadow (Shadow), there where the sun puts one and headed as it is
struct TankSkinShadow
{
	AsciiString picture;								///< white where the ground stays as it is, without its ending
	Real length, width;									///< world units, along the unit and across it
};
/// skin `id`'s shadow, one without a picture for none
const TankSkinShadow &TankSkin_shadow( Int id );

/// that loadout dresses that part of a screen (Screen, by THE_SKIN_SCREEN_NAMES)
Bool TankSkin_wearsScreen( SkinLoadout loadout, SkinScreenLook look );

/// this loadout keeps that wreck (an object, or a thrown piece's model) of a dying one out of sight that many game seconds, 0 for good (Wreck)
Bool TankSkin_holdsBack( SkinLoadout loadout, const AsciiString &name, const AsciiString &wreck, Real &seconds );

/// how a building comes down where it breaks apart (Fall), by the names in FALL_NAMES
enum TankSkinFall
{
	TANK_SKIN_FALLS_PLAINLY,
	TANK_SKIN_FALLS_AS_DOMINOES,		///< its walls go over in turn, each onto the next
	TANK_SKIN_FALLS_INWARD,					///< drawn into itself, then thrown out
	TANK_SKIN_FALLS_TO_ASH,					///< a statue of ash the wind takes, no ruin left
};
/// the fall this loadout has for that building
TankSkinFall TankSkin_fallOf( SkinLoadout loadout, const AsciiString &name );

/// a black line along a beam
struct TankSkinBeamDark
{
	Real width;													///< against the width of the beam's body
	Real strength;											///< the share of what lies behind it that it takes, 0 for no line
};
/** What an effect skin makes of its unit's beams (Beam, Strands, StrandColors, Dashes, Beats, Dark): the beam's own layers
	* wider or thinner and brighter or dimmer, steady or in a rhythm, threads wound round its middle, whole or in dashes that
	* run along it, in one colour or several, and black down its middle and round it. */
struct TankSkinBeam
{
	Real width, light;									///< of the beam's own layers, 1 as they are, 0 for none of them
	Real flicker;												///< the share of its light that trembles, 0 to 1
	Int strands;
	Real strandWidth;										///< world units
	Real distance;											///< a thread's off the beam's middle, world units
	Real turns;													///< round the middle, in 100 world units of beam
	Real spin;													///< turns a second
	Real dash;													///< a dash's length in world units, 0 for whole threads
	Real pour;													///< world units a second the dashes run
	std::vector<RGBColor> strandColors;	///< by turns, a thread each; empty for the beam's own on them all
	AsciiString end;										///< a particle system that goes along where the beam lands, instead of the beam's own
	Real rhythm;												///< seconds the Beats take from their first to their first again
	std::vector<Real> beats;						///< from and to by turns, seconds into the rhythm; empty for a steady beam
	TankSkinBeamDark core;							///< down the beam's middle, over its light
	TankSkinBeamDark round;							///< behind the beam
};
/// skin `id`'s beam, NULL for a skin that leaves beams alone but for its Tint
const TankSkinBeam *TankSkin_beam( Int id );
/// the share of its light a beam with Beats has then, on the picture's clock
Real TankSkin_beatAt( const TankSkinBeam &beam, double seconds );

/** The name of the FX list skin `id` plays in the place of each one it changes (FX), from and to by turns. */
struct TankSkinSwap
{
	AsciiString from, to;
};
const std::vector<TankSkinSwap> &TankSkin_effectLists( Int id );
/** The effect and ability skins in this loadout for that weapon, projectile, unit or building: the ones that name it first, then
	* the ones that name none and so dress all of the player's. */
void TankSkin_effectsOf( SkinLoadout loadout, const AsciiString &name, std::vector<Int> &ids );

/** The ability skin in this loadout that dresses the ability on that command button (Button), the shots of
	* that weapon (Weapon), that particle system (Particle) or that sheet of a flame's stream (Texture), 0 for
	* none.  An effect skin answers to a weapon it names, and to a system when it dresses all of the player's;
	* the skins of the other slots answer to none of these. */
Int TankSkin_forButton( SkinLoadout loadout, const AsciiString &button );
Int TankSkin_forWeapon( SkinLoadout loadout, const AsciiString &weapon );
Int TankSkin_forParticles( SkinLoadout loadout, const AsciiString &particles );
Int TankSkin_forStream( SkinLoadout loadout, const AsciiString &sheet );
/// the steam or fire skin that dresses that system on a building drawn as that model, 0 for none; without a model only a skin of every building
Int TankSkin_forBuilding( SkinLoadout loadout, const AsciiString &particles, const char *modelName = NULL );
/// the command button of the ability skin `id` dresses, empty for a skin of another slot
AsciiString TankSkin_abilityButton( Int id );
/// the first system it colours, as the unit burns it without a skin: what the menus' stage shows of the ability
AsciiString TankSkin_abilityParticles( Int id );
/// whether skin `id` has a Tint: one that burns systems of its own may have none
Bool TankSkin_hasTint( Int id );
/** What burns in `color` as skin `id` has it burn: as bright, in the skin's Tint with a little of its own hue
	* left.  The colour itself for a skin without a Tint. */
RGBColor TankSkin_tinted( Int id, const RGBColor &color );
/** The colour an upgraded flame burns inside the Tint of skin `id` (Core), so that the upgrade tells at a
	* glance, for the particle system or the stream's sheet named; NULL for one that is not of that flame. */
const RGBColor *TankSkin_core( Int id, const AsciiString &burning );
/// the loadout of the player that object belongs to, whatever a disguise shows; none for no object
SkinLoadout TankSkin_ofOwner( const Object *obj );
/// the effect or ability skin in this loadout that names that object and has something in that system's place, 0 for none
Int TankSkin_forParticlesOf( SkinLoadout loadout, const AsciiString &object, const AsciiString &particles );
/// the skin of its owner's that a system lit on that object, its exhaust or its fire, burns in, 0 for none
Int TankSkin_forParticlesOn( const Object *obj, const AsciiString &particles );

/** The house colour part of a sheet's name, or NULL: the name itself for one of EA's ZHC sheets
	* (ZHCA_UIWorker.tga), the part after the skin's prefix for a skin's copy of one
	* (SkinThx_ZHCA_UIWorker.tga), which takes the team colour the same way. */
const char *TankSkin_houseColorPart( const char *sheet );

#endif

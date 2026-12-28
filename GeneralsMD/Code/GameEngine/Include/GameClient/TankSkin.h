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

#include <vector>

#include "Lib/BaseType.h"
#include "Common/AsciiString.h"
#include "GameClient/Color.h"

class Object;

/// A loadout: bit n set for skin id n.
// ponytail: ids 1 to 63 fit; a 64th skin needs a list in its place, in the slot field as well.
typedef UnsignedInt64 SkinLoadout;
enum { TANK_SKIN_MAX_ID = 63 };

/// what a skin changes on its unit, the INI's Slot; a unit wears one skin in each.  Steam and Fire are buildings'
enum TankSkinSlot { TANK_SKIN_LOOK, TANK_SKIN_ENGINE, TANK_SKIN_ABILITY, TANK_SKIN_STEAM, TANK_SKIN_FIRE, TANK_SKIN_SLOTS };

/// the skin id in this loadout that dresses this model in that slot (case ignored), 0 for none
Int TankSkin_forModel( SkinLoadout loadout, const char *modelName, TankSkinSlot slot = TANK_SKIN_LOOK );

/// the loadout of that one skin, none for 0
SkinLoadout TankSkin_alone( Int id );
/// the slot skin `id` goes in, the look for an id the table lacks
TankSkinSlot TankSkin_slot( Int id );
/// the table's skins for one slot of a unit, in id order
void TankSkin_ofUnit( const AsciiString &unit, TankSkinSlot slot, std::vector<Int> &ids );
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

/// ",K1.2.3" for a loadout, nothing for an empty one; the dots keep it short for the LAN packet
AsciiString TankSkin_slotField( SkinLoadout loadout );
/// back from "K1.2.3"; NULL, empty, anything else and ids past TANK_SKIN_MAX_ID read as nothing
SkinLoadout TankSkin_fromSlotField( const char *field );

/** The one way in for this player's own loadout, the ids his zerohour.gg account wears, which the
	* online server sends in auth.ok ("1 2 3", any of space, comma or dot between).  Ids past
	* TANK_SKIN_MAX_ID are dropped, and so is a second skin for a slot already dressed; an id the table
	* lacks is kept and dresses nothing.  Safe from the online session's thread.  Returns what it kept. */
SkinLoadout TankSkin_setLocalLoadout( const char *ids );
SkinLoadout TankSkin_localLoadout( void );

/** The loadout the seat behind this player index wore; none outside a lobby game, for an AI seat,
	* the neutral player and -1.  An index rather than a Player, so the render's overlap window can ask
	* with Drawable::getObjectForDraw's copy and touch nothing the tick is changing. */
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

/** A point a skin lights at night (NightGlow in SkinsReforged.ini): a glow card riding a bone of the
	* model, lit while the unit shows its NIGHT condition, in the Reforged look only. */
struct TankSkinGlow
{
	AsciiString bone;										///< the skeleton's bone as written; an '_' may stand for a space in its name
	AsciiString spacedBone;							///< the same name with every '_' a space, tried when the first misses
	Bool teamColor;											///< the wearer's team colour in place of red, green and blue
	Real red, green, blue;							///< 0 to 1
	Real size;													///< the card's width in world units
	Real offsetX, offsetY, offsetZ;			///< from the bone along its own axes, world units
};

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
const char *TankSkin_replacementParticles( Int id, const AsciiString &particles );

/** The ability skin in this loadout that dresses the ability on that command button (Button), the shots of
	* that weapon (Weapon), that particle system (Particle) or that sheet of a flame's stream (Texture), 0 for
	* none.  The skins of the other slots answer to none of these. */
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
/** What burns in `color` as skin `id` has it burn: as bright, in the skin's Tint with a little of its own hue
	* left.  The colour itself for a skin without a Tint. */
RGBColor TankSkin_tinted( Int id, const RGBColor &color );
/** The colour an upgraded flame burns inside the Tint of skin `id` (Core), so that the upgrade tells at a
	* glance, for the particle system or the stream's sheet named; NULL for one that is not of that flame. */
const RGBColor *TankSkin_core( Int id, const AsciiString &burning );
/// the loadout of the player that object belongs to, whatever a disguise shows; none for no object
SkinLoadout TankSkin_ofOwner( const Object *obj );

/** The house colour part of a sheet's name, or NULL: the name itself for one of EA's ZHC sheets
	* (ZHCA_UIWorker.tga), the part after the skin's prefix for a skin's copy of one
	* (SkinThx_ZHCA_UIWorker.tga), which takes the team colour the same way. */
const char *TankSkin_houseColorPart( const char *sheet );

#endif

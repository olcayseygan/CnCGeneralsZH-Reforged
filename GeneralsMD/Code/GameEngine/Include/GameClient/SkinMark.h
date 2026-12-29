// The marks an effect skin lays on the ground, wrapped over it: one that lies while its place is there (a skin's Mark: round
// what is selected, at a rally point, round a building being taken), and one a moment leaves for a while (the FX list's Mark).
// This screen's own, laid once a picture where no tick runs.  Nothing here is read back by the simulation.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.
#pragma once

#include "Common/AsciiString.h"
#include "GameClient/Color.h"
#include "Lib/BaseType.h"

class Drawable;
class Object;
struct FieldParse;

/// one picture on the ground and how it moves; seconds, radians and world units
struct SkinMarkLook
{
	AsciiString picture;		///< a texture without its ending; of several, what stands before their two digits
	Int pictures;						///< how many there are, numbered from 0
	Real plays;							///< pictures a second, 0 for the one its place asks for: how whole a unit is, how far a capture has gone
	Color color;						///< 0 for the player's own
	Bool adds;							///< light on the ground, not paint
	Real size;							///< how wide it is, where hullShare does not say
	Real hullShare;					///< how wide it is against what it lies under, 0 for size
	Real begins;						///< the share of its width it begins at
	Real grows;							///< how long it takes from there to its whole width, 0 for all the time it lies
	Real strength;					///< 0 to 1
	Real angle;							///< from the way it faces
	Real turn;							///< a second
	Real swing;							///< it settles from that far off, and again whenever the way it faces changes
	Real swingTime;					///< one swing there and back
	Bool bounces;						///< off the way it faces, instead of swinging past it
	Real delay;							///< until it shows
	Real seconds;						///< how long it lies, 0 for as long as its place is there
	Real rest;							///< between one time and the next, at a place that stays
	Real fadeIn, fadeOut;

	SkinMarkLook( void );
};
/// the INI fields of a look, offsets from its start
extern const FieldParse *const THE_SKIN_MARK_FIELDS;

/// one as it is at some moment
struct SkinMarkPose
{
	Int picture;
	Real width;							///< the share of its whole width
	Real strength;
	Real angle;							///< from the way it faces, without what a swing adds
};
/** @a age seconds after its place appeared, `share` (0 to 1) being what a counting one shows; FALSE while it does not show.
	* One at a place that stays begins again after its rest. */
Bool SkinMark_at( const SkinMarkLook &look, Real age, Real share, Bool staysThere, SkinMarkPose &pose );
/// what is left of a swing that long after it began, 1 to 0
Real SkinMark_swingLeft( const SkinMarkLook &look, Real seconds );

/** Leaves one that goes by itself: at that spot, facing that way, under something of that radius (0 for bare ground). */
void SkinMark_leave( const SkinMarkLook &look, const Coord3D &spot, Real heading, Real radius, Color playerColor );

/// that structure rides the cursor, and may be built where it stands or not
void SkinMark_notePlacing( const Drawable *preview, Bool isLegal );

/// that gunship of the local player's circles that ground; told every tick it does, from the tick
void SkinMark_noteArea( const Object *ship, const Coord3D &middle, Real radius );
/// the local player's skin lies there in the place of the game's own circle
Bool SkinMark_coversAreas( void );

/// the local player's skin draws its own selection rings in this picture, in the place of the game's
Bool SkinMark_replacesRings( void );

/// once a picture, at that share of the way through the tick
void SkinMark_update( Real tickShare );
void SkinMark_clear( void );

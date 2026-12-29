// A model an effect skin throws, drops or lets sink (the FX list's Prop), and the wreck it holds back meanwhile.
// This screen's own: a drawable without an object, moved once a picture along its keys.  Nothing here is read back by the simulation.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.
#pragma once

#include "Common/AsciiString.h"
#include "GameClient/Color.h"
#include "GameClient/TankSkin.h"
#include "Lib/BaseType.h"

#include <vector>

class Matrix3D;
struct FieldParse;

/// where it is at one moment; game seconds, world units and radians
struct SkinPropKey
{
	Real seconds;							///< after the list played
	Coord3D at;								///< forward, left and up of what the list played on, or of where its bone rests
	Real yaw, pitch, roll;		///< turned left, nose up, right side down
};

struct SkinPropLook
{
	AsciiString model;
	std::vector<AsciiString> hidden;		///< the model's own parts it goes without
	AsciiString bone;										///< the keys move that bone of it and what hangs there, the model staying where it is
	AsciiString trail;									///< a particle system that goes along
	Coord3D offset;											///< the model from the point the keys move, which it turns about
	std::vector<SkinPropKey> keys;			///< it shows from the first to the last

	SkinPropLook( void ) { offset.zero(); }
};
/// the INI fields of a look, offsets from its start
extern const FieldParse *const THE_SKIN_PROP_FIELDS;

/// how it lies that long after the list played, between two keys straight from the one to the other; FALSE while it does not show
Bool SkinProp_at( const SkinPropLook &look, Real seconds, SkinPropKey &pose );

/// throws one from there, in its wearer's paint and colour
void SkinProp_throw( const SkinPropLook &look, const Matrix3D &from, SkinLoadout worn, Color playerColor );

/// a wreck just made in a tick stays out of sight that many game seconds, 0 for good
void SkinProp_holdBack( Drawable *wreck, Real seconds );

/// once a picture, at that share of the way through the tick
void SkinProp_update( Real tickShare );
void SkinProp_clear( void );

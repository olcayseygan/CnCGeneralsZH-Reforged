// The wind of a blast in the trees (the FX list's Gust): a front runs outwards over the ground, leans every tree it reaches away
// from the middle and a moment later back towards it.  Only drawing: the trees ask for their lean once a tick.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.
#pragma once

#include "Lib/BaseType.h"

struct FieldParse;

struct TreeGust
{
	Real reach;			///< how far the front runs, in world units
	Real speed;			///< units a second
	Real lean;			///< sideways travel for each unit of a tree's height, at the middle
	Real outwards;	///< seconds a tree is held away from the middle
	Real inwards;		///< and then drawn back to it

	TreeGust( void );
	/// that far from the middle and that long after the blast: away from it over 0, back to it under
	Real leanAt( Real distance, Real seconds ) const;
};
extern const FieldParse *const THE_TREE_GUST_FIELDS;

void TreeGust_blow( const TreeGust &gust, const Coord3D &middle );
/// forgets those that are over
Bool TreeGust_isBlowing( UnsignedInt frame );
/// what all of them ask of a tree standing there
Coord2D TreeGust_leanOf( Real x, Real y, UnsignedInt frame );
void TreeGust_clear( void );

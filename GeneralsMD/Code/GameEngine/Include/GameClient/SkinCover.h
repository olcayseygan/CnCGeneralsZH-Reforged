// What an effect skin lays over the whole of a unit or a building (the looks of WW3D2/skinshader.h): one that stands while
// the skin's conditions hold (TankSkinCover), and over it one a moment plays once (the FX list's Cover).  Every drawable
// has its own, written only where no tick runs.  Drawing only: nothing here is read back by the simulation.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.
#pragma once

#include "GameClient/Color.h"
#include "Lib/BaseType.h"

class Drawable;
struct TankSkinCover;

/// what the scene asks for one drawable
struct SkinCoverForDraw
{
	Int look;										///< SkinCoverLook
	Real gone;									///< how far it has gone, 0 to 1
	Real strength;							///< over the paint, 0 to 1
	Color color;								///< 0 for the player's own
	Bool isPlayed;							///< by a moment
};

class SkinCover
{
public:
	SkinCover( void );

	/// once, from `delay` seconds after that frame on; until then it stands at its beginning
	void play( Int look, Real seconds, Real delay, Color color, UnsignedInt frame );

	/** Once a tick: the cover its skins call for, NULL for none, and how much of the building stands or how whole it is, 0 to 1,
		* for one that goes by that. */
	void take( const TankSkinCover *wanted, Real work, UnsignedInt frame );

	Bool isStanding( void ) const { return m_standing.look != 0; }

	/// as it is at that frame and a share of a tick; FALSE for the plain paint
	Bool at( Real frame, SkinCoverForDraw &shown ) const;

private:
	struct Layer
	{
		Int look;									///< 0 for none
		Color color;
		Real seconds, rest;
		Real from, until;					///< frames
		Real work, workBefore;		///< a tick earlier, for the pictures between the two
	};

	void stand( const TankSkinCover &wanted, Real work, UnsignedInt frame );
	Bool playedAt( Real frame, SkinCoverForDraw &shown ) const;
	Bool standingAt( Real frame, SkinCoverForDraw &shown ) const;

	Layer m_standing, m_played;
	UnsignedInt m_takenFrame;
};

/// once a client pass where no tick runs
void SkinCover_update( void );

/** What that drawable wears in the picture being drawn; FALSE for none, and wherever the per-object looks are not drawn
	* (Direct3D 9, Classic graphics, the SDL device). */
Bool SkinCover_getForDraw( const Drawable *draw, SkinCoverForDraw &shown );

/// the same for a look that has the building stand full height while it goes up or comes down, in place of the game's own sliding
Bool SkinCover_builds( const Drawable *draw, SkinCoverForDraw &shown );

/// less than half of the building is there, for the shadow and the pictures that cannot take the look
Bool SkinCover_hidesBody( const Drawable *draw );

/// how much of its height does not stand yet although the model does, for a picture kept without the look: the fog's memory of it
Real SkinCover_unbuiltHeight( const Drawable *draw );

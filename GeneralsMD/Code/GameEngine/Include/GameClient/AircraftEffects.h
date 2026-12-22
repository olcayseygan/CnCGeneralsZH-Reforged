// Aircraft effects the data cannot key (AircraftEffects.cpp): wingtip vortices in a hard turn, a low
// pass's spray, runway smoke and dust, the grey smoke of a hurt jet, the fall of a shot-down one, rotor wash by the ground
// under it, the light under a decoy flare, a hot gun barrel's shimmer, a falling bomb's trail and the
// Aurora's contrail.  Client only, drawn under the Reforged look.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.

#pragma once

#ifndef __AIRCRAFTEFFECTS_H_
#define __AIRCRAFTEFFECTS_H_

#include "Common/GameType.h"

/// once a client pass, after the drawables' own update; does its work once a logic frame
extern void AircraftEffects_update( void );

/// forget every aircraft without touching a particle system, from GameClient::reset: a load or a new
/// map restores the system and drawable ids, so the ids held here would name someone else's
extern void AircraftEffects_reset( void );

/// one pass of a crashed plane ploughing over the ground at a point: the dust and the pieces it throws
/// up and the furrow behind it (Drawable::stepCrashSlide)
extern void AircraftEffects_plough( const Coord3D &position, Real radius );

#endif

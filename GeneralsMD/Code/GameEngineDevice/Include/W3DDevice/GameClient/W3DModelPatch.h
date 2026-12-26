/*
**	Copyright 2026 İlyas Akın
**	Additional terms under GNU GPL section 7 apply: see LICENSE.md.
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

// FILE: W3DModelPatch.h
// Models the game's own files are rebuilt from as they load, in memory: the repository carries no game
// art, so a model that needs a part of its own is cut from the player's copy each time it is read.
//
// The Comanche's chin gun.  EA modelled the gun turret and its barrel into the hull mesh, so the turret
// the logic turns (BalanceReforged.ini) had nothing to show it.  The patch gives the model two bones at
// the end of its hierarchy, GUNTURRET (on the turret's vertical axis under the nose, a child of CHASSIS)
// and GUNFX01 (where TURRETFX01 sits, a child of GUNTURRET), hangs the muzzle flash mesh on GUNFX01 and
// moves the turret and barrel triangles out of CHASSIS into a mesh GUNTURRET on the bone of that name.
// Every bone EA made keeps its index and its place, so the animation and every weapon bone read as
// before.  The triangles move only when CHASSIS is EA's: a model whose chin parts it cannot find, a
// rebuilt one, keeps its gun on the hull and still gets the bones, so its flash turns with the gun.
// Nothing here depends on the engine, so a test can run it on the retail files.

#pragma once

#include <vector>

namespace W3DModelPatch {

/// True for a file name (any folder, any case, with or without .w3d) this patch rebuilds.
bool wantsModel(const char *fileName);

/// Rebuilds a W3D file's bytes in place.  False, and the bytes untouched, when there is nothing to do:
/// a file without the bones the patch hangs on, or one it already rebuilt.
bool patchModel(std::vector<unsigned char> &bytes);

/// What the last patchModel did on this thread, for the log: the bones added, and the triangles moved
/// into GUNTURRET (0 when CHASSIS was not EA's).
struct Report
{
	bool bonesAdded;
	int trianglesMoved;
};
Report lastReport();

}

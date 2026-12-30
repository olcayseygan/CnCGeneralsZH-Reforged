/*
**	Copyright 2026 Jozef Tokarcik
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

// The ground's per pixel sun, relief and ledges, for builds without Direct3D 11. Readiness is Available().
#pragma once
#if !defined(_WIN32)
struct IDirect3DDevice9;
namespace RenderTerrain {
bool Available();
void SetRelight(bool enabled);
void SetRelief(bool enabled);
void SetLight(const float light[40]);
bool SetHeights(const unsigned char *heights, unsigned width, unsigned height);
bool HoldsHeights();
bool SetReliefMap(const unsigned char *rgba, unsigned width, unsigned height);
bool HoldsRelief();
bool SetLedges(const unsigned int *words, unsigned width, unsigned height);
// One line each time the ground's sun, relief or ledges change.
void Report(bool sun, bool relief);

bool Available(IDirect3DDevice9 *);
void SetRelight(IDirect3DDevice9 *, bool);
void SetRelief(IDirect3DDevice9 *, bool);
void SetLight(IDirect3DDevice9 *, const float[40]);
bool SetHeights(IDirect3DDevice9 *, const unsigned char *, unsigned, unsigned);
bool HoldsHeights(IDirect3DDevice9 *);
bool SetReliefMap(IDirect3DDevice9 *, const unsigned char *, unsigned, unsigned);
bool HoldsRelief(IDirect3DDevice9 *);
bool SetLedges(IDirect3DDevice9 *, const unsigned int *, unsigned, unsigned);
void Report(IDirect3DDevice9 *, bool sun, bool relief);
}
#endif

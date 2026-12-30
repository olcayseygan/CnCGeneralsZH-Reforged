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

// Multisampling of the scene, for builds without Direct3D 11. Request is kept until a device exists.
#pragma once
#if !defined(_WIN32)
#include <string>
struct IDirect3DDevice9;
namespace RenderMultisample {
void Request(unsigned samples);
unsigned Requested();
// for the startup log: no scene exists yet to have granted anything
inline std::string Startup_Report()
{
	return Requested() > 1 ? "asked " + std::to_string(Requested()) + "x, SdlGpuFrame logs the count it grants" : "off";
}
bool Available();
// what the main scene is drawn at now: 1, 2, 4 or 8
unsigned Granted();

bool Available(IDirect3DDevice9 *);
unsigned Granted(IDirect3DDevice9 *);
}
#endif

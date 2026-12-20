/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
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

/*
** The Direct3D 11 runtime's half of the Low Latency option; the game's half is in dx11runtime.h.
*/

#pragma once

struct ID3D11Device;

// Find Reflex or Anti-Lag 2 for a device just made, and let it go before the device goes.
void Direct3D11_Latency_Start(ID3D11Device * device);
void Direct3D11_Latency_Stop();

// Reflex's markers, which its latency report is made of: the frame's first Begin_Scene (the end of
// the pass's update and the start of its draw), its end, and either side of Present.  Nothing unless
// the pass slept first.
void Direct3D11_Latency_Mark_Frame_Start();
void Direct3D11_Latency_Mark_Frame_End();
void Direct3D11_Latency_Mark_Present(bool after);

// For the once a second GPU line: what the driver says of low latency mode and its own sleep, and
// Reflex's report over its last 64 frames, the mean from the pass's start (just after the sleep) to
// the GPU finishing that frame, the part of the latency the option is there to shorten.  Null off
// Reflex.
const char * Direct3D11_Latency_Report();

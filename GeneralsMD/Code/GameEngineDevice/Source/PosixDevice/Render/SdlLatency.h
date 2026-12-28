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

// One windowed device at a time.

#pragma once

#include "SdlLatencyPolicy.h"

#include <SDL3/SDL_properties.h>

struct SDL_GPUDevice;
struct SDL_Window;

void Sdl_Latency_Prepare_Device(SDL_PropertiesID create_properties);
void Sdl_Latency_Attach(SDL_GPUDevice *device, SDL_Window *window, bool hooked);
void Sdl_Latency_Detach(SDL_GPUDevice *device);

const char *Sdl_Latency_Set_Option(int option);
void Sdl_Latency_Set_Vsync(bool on);
bool Sdl_Latency_Has_Frame_Wait();
void Sdl_Latency_Wait_For_Frame();
void Sdl_Latency_Sleep();
void Sdl_Latency_Begin_Render();
void Sdl_Latency_Take_Timing(double &sleep_ms, double &wait_ms);
void Sdl_Latency_Take_Reports(SdlLatencyTimes &times);

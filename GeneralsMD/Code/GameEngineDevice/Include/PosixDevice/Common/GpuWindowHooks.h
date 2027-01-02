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

// GpuWindowHooks.h: the moment the device takes the game's window, for whatever drew into it before.

#pragma once

struct SDL_GPUDevice;
struct SDL_Window;

/* The device (posixd3d9) claims the game's SDL_Window for its SDL3 GPU device midway through the load, in
	 W3DDisplay::init.  Until then the window is SdlGameEngine's: born small, as WinMain's is, with the splash
	 (SdlSplash.h) drawing the start-up picture into it through a GPU device of its own.  A window has one GPU
	 device at a time, so the splash lets go of it first; then the same picture is shown once more through the
	 device's swapchain, in the same small window, so that it stands until the game's first frame.  Only then does the
	 window take the screen (or the game's resolution), so no moment shows the picture on a screen of black.
	 posixd3d9 defines the three and calls them; NULL (the default, and in every test) is nothing to do. */
typedef void (*GpuWindowHook)( SDL_GPUDevice *device, SDL_Window *window );

/// just before SDL_ClaimWindowForGPUDevice: whatever else presents into the window releases it
extern GpuWindowHook TheGpuWindowBeforeClaimHook;
/// once the device has the window and its presentation is configured, before its first frame
extern GpuWindowHook TheGpuWindowClaimedHook;
/// at the start of every present into the window, before the swapchain is acquired: the window may change shape here
extern GpuWindowHook TheGpuWindowPresentHook;

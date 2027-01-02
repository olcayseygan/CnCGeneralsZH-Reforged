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

// SdlSplash.h: WinMain's splash off Windows, Install_Final.bmp in the game's window while the game loads.

#pragma once

struct SDL_GPUDevice;
struct SDL_Window;

/* On Windows the game's window paints Install_Final.bmp from its creation until W3D takes it (WinMain's
	 WM_PAINT), under the opening's table.  Here the window is an SDL_Window that nothing draws into until the
	 game's first frame, which is the opening board (OpeningDoors.cpp): a few seconds of an empty window.  The
	 splash fills them with the same picture.  As on Windows, a fullscreen or borderless game's window is born
	 800x600 in the middle of the screen, the desktop round it, and keeps that shape until the game's first frame
	 (SdlGameEngine); the picture fills that small window, and is never drawn bigger than it was there:

	 - from the window's creation, through a small SDL3 GPU device of its own (SDL is built without its 2D
	   renderer, and a window surface needs one on macOS and Wayland);
	 - at each step of the load (StartupProgress::onStep), the window's events are pumped, so the window comes
	   up at once and macOS does not spin its wait cursor over it, and the picture is drawn again if the window
	   changed size or an earlier present found nothing to draw into;
	 - when the device takes the window (GpuWindowHooks.h, whose hooks SdlGameEngine sets), the splash's device
	   lets go of it first (SdlSplash_letGo), and the picture is presented once through the device's swapchain
	   (SdlSplash_handOver), where it stands until the game's first frame.

	 Whatever goes wrong (no picture, no GPU device for it), the game starts as it did, with an empty window. */
void SdlSplash_show( SDL_Window *window );

/// The splash's own device lets go of the window, for the game's to claim it.
void SdlSplash_letGo( SDL_Window *window );

/// The picture once through the game's device, which has just claimed the window; then the splash keeps nothing.
void SdlSplash_handOver( SDL_GPUDevice *device, SDL_Window *window );

/// Lets go of the window and of everything the splash holds, if the device never took it.  Before the window goes.
void SdlSplash_release( void );

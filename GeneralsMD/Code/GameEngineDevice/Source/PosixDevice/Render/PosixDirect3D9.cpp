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

// The adapter off Windows (decision 7): Direct3DCreate9, the one adapter, its modes and CreateDevice.
// The caps, the Check* answers and the identifier are in PosixD3D9Caps.cpp.  See PosixDevice9.h.

#include "PosixDevice9.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

#include <SDL3/SDL.h>

// DX8Wrapper::Init calls this directly off Windows, where Windows loads d3d9.dll and looks it up.
IDirect3D9 * Direct3DCreate9(unsigned int sdk_version)
{
	if (sdk_version != D3D_SDK_VERSION) {
		fprintf(stderr, "Direct3DCreate9: SDK version %u asked for, %u built\n", sdk_version, (unsigned)D3D_SDK_VERSION);
		return NULL;
	}
	return new PosixDirect3D9();
}

PosixDirect3D9::PosixDirect3D9()
{
}

unsigned int PosixDirect3D9::GetAdapterCount()
{
	return 1;
}

// The display modes the options screen offers and Set_Render_Device checks a full-screen request
// against: a fixed list, and every mode SDL reports for the displays, in pixels.  A full-screen size the
// list lacks gets no 32-bit back buffer: DX8Wrapper finds no colour mode, CreateDevice is refused, and
// W3DDisplay's retry at 16 bits makes the device, every texture then cut to 16 bits.  The default
// resolution is the panel's own (2560x1600 on a 13-inch MacBook), which the fixed list never had, so a
// Mac in full screen at its native size drew every texture at 16 bits, EA's lasers' one bright texel
// column lost to A4R4G4B4.  A windowed request, which is what -headless makes, is not checked.
struct PosixMode
{
	unsigned int Width;
	unsigned int Height;
};

static const PosixMode FIXED_MODES[] =
{
	{  640,  480 }, {  800,  600 }, { 1024,  768 }, { 1152,  864 }, { 1280,  720 }, { 1280,  800 },
	{ 1280, 1024 }, { 1366,  768 }, { 1440,  900 }, { 1600,  900 }, { 1680, 1050 }, { 1920, 1080 },
	{ 1920, 1200 }, { 2560, 1440 }
};
static const unsigned int REFRESH_RATE = 60;

static void add_mode(std::vector<PosixMode> &modes, int width, int height)
{
	if (width <= 0 || height <= 0) {
		return;
	}
	for (size_t i = 0; i < modes.size(); ++i) {
		if (modes[i].Width == (unsigned int)width && modes[i].Height == (unsigned int)height) {
			return;
		}
	}
	PosixMode mode = { (unsigned int)width, (unsigned int)height };
	modes.push_back(mode);
}

static void add_sdl_mode(std::vector<PosixMode> &modes, const SDL_DisplayMode *mode)
{
	if (mode == NULL) {
		return;
	}
	const double density = mode->pixel_density > 0.0f ? mode->pixel_density : 1.0;
	add_mode(modes, (int)(mode->w * density + 0.5), (int)(mode->h * density + 0.5));
}

// Made once SDL's video is up (the window is made before the device); asked earlier, the fixed list alone.
static const std::vector<PosixMode> &display_modes()
{
	static std::vector<PosixMode> modes;
	static bool from_displays = false;
	if (from_displays) {
		return modes;
	}
	modes.assign(FIXED_MODES, FIXED_MODES + sizeof(FIXED_MODES) / sizeof(FIXED_MODES[0]));
	if (SDL_WasInit(SDL_INIT_VIDEO) == 0) {
		return modes;
	}
	from_displays = true;
	int display_count = 0;
	SDL_DisplayID *displays = SDL_GetDisplays(&display_count);
	for (int d = 0; displays != NULL && d < display_count; ++d) {
		int mode_count = 0;
		SDL_DisplayMode **listed = SDL_GetFullscreenDisplayModes(displays[d], &mode_count);
		for (int m = 0; listed != NULL && m < mode_count; ++m) {
			add_sdl_mode(modes, listed[m]);
		}
		SDL_free(listed);
		add_sdl_mode(modes, SDL_GetDesktopDisplayMode(displays[d]));
	}
	SDL_free(displays);
	return modes;
}

static bool mode_format(D3DFORMAT format)
{
	// The two formats DX8Wrapper enumerates: 32-bit, and the 16-bit it retries with.
	return format == D3DFMT_X8R8G8B8 || format == D3DFMT_R5G6B5;
}

unsigned int PosixDirect3D9::GetAdapterModeCount(unsigned int adapter, D3DFORMAT format)
{
	return (adapter == 0 && mode_format(format)) ? (unsigned int)display_modes().size() : 0;
}

RenderResult PosixDirect3D9::EnumAdapterModes(unsigned int adapter, D3DFORMAT format, unsigned int mode,
	D3DDISPLAYMODE *display_mode)
{
	const std::vector<PosixMode> &modes = display_modes();
	if (adapter != 0 || !mode_format(format) || mode >= modes.size() || display_mode == NULL) {
		return D3DERR_INVALIDCALL;
	}
	display_mode->Width = modes[mode].Width;
	display_mode->Height = modes[mode].Height;
	display_mode->RefreshRate = REFRESH_RATE;
	display_mode->Format = format;
	return D3D_OK;
}

RenderResult PosixDirect3D9::GetAdapterDisplayMode(unsigned int adapter, D3DDISPLAYMODE *mode)
{
	if (adapter != 0 || mode == NULL) {
		return D3DERR_INVALIDCALL;
	}
	// The desktop: a windowed back buffer takes its format.
	mode->Width = 1920;
	mode->Height = 1080;
	mode->RefreshRate = REFRESH_RATE;
	mode->Format = D3DFMT_X8R8G8B8;
	return D3D_OK;
}

RenderResult PosixDirect3D9::CreateDevice(unsigned int adapter, D3DDEVTYPE type, RenderWindow focus_window,
	RenderUInt32, D3DPRESENT_PARAMETERS *parameters, IDirect3DDevice9 **device)
{
	if (device == NULL) {
		return D3DERR_INVALIDCALL;
	}
	*device = NULL;
	if (adapter != 0 || type != D3DDEVTYPE_HAL || parameters == NULL) {
		return D3DERR_INVALIDCALL;
	}
	// D3D9 draws into hDeviceWindow, or the focus window when that is null.  Both null is -headless.
	RenderWindow window = parameters->hDeviceWindow != NULL ? parameters->hDeviceWindow : focus_window;

	// A windowed back buffer of 0 x 0 takes the window's size; with no window there is none to take, so
	// it is refused rather than guessed.
	if (parameters->BackBufferWidth == 0 || parameters->BackBufferHeight == 0) {
		fprintf(stderr, "CreateDevice: a back buffer of %u x %u; this device needs its size given\n",
			parameters->BackBufferWidth, parameters->BackBufferHeight);
		return D3DERR_INVALIDCALL;
	}

	PosixDevice9 *created = new PosixDevice9(this, window, *parameters);
	// -offscreen (SdlGameEngine::startOffscreen): no window, and still a GPU frame, drawn into its own target
	// and "presented" into a texture of its own.  Without the hint no window is -headless: no GPU device.
	const bool offscreen = window == NULL && SDL_GetHintBoolean("ZH_OFFSCREEN_FRAMES", false);
	RenderResult result = created->Create_Gpu_Frame(offscreen);
	if (Render_Succeeded(result) && offscreen) {
		const char *hz = SDL_GetHint("ZH_OFFSCREEN_HZ");
		created->Present_Offscreen(hz != NULL ? (unsigned int)strtoul(hz, NULL, 10) : 0);
	}
	if (Render_Succeeded(result)) {
		result = created->Create_Implicit_Surfaces();
	}
	if (Render_Failed(result)) {
		created->Release();
		return result;
	}
	*device = created;
	return D3D_OK;
}

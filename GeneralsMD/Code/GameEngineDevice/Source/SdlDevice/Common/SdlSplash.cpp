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

// SdlSplash.cpp: see SdlSplash.h.

#include "PreRTS.h"

#include "Common/StartupProgress.h"
#include "SdlDevice/Common/SdlSplash.h"

#include "fileroots.h"

#include <SDL3/SDL.h>
#include <string.h>

#include <string>

namespace
{

const char PICTURE[] = "Install_Final.bmp";		///< WinMain's, beside the executable or in the overlay
const Uint64 REDRAW_MILLISECONDS = 250;			///< at most this often again while the window keeps its size

SDL_Surface *s_picture = NULL;		///< RGBA32, until the device's swapchain has shown it
SDL_Window *s_window = NULL;
SDL_GPUDevice *s_ownDevice = NULL;		///< the splash's own, while it has the window
SDL_GPUTexture *s_ownTexture = NULL;		///< the picture on that device
Uint64 s_drawnAt = 0;
int s_drawnWide = 0, s_drawnTall = 0;		///< the window's pixels at the last present that showed; 0 for none
int s_mostWide = 0, s_mostTall = 0;		///< the window's pixels at its birth: the picture is never drawn bigger

/// the picture on the device, uploaded in the commands given; the transfer buffer is the caller's to release after submitting
SDL_GPUTexture *upload( SDL_GPUDevice *device, SDL_GPUCommandBuffer *commands, SDL_GPUTransferBuffer *&transfer )
{
	const Uint32 wide = (Uint32)s_picture->w, tall = (Uint32)s_picture->h, row = wide * 4;
	SDL_GPUTextureCreateInfo info;
	SDL_zero( info );
	info.type = SDL_GPU_TEXTURETYPE_2D;
	info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;		// SDL_PIXELFORMAT_RGBA32's bytes
	info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;		// a blit's source
	info.width = wide;
	info.height = tall;
	info.layer_count_or_depth = 1;
	info.num_levels = 1;
	SDL_GPUTexture *texture = SDL_CreateGPUTexture( device, &info );
	if (texture == NULL)
		return NULL;

	SDL_GPUTransferBufferCreateInfo bufferInfo;
	SDL_zero( bufferInfo );
	bufferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
	bufferInfo.size = row * tall;
	transfer = SDL_CreateGPUTransferBuffer( device, &bufferInfo );
	Uint8 *mapped = transfer != NULL ? (Uint8 *)SDL_MapGPUTransferBuffer( device, transfer, false ) : NULL;
	if (mapped == NULL)
	{
		if (transfer != NULL)
			SDL_ReleaseGPUTransferBuffer( device, transfer );
		transfer = NULL;
		SDL_ReleaseGPUTexture( device, texture );
		return NULL;
	}
	for (Uint32 y = 0; y < tall; ++y)
		memcpy( mapped + y * row, (const Uint8 *)s_picture->pixels + y * s_picture->pitch, row );
	SDL_UnmapGPUTransferBuffer( device, transfer );

	SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass( commands );
	SDL_GPUTextureTransferInfo source;
	SDL_zero( source );
	source.transfer_buffer = transfer;
	SDL_GPUTextureRegion destination;
	SDL_zero( destination );
	destination.texture = texture;
	destination.w = wide;
	destination.h = tall;
	destination.d = 1;
	SDL_UploadToGPUTexture( copy, &source, &destination, false );
	SDL_EndGPUCopyPass( copy );
	return texture;
}

/** The picture in the window, as big as it fits and no bigger than the window was at its birth, on black.  With texture NULL it is uploaded first, and
	* left there for the caller.  TRUE when the window had something to draw into (it may not yet: a window
	* that is not on the screen has no swapchain texture). */
bool present( SDL_GPUDevice *device, SDL_Window *window, SDL_GPUTexture *&texture )
{
	SDL_GPUCommandBuffer *commands = SDL_AcquireGPUCommandBuffer( device );
	if (commands == NULL)
		return false;
	SDL_GPUTransferBuffer *transfer = NULL;
	if (texture == NULL)
		texture = upload( device, commands, transfer );
	if (texture == NULL)
	{
		SDL_CancelGPUCommandBuffer( commands );
		return false;
	}

	SDL_GPUTexture *swapchain = NULL;
	Uint32 wide = 0, tall = 0;
	if (!SDL_WaitAndAcquireGPUSwapchainTexture( commands, window, &swapchain, &wide, &tall ))
		swapchain = NULL;
	if (swapchain != NULL && wide > 0 && tall > 0)
	{
		// WinMain's window is born 800x600 and the picture fills it; a window that has since taken the whole
		// screen shows it at that size in its middle, not blown up over the screen
		const Uint32 roomWide = s_mostWide > 0 ? SDL_min( wide, (Uint32)s_mostWide ) : wide;
		const Uint32 roomTall = s_mostTall > 0 ? SDL_min( tall, (Uint32)s_mostTall ) : tall;
		const float scale = SDL_min( roomWide / (float)s_picture->w, roomTall / (float)s_picture->h );
		const Uint32 shownWide = (Uint32)( s_picture->w * scale + 0.5f ), shownTall = (Uint32)( s_picture->h * scale + 0.5f );
		SDL_GPUBlitInfo blit;
		SDL_zero( blit );
		blit.source.texture = texture;
		blit.source.w = (Uint32)s_picture->w;
		blit.source.h = (Uint32)s_picture->h;
		blit.destination.texture = swapchain;
		blit.destination.x = ( wide - shownWide ) / 2;
		blit.destination.y = ( tall - shownTall ) / 2;
		blit.destination.w = shownWide;
		blit.destination.h = shownTall;
		blit.load_op = SDL_GPU_LOADOP_CLEAR;		// the whole of the window black, then the picture
		blit.clear_color.a = 1.0f;
		blit.filter = SDL_GPU_FILTER_LINEAR;
		SDL_BlitGPUTexture( commands, &blit );
	}
	SDL_SubmitGPUCommandBuffer( commands );
	if (transfer != NULL)
		SDL_ReleaseGPUTransferBuffer( device, transfer );
	return swapchain != NULL;
}

/// the splash's own device draws the picture again, and remembers what it drew into
void draw( void )
{
	const bool shown = present( s_ownDevice, s_window, s_ownTexture );
	s_drawnAt = SDL_GetTicks();
	s_drawnWide = s_drawnTall = 0;
	if (shown)
		SDL_GetWindowSizeInPixels( s_window, &s_drawnWide, &s_drawnTall );
}

/// the splash's own device lets go of the window, and goes
void releaseOwnDevice( void )
{
	if (s_ownDevice == NULL)
		return;
	if (s_ownTexture != NULL)
		SDL_ReleaseGPUTexture( s_ownDevice, s_ownTexture );
	s_ownTexture = NULL;
	SDL_WaitForGPUIdle( s_ownDevice );
	SDL_ReleaseWindowFromGPUDevice( s_ownDevice, s_window );
	SDL_DestroyGPUDevice( s_ownDevice );
	s_ownDevice = NULL;
}

/// the device only the optional features it cannot do without, none, so that any GPU the game runs on has it
SDL_GPUDevice *createOwnDevice( void )
{
	const SDL_PropertiesID properties = SDL_CreateProperties();
	SDL_SetBooleanProperty( properties, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_SPIRV_BOOLEAN, true );
	SDL_SetBooleanProperty( properties, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_MSL_BOOLEAN, true );
	SDL_SetBooleanProperty( properties, SDL_PROP_GPU_DEVICE_CREATE_DEBUGMODE_BOOLEAN, false );
	SDL_SetBooleanProperty( properties, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_CLIP_DISTANCE_BOOLEAN, false );
	SDL_SetBooleanProperty( properties, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_DEPTH_CLAMPING_BOOLEAN, false );
	SDL_SetBooleanProperty( properties, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_INDIRECT_DRAW_FIRST_INSTANCE_BOOLEAN, false );
	SDL_SetBooleanProperty( properties, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_ANISOTROPY_BOOLEAN, false );
	SDL_GPUDevice *device = SDL_CreateGPUDeviceWithProperties( properties );
	SDL_DestroyProperties( properties );
	return device;
}

//-------------------------------------------------------------------------------------------------
// The load's hooks.
//-------------------------------------------------------------------------------------------------
void onStep( void )
{
	SDL_PumpEvents();		// into SDL's queue, where the game's first frame finds them, as Windows leaves its messages
	if (s_ownDevice == NULL)
		return;
	int wide = 0, tall = 0;
	SDL_GetWindowSizeInPixels( s_window, &wide, &tall );
	if (wide != s_drawnWide || tall != s_drawnTall || SDL_GetTicks() - s_drawnAt >= REDRAW_MILLISECONDS)
		draw();
}

}  // namespace

void SdlSplash_show( SDL_Window *window )
{
	if (window == NULL || s_window != NULL)
		return;
	const std::string path = FileRoots_Read_Path( PICTURE );
	SDL_Surface *loaded = SDL_LoadBMP( path.c_str() );
	if (loaded == NULL)
	{
		DEBUG_LOG(( "SdlSplash: no picture, %s: %s\n", path.c_str(), SDL_GetError() ));
		return;
	}
	s_picture = SDL_ConvertSurface( loaded, SDL_PIXELFORMAT_RGBA32 );
	SDL_DestroySurface( loaded );
	if (s_picture == NULL || s_picture->w <= 0 || s_picture->h <= 0)
	{
		DEBUG_LOG(( "SdlSplash: %s could not be converted: %s\n", path.c_str(), SDL_GetError() ));
		SDL_DestroySurface( s_picture );
		s_picture = NULL;
		return;
	}
	s_window = window;
	SDL_GetWindowSizeInPixels( window, &s_mostWide, &s_mostTall );
	StartupProgress::onStep = onStep;

	const Uint64 began = SDL_GetTicks();
	s_ownDevice = createOwnDevice();
	if (s_ownDevice != NULL && !SDL_ClaimWindowForGPUDevice( s_ownDevice, window ))
	{
		DEBUG_LOG(( "SdlSplash: the window refused the splash's device: %s\n", SDL_GetError() ));
		SDL_DestroyGPUDevice( s_ownDevice );
		s_ownDevice = NULL;
	}
	if (s_ownDevice == NULL)
	{
		DEBUG_LOG(( "SdlSplash: %dx%d from %s, shown once the game's device has the window\n", s_picture->w, s_picture->h, path.c_str() ));
		return;
	}
	SDL_PumpEvents();		// the window on the screen before its first present, where the platform waits for that
	draw();
	DEBUG_LOG(( "SdlSplash: %dx%d from %s on the %s device in %llu ms, %s\n", s_picture->w, s_picture->h, path.c_str(),
		SDL_GetGPUDeviceDriver( s_ownDevice ), (unsigned long long)( SDL_GetTicks() - began ),
		s_drawnWide > 0 ? "shown" : "not shown yet" ));
}

void SdlSplash_letGo( SDL_Window *window )
{
	if (window == s_window)
		releaseOwnDevice();
}

void SdlSplash_handOver( SDL_GPUDevice *device, SDL_Window *window )
{
	if (s_picture != NULL && window == s_window)
	{
		SDL_GPUTexture *texture = NULL;
		present( device, window, texture );
		if (texture != NULL)
			SDL_ReleaseGPUTexture( device, texture );		// once the present is done with it
		DEBUG_LOG(( "SdlSplash: the picture handed to the game's device at %llu ms\n", (unsigned long long)SDL_GetTicks() ));
	}
	SDL_DestroySurface( s_picture );
	s_picture = NULL;
}

void SdlSplash_release( void )
{
	if (StartupProgress::onStep == onStep)
		StartupProgress::onStep = nullptr;
	releaseOwnDevice();
	SDL_DestroySurface( s_picture );
	s_picture = NULL;
	s_window = NULL;
}

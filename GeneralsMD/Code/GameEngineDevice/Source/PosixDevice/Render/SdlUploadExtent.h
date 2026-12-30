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

// Whether an upload's region fits the texture level it names, and its bytes are all there.
#pragma once
#include <SDL3/SDL_gpu.h>
#include <stddef.h>

struct SdlUploadRegion
{
	Uint32 Level, Layer, X, Y, Z, W, H, D;
};

inline bool Sdl_Upload_Fits(const SDL_GPUTextureCreateInfo & info, const SdlUploadRegion & region, size_t bytes)
{
	if (region.W == 0 || region.H == 0 || region.D == 0 || region.Level >= info.num_levels) {
		return false;
	}
	const bool volume = info.type == SDL_GPU_TEXTURETYPE_3D;
	const Uint32 width = SDL_max(info.width >> region.Level, 1u);
	const Uint32 height = SDL_max(info.height >> region.Level, 1u);
	const Uint32 depth = volume ? SDL_max(info.layer_count_or_depth >> region.Level, 1u) : 1u;
	const Uint32 layers = volume ? 1u : info.layer_count_or_depth;
	return region.Layer < layers
		&& region.X < width && region.W <= width - region.X
		&& region.Y < height && region.H <= height - region.Y
		&& region.Z < depth && region.D <= depth - region.Z
		&& bytes >= SDL_CalculateGPUTextureFormatSize(info.format, region.W, region.H, region.D);
}

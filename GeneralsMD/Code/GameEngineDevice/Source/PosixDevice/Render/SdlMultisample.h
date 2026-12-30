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

#ifndef SDL_MULTISAMPLE_H
#define SDL_MULTISAMPLE_H

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_log.h>

inline unsigned Sdl_Granted_Samples(unsigned asked, bool (*supports)(unsigned samples, void *), void *context)
{
	for (unsigned samples = 8; samples > 1; samples /= 2)
		if (samples <= asked && supports(samples, context)) return samples;
	return 1;
}

struct SdlPassTextures { SDL_GPUTexture *Colour, *Depth; };
/// The scene's ordinary colour and the multisampled pair behind it; no pair when Colour is null.
struct SdlPairTextures { SDL_GPUTexture *Scene, *Colour, *Depth; };
struct SdlPassClear { bool Colour, Depth, Stencil; uint32_t Argb; float Z; uint32_t StencilValue; };
struct SdlPassAttachments { SDL_GPUColorTargetInfo Colour; SDL_GPUDepthStencilTargetInfo Depth; };

inline SdlPassAttachments Sdl_Pass_Attachments(const SdlPassTextures &target, const SdlPairTextures &pair,
	const SdlPassClear &clear, bool has_stencil)
{
	const bool scene = pair.Colour && target.Colour == pair.Scene;
	SdlPassAttachments pass = {};
	pass.Colour.texture = scene ? pair.Colour : target.Colour;
	pass.Colour.clear_color.a = (float)((clear.Argb >> 24) & 0xFF) / 255.0f;
	pass.Colour.clear_color.r = (float)((clear.Argb >> 16) & 0xFF) / 255.0f;
	pass.Colour.clear_color.g = (float)((clear.Argb >> 8) & 0xFF) / 255.0f;
	pass.Colour.clear_color.b = (float)(clear.Argb & 0xFF) / 255.0f;
	pass.Colour.load_op = clear.Colour ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
	pass.Colour.store_op = SDL_GPU_STOREOP_STORE;
	pass.Depth.texture = target.Depth && scene ? pair.Depth : target.Depth; // another depth surface has no multisampled twin
	pass.Depth.clear_depth = clear.Z;
	pass.Depth.clear_stencil = (Uint8)clear.StencilValue;
	pass.Depth.load_op = clear.Depth ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
	pass.Depth.store_op = SDL_GPU_STOREOP_STORE;
	pass.Depth.stencil_load_op = !has_stencil ? SDL_GPU_LOADOP_DONT_CARE
		: clear.Stencil ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
	pass.Depth.stencil_store_op = has_stencil ? SDL_GPU_STOREOP_STORE : SDL_GPU_STOREOP_DONT_CARE;
	return pass;
}

inline SDL_GPUColorTargetInfo Sdl_Resolve_Attachment(const SdlPairTextures &pair)
{
	SDL_GPUColorTargetInfo colour = {};
	colour.texture = pair.Colour;
	colour.load_op = SDL_GPU_LOADOP_LOAD;
	colour.store_op = SDL_GPU_STOREOP_RESOLVE_AND_STORE;
	colour.resolve_texture = pair.Scene;
	return colour;
}

inline bool Sdl_Has_Stencil(unsigned depth_format)
{
	return depth_format == SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT || depth_format == SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT;
}

struct SdlSampleProbe
{
	bool (*offered)(unsigned samples, void *context);
	void *(*create)(unsigned samples, bool depth, void *context);
	void (*release)(void *texture, void *context);
	void *context;
};

inline SDL_GPUSampleCount Sdl_Sample_Count(unsigned samples)
{
	return samples >= 8 ? SDL_GPU_SAMPLECOUNT_8 : samples >= 4 ? SDL_GPU_SAMPLECOUNT_4
		: samples >= 2 ? SDL_GPU_SAMPLECOUNT_2 : SDL_GPU_SAMPLECOUNT_1;
}

// Radeon draws a wrong count without complaint, so tests read it from here
struct SdlSampledPipeline { SDL_GPUGraphicsPipeline *Native = nullptr; unsigned Samples = 0; };

inline SdlSampledPipeline Sdl_Create_Sampled_Pipeline(SDL_GPUDevice *device, const SDL_GPUGraphicsPipelineCreateInfo &info)
{
	return { SDL_CreateGPUGraphicsPipeline(device, &info), 1u << info.multisample_state.sample_count };
}

// the count query only reads framebuffer limits, so a count is granted once the pair has been made
inline bool Sdl_Probe_Samples(unsigned samples, void *context)
{
	const SdlSampleProbe &probe = *static_cast<const SdlSampleProbe *>(context);
	if (!probe.offered(samples, probe.context)) return false;
	void *colour = probe.create(samples, false, probe.context);
	void *depth = colour ? probe.create(samples, true, probe.context) : nullptr;
	if (depth) probe.release(depth, probe.context);
	if (colour) probe.release(colour, probe.context);
	return depth != nullptr;
}

inline unsigned Sdl_Probed_Samples(unsigned asked, const SdlSampleProbe &probe, bool debug_mode, bool &told)
{
	if (debug_mode && asked > 1) {
		if (!told) SDL_Log("SdlGpuFrame: no multisampling in GPU debug mode, SDL refuses to sample a multisampled texture there");
		told = true;
		return 1;
	}
	return Sdl_Granted_Samples(asked, Sdl_Probe_Samples, const_cast<SdlSampleProbe *>(&probe));
}

#endif

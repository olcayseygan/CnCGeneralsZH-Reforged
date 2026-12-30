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

// The hazard cloud passes that draw into the scene, one pipeline a target format and sample count.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.
#pragma once
#include "SdlGpuFrame.h"
#include "SdlMultisample.h"
#include <SDL3/SDL.h>

enum SdlCloudPass { SDL_CLOUD_COMPOSITE, SDL_CLOUD_EMBERS, SDL_CLOUD_HEAT, SDL_CLOUD_PASSES };
struct SdlCloudDrawn { SDL_GPUTexture *Target; unsigned Samples, Format, Draws, Copy; }; // Copy: what the heat reads from
// for the tests: the Radeon draws a wrong sample count without complaint
inline SdlCloudDrawn SdlCloudLastDrawn[SDL_CLOUD_PASSES] = {};

struct SdlCloudPipelines {
    SdlSampledPipeline Sampled[3][4] = {};
    unsigned Formats[3][4] = {};

    static int Slot(unsigned format)
    {
        return format == SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT ? 2 : format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM ? 1 : 0;
    }
    SdlSampledPipeline &At(const SdlGpuFrame &frame, const SdlTarget &target)
    {
        return Sampled[Slot(SdlGpuFrame::Target_Colour_Format(target))][Sdl_Sample_Count(frame.Target_Samples(target))];
    }
    // info's colour target gives the blend; its format and the sample count are the target's
    bool Prepare(const SdlGpuFrame &frame, const SdlTarget &target, SDL_GPUGraphicsPipelineCreateInfo info)
    {
        SdlSampledPipeline &pipeline = At(frame, target);
        if (pipeline.Native) return true;
        SDL_GPUColorTargetDescription colour = info.target_info.color_target_descriptions[0];
        colour.format = static_cast<SDL_GPUTextureFormat>(SdlGpuFrame::Target_Colour_Format(target));
        info.target_info.color_target_descriptions = &colour;
        info.multisample_state.sample_count = Sdl_Sample_Count(frame.Target_Samples(target));
        pipeline = Sdl_Create_Sampled_Pipeline(frame.Device(), info);
        Formats[Slot(SdlGpuFrame::Target_Colour_Format(target))][Sdl_Sample_Count(frame.Target_Samples(target))] = colour.format;
        return pipeline.Native != nullptr;
    }
    // only after Prepare succeeded for this target
    SDL_GPUGraphicsPipeline *Use(SdlCloudPass pass, const SdlGpuFrame &frame, const SdlTarget &target)
    {
        const SdlSampledPipeline &pipeline = At(frame, target);
        SdlCloudLastDrawn[pass] = { target.Colour, pipeline.Samples,
            Formats[Slot(SdlGpuFrame::Target_Colour_Format(target))][Sdl_Sample_Count(frame.Target_Samples(target))],
            SdlCloudLastDrawn[pass].Draws + 1, 0 };
        return pipeline.Native;
    }
    void Release(SDL_GPUDevice *device)
    {
        for (auto &format : Sampled)
            for (SdlSampledPipeline &pipeline : format) {
                if (pipeline.Native) SDL_ReleaseGPUGraphicsPipeline(device, pipeline.Native);
                pipeline = {};
            }
    }
};

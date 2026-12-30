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

// SDL fixes a pass's store operation when it begins, so the resolve is a pass of its own, made on demand.

#include "SdlGpuFrame.h"
#include "SdlMultisample.h"
#include "sdl3shadercompile.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <stdio.h>

static const char SEED_PIXEL_HLSL[] =
	"Texture2D<float4> Picture : register(t0, space2);\n"
	"float4 main(float4 position : SV_Position) : SV_Target0 { return Picture.Load(int3(position.xy, 0)); }\n";

static const char SAMPLE_DEPTH_READ_HLSL[] =
	"Texture2DMS<float> SceneDepth : register(t0, space2);\n"
	"float main(float4 position : SV_Position) : SV_Target0 { return SceneDepth.Load(int2(position.xy), 0); }\n";
static const char SAMPLE_DEPTH_WRITE_HLSL[] =
	"Texture2DMS<float> SceneDepth : register(t0, space2);\n"
	"float main(float4 position : SV_Position) : SV_Depth { return SceneDepth.Load(int2(position.xy), 0); }\n";

unsigned int SdlGpuFrame::Target_Samples(const SdlTarget &target) const
{
	return Pair.Colour && target.Colour == Pair.Scene.Colour ? Pair.Samples : 1;
}

SdlPairTextures SdlGpuFrame::Pair_Textures() const
{
	return { Pair.Scene.Colour, Pair.Colour, Pair.Depth };
}

SdlGpuFrame::FailedPair SdlGpuFrame::Pair_Key(const ScenePair &pair, unsigned int colour_format, unsigned int depth_format)
{
	return { pair.Scene.Width, pair.Scene.Height, colour_format, depth_format, pair.Samples };
}

bool SdlGpuFrame::Pair_Failed_Before(const ScenePair &pair) const
{
	const FailedPair key = Pair_Key(pair, Target_Colour_Format(pair.Scene), Target_Depth_Format(pair.Scene));
	for (const FailedPair &failed : FailedPairs)
		if (failed.Width == key.Width && failed.Height == key.Height && failed.ColourFormat == key.ColourFormat
			&& failed.DepthFormat == key.DepthFormat && failed.Samples == key.Samples) return true;
	return false;
}

bool SdlGpuFrame::Create_Pair(ScenePair &pair)
{
	++ScenePairAttempts;
	SDL_GPUTextureCreateInfo info = {};
	info.type = SDL_GPU_TEXTURETYPE_2D;
	info.width = pair.Scene.Width;
	info.height = pair.Scene.Height;
	info.layer_count_or_depth = info.num_levels = 1;
	info.sample_count = Sdl_Sample_Count(pair.Samples);
	info.format = (SDL_GPUTextureFormat)Target_Colour_Format(pair.Scene);
	info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
	pair.Colour = SDL_CreateGPUTexture(GpuDevice, &info);
	info.format = (SDL_GPUTextureFormat)Target_Depth_Format(pair.Scene);
	info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
	if (FailSamplesForTest && pair.Samples >= FailSamplesForTest && (!FailBesidePairForTest || Pair.Colour))
		SDL_SetError("injected multisample allocation failure");
	else if (pair.Colour) pair.Depth = SDL_CreateGPUTexture(GpuDevice, &info);
	if (pair.Depth) return true;
	fprintf(stderr, "SdlGpuFrame: no %ux%u scene at %ux: %s\n", info.width, info.height, pair.Samples, SDL_GetError());
	Release_Pair(pair);
	return false;
}

bool SdlGpuFrame::Refuse_Submit(SDL_GPUCommandBuffer *commands)
{
	if (!FailSubmitForTest || --FailSubmitForTest) return false;
	SDL_CancelGPUCommandBuffer(commands);
	SDL_SetError("injected submit failure");
	return true;
}

bool SdlGpuFrame::Finish_Submit(bool submitted)
{
	if (submitted) Pair.Sent = Pair.Owed;
	else Pair.Owed = Pair.Sent;
	return submitted;
}

void SdlGpuFrame::Release_Pair(ScenePair &pair)
{
	if (pair.Colour) SDL_ReleaseGPUTexture(GpuDevice, pair.Colour);
	if (pair.Depth) SDL_ReleaseGPUTexture(GpuDevice, pair.Depth);
	pair.Colour = pair.Depth = NULL;
}

void SdlGpuFrame::Tell_Samples(unsigned int held, unsigned int asked)
{
	if (held == ToldSamples && asked == ToldAsked) return;
	ToldSamples = held;
	ToldAsked = asked;
	SDL_Log("SdlGpuFrame: scene multisampling %ux (asked %ux)", held, asked);
}

unsigned int SdlGpuFrame::Set_Multisampled_Scene(const SdlTarget &scene, unsigned int samples, bool *refused)
{
	const SdlTarget &old = Pair.Scene;
	const bool same = Pair.Colour && old.Colour == scene.Colour && old.Depth == scene.Depth && old.Width == scene.Width
		&& old.Height == scene.Height && Target_Colour_Format(old) == Target_Colour_Format(scene)
		&& Target_Depth_Format(old) == Target_Depth_Format(scene);
	if (same && samples == Pair.Asked) return Pair.Samples;
	unsigned int allowed = samples;
	if (!scene.Colour || !scene.Depth || !scene.Width || !scene.Height || !DepthSampleable) allowed = 1;
	else allowed = Grant_Samples(samples, Target_Colour_Format(scene), Target_Depth_Format(scene));

	ScenePair next;
	next.Scene = scene;
	next.Asked = samples;
	for (next.Samples = 8; next.Samples > 1; next.Samples /= 2) {
		if (next.Samples > allowed) continue;
		if (same && next.Samples == Pair.Samples) {
			Pair.Asked = samples;
			Tell_Samples(Pair.Samples, samples);
			return Pair.Samples;
		}
		if (Pair_Failed_Before(next)) continue;
		bool made = Create_Pair(next);
		if (!made && Pair.Colour) {
			// there may be room once the old pair is gone, and SDL frees a texture only after the GPU is done with it
			if (!Settle_Pair()) return Target_Samples(scene);
			Release_Pair(Pair);
			Pair = ScenePair();
			SDL_WaitForGPUIdle(GpuDevice);
			made = Create_Pair(next);
		}
		if (made) break;
		FailedPairs.push_back(Pair_Key(next, Target_Colour_Format(scene), Target_Depth_Format(scene)));
	}
	if (!next.Colour) {
		Clear_Multisampled_Scene();
		if (samples > 1) Tell_Samples(1, samples);
		if (refused) *refused = true;
		return 1;
	}

	// what is recorded was built for the old count
	if (Has_Pending_Work() && !Flush()) {
		Release_Pair(next);
		return Target_Samples(scene);
	}
	ScenePair before = Pair;
	SDL_GPUCommandBuffer *commands = SDL_AcquireGPUCommandBuffer(GpuDevice);
	const bool settled = commands && Settle_Scene_Colour(commands, Pair.Scene.Colour) && Settle_Scene_Depth(commands);
	Pair = next;
	bool ok = settled && Begin_Pair(commands);
	if (settled && !ok) FailedPairs.push_back(Pair_Key(next, Target_Colour_Format(scene), Target_Depth_Format(scene)));
	if (commands && !ok) SDL_CancelGPUCommandBuffer(commands);
	if (!ok || !(SerializeSubmits ? Submit(commands) : Submit_Flush(commands))) {
		Pair = before;
		Release_Pair(next);
		return Target_Samples(scene);
	}
	Release_Pair(before);
	Tell_Samples(Pair.Samples, samples);
	return Pair.Samples;
}

bool SdlGpuFrame::Settle_Pair()
{
	if (Has_Pending_Work() && !Flush()) return false;
	if (!Pair.Owed.Colour && !Pair.Owed.Depth) return true;
	SDL_GPUCommandBuffer *commands = SDL_AcquireGPUCommandBuffer(GpuDevice);
	if (!commands) return false;
	if (!Settle_Scene_Colour(commands, Pair.Scene.Colour) || !Settle_Scene_Depth(commands)) {
		SDL_CancelGPUCommandBuffer(commands);
		return Finish_Submit(false);
	}
	return SerializeSubmits ? Submit(commands) : Submit_Flush(commands);
}

void SdlGpuFrame::Clear_Multisampled_Scene()
{
	if (!Pair.Colour) return;
	if (!Settle_Pair()) fprintf(stderr, "SdlGpuFrame: the multisampled scene was not handed back: %s\n", SDL_GetError());
	Release_Pair(Pair);
	Pair = ScenePair();
	Tell_Samples(1, 1);
}

bool SdlGpuFrame::Begin_Pair(SDL_GPUCommandBuffer *commands)
{
	const int32_t whole[4] = { 0, 0, (int32_t)Pair.Scene.Width, (int32_t)Pair.Scene.Height };
	if (FailPairStartForTest) {
		SDL_SetError("injected multisample start failure");
		return false;
	}
	if (!Create_Sample_Depth_Pipelines() || !Seed_Scene_Colour(commands, whole)) return false;
	SdlTarget depth = { NULL, Pair.Depth, Pair.Scene.Width, Pair.Scene.Height, Target_Depth_Format(Pair.Scene) };
	SDL_GPURenderPass *pass = NULL;
	if (!Begin_Pass(commands, depth, false, true, true, 0, 1.0f, 0, &pass)) return false;
	SDL_EndGPURenderPass(pass);
	return true;
}

SDL_GPUGraphicsPipeline *SdlGpuFrame::Seed_Pipeline()
{
	const unsigned int format = Target_Colour_Format(Pair.Scene);
	for (const SeedPipelineEntry &entry : SeedPipelines)
		if (entry.ColourFormat == format && entry.Samples == Pair.Samples) return entry.Pipeline;
	if (!Create_Scene_Depth_Pipeline()) return NULL;
	if (!SeedPixel) {
		std::string log;
		std::vector<unsigned char> spirv;
		if (!SDL3_Compile_HLSL_To_SPIRV(SEED_PIXEL_HLSL, false, spirv, log)
			|| !(SeedPixel = SDL3_Create_Shader(GpuDevice, spirv, false, log))) {
			fprintf(stderr, "SdlGpuFrame: the scene copy's pixel program: %s\n", log.c_str());
			return NULL;
		}
	}
	SDL_GPUColorTargetDescription target = {};
	target.format = (SDL_GPUTextureFormat)format;
	SDL_GPUGraphicsPipelineCreateInfo info = {};
	info.vertex_shader = SceneDepthVertex;
	info.fragment_shader = SeedPixel;
	info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
	info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
	info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
	info.rasterizer_state.enable_depth_clip = true;
	info.multisample_state.sample_count = Sdl_Sample_Count(Pair.Samples);
	info.target_info.color_target_descriptions = &target;
	info.target_info.num_color_targets = 1;
	SDL_GPUGraphicsPipeline *pipeline = SDL_CreateGPUGraphicsPipeline(GpuDevice, &info);
	if (!pipeline) fprintf(stderr, "SdlGpuFrame: the scene copy's pipeline: %s\n", SDL_GetError());
	else SeedPipelines.push_back({ format, Pair.Samples, pipeline });
	return pipeline;
}

bool SdlGpuFrame::Seed_Scene_Colour(SDL_GPUCommandBuffer *commands, const int32_t rect[4])
{
	SDL_GPUGraphicsPipeline *pipeline = Seed_Pipeline();
	if (!pipeline) return false;
	SDL_GPUColorTargetInfo colour = {};
	colour.texture = Pair.Colour;
	colour.load_op = SDL_GPU_LOADOP_LOAD;
	colour.store_op = SDL_GPU_STOREOP_STORE;
	SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(commands, &colour, 1, NULL);
	if (!pass) return false;
	SDL_BindGPUGraphicsPipeline(pass, pipeline);
	const SDL_Rect scissor = { rect[0], rect[1], rect[2], rect[3] };
	SDL_SetGPUScissor(pass, &scissor);
	const SDL_GPUTextureSamplerBinding binding = { Pair.Scene.Colour, SceneDepthSampler };
	SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1);
	SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
	SDL_EndGPURenderPass(pass);
	return true;
}

bool SdlGpuFrame::Resolve_Scene_Colour(SDL_GPUCommandBuffer *commands)
{
	const SDL_GPUColorTargetInfo colour = Sdl_Resolve_Attachment(Pair_Textures());
	SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(commands, &colour, 1, NULL);
	if (!pass) return false;
	SDL_EndGPURenderPass(pass);
	Pair.Owed.Colour = false;
	++SceneResolves;
	return true;
}

bool SdlGpuFrame::Settle_Scene_Colour(SDL_GPUCommandBuffer *commands, const SDL_GPUTexture *read)
{
	return !Pair.Owed.Colour || read != Pair.Scene.Colour || Resolve_Scene_Colour(commands);
}

bool SdlGpuFrame::Reads_Scene_Colour(const Command &command) const
{
	const SDL_GPUTexture *scene = Pair.Scene.Colour;
	if (!Pair.Colour) return false;
	if (command.IsBlit) return command.BlitSource == scene;
	if (!command.IsDraw) return false;
	const SdlRecordedDraw &draw = Draws[command.Draw];
	return std::find(draw.Textures, draw.Textures + draw.SamplerCount, scene) != draw.Textures + draw.SamplerCount
		|| std::find(draw.VertexTextures, draw.VertexTextures + draw.VertexSamplerCount, scene) != draw.VertexTextures + draw.VertexSamplerCount;
}

bool SdlGpuFrame::Create_Sample_Depth_Pipelines()
{
	const unsigned int format = Target_Depth_Format(Pair.Scene);
	if (SampleDepthReadPipeline && SampleDepthWritePipeline && SampleDepthWriteFormat == format) return true;
	if (!Create_Scene_Depth_Pipeline()) return false;
	const auto program = [this](const char *source, SDL_GPUShader *&shader) {
		std::string log;
		std::vector<unsigned char> spirv;
		if (shader || (SDL3_Compile_HLSL_To_SPIRV(source, false, spirv, log)
			&& (shader = SDL3_Create_Shader(GpuDevice, spirv, false, log)))) return true;
		fprintf(stderr, "SdlGpuFrame: the multisampled depth's program: %s\n", log.c_str());
		return false;
	};
	if (!program(SAMPLE_DEPTH_READ_HLSL, SampleDepthRead) || !program(SAMPLE_DEPTH_WRITE_HLSL, SampleDepthWrite)) return false;
	SDL_GPUGraphicsPipelineCreateInfo info = {};
	info.vertex_shader = SceneDepthVertex;
	info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
	info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
	info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
	info.rasterizer_state.enable_depth_clip = true;
	if (!SampleDepthReadPipeline) {
		SDL_GPUColorTargetDescription target = {};
		target.format = SDL_GPU_TEXTUREFORMAT_R32_FLOAT;
		info.fragment_shader = SampleDepthRead;
		info.target_info.color_target_descriptions = &target;
		info.target_info.num_color_targets = 1;
		SampleDepthReadPipeline = SDL_CreateGPUGraphicsPipeline(GpuDevice, &info);
		info.target_info.color_target_descriptions = NULL;
		info.target_info.num_color_targets = 0;
	}
	if (SampleDepthWritePipeline && SampleDepthWriteFormat != format) {
		SDL_ReleaseGPUGraphicsPipeline(GpuDevice, SampleDepthWritePipeline);
		SampleDepthWritePipeline = NULL;
	}
	if (!SampleDepthWritePipeline) {
		info.fragment_shader = SampleDepthWrite;
		info.depth_stencil_state.enable_depth_test = true; // Vulkan writes no depth without the test
		info.depth_stencil_state.enable_depth_write = true;
		info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_ALWAYS;
		info.target_info.has_depth_stencil_target = true;
		info.target_info.depth_stencil_format = (SDL_GPUTextureFormat)format;
		SampleDepthWritePipeline = SDL_CreateGPUGraphicsPipeline(GpuDevice, &info);
		SampleDepthWriteFormat = format;
	}
	if (SampleDepthReadPipeline && SampleDepthWritePipeline) return true;
	fprintf(stderr, "SdlGpuFrame: the multisampled depth's pipelines: %s\n", SDL_GetError());
	return false;
}

bool SdlGpuFrame::Settle_Scene_Depth(SDL_GPUCommandBuffer *commands)
{
	// a pair only cleared holds nothing: the ordinary depth may have been drawn into meanwhile
	if (!Pair.Owed.Depth || !Pair.Owed.Drawn) return true;
	const SdlPassAttachments with = Sdl_Pass_Attachments({ NULL, Pair.Scene.Depth }, Pair_Textures(), {},
		Sdl_Has_Stencil(Target_Depth_Format(Pair.Scene)));
	SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(commands, NULL, 0, &with.Depth);
	if (!pass) return false;
	SDL_BindGPUGraphicsPipeline(pass, SampleDepthWritePipeline);
	const SDL_GPUTextureSamplerBinding binding = { Pair.Depth, SceneDepthSampler };
	SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1);
	SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
	SDL_EndGPURenderPass(pass);
	Pair.Owed.Depth = Pair.Owed.Drawn = false;
	return true;
}

void SdlGpuFrame::Write_Back_Scene_Depth()
{
	if (!Pair.Colour) return;
	Command command = {};
	command.IsDepthWriteBack = true;
	Commands.push_back(command);
}

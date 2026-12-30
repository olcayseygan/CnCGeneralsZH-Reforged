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

#include "SdlPostSunShafts.h"
#include "SdlMultisample.h"
#include "SdlPostShader.h"
#include "sdl3shadercompile.h"
#include <SDL3/SDL.h>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {
const unsigned HALF_FORMAT = SDL_GPU_TEXTUREFORMAT_R32G32_FLOAT;
int composite_slot(unsigned format)
{
    if(format==SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM)return 0;
    if(format==SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM)return 1;
    return format==SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT?2:-1;
}
}

struct SdlPostSunShafts::Impl
{
    enum Pass {March,Blur,Composite,Count};
    struct Program {SDL_GPUShader *Shader=nullptr;SdlSampledPipeline Pipelines[3][4]={};unsigned Samplers=0,Uniforms=0;} Programs[Count];
    SdlGpuFrame *Owner=nullptr;
    SDL_GPUDevice *Device=nullptr;
    SDL_GPUShader *Vertex=nullptr;
    SDL_GPUSampler *Clamp=nullptr,*Point=nullptr;
    SDL_GPUTexture *White=nullptr,*Black=nullptr,*Half[2]={};
    unsigned HalfWidth=0,HalfHeight=0;
    SdlSceneCaptureRequest Applied;
    bool Done=false;
    unsigned CompositeSamples=0;
    std::string LastError;

    bool fail(const std::string &why)
    {
        const std::string text="native SDL sun shafts: "+why;
        if(text!=LastError)std::fprintf(stderr,"%s\n",text.c_str());
        LastError=text;return false;
    }
    bool program(Pass pass,unsigned format,unsigned slot,unsigned samples=1)
    {
        std::string source,error;std::vector<unsigned char> spirv;
        if(!Vertex && (!Sdl_Post_Vertex_Source(source) || !SDL3_Compile_HLSL_To_SPIRV(source,true,spirv,error)
            || !(Vertex=SDL3_Create_Shader(Device,spirv,true,error))))return fail("vertex program: "+error);
        SDL_GPUSampler **samplers[]={&Clamp,&Point};
        for(unsigned i=0;i<2;++i) {
            if(*samplers[i])continue;
            SDL_GPUSamplerCreateInfo info={};info.min_filter=info.mag_filter=i?SDL_GPU_FILTER_NEAREST:SDL_GPU_FILTER_LINEAR;
            info.mipmap_mode=SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
            info.address_mode_u=info.address_mode_v=info.address_mode_w=SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
            if(!(*samplers[i]=SDL_CreateGPUSampler(Device,&info)))return fail(SDL_GetError());
        }
        Program &p=Programs[pass];
        if(!p.Shader) {
            const PostShaderProgram ids[]={POST_SHADER_SUN_SHAFTS,POST_SHADER_SUN_SHAFTS_BLUR,POST_SHADER_SUN_SHAFTS_COMPOSITE};
            if(!Sdl_Post_Pixel_Source(ids[pass],source) || !SDL3_Compile_HLSL_To_SPIRV(source,false,spirv,error)
                || !(p.Shader=SDL3_Create_Shader(Device,spirv,false,error)))return fail("pixel program: "+error);
            SDL3_Shader_Slots(spirv,false,p.Samplers,p.Uniforms);
            if(p.Samplers>5 || p.Uniforms>2)return fail("program exceeds explicit sampler/constant bindings");
        }
        SdlSampledPipeline &pipeline=p.Pipelines[slot][Sdl_Sample_Count(samples)];
        if(!pipeline.Native) {
            SDL_GPUColorTargetDescription target={};target.format=SDL_GPUTextureFormat(format);
            if(pass==Composite) {
                target.blend_state.enable_color_write_mask=true;
                target.blend_state.color_write_mask=SDL_GPU_COLORCOMPONENT_R|SDL_GPU_COLORCOMPONENT_G|SDL_GPU_COLORCOMPONENT_B;
                target.blend_state.enable_blend=true;
                target.blend_state.src_color_blendfactor=target.blend_state.src_alpha_blendfactor=SDL_GPU_BLENDFACTOR_ONE;
                target.blend_state.dst_color_blendfactor=target.blend_state.dst_alpha_blendfactor=SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
                target.blend_state.color_blend_op=target.blend_state.alpha_blend_op=SDL_GPU_BLENDOP_ADD;
            }
            SDL_GPUGraphicsPipelineCreateInfo info={};info.vertex_shader=Vertex;info.fragment_shader=p.Shader;
            info.primitive_type=SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;info.rasterizer_state.fill_mode=SDL_GPU_FILLMODE_FILL;
            info.rasterizer_state.cull_mode=SDL_GPU_CULLMODE_NONE;info.rasterizer_state.enable_depth_clip=true;
            info.multisample_state.sample_count=Sdl_Sample_Count(samples);
            info.target_info.color_target_descriptions=&target;info.target_info.num_color_targets=1;
            pipeline=Sdl_Create_Sampled_Pipeline(Device,info);
            if(!pipeline.Native)return fail(std::string("pipeline: ")+SDL_GetError());
        }
        return true;
    }
    bool fallback(SDL_GPUTexture *&texture,bool white)
    {
        if(texture)return true;
        SDL_GPUTextureCreateInfo info={};info.type=SDL_GPU_TEXTURETYPE_2D;info.format=SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        info.usage=SDL_GPU_TEXTUREUSAGE_SAMPLER;info.width=info.height=info.layer_count_or_depth=info.num_levels=1;
        uint32_t offset=0;uint8_t *bytes=Owner->Upload_Space(4,offset);
        if(!bytes)return fail("fallback upload allocation failed");
        texture=SDL_CreateGPUTexture(Device,&info);if(!texture)return fail(std::string("fallback texture: ")+SDL_GetError());
        std::memset(bytes,white?255:0,4);Owner->Queue_Texture_Upload(texture,0,1,1,offset);return true;
    }
    bool images(unsigned width,unsigned height)
    {
        if(Half[0] && Half[1] && HalfWidth==width && HalfHeight==height)return true;
        for(auto *&texture:Half) {
            if(texture)Owner->Release_After_Batch(texture,nullptr);
            SDL_GPUTextureCreateInfo info={};info.type=SDL_GPU_TEXTURETYPE_2D;info.format=SDL_GPUTextureFormat(HALF_FORMAT);
            info.usage=SDL_GPU_TEXTUREUSAGE_SAMPLER|SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
            info.width=width;info.height=height;info.layer_count_or_depth=info.num_levels=1;
            if(!(texture=SDL_CreateGPUTexture(Device,&info)))return fail(std::string("half size target: ")+SDL_GetError());
        }
        HalfWidth=width;HalfHeight=height;return true;
    }
    bool draw(Pass pass,unsigned slot,const SdlTarget &destination,SDL_GPUTexture *source,SDL_GPUTexture *depth,
        const SDL_GPUTexture *shroud,const SdlPostSunShaftMaps &maps,const SunShafts::Constants &constants)
    {
        const Program &p=Programs[pass];SdlRecordedDraw draw={};
        const SdlSampledPipeline &pipeline=p.Pipelines[slot][Sdl_Sample_Count(Owner->Target_Samples(destination))];
        draw.Pipeline=pipeline.Native;
        draw.Count=3;draw.Viewport[2]=float(destination.Width);draw.Viewport[3]=float(destination.Height);draw.Viewport[5]=1;
        draw.Scissor[2]=int(destination.Width);draw.Scissor[3]=int(destination.Height);draw.SamplerCount=p.Samplers;
        draw.Textures[0]=source?source:Black;draw.Textures[1]=depth;
        draw.Textures[2]=shroud?const_cast<SDL_GPUTexture *>(shroud):White;
        draw.Textures[3]=maps.Sun;draw.Textures[4]=maps.Heights?maps.Heights:Black;
        for(unsigned i=0;i<p.Samplers;++i)draw.Samplers[i]=i==3?Point:Clamp;
        const SdlNativeUniformBlock blocks[]={{1,0,&constants,sizeof(constants)},{1,1,&constants,sizeof(constants)}};
        if(!Owner->Record_Native_Draw(destination,draw,blocks,p.Uniforms))return fail("native draw refused");
        if(pass==Composite)CompositeSamples=pipeline.Samples;
        return true;
    }
};

SdlPostSunShafts::SdlPostSunShafts():State(new Impl){}
unsigned SdlPostSunShafts::Composite_Samples() const { return State->CompositeSamples; }
SdlPostSunShafts::~SdlPostSunShafts()
{
    if(State->Owner && !Release(*State->Owner))std::fprintf(stderr,"native SDL sun shafts: queued resources retained until device teardown\n");
    delete State;
}
bool SdlPostSunShafts::Apply(SdlGpuFrame &frame,const SdlTarget &scene,const SdlPostSceneInputs &inputs,
    const SunShafts::Settings &settings,const SdlPostSunShaftMaps &maps)
{
    Impl &s=*State;
    if(!(settings.Strength>0) || !maps.Sun)return false;
    if(s.Owner && s.Owner!=&frame)return s.fail("Release old frame owner before rebinding");
    if(s.Done && s.Applied.Same_Identity(inputs.Capture))return false;
    const unsigned format=SdlGpuFrame::Target_Colour_Format(scene);
    const int slot=composite_slot(format);
    if(slot<0)return s.fail("unsupported scene colour format");
    if(!scene.Colour || inputs.Capture.Phase!=SdlSceneCapturePhase::BeforeTransparent || inputs.Capture.Source.Colour!=scene.Colour)
        return s.fail("requires the BeforeTransparent capture of this scene");
    if(!inputs.SampledDepth || inputs.SampledDepth==scene.Colour || inputs.DepthFormat!=SDL_GPU_TEXTUREFORMAT_R32_FLOAT
        || inputs.DepthWidth!=scene.Width || inputs.DepthHeight!=scene.Height || inputs.ActualSamples!=1)
        return s.fail("requires independent matching R32 depth");
    if(maps.Sun==scene.Colour || maps.Heights==scene.Colour || inputs.Shroud==scene.Colour)
        return s.fail("map aliases the scene");
    s.Owner=&frame;s.Device=frame.Device();
    const unsigned w=(scene.Width+1)/2,h=(scene.Height+1)/2;
    if(!s.program(Impl::March,HALF_FORMAT,0) || !s.program(Impl::Blur,HALF_FORMAT,0) || !s.program(Impl::Composite,format,slot,frame.Target_Samples(scene))
        || !s.fallback(s.White,true) || !s.fallback(s.Black,false) || !s.images(w,h))return false;

    SunShafts::Frame producer={};
    producer.WorldFromClip=inputs.WorldFromClip;producer.SunFromWorld=maps.SunFromWorld;
    producer.Bias=maps.Bias;producer.ShadowStrength=maps.ShadowStrength;
    producer.ProjectionX=inputs.ProjectionScale[0];producer.ProjectionY=inputs.ProjectionScale[1];
    producer.HeightsMapping=maps.Heights?maps.HeightsMapping:nullptr;
    SunShafts::Constants constants;
    SunShafts::Fill(settings,producer,constants);
    constants.HazeSun[2]=inputs.Shroud?1.0f:0.0f;
    std::memcpy(constants.HazeShroudRect,inputs.ShroudRect,sizeof(constants.HazeShroudRect));
    auto size=[&constants](unsigned width,unsigned height) {
        constants.TexelSize[0]=1.0f/width;constants.TexelSize[1]=1.0f/height;
        constants.TexelSize[2]=float(width);constants.TexelSize[3]=float(height);
    };
    const SdlTarget first={s.Half[0],nullptr,w,h,0,HALF_FORMAT},second={s.Half[1],nullptr,w,h,0,HALF_FORMAT};
    const SdlTarget destination={scene.Colour,nullptr,scene.Width,scene.Height,0,format};
    size(scene.Width,scene.Height);
    if(!s.draw(Impl::March,0,first,nullptr,inputs.SampledDepth,inputs.Shroud,maps,constants))return false;
    size(w,h);
    constants.BlurDirection[0]=1;
    if(!s.draw(Impl::Blur,0,second,s.Half[0],inputs.SampledDepth,inputs.Shroud,maps,constants))return false;
    constants.BlurDirection[0]=0;constants.BlurDirection[1]=1;
    if(!s.draw(Impl::Blur,0,first,s.Half[1],inputs.SampledDepth,inputs.Shroud,maps,constants))return false;
    constants.BlurDirection[1]=0;
    if(!s.draw(Impl::Composite,slot,destination,s.Half[0],inputs.SampledDepth,inputs.Shroud,maps,constants))return false;
    s.Applied=inputs.Capture;s.Done=true;s.LastError.clear();return true;
}
void SdlPostSunShafts::Abandon()
{
    State->Done=false;State->Applied={};
}
bool SdlPostSunShafts::Release(SdlGpuFrame &frame)
{
    Impl &s=*State;if(!s.Owner)return true;
    if(s.Owner!=&frame || (frame.Has_Pending_Work() && !frame.Flush()))return s.fail("release requires owner and submitted batch");
    for(auto &p:s.Programs){for(auto &format:p.Pipelines)for(auto &pipeline:format)if(pipeline.Native)SDL_ReleaseGPUGraphicsPipeline(s.Device,pipeline.Native);if(p.Shader)SDL_ReleaseGPUShader(s.Device,p.Shader);p={};}
    if(s.Vertex)SDL_ReleaseGPUShader(s.Device,s.Vertex);
    if(s.Clamp)SDL_ReleaseGPUSampler(s.Device,s.Clamp);
    if(s.Point)SDL_ReleaseGPUSampler(s.Device,s.Point);
    for(auto *texture:{s.White,s.Black,s.Half[0],s.Half[1]})if(texture)SDL_ReleaseGPUTexture(s.Device,texture);
    s.Vertex=nullptr;s.Clamp=s.Point=nullptr;s.White=s.Black=s.Half[0]=s.Half[1]=nullptr;s.Owner=nullptr;s.Device=nullptr;Abandon();return true;
}
const std::string &SdlPostSunShafts::Error()const{return State->LastError;}

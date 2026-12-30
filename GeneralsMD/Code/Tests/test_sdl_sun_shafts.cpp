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

// The sun shafts' native module, on the scene and numbers of test_dx11post's sun shaft test.
#include "SdlPostSunShafts.h"
#include "SdlPostShader.h"
#include "sdl3shadercompile.h"
#include <SDL3/SDL.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

static unsigned checks=0,failures=0;
#define CHECK(x) do {++checks;if(!(x)){++failures;std::printf("FAIL %u: %s\n",__LINE__,#x);}} while(0)

static void cpu()
{
    for(auto id:{POST_SHADER_SUN_SHAFTS,POST_SHADER_SUN_SHAFTS_BLUR,POST_SHADER_SUN_SHAFTS_COMPOSITE}) {
        std::string source,error,msl;std::vector<unsigned char> spirv;
        CHECK(Sdl_Post_Pixel_Source(id,source));
        CHECK(SDL3_Compile_HLSL_To_SPIRV(source,false,spirv,error));
        unsigned samplers=0,uniforms=0;SDL3_Shader_Slots(spirv,false,samplers,uniforms);
        CHECK(samplers==5);CHECK(uniforms==2);
        CHECK(SDL3_Translate_SPIRV_To_MSL(spirv,false,msl,error));CHECK(!msl.empty());
    }
}

static const unsigned SIZE=64;
static const int GREY=128;
static const uint8_t ALPHA=96;

static SDL_GPUTexture *texture(SdlGpuFrame &frame,unsigned w,unsigned h,SDL_GPUTextureFormat format)
{
    SDL_GPUTextureCreateInfo i={};i.type=SDL_GPU_TEXTURETYPE_2D;i.format=format;i.usage=SDL_GPU_TEXTUREUSAGE_SAMPLER|SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    i.width=w;i.height=h;i.layer_count_or_depth=i.num_levels=1;
    auto *result=SDL_CreateGPUTexture(frame.Device(),&i);CHECK(result);return result;
}
static void upload(SdlGpuFrame &frame,SDL_GPUTexture *target,unsigned w,unsigned h,const void *data,unsigned size)
{
    uint32_t offset=0;auto *bytes=frame.Upload_Space(size,offset);CHECK(bytes);
    if(bytes){std::memcpy(bytes,data,size);frame.Queue_Texture_Upload(target,0,w,h,offset);}
}
static uint16_t half(float value)
{
    uint32_t bits;std::memcpy(&bits,&value,4);return uint16_t(((int(bits>>23&255)-127+15)<<10)|(((bits&0x7fffff)+0x1000)>>13));
}
static float from_half(uint16_t bits)
{
    const int exponent=bits>>10&31;const float part=float(bits&1023)/1024.0f;
    return exponent?std::ldexp(1.0f+part,exponent-15):std::ldexp(part,-14);
}
static std::vector<uint8_t> read(SdlGpuFrame &frame,const SdlTarget &target)
{
    std::vector<uint8_t> result;
    if(target.ColourFormat!=SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT) {
        CHECK(frame.Read_Back(target.Colour,target.Width,target.Height,result));return result;
    }
    CHECK(frame.Flush());const unsigned size=target.Width*target.Height*8;
    SDL_GPUTransferBufferCreateInfo info={};info.usage=SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;info.size=size;
    auto *transfer=SDL_CreateGPUTransferBuffer(frame.Device(),&info);CHECK(transfer);
    auto *commands=SDL_AcquireGPUCommandBuffer(frame.Device());CHECK(commands);if(!transfer||!commands)return result;
    auto *copy=SDL_BeginGPUCopyPass(commands);CHECK(copy);
    SDL_GPUTextureRegion source={};source.texture=target.Colour;source.w=target.Width;source.h=target.Height;source.d=1;
    SDL_GPUTextureTransferInfo destination={};destination.transfer_buffer=transfer;destination.pixels_per_row=target.Width;destination.rows_per_layer=target.Height;
    SDL_DownloadFromGPUTexture(copy,&source,&destination);SDL_EndGPUCopyPass(copy);
    auto *fence=SDL_SubmitGPUCommandBufferAndAcquireFence(commands);CHECK(fence);
    if(fence){CHECK(SDL_WaitForGPUFences(frame.Device(),true,&fence,1));auto *mapped=SDL_MapGPUTransferBuffer(frame.Device(),transfer,false);CHECK(mapped);
        if(mapped){result.resize(size);std::memcpy(result.data(),mapped,size);SDL_UnmapGPUTransferBuffer(frame.Device(),transfer);}SDL_ReleaseGPUFence(frame.Device(),fence);}
    SDL_ReleaseGPUTransferBuffer(frame.Device(),transfer);return result;
}

struct Run
{
    bool Drew=false;
    int Row[SIZE]={},Column[SIZE]={};
    unsigned Changed=0,RoughX=0,RoughY=0;
    std::vector<uint8_t> Before,After;
};
struct Fixture
{
    SdlGpuFrame *Frame=nullptr;
    SdlPostSunShafts Module;
    SdlTarget Scene={};
    unsigned Width=SIZE,Height=SIZE;
    SdlPostSceneInputs Inputs;
    uint64_t Number=0;
    unsigned Samples=1,Held=1;

    void fill()
    {
        if(Scene.ColourFormat==SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT) {
            std::vector<uint16_t> pixels(Width*Height*4,half(GREY/255.0f));
            for(size_t i=3;i<pixels.size();i+=4)pixels[i]=half(ALPHA/255.0f);
            upload(*Frame,Scene.Colour,Width,Height,pixels.data(),unsigned(pixels.size()*2));
        } else {
            std::vector<uint8_t> pixels(Width*Height*4,GREY);
            for(size_t i=3;i<pixels.size();i+=4)pixels[i]=ALPHA;
            upload(*Frame,Scene.Colour,Width,Height,pixels.data(),unsigned(pixels.size()));
        }
    }
    // green, whichever the channel order
    int level(const std::vector<uint8_t> &pixels,unsigned x,unsigned y) const
    {
        const size_t at=size_t(y)*Width+x;
        if(Scene.ColourFormat!=SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT)return at*4+1<pixels.size()?pixels[at*4+1]:999;
        if(at*8+3>=pixels.size())return 999;
        uint16_t bits;std::memcpy(&bits,pixels.data()+at*8+2,2);return int(std::lround(from_half(bits)*255.0f));
    }
    bool apply(const SunShafts::Settings &settings,const SdlPostSunShaftMaps &maps)
    {
        return Module.Apply(*Frame,Scene,Inputs,settings,maps);
    }
    void begin(SDL_GPUTexture *depth,const float camera[16],SDL_GPUTexture *shroud)
    {
        Frame->Clear_Multisampled_Scene();
        fill();
        if(Samples>1) {CHECK(Frame->Flush());Held=Frame->Set_Multisampled_Scene(Scene,Samples);CHECK(Held>1);}
        Inputs=SdlPostSceneInputs();
        Inputs.Capture.Source=Scene;Inputs.Capture.Frame=++Number;Inputs.Capture.Generation=1;
        Inputs.Capture.Phase=SdlSceneCapturePhase::BeforeTransparent;Inputs.Capture.Depth=true;
        Inputs.SampledDepth=depth;Inputs.DepthWidth=Width;Inputs.DepthHeight=Height;Inputs.DepthFormat=SDL_GPU_TEXTUREFORMAT_R32_FLOAT;
        Inputs.Shroud=shroud;
        std::memcpy(Inputs.WorldFromClip,camera,sizeof(Inputs.WorldFromClip));
        Inputs.ProjectionScale[0]=Inputs.ProjectionScale[1]=1.0f/40.0f;
        const float rect[4]={-40.0f,-40.0f,1.0f/80.0f,1.0f/80.0f};
        std::memcpy(Inputs.ShroudRect,rect,sizeof(rect));
    }
    Run run(SDL_GPUTexture *depth,const float camera[16],const SdlPostSunShaftMaps &maps,const SunShafts::Settings &settings,SDL_GPUTexture *shroud=nullptr)
    {
        Run result;
        begin(depth,camera,shroud);
        result.Before=read(*Frame,Scene);
        result.Drew=apply(settings,maps);
        result.After=read(*Frame,Scene);
        for(unsigned x=0;x<Width;++x)result.Row[x]=level(result.After,x,Height/2);
        for(unsigned y=0;y<Height;++y)result.Column[y]=level(result.After,Width/2,y);
        for(unsigned y=0;y<Height;++y)for(unsigned x=0;x<Width;++x)if(level(result.After,x,y)!=level(result.Before,x,y))++result.Changed;
        // the march's dithered start, over lit ground: what the two blur passes have to smooth
        for(unsigned y=8;y<Height-8;++y)for(unsigned x=4;x<Width/2-8;++x) {
            const int here=level(result.After,x,y);
            result.RoughX+=unsigned(std::abs(level(result.After,x+1,y)-here));
            result.RoughY+=unsigned(std::abs(level(result.After,x,y+1)-here));
        }
        return result;
    }
};

static bool alpha_kept(const Run &run,bool hdr=false)
{
    const size_t step=hdr?8:4,at=hdr?6:3,bytes=hdr?2:1;
    if(run.After.size()!=run.Before.size() || run.After.empty())return false;
    for(size_t i=at;i<run.After.size();i+=step)if(std::memcmp(run.After.data()+i,run.Before.data()+i,bytes))return false;
    return true;
}

// every pixel whose single-sample neighbourhood is flat, within 1
static bool interior_same(const std::vector<uint8_t> &one,const std::vector<uint8_t> &many,unsigned w,unsigned h)
{
    if(one.size()!=size_t(w)*h*4 || many.size()!=one.size())return false;
    unsigned tested=0,wrong=0;
    for(unsigned y=1;y+1<h;++y)for(unsigned x=1;x+1<w;++x) {
        const size_t at=(size_t(y)*w+x)*4;bool flat=true;
        for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx)if(std::memcmp(&one[at],&one[(size_t(int(y)+dy)*w+x+dx)*4],4))flat=false;
        if(!flat)continue;
        ++tested;for(unsigned c=0;c<4;++c)if(std::abs(int(one[at+c])-int(many[at+c]))>1){++wrong;break;}
    }
    return tested>w*h/4 && !wrong;
}
static int gpu()
{
    if(!SDL_Init(SDL_INIT_VIDEO)){std::printf("SKIP SDL: %s\n",SDL_GetError());return 77;}
    std::string error;auto *frame=SdlGpuFrame::Create(nullptr,SIZE,SIZE,error);
    if(!frame){std::printf("SKIP GPU: %s\n",error.c_str());SDL_Quit();return 77;}
    const auto props=SDL_GetGPUDeviceProperties(frame->Device());std::printf("GPU: %s; driver %s\n",SDL_GetStringProperty(props,SDL_PROP_GPU_DEVICE_NAME_STRING,"unknown"),SDL_GetGPUDeviceDriver(frame->Device()));
    {
        Fixture fixture;fixture.Frame=frame;
        std::vector<SDL_GPUTexture *> owned;
        auto floats=[&](const std::vector<float> &values) {
            auto *result=texture(*frame,SIZE,SIZE,SDL_GPU_TEXTUREFORMAT_R32_FLOAT);owned.push_back(result);
            upload(*frame,result,SIZE,SIZE,values.data(),unsigned(values.size()*sizeof(float)));return result;
        };
        // shade across the sun's bearing for 10 <= |y| <= 30, and a caster over world x 0 to 60
        const float CASTER=0.25f,TALL_CASTER=0.1f;
        std::vector<float> flat_depth(SIZE*SIZE,0.5f),lit(SIZE*SIZE,1.0f),dark(SIZE*SIZE),gap(SIZE*SIZE),both(SIZE*SIZE),tilted_map(SIZE*SIZE),side(SIZE*SIZE),across_map(SIZE*SIZE),strip(SIZE*SIZE);
        for(unsigned y=0;y<SIZE;++y)for(unsigned x=0;x<SIZE;++x) {
            const float across=std::fabs((31.5f-float(y))/0.8f);
            const float clip=(float(x)+0.5f)/float(SIZE)*2.0f-1.0f;
            const bool shade=across>=10.0f && across<=30.0f;
            const bool caster=clip*100.0f>=0.0f && clip*100.0f<=60.0f;
            const unsigned at=y*SIZE+x;
            dark[at]=caster?CASTER:1.0f;
            gap[at]=shade?TALL_CASTER:1.0f;
            both[at]=shade?TALL_CASTER:caster?CASTER:1.0f;
            tilted_map[at]=clip*300.0f>=60.0f?CASTER:1.0f;
            side[at]=(31.5f-float(y))/0.8f<=-10.0f?TALL_CASTER:1.0f;
            const float along=std::fabs((31.5f-float(x))/0.8f);
            across_map[at]=along>=10.0f && along<=30.0f?TALL_CASTER:1.0f;
            // thinner than a six sample tap's stride, and only a twelve sample tap lands in it
            strip[at]=across>=27.0f && across<=33.0f?TALL_CASTER:1.0f;
        }
        auto *depth=floats(flat_depth);
        auto *lit_map=floats(lit),*dark_map=floats(dark),*gap_map=floats(gap),*both_map=floats(both),*slanted_map=floats(tilted_map);
        auto *side_map=floats(side),*turned_map=floats(across_map),*strip_map=floats(strip);
        uint8_t shroud_edge[8*4];
        for(unsigned x=0;x<8;++x) {
            std::memset(shroud_edge+x*4,x<4?0:255,3);shroud_edge[x*4+3]=255;
        }
        auto *edged=texture(*frame,8,1,SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM);owned.push_back(edged);
        upload(*frame,edged,8,1,shroud_edge,sizeof(shroud_edge));
        auto *black=texture(*frame,1,1,SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM);owned.push_back(black);
        const uint32_t opaque_black=0xff000000;upload(*frame,black,1,1,&opaque_black,4);
        const std::vector<uint8_t> ground_bytes(SIZE*SIZE,0),high_bytes(SIZE*SIZE,255);
        auto *ground=texture(*frame,SIZE,SIZE,SDL_GPU_TEXTUREFORMAT_R8_UNORM);owned.push_back(ground);upload(*frame,ground,SIZE,SIZE,ground_bytes.data(),SIZE*SIZE);
        auto *high=texture(*frame,SIZE,SIZE,SDL_GPU_TEXTUREFORMAT_R8_UNORM);owned.push_back(high);upload(*frame,high,SIZE,SIZE,high_bytes.data(),SIZE*SIZE);
        auto *scene8=texture(*frame,SIZE,SIZE,SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM);owned.push_back(scene8);
        auto *scene16=texture(*frame,SIZE,SIZE,SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT);owned.push_back(scene16);
        fixture.Scene={scene8,nullptr,SIZE,SIZE,0,SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM};

        const float level[16]={40,0,0,0, 0,40,0,0, 0,0,-200,0, 0,0,100,1};
        const float tilted[16]={40,0,0,0, 0,40,0,0, -400,0,-200,0, 200,0,100,1};
        const float sun_level[16]={1.0f/100,0,0,0, 0,1.0f/40,0,0, 1.0f/100,0,-1.0f/200,0, 0,0,0.5f,1};
        const float sun_across[16]={1.0f/40,0,0,0, 0,1.0f/40,0,0, 0,0,-1.0f/200,0, 0,0,0.5f,1};
        const float sun_tilted[16]={1.0f/300,0,0,0, 0,1.0f/40,0,0, 2.0f/300,0,-1.0f/200,0, 0,0,0.5f,1};
        auto maps=[](SDL_GPUTexture *sun,const float matrix[16],SDL_GPUTexture *heights=nullptr,float step=0.25f) {
            SdlPostSunShaftMaps result;result.Sun=sun;result.Heights=heights;
            std::memcpy(result.SunFromWorld,matrix,sizeof(result.SunFromWorld));
            result.Bias=0.001f;result.ShadowStrength=1.0f;
            result.HeightsMapping[0]=0.8f;result.HeightsMapping[1]=32.0f;result.HeightsMapping[2]=step;
            return result;
        };

        SunShafts::Settings shafts={};
        shafts.Colour[0]=shafts.Colour[1]=shafts.Colour[2]=1.0f;
        shafts.Strength=1.0f;shafts.Top=50.0f;shafts.Falloff=60.0f;shafts.Samples=12.0f;shafts.Scale=1.0f/25.0f;
        shafts.Dark=0.25f;shafts.Radius=60.0f;shafts.Side=0.3f;shafts.StreakLength=100.0f;shafts.Slack=8.0f;
        shafts.DarkCap=0.35f;shafts.ShadedMost=1.0f;shafts.NormalOffset=2.0f;shafts.TowardSun[0]=1.0f;
        shafts.ShallowTop=0.6f;shafts.ShallowSpan=0.3f;
        SunShafts::Settings band=shafts;band.Dark=0.0f;band.Band=0.12f;
        SunShafts::Settings strong=band;strong.Side=1.0f;strong.Strength=1.3f;

        const unsigned LEFT=8,RIGHT=SIZE-8;
        const Run shaded=fixture.run(depth,level,maps(dark_map,sun_level),shafts);
        CHECK(shaded.Drew);CHECK(shaded.Row[LEFT]<=GREY-12);CHECK(shaded.Row[RIGHT]==GREY);CHECK(alpha_kept(shaded));

        const Run lane=fixture.run(depth,level,maps(gap_map,sun_level,ground),band);
        const int lift=lane.Row[SIZE/2]-GREY;
        CHECK(lane.Drew);CHECK(lift>=9);CHECK(lift<=18);CHECK(alpha_kept(lane));
        CHECK(!fixture.apply(band,maps(gap_map,sun_level,ground)));
        CHECK(read(*frame,fixture.Scene)==lane.After);

        // ground over every caster leaves none, so the heights are what the module was handed
        const Run buried=fixture.run(depth,level,maps(gap_map,sun_level,high,1.0f),band);
        CHECK(buried.Drew);CHECK(buried.Changed==0);

        const Run held=fixture.run(depth,level,maps(gap_map,sun_level,ground),strong);
        CHECK(held.Changed>0);
        for(unsigned y=12;y<=51;++y)if(y<=23 || y>=40)CHECK(held.Column[y]==GREY);

        // shade on one side only, so a flip in any pass or in the sun map lookup moves it to the other half
        const Run one_side=fixture.run(depth,level,maps(side_map,sun_level,ground),band);
        const int side_lift=one_side.Row[SIZE/2]-GREY;
        CHECK(side_lift>=2);CHECK(side_lift<=lift-6);
        for(unsigned y=33;y<=37;++y)CHECK(one_side.Column[y]>GREY);
        for(unsigned y=42;y<SIZE;++y)CHECK(one_side.Column[y]==GREY);
        SunShafts::Settings near_only=band;near_only.Radius=20.0f;
        const Run near_side=fixture.run(depth,level,maps(side_map,sun_level,ground),near_only);
        for(unsigned y=0;y<=14;++y)CHECK(near_side.Column[y]==GREY);

        SunShafts::Settings half_band=band;half_band.Strength=0.5f;
        const Run halved=fixture.run(depth,level,maps(gap_map,sun_level,ground),half_band);
        CHECK(std::abs((halved.Row[SIZE/2]-GREY)*2-lift)<=4);

        // the receivers' shadow at a tenth holds the dimming at 0.35 of that
        SdlPostSunShaftMaps faint=maps(dark_map,sun_level);faint.ShadowStrength=0.1f;
        const Run weak=fixture.run(depth,level,faint,shafts);
        CHECK(weak.Row[LEFT]>=120);CHECK(weak.Row[LEFT]>shaded.Row[LEFT]);CHECK(weak.Row[LEFT]<GREY);

        // black over world x under -5: the ray to pixel 14 ends on it, the one to pixel 50 on clear ground
        const Run edge=fixture.run(depth,tilted,maps(slanted_map,sun_tilted),shafts,edged);
        CHECK(edge.Row[14]==GREY);CHECK(edge.Row[50]<=GREY-12);

        // a lane turned a quarter gives the column's profile along the row, so each blur axis does its share
        SunShafts::Settings turned=band;turned.TowardSun[0]=0.0f;turned.TowardSun[1]=1.0f;
        const Run quarter=fixture.run(depth,level,maps(turned_map,sun_across,ground),turned);
        for(unsigned i=0;i<SIZE;++i)CHECK(std::abs(quarter.Row[i]-lane.Column[i])<=1);

        SunShafts::Settings coarse=shafts;coarse.Samples=4.0f;
        const Run dithered=fixture.run(depth,level,maps(dark_map,sun_level),coarse);
        CHECK(dithered.RoughX<=870);CHECK(dithered.RoughY<=140);

        SunShafts::Settings wide_side=strong;wide_side.Samples=6.0f;
        const Run low=fixture.run(depth,level,maps(strip_map,sun_level,ground),wide_side);
        wide_side.Samples=12.0f;
        const Run high_level=fixture.run(depth,level,maps(strip_map,sun_level,ground),wide_side);
        CHECK(high_level.Row[SIZE/2]>=low.Row[SIZE/2]+2);

        // an odd scene rounds the half size targets up, so the last column and row still have theirs
        fixture.Width=63;fixture.Height=61;
        const std::vector<float> odd_flat(63*61,0.5f);
        auto *odd_depth=texture(*frame,63,61,SDL_GPU_TEXTUREFORMAT_R32_FLOAT);owned.push_back(odd_depth);
        upload(*frame,odd_depth,63,61,odd_flat.data(),unsigned(odd_flat.size()*sizeof(float)));
        auto *odd_scene=texture(*frame,63,61,SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM);owned.push_back(odd_scene);
        fixture.Scene={odd_scene,nullptr,63,61,0,SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM};
        const Run odd=fixture.run(odd_depth,level,maps(gap_map,sun_level,ground),strong);
        CHECK(odd.Drew);
        std::vector<float> near_edge(SIZE*SIZE,1.0f);std::vector<uint32_t> corner(SIZE*SIZE,0xffffffff);
        for(unsigned y=0;y<SIZE;++y)for(unsigned x=0;x<SIZE;++x) {
            if((float(x)+0.5f)/float(SIZE)*200.0f-100.0f>=45.0f)near_edge[y*SIZE+x]=CASTER;
            if(x==SIZE-1 || y==0)corner[y*SIZE+x]=0xff000000;
        }
        auto *edge_map=floats(near_edge);
        auto *cornered=texture(*frame,SIZE,SIZE,SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM);owned.push_back(cornered);
        upload(*frame,cornered,SIZE,SIZE,corner.data(),unsigned(corner.size()*4));
        // the shroud blacks out only the half targets' last column and row, which a rounded down size loses
        const Run rounded=fixture.run(odd_depth,level,maps(edge_map,sun_level),shafts,cornered);
        const int right=fixture.level(rounded.After,61,30),inner=fixture.level(rounded.After,59,30);
        const int bottom=fixture.level(rounded.After,55,60),above=fixture.level(rounded.After,55,57);
        CHECK(inner<=GREY-8);CHECK(right>=inner+2);CHECK(bottom>=above+5);
        fixture.Width=fixture.Height=SIZE;fixture.Scene={scene8,nullptr,SIZE,SIZE,0,SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM};

        SunShafts::Settings open=strong;open.Dark=0.25f;open.Top=150.0f;open.Floor=-100.0f;open.Samples=32.0f;
        const Run sunny=fixture.run(depth,level,maps(lit_map,sun_level,ground),open);
        CHECK(sunny.Drew);CHECK(sunny.Changed==0);

        SunShafts::Settings lift_and_dim=band;lift_and_dim.Dark=shafts.Dark;
        const Run shrouded=fixture.run(depth,level,maps(both_map,sun_level,ground),lift_and_dim,black);
        CHECK(shrouded.Drew);CHECK(shrouded.Changed==0);

        SunShafts::Settings off=shafts;off.Strength=0.0f;
        const Run none=fixture.run(depth,level,maps(dark_map,sun_level),off);
        CHECK(!none.Drew);CHECK(none.After==none.Before);
        const Run no_sun=fixture.run(depth,level,maps(nullptr,sun_level),shafts);
        CHECK(!no_sun.Drew);CHECK(no_sun.After==no_sun.Before);

        SunShafts::Settings water=shafts;
        water.WaterCount=1.0f;water.WaterBoxes[0][0]=water.WaterBoxes[0][1]=-1000.0f;
        water.WaterBoxes[0][3]=1000.0f;water.WaterHeights[0]=40.0f;
        const Run wet=fixture.run(depth,level,maps(dark_map,sun_level),water);
        CHECK(wet.Drew);CHECK(wet.Row[LEFT]==GREY);

        SunShafts::Settings glare=shafts;glare.Glare=0.08f;glare.TowardSun[0]=-1.0f;
        const Run facing=fixture.run(depth,tilted,maps(lit_map,sun_tilted),glare);
        CHECK(facing.Row[SIZE/2]>=GREY+8);CHECK(facing.Row[SIZE/2]<=GREY+13);
        glare.TowardSun[0]=1.0f;
        const Run away=fixture.run(depth,tilted,maps(lit_map,sun_tilted),glare);
        CHECK(away.Drew);CHECK(away.Changed==0);

        // the composite again with the scene multisampled
        fixture.Scene={scene8,frame->Depth_For(SIZE,SIZE),SIZE,SIZE,frame->Depth_Format(),SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM};
        const Run single=fixture.run(depth,level,maps(dark_map,sun_level),shafts);
        CHECK(single.Drew);CHECK(single.Changed>0);CHECK(fixture.Module.Composite_Samples()==1);
        fixture.Samples=8;
        const Run multi=fixture.run(depth,level,maps(dark_map,sun_level),shafts);
        CHECK(multi.Drew);CHECK(fixture.Module.Composite_Samples()==fixture.Held);
        CHECK(interior_same(single.After,multi.After,SIZE,SIZE));
        fixture.Samples=1;frame->Clear_Multisampled_Scene();
        fixture.Scene={scene8,nullptr,SIZE,SIZE,0,SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM};

        fixture.Scene.Colour=scene16;fixture.Scene.ColourFormat=SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        const Run wide=fixture.run(depth,level,maps(gap_map,sun_level,ground),band);
        CHECK(wide.Drew);CHECK(wide.Row[SIZE/2]-GREY>=9);CHECK(wide.Row[SIZE/2]-GREY<=18);CHECK(alpha_kept(wide,true));

        std::printf("lane +%d, hdr lane +%d, dimmed %d, glare %d\n",lift,wide.Row[SIZE/2]-GREY,shaded.Row[LEFT],facing.Row[SIZE/2]);
        if(!fixture.Module.Error().empty())std::printf("module: %s\n",fixture.Module.Error().c_str());
        CHECK(fixture.Module.Release(*frame));
        for(auto *item:owned)frame->Release_After_Batch(item,nullptr);
        CHECK(frame->Flush());
    }
    delete frame;SDL_Quit();return failures?1:0;
}

int main(int argc,char **argv)
{
    cpu();if(failures){std::printf("SDL sun shafts: %u checks, %u failures\n",checks,failures);return 1;}
    const int result=argc>1&&!std::strcmp(argv[1],"--gpu")?gpu():0;
    std::printf("SDL sun shafts: %u checks, %u failures\n",checks,failures);return result;
}

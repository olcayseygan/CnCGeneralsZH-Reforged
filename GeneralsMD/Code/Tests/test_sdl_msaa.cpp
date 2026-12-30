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

// Can SDL's GPU API multisample the scene and still hand the depth on?
#include "sdl3shadercompile.h"
#include "SdlGpuFrame.h"
#include "SdlMultisample.h"
#include "Platform/RenderMultisample.h"
#include "PosixDevice9.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <unistd.h>
#include <vector>

static unsigned checks=0,failures=0;
#define CHECK(x,...) do {++checks;if(!(x)){++failures;std::printf("FAIL %d: %s: ",__LINE__,#x);std::printf(__VA_ARGS__);std::printf("\n");}} while(0)

static const unsigned SIZE=64;

static const char VERTEX[]=
    "struct Out { float4 position : SV_Position; [[vk::location(0)]] float4 colour : TEXCOORD0; [[vk::location(1)]] float2 uv : TEXCOORD1; };\n"
    "Out main([[vk::location(0)]] float3 p : TEXCOORD0, [[vk::location(1)]] float4 c : TEXCOORD1, [[vk::location(2)]] float2 uv : TEXCOORD2)\n"
    "{ Out o; o.position=float4(p,1); o.colour=c; o.uv=uv; return o; }\n";
static const char FULLSCREEN[]=
    "float4 main(uint id : SV_VertexID) : SV_Position { return float4(id==1?3.0:-1.0, id==2?3.0:-1.0, 0, 1); }\n";
static const char COLOUR[]=
    "float4 main([[vk::location(0)]] float4 c : TEXCOORD0, [[vk::location(1)]] float2 uv : TEXCOORD1) : SV_Target0 { return c; }\n";
static const char ALPHA_TESTED[]=
    "float4 main([[vk::location(0)]] float4 c : TEXCOORD0, [[vk::location(1)]] float2 uv : TEXCOORD1) : SV_Target0\n"
    "{ if (frac(uv.x*3.5)>=0.5) discard; return c; }\n";
static const char DEPTH_ONLY[]="void main() {}\n";
static const char DEPTH_ALPHA_TESTED[]=
    "void main([[vk::location(1)]] float2 uv : TEXCOORD1) { if (frac(uv.x*3.5)>=0.5) discard; }\n";
static const char READ_DEPTH[]=
    "Texture2D<float> Depth : register(t0, space2);\n"
    "float main(float4 p : SV_Position) : SV_Target0 { return Depth.Load(int3(p.xy,0)); }\n";
static const char READ_SAMPLE0[]=
    "Texture2DMS<float> Depth : register(t0, space2);\n"
    "float main(float4 p : SV_Position) : SV_Target0 { return Depth.Load(int2(p.xy),0); }\n";
static const char READ_COLOUR[]=
    "Texture2D<float4> Colour : register(t0, space2);\n"
    "float4 main(float4 p : SV_Position) : SV_Target0 { return Colour.Load(int3(p.xy,0)); }\n";

enum Shader { VS, VS_FULL, PS_COLOUR, PS_ALPHA, PS_DEPTH, PS_DEPTH_ALPHA, PS_READ, PS_READ0, PS_COPY, SHADERS };
static const char *const SOURCES[SHADERS]={VERTEX,FULLSCREEN,COLOUR,ALPHA_TESTED,DEPTH_ONLY,DEPTH_ALPHA_TESTED,READ_DEPTH,READ_SAMPLE0,READ_COLOUR};
static bool is_vertex(int s) { return s==VS||s==VS_FULL; }

static SDL_GPUDevice *device=nullptr;
static SDL_GPUShader *shaders[SHADERS]={};
static SDL_GPUSampler *sampler=nullptr;
// one of each for the whole run: NVIDIA's freshly mapped buffers read back wrong
static SDL_GPUTransferBuffer *uploadTransfer=nullptr,*downloadTransfer=nullptr;
static const unsigned TIMING_DRAWS=2000,TIMING_EACH=100;
static const unsigned WIDE=96,LOW=48;

struct Vertex { float x,y,z,r,g,b,a,u,v; };

enum Stencil { NO_STENCIL, STENCIL_WRITE, STENCIL_EQUAL };
struct State
{
    bool alphaTested=false,depthTest=true,depthWrite=true,always=false,bias=false,blend=false,coverage=false,colourWrite=true;
    Stencil stencil=NO_STENCIL;
};
struct Draw { unsigned first,count; State state; };

static const SDL_GPUTextureFormat NONE=SDL_GPU_TEXTUREFORMAT_INVALID;
static const SDL_GPUTextureFormat COLOUR_FORMATS[]={SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM,SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT};
static const char *const COLOUR_NAMES[]={"RGBA8","BGRA8","RGBA16F"};
static const SDL_GPUTextureFormat DEPTH_FORMATS[]={SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT,SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT};
static const char *const DEPTH_NAMES[]={"D24S8","D32S8"};
static const SDL_GPUSampleCount COUNTS[]={SDL_GPU_SAMPLECOUNT_2,SDL_GPU_SAMPLECOUNT_4,SDL_GPU_SAMPLECOUNT_8};
static int samples_of(SDL_GPUSampleCount c) { return 1<<int(c); }

static std::vector<std::pair<std::string,SDL_GPUGraphicsPipeline *>> pipelines;

// colour NONE is the replay: depth and stencil alone
static SDL_GPUGraphicsPipeline *pipeline(Shader vs,Shader ps,SDL_GPUTextureFormat colour,SDL_GPUTextureFormat depth,
    SDL_GPUSampleCount count,const State &s)
{
    char key[160];
    std::snprintf(key,sizeof(key),"%d %d %d %d %d %d%d%d%d%d%d%d %d",vs,ps,colour,depth,count,s.depthTest,s.depthWrite,s.always,
        s.bias,s.blend,s.coverage,s.colourWrite,s.stencil);
    for(auto &p:pipelines)if(p.first==key)return p.second;
    SDL_GPUVertexBufferDescription buffer={};buffer.pitch=sizeof(Vertex);
    const SDL_GPUVertexAttribute attributes[3]={{0,0,SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3,0},
        {1,0,SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4,12},{2,0,SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2,28}};
    SDL_GPUColorTargetDescription target={};target.format=colour;
    if(s.blend) {
        target.blend_state.enable_blend=true;
        target.blend_state.src_color_blendfactor=target.blend_state.src_alpha_blendfactor=SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        target.blend_state.dst_color_blendfactor=target.blend_state.dst_alpha_blendfactor=SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        target.blend_state.color_blend_op=target.blend_state.alpha_blend_op=SDL_GPU_BLENDOP_ADD;
    }
    if(!s.colourWrite){target.blend_state.enable_color_write_mask=true;target.blend_state.color_write_mask=0;}
    SDL_GPUGraphicsPipelineCreateInfo i={};
    i.vertex_shader=shaders[vs];i.fragment_shader=shaders[ps];i.primitive_type=SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    if(vs==VS) {
        i.vertex_input_state.vertex_buffer_descriptions=&buffer;i.vertex_input_state.num_vertex_buffers=1;
        i.vertex_input_state.vertex_attributes=attributes;i.vertex_input_state.num_vertex_attributes=3;
    }
    i.rasterizer_state.fill_mode=SDL_GPU_FILLMODE_FILL;i.rasterizer_state.cull_mode=SDL_GPU_CULLMODE_NONE;
    i.rasterizer_state.enable_depth_clip=true;
    if(s.bias){i.rasterizer_state.enable_depth_bias=true;i.rasterizer_state.depth_bias_constant_factor=-1000.0f;}
    i.multisample_state.sample_count=count;i.multisample_state.enable_alpha_to_coverage=s.coverage;
    if(colour!=NONE){i.target_info.color_target_descriptions=&target;i.target_info.num_color_targets=1;}
    if(depth!=NONE) {
        i.target_info.has_depth_stencil_target=true;i.target_info.depth_stencil_format=depth;
        i.depth_stencil_state.enable_depth_test=s.depthTest;i.depth_stencil_state.enable_depth_write=s.depthWrite;
        i.depth_stencil_state.compare_op=s.always?SDL_GPU_COMPAREOP_ALWAYS:SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
        if(s.stencil!=NO_STENCIL) {
            SDL_GPUStencilOpState op={};
            op.fail_op=op.depth_fail_op=SDL_GPU_STENCILOP_KEEP;
            op.pass_op=s.stencil==STENCIL_WRITE?SDL_GPU_STENCILOP_REPLACE:SDL_GPU_STENCILOP_KEEP;
            op.compare_op=s.stencil==STENCIL_WRITE?SDL_GPU_COMPAREOP_ALWAYS:SDL_GPU_COMPAREOP_EQUAL;
            i.depth_stencil_state.enable_stencil_test=true;
            i.depth_stencil_state.front_stencil_state=i.depth_stencil_state.back_stencil_state=op;
            i.depth_stencil_state.compare_mask=i.depth_stencil_state.write_mask=0xff;
        }
    }
    auto *result=SDL_CreateGPUGraphicsPipeline(device,&i);
    CHECK(result,"pipeline %s: %s",key,SDL_GetError());
    pipelines.push_back({key,result});
    return result;
}

static SDL_GPUTexture *texture(SDL_GPUTextureFormat format,SDL_GPUTextureUsageFlags usage,unsigned w,unsigned h,
    SDL_GPUSampleCount count=SDL_GPU_SAMPLECOUNT_1)
{
    SDL_GPUTextureCreateInfo i={};i.type=SDL_GPU_TEXTURETYPE_2D;i.format=format;i.usage=usage;i.width=w;i.height=h;
    i.layer_count_or_depth=i.num_levels=1;i.sample_count=count;
    if(format==DEPTH_FORMATS[0]||format==DEPTH_FORMATS[1]) {
        i.props=SDL_CreateProperties();
        SDL_SetFloatProperty(i.props,SDL_PROP_GPU_TEXTURE_CREATE_D3D12_CLEAR_DEPTH_FLOAT,1.0f);
    }
    auto *result=SDL_CreateGPUTexture(device,&i);
    if(i.props)SDL_DestroyProperties(i.props);
    return result;
}
static const SDL_GPUTextureUsageFlags COLOUR_USAGE=SDL_GPU_TEXTUREUSAGE_COLOR_TARGET|SDL_GPU_TEXTUREUSAGE_SAMPLER;
static const SDL_GPUTextureUsageFlags DEPTH_USAGE=SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET|SDL_GPU_TEXTUREUSAGE_SAMPLER;

static bool finish(SDL_GPUCommandBuffer *commands)
{
    auto *fence=SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
    CHECK(fence,"submit: %s",SDL_GetError());
    if(!fence)return false;
    const bool ok=SDL_WaitForGPUFences(device,true,&fence,1);
    CHECK(ok,"fence: %s",SDL_GetError());
    SDL_ReleaseGPUFence(device,fence);
    return ok;
}

static SDL_GPUBuffer *upload(const std::vector<Vertex> &vertices)
{
    const Uint32 size=Uint32(vertices.size()*sizeof(Vertex));
    SDL_GPUBufferCreateInfo b={};b.usage=SDL_GPU_BUFFERUSAGE_VERTEX;b.size=size;
    auto *buffer=SDL_CreateGPUBuffer(device,&b);
    CHECK(buffer,"vertex buffer: %s",SDL_GetError());
    if(!buffer)return nullptr;
    void *mapped=SDL_MapGPUTransferBuffer(device,uploadTransfer,false);
    CHECK(mapped,"map: %s",SDL_GetError());
    if(!mapped)return nullptr;
    std::memcpy(mapped,vertices.data(),size);
    SDL_UnmapGPUTransferBuffer(device,uploadTransfer);
    auto *commands=SDL_AcquireGPUCommandBuffer(device);
    auto *copy=SDL_BeginGPUCopyPass(commands);
    const SDL_GPUTransferBufferLocation from={uploadTransfer,0};const SDL_GPUBufferRegion to={buffer,0,size};
    SDL_UploadToGPUBuffer(copy,&from,&to,false);
    SDL_EndGPUCopyPass(copy);finish(commands);
    return buffer;
}

static const uint8_t UNWRITTEN=0xcd;

static std::vector<uint8_t> download(SDL_GPUTexture *source,unsigned w,unsigned h,unsigned texel)
{
    std::vector<uint8_t> result(size_t(w)*h*texel,0);
    void *before=SDL_MapGPUTransferBuffer(device,downloadTransfer,false);
    CHECK(before,"map: %s",SDL_GetError());
    if(!before)return result;
    std::memset(before,UNWRITTEN,result.size());
    SDL_UnmapGPUTransferBuffer(device,downloadTransfer);
    auto *commands=SDL_AcquireGPUCommandBuffer(device);
    auto *copy=SDL_BeginGPUCopyPass(commands);
    SDL_GPUTextureRegion from={};from.texture=source;from.w=w;from.h=h;from.d=1;
    SDL_GPUTextureTransferInfo to={};to.transfer_buffer=downloadTransfer;to.pixels_per_row=w;to.rows_per_layer=h;
    SDL_DownloadFromGPUTexture(copy,&from,&to);
    SDL_EndGPUCopyPass(copy);
    if(finish(commands)) {
        const void *mapped=SDL_MapGPUTransferBuffer(device,downloadTransfer,false);
        CHECK(mapped,"map: %s",SDL_GetError());
        if(mapped){std::memcpy(result.data(),mapped,result.size());SDL_UnmapGPUTransferBuffer(device,downloadTransfer);}
    }
    size_t lost=0;
    for(size_t i=0;i<result.size();i+=texel)
        if(std::all_of(&result[i],&result[i]+texel,[](uint8_t b){return b==UNWRITTEN;}))++lost;
    CHECK(!lost,"a %ux%u download left %zu texels unwritten",w,h,lost);
    return result;
}

struct Pass
{
    SDL_GPUTexture *colour=nullptr,*resolve=nullptr,*depth=nullptr;
    SDL_GPUTextureFormat colourFormat=NONE,depthFormat=NONE;
    SDL_GPUSampleCount count=SDL_GPU_SAMPLECOUNT_1;
    bool load=false;
};

static void record(SDL_GPUCommandBuffer *commands,const Pass &p,SDL_GPUBuffer *vertices,const Draw *draws,size_t n)
{
    SDL_GPUColorTargetInfo colour={};
    colour.texture=p.colour;colour.clear_color={0,0,0,1};
    colour.load_op=p.load?SDL_GPU_LOADOP_LOAD:SDL_GPU_LOADOP_CLEAR;
    colour.store_op=p.resolve?SDL_GPU_STOREOP_RESOLVE_AND_STORE:SDL_GPU_STOREOP_STORE;
    colour.resolve_texture=p.resolve;
    SDL_GPUDepthStencilTargetInfo depth={};
    depth.texture=p.depth;depth.clear_depth=1.0f;
    depth.load_op=depth.stencil_load_op=p.load?SDL_GPU_LOADOP_LOAD:SDL_GPU_LOADOP_CLEAR;
    depth.store_op=depth.stencil_store_op=SDL_GPU_STOREOP_STORE;
    auto *pass=SDL_BeginGPURenderPass(commands,p.colour?&colour:nullptr,p.colour?1:0,p.depth?&depth:nullptr);
    CHECK(pass,"render pass: %s",SDL_GetError());
    if(!pass)return;
    const SDL_GPUBufferBinding binding={vertices,0};
    SDL_BindGPUVertexBuffers(pass,0,&binding,1);
    SDL_SetGPUStencilReference(pass,1);
    for(size_t i=0;i<n;++i) {
        const State &s=draws[i].state;
        const Shader ps=p.colour?(s.alphaTested?PS_ALPHA:PS_COLOUR):(s.alphaTested?PS_DEPTH_ALPHA:PS_DEPTH);
        auto *built=pipeline(VS,ps,p.colour?p.colourFormat:NONE,p.depth?p.depthFormat:NONE,p.count,s);
        if(!built)continue;
        SDL_BindGPUGraphicsPipeline(pass,built);
        SDL_DrawGPUPrimitives(pass,draws[i].count,1,draws[i].first,0);
    }
    SDL_EndGPURenderPass(pass);
}

static void render(const Pass &p,SDL_GPUBuffer *vertices,const Draw *draws,size_t n)
{
    auto *commands=SDL_AcquireGPUCommandBuffer(device);
    record(commands,p,vertices,draws,n);
    finish(commands);
}

static void record_read(SDL_GPUCommandBuffer *commands,SDL_GPUTexture *depth,SDL_GPUTexture *target,Shader ps)
{
    State s;s.depthTest=s.depthWrite=false;
    SDL_GPUColorTargetInfo colour={};
    colour.texture=target;colour.load_op=SDL_GPU_LOADOP_DONT_CARE;colour.store_op=SDL_GPU_STOREOP_STORE;
    auto *built=pipeline(VS_FULL,ps,SDL_GPU_TEXTUREFORMAT_R32_FLOAT,NONE,SDL_GPU_SAMPLECOUNT_1,s);
    auto *pass=SDL_BeginGPURenderPass(commands,&colour,1,nullptr);
    CHECK(pass&&built,"depth read: %s",SDL_GetError());
    if(!pass)return;
    if(built) {
        SDL_BindGPUGraphicsPipeline(pass,built);
        const SDL_GPUTextureSamplerBinding binding={depth,sampler};
        SDL_BindGPUFragmentSamplers(pass,0,&binding,1);
        SDL_DrawGPUPrimitives(pass,3,1,0,0);
    }
    SDL_EndGPURenderPass(pass);
}

static std::vector<float> read_depth(SDL_GPUTexture *depth,Shader ps)
{
    auto *target=texture(SDL_GPU_TEXTUREFORMAT_R32_FLOAT,COLOUR_USAGE,SIZE,SIZE);
    CHECK(target,"R32F: %s",SDL_GetError());
    auto *commands=SDL_AcquireGPUCommandBuffer(device);
    record_read(commands,depth,target,ps);
    finish(commands);
    const auto bytes=download(target,SIZE,SIZE,4);
    std::vector<float> result(SIZE*SIZE);
    std::memcpy(result.data(),bytes.data(),bytes.size());
    SDL_ReleaseGPUTexture(device,target);
    return result;
}

// pixel coordinates of the 64x64 scene
static Vertex corner(float x,float y,float z,const float c[4],float u=0,float v=0)
{
    return {x/32.0f-1.0f,1.0f-y/32.0f,z,c[0],c[1],c[2],c[3],u,v};
}

struct Scene
{
    std::vector<Vertex> vertices;
    std::vector<Draw> draws;
    float slope=0;
    Vertex at(float x,float y,float z,const float c[4],float u=0) const
    {
        return corner(x,y,z+slope*(x-32.0f)/64.0f,c,u);
    }
    void triangle(const float (&p)[3][2],float z,const float c[4],const State &s)
    {
        draws.push_back({unsigned(vertices.size()),3,s});
        for(int i=0;i<3;++i)vertices.push_back(at(p[i][0],p[i][1],z,c));
    }
    void quad(float x0,float y0,float x1,float y1,float z,const float c[4],const State &s,float skew=0)
    {
        draws.push_back({unsigned(vertices.size()),6,s});
        const Vertex a=at(x0+skew,y0,z,c,0),b=at(x1+skew,y0,z,c,1),d=at(x0-skew,y1,z,c,0),e=at(x1-skew,y1,z,c,1);
        for(const Vertex &v:{a,b,d,b,e,d})vertices.push_back(v);
    }
};

static const float RED[4]={1,0,0,1},GREEN[4]={0,1,0,1},BLUE[4]={0,0,1,1},YELLOW[4]={1,1,0,1},BLACK[4]={0,0,0,1},HALF[4]={1,1,1,0.5f};
static const size_t FIRST_DRAWS=7,BLENDED=6;

static Scene depth_scene(float slope)
{
    Scene scene;scene.slope=slope;
    State opaque;
    scene.triangle({{5,8},{60,20},{18,60}},0.6f,RED,opaque);
    State tested;tested.alphaTested=true;
    scene.quad(34,34,62,62,0.5f,GREEN,tested,1.5f);
    State mask;mask.depthWrite=false;mask.colourWrite=false;mask.stencil=STENCIL_WRITE;
    scene.triangle({{3,30},{30,34},{6,61}},0.45f,BLACK,mask);
    State biased;biased.bias=true;
    scene.quad(14,12,30,30,0.6f,YELLOW,biased,2.5f);
    State stencilled;stencilled.stencil=STENCIL_EQUAL;
    scene.quad(2,28,32,63,0.4f,BLUE,stencilled);
    State clear;clear.always=true;
    scene.quad(24,24,42,42,0.9f,BLACK,clear);
    State blended;blended.depthWrite=false;blended.blend=true;
    scene.quad(8,4,56,48,0.2f,HALF,blended,3.0f);
    // drawn after the depth has been read and loaded again: one against the depth, one against the stencil
    scene.triangle({{2,2},{62,6},{40,38}},0.55f,GREEN,opaque);
    scene.quad(2,40,32,63,0.3f,YELLOW,stencilled,1.5f);
    return scene;
}

static void compare_sample0(const std::vector<float> &read,const std::vector<float> &plain,const char *what,bool &ok,
    unsigned w=SIZE,unsigned h=SIZE,const std::vector<bool> *tips=nullptr)
{
    // with tips, a sliver thinner than a pixel is allowed: its depth is at a pixel centre two away
    const int reach=tips?2:1;
    unsigned interior=0,edge=0,bad=0;
    for(int y=0;y<int(h);++y)for(int x=0;x<int(w);++x) {
        const float centre=plain[y*w+x],got=read[y*w+x];
        bool flat=!tips||!(*tips)[size_t(y)*w+x],near=false;
        for(int dy=-reach;dy<=reach;++dy)for(int dx=-reach;dx<=reach;++dx) {
            const int nx=std::min(std::max(x+dx,0),int(w)-1),ny=std::min(std::max(y+dy,0),int(h)-1);
            const float other=plain[ny*w+nx];
            if(other!=centre&&std::abs(dx)<2&&std::abs(dy)<2)flat=false;
            if(std::fabs(got-other)<=1e-6f)near=true;
        }
        const bool good=flat?std::fabs(got-centre)<=1e-6f:near;
        ++(flat?interior:edge);
        if(!good&&bad++<4)std::printf("  %s (%d,%d) %s: sample 0 %.9g, single %.9g\n",what,x,y,flat?"interior":"edge",got,centre);
    }
    CHECK(!bad,"%s: %u wrong texels",what,bad);
    CHECK(interior&&edge,"%s: %u interior, %u edge",what,interior,edge);
    std::printf("  %s: %u interior, %u edge, %u wrong\n",what,interior,edge,bad);
    if(bad||!interior||!edge)ok=false;
}

struct DepthRun { std::vector<float> first,second; };

static bool render_depth(const Scene &scene,SDL_GPUBuffer *vertices,SDL_GPUTextureFormat format,SDL_GPUSampleCount count,DepthRun &run)
{
    const bool multi=count!=SDL_GPU_SAMPLECOUNT_1;
    Pass p;p.colourFormat=COLOUR_FORMATS[0];p.depthFormat=format;p.count=count;
    p.colour=texture(p.colourFormat,multi?SDL_GPUTextureUsageFlags(SDL_GPU_TEXTUREUSAGE_COLOR_TARGET):COLOUR_USAGE,SIZE,SIZE,count);
    p.depth=texture(format,DEPTH_USAGE,SIZE,SIZE,count);
    if(multi)p.resolve=texture(p.colourFormat,COLOUR_USAGE,SIZE,SIZE);
    const bool made=p.colour&&p.depth&&(!multi||p.resolve);
    if(made) {
        const Shader read=multi?PS_READ0:PS_READ;
        render(p,vertices,scene.draws.data(),FIRST_DRAWS);
        run.first=read_depth(p.depth,read);
        p.load=true;
        render(p,vertices,scene.draws.data()+FIRST_DRAWS,scene.draws.size()-FIRST_DRAWS);
        run.second=read_depth(p.depth,read);
    }
    for(auto *t:{p.colour,p.depth,p.resolve})if(t)SDL_ReleaseGPUTexture(device,t);
    return made;
}

static void replay_check(SDL_GPUTextureFormat format,const char *name)
{
    const Scene scene=depth_scene(0.1f);
    auto *vertices=upload(scene.vertices);
    DepthRun plain;
    CHECK(render_depth(scene,vertices,format,SDL_GPU_SAMPLECOUNT_1,plain),"%s single-sample targets: %s",name,SDL_GetError());
    Pass p;p.depthFormat=format;p.depth=texture(format,DEPTH_USAGE,SIZE,SIZE);
    std::vector<Draw> writers(scene.draws.begin(),scene.draws.begin()+FIRST_DRAWS);
    writers.erase(writers.begin()+BLENDED);
    render(p,vertices,writers.data(),writers.size());
    const auto replay=read_depth(p.depth,PS_READ);
    unsigned differ=0;
    for(unsigned i=0;i<SIZE*SIZE&&plain.first.size();++i)
        if(std::memcmp(&replay[i],&plain.first[i],4)&&differ++<4)
            std::printf("  replay %s (%u,%u): %.9g, plain %.9g\n",name,i%SIZE,i/SIZE,replay[i],plain.first[i]);
    CHECK(!differ,"replay %s: %u texels not bit-equal",name,differ);
    std::printf("replay %s: %u of %u texels differ\n",name,differ,SIZE*SIZE);
    SDL_ReleaseGPUTexture(device,p.depth);SDL_ReleaseGPUBuffer(device,vertices);
}

// x of sample 0 from the pixel centre in Vulkan's standard sample locations
static const float SAMPLE0_X[]={0.25f,-0.125f,0.0625f};

static void check_sample0_position(const std::vector<float> &surfaces,const std::vector<float> &centre,
    const std::vector<float> &read,float offset,const char *name,int n)
{
    const float wanted=offset*0.1f/float(SIZE);
    unsigned interior=0,bad=0;
    float got=0;
    for(int y=1;y<int(SIZE)-1;++y)for(int x=1;x<int(SIZE)-1;++x) {
        const unsigned i=y*SIZE+x;
        bool one=true;
        for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx)if(surfaces[i+dy*int(SIZE)+dx]!=surfaces[i])one=false;
        if(!one||surfaces[i]==1.0f)continue;
        ++interior;
        const float delta=read[i]-centre[i];
        if(std::fabs(delta-wanted)>1e-6f){
            if(bad<8)std::printf("  (%d,%d) read %.6f, centre %.6f\n",x,y,read[i],centre[i]);
            ++bad;got=delta;
        }
    }
    CHECK(interior>100&&!bad,"%s %dx: %u of %u sloped texels are not sample 0 (last offset %.3g, wanted %.3g)",name,n,bad,interior,got,wanted);
    std::printf("  sloped scene: %u texels, %u off sample 0's offset %.3g\n",interior,bad,wanted);
}

static void sample0_check(SDL_GPUTextureFormat format,const char *name,bool (&works)[3])
{
    const Scene flat=depth_scene(0.0f),sloped=depth_scene(0.1f);
    auto *flatVertices=upload(flat.vertices),*slopedVertices=upload(sloped.vertices);
    DepthRun plain,plainSloped;
    render_depth(flat,flatVertices,format,SDL_GPU_SAMPLECOUNT_1,plain);
    render_depth(sloped,slopedVertices,format,SDL_GPU_SAMPLECOUNT_1,plainSloped);
    unsigned changed=0;
    for(unsigned i=0;i<SIZE*SIZE&&plain.first.size();++i)if(plain.first[i]!=plain.second[i])++changed;
    CHECK(changed>100,"%s: the draws after the reload changed %u texels",name,changed);
    for(int c=0;c<3;++c) {
        const int n=samples_of(COUNTS[c]);
        if(!SDL_GPUTextureSupportsSampleCount(device,format,COUNTS[c])) {
            std::printf("sample 0 %s %dx: count not offered\n",name,n);continue;
        }
        std::printf("sample 0 %s %dx\n",name,n);
        DepthRun run,runSloped;
        const bool made=render_depth(flat,flatVertices,format,COUNTS[c],run);
        CHECK(made,"%s %dx with SAMPLER not created: %s",name,n,SDL_GetError());
        if(!made)continue;
        bool ok=true;
        compare_sample0(run.first,plain.first,"first pass",ok);
        compare_sample0(run.second,plain.second,"after reload",ok);
        works[c]=ok;
        if(render_depth(sloped,slopedVertices,format,COUNTS[c],runSloped))
            check_sample0_position(plain.first,plainSloped.first,runSloped.first,SAMPLE0_X[c],name,n);
    }
    SDL_ReleaseGPUBuffer(device,flatVertices);SDL_ReleaseGPUBuffer(device,slopedVertices);
}

static float half_to_float(uint16_t bits)
{
    const int exponent=bits>>10&31;const float part=float(bits&1023)/1024.0f;
    const float value=exponent?std::ldexp(1.0f+part,exponent-15):std::ldexp(part,-14);
    return bits&0x8000?-value:value;
}

// one channel of every pixel, as the shader wrote it
static std::vector<float> channel(SDL_GPUTexture *source,int format,int c)
{
    const unsigned texel=format==2?8:4;
    const auto bytes=download(source,SIZE,SIZE,texel);
    std::vector<float> result(SIZE*SIZE);
    for(unsigned i=0;i<SIZE*SIZE;++i) {
        if(format==2) {
            uint16_t bits;std::memcpy(&bits,&bytes[i*8+c*2],2);result[i]=half_to_float(bits);
        } else {
            result[i]=bytes[i*4+(format==1&&c!=1?2-c:c)]/255.0f;
        }
    }
    return result;
}

static bool colour_checks(int format,int c)
{
    const SDL_GPUSampleCount count=COUNTS[c];const int n=samples_of(count);
    const char *name=COLOUR_NAMES[format];
    const unsigned before=failures;
    Pass p;p.colourFormat=COLOUR_FORMATS[format];p.count=count;
    p.colour=texture(p.colourFormat,SDL_GPU_TEXTUREUSAGE_COLOR_TARGET,SIZE,SIZE,count);
    p.resolve=texture(p.colourFormat,COLOUR_USAGE,SIZE,SIZE);
    Pass one;one.colourFormat=p.colourFormat;one.colour=texture(p.colourFormat,COLOUR_USAGE,SIZE,SIZE);
    CHECK(p.colour&&p.resolve&&one.colour,"%s %dx not created: %s",name,n,SDL_GetError());
    if(!p.colour||!p.resolve||!one.colour)return false;
    const float full=format==2?4.0f:1.0f;
    const float first[4]={full,0,0,1};
    Scene scene;
    State plain;plain.depthTest=plain.depthWrite=false;
    scene.triangle({{5,8},{60,20},{18,60}},0.5f,first,plain);
    scene.triangle({{40,4},{62,58},{14,44}},0.5f,GREEN,plain);
    State covered=plain;covered.coverage=true;
    const float clear[4]={1,1,1,0},solid[4]={1,1,1,1};
    scene.draws.push_back({unsigned(scene.vertices.size()),6,covered});
    for(const Vertex &v:{corner(0,0,0.5f,clear),corner(64,0,0.5f,solid),corner(0,64,0.5f,clear),
            corner(64,0,0.5f,solid),corner(64,64,0.5f,solid),corner(0,64,0.5f,clear)})scene.vertices.push_back(v);
    auto *vertices=upload(scene.vertices);

    render(one,vertices,&scene.draws[0],1);
    const auto single=channel(one.colour,format,0);
    render(p,vertices,&scene.draws[0],1);
    const auto resolved=channel(p.resolve,format,0);
    unsigned between=0,wrong=0,interior=0;
    float highest=0;
    for(int y=0;y<int(SIZE);++y)for(int x=0;x<int(SIZE);++x) {
        const float value=resolved[y*SIZE+x];
        highest=std::max(highest,value);
        if(value>0&&value<full)++between;
        bool flat=true;
        for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx)
            if(single[std::min(std::max(y+dy,0),63)*SIZE+std::min(std::max(x+dx,0),63)]!=single[y*SIZE+x])flat=false;
        if(flat){++interior;if(value!=single[y*SIZE+x])++wrong;}
    }
    CHECK(between,"%s %dx: no edge pixel between the two colours",name,n);
    CHECK(interior&&!wrong,"%s %dx: %u of %u interior pixels differ from single-sample",name,n,wrong,interior);
    CHECK(highest==full,"%s %dx: highest %g, wanted %g",name,n,highest,full);
    if(format==2) {
        unsigned above=0;
        for(float v:resolved)if(v>1&&v<4)++above;
        CHECK(above,"%s %dx: no edge value between 1 and 4",name,n);
    }

    p.load=true;
    render(p,vertices,&scene.draws[1],1);
    const auto again=channel(p.resolve,format,0);
    p.load=false;
    render(p,vertices,&scene.draws[1],1);
    const auto alone=channel(p.resolve,format,1);
    unsigned kept=0,lost=0,added=0;
    for(unsigned i=0;i<SIZE*SIZE;++i) {
        if(alone[i]>0){if(again[i]!=resolved[i])++added;continue;}
        if(resolved[i]>0&&resolved[i]<full)++kept;
        if(again[i]!=resolved[i])++lost;
    }
    CHECK(kept&&!lost&&added,"%s %dx: %u untouched edge pixels, %u pixels lost, %u changed by the second triangle",name,n,kept,lost,added);

    render(p,vertices,&scene.draws[2],1);
    const auto coverage=channel(p.resolve,format,0);
    unsigned partial=0;
    for(float v:coverage)if(v>0&&v<1)++partial;
    CHECK(partial,"%s %dx: alpha to coverage gave no partial pixel",name,n);
    std::printf("colour %s %dx: %u edge pixels, %u interior (%u wrong), %u kept edges (%u lost), %u partial by coverage, highest %g\n",
        name,n,between,interior,wrong,kept,lost,partial,highest);

    SDL_ReleaseGPUBuffer(device,vertices);
    for(auto *t:{p.colour,p.resolve,one.colour})SDL_ReleaseGPUTexture(device,t);
    return failures==before;
}

static void timing(SDL_GPUTextureFormat depthFormat,const char *depthName,SDL_GPUSampleCount count)
{
    const unsigned W=3840,H=2160,DRAWS=TIMING_DRAWS,EACH=TIMING_EACH,RUNS=30;
    std::vector<Vertex> data;data.reserve(size_t(DRAWS)*EACH*3);
    Uint32 seed=1;
    auto random=[&]{seed=seed*1664525u+1013904223u;return float(seed>>8)/16777216.0f;};
    for(unsigned t=0;t<DRAWS*EACH;++t) {
        const float x=random()*2-1,y=random()*2-1,z=random();
        const float c[4]={random(),random(),random(),1};
        const float w=32.0f/W,h=32.0f/H;
        data.push_back({x,y,z,c[0],c[1],c[2],1,0,0});
        data.push_back({x+w,y+h*0.25f,z,c[0],c[1],c[2],1,0,0});
        data.push_back({x+w*0.3f,y+h,z,c[0],c[1],c[2],1,0,0});
    }
    std::vector<Draw> draws(DRAWS);
    for(unsigned d=0;d<DRAWS;++d){draws[d].first=d*EACH*3;draws[d].count=EACH*3;}
    auto *vertices=upload(data);
    Pass one;one.colourFormat=COLOUR_FORMATS[0];one.depthFormat=depthFormat;
    one.colour=texture(one.colourFormat,COLOUR_USAGE,W,H);one.depth=texture(depthFormat,DEPTH_USAGE,W,H);
    Pass multi=one;multi.count=count;
    multi.colour=texture(one.colourFormat,SDL_GPU_TEXTUREUSAGE_COLOR_TARGET,W,H,count);
    multi.depth=texture(depthFormat,DEPTH_USAGE,W,H,count);
    multi.resolve=texture(one.colourFormat,COLOUR_USAGE,W,H);
    Pass replay;replay.depthFormat=depthFormat;replay.depth=texture(depthFormat,DEPTH_USAGE,W,H);
    auto *copy=texture(SDL_GPU_TEXTUREFORMAT_R32_FLOAT,COLOUR_USAGE,W,H);
    const bool made=one.colour&&one.depth&&multi.colour&&multi.depth&&multi.resolve&&replay.depth&&copy;
    CHECK(made,"4K targets: %s",SDL_GetError());
    if(!made)return;
    static const char *const NAMES[]={"single-sample","with resolve","with resolve and sample 0 read","with resolve and replay"};
    std::vector<double> ms[4];
    for(unsigned run=0;run<=RUNS;++run)for(int kind=0;kind<4;++kind) {
        const Uint64 start=SDL_GetTicksNS();
        auto *commands=SDL_AcquireGPUCommandBuffer(device);
        record(commands,kind?multi:one,vertices,draws.data(),draws.size());
        if(kind==2)record_read(commands,multi.depth,copy,PS_READ0);
        if(kind==3)record(commands,replay,vertices,draws.data(),draws.size());
        finish(commands);
        if(run)ms[kind].push_back((SDL_GetTicksNS()-start)/1.0e6);
    }
    std::printf("timing %ux%u, %u triangles in %u draws, RGBA8 + %s, %dx, %u runs\n",W,H,DRAWS*EACH,DRAWS,depthName,samples_of(count),RUNS);
    for(int kind=0;kind<4;++kind) {
        std::sort(ms[kind].begin(),ms[kind].end());
        std::printf("timing %s: median %.2f ms (min %.2f, max %.2f)\n",NAMES[kind],ms[kind][RUNS/2],ms[kind].front(),ms[kind].back());
    }
    for(auto *t:{one.colour,one.depth,multi.colour,multi.depth,multi.resolve,replay.depth,copy})SDL_ReleaseGPUTexture(device,t);
    SDL_ReleaseGPUBuffer(device,vertices);
}

static bool supported_counts(unsigned samples,void *context)
{
    return (*static_cast<const unsigned *>(context)&samples)!=0;
}

static void granted_checks()
{
    unsigned all=2|4|8,some=2|4,none=0;
    const struct { unsigned *offered,asked,wanted; } rows[]={
        {&all,0,1},{&all,1,1},{&all,2,2},{&all,4,4},{&all,8,8},{&all,16,8},{&all,3,2},
        {&some,8,4},{&some,16,4},{&none,16,1}};
    for(const auto &row:rows) {
        const unsigned got=Sdl_Granted_Samples(row.asked,supported_counts,row.offered);
        CHECK(got==row.wanted,"offered %u, asked %u: %u, wanted %u",*row.offered,row.asked,got,row.wanted);
    }
    RenderMultisample::Request(4);
    CHECK(RenderMultisample::Requested()==4,"requested %u",RenderMultisample::Requested());
    RenderMultisample::Request(0);
    CHECK(!RenderMultisample::Available(static_cast<IDirect3DDevice9 *>(nullptr)),"available without a device");
    CHECK(RenderMultisample::Granted(static_cast<IDirect3DDevice9 *>(nullptr))==1,"granted without a device");
}

struct FakeDevice
{
    bool makeColour=true,makeDepth=true;
    unsigned made=0,released=0,depths=0;
    int colour=0,depth=0;
    SdlSampleProbe probe()
    {
        return {[](unsigned,void *){return true;},
            [](unsigned,bool depthTexture,void *context)->void * {
                FakeDevice &d=*static_cast<FakeDevice *>(context);
                if(!(depthTexture?d.makeDepth:d.makeColour))return nullptr;
                ++d.made;if(depthTexture)++d.depths;
                return depthTexture?&d.depth:&d.colour;
            },
            [](void *,void *context){++static_cast<FakeDevice *>(context)->released;},this};
    }
};

static void probe_checks()
{
    bool told=false;
    const struct { bool colour,depth; unsigned wanted; } rows[]={{true,true,4},{true,false,1},{false,true,1}};
    for(const auto &row:rows) {
        FakeDevice fake;fake.makeColour=row.colour;fake.makeDepth=row.depth;
        const unsigned got=Sdl_Probed_Samples(4,fake.probe(),false,told);
        CHECK(got==row.wanted,"colour %d depth %d: %u, wanted %u",row.colour,row.depth,got,row.wanted);
        CHECK(fake.made==fake.released,"colour %d depth %d: %u made, %u released",row.colour,row.depth,fake.made,fake.released);
        if(row.wanted>1)CHECK(fake.depths==1&&fake.made==2,"%u textures, %u of them depth",fake.made,fake.depths);
    }
    CHECK(!told,"a debug line outside debug mode");

    static std::vector<std::string> lines;
    SDL_LogOutputFunction output=nullptr;void *userdata=nullptr;
    SDL_GetLogOutputFunction(&output,&userdata);
    SDL_SetLogOutputFunction([](void *,int,SDL_LogPriority,const char *message){lines.push_back(message);},nullptr);
    FakeDevice fake;
    const unsigned none=Sdl_Probed_Samples(1,fake.probe(),true,told);
    CHECK(none==1&&lines.empty(),"nothing asked in debug mode: %u, %zu lines",none,lines.size());
    const unsigned first=Sdl_Probed_Samples(8,fake.probe(),true,told);
    const unsigned second=Sdl_Probed_Samples(4,fake.probe(),true,told);
    SDL_SetLogOutputFunction(output,userdata);
    CHECK(first==1&&second==1,"debug mode granted %u and %u",first,second);
    CHECK(!fake.made,"debug mode made %u textures",fake.made);
    CHECK(lines.size()==1&&lines[0].find("debug mode")!=std::string::npos,"%zu lines, first '%s'",
        lines.size(),lines.empty()?"":lines[0].c_str());
}

static SDL_GPUTexture *fake_texture(uintptr_t n) { return reinterpret_cast<SDL_GPUTexture *>(n*64); }

static void attachment_checks()
{
    SDL_GPUTexture *scene=fake_texture(1),*ordinary=fake_texture(2),*colour=fake_texture(3),*depth=fake_texture(4),*other=fake_texture(5);
    const SdlPairTextures none={},pair={scene,colour,depth};
    const SDL_GPULoadOp CLEAR=SDL_GPU_LOADOP_CLEAR,LOAD=SDL_GPU_LOADOP_LOAD,IGNORE=SDL_GPU_LOADOP_DONT_CARE;
    const SdlPassClear all={true,true,true,0x80ff3300,0.25f,7},split={false,false,false,0,1.0f,0},depthOnly={false,true,false,0,0.5f,0};
    const struct { const char *what; SdlPassTextures target; SdlPairTextures pair; SdlPassClear clear; bool stencil;
        SDL_GPUTexture *colour,*depth; SDL_GPULoadOp loads[3]; } rows[]={
        {"no pair, first pass",{scene,ordinary},none,all,true,scene,ordinary,{CLEAR,CLEAR,CLEAR}},
        {"no pair, split",{scene,ordinary},none,split,true,scene,ordinary,{LOAD,LOAD,LOAD}},
        {"no pair, no stencil",{scene,ordinary},none,all,false,scene,ordinary,{CLEAR,CLEAR,IGNORE}},
        {"no pair, depth alone",{nullptr,ordinary},none,depthOnly,true,nullptr,ordinary,{LOAD,CLEAR,LOAD}},
        {"pair, first pass",{scene,ordinary},pair,all,true,colour,depth,{CLEAR,CLEAR,CLEAR}},
        {"pair, split after a flush",{scene,ordinary},pair,split,true,colour,depth,{LOAD,LOAD,LOAD}},
        {"pair, depth clear",{scene,ordinary},pair,depthOnly,true,colour,depth,{LOAD,CLEAR,LOAD}},
        {"pair, no depth bound",{scene,nullptr},pair,split,true,colour,nullptr,{LOAD,LOAD,LOAD}},
        {"pair, another depth surface",{scene,other},pair,split,true,colour,depth,{LOAD,LOAD,LOAD}},
        {"pair, back buffer",{other,ordinary},pair,split,true,other,ordinary,{LOAD,LOAD,LOAD}}};
    for(const auto &row:rows) {
        const SdlPassAttachments got=Sdl_Pass_Attachments(row.target,row.pair,row.clear,row.stencil);
        CHECK(got.Colour.texture==row.colour&&got.Depth.texture==row.depth,"%s: textures",row.what);
        CHECK(got.Colour.load_op==row.loads[0]&&got.Depth.load_op==row.loads[1]&&got.Depth.stencil_load_op==row.loads[2],
            "%s: loads %d %d %d",row.what,got.Colour.load_op,got.Depth.load_op,got.Depth.stencil_load_op);
        CHECK(got.Colour.store_op==SDL_GPU_STOREOP_STORE,"%s: colour store %d",row.what,got.Colour.store_op);
        CHECK(got.Depth.store_op==SDL_GPU_STOREOP_STORE,"%s: depth store %d",row.what,got.Depth.store_op);
        CHECK(got.Depth.stencil_store_op==(row.stencil?SDL_GPU_STOREOP_STORE:SDL_GPU_STOREOP_DONT_CARE),
            "%s: stencil store %d",row.what,got.Depth.stencil_store_op);
        CHECK(!got.Colour.resolve_texture&&!got.Colour.cycle&&!got.Colour.cycle_resolve_texture&&!got.Depth.cycle,"%s: resolves or cycles",row.what);
        CHECK(got.Depth.clear_depth==row.clear.Z&&got.Depth.clear_stencil==row.clear.StencilValue,"%s: clears to %g and %u",
            row.what,got.Depth.clear_depth,got.Depth.clear_stencil);
    }
    const SDL_FColor cleared=Sdl_Pass_Attachments({scene,ordinary},pair,all,true).Colour.clear_color;
    CHECK(cleared.r==1.0f&&cleared.g==0.2f&&cleared.b==0.0f&&cleared.a==128/255.0f,"clears to %g %g %g %g",cleared.r,cleared.g,cleared.b,cleared.a);
    const SDL_GPUColorTargetInfo resolve=Sdl_Resolve_Attachment(pair);
    CHECK(resolve.texture==colour&&resolve.resolve_texture==scene,"the resolve's textures");
    CHECK(resolve.load_op==LOAD&&resolve.store_op==SDL_GPU_STOREOP_RESOLVE_AND_STORE,"the resolve loads %d, stores %d",resolve.load_op,resolve.store_op);
    CHECK(!resolve.cycle&&!resolve.cycle_resolve_texture,"the resolve cycles");
}

static void grant_checks()
{
    std::string error;
    SdlGpuFrame *frame=SdlGpuFrame::Create(nullptr,SIZE,SIZE,error);
    CHECK(frame,"frame: %s",error.c_str());
    if(!frame)return;
    const unsigned colour=SdlGpuFrame::Target_Format(),depth=frame->Depth_Format();
    const auto offered=[&](unsigned n) {
        const SDL_GPUSampleCount count=n==8?SDL_GPU_SAMPLECOUNT_8:n==4?SDL_GPU_SAMPLECOUNT_4:SDL_GPU_SAMPLECOUNT_2;
        return SDL_GPUTextureSupportsSampleCount(frame->Device(),SDL_GPUTextureFormat(colour),count)&&
            SDL_GPUTextureSupportsSampleCount(frame->Device(),SDL_GPUTextureFormat(depth),count);
    };
    for(unsigned asked:{0u,1u,2u,3u,4u,8u,16u}) {
        unsigned wanted=1;
        for(unsigned n=2;n<=8&&n<=asked;n*=2)if(offered(n))wanted=n;
        const unsigned got=frame->Grant_Samples(asked,colour,depth);
        CHECK(got==wanted,"asked %u: granted %u, wanted %u",asked,got,wanted);
    }
    CHECK(frame->Grant_Samples(16,colour,depth)>1,"no count above 1 for the frame's own formats");
    CHECK(frame->Grant_Samples(16,colour,SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM)==1,"granted with a colour format as depth");
    CHECK(frame->Grant_Samples(16,depth,depth)==1,"granted with a depth format as colour");
    std::printf("grant: colour %u depth %u, 16x asked gives %ux\n",colour,depth,frame->Grant_Samples(16,colour,depth));
    delete frame;
}

static void compile_all(std::vector<unsigned char> (&spirv)[SHADERS])
{
    for(int s=0;s<SHADERS;++s) {
        std::string log;
        CHECK(SDL3_Compile_HLSL_To_SPIRV(SOURCES[s],is_vertex(s),spirv[s],log),"shader %d: %s",s,log.c_str());
    }
}

static void open_kit(std::vector<unsigned char> (&spirv)[SHADERS])
{
    for(int s=0;s<SHADERS;++s) {
        std::string log;
        shaders[s]=SDL3_Create_Shader(device,spirv[s],is_vertex(s),log);
        CHECK(shaders[s],"shader %d: %s",s,log.c_str());
    }
    SDL_GPUSamplerCreateInfo info={};
    info.min_filter=info.mag_filter=SDL_GPU_FILTER_NEAREST;
    info.address_mode_u=info.address_mode_v=info.address_mode_w=SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sampler=SDL_CreateGPUSampler(device,&info);
    CHECK(sampler,"sampler: %s",SDL_GetError());
    SDL_GPUTransferBufferCreateInfo transfer={};
    transfer.usage=SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;transfer.size=TIMING_DRAWS*TIMING_EACH*3*sizeof(Vertex);
    uploadTransfer=SDL_CreateGPUTransferBuffer(device,&transfer);
    transfer.usage=SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;transfer.size=std::max(SIZE*SIZE,WIDE*LOW)*8;
    downloadTransfer=SDL_CreateGPUTransferBuffer(device,&transfer);
    CHECK(uploadTransfer&&downloadTransfer,"transfer buffers: %s",SDL_GetError());
}

static void close_kit()
{
    for(auto &p:pipelines)if(p.second)SDL_ReleaseGPUGraphicsPipeline(device,p.second);
    pipelines.clear();
    for(auto *&s:shaders){if(s)SDL_ReleaseGPUShader(device,s);s=nullptr;}
    if(sampler)SDL_ReleaseGPUSampler(device,sampler);
    if(uploadTransfer)SDL_ReleaseGPUTransferBuffer(device,uploadTransfer);
    if(downloadTransfer)SDL_ReleaseGPUTransferBuffer(device,downloadTransfer);
    sampler=nullptr;uploadTransfer=downloadTransfer=nullptr;
}

typedef std::vector<uint8_t> Picture;

// the scene's own colour texture with the back buffer's depth, as the post chain binds them
struct Stage
{
    SdlGpuFrame *frame=nullptr;
    SDL_GPUTextureFormat format=NONE;
    unsigned w=0,h=0;
    SdlTarget scene={},aside={};
    SDL_GPUTexture *copy=nullptr;
    Scene script;
    SDL_GPUBuffer *vertices=nullptr;
    Draw behind={},nearer={};

    unsigned texel() const { return format==COLOUR_FORMATS[2]?8:4; }
    bool open(SdlGpuFrame *owner,SDL_GPUTextureFormat f,float slope=0)
    {
        frame=owner;format=f;w=frame->Width();h=frame->Height();
        auto *colour=texture(format,COLOUR_USAGE,w,h),*other=texture(format,COLOUR_USAGE,w,h);
        copy=texture(format,COLOUR_USAGE,w,h);
        scene=SdlTarget{colour,frame->Back_Buffer_Target().Depth,w,h,frame->Depth_Format(),uint32_t(format)};
        aside=SdlTarget{other,nullptr,w,h,0,uint32_t(format)};
        script=depth_scene(slope);
        script.quad(20,18,50,42,0.7f,BLUE,State());
        State tested;tested.depthWrite=false;
        script.quad(0,0,64,64,0.65f,GREEN,tested);behind=script.draws.back();script.draws.pop_back();
        script.quad(0,0,20,20,0.1f,RED,State());nearer=script.draws.back();script.draws.pop_back();
        vertices=upload(script.vertices);
        CHECK(colour&&other&&copy&&vertices,"stage: %s",SDL_GetError());
        return colour&&other&&copy&&vertices;
    }
    // a sharp corner can cover samples and no pixel centre
    std::vector<bool> tips() const
    {
        std::vector<bool> tip(size_t(w)*h);
        for(const Vertex &v:script.vertices)
            tip[size_t(std::min(int((1.0f-v.y)*0.5f*h),int(h)-1))*w+std::min(int((v.x+1.0f)*0.5f*w),int(w)-1)]=true;
        return tip;
    }
    void close()
    {
        frame->Clear_Multisampled_Scene();
        frame->Flush();
        for(auto *t:{scene.Colour,aside.Colour,copy})if(t)frame->Release_After_Batch(t,nullptr);
        if(vertices)frame->Release_After_Batch(nullptr,vertices);
        frame->Flush();
    }
    SdlRecordedDraw packet() const
    {
        SdlRecordedDraw r={};
        r.Viewport[2]=float(w);r.Viewport[3]=float(h);r.Viewport[5]=1.0f;
        r.Scissor[2]=int(w);r.Scissor[3]=int(h);r.StencilReference=1;
        return r;
    }
    void draw(const SdlTarget &target,unsigned index,const State &state) { draw(target,script.draws[index],state); }
    void draw(const SdlTarget &target,const Draw &what,const State &state)
    {
        SdlRecordedDraw r=packet();
        r.Pipeline=pipeline(VS,state.alphaTested?PS_ALPHA:PS_COLOUR,SDL_GPUTextureFormat(SdlGpuFrame::Target_Colour_Format(target)),
            target.Depth?SDL_GPUTextureFormat(frame->Depth_Format()):NONE,Sdl_Sample_Count(frame->Target_Samples(target)),state);
        r.VertexBuffer=vertices;r.Count=what.count;r.First=what.first;
        frame->Set_Target(target);frame->Record_Draw(r);
    }
    void clear(uint32_t argb=0xff204060)
    {
        frame->Set_Target(scene);frame->Clear_Back_Buffer(true,true,true,argb,1.0f,0);
    }
    void play(unsigned from,unsigned to,bool rect=true)
    {
        for(unsigned i=from;i<to;++i) {
            draw(scene,i,script.draws[i].state);
            if(i==4&&rect)frame->Clear_Rect(24,20,12,10,true,true,true,0xff808000,0.9f,0);
        }
    }
    // the ordinary colour holds something else first, so a reader that misses the resolve shows it
    void all()
    {
        clear(0xffffffff);snapshot();
        clear();play(0,unsigned(script.draws.size()));
    }
    void snapshot()
    {
        const int32_t rect[4]={0,0,int(w),int(h)};
        frame->Record_Blit(scene.Colour,rect,copy,rect,false);
    }
    Picture kept(SDL_GPUTexture *source){return download(source,w,h,texel());}
    Picture picture()
    {
        snapshot();
        CHECK(frame->Flush(),"flush: %s",SDL_GetError());
        return kept(copy);
    }
    void sample_scene(bool vertexStage=false)
    {
        SdlRecordedDraw r=packet();
        State s;s.depthTest=s.depthWrite=false;
        r.Pipeline=pipeline(VS_FULL,PS_COPY,format,NONE,SDL_GPU_SAMPLECOUNT_1,s);
        r.Count=3;
        r.SamplerCount=1;r.Textures[0]=vertexStage?copy:scene.Colour;r.Samplers[0]=sampler;
        if(vertexStage){r.VertexSamplerCount=1;r.VertexTextures[0]=scene.Colour;r.VertexSamplers[0]=sampler;}
        frame->Set_Target(aside);frame->Record_Draw(r);
    }
};

static float channel_of(const Picture &p,unsigned texel,size_t pixel,int c)
{
    if(texel==4)return p[pixel*4+c]/255.0f;
    uint16_t bits;std::memcpy(&bits,&p[pixel*8+c*2],2);return half_to_float(bits);
}

static bool same_texel(const Picture &a,const Picture &b,unsigned texel,size_t p,size_t q)
{
    return !std::memcmp(&a[p*texel],&b[q*texel],texel);
}

static void check_same(const Stage &stage,const Picture &got,const Picture &wanted,const char *what,int n)
{
    unsigned bad=0,x=0,y=0;
    for(size_t i=0;i<size_t(stage.w)*stage.h;++i)
        if(!same_texel(got,wanted,stage.texel(),i,i)) {
            if(!bad){x=i%stage.w;y=i/stage.w;}
            if(bad++<8) {
                std::printf("  (%u,%u):",unsigned(i%stage.w),unsigned(i/stage.w));
                for(unsigned b=0;b<stage.texel();++b)std::printf(" %02x",got[i*stage.texel()+b]);
                std::printf(", wanted");
                for(unsigned b=0;b<stage.texel();++b)std::printf(" %02x",wanted[i*stage.texel()+b]);
                std::printf("\n");
            }
        }
    CHECK(!bad,"%s, format %d %dx: %u pixels differ, first (%u,%u)",what,stage.format,n,bad,x,y);
}

static void check_edges(const Stage &stage,const Picture &single,const Picture &multi,const char *what,int n)
{
    const int w=int(stage.w),h=int(stage.h);const unsigned texel=stage.texel();
    unsigned interior=0,wrong=0,averaged=0,outside=0;
    const std::vector<bool> tip=stage.tips();
    for(int y=0;y<h;++y)for(int x=0;x<w;++x) {
        const size_t i=size_t(y)*w+x;
        bool flat=!tip[i];
        float low[4],high[4];
        for(int c=0;c<4;++c)low[c]=high[c]=channel_of(single,texel,i,c);
        for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx) {
            const size_t other=size_t(std::min(std::max(y+dy,0),h-1))*w+std::min(std::max(x+dx,0),w-1);
            if(!same_texel(single,single,texel,i,other))flat=false;
            for(int c=0;c<4;++c) {
                const float v=channel_of(single,texel,other,c);
                low[c]=std::min(low[c],v);high[c]=std::max(high[c],v);
            }
        }
        const bool same=same_texel(single,multi,texel,i,i);
        if(flat){++interior;if(!same)++wrong;continue;}
        if(same)continue;
        ++averaged;
        for(int c=0;c<4;++c) {
            const float v=channel_of(multi,texel,i,c);
            if(v<low[c]-0.005f||v>high[c]+0.005f){++outside;break;}
        }
    }
    CHECK(interior>500&&!wrong,"%s, format %d %dx: %u of %u interior pixels differ from single-sample",what,stage.format,n,wrong,interior);
    CHECK(averaged>40,"%s, format %d %dx: only %u averaged edge pixels",what,stage.format,n,averaged);
    CHECK(outside*10<averaged,"%s, format %d %dx: %u of %u edge pixels outside their neighbours",what,stage.format,n,outside,averaged);
}

static bool hold(Stage &stage,unsigned n)
{
    const unsigned held=stage.frame->Set_Multisampled_Scene(stage.scene,n);
    CHECK(held==n,"format %d asked %ux: held %u",stage.format,n,held);
    SdlTarget bare=stage.scene;bare.Depth=nullptr;
    CHECK(stage.frame->Target_Samples(stage.scene)==n&&stage.frame->Target_Samples(bare)==n,"%ux scene reports %u, without depth %u",
        n,stage.frame->Target_Samples(stage.scene),stage.frame->Target_Samples(bare));
    CHECK(stage.frame->Target_Samples(stage.aside)==1&&stage.frame->Target_Samples(stage.frame->Back_Buffer_Target())==1,
        "a target that is not the scene is multisampled");
    return held==n;
}

struct Expected { Picture whole,cleared,bare,patched; };
static const int32_t PATCH_FROM[4]={0,0,20,16},PATCH_TO[4]={10,12,20,16};

static void bare_draw(Stage &stage,SDL_GPUTexture *depth)
{
    State s=stage.script.draws[BLENDED].state;s.depthTest=false;
    SdlTarget target=stage.scene;target.Depth=depth;
    stage.clear();stage.play(0,2);stage.draw(target,BLENDED,s);
}

static void patched_draws(Stage &stage,bool readFirst)
{
    stage.frame->Set_Target(stage.aside);
    stage.frame->Clear_Back_Buffer(true,false,false,0xff3366cc,1.0f,0);
    stage.clear();stage.play(0,3);
    if(readFirst)stage.snapshot();
    stage.frame->Record_Blit(stage.aside.Colour,PATCH_FROM,stage.scene.Colour,PATCH_TO,false);
}

static Expected single_sample(Stage &stage)
{
    Expected e;
    stage.all();e.whole=stage.picture();
    stage.clear(0xff10a0c0);e.cleared=stage.picture();
    bare_draw(stage,nullptr);e.bare=stage.picture();
    patched_draws(stage,false);stage.play(7,8);e.patched=stage.picture();
    return e;
}

static void reader_checks(Stage &stage,const Expected &single,int n)
{
    SdlGpuFrame &frame=*stage.frame;
    const unsigned total=unsigned(stage.script.draws.size());
    if(!hold(stage,n))return;
    stage.all();
    const Picture whole=stage.picture();
    check_edges(stage,single.whole,whole,"the scene",n);

    stage.clear();stage.play(0,BLENDED);stage.snapshot();stage.play(BLENDED,total);
    check_same(stage,stage.picture(),whole,"a reader in the middle",n);
    stage.clear();stage.play(0,BLENDED);
    const Picture before=stage.picture();
    CHECK(before!=whole,"the draws after the reader changed nothing");
    stage.play(BLENDED,total);
    check_same(stage,stage.picture(),whole,"a reader and a flush in the middle",n);

    stage.clear();stage.play(0,FIRST_DRAWS);
    CHECK(frame.Flush(),"flush: %s",SDL_GetError());
    stage.play(FIRST_DRAWS,total);
    check_same(stage,stage.picture(),whole,"two flushes",n);

    if(stage.format==SdlGpuFrame::Target_Format()) {
        stage.clear();stage.play(0,BLENDED);
        SDL_GPUTexture *background=frame.Water_Background(stage.scene);
        CHECK(background,"no water background");
        stage.play(BLENDED,total);
        check_same(stage,stage.picture(),whole,"drawn after the water background",n);
        if(background)check_same(stage,stage.kept(background),before,"the water background",n);

        stage.all();
        Picture read;
        CHECK(frame.Read_Back(stage.scene.Colour,stage.w,stage.h,read)&&read.size()==whole.size(),"Read_Back: %s",SDL_GetError());
        if(read.size()==whole.size())check_same(stage,read,whole,"Read_Back",n);
    }

    stage.all();
    CHECK(frame.Capture_Scene_Colour(stage.scene,stage.copy),"capture: %s",SDL_GetError());
    check_same(stage,stage.kept(stage.copy),whole,"Capture_Scene_Colour",n);

    stage.all();stage.sample_scene();stage.clear();
    CHECK(frame.Flush(),"flush: %s",SDL_GetError());
    check_same(stage,stage.kept(stage.aside.Colour),whole,"a draw that samples the scene",n);

    stage.clear(0xff10a0c0);
    check_same(stage,stage.picture(),single.cleared,"a clear with no draw",n);
    stage.all();frame.Flush();
    stage.clear(0xff10a0c0);frame.Flush();
    check_same(stage,stage.picture(),single.cleared,"a clear alone in its flush",n);

    bare_draw(stage,nullptr);
    const Picture bare=stage.picture();
    check_edges(stage,single.bare,bare,"no depth attached",n);
    auto *created=texture(SDL_GPUTextureFormat(frame.Depth_Format()),DEPTH_USAGE,stage.w,stage.h);
    CHECK(created,"depth: %s",SDL_GetError());
    if(created) {
        bare_draw(stage,created);
        check_same(stage,stage.picture(),bare,"another depth surface",n);
        SDL_ReleaseGPUTexture(device,created);
    }

    stage.clear();stage.play(0,3);
    const Picture unpatched=stage.picture();
    for(bool readFirst:{false,true}) {
        patched_draws(stage,readFirst);
        const Picture patched=stage.picture();
        unsigned lost=0,spilled=0;
        for(unsigned y=0;y<stage.h;++y)for(unsigned x=0;x<stage.w;++x) {
            const size_t i=size_t(y)*stage.w+x;
            const bool inside=int(x)>=PATCH_TO[0]&&int(x)<PATCH_TO[0]+PATCH_TO[2]&&int(y)>=PATCH_TO[1]&&int(y)<PATCH_TO[1]+PATCH_TO[3];
            if(inside&&!same_texel(patched,single.patched,stage.texel(),i,size_t(PATCH_TO[1])*stage.w+PATCH_TO[0]))++lost;
            if(!inside&&!same_texel(patched,unpatched,stage.texel(),i,i))++spilled;
        }
        CHECK(!lost&&!spilled,"a blit into the scene%s, format %d %dx: %u pixels lost, %u changed outside it",
            readFirst?" after a reader":"",stage.format,n,lost,spilled);
        patched_draws(stage,readFirst);stage.play(7,8);
        check_edges(stage,single.patched,stage.picture(),"a draw after a blit into the scene",n);
    }

    stage.all();
    frame.Clear_Multisampled_Scene();
    stage.all();
    if(!hold(stage,n))return;
    CHECK(!frame.Has_Pending_Work(),"draws built for one sample are still waiting");
    check_same(stage,stage.picture(),single.whole,"drawn before the pair was set",n);
    stage.all();
    frame.Clear_Multisampled_Scene();
    CHECK(frame.Target_Samples(stage.scene)==1,"still %u samples after the pair is removed",frame.Target_Samples(stage.scene));
    check_same(stage,stage.picture(),whole,"the pair removed",n);
    if(!hold(stage,n))return;
    bare_draw(stage,nullptr);
    frame.Clear_Multisampled_Scene();
    hold(stage,n);
    State none;none.depthTest=none.depthWrite=false;
    stage.draw(stage.scene,7,none);
    const Picture over=stage.picture();
    unsigned kept=0;
    for(size_t i=0;i<size_t(stage.w)*stage.h;++i)if(same_texel(over,bare,stage.texel(),i,i))++kept;
    CHECK(kept>stage.w*stage.h/2&&over!=bare,"a pair made over a picture kept %u of its pixels",kept);
}

static std::vector<float> scene_depth(Stage &stage)
{
    std::vector<float> depth;
    const bool read=stage.frame->Read_Depth(stage.scene.Depth,stage.w,stage.h,depth);
    CHECK(read&&depth.size()==size_t(stage.w)*stage.h,"Read_Depth: %zu texels, %s",depth.size(),SDL_GetError());
    depth.resize(size_t(stage.w)*stage.h);
    return depth;
}

static std::vector<float> kept_depth(const Stage &stage,SDL_GPUTexture *source)
{
    std::vector<float> depth(size_t(stage.w)*stage.h);
    CHECK(source,"no captured depth");
    if(source) {
        const auto bytes=download(source,stage.w,stage.h,4);
        std::memcpy(depth.data(),bytes.data(),bytes.size());
    }
    return depth;
}

static Picture back_buffer(Stage &stage)
{
    const int32_t rect[4]={0,0,int(stage.w),int(stage.h)};
    stage.frame->Record_Blit(stage.frame->Back_Buffer(),rect,stage.copy,rect,false);
    CHECK(stage.frame->Flush(),"flush: %s",SDL_GetError());
    return stage.kept(stage.copy);
}

static void clear_back(Stage &stage)
{
    stage.frame->Set_Target(stage.frame->Back_Buffer_Target());
    stage.frame->Clear_Back_Buffer(true,true,true,0xff000000,1.0f,0);
}

struct DepthRuns { std::vector<float> early,late,overlaid; Picture back; };
static const unsigned EARLY=5;

// the frame's order: the back buffer cleared, the scene, a reader of its colour, then draws over it
static DepthRuns depth_run(Stage &stage)
{
    SdlGpuFrame &frame=*stage.frame;
    const SdlTarget back=frame.Back_Buffer_Target();
    DepthRuns run;
    clear_back(stage);stage.clear();stage.play(0,EARLY);
    run.early=scene_depth(stage);
    clear_back(stage);stage.clear();stage.play(0,unsigned(stage.script.draws.size()));stage.sample_scene();
    frame.Write_Back_Scene_Depth();
    stage.draw(back,stage.behind,stage.behind.state);
    run.back=back_buffer(stage);
    run.late=scene_depth(stage);
    stage.draw(back,stage.nearer,stage.nearer.state);
    run.overlaid=scene_depth(stage);
    return run;
}

static void check_depth(const Stage &stage,const std::vector<float> &got,const std::vector<float> &wanted,const char *what,int n)
{
    char line[128];std::snprintf(line,sizeof(line),"%s, format %d %dx",what,stage.format,n);
    bool ok=true;
    const std::vector<bool> tips=stage.tips();
    compare_sample0(got,wanted,line,ok,stage.w,stage.h,&tips);
}

static void depth_checks(Stage &stage,const DepthRuns &single,int n)
{
    SdlGpuFrame &frame=*stage.frame;
    const SdlTarget back=frame.Back_Buffer_Target();
    const unsigned total=unsigned(stage.script.draws.size());
    const struct { float z; const char *what; } areas[]={{0.5f,"alpha-tested"},{0.4f,"stencil-tested"},{0.9f,"rectangle-cleared"},{1.0f,"cleared"}};
    for(const auto &area:areas) {
        unsigned texels=0;
        for(float z:single.early)if(std::fabs(z-area.z)<1e-5f)++texels;
        CHECK(texels>40,"%u %s texels",texels,area.what);
    }
    if(!hold(stage,n))return;
    const uint64_t reads=frame.Sample_Depth_Reads();
    const DepthRuns run=depth_run(stage);
    CHECK(frame.Sample_Depth_Reads()==reads+1,"%d reads of the pair's depth, wanted the one before the write-back",int(frame.Sample_Depth_Reads()-reads));
    check_depth(stage,run.early,single.early,"Read_Depth",n);
    check_depth(stage,run.late,single.late,"Read_Depth after the write-back",n);
    check_depth(stage,run.overlaid,single.overlaid,"Read_Depth after a draw over the scene",n);
    unsigned hidden=0,visible=0,wrong=0;
    const std::vector<bool> tips=stage.tips();
    for(int y=1;y<int(stage.h)-1;++y)for(int x=1;x<int(stage.w)-1;++x) {
        const size_t i=size_t(y)*stage.w+x;
        bool flat=!tips[i];
        for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx)if(single.late[i+dy*int(stage.w)+dx]!=single.late[i])flat=false;
        if(!flat)continue;
        const bool shown=channel_of(run.back,stage.texel(),i,1)>0.5f;
        ++(shown?visible:hidden);
        if(shown!=(single.late[i]>=0.65f)||!same_texel(run.back,single.back,stage.texel(),i,i))++wrong;
    }
    CHECK(!wrong&&hidden>200&&visible>200,"over the scene, format %d %dx: %u texels wrong, %u hidden, %u visible",stage.format,n,wrong,hidden,visible);

    for(bool viaBack:{false,true}) {
        const SdlTarget source=viaBack?back:stage.scene;
        clear_back(stage);stage.clear();stage.play(0,EARLY);
        frame.Prepare_Water_Snapshot(source,false,true);
        stage.play(EARLY,total);
        CHECK(frame.Flush(),"flush: %s",SDL_GetError());
        uint64_t serial=0;
        check_depth(stage,kept_depth(stage,frame.Ready_Scene_Depth(source,serial)),single.early,viaBack?"a snapshot for the back buffer":"a water snapshot",n);
    }
    auto *captured=texture(SDL_GPU_TEXTUREFORMAT_R32_FLOAT,COLOUR_USAGE,stage.w,stage.h);
    clear_back(stage);stage.clear();stage.play(0,EARLY);
    CHECK(captured&&frame.Capture_Scene_Depth(stage.scene,captured),"capture: %s",SDL_GetError());
    check_depth(stage,kept_depth(stage,captured),single.early,"Capture_Scene_Depth",n);
    if(captured)SDL_ReleaseGPUTexture(device,captured);

    State mask=stage.script.draws[2].state,inside;
    mask.depthTest=false;inside.depthTest=inside.depthWrite=false;inside.stencil=STENCIL_EQUAL;
    clear_back(stage);stage.draw(back,2,mask);stage.draw(back,stage.behind,inside);
    const Picture masked=back_buffer(stage);
    clear_back(stage);const Picture empty=back_buffer(stage);
    stage.draw(back,2,mask);stage.clear();stage.play(0,total);
    frame.Write_Back_Scene_Depth();
    stage.draw(back,stage.behind,inside);
    check_same(stage,back_buffer(stage),masked,"the ordinary stencil after the write-back",n);
    CHECK(masked!=empty,"the stencil let nothing through");

    std::string error;SdlTarget sun={};
    CHECK(frame.Sun_Shadow_Target(32,sun,error),"sun: %s",error.c_str());
    stage.clear();stage.play(0,EARLY);
    frame.Set_Target(sun);frame.Clear_Back_Buffer(false,true,false,0,0.375f,0);
    std::vector<float> shadow;
    const uint64_t before=frame.Sample_Depth_Reads();
    CHECK(frame.Read_Depth(sun.Depth,32,32,shadow)&&shadow.size()==1024&&std::all_of(shadow.begin(),shadow.end(),[](float z){return z==0.375f;}),
        "the sun's depth reads %g",shadow.empty()?-1.0f:shadow[0]);
    CHECK(frame.Sample_Depth_Reads()==before,"the sun's depth was read as multisampled");

    clear_back(stage);stage.clear();stage.play(0,EARLY);
    frame.Clear_Multisampled_Scene();
    check_depth(stage,scene_depth(stage),single.early,"the pair removed",n);
    CHECK(frame.Flush(),"flush: %s",SDL_GetError());
    frame.Write_Back_Scene_Depth();
    CHECK(!frame.Has_Pending_Work(),"a write-back recorded without a pair");
}

static void slope_checks(SdlGpuFrame *frame,const std::vector<float> &surfaces,int c)
{
    const int n=samples_of(COUNTS[c]);
    Stage stage;
    if(!stage.open(frame,COLOUR_FORMATS[1],0.1f))return;
    stage.clear();stage.play(0,EARLY,false);
    const auto centre=scene_depth(stage);
    if(hold(stage,unsigned(n))) {
        stage.clear();stage.play(0,EARLY,false);
        check_sample0_position(surfaces,centre,scene_depth(stage),SAMPLE0_X[c],"the frame's Read_Depth",n);
        frame->Write_Back_Scene_Depth();
        check_sample0_position(surfaces,centre,scene_depth(stage),SAMPLE0_X[c],"the frame's write-back",n);
    }
    stage.close();
}

// the values tell a lost readback (zeros, the fill, a shifted page) from stale depth
static size_t tell_depth(const Stage &stage,const std::vector<float> &got,const std::vector<float> &wanted)
{
    size_t wrong=0;
    for(size_t i=0;i<got.size();++i) {
        const float want=i<wanted.size()?wanted[i]:1.0f;
        if(got[i]==want||wrong++>=8)continue;
        uint32_t bits;std::memcpy(&bits,&got[i],4);
        std::printf("  (%u,%u): %.9g (0x%08x), wanted %.9g\n",unsigned(i%stage.w),unsigned(i/stage.w),got[i],bits,want);
    }
    return wrong;
}

static void failed_submit_checks(Stage &stage,int n)
{
    SdlGpuFrame &frame=*stage.frame;
    if(!hold(stage,n))return;
    stage.all();
    const Picture whole=stage.picture();
    const auto drawn=[&]{stage.all();CHECK(frame.Flush(),"flush: %s",SDL_GetError());};
    const auto still=[&](const char *what){check_same(stage,stage.picture(),whole,what,n);};
    drawn();stage.snapshot();frame.Fail_Submit_For_Test(1);
    CHECK(!frame.Flush(),"the flush was not refused");
    still("after a failed flush");
    drawn();frame.Fail_Submit_For_Test(1);
    CHECK(!frame.Capture_Scene_Colour(stage.scene,stage.copy),"the capture was not refused");
    still("after a failed capture");
    if(stage.format==SdlGpuFrame::Target_Format()) {
        Picture read;
        drawn();frame.Fail_Submit_For_Test(2);
        CHECK(!frame.Read_Back(stage.scene.Colour,stage.w,stage.h,read),"the read was not refused");
        still("after a failed Read_Back");
    }
    clear_back(stage);stage.clear();stage.play(0,EARLY);
    const auto wanted=scene_depth(stage);
    clear_back(stage);frame.Flush();
    frame.Write_Back_Scene_Depth();frame.Fail_Submit_For_Test(1);
    CHECK(!frame.Flush(),"the flush was not refused");
    const size_t kept=tell_depth(stage,scene_depth(stage),wanted);
    CHECK(!kept,"%dx: the depth after a failed write-back, %zu texels",n,kept);
    frame.Write_Back_Scene_Depth();
    CHECK(frame.Flush(),"flush: %s",SDL_GetError());
    const size_t again=tell_depth(stage,scene_depth(stage),wanted);
    CHECK(!again,"%dx: the depth written back again, %zu texels",n,again);
}

static void stale_checks(Stage &stage,int n)
{
    SdlGpuFrame &frame=*stage.frame;
    if(!hold(stage,n))return;
    const auto resolves=[&]{
        const uint64_t start=frame.Scene_Resolves();
        stage.sample_scene();
        CHECK(frame.Flush(),"flush: %s",SDL_GetError());
        return unsigned(frame.Scene_Resolves()-start);
    };
    const auto clear=[&](bool colour){frame.Set_Target(stage.scene);frame.Clear_Back_Buffer(colour,true,true,0xff112233,1.0f,0);};
    const auto rect=[&](bool colour){frame.Set_Target(stage.scene);frame.Clear_Rect(4,4,20,20,colour,true,true,0xff445566,0.5f,0);};
    stage.clear();stage.play(0,BLENDED);CHECK(resolves()==1,"%dx: a drawn scene",n);
    clear(false);CHECK(resolves()==0,"%dx: a depth clear cost a resolve",n);
    rect(false);CHECK(resolves()==0,"%dx: a depth rectangle cost a resolve",n);
    clear(true);CHECK(resolves()==1,"%dx: a colour clear was not resolved",n);
    rect(true);CHECK(resolves()==1,"%dx: a colour rectangle was not resolved",n);
    clear(false);stage.draw(stage.scene,0,stage.script.draws[0].state);
    CHECK(resolves()==1,"%dx: a draw after a depth clear was not resolved",n);
}

// a frame that ends without a write-back owes the next one no depth, whether the pair goes first or a reader comes first
static void present_checks(Stage &stage,int n)
{
    SdlGpuFrame &frame=*stage.frame;
    auto *shown=texture(SDL_GPUTextureFormat(SdlGpuFrame::Target_Format()),COLOUR_USAGE,stage.w,stage.h);
    for(int to=0;to<2;++to)for(int drop=0;drop<2;++drop) {
        if(!hold(stage,n))break;
        clear_back(stage);stage.clear();stage.play(0,EARLY);
        CHECK(to?frame.Present_To(shown,stage.w,stage.h,nullptr):frame.Present(nullptr),"present: %s",SDL_GetError());
        clear_back(stage);
        if(drop)frame.Clear_Multisampled_Scene();
        const size_t wrong=tell_depth(stage,scene_depth(stage),{});
        CHECK(!wrong,"%dx %s, %s: %zu texels keep the last frame's depth",n,to?"Present_To":"Present",drop?"the pair dropped":"a reader",wrong);
    }
    // the same when no command buffer can be had for the present
    for(int to=0;to<2;++to) {
        if(!hold(stage,n))break;
        clear_back(stage);stage.clear();stage.play(0,EARLY);CHECK(frame.Flush(),"flush: %s",SDL_GetError());
        frame.Fail_Acquire_For_Test();
        CHECK(!(to?frame.Present_To(shown,stage.w,stage.h,nullptr):frame.Present(nullptr)),"the present was not refused");
        clear_back(stage);
        const size_t wrong=tell_depth(stage,scene_depth(stage),{});
        CHECK(!wrong,"%dx %s refused: %zu texels keep the last frame's depth",n,to?"Present_To":"Present",wrong);
    }
    // nor does the next frame's clear of the pair count as drawn into
    if(hold(stage,n)) {
        clear_back(stage);stage.clear();stage.play(0,EARLY);
        CHECK(frame.Present(nullptr),"present: %s",SDL_GetError());
        frame.Set_Target(stage.scene);frame.Clear_Back_Buffer(false,true,true,0,1.0f,0);
        frame.Set_Target(frame.Back_Buffer_Target());frame.Clear_Back_Buffer(false,true,true,0,0.5f,0);
        const std::vector<float> half(size_t(stage.w)*stage.h,0.5f);
        const std::vector<float> got=scene_depth(stage);
        float off=0;
        for(float depth:got)off=std::max(off,std::abs(depth-0.5f));
        CHECK(off<1e-6f,"%dx: a cleared pair was read over the ordinary depth, off by %g",n,off);
    }
    if(shown)SDL_ReleaseGPUTexture(device,shown);
}

static void changed_count_checks(Stage &stage,const DepthRuns &single,int n)
{
    SdlGpuFrame &frame=*stage.frame;
    if(!hold(stage,n))return;
    clear_back(stage);stage.clear();stage.play(0,EARLY);
    const unsigned other=n==2?4:2;
    CHECK(frame.Set_Multisampled_Scene(stage.scene,other)==other,"%dx to %ux was not granted",n,other);
    check_depth(stage,scene_depth(stage),single.early,"after a count change",n);
}

static void owed_again_checks(Stage &stage,const DepthRuns &single,int n)
{
    SdlGpuFrame &frame=*stage.frame;
    if(!hold(stage,n))return;
    clear_back(stage);stage.clear();stage.play(0,1);
    frame.Write_Back_Scene_Depth();
    CHECK(frame.Flush(),"flush: %s",SDL_GetError());
    stage.play(1,EARLY);
    check_depth(stage,scene_depth(stage),single.early,"a draw after the write-back",n);
}

static void grant_cache_checks(SdlGpuFrame &frame)
{
    const unsigned small=SdlGpuFrame::Target_Format(),wide=COLOUR_FORMATS[2],depth=frame.Depth_Format();
    const uint64_t start=frame.Sample_Probes();
    const auto probes=[&]{return int(frame.Sample_Probes()-start);};
    const unsigned most=frame.Grant_Samples(16,small,depth);
    for(int i=0;i<3;++i)CHECK(frame.Grant_Samples(16,small,depth)==most,"a second grant differs");
    CHECK(probes()==1,"%d probes for one question",probes());
    CHECK(frame.Grant_Samples(2,small,depth)==std::min(most,2u)&&probes()==2,"another count: %d probes",probes());
    CHECK(frame.Grant_Samples(1,small,depth)==1&&frame.Grant_Samples(0,small,depth)==1&&probes()==2,"nothing asked: %d probes",probes());
    Stage stage;
    if(!stage.open(&frame,COLOUR_FORMATS[2]))return;
    CHECK(frame.Scene_Samples()==1,"%u samples with no pair",frame.Scene_Samples());
    const unsigned held=frame.Set_Multisampled_Scene(stage.scene,16);
    CHECK(frame.Scene_Samples()==held&&held>1,"held %u, the frame says %u",held,frame.Scene_Samples());
    CHECK(probes()==3,"a float scene: %d probes",probes());
    CHECK(frame.Grant_Samples(16,wide,depth)==held&&probes()==3,"the float scene was granted for another format: %d probes",probes());
    for(int i=0;i<3;++i){frame.Clear_Multisampled_Scene();frame.Set_Multisampled_Scene(stage.scene,16);}
    CHECK(probes()==3,"set again: %d probes",probes());
    CHECK(frame.Grant_Samples(16,small,SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM)==1&&frame.Grant_Samples(16,small,depth)==most,
        "one depth format's grant given for another");
    stage.close();
    CHECK(frame.Scene_Samples()==1,"%u samples after the pair is removed",frame.Scene_Samples());
}

static void resolve_count_checks(Stage &stage,int n)
{
    SdlGpuFrame &frame=*stage.frame;
    if(!hold(stage,n))return;
    State flat;flat.depthTest=flat.depthWrite=false;
    const auto eight=[&](bool split) {
        stage.clear();
        for(unsigned i=0;i<8;++i) {
            stage.draw(stage.scene,i%2?7:0,stage.script.draws[0].state);
            if(split)stage.draw(stage.aside,0,flat);
        }
    };
    uint64_t start=frame.Scene_Resolves();
    eight(true);
    CHECK(frame.Flush(),"flush: %s",SDL_GetError());
    CHECK(frame.Scene_Resolves()==start,"%dx: %d resolves with no reader",n,int(frame.Scene_Resolves()-start));
    start=frame.Scene_Resolves();
    eight(true);
    const Picture split=stage.picture();
    CHECK(frame.Scene_Resolves()-start==1,"%dx: %d resolves for eight passes and one reader",n,int(frame.Scene_Resolves()-start));
    stage.sample_scene();
    CHECK(frame.Flush(),"flush: %s",SDL_GetError());
    CHECK(frame.Scene_Resolves()-start==1,"%dx: %d resolves after a second reader",n,int(frame.Scene_Resolves()-start));
    std::printf("resolves %dx: %d for eight scene passes and two readers\n",n,int(frame.Scene_Resolves()-start));
    eight(false);
    check_same(stage,stage.picture(),split,"eight passes and one",n);
    start=frame.Scene_Resolves();
    eight(false);stage.sample_scene(true);
    CHECK(frame.Flush(),"flush: %s",SDL_GetError());
    CHECK(frame.Scene_Resolves()-start==1,"%dx: %d resolves for a vertex texture",n,int(frame.Scene_Resolves()-start));
}

static void back_buffer_checks(SdlGpuFrame &frame,unsigned n)
{
    Stage stage;
    if(!stage.open(&frame,SDL_GPUTextureFormat(SdlGpuFrame::Target_Format())))return;
    SDL_GPUTexture *own=stage.scene.Colour;
    stage.scene=frame.Back_Buffer_Target();
    stage.all();
    const Picture single=stage.picture();
    CHECK(frame.Set_Multisampled_Scene(stage.scene,n)==n,"the back buffer as the scene");
    stage.all();
    const Picture whole=stage.picture();
    check_edges(stage,single,whole,"the back buffer",n);
    for(bool identity:{true,false}) {
        uint16_t ramp[3][256];
        for(auto &channel:ramp)for(int i=0;i<256;++i)channel[i]=uint16_t(i*257);
        if(!identity)ramp[0][3]=0;
        stage.all();
        CHECK(frame.Present_To(own,stage.w,stage.h,ramp),"present: %s",SDL_GetError());
        check_same(stage,stage.kept(own),whole,identity?"presented":"presented through a ramp",n);
        check_same(stage,stage.kept(frame.Front_Copy()),whole,"the front copy",n);
    }
    for(int kind=0;kind<3;++kind) {
        static const char *const NAMES[]={"after a failed Present_To","after a failed Present","after a failed offscreen Present"};
        if(kind==2)frame.Set_Offscreen_Presents(0);
        stage.all();frame.Flush();
        frame.Fail_Submit_For_Test(1);
        CHECK(!(kind?frame.Present(nullptr):frame.Present_To(own,stage.w,stage.h,nullptr)),"%s: it was not refused",NAMES[kind]);
        check_same(stage,stage.picture(),whole,NAMES[kind],n);
    }
    Picture upload(single);
    std::reverse(upload.begin(),upload.end());
    stage.all();frame.Flush();
    CHECK(frame.Upload_Back_Buffer(upload),"upload: %s",SDL_GetError());
    check_same(stage,stage.picture(),upload,"uploaded into the back buffer",n);
    frame.Clear_Multisampled_Scene();
    stage.scene.Colour=own;
    stage.close();
}

static std::vector<std::string> stateLines;

static void allocation_checks(SdlGpuFrame &frame,unsigned highest)
{
    Stage stage;
    if(!stage.open(&frame,SDL_GPUTextureFormat(SdlGpuFrame::Target_Format())))return;
    stage.all();
    const Picture single=stage.picture();
    SDL_LogOutputFunction output=nullptr;void *userdata=nullptr;
    SDL_GetLogOutputFunction(&output,&userdata);
    SDL_SetLogOutputFunction([](void *,int,SDL_LogPriority,const char *message){stateLines.push_back(message);},nullptr);
    frame.Clear_Multisampled_Scene();stateLines.clear();

    frame.Fail_Scene_Samples_For_Test(highest);
    uint64_t start=frame.Scene_Pair_Attempts();
    const unsigned lower=highest/2;
    unsigned held=frame.Set_Multisampled_Scene(stage.scene,16);
    bool refused=false;
    CHECK(held==lower&&frame.Target_Samples(stage.scene)==lower,"with %ux failing: held %u",highest,held);
    const uint64_t expected=lower>1?2:1;
    CHECK(frame.Scene_Pair_Attempts()-start==expected,"%d allocations tried",int(frame.Scene_Pair_Attempts()-start));
    for(int i=0;i<3;++i)held=frame.Set_Multisampled_Scene(stage.scene,16);
    CHECK(held==lower&&frame.Scene_Pair_Attempts()-start==expected,"asked again: held %u, %d allocations tried",held,int(frame.Scene_Pair_Attempts()-start));
    char line[96];
    std::snprintf(line,sizeof(line),"SdlGpuFrame: scene multisampling %ux (asked 16x)",lower);
    CHECK(stateLines.size()==1&&stateLines[0]==line,"%d state lines, first '%s', wanted '%s'",int(stateLines.size()),
        stateLines.empty()?"":stateLines[0].c_str(),line);
    stage.all();
    if(lower>1)check_edges(stage,single,stage.picture(),"after a failed allocation",lower);

    frame.Clear_Multisampled_Scene();
    frame.Fail_Scene_Samples_For_Test(2);
    held=frame.Set_Multisampled_Scene(stage.scene,16,&refused);
    CHECK(held==1&&frame.Target_Samples(stage.scene)==1,"with every count failing: held %u",held);
    CHECK(refused,"every count failing was not told as a refusal");
    start=frame.Scene_Pair_Attempts();stateLines.clear();
    for(int i=0;i<3;++i)held=frame.Set_Multisampled_Scene(stage.scene,16);
    CHECK(held==1&&frame.Scene_Pair_Attempts()==start&&stateLines.empty(),"every count failed before: %d tried again, %d lines",
        int(frame.Scene_Pair_Attempts()-start),int(stateLines.size()));
    stage.all();
    check_same(stage,stage.picture(),single,"every count failed",1);

    frame.Fail_Scene_Samples_For_Test(0);
    CHECK(frame.Resize(frame.Width(),frame.Height()),"resize: %s",SDL_GetError());
    stage.scene.Depth=frame.Back_Buffer_Target().Depth;
    held=frame.Set_Multisampled_Scene(stage.scene,16);
    CHECK(held==highest,"after a resize: held %u, wanted %u",held,highest);

    frame.Clear_Multisampled_Scene();
    frame.Fail_Pair_Start_For_Test(true);
    start=frame.Scene_Pair_Attempts();refused=false;
    for(int i=0;i<6;++i)held=frame.Set_Multisampled_Scene(stage.scene,16,&refused);
    const uint64_t rungs=highest>=8?3:highest>=4?2:1;
    CHECK(held==1&&refused&&frame.Scene_Pair_Attempts()-start==rungs,"a pair that never starts: held %u, refused %d, %d tried",
        held,int(refused),int(frame.Scene_Pair_Attempts()-start));
    frame.Fail_Pair_Start_For_Test(false);
    CHECK(frame.Resize(frame.Width(),frame.Height()),"resize: %s",SDL_GetError());
    stage.scene.Depth=frame.Back_Buffer_Target().Depth;
    held=frame.Set_Multisampled_Scene(stage.scene,16);
    CHECK(held==highest,"started again after a resize: held %u, wanted %u",held,highest);

    stage.all();
    const Picture whole=stage.picture();
    if(highest>2) {
        CHECK(frame.Set_Multisampled_Scene(stage.scene,2)==2,"stepping down to 2x");
        frame.Fail_Scene_Samples_For_Test(4);
        stage.all();
        const Picture two=stage.picture();
        CHECK(two!=whole,"2x and %ux give one picture",highest);
        stage.all();
        start=frame.Scene_Pair_Attempts();
        held=frame.Set_Multisampled_Scene(stage.scene,4);
        CHECK(held==2&&frame.Scene_Pair_Attempts()-start==3,"4x failed with and without the 2x pair: held %u, %d tried",held,int(frame.Scene_Pair_Attempts()-start));
        check_same(stage,stage.picture(),two,"the picture of the pair given up",2);
        start=frame.Scene_Pair_Attempts();
        frame.Clear_Multisampled_Scene();
        CHECK(frame.Set_Multisampled_Scene(stage.scene,4)==2&&frame.Scene_Pair_Attempts()-start==1,"the failed 4x was tried again");

        CHECK(frame.Resize(frame.Width(),frame.Height()),"resize: %s",SDL_GetError());
        stage.scene.Depth=frame.Back_Buffer_Target().Depth;
        CHECK(frame.Set_Multisampled_Scene(stage.scene,2)==2,"2x after a resize");
        stage.all();CHECK(frame.Flush(),"flush: %s",SDL_GetError());
        frame.Fail_Scene_Samples_For_Test(4,true);
        frame.Fail_Submit_For_Test(1);
        refused=false;
        held=frame.Set_Multisampled_Scene(stage.scene,4,&refused);
        CHECK(held==2&&frame.Target_Samples(stage.scene)==2,"the picture could not be saved: held %u",held);
        CHECK(!refused,"a failed submit was told as a refusal");
        check_same(stage,stage.picture(),two,"the pair kept when its picture could not be saved",2);
        stage.all();
        start=frame.Scene_Pair_Attempts();
        held=frame.Set_Multisampled_Scene(stage.scene,4);
        CHECK(held==4&&frame.Scene_Pair_Attempts()-start==2,"4x that fits only without the 2x pair: held %u, %d tried",held,int(frame.Scene_Pair_Attempts()-start));
        check_same(stage,stage.picture(),two,"the picture carried from 2x to 4x",4);
        frame.Fail_Scene_Samples_For_Test(0);
    }
    stateLines.clear();
    CHECK(frame.Set_Multisampled_Scene(stage.scene,1)==1&&frame.Target_Samples(stage.scene)==1,"one sample asked");
    CHECK(stateLines.size()==1&&stateLines[0]=="SdlGpuFrame: scene multisampling 1x (asked 1x)","%d lines on removal, first '%s'",
        int(stateLines.size()),stateLines.empty()?"":stateLines[0].c_str());
    SDL_SetLogOutputFunction(output,userdata);

    SdlTarget bad=stage.scene;bad.Depth=nullptr;
    CHECK(frame.Set_Multisampled_Scene(bad,4)==1,"a scene without depth was multisampled");
    if(hold(stage,2)) {
        SDL_GPUTexture *old=stage.scene.Colour;
        stage.all();
        frame.Release_After_Batch(old,nullptr);
        CHECK(frame.Flush(),"flush: %s",SDL_GetError());
        CHECK(frame.Target_Samples(stage.scene)==1,"the pair outlived its scene");
        stage.scene.Colour=nullptr;
    }
    stage.close();
}

static std::string stderr_of(void (*run)(void *),void *context)
{
    std::fflush(stderr);
    FILE *file=std::tmpfile();
    const int kept=dup(STDERR_FILENO);
    CHECK(file&&kept>=0,"no temporary file");
    if(!file||kept<0)return "";
    dup2(fileno(file),STDERR_FILENO);
    run(context);
    std::fflush(stderr);
    dup2(kept,STDERR_FILENO);close(kept);
    std::string text;char block[4096];
    std::rewind(file);
    while(const size_t got=std::fread(block,1,sizeof(block),file))text.append(block,got);
    std::fclose(file);
    return text;
}

static void device_checks(std::vector<unsigned char> (&spirv)[SHADERS],unsigned highest)
{
    setenv("ZH_GPU_TIMING","0,3",1);
    IDirect3D9 *api=Direct3DCreate9(D3D_SDK_VERSION);IDirect3DDevice9 *raw=nullptr;
    D3DPRESENT_PARAMETERS p={};p.BackBufferWidth=p.BackBufferHeight=SIZE;p.BackBufferFormat=D3DFMT_A8R8G8B8;p.Windowed=1;
    CHECK(api&&api->CreateDevice(0,D3DDEVTYPE_HAL,nullptr,0,&p,&raw)==D3D_OK,"device");
    if(!raw){if(api)api->Release();return;}
    auto *posix=static_cast<PosixDevice9 *>(raw);
    CHECK(posix->Create_Gpu_Frame(true)==D3D_OK,"device frame");
    if(SdlGpuFrame *frame=posix->Get_Gpu()) {
        device=frame->Device();
        open_kit(spirv);
        Stage stage;
        if(stage.open(frame,COLOUR_FORMATS[1])) {
            CHECK(RenderMultisample::Available(raw),"no multisampling on this device");
            const uint64_t probes=frame->Sample_Probes();
            CHECK(RenderMultisample::Available(raw)&&frame->Sample_Probes()==probes,"Available probed again");
            RenderMultisample::Request(8);
            CHECK(RenderMultisample::Granted(raw)==1,"%u samples before the scene has any",RenderMultisample::Granted(raw));
            CHECK(hold(stage,highest)&&RenderMultisample::Granted(raw)==highest,"%u samples, wanted %u",RenderMultisample::Granted(raw),highest);
            struct Run { Stage *stage; IDirect3DDevice9 *device; } run={&stage,raw};
            const std::string text=stderr_of([](void *context) {
                Run &r=*static_cast<Run *>(context);
                for(int i=0;i<5;++i) {
                    r.stage->clear(0xff010203);r.stage->snapshot();
                    r.stage->clear(0xff040506);r.stage->snapshot();
                    CHECK(r.device->Present(nullptr,nullptr,nullptr,nullptr)==D3D_OK,"present");
                }
            },&run);
            const size_t at=text.find("scene resolves");
            const std::string row=at==std::string::npos?"":text.substr(at,text.find('\n',at)-at);
            float mean=0,p50=0,p95=0,p99=0,worst=0;
            const int read=std::sscanf(row.c_str(),"scene resolves mean %f p50 %f p95 %f p99 %f worst %f",&mean,&p50,&p95,&p99,&worst);
            CHECK(read==5&&mean==2&&p50==2&&worst==2,"the timing row '%s'",row.c_str());
            RenderMultisample::Request(0);
            stage.close();
            CHECK(RenderMultisample::Granted(raw)==1,"%u samples after the pair is removed",RenderMultisample::Granted(raw));
        }
        close_kit();
        device=nullptr;
    }
    raw->Release();api->Release();
}

static void frame_checks(std::vector<unsigned char> (&spirv)[SHADERS])
{
    std::string error;
    SdlGpuFrame *frame=SdlGpuFrame::Create(nullptr,SIZE,SIZE,error);
    CHECK(frame,"frame: %s",error.c_str());
    if(!frame)return;
    device=frame->Device();
    open_kit(spirv);
    grant_cache_checks(*frame);
    unsigned highest=1;
    for(int f:{1,2}) {
        const SDL_GPUTextureFormat format=COLOUR_FORMATS[f];
        for(unsigned n=2;n<=8;n*=2) {
            if(frame->Grant_Samples(n,format,frame->Depth_Format())!=n){std::printf("frame %s %ux: not granted\n",COLOUR_NAMES[f],n);continue;}
            if(f==1)highest=n;
            const unsigned before=failures;
            for(int wide=0;wide<2;++wide) {
                Stage stage;
                if(!stage.open(frame,format))continue;
                const Expected single=single_sample(stage);
                const DepthRuns depths=depth_run(stage);
                reader_checks(stage,single,int(n));
                depth_checks(stage,depths,int(n));
                if(!wide) {
                    resolve_count_checks(stage,int(n));
                    stale_checks(stage,int(n));
                    failed_submit_checks(stage,int(n));
                    present_checks(stage,int(n));
                    changed_count_checks(stage,depths,int(n));
                    owed_again_checks(stage,depths,int(n));
                    if(f==1) {
                        frame->Clear_Multisampled_Scene();
                        clear_back(stage);stage.clear();stage.play(0,EARLY,false);
                        slope_checks(frame,scene_depth(stage),n==2?0:n==4?1:2);
                    }
                    CHECK(frame->Set_Multisampled_Scene(stage.scene,n)==n,"held before the resize");
                    CHECK(frame->Resize(WIDE,LOW),"resize: %s",SDL_GetError());
                    CHECK(frame->Target_Samples(stage.scene)==1,"the pair outlived a resize");
                }
                stage.close();
            }
            CHECK(frame->Resize(SIZE,SIZE),"resize: %s",SDL_GetError());
            std::printf("frame %s %ux: %u failures\n",COLOUR_NAMES[f],n,failures-before);
        }
    }
    CHECK(highest>1,"no count above 1 for the frame");
    if(highest>1) {
        back_buffer_checks(*frame,highest);
        allocation_checks(*frame,highest);
        Stage stage;
        if(stage.open(frame,COLOUR_FORMATS[1])&&hold(stage,highest)) {
            stage.all();frame->Flush();stage.all();
            SDL_GPUTexture *textures[]={stage.scene.Colour,stage.aside.Colour,stage.copy};
            for(auto *t:textures)frame->Release_After_Batch(t,nullptr);
            frame->Release_After_Batch(nullptr,stage.vertices);
        }
    }
    close_kit();
    delete frame;
    device=nullptr;
    if(highest>1)device_checks(spirv,highest);
}

static int gpu(std::vector<unsigned char> (&spirv)[SHADERS])
{
    if(!SDL_Init(SDL_INIT_VIDEO)){std::printf("GPU UNAVAILABLE: %s\n",SDL_GetError());return 77;}
    device=SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV|SDL_GPU_SHADERFORMAT_MSL,false,nullptr);
    if(!device){std::printf("GPU UNAVAILABLE: %s\n",SDL_GetError());SDL_Quit();return 77;}
    const SDL_PropertiesID properties=SDL_GetGPUDeviceProperties(device);
    std::printf("GPU: driver=%s device=%s %s\n",SDL_GetGPUDeviceDriver(device),
        SDL_GetStringProperty(properties,SDL_PROP_GPU_DEVICE_NAME_STRING,"unknown"),
        SDL_GetStringProperty(properties,SDL_PROP_GPU_DEVICE_DRIVER_INFO_STRING,""));
    open_kit(spirv);
    grant_checks();

    bool colourWorks[3][3]={},depthOffered[2]={},depthWorks[2][3]={};
    if(!failures) {
        for(int f=0;f<3;++f)for(int c=0;c<3;++c)
            if(SDL_GPUTextureSupportsSampleCount(device,COLOUR_FORMATS[f],COUNTS[c]))colourWorks[f][c]=colour_checks(f,c);
        for(int d=0;d<2;++d) {
            depthOffered[d]=SDL_GPUTextureSupportsFormat(device,DEPTH_FORMATS[d],SDL_GPU_TEXTURETYPE_2D,DEPTH_USAGE);
            if(!depthOffered[d]){std::printf("%s: format not supported\n",DEPTH_NAMES[d]);continue;}
            replay_check(DEPTH_FORMATS[d],DEPTH_NAMES[d]);
            sample0_check(DEPTH_FORMATS[d],DEPTH_NAMES[d],depthWorks[d]);
        }
        std::printf("\ncounts (query/works)   2x       4x       8x\n");
        for(int row=0;row<5;++row) {
            const SDL_GPUTextureFormat format=row<3?COLOUR_FORMATS[row]:DEPTH_FORMATS[row-3];
            std::printf("%-20s",row<3?COLOUR_NAMES[row]:DEPTH_NAMES[row-3]);
            for(int c=0;c<3;++c) {
                const bool offered=(row<3||depthOffered[row-3])&&SDL_GPUTextureSupportsSampleCount(device,format,COUNTS[c]);
                const bool works=row<3?colourWorks[row][c]:depthWorks[row-3][c];
                std::printf("  %s/%s",offered?"yes":"no ",works?"yes":"no ");
            }
            std::printf("\n");
        }
        bool pair=false;
        for(int c=0;c<3;++c)for(int f=0;f<3;++f)for(int d=0;d<2;++d)if(colourWorks[f][c]&&depthWorks[d][c])pair=true;
        CHECK(pair,"no count above 1 works for a colour format with a depth format");

        const int d=depthOffered[0]?0:1;
        const int c=depthWorks[d][1]&&colourWorks[0][1]?1:0;
        if(depthWorks[d][c]&&colourWorks[0][c])timing(DEPTH_FORMATS[d],DEPTH_NAMES[d],COUNTS[c]);
        else std::printf("timing skipped: neither 4x nor 2x works\n");
    }

    close_kit();
    SDL_DestroyGPUDevice(device);device=nullptr;
    frame_checks(spirv);
    SDL_Quit();
    return failures?1:0;
}

int main(int argc,char **argv)
{
    std::setvbuf(stdout,nullptr,_IOLBF,0);
    std::vector<unsigned char> spirv[SHADERS];
    compile_all(spirv);
    granted_checks();
    probe_checks();
    attachment_checks();
    int result=failures?1:0;
    if(!result) {
        if(argc>1&&!std::strcmp(argv[1],"--gpu"))result=gpu(spirv);
        else {
            const bool present=SDL_Init(SDL_INIT_VIDEO)&&SDL_GPUSupportsShaderFormats(SDL_GPU_SHADERFORMAT_SPIRV,nullptr);
            SDL_Quit();
            result=present?0:77;
        }
    }
    std::printf("SDL MSAA: %u checks, %u failures\n",checks,failures);
    return result;
}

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

// The volumetric hazard clouds through both renderers into the picture the player sees.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.
#include "PreRTS.h"
#include "Common/GameMemory.h"
#include "PosixDevice9.h"
#include "SdlGpuFrame.h"
#include "SdlHazardCloudScene.h"
#include "Platform/HazardCloudShared.h"
#include "Platform/HazardCloudSharedModel.h"
#include "Platform/RenderMultisample.h"
#include "Platform/RenderPost.h"
#include "dx8wrapper.h"
#include "ww3d.h"
#include "wwmath.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

const Char *g_strFile = "data\\Generals.str";
const Char *g_csfFile = "data\\%s\\Generals.csf";
static char prefix[] = "";
char *gAppPrefix = prefix;
RenderWindow ApplicationHWnd = NULL;
Bool ApplicationIsBorderless = FALSE;
static unsigned checks=0,failures=0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; std::printf("FAIL %d [%s]: %s\n",__LINE__,context.c_str(),#x); } } while (0)
static std::string context;

#if defined(__linux__)
static bool shrink_data_texture=false;
extern "C" SDL_GPUTexture *__real_SDL_CreateGPUTexture(SDL_GPUDevice *,const SDL_GPUTextureCreateInfo *);
extern "C" SDL_GPUTexture *__wrap_SDL_CreateGPUTexture(SDL_GPUDevice *device,const SDL_GPUTextureCreateInfo *info)
{
    SDL_GPUTextureCreateInfo made=*info;
    if(shrink_data_texture && made.format==SDL_GPU_TEXTUREFORMAT_R32G32B32A32_FLOAT) {
        shrink_data_texture=false;made.width=1;
    }
    return __real_SDL_CreateGPUTexture(device,&made);
}

static const unsigned SIZE=64;
static const D3DCOLOR GREY=0xff404040;

// Straight down from 200 above the field.
static HazardCloud::Camera cloud_camera()
{
    HazardCloud::Camera camera={};
    camera.view[0]=camera.view[5]=1;camera.view[10]=-1;camera.view[14]=200;camera.view[15]=1;
    camera.projection[0]=camera.projection[5]=2;
    camera.projection[10]=1000.0f/999;camera.projection[11]=1;camera.projection[14]=-1000.0f/999;
    camera.width=camera.height=SIZE;camera.maxZ=1;
    return camera;
}
static HazardCloud::FieldState field()
{
    HazardCloud::FieldState state={};
    state.radius=40;state.height=20;state.density=1;state.palette=1;state.formation=1;state.fringe=10;
    return state;
}
struct Picture {
    std::vector<uint8_t> Pixels;
    unsigned Samples=0,Format=0;
    bool Routed=false;
    int at(unsigned x,unsigned y,unsigned channel) const { return Pixels[(size_t(y)*SIZE+x)*4+channel]; }
    int green() const { return at(SIZE/2,SIZE/2,1); }
};
struct Frame { const char *Chain="off"; bool HDR=false,Classic=false; unsigned Asked=0; float Bloom=-1; bool Priming=false; D3DCOLOR Ground=GREY; };
using Draw=std::function<bool()>;
static Picture render(PosixDevice9 *device,const Frame &what,const Draw &cloud)
{
    auto *frame=device->Get_Gpu();Picture result;
    IDirect3DSurface9 *back=nullptr;CHECK(device->GetRenderTarget(0,&back)==D3D_OK);
    RenderMultisample::Request(what.Asked);
    frame->Set_Target(frame->Back_Buffer_Target());frame->Clear_Back_Buffer(true,true,true,0,1,0);
    RenderPost::Settings settings;settings.Chain=what.Chain;settings.Classic=what.Classic;
    settings.InternalHDR=what.HDR;settings.WorldAO=false;
    if(what.Bloom>=0)settings.BloomIntensity=what.Bloom;
    device->Begin_Post(settings);result.Routed=device->Post_Active();result.Samples=frame->Scene_Samples();
    D3DMATRIX identity={};identity._11=identity._22=identity._33=identity._44=1;
    CHECK(device->SetTransform(D3DTS_WORLD,&identity)==D3D_OK);CHECK(device->SetTransform(D3DTS_VIEW,&identity)==D3D_OK);
    CHECK(device->SetTransform(D3DTS_PROJECTION,&identity)==D3D_OK);
    const unsigned view=device->Begin_Post_View(true,1,200,false);
    CHECK(device->Clear(0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,what.Ground,1,0)==D3D_OK);
    SdlTarget scene={};std::string error;CHECK(device->Current_Gpu_Target(scene,error));
    result.Format=SdlGpuFrame::Target_Colour_Format(scene);
    for(auto &drawn:SdlCloudLastDrawn)drawn={};
    if(cloud) {
        CHECK(cloud());
        // the composite, the embers and the heat: all into the scene, each built for it
        if(!what.Priming)for(const auto &drawn:SdlCloudLastDrawn) {
            CHECK(drawn.Draws==1);CHECK(drawn.Target==scene.Colour);
            CHECK(drawn.Samples==result.Samples);CHECK(drawn.Format==result.Format);
        }
        if(!what.Priming)CHECK(SdlCloudLastDrawn[SDL_CLOUD_HEAT].Copy==result.Format);
    }
    device->End_Post_View(view);device->Finish_Post(false);
    CHECK(frame->Read_Back(frame->Back_Buffer_Target().Colour,SIZE,SIZE,result.Pixels));
    CHECK(frame->Present(nullptr));
    CHECK(result.Pixels.size()==SIZE*SIZE*4);
    if(back)back->Release();
    return result;
}
// as the black-and-white, cross-fade and motion-blur filters do: the world into a texture of their own
static void check_behind(PosixDevice9 *device,const char *name,const Draw &cloud)
{
    auto *frame=device->Get_Gpu();
    IDirect3DSurface9 *back=nullptr,*surface=nullptr;IDirect3DTexture9 *texture=nullptr;
    CHECK(device->GetRenderTarget(0,&back)==D3D_OK);
    CHECK(device->CreateTexture(SIZE,SIZE,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&texture,nullptr)==D3D_OK);
    CHECK(texture && texture->GetSurfaceLevel(0,&surface)==D3D_OK);
    if(!surface)return;
    for(unsigned asked:{0u,4u}) {
        context=std::string(name)+" filter texture "+std::to_string(asked)+"x";
        RenderMultisample::Request(asked);
        frame->Set_Target(frame->Back_Buffer_Target());frame->Clear_Back_Buffer(true,true,true,0,1,0);
        RenderPost::Settings settings;settings.Chain="copy";settings.WorldAO=false;
        device->Begin_Post(settings);CHECK(frame->Scene_Samples()==(asked?asked:1u));
        CHECK(device->SetRenderTarget(0,surface)==D3D_OK);
        SdlTarget own={};std::string error;CHECK(device->Current_Gpu_Target(own,error));
        int green[2]={};
        for(int behind=0;behind<2;++behind) {
            // the occluder is the depth alone, nearer than the field
            CHECK(device->Clear(0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,GREY,behind?0.5f:1.0f,0)==D3D_OK);
            CHECK(cloud());
            std::vector<uint8_t> pixels;CHECK(frame->Read_Back(own.Colour,SIZE,SIZE,pixels));
            CHECK(pixels.size()==SIZE*SIZE*4);
            if(pixels.size()==SIZE*SIZE*4)green[behind]=pixels[(SIZE/2*SIZE+SIZE/2)*4+1];
        }
        CHECK(std::abs(green[0]-0x40)>20);CHECK(green[1]==0x40);
        std::printf("%s filter texture %ux: centre green %d in front, %d behind the occluder\n",name,asked,green[0],green[1]);
        CHECK(device->SetRenderTarget(0,back)==D3D_OK);
        device->Finish_Post(false);CHECK(frame->Present(nullptr));
    }
    surface->Release();texture->Release();if(back)back->Release();
}
static unsigned long long hashed(const Picture &picture)
{
    unsigned long long hash=1469598103934665603ull;
    for(uint8_t byte:picture.Pixels)hash=(hash^byte)*1099511628211ull;
    return hash;
}

static void check_renderer(PosixDevice9 *device,const char *name,const Draw &cloud)
{
    const Frame plain;
    context=std::string(name)+" unrouted";
    const Picture empty=render(device,plain,{});
    const Picture unrouted=render(device,plain,cloud);
    CHECK(!unrouted.Routed);
    CHECK(std::abs(unrouted.green()-empty.green())>20);
    std::printf("%s unrouted: centre %d over %d, picture %016llx\n",name,unrouted.green(),empty.green(),hashed(unrouted));
    Frame classic;classic.Classic=true;
    CHECK(render(device,classic,cloud).Pixels==unrouted.Pixels);

    for(unsigned asked:{0u,2u,4u,8u})for(const bool hdr:{false,true}) {
        Frame what;what.Asked=asked;what.Chain=hdr?"bloom":"copy";what.HDR=hdr;what.Bloom=0;
        context=std::string(name)+" "+what.Chain+" "+std::to_string(asked)+"x";
        const Picture bare=render(device,what,{});
        const Picture routed=render(device,what,cloud);
        CHECK(routed.Routed);CHECK(routed.Samples==(asked?asked:1u));
        CHECK(routed.Format==(hdr?unsigned(SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT):SdlGpuFrame::Target_Format()));
        CHECK(std::abs(routed.green()-bare.green())>20);
        // one sample only: more smooths the embers' edges
        if(!hdr && asked<2) {
            int worst=0;
            for(size_t i=0;i<routed.Pixels.size();++i)if(i%4!=3)worst=std::max(worst,std::abs(int(routed.Pixels[i])-int(unrouted.Pixels[i])));
            CHECK(worst<=2);
        }
        std::printf("%s %s %ux: centre bgr %d %d %d, without the cloud %d %d %d\n",name,what.Chain,asked,
            routed.at(32,32,0),routed.at(32,32,1),routed.at(32,32,2),bare.at(32,32,0),bare.at(32,32,1),bare.at(32,32,2));
    }
    Frame bloomed;bloomed.Chain="bloom";bloomed.HDR=true;
    context=std::string(name)+" bloom with glow";
    const Picture glow=render(device,bloomed,cloud);
    std::printf("%s bloom at its own intensity: centre bgr %d %d %d\n",name,glow.at(32,32,0),glow.at(32,32,1),glow.at(32,32,2));

    // the clouds are tone mapped and bloomed with the rest of the scene
    Frame bright=plain;bright.Ground=0xffe0e0e0;
    const Picture direct=render(device,bright,cloud);
    for(float bloom:{0.0f,-1.0f}) {
        Frame what=bright;what.Chain="bloom";what.HDR=true;what.Bloom=bloom;
        const Picture mapped=render(device,what,cloud);
        std::printf("%s bright ground, internal HDR%s: centre bgr %d %d %d, 8-bit unrouted %d %d %d\n",name,bloom<0?" with glow":"",
            mapped.at(32,32,0),mapped.at(32,32,1),mapped.at(32,32,2),direct.at(32,32,0),direct.at(32,32,1),direct.at(32,32,2));
    }
}

static void gpu()
{
    SDL_SetHint("ZH_OFFSCREEN_FRAMES","1");SDL_SetHint("ZH_OFFSCREEN_HZ","0");
    CHECK(DX8Wrapper::Init(nullptr));
    CHECK(WW3D::Set_Render_Device(0,SIZE,SIZE,32,1,false,false,false)==WW3D_ERROR_OK);
    auto *device=static_cast<PosixDevice9 *>(DX8Wrapper::_Get_D3D_Device());
    CHECK(device && device->Get_Gpu());
    if(!device || !device->Get_Gpu())return;
    const HazardCloud::Camera camera=cloud_camera();
    {
        context="shared renderer";
        auto renderer=HazardCloudShared::CreateRenderer();CHECK(renderer!=nullptr);
        std::string error;CHECK(renderer && renderer->initialize(error));
        HazardCloudShared::Model model;
        HazardCloudShared::Source source;source.field=field();source.sourceAge=8;source.expiry=1000;
        source.active=true;source.terrain=false;
        CHECK(model.setSources({source},{-80,-80,80,80,0,40}));
        const Draw cloud=[&] {
            const bool drawn=renderer->render(camera,model,8,error);
            if(!drawn)std::printf("%s\n",error.c_str());
            return drawn;
        };
        // the volume bakes a few slices a render before it shows
        Frame priming;priming.Priming=true;
        for(int i=0;i<4;++i)render(device,priming,cloud);
        check_renderer(device,"shared",cloud);
        check_behind(device,"shared",cloud);
        renderer->shutdown();
    }
    {
        context="shared renderer after a refused upload";
        auto renderer=HazardCloudShared::CreateRenderer();CHECK(renderer!=nullptr);
        std::string error;CHECK(renderer && renderer->initialize(error));
        HazardCloudShared::Model model;
        HazardCloudShared::Source source;source.field=field();source.sourceAge=8;source.expiry=1000;
        source.active=true;source.terrain=false;
        CHECK(model.setSources({source},{-80,-80,80,80,0,40}));
        unsigned refused=0;bool drawn=false;
        const Draw cloud=[&] {
            drawn=renderer->render(camera,model,8,error);
            if(!drawn){++refused;std::printf("%s\n",error.c_str());}
            return true;
        };
        Frame priming;priming.Priming=true;
        shrink_data_texture=true;
        for(int i=0;i<8;++i)render(device,priming,cloud);
        CHECK(!shrink_data_texture);CHECK(refused==1);CHECK(drawn);CHECK(renderer->stats().bakes>0);
        std::printf("refused upload: %u of 8 renders refused, %llu bakes\n",refused,
            static_cast<unsigned long long>(renderer->stats().bakes));
        renderer->shutdown();
    }
    {
        context="layer";
        auto layer=HazardCloud::CreateLayer();CHECK(layer!=nullptr);
        if(layer) {
            CHECK(layer->initialize());
            const HazardCloud::FieldState state=field();
            layer->setFields(&state,1);layer->update(8);
            const Draw cloud=[&] { return layer->render(camera); };
            check_renderer(device,"layer",cloud);
            check_behind(device,"layer",cloud);
            layer->shutdown();
        }
        HazardCloud::ReleaseDevice();
    }
    RenderMultisample::Request(0);
    DX8Wrapper::Shutdown();
}
#endif

int main(int argc,char **argv)
{
    initMemoryManager();WWMath::Init();
    int result=0;
#if defined(__linux__)
    if(argc>1 && !std::strcmp(argv[1],"--gpu")) {
        if(!SDL_Init(SDL_INIT_VIDEO))result=77;
        else gpu();
    }
#endif
    std::printf("SDL hazard cloud: %u checks, %u failures\n",checks,failures);
    WWMath::Shutdown();SDL_Quit();
    return result?result:failures?1:0;
}

// Copied producer packets through the actual native main-view lifecycle.
#include "PosixDevice9.h"
#include "SdlGpuFrame.h"
#include "Platform/RenderPost.h"
#include "Platform/RenderTerrain.h"
#include "Platform/SunShadow.h"
#include <SDL3/SDL.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <unistd.h>
#include <vector>
static unsigned checks=0,failures=0;
#define CHECK(x) do{++checks;if(!(x)){++failures;std::printf("FAIL %u: %s\n",__LINE__,#x);}}while(0)
#if defined(__linux__)
static const unsigned SHAFT_SIZE=64;
static const int SHAFT_GREY=128;
struct ShaftRun {
    std::vector<uint8_t> Before,After,Twice;
    bool Active=false;
};
// Looking straight down on x,y -40..40; depth 0.5 is the ground at z 0.
static D3DMATRIX shaft_camera()
{
    D3DMATRIX m={};m._11=m._22=1.0f/40;m._33=-1.0f/200;m._43=0.5f;m._44=1;return m;
}
// Upright: clip x is world x plus height over 100, so dust sees casters beside lit ground.  Otherwise
// clip x is world x over 100 at every height, and one sun texel column dims one column of the picture.
static D3DMATRIX shaft_sun(bool columns)
{
    D3DMATRIX m={};m._11=1.0f/100;(columns?m._13:m._31)=1.0f/100;m._22=1.0f/40;m._33=-1.0f/200;m._43=0.5f;m._44=1;return m;
}
struct ShaftFrame {
    bool Classic=false,Sun=true,Reflection=false;
    float Strength=1;
    unsigned MapSize=64;
    float CasterLeft=0,CasterRight=60; // world x, at sun depth CasterDepth
    float CasterDepth=0.25f;
    bool Columns=false;
    float CasterBottom=-40,CasterTop=40;
    float Haze=0,Atmosphere=0;
    float Band=0,Bias=1;
    uint32_t Ground=0x40808080;
};
static void shaft_caster(PosixDevice9 *device,const ShaftFrame &what)
{
    struct Vertex { float x,y,z;uint32_t colour; };
    // left and right are sun clip x times 100
    auto at=[&](float across,float y) {
        const float z=200.0f*((what.Columns?across/100.0f:0.0f)+0.5f-what.CasterDepth);
        return Vertex{what.Columns?across:across-z,y,z,0xffffffff};
    };
    const float l=what.CasterLeft,r=what.CasterRight;
    const float b=what.CasterBottom,t=what.CasterTop;
    const Vertex quad[6]={at(l,b),at(l,t),at(r,t),at(l,b),at(r,t),at(r,b)};
    CHECK(device->SetFVF(D3DFVF_XYZ|D3DFVF_DIFFUSE)==D3D_OK);
    CHECK(device->DrawPrimitiveUP(D3DPT_TRIANGLELIST,2,quad,sizeof(Vertex))==D3D_OK);
}
static ShaftRun shaft_frame(PosixDevice9 *device,IDirect3DSurface9 *back,const ShaftFrame &what)
{
    ShaftRun result;auto *frame=device->Get_Gpu();
    RenderPost::Environment environment;
    environment.MapIdentity=1;environment.MapGeneration=1;
    SunShafts::Settings &shafts=environment.Shafts;
    shafts.Colour[0]=shafts.Colour[1]=shafts.Colour[2]=1.0f;
    shafts.Strength=what.Strength;shafts.Top=50.0f;shafts.Falloff=60.0f;shafts.Samples=12.0f;shafts.Scale=1.0f/25.0f;
    shafts.Band=what.Band;shafts.Dark=0.25f;shafts.Radius=60.0f;shafts.Side=0.3f;shafts.StreakLength=100.0f;shafts.Slack=8.0f;
    shafts.DarkCap=0.35f;shafts.ShadedMost=1.0f;shafts.NormalOffset=2.0f;shafts.TowardSun[0]=1.0f;
    shafts.ShallowTop=0.6f;shafts.ShallowSpan=0.3f;
    environment.Haze.Strength=what.Haze;environment.Haze.Top=environment.Haze.Thickness=20.0f;environment.Haze.Reach=100.0f;
    environment.Atmosphere.Strength=what.Atmosphere;environment.Atmosphere.Scale=100.0f;environment.Atmosphere.Ground=90.0f;
    environment.Atmosphere.MapSize[2]=environment.Atmosphere.MapSize[3]=100.0f;
    environment.Atmosphere.MapSize[0]=environment.Atmosphere.MapSize[1]=100.0f;
    for(int i=0;i<3;++i)environment.Haze.Colour[i]=environment.Atmosphere.Horizon[i]=environment.Atmosphere.Tint[i]=1.0f;
    device->Set_Post_Environment(environment);
    RenderPost::Settings settings;settings.Chain="off";settings.Classic=what.Classic;
    device->Begin_Post(settings);result.Active=device->Post_Active();
    const D3DMATRIX camera=shaft_camera(),sun=shaft_sun(what.Columns);
    CHECK(device->SetTransform(D3DTS_PROJECTION,&camera)==D3D_OK);
    const unsigned view=device->Begin_Post_View(true,1,200,what.Reflection);
    {
        SunShadow::SceneScope scene(device,true);
        if(what.Sun) {
            CHECK(SunShadow::Begin(device,what.MapSize));
            CHECK(device->SetTransform(D3DTS_PROJECTION,&sun)==D3D_OK);
            shaft_caster(device,what);
            CHECK(SunShadow::End(device));
            CHECK(SunShadow::Parameters(device,0.001f,what.Bias,0,0,0,1,0));
        }
        SdlTarget target;if(!device->Post_Target(back,target))target=frame->Back_Buffer_Target();
        frame->Set_Target(target);frame->Clear_Back_Buffer(true,true,false,what.Ground,0.5f,0);
        CHECK(frame->Read_Back(target.Colour,SHAFT_SIZE,SHAFT_SIZE,result.Before));
        device->Post_Before_Transparent();
        CHECK(frame->Read_Back(target.Colour,SHAFT_SIZE,SHAFT_SIZE,result.After));
        device->Post_Before_Transparent();
        CHECK(frame->Read_Back(target.Colour,SHAFT_SIZE,SHAFT_SIZE,result.Twice));
    }
    device->End_Post_View(view);device->Finish_Post(false);
    CHECK(result.After.size()==SHAFT_SIZE*SHAFT_SIZE*4);
    return result;
}
// The shaft trace lines the call prints.
template<class Call> static std::string traced(Call call)
{
    FILE *file=std::tmpfile();std::fflush(stderr);const int saved=dup(2);
    if(!file || saved<0 || dup2(fileno(file),2)<0){CHECK(false);return "";}
    call();
    std::fflush(stderr);dup2(saved,2);close(saved);std::rewind(file);
    std::string found;char line[256];
    while(std::fgets(line,sizeof(line),file))if(!std::strncmp(line,"SdlPostSunShafts:",17))found+=line;
    std::fclose(file);return found;
}
static void check_shafts(IDirect3D9 *api)
{
    IDirect3DDevice9 *raw=nullptr;D3DPRESENT_PARAMETERS p={};
    p.BackBufferWidth=p.BackBufferHeight=SHAFT_SIZE;p.BackBufferFormat=D3DFMT_A8R8G8B8;p.Windowed=1;
    CHECK(api->CreateDevice(0,D3DDEVTYPE_HAL,nullptr,0,&p,&raw)==D3D_OK);if(!raw)return;
    auto *device=static_cast<PosixDevice9 *>(raw);
    CHECK(device->Create_Gpu_Frame(true)==D3D_OK);
    CHECK(RenderPost::SunShaftsAvailable(device));
    D3DMATRIX identity={};identity._11=identity._22=identity._33=identity._44=1;
    CHECK(device->SetTransform(D3DTS_WORLD,&identity)==D3D_OK);CHECK(device->SetTransform(D3DTS_VIEW,&identity)==D3D_OK);
    D3DVIEWPORT9 viewport={0,0,SHAFT_SIZE,SHAFT_SIZE,0,1};CHECK(device->SetViewport(&viewport)==D3D_OK);
    CHECK(device->SetRenderState(D3DRS_LIGHTING,0)==D3D_OK);CHECK(device->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE)==D3D_OK);
    IDirect3DSurface9 *back=nullptr;CHECK(device->GetRenderTarget(0,&back)==D3D_OK);
    auto green=[](const std::vector<uint8_t> &pixels,unsigned x,unsigned y=SHAFT_SIZE/2) {
        const size_t at=(y*SHAFT_SIZE+x)*4+1;return at<pixels.size()?int(pixels[at]):999;
    };

    ShaftFrame on;
    const ShaftRun lit=shaft_frame(device,back,on);
    CHECK(lit.Active);CHECK(green(lit.After,8)<=SHAFT_GREY-12);CHECK(green(lit.After,56)==SHAFT_GREY);
    CHECK(lit.Twice==lit.After);

    ShaftFrame no_sun=on;no_sun.Sun=false;
    const ShaftRun dark=shaft_frame(device,back,no_sun);CHECK(dark.After==dark.Before);
    ShaftFrame classic=on;classic.Classic=true;
    const ShaftRun old=shaft_frame(device,back,classic);CHECK(!old.Active);CHECK(old.After==old.Before);
    ShaftFrame off=on;off.Strength=0;
    CHECK(shaft_frame(device,back,on).After!=lit.Before);
    const ShaftRun next=shaft_frame(device,back,off);CHECK(next.After==next.Before);
    ShaftFrame mirrored=on;mirrored.Reflection=true;
    const ShaftRun mirror=shaft_frame(device,back,mirrored);CHECK(mirror.After==mirror.Before);

    const std::string traceOff="SdlPostSunShafts: level 0, 0 samples, strength 0.00\n";
    const std::string traceOn="SdlPostSunShafts: level 2, 12 samples, strength 1.00\n";
    shaft_frame(device,back,on);
    CHECK(traced([&]{shaft_frame(device,back,classic);})==traceOff);
    CHECK(traced([&]{shaft_frame(device,back,classic);}).empty());
    CHECK(traced([&]{shaft_frame(device,back,on);})==traceOn);
    CHECK(traced([&]{shaft_frame(device,back,on);}).empty());

    // haze whose preparation fails leaves the environment unready, and the shafts still draw
    ShaftFrame broken=on;broken.Haze=std::numeric_limits<float>::quiet_NaN();
    CHECK(green(shaft_frame(device,back,broken).After,8)<=SHAFT_GREY-12);

    // ground haze, then shafts, then atmosphere: predicted from each effect drawn on its own
    ShaftFrame hazeOnly=on;hazeOnly.Strength=0;hazeOnly.Haze=1.4f;
    ShaftFrame airOnly=on;airOnly.Strength=0;airOnly.Atmosphere=1.0f;
    ShaftFrame airDark=airOnly;airDark.Ground=0x40404040;
    ShaftFrame all=on;all.Haze=hazeOnly.Haze;all.Atmosphere=airOnly.Atmosphere;
    const int hazed=green(shaft_frame(device,back,hazeOnly).After,8);
    const int aired=green(shaft_frame(device,back,airOnly).After,8);
    const int airedDark=green(shaft_frame(device,back,airDark).After,8);
    const int together=green(shaft_frame(device,back,all).After,8);
    const double kept=double(green(lit.After,8))/SHAFT_GREY,slope=double(aired-airedDark)/(SHAFT_GREY-0x40);
    const double expected=aired+slope*(hazed*kept-SHAFT_GREY);
    std::printf("shaft order: haze %d, air %d/%d, shafts kept %.2f, all %d, expected %.1f\n",hazed,aired,airedDark,kept,together,expected);
    CHECK(hazed>SHAFT_GREY+40 && hazed<250);CHECK(slope>0.2 && slope<0.8);
    CHECK(std::fabs(together-expected)<=3);

    // a caster one texel wide: texel 8 of 16, whose centre the matrix puts at world x 0, between pixels
    // 31 and 32.  Looked up without the captured map's half texel shift the dimming lands five pixels on.
    ShaftFrame thin=on;thin.MapSize=16;thin.CasterLeft=-5.6f;thin.CasterRight=5.6f;thin.CasterDepth=0.05f;thin.Columns=true;
    const ShaftRun one=shaft_frame(device,back,thin);
    double weight=0,moment=0;
    for(unsigned x=0;x<SHAFT_SIZE;++x) {
        const int taken=SHAFT_GREY-green(one.After,x);
        if(taken>0){weight+=taken;moment+=double(taken)*x;}
    }
    CHECK(weight>20);
    const double centre=weight>0?moment/weight:-1;
    std::printf("shaft dimming: lane %d, one texel caster centre %.2f, weight %.0f\n",green(lit.After,8),centre,weight);
    CHECK(std::fabs(centre-31.5)<=1.5);
    // the same texel turned across y
    ShaftFrame flat=thin;flat.CasterLeft=-100;flat.CasterRight=100;flat.CasterBottom=-5.6f;flat.CasterTop=5.6f;
    const ShaftRun row=shaft_frame(device,back,flat);
    double rowWeight=0,rowMoment=0;
    for(unsigned y=0;y<SHAFT_SIZE;++y) {
        const int taken=SHAFT_GREY-green(row.After,32,y);
        if(taken>0){rowWeight+=taken;rowMoment+=double(taken)*y;}
    }
    CHECK(rowWeight>20);
    const double middle=rowWeight>0?rowMoment/rowWeight:-1;
    std::printf("shaft dimming across y: one texel caster centre %.2f, weight %.0f\n",middle,rowWeight);
    CHECK(std::fabs(middle-31.5)<=1.5);

    // shade across the bottom of the picture lifts the lit ground beside it, unless the terrain's heights
    // say what casts it is a hill
    float light[40]={};light[33]=1.0f;light[34]=32.0f;light[35]=1.0f;
    RenderTerrain::SetLight(device,light);
    ShaftFrame band=on;band.CasterLeft=-100;band.CasterRight=100;band.CasterBottom=-40;band.CasterTop=-10;band.Band=1;band.Bias=0.001f;
    const ShaftRun none=shaft_frame(device,back,band);
    const std::vector<unsigned char> plain(64*64,0);
    std::vector<unsigned char> hill(plain);std::fill(hill.begin(),hill.begin()+64*24,(unsigned char)200);
    CHECK(RenderTerrain::SetHeights(device,plain.data(),64,64));
    const ShaftRun level=shaft_frame(device,back,band);
    CHECK(RenderTerrain::SetHeights(device,hill.data(),64,64));
    const ShaftRun risen=shaft_frame(device,back,band);
    CHECK(!RenderTerrain::SetHeights(device,nullptr,0,0));
    std::printf("shaft heights: none %d, flat %d, hill %d\n",green(none.After,8,36),green(level.After,8,36),
        green(risen.After,8,36));
    CHECK(green(none.After,8,36)>=SHAFT_GREY+4);
    CHECK(level.After==none.After);
    CHECK(std::abs(green(risen.After,8,36)-SHAFT_GREY)<=1);
    CHECK(green(risen.After,8,36)<=green(none.After,8,36)-4);
    if(back)back->Release();
    device->Release();
}
#endif
static int gpu() {
    if(!SDL_Init(SDL_INIT_VIDEO))return 77;
    IDirect3D9 *api=Direct3DCreate9(D3D_SDK_VERSION);IDirect3DDevice9 *raw=nullptr;
    D3DPRESENT_PARAMETERS p={};p.BackBufferWidth=16;p.BackBufferHeight=8;p.BackBufferFormat=D3DFMT_A8R8G8B8;p.Windowed=1;
    CHECK(api && api->CreateDevice(0,D3DDEVTYPE_HAL,nullptr,0,&p,&raw)==D3D_OK);
    if(!raw){if(api)api->Release();SDL_Quit();return 1;}
    auto *device=static_cast<PosixDevice9 *>(raw);
    if(device->Create_Gpu_Frame(true)!=D3D_OK || !device->Get_Gpu()->Supports_Scene_Depth()){device->Release();api->Release();SDL_Quit();return 77;}
    auto *frame=device->Get_Gpu();CHECK(RenderPost::EnvironmentAvailable(device));
    D3DMATRIX identity={};identity._11=identity._22=identity._33=identity._44=1;
    CHECK(device->SetTransform(D3DTS_VIEW,&identity)==D3D_OK);CHECK(device->SetTransform(D3DTS_PROJECTION,&identity)==D3D_OK);
    D3DVIEWPORT9 viewport={0,0,16,8,0,1};CHECK(device->SetViewport(&viewport)==D3D_OK);
    IDirect3DSurface9 *back=nullptr;CHECK(device->GetRenderTarget(0,&back)==D3D_OK);
    RenderPost::Settings settings;std::vector<uint8_t> presented;
        // A copied, same-frame environment owns an ungraded eight-bit scene even
        // with the user chain off. Haze runs before particles and preserves alpha.
        RenderPost::Environment environment;
        environment.MapIdentity = 1; environment.MapGeneration = 1;
        environment.Haze.Strength = 1; environment.Haze.Top = environment.Haze.Thickness = 1;
        environment.Haze.Reach = 1000;
        environment.Haze.Colour[0] = environment.Haze.Colour[1] = environment.Haze.Colour[2] = 1;
        IDirect3DTexture9 *shroud = nullptr;
        CHECK(device->CreateTexture(1, 1, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &shroud, nullptr) == D3D_OK);
        if (shroud) {
            D3DLOCKED_RECT lock = {}; CHECK(shroud->LockRect(0, &lock, nullptr, 0) == D3D_OK);
            std::memset(lock.pBits, 255, 4); CHECK(shroud->UnlockRect(0) == D3D_OK);
            environment.Shroud = shroud;
        }
        device->Set_Post_Environment(environment);
        if (shroud) shroud->Release(); // the copied packet is now the only COM owner
        settings.WorldAO = false; settings.InternalHDR = true; settings.Grade = 1; settings.AdditiveGain = 3; settings.Chain = "off";
        device->Begin_Post(settings); CHECK(device->Post_Active());
        SdlTarget hazed; CHECK(device->Post_Target(back, hazed));
        CHECK(frame->Target_Colour_Format(hazed) == frame->Target_Format());
        CHECK(device->Post_Additive_Gain(hazed) == 1);
        const unsigned hazeScope = device->Begin_Post_View(true, 1, 100, false);
        frame->Set_Target(hazed); frame->Clear_Back_Buffer(true, true, false, 0x40000000, 0.25f, 0);
        device->Post_Sky(); // haze-only preparation emits no sky
        device->Post_Before_Transparent();
        CHECK(frame->Read_Back(hazed.Colour, 16, 8, presented));
        CHECK(presented.size() == 16 * 8 * 4 && presented[0] > 16 && presented[3] == 0x40);
        const auto onceHaze = presented;
        device->Post_Before_Transparent();
        CHECK(frame->Read_Back(hazed.Colour, 16, 8, presented)); CHECK(presented == onceHaze);
        device->End_Post_View(hazeScope);
        const unsigned mirrorScope=device->Begin_Post_View(true,1,100,true);
        frame->Set_Target(hazed);frame->Clear_Back_Buffer(true,true,false,0x40402010,.25f,0);
        device->Post_Sky();device->Post_Before_Transparent();
        CHECK(frame->Read_Back(hazed.Colour,16,8,presented));
        CHECK(presented.size()==16*8*4 && presented[0]==0x10 && presented[1]==0x20 && presented[2]==0x40 && presented[3]==0x40);
        device->End_Post_View(mirrorScope);
        const unsigned hazeReentry = device->Begin_Post_View(true, 1, 100, false);
        frame->Set_Target(hazed); frame->Clear_Back_Buffer(true, true, false, 0x40000000, 0.25f, 0);
        device->Post_Before_Transparent(); // original sky hook is absent for haze-only settings
        CHECK(frame->Read_Back(hazed.Colour, 16, 8, presented));
        CHECK(presented == onceHaze); // new main key gets the same single application
        device->Finish_Post(false); device->End_Post_View(hazeReentry);
        ++environment.MapGeneration;
        device->Set_Post_Environment(environment);
        device->Begin_Post(settings); CHECK(device->Post_Target(back, hazed));
        const unsigned resetHazeScope = device->Begin_Post_View(true, 1, 100, false);
        frame->Set_Target(hazed); frame->Clear_Back_Buffer(true, true, false, 0x40000000, 0.25f, 0);
        device->Post_Sky(); device->Post_Before_Transparent(); // real queued shroud reader, intentionally not flushed
        // An authoritative same-frame map reset invalidates prepared borrowed
        // haze before its old references retire; no old fade may run afterward.
        frame->Set_Target(hazed); frame->Clear_Back_Buffer(true, true, false, 0x40402010, 0.25f, 0);
        device->Set_Post_Environment(RenderPost::Environment{});
        device->Post_Before_Transparent();
        CHECK(frame->Read_Back(hazed.Colour, 16, 8, presented));
        CHECK(presented.size() == 16 * 8 * 4 && presented[0] == 0x10 && presented[1] == 0x20 && presented[2] == 0x40 && presented[3] == 0x40);
        device->Finish_Post(false); device->End_Post_View(resetHazeScope);
        // Freshness is consumed by one display pass; stale settings cannot carry
        // a map's haze into the next scene, including an identical pointer epoch.
        device->Begin_Post(settings); CHECK(!device->Post_Active());
    // Classic never activates the independent owner; the option packet stays copied.
    environment.Shroud=nullptr;environment.Haze.Strength=1;device->Set_Post_Environment(environment);settings.Classic=true;
    device->Begin_Post(settings);CHECK(!device->Post_Active());
    if(back)back->Release();device->Release();
#if defined(__linux__)
    check_shafts(api);
#endif
    api->Release();SDL_Quit();return failures?1:0;
}
int main(int argc,char **argv){CHECK(!RenderPost::EnvironmentAvailable(nullptr));CHECK(!RenderPost::SunShaftsAvailable(nullptr));int result=argc>1 && !std::strcmp(argv[1],"--gpu")?gpu():0;std::printf("Native atmosphere producer: %u checks, %u failures\n",checks,failures);return result?result:failures?1:0;}

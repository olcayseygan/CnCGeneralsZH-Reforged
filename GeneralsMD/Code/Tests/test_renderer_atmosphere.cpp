// Copied producer packets through the actual native main-view lifecycle.
#include "PosixDevice9.h"
#include "SdlGpuFrame.h"
#include "Platform/RenderPost.h"
#include "Platform/RenderTerrain.h"
#include "Platform/SunShadow.h"
#include "Platform/RenderMultisample.h"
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
#if defined(__linux__)
    // the shafts still apply once over a multisampled scene
    RenderMultisample::Request(4);
    const ShaftRun sampled=shaft_frame(device,back,on);
    CHECK(device->Get_Gpu()->Scene_Samples()==4);CHECK(green(sampled.After,8)<=SHAFT_GREY-12);CHECK(sampled.Twice==sampled.After);
    RenderMultisample::Request(0);shaft_frame(device,back,off);
#endif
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
#if defined(__linux__)
static const unsigned MS_SIZE=64;
struct MsFrame {
    const char *Chain="copy";bool Classic=false,HDR=false,Fallback=false,Behind=false,Haze=false,Water=false,Heat=false,Filters=false,Glow=true,TwoViews=false,Plain=false,Unpresented=false;
};
struct MsPicture { std::vector<uint8_t> Pixels;unsigned Samples=0;bool Active=false;uint64_t Resolves=0,Blits=0; };
static void ms_quad(IDirect3DDevice9 *device,IDirect3DTexture9 *texture,unsigned size,D3DCOLOR tint,bool add)
{
    struct Vertex{float X,Y,Z,W;D3DCOLOR C;float U,V;};
    const float far=float(size)-0.5f;
    const Vertex quad[]={{-0.5f,-0.5f,0,1,tint,0,0},{far,-0.5f,0,1,tint,1,0},{-0.5f,far,0,1,tint,0,1},{far,far,0,1,tint,1,1}};
    CHECK(device->SetRenderState(D3DRS_ZENABLE,0)==D3D_OK);
    CHECK(device->SetRenderState(D3DRS_ALPHABLENDENABLE,add)==D3D_OK);
    CHECK(device->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_ONE)==D3D_OK);
    CHECK(device->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_ONE)==D3D_OK);
    CHECK(device->SetTexture(0,texture)==D3D_OK);
    CHECK(device->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_MODULATE)==D3D_OK);
    CHECK(device->SetFVF(D3DFVF_XYZRHW|D3DFVF_DIFFUSE|D3DFVF_TEX1)==D3D_OK);
    CHECK(device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,quad,sizeof(Vertex))==D3D_OK);
    CHECK(device->SetTexture(0,nullptr)==D3D_OK);
    CHECK(device->SetRenderState(D3DRS_ALPHABLENDENABLE,0)==D3D_OK);
}
static std::vector<std::string> ms_lines;
static void ms_triangle(IDirect3DDevice9 *device,float z,D3DCOLOR colour,bool cover)
{
    struct Vertex{float X,Y,Z;D3DCOLOR C;};
    const Vertex slant[]={{-0.9f,-0.8f,z,colour},{-0.9f,0.6f,z,colour},{0.85f,-0.25f,z,colour}};
    const Vertex all[]={{-1,-1,z,colour},{-1,3,z,colour},{3,-1,z,colour}};
    CHECK(device->SetFVF(D3DFVF_XYZ|D3DFVF_DIFFUSE)==D3D_OK);
    CHECK(device->DrawPrimitiveUP(D3DPT_TRIANGLELIST,1,cover?all:slant,sizeof(Vertex))==D3D_OK);
}
static MsPicture ms_frame(PosixDevice9 *device,IDirect3DSurface9 *back,const MsFrame &what)
{
    auto *frame=device->Get_Gpu();MsPicture result;
    if(what.Haze) {
        RenderPost::Environment environment;environment.MapIdentity=1;environment.MapGeneration=1;
        environment.Haze.Strength=1;environment.Haze.Top=environment.Haze.Thickness=1;environment.Haze.Reach=1000;
        for(int i=0;i<3;++i)environment.Haze.Colour[i]=1;
        device->Set_Post_Environment(environment);
    }
    RenderPost::Settings settings;settings.Chain=what.Chain;settings.Classic=what.Classic;settings.InternalHDR=what.HDR;
    settings.WorldAO=false;settings.ClearAlpha=0; // the alpha of the clear below
    // the legacy screen filters: the scene into a texture, copied back, then a small glow added
    IDirect3DTexture9 *texture=nullptr,*glow=nullptr;IDirect3DSurface9 *surface=nullptr,*small=nullptr;
    if(what.Filters) {
        CHECK(device->CreateTexture(MS_SIZE,MS_SIZE,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&texture,nullptr)==D3D_OK);
        CHECK(device->CreateTexture(MS_SIZE/4,MS_SIZE/4,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&glow,nullptr)==D3D_OK);
        CHECK(texture->GetSurfaceLevel(0,&surface)==D3D_OK);CHECK(glow->GetSurfaceLevel(0,&small)==D3D_OK);
    }
    const uint64_t resolves=frame->Scene_Resolves(),blits=frame->Recorded_Blits();
    // as the engine's Begin_Render does
    frame->Set_Target(frame->Back_Buffer_Target());frame->Clear_Back_Buffer(true,true,true,0,1,0);
    device->Begin_Post(settings);result.Active=device->Post_Active();result.Samples=frame->Scene_Samples();
    D3DMATRIX identity={};identity._11=identity._22=identity._33=identity._44=1;
    CHECK(device->SetTransform(D3DTS_PROJECTION,&identity)==D3D_OK);
    const unsigned view=device->Begin_Post_View(true,1,200,false);
    CHECK(device->SetRenderState(D3DRS_ZENABLE,1)==D3D_OK);CHECK(device->SetRenderState(D3DRS_ZWRITEENABLE,1)==D3D_OK);
    CHECK(device->SetRenderState(D3DRS_ZFUNC,D3DCMP_LESSEQUAL)==D3D_OK);
    SdlTarget target;if(!device->Post_Target(back,target))target=frame->Back_Buffer_Target();
    frame->Set_Target(target);
    if(!result.Active)frame->Clear_Back_Buffer(true,true,false,0,1,0);
    if(what.Filters) {
        if(!what.Plain)RenderPost::SetSceneStandIn(device,texture,surface);
        CHECK(device->SetRenderTarget(0,surface)==D3D_OK);
        CHECK(device->Clear(0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,0,1,0)==D3D_OK);
    }
    ms_triangle(device,0.25f,0xffc0c0c0,false);
    if(what.TwoViews) {
        device->End_Post_View(view);
        const unsigned second=device->Begin_Post_View(true,1,200,false);
        ms_triangle(device,0.5f,0xff404040,true);
        device->End_Post_View(second);
    }
    if(what.Water) { CHECK(frame->Water_Background(target));ms_triangle(device,0.3f,0xff404040,false); }
    if(what.Heat) {
        // DIRECT3D11_HEAT_SPLAT_FLOATS: centre, half size, depth, shift, time, 0, near, far, behind, over
        const float splat[16]={0,0,0.9f,0.9f,0.1f,0.1f,0.5f,0,1,200,0,0.001f};
        device->Set_Post_Heat(splat,1);
    }
    if(what.Haze)device->Post_Sky(false);
    device->Post_Before_Transparent();
    if(what.Filters) {
        CHECK(device->SetRenderTarget(0,back)==D3D_OK);
        RenderPost::SetSceneStandIn(device,nullptr,nullptr);
        ms_quad(device,texture,MS_SIZE,0xffffffff,false);
        if(what.Glow) {
            CHECK(device->SetRenderTarget(0,small)==D3D_OK);
            ms_quad(device,texture,MS_SIZE/4,0xffffffff,false);
            CHECK(device->SetRenderTarget(0,back)==D3D_OK);
            ms_quad(device,glow,MS_SIZE,0xff404040,true);
        }
        CHECK(device->SetRenderState(D3DRS_ZENABLE,1)==D3D_OK);
    }
    if(!what.TwoViews)device->End_Post_View(view);
    device->Finish_Post(what.Fallback);
    if(what.Behind) {
        frame->Set_Target(frame->Back_Buffer_Target());
        ms_triangle(device,0.4f,0xff0000ff,true);
    }
    CHECK(frame->Read_Back(frame->Back_Buffer_Target().Colour,MS_SIZE,MS_SIZE,result.Pixels));
    if(!what.Unpresented)CHECK(frame->Present(nullptr));
    result.Resolves=frame->Scene_Resolves()-resolves;
    result.Blits=frame->Recorded_Blits()-blits;
    CHECK(result.Pixels.size()==MS_SIZE*MS_SIZE*4);
    if(surface)surface->Release();if(small)small->Release();if(texture)texture->Release();if(glow)glow->Release();
    return result;
}
static int ms_green(const MsPicture &p,unsigned x,unsigned y){return p.Pixels[(size_t(y)*MS_SIZE+x)*4+1];}
// pixels between the background and the triangle: what only an averaged edge has
static unsigned ms_edges(const MsPicture &p)
{
    unsigned count=0;
    for(size_t i=0;i+3<p.Pixels.size();i+=4)if(p.Pixels[i+1]>8 && p.Pixels[i+1]<0xb8)++count;
    return count;
}
// pixels that differ where the single-sample picture is flat for reach pixels around
static unsigned ms_off_edge(const MsPicture &single,const MsPicture &other,int reach,unsigned &differing)
{
    unsigned off=0;differing=0;
    for(int y=0;y<int(MS_SIZE);++y)for(int x=0;x<int(MS_SIZE);++x) {
        if(!std::memcmp(&single.Pixels[(size_t(y)*MS_SIZE+x)*4],&other.Pixels[(size_t(y)*MS_SIZE+x)*4],4))continue;
        ++differing;bool edge=false;
        for(int dy=-reach;dy<=reach;++dy)for(int dx=-reach;dx<=reach;++dx) {
            const int nx=x+dx,ny=y+dy;
            if(nx>=0 && ny>=0 && nx<int(MS_SIZE) && ny<int(MS_SIZE) && ms_green(single,nx,ny)!=ms_green(single,x,y))edge=true;
        }
        if(!edge)++off;
    }
    return off;
}
static PosixDevice9 *ms_device(IDirect3D9 *api,IDirect3DSurface9 *&back)
{
    D3DPRESENT_PARAMETERS p={};p.BackBufferWidth=p.BackBufferHeight=MS_SIZE;p.BackBufferFormat=D3DFMT_A8R8G8B8;p.Windowed=1;
    p.EnableAutoDepthStencil=1;p.AutoDepthStencilFormat=D3DFMT_D24S8;
    IDirect3DDevice9 *raw=nullptr;
    CHECK(api->CreateDevice(0,D3DDEVTYPE_HAL,nullptr,0,&p,&raw)==D3D_OK);if(!raw)return nullptr;
    auto *device=static_cast<PosixDevice9 *>(raw);
    CHECK(device->Create_Gpu_Frame(true)==D3D_OK);
    D3DMATRIX identity={};identity._11=identity._22=identity._33=identity._44=1;
    CHECK(device->SetTransform(D3DTS_WORLD,&identity)==D3D_OK);CHECK(device->SetTransform(D3DTS_VIEW,&identity)==D3D_OK);
    D3DVIEWPORT9 viewport={0,0,MS_SIZE,MS_SIZE,0,1};CHECK(device->SetViewport(&viewport)==D3D_OK);
    CHECK(device->SetRenderState(D3DRS_LIGHTING,0)==D3D_OK);CHECK(device->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE)==D3D_OK);
    CHECK(device->GetRenderTarget(0,&back)==D3D_OK);
    return device;
}
static void check_multisampling(IDirect3D9 *api)
{
    SDL_LogOutputFunction output=nullptr;void *userdata=nullptr;SDL_GetLogOutputFunction(&output,&userdata);
    SDL_SetLogOutputFunction([](void *,int,SDL_LogPriority,const char *message){ms_lines.push_back(message);},nullptr);
    IDirect3DSurface9 *back=nullptr;PosixDevice9 *device=ms_device(api,back);
    if(!device){SDL_SetLogOutputFunction(output,userdata);return;}
    auto *frame=device->Get_Gpu();
    const unsigned most=frame->Grant_Samples(8,SdlGpuFrame::Target_Format(),frame->Depth_Format());
    CHECK(most>=4);
    const auto logged=[](unsigned held,unsigned asked){
        const std::string line="SdlGpuFrame: scene multisampling "+std::to_string(held)+"x (asked "+std::to_string(asked)+"x)";
        for(const auto &said:ms_lines)if(said==line)return true;
        return false;
    };
    RenderMultisample::Request(0);
    const MsPicture off=ms_frame(device,back,{});CHECK(off.Active && off.Samples==1);CHECK(!ms_edges(off));CHECK(!off.Resolves);
    RenderMultisample::Request(1);
    CHECK(ms_frame(device,back,{}).Pixels==off.Pixels);

    // the pair is set before the scene's clear, so the clear is still queued for it, and it outlives the frame
    RenderMultisample::Request(4);
    {
        RenderPost::Settings settings;settings.Chain="copy";settings.WorldAO=false;
        device->Begin_Post(settings);CHECK(frame->Scene_Samples()==4);CHECK(frame->Has_Pending_Work());
        SdlTarget scene;CHECK(device->Post_Target(back,scene));CHECK(frame->Target_Samples(scene)==4);
        device->Finish_Post(false);CHECK(frame->Scene_Samples()==4);CHECK(frame->Present(nullptr));
    }
    const uint64_t attempts=frame->Scene_Pair_Attempts();
    const MsPicture four=ms_frame(device,back,{});CHECK(four.Samples==4);CHECK(ms_edges(four)>10);
    CHECK(frame->Scene_Pair_Attempts()==attempts);CHECK(logged(4,4));

    // draws after the chain test against the scene's depth, on both paths
    for(int fallback=0;fallback<2;++fallback)for(unsigned asked:{0u,4u}) {
        RenderMultisample::Request(asked);
        MsFrame what;what.Behind=true;what.Fallback=fallback;
        const MsPicture picture=ms_frame(device,back,what);
        CHECK(ms_green(picture,8,40)>=0xb8);CHECK(ms_green(picture,60,4)==0 && picture.Pixels[(4*MS_SIZE+60)*4]==255);
    }

    // a count change between frames, haze applied on each; a count the card refuses goes down the ladder
    RenderMultisample::Request(0);
    MsFrame hazed;hazed.Haze=true;hazed.Chain="off";
    const MsPicture plainHaze=ms_frame(device,back,hazed);CHECK(plainHaze.Active);CHECK(ms_green(plainHaze,8,40)>ms_green(off,8,40)+8);
    ms_lines.clear();
    for(unsigned asked:{4u,8u,1u,16u}) {
        RenderMultisample::Request(asked);
        const unsigned held=asked>most?most:asked;
        const MsPicture picture=ms_frame(device,back,{});
        CHECK(picture.Samples==held);CHECK(held>1?ms_edges(picture)>10:picture.Pixels==off.Pixels);
        CHECK(logged(held,asked));
        const MsPicture haze=ms_frame(device,back,hazed);
        CHECK(haze.Samples==held);CHECK(std::abs(ms_green(haze,8,40)-ms_green(plainHaze,8,40))<=1);
    }

    RenderMultisample::Request(4);
    MsFrame hdr;hdr.Chain="bloom";hdr.HDR=true;
    {
        RenderPost::Settings settings;settings.Chain="bloom";settings.InternalHDR=true;settings.WorldAO=false;
        device->Begin_Post(settings);SdlTarget scene;CHECK(device->Post_Target(back,scene));
        CHECK(frame->Target_Colour_Format(scene)==SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT);
        CHECK(frame->Target_Samples(scene)==4);device->Finish_Post(false);
    }
    CHECK(ms_edges(ms_frame(device,back,hdr))>10);
    CHECK(ms_edges(ms_frame(device,back,{}))>10); // and back to eight bits

    // an unrouted chain at one sample stays unrouted; an asked multisample routes a copy of its own
    MsFrame none;none.Chain="off";
    CHECK(ms_frame(device,back,{}).Samples==4);
    MsFrame classic;classic.Classic=true;
    for(const MsFrame &what:{none,classic}) {
        RenderMultisample::Request(0);
        const MsPicture unrouted=ms_frame(device,back,what);CHECK(!unrouted.Active);CHECK(unrouted.Samples==1);CHECK(!unrouted.Resolves);
        RenderMultisample::Request(1);
        const MsPicture one=ms_frame(device,back,what);CHECK(!one.Active);CHECK(one.Pixels==unrouted.Pixels);
        RenderMultisample::Request(4);
        const MsPicture sampled=ms_frame(device,back,what);CHECK(sampled.Active);CHECK(sampled.Samples==4);CHECK(ms_edges(sampled)>10);
        unsigned differing=0;CHECK(!ms_off_edge(unrouted,sampled,1,differing));CHECK(differing>10);
        std::printf("%s at 4x: %u pixels differ, resolves %llu, blits %llu\n",what.Classic?"classic":"chain off",differing,
            (unsigned long long)sampled.Resolves,(unsigned long long)sampled.Blits);
    }
    // the legacy screen filters read a copy of the multisampled scene
    MsFrame filtered=classic;filtered.Filters=true;
    RenderMultisample::Request(0);
    const MsPicture filteredOff=ms_frame(device,back,filtered);
    CHECK(!filteredOff.Active);CHECK(filteredOff.Pixels!=ms_frame(device,back,classic).Pixels);
    RenderMultisample::Request(4);
    const MsPicture filteredFour=ms_frame(device,back,filtered);CHECK(filteredFour.Samples==4);CHECK(ms_edges(filteredFour)>10);
    unsigned differing=0;CHECK(!ms_off_edge(filteredOff,filteredFour,5,differing));CHECK(differing>10);
    std::printf("classic with filters at 4x: %u pixels differ, resolves %llu, blits %llu (at 0x %llu, %llu)\n",differing,
        (unsigned long long)filteredFour.Resolves,(unsigned long long)filteredFour.Blits,
        (unsigned long long)filteredOff.Resolves,(unsigned long long)filteredOff.Blits);

    // black-and-white, cross-fade and motion blur draw into a texture of their own, whose depth stays theirs
    for(int fallback=0;fallback<2;++fallback)for(unsigned asked:{0u,4u}) {
        RenderMultisample::Request(asked);
        MsFrame own;own.Filters=own.Plain=own.Behind=true;own.Glow=false;own.Fallback=fallback;
        const MsPicture picture=ms_frame(device,back,own);
        CHECK(picture.Samples==(asked?4u:1u));
        CHECK(ms_green(picture,8,40)>=0xb8);CHECK(ms_green(picture,60,4)==0 && picture.Pixels[(4*MS_SIZE+60)*4]==255);
    }
    // a filtered scene after a drawn one in the same frame still keeps its own depth
    for(int fallback=0;fallback<2;++fallback) {
        RenderMultisample::Request(4);
        MsFrame first;first.Unpresented=true;
        CHECK(ms_frame(device,back,first).Samples==4);
        MsFrame own;own.Filters=own.Plain=own.Behind=true;own.Glow=false;own.Fallback=fallback;
        const MsPicture picture=ms_frame(device,back,own);
        CHECK(ms_green(picture,8,40)>=0xb8);CHECK(ms_green(picture,60,4)==0 && picture.Pixels[(4*MS_SIZE+60)*4]==255);
    }
    RenderMultisample::Request(4);

    // the smudges' half of them alone, the copy back
    filtered.Glow=false;
    const MsPicture copied=ms_frame(device,back,filtered);
    std::printf("classic with the copy back alone at 4x: resolves %llu, blits %llu\n",
        (unsigned long long)copied.Resolves,(unsigned long long)copied.Blits);
    RenderMultisample::Request(0);
    const MsPicture copiedOff=ms_frame(device,back,filtered);
    CHECK(!ms_off_edge(copiedOff,copied,1,differing));CHECK(differing>10);
    RenderMultisample::Request(4);

    // the multisampled chain has no FXAA, so it matches a plain copy
    MsFrame smoothed;smoothed.Chain="fxaa";
    CHECK(ms_frame(device,back,smoothed).Pixels==ms_frame(device,back,{}).Pixels);

    // a second view keeps the pair and its depth
    for(unsigned asked:{0u,4u}) {
        RenderMultisample::Request(asked);
        MsFrame two;two.TwoViews=true;
        const MsPicture seen=ms_frame(device,back,two);
        CHECK(ms_green(seen,8,40)>=0xb8);CHECK(ms_green(seen,60,4)==0x40);CHECK(seen.Resolves==(asked?1u:0u));
        two.Behind=true;
        const MsPicture after=ms_frame(device,back,two);
        CHECK(ms_green(after,8,40)>=0xb8);CHECK(ms_green(after,60,4)==0 && after.Pixels[(4*MS_SIZE+60)*4]==255);
    }
    RenderMultisample::Request(4);
    CHECK(ms_frame(device,back,{}).Samples==4);
    device->Release_Post();CHECK(frame->Scene_Samples()==1);
    CHECK(ms_frame(device,back,{}).Samples==4);

    // a second view whose chain cannot be prepared un-routes mid-frame
    {
        RenderPost::Settings settings;settings.Chain="copy";settings.WorldAO=false;
        device->Begin_Post(settings);CHECK(frame->Scene_Samples()==4);
        device->End_Post_View(device->Begin_Post_View(true,1,200,false));
        device->Fail_Post_Prepare_For_Test(true);
        const unsigned second=device->Begin_Post_View(true,1,200,false);
        CHECK(!device->Post_Active());CHECK(frame->Scene_Samples()==1);
        device->End_Post_View(second);device->Fail_Post_Prepare_For_Test(false);device->Finish_Post(false);
        CHECK(frame->Present(nullptr));
    }

    // alpha to coverage wants the post scene, and no Classic
    {
        RenderPost::Settings settings;settings.Chain="copy";settings.WorldAO=false;
        device->Begin_Post(settings);SdlTarget scene;CHECK(device->Post_Target(back,scene));
        CHECK(device->SetRenderState(D3DRS_ALPHATESTENABLE,1)==D3D_OK);
        CHECK(device->SetRenderState(D3DRS_ALPHAFUNC,D3DCMP_GREATER)==D3D_OK);
        CHECK(device->SetRenderState(D3DRS_ALPHABLENDENABLE,0)==D3D_OK);
        CHECK(device->Post_Alpha_To_Coverage(scene));
        device->Finish_Post(false);
        CHECK(frame->Target_Samples(scene)==4);CHECK(!device->Post_Alpha_To_Coverage(scene));
        settings.Classic=true;
        device->Begin_Post(settings);CHECK(device->Post_Target(back,scene));CHECK(frame->Target_Samples(scene)==4);
        CHECK(!device->Post_Alpha_To_Coverage(scene));
        device->Finish_Post(false);
        CHECK(device->SetRenderState(D3DRS_ALPHATESTENABLE,0)==D3D_OK);
    }

    // what the "scene resolves" timing row counts
    MsFrame chain;chain.Chain="bloom,ao,fxaa,sharpen";
    ms_frame(device,back,chain); // the pair changes format here
    const MsPicture plain=ms_frame(device,back,chain);
    chain.Water=true;
    const MsPicture watered=ms_frame(device,back,chain);
    chain.Heat=true;
    const MsPicture busy=ms_frame(device,back,chain);
    CHECK(busy.Pixels!=watered.Pixels);
    std::printf("scene resolves per frame: default chain %llu, with water snapshot and heat %llu\n",
        (unsigned long long)plain.Resolves,(unsigned long long)busy.Resolves);
    CHECK(plain.Resolves==2);CHECK(busy.Resolves==4);
    if(back)back->Release();device->Release();back=nullptr;

    // a pair that cannot be made leaves the frame at one sample, with FXAA back; on its own device, the refusal sticks
    device=ms_device(api,back);
    if(device) {
        MsFrame fxaa;fxaa.Chain="fxaa";
        RenderMultisample::Request(0);const MsPicture softened=ms_frame(device,back,fxaa);
        CHECK(softened.Pixels!=ms_frame(device,back,{}).Pixels);
        MsFrame classic;classic.Classic=true;
        const MsPicture plain=ms_frame(device,back,classic);
        // the chain that fails to prepare for the pair goes back to one sample, FXAA and all
        ms_frame(device,back,fxaa);
        RenderMultisample::Request(4);
        device->Fail_Post_Prepare_For_Test(true,true);
        const MsPicture fallen=ms_frame(device,back,fxaa);
        CHECK(fallen.Active);CHECK(fallen.Samples==1);CHECK(fallen.Pixels==softened.Pixels);
        const MsPicture bare=ms_frame(device,back,classic);
        CHECK(!bare.Active);CHECK(bare.Samples==1);CHECK(bare.Pixels==plain.Pixels);
        CHECK(!device->Post_Textures_For_Test());
        // one failure is remembered until the chain changes
        uint64_t tried=device->Get_Gpu()->Scene_Pair_Attempts();
        CHECK(ms_frame(device,back,classic).Pixels==plain.Pixels);ms_frame(device,back,classic);
        CHECK(device->Get_Gpu()->Scene_Pair_Attempts()==tried);CHECK(!device->Post_Textures_For_Test());
        CHECK(ms_frame(device,back,fxaa).Samples==1);CHECK(device->Get_Gpu()->Scene_Pair_Attempts()==tried+1);
        tried=device->Get_Gpu()->Scene_Pair_Attempts();
        ms_frame(device,back,fxaa);CHECK(device->Get_Gpu()->Scene_Pair_Attempts()==tried);
        // and until the size, the count or the float scene does
        auto *held=device->Get_Gpu();
        const auto tries=[&](const char *chain,bool hdr) {
            const uint64_t before=held->Scene_Pair_Attempts();
            held->Set_Target(held->Back_Buffer_Target());held->Clear_Back_Buffer(true,true,true,0,1,0);
            RenderPost::Settings settings;settings.Chain=chain;settings.InternalHDR=hdr;settings.WorldAO=false;
            device->Begin_Post(settings);device->Finish_Post(false);CHECK(held->Present(nullptr));
            return unsigned(held->Scene_Pair_Attempts()-before);
        };
        CHECK(!tries("fxaa",false));
        CHECK(tries("fxaa",true)==1);CHECK(!tries("fxaa",true));
        CHECK(held->Resize(MS_SIZE+8,MS_SIZE));CHECK(tries("fxaa",true)==1);CHECK(!tries("fxaa",true));
        CHECK(held->Resize(MS_SIZE+8,MS_SIZE+8));CHECK(tries("fxaa",true)==1);CHECK(!tries("fxaa",true));
        CHECK(held->Resize(MS_SIZE,MS_SIZE));
        // "off" and "copy" are the same entries, one more of them
        CHECK(tries("off",false)==1);CHECK(!tries("off",false));
        CHECK(tries("copy",false)==1);
        CHECK(tries("fxaa",false)==1);
        device->Fail_Post_Prepare_For_Test(false);
        MsFrame copy;CHECK(ms_frame(device,back,copy).Samples==4);
        // a failed submit is no refusal
        RenderMultisample::Request(0);ms_frame(device,back,copy);
        RenderMultisample::Request(2);held->Fail_Submit_For_Test(1);
        CHECK(ms_frame(device,back,copy).Samples==1);
        CHECK(ms_frame(device,back,copy).Samples==2);
        RenderMultisample::Request(0);
        ms_frame(device,back,copy);
        device->Get_Gpu()->Fail_Scene_Samples_For_Test(2);
        RenderMultisample::Request(4);
        const MsPicture refused=ms_frame(device,back,fxaa);
        CHECK(refused.Active);CHECK(refused.Samples==1);CHECK(refused.Pixels==softened.Pixels);
        const MsPicture unsampled=ms_frame(device,back,classic);
        CHECK(!unsampled.Active);CHECK(unsampled.Samples==1);CHECK(unsampled.Pixels==plain.Pixels);
        CHECK(!device->Post_Textures_For_Test());
        if(back)back->Release();device->Release();
    }
    RenderMultisample::Request(0);
    SDL_SetLogOutputFunction(output,userdata);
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
    check_multisampling(api);
#endif
    api->Release();SDL_Quit();return failures?1:0;
}
int main(int argc,char **argv){CHECK(!RenderPost::EnvironmentAvailable(nullptr));CHECK(!RenderPost::SunShaftsAvailable(nullptr));int result=argc>1 && !std::strcmp(argv[1],"--gpu")?gpu():0;std::printf("Native atmosphere producer: %u checks, %u failures\n",checks,failures);return result?result:failures?1:0;}

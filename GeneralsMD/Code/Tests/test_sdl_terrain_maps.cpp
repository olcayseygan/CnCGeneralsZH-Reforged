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

// The ground's height, relief and ledge maps as the SDL device holds them.
#include "SdlTerrainMaps.h"
#include "PosixDevice9.h"
#include "SdlGpuFrame.h"
#include "Platform/RenderTerrain.h"
#include <SDL3/SDL.h>
#include <cstdio>
#include <cstring>
#include <vector>

static unsigned checks=0,failures=0;
#define CHECK(x) do {++checks;if(!(x)){++failures;std::printf("FAIL %u: %s\n",__LINE__,#x);}} while(0)

static PosixDevice9 *create_device(IDirect3D9 *&api)
{
    api=Direct3DCreate9(D3D_SDK_VERSION);if(!api)return nullptr;
    D3DPRESENT_PARAMETERS p={};p.BackBufferWidth=p.BackBufferHeight=64;
    p.BackBufferFormat=D3DFMT_X8R8G8B8;p.Windowed=1;
    IDirect3DDevice9 *device=nullptr;
    if(api->CreateDevice(0,D3DDEVTYPE_HAL,nullptr,0,&p,&device)!=D3D_OK)return nullptr;
    return static_cast<PosixDevice9 *>(device);
}

static void cpu()
{
    const unsigned int words[4]={0x00010002,0xFFFF0000,0x01020304,0x80000001};
    std::vector<uint16_t> halves;Sdl_Pack_Ledges(words,1,1,halves);
    CHECK((halves==std::vector<uint16_t>{0x0002,0x0001,0x0000,0xFFFF,0x0304,0x0102,0x0001,0x8000}));

    const unsigned char block[16]={0,0,0,0, 100,100,100,100, 100,100,100,100, 200,200,200,200};
    std::vector<unsigned char> halved;Sdl_Halve_Relief(block,2,2,halved);
    CHECK((halved==std::vector<unsigned char>(4,100)));
    const unsigned char row[12]={10,20,30,40, 30,40,50,60, 90,90,90,90};
    Sdl_Halve_Relief(row,3,1,halved);
    CHECK((halved==std::vector<unsigned char>{20,30,40,50}));

    // no GPU device behind a windowless one
    IDirect3D9 *api=nullptr;auto *device=create_device(api);CHECK(device);
    const unsigned char heights[4]={1,2,3,4};
    CHECK(!RenderTerrain::Available(device));CHECK(!RenderTerrain::SetHeights(device,heights,2,2));
    CHECK(!RenderTerrain::HoldsHeights(device));CHECK(!RenderTerrain::HoldsRelief(device));
    CHECK(!RenderTerrain::Available(static_cast<IDirect3DDevice9 *>(nullptr)));
    if(device)device->Release();
    if(api)api->Release();
}

// Flushes first, then waits on the copy's own fence before mapping.
static std::vector<uint8_t> read(SdlGpuFrame &frame,SDL_GPUTexture *texture,unsigned level,unsigned w,unsigned h,unsigned pixel)
{
    std::vector<uint8_t> result;
    CHECK(texture);if(!texture)return result;
    CHECK(frame.Flush());
    SDL_GPUTransferBufferCreateInfo info={};info.usage=SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;info.size=w*h*pixel;
    auto *transfer=SDL_CreateGPUTransferBuffer(frame.Device(),&info);CHECK(transfer);
    auto *commands=SDL_AcquireGPUCommandBuffer(frame.Device());CHECK(commands);
    if(!transfer||!commands) {
        if(commands)SDL_SubmitGPUCommandBuffer(commands);
        if(transfer)SDL_ReleaseGPUTransferBuffer(frame.Device(),transfer);
        return result;
    }
    auto *copy=SDL_BeginGPUCopyPass(commands);
    SDL_GPUTextureRegion source={};source.texture=texture;source.mip_level=level;source.w=w;source.h=h;source.d=1;
    SDL_GPUTextureTransferInfo destination={};destination.transfer_buffer=transfer;destination.pixels_per_row=w;destination.rows_per_layer=h;
    SDL_DownloadFromGPUTexture(copy,&source,&destination);SDL_EndGPUCopyPass(copy);
    auto *fence=SDL_SubmitGPUCommandBufferAndAcquireFence(commands);CHECK(fence);
    if(fence) {
        const bool waited=SDL_WaitForGPUFences(frame.Device(),true,&fence,1);CHECK(waited);
        if(!waited) {
            SDL_ReleaseGPUFence(frame.Device(),fence);SDL_ReleaseGPUTransferBuffer(frame.Device(),transfer);
            return result;
        }
        auto *mapped=static_cast<const uint8_t *>(SDL_MapGPUTransferBuffer(frame.Device(),transfer,false));CHECK(mapped);
        if(mapped){result.assign(mapped,mapped+w*h*pixel);SDL_UnmapGPUTransferBuffer(frame.Device(),transfer);}
        SDL_ReleaseGPUFence(frame.Device(),fence);
    }
    SDL_ReleaseGPUTransferBuffer(frame.Device(),transfer);return result;
}

static std::vector<uint8_t> ramp(unsigned count,unsigned step)
{
    std::vector<uint8_t> bytes(count);
    for(unsigned i=0;i<count;++i)bytes[i]=uint8_t(i*step+3);
    return bytes;
}

static int gpu()
{
    if(!SDL_Init(SDL_INIT_VIDEO)){std::printf("SKIP SDL: %s\n",SDL_GetError());return 77;}
    IDirect3D9 *api=nullptr;auto *device=create_device(api);
    if(!device || device->Create_Gpu_Frame(true)!=D3D_OK) {
        std::printf("SKIP GPU: %s\n",SDL_GetError());
        if(device)device->Release();
        if(api)api->Release();
        SDL_Quit();return 77;
    }
    SdlGpuFrame &frame=*device->Get_Gpu();
    const auto props=SDL_GetGPUDeviceProperties(frame.Device());
    std::printf("GPU: %s; driver %s\n",SDL_GetStringProperty(props,SDL_PROP_GPU_DEVICE_NAME_STRING,"unknown"),SDL_GetGPUDeviceDriver(frame.Device()));
    CHECK(RenderTerrain::Available(device));
    {
        SdlTerrainMaps maps;
        // odd widths, so rows are not four byte multiples
        const auto first=ramp(7*5,7),second=ramp(9*6,5),third=ramp(9*6,3);
        CHECK(maps.Set_Heights(frame,first.data(),7,5));
        CHECK(read(frame,maps.Heights(),0,7,5,1)==first);
        SDL_GPUTexture *old=maps.Heights();
        CHECK(maps.Set_Heights(frame,second.data(),9,6));
        CHECK(maps.Heights()!=old);
        CHECK(read(frame,maps.Heights(),0,9,6,1)==second);
        CHECK(maps.Set_Heights(frame,third.data(),9,6));
        CHECK(read(frame,maps.Heights(),0,9,6,1)==third);
        CHECK(!maps.Set_Heights(frame,third.data(),0,6));CHECK(!maps.Heights());
        CHECK(!maps.Set_Heights(frame,nullptr,9,6));CHECK(!maps.Heights());

        std::vector<unsigned char> relief(16*8*4);
        for(size_t i=0;i<relief.size();++i)relief[i]=uint8_t(40+i%4*50);
        CHECK(maps.Set_Relief(frame,relief.data(),16,8));
        for(unsigned level=0;level<3;++level) {
            const unsigned w=16>>level,h=8>>level;
            const auto pixels=read(frame,maps.Relief(),level,w,h,4);
            CHECK(pixels==std::vector<uint8_t>(relief.begin(),relief.begin()+w*h*4));
        }
        CHECK(!maps.Set_Relief(frame,relief.data(),16,0));CHECK(!maps.Relief());

        std::vector<unsigned int> words(3*2*4);
        for(unsigned i=0;i<words.size();++i)words[i]=(0xF000u+i)<<16|(0x0100u+i);
        CHECK(maps.Set_Ledges(frame,words.data(),3,2));
        const auto ledges=read(frame,maps.Ledges(),0,6,2,8);
        std::vector<uint16_t> packed;Sdl_Pack_Ledges(words.data(),3,2,packed);
        CHECK(ledges.size()==packed.size()*2 && !std::memcmp(ledges.data(),packed.data(),ledges.size()));
        CHECK(!maps.Set_Ledges(frame,words.data(),0,0));CHECK(!maps.Ledges());

        CHECK(maps.Set_Heights(frame,first.data(),7,5));
        maps.Release(frame);
        CHECK(!maps.Heights());CHECK(!maps.Relief());CHECK(!maps.Ledges());

        CHECK(!RenderTerrain::HoldsHeights(device));
        CHECK(RenderTerrain::SetHeights(device,first.data(),7,5));CHECK(RenderTerrain::HoldsHeights(device));
        CHECK(RenderTerrain::SetReliefMap(device,relief.data(),16,8));CHECK(RenderTerrain::HoldsRelief(device));
        CHECK(RenderTerrain::SetLedges(device,words.data(),3,2));
        CHECK(!RenderTerrain::SetHeights(device,first.data(),0,5));CHECK(!RenderTerrain::HoldsHeights(device));
        CHECK(frame.Flush());
    }
    device->Release();api->Release();SDL_Quit();return failures?1:0;
}

int main(int argc,char **argv)
{
    cpu();if(failures){std::printf("SDL terrain maps: %u checks, %u failures\n",checks,failures);return 1;}
    const int result=argc>1&&!std::strcmp(argv[1],"--gpu")?gpu():0;
    std::printf("SDL terrain maps: %u checks, %u failures\n",checks,failures);return result;
}

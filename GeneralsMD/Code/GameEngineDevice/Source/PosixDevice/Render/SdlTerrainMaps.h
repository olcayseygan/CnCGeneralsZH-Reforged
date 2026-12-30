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

// The ground's height, relief and ledge textures. A zero sized or refused map drops the one held.
#pragma once
#include <SDL3/SDL_gpu.h>
#include <stdint.h>
#include <vector>

class SdlGpuFrame;

class SdlTerrainMaps
{
public:
    bool Set_Heights(SdlGpuFrame &frame, const unsigned char *bytes, unsigned width, unsigned height);
    bool Set_Relief(SdlGpuFrame &frame, const unsigned char *rgba, unsigned width, unsigned height);
    bool Set_Ledges(SdlGpuFrame &frame, const unsigned int *words, unsigned width, unsigned height);
    SDL_GPUTexture *Heights() const { return HeightsMap.Texture; }
    SDL_GPUTexture *Relief() const { return ReliefMap.Texture; }
    SDL_GPUTexture *Ledges() const { return LedgesMap.Texture; }
    unsigned Heights_Width() const { return HeightsMap.Width; }
    unsigned Heights_Height() const { return HeightsMap.Height; }
    void Release(SdlGpuFrame &frame);

private:
    struct Map { SDL_GPUTexture *Texture = nullptr; unsigned Width = 0, Height = 0; };
    static void Drop(SdlGpuFrame &frame, Map &map);
    static bool Hold(SdlGpuFrame &frame, Map &map, SDL_GPUTextureFormat format, unsigned width, unsigned height, unsigned levels);
    static bool Send(SdlGpuFrame &frame, Map &map, unsigned level, unsigned width, unsigned height, const void *data, uint32_t bytes);
    Map HeightsMap, ReliefMap, LedgesMap;
};

// Four words a cell become eight halves, low half first.
void Sdl_Pack_Ledges(const unsigned int *words, unsigned width, unsigned height, std::vector<uint16_t> &out);
// The next mip level of an RGBA8 map, box filtered.
void Sdl_Halve_Relief(const unsigned char *rgba, unsigned width, unsigned height, std::vector<unsigned char> &out);

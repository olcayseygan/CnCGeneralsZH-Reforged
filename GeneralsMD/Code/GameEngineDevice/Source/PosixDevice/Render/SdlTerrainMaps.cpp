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

#include "SdlTerrainMaps.h"
#include "SdlGpuFrame.h"
#include <algorithm>
#include <cstring>

void Sdl_Pack_Ledges(const unsigned int *words, unsigned width, unsigned height, std::vector<uint16_t> &out)
{
    const size_t count = size_t(width) * height * 4;
    out.resize(count * 2);
    for (size_t i = 0; i < count; ++i) {
        out[i * 2] = uint16_t(words[i] & 0xffffu);
        out[i * 2 + 1] = uint16_t(words[i] >> 16);
    }
}

void Sdl_Halve_Relief(const unsigned char *rgba, unsigned width, unsigned height, std::vector<unsigned char> &out)
{
    const unsigned w = std::max(width / 2, 1u), h = std::max(height / 2, 1u);
    out.resize(size_t(w) * h * 4);
    for (unsigned y = 0; y < h; ++y) {
        const unsigned char *top = rgba + size_t(std::min(y * 2, height - 1)) * width * 4;
        const unsigned char *bottom = rgba + size_t(std::min(y * 2 + 1, height - 1)) * width * 4;
        for (unsigned x = 0; x < w; ++x) {
            const unsigned left = std::min(x * 2, width - 1) * 4, right = std::min(x * 2 + 1, width - 1) * 4;
            for (unsigned c = 0; c < 4; ++c) {
                out[(size_t(y) * w + x) * 4 + c] = (unsigned char)((top[left + c] + top[right + c]
                    + bottom[left + c] + bottom[right + c] + 2) / 4);
            }
        }
    }
}

void SdlTerrainMaps::Drop(SdlGpuFrame &frame, Map &map)
{
    if (map.Texture) frame.Release_After_Batch(map.Texture, nullptr);
    map = Map();
}

bool SdlTerrainMaps::Hold(SdlGpuFrame &frame, Map &map, SDL_GPUTextureFormat format, unsigned width, unsigned height,
    unsigned levels)
{
    if (map.Texture && map.Width == width && map.Height == height) return true;
    Drop(frame, map);
    SDL_GPUTextureCreateInfo info = {};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = format;
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = width;
    info.height = height;
    info.layer_count_or_depth = 1;
    info.num_levels = levels;
    map.Texture = SDL_CreateGPUTexture(frame.Device(), &info);
    if (!map.Texture) return false;
    map.Width = width;
    map.Height = height;
    return true;
}

bool SdlTerrainMaps::Send(SdlGpuFrame &frame, Map &map, unsigned level, unsigned width, unsigned height, const void *data,
    uint32_t bytes)
{
    uint32_t offset = 0;
    uint8_t *to = frame.Upload_Space(bytes, offset);
    if (to) std::memcpy(to, data, bytes);
    if (to && frame.Queue_Texture_Upload(map.Texture, level, width, height, offset)) return true;
    Drop(frame, map);
    return false;
}

bool SdlTerrainMaps::Set_Heights(SdlGpuFrame &frame, const unsigned char *bytes, unsigned width, unsigned height)
{
    if (!bytes || !width || !height) {
        Drop(frame, HeightsMap);
        return false;
    }
    return Hold(frame, HeightsMap, SDL_GPU_TEXTUREFORMAT_R8_UNORM, width, height, 1)
        && Send(frame, HeightsMap, 0, width, height, bytes, width * height);
}

bool SdlTerrainMaps::Set_Relief(SdlGpuFrame &frame, const unsigned char *rgba, unsigned width, unsigned height)
{
    if (!rgba || !width || !height) {
        Drop(frame, ReliefMap);
        return false;
    }
    // the atlas's own three levels: a fourth would read across the tiles' borders
    unsigned levels = 1;
    while (levels < 3 && (std::max(width, height) >> levels)) ++levels;
    if (!Hold(frame, ReliefMap, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, width, height, levels)
        || !Send(frame, ReliefMap, 0, width, height, rgba, width * height * 4)) return false;
    std::vector<unsigned char> level, next;
    for (unsigned i = 1; i < levels; ++i) {
        Sdl_Halve_Relief(i == 1 ? rgba : level.data(), width, height, next);
        level.swap(next);
        width = std::max(width / 2, 1u);
        height = std::max(height / 2, 1u);
        if (!Send(frame, ReliefMap, i, width, height, level.data(), uint32_t(level.size()))) return false;
    }
    return true;
}

bool SdlTerrainMaps::Set_Ledges(SdlGpuFrame &frame, const unsigned int *words, unsigned width, unsigned height)
{
    if (!words || !width || !height) {
        Drop(frame, LedgesMap);
        return false;
    }
    if (!Hold(frame, LedgesMap, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_UNORM, width * 2, height, 1)) return false;
    std::vector<uint16_t> halves;
    Sdl_Pack_Ledges(words, width, height, halves);
    return Send(frame, LedgesMap, 0, width * 2, height, halves.data(), uint32_t(halves.size() * sizeof(uint16_t)));
}

void SdlTerrainMaps::Release(SdlGpuFrame &frame)
{
    Drop(frame, HeightsMap);
    Drop(frame, ReliefMap);
    Drop(frame, LedgesMap);
}

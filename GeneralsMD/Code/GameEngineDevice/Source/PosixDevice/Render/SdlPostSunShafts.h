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

// The sun shafts' four passes over the unresolved scene. Caller owns the settings and their clamp.
#pragma once
#include "SdlPostOcclusion.h"
#include "Platform/SunShafts.h"
#include <string>

struct SdlPostSunShaftMaps
{
    SDL_GPUTexture *Sun = nullptr;
    SDL_GPUTexture *Heights = nullptr; // null means no terrain to hold casters against
    float SunFromWorld[16] = {};
    float Bias = 0, ShadowStrength = 0;
    float HeightsMapping[3] = {};
};

class SdlPostSunShafts
{
public:
    SdlPostSunShafts();
    ~SdlPostSunShafts();
    SdlPostSunShafts(const SdlPostSunShafts &) = delete;
    SdlPostSunShafts &operator=(const SdlPostSunShafts &) = delete;
    // inputs is the BeforeTransparent capture of this scene. False records nothing: no strength, no sun
    // map, a second call for the same scene identity, or a refusal that Error() names.
    bool Apply(SdlGpuFrame &frame, const SdlTarget &scene, const SdlPostSceneInputs &inputs,
        const SunShafts::Settings &settings, const SdlPostSunShaftMaps &maps);
    bool Release(SdlGpuFrame &frame);
    // tests: the count the last composite's pipeline was created with
    unsigned Composite_Samples() const;
    const std::string &Error() const;
    // The frame MUST outlive this module. Borrowed maps and depth stay alive and unchanged through
    // submission; retire replacements via frame.Release_After_Batch.
private:
    void Abandon();
    struct Impl;
    Impl *State;
};

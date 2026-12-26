/* Copyright 2026. SPDX-License-Identifier: GPL-3.0-or-later */
// The candidate looks of the Modern water, one table row each: the waves' heights and wind, and the
// colour, clearness, mirror and foam its pixel text is written with.  ZH_WATER_LOOK picks the row for
// the whole run, so one exe shoots them all; the switch and the losing rows go once one is chosen.
#pragma once
#include <cstdio>
#include <cstdlib>
#include <string>
#include "Platform/WaterCleanSpectrum.h"

namespace WaterLook {
struct Look {
    double heights[3];                      // world-space RMS of the swell, the waves and the ripples
    WaterCleanSpectrum::Parameters spectrum;
    float bodyColour[3];                    // linear light scattered out of deep water
    float bodyAmount;                       // how far it replaces the shared source, 0 to 1
    float mapColourAmount;                  // how far the map's own water texture replaces both
    float extinction;                       // exponent on the transmission: under 1 clearer, over 1 murkier
    float mirrorFloor;                      // reflectance looking straight down, added under the Fresnel curve
    float reflectionGain;
    float foamThreshold;                    // surface compression a crest breaks at; higher breaks more
    float foamOpacity;
    float foamPores;                        // how much fine noise opens up a crest's foam, 0 to 1
    float reflectionRolloff;                // flattens a bright cloud's mirror picture before the gain, 0 for none
    float relief;                    // how much a wave's lit face and crest stand out in the body colour
};
enum { Fork, OpenSea, ClearShallows, StillMirror, Storm, MapColours, Count };

inline WaterCleanSpectrum::Parameters Wind(double speed, double swell) {
    WaterCleanSpectrum::Parameters spectrum;
    spectrum.windSpeed = speed;
    spectrum.swell = swell;
    return spectrum;
}
inline const Look &Row(int index) {
    static const Look rows[Count] = {
        {{1.50, 0.75, 0.18}, Wind(8.7, 0.7), {0.0f, 0.0f, 0.0f}, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.73f, 0.48f, 0.0f, 0.0f, 0.0f},
        {{2.10, 1.05, 0.22}, Wind(11.0, 0.6), {0.004f, 0.050f, 0.105f}, 0.8f, 0.0f, 1.0f, 0.0f, 1.0f, 0.76f, 0.80f, 0.8f, 0.0f, 0.9f},
        {{0.70, 0.42, 0.13}, Wind(6.0, 0.7), {0.008f, 0.180f, 0.200f}, 0.85f, 0.0f, 0.45f, 0.0f, 0.9f, 0.62f, 0.40f, 0.8f, 0.0f, 0.6f},
        {{0.22, 0.10, 0.04}, Wind(4.0, 0.8), {0.004f, 0.040f, 0.060f}, 0.6f, 0.0f, 1.0f, 0.30f, 1.5f, 0.40f, 0.30f, 0.0f, 3.0f, 0.2f},
        {{3.20, 1.60, 0.30}, Wind(16.0, 0.4), {0.010f, 0.030f, 0.036f}, 0.95f, 0.0f, 2.0f, 0.0f, 0.65f, 0.79f, 0.90f, 1.0f, 0.0f, 1.2f},
        {{1.20, 0.65, 0.16}, Wind(8.0, 0.7), {0.0f, 0.0f, 0.0f}, 0.0f, 0.55f, 1.0f, 0.0f, 0.85f, 0.73f, 0.60f, 0.8f, 0.0f, 0.9f},
    };
    return rows[index >= 0 && index < Count ? index : Fork];
}
inline const Look &Current() {
    static const char *const asked = std::getenv("ZH_WATER_LOOK");
    static const Look &look = Row(asked ? std::atoi(asked) : Fork);
    return look;
}
inline std::string ShaderDefines(const Look &look) {
    char defines[768];
    std::snprintf(defines, sizeof(defines),
        "#define LOOK_BODY_COLOUR float3(%.6f,%.6f,%.6f)\n#define LOOK_BODY_AMOUNT %.6f\n"
        "#define LOOK_MAP_COLOUR_AMOUNT %.6f\n#define LOOK_EXTINCTION %.6f\n#define LOOK_MIRROR_FLOOR %.6f\n"
        "#define LOOK_REFLECTION_GAIN %.6f\n#define LOOK_FOAM_THRESHOLD %.6f\n#define LOOK_FOAM_OPACITY %.6f\n"
        "#define LOOK_FOAM_PORES %.6f\n#define LOOK_REFLECTION_ROLLOFF %.6f\n#define LOOK_RELIEF %.6f\n",
        look.bodyColour[0], look.bodyColour[1], look.bodyColour[2], look.bodyAmount, look.mapColourAmount,
        look.extinction, look.mirrorFloor, look.reflectionGain, look.foamThreshold, look.foamOpacity,
        look.foamPores, look.reflectionRolloff, look.relief);
    return defines;
}
}

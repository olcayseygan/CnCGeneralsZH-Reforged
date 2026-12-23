/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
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
// Modified 2026 by Olcay Seygan for Zero Hour Reforged; see the git history.

// The skin of a building being taken (DRAW_EFFECT_CAPTURE).  Appended to that one program after
// DRAW_EFFECT_SAMPLING, whose noise and surface it uses.

#pragma once

const int CAPTURE_TALLEST = 1000;
const float CAPTURE_HIGHEST_FOOT = 1023.0f;
const float CAPTURE_FOOT_STEPS = 16.0f;

/** DrawEffectParameters for it: x the wall clock in seconds; y the share taken, or one plus the share
	* of the moment after once it is won; z the height in whole units times 1024 plus the foot's world z in
	* sixteenths; w the captor's colour as one whole number, which a float holds. */
inline void CaptureShader_Pack(float seconds, float held, float won, float foot, int height,
	unsigned colour, float parameters[4])
{
	if (height < 1) height = 1;
	if (height > CAPTURE_TALLEST) height = CAPTURE_TALLEST;
	if (foot < 0.0f) foot = 0.0f;
	if (foot > CAPTURE_HIGHEST_FOOT) foot = CAPTURE_HIGHEST_FOOT;
	parameters[0] = seconds;
	parameters[1] = (won > 0.0f) ? 1.0f + won : held;
	parameters[2] = 1024.0f * (float)height + (float)(int)(foot * CAPTURE_FOOT_STEPS) / CAPTURE_FOOT_STEPS;
	parameters[3] = (float)(colour & 0x00ffffffu);
}

/* Small plates in the captor's colour turn over in spreading patches, each with a flash as it goes; won,
	they fall away in the same order.  Each plate has a tone of its own, a dark seam and a lit upper edge,
	so a covered wall reads as plating and not as one flat colour, and a sheen walks over it. */
#define CAPTURE_SAMPLING \
	"float4 effect_capture(float4 current, float4 position)\n" \
	"{\n" \
	"    float3 world; float3 surface; float facing;\n" \
	"    effect_surface(position, world, surface, facing);\n" \
	"    float t = DrawEffectParameters.x;\n" \
	"    float held = saturate(DrawEffectParameters.y);\n" \
	"    float won = saturate(DrawEffectParameters.y - 1.0);\n" \
	"    float height = floor(DrawEffectParameters.z / 1024.0);\n" \
	"    float rise = saturate((world.z - (DrawEffectParameters.z - 1024.0 * height)) / height);\n" \
	"    float red = floor(DrawEffectParameters.w / 65536.0);\n" \
	"    float green = floor((DrawEffectParameters.w - red * 65536.0) / 256.0);\n" \
	"    float blue = DrawEffectParameters.w - red * 65536.0 - green * 256.0;\n" \
	"    float3 paint = float3(red, green, blue) / 255.0;\n" \
	"    float3 glow = lerp(paint, 1.0, 0.18);\n" \
	"\n" \
	"    /* a step off the surface, or a wall lying on a plate's border flickers between two */\n" \
	"    float3 at = (world - surface * 0.6) / 4.5;\n" \
	"    float3 plate = floor(at);\n" \
	"    float tone = effect_hash(plate + 7.0);\n" \
	"    float patches = saturate(effect_noise(plate * 0.13) * 1.5 - 0.25);\n" \
	"    float order = patches * 0.6 + effect_hash(plate) * 0.18 + rise * 0.22;\n" \
	"\n" \
	"    float taking = 1.0 - step(0.0001, won);\n" \
	"    float turned = held * 1.04 - order;\n" \
	"    float gone = won * 1.25 - order;\n" \
	"    float on = step(0.0, turned) * lerp(step(gone, 0.0), 1.0, taking);\n" \
	"    float fresh = taking * step(0.0, turned) * exp(-turned * 45.0) + (1.0 - taking) * exp(-abs(gone) * 22.0);\n" \
	"    float soon = taking * step(turned, 0.0) * step(-0.03, turned) * (0.5 + 0.5 * sin(t * 9.0 + order * 50.0));\n" \
	"\n" \
	"    /* from far off the plates are a few pixels wide, and their edges would only shimmer */\n" \
	"    float3 across = fwidth(world) / 4.5;\n" \
	"    float3 seen = saturate(1.6 - across * 5.0) * (1.0 - abs(surface));\n" \
	"    float3 border = frac(at) - 0.5;\n" \
	"    float3 seams = smoothstep(0.43 - across, 0.47, abs(border)) * seen;\n" \
	"    float3 edges = smoothstep(0.29 - across, 0.36, border) * seen;\n" \
	"    float seam = max(seams.x, max(seams.y, seams.z));\n" \
	"    float edge = max(edges.x, max(edges.y, edges.z)) * (1.0 - seam);\n" \
	"    float sheen = pow(0.5 + 0.5 * sin(dot(world, float3(0.055, 0.04, 0.09)) - t * 1.5 + tone * 0.9), 10.0);\n" \
	"\n" \
	"    float grey = dot(current.rgb, float3(0.299, 0.587, 0.114));\n" \
	"    float3 wash = paint * (0.16 + 1.4 * grey) * lerp(0.78, 1.22, tone);\n" \
	"    current.rgb = lerp(current.rgb, wash * (1.0 - 0.5 * seam), 0.66 * on);\n" \
	"    current.rgb += glow * on * (edge * 0.1 + sheen * 0.16 * (1.0 - seam));\n" \
	"    current.rgb += glow * (1.0 - 0.6 * seam) * (fresh * 1.2 + soon * 0.25);\n" \
	"    return current;\n" \
	"}\n" \
	"\n"

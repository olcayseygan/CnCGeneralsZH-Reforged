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

// terrainclose.h: the shader text of the ground from close up, for ffshader.h's ground programs.

#pragma once

// The ground from close up, with the relief.  An HD tile has 6.4 texels a world unit and the wheel's
// closest zoom draws one over five or six pixels, so near the ground the tile gives only its colour and
// a drawn ground gives the grain: eight of them in two texture arrays (Tools/ground_close.py), t14 its
// colour over its own mean, halved, with the height in alpha, and t15 the rise along the row in alpha
// and down the column in green over TERRAIN_CLOSE_SLOPE, with the roughness in red.  A ground repeats
// every TERRAIN_CLOSE_UNITS world units (the asphalt, whose stones would else be fists, every
// TERRAIN_CLOSE_UNITS_ASPHALT) and is laid twice, the second time turned 37 degrees, a slow noise
// choosing between the two, so no repeat shows.
// The tile's colour comes from the calm atlas at t9 (TerrainClose.h), a quarter of the atlas's
// size: the tile without its fine marks, and in alpha which ground its class takes, nought for none.
// A class with none, and every class when the sheets are missing, stays the painting.
// All of it comes in from TERRAIN_CLOSE_FROM to TERRAIN_CLOSE_FULL pixels a texel of the tile.  The
// match's own height draws about 0.9, so the picture there is the tile's, untouched.
// The grain's height moves it by the eye's lean, TERRAIN_CLOSE_DEPTH world units in all, and takes part
// where two tiles meet; its rise bends the light, its roughness gives the glint.
// A road keeps its own picture, lines and cracks and edges where they are painted, and takes
// TERRAIN_CLOSE_ROAD of the grain over it; which ground it takes is NormalLightDirection[3].z.  A
// cliff's ledges take the grain of the lid's class or the rock's the same way.  A road fades in by the
// HD tile's TERRAIN_CLOSE_TILE_TEXELS a unit, not its own texture's, which the detail option shrinks.
// The ground's number changes from calm texel to calm texel where snow lies in patches, so it is read up
// to TERRAIN_CLOSE_STRAY / 2 texels aside, under the border's one, and the patch's edge comes out ragged.
#define TERRAIN_CLOSE_UNITS "36.0"
#define TERRAIN_CLOSE_UNITS_ASPHALT "22.0"
#define TERRAIN_CLOSE_ASPHALT "6"
#define TERRAIN_CLOSE_SLOPE "2.0"
#define TERRAIN_CLOSE_FROM "1.2"
#define TERRAIN_CLOSE_FULL "2.4"
#define TERRAIN_CLOSE_DEPTH "0.35"
#define TERRAIN_CLOSE_ROAD "0.65"
#define TERRAIN_CLOSE_TILE_TEXELS "6.4"
#define TERRAIN_CLOSE_RAGGED "3.7"
#define TERRAIN_CLOSE_STRAY "1.9"
#define TERRAIN_CLOSE_FUNCTIONS \
	"Texture2D TerrainCalm : register(t9);\n" \
	"Texture2DArray TerrainCloseColour : register(t14);\n" \
	"Texture2DArray TerrainCloseSurface : register(t15);\n" \
	"SamplerState TerrainCloseSampler : register(s7);\n" \
	"static float2 terrain_close_slope;\n" \
	"\n" \
	"float terrain_close_weight(float2 size, float4 along)\n" \
	"{\n" \
	"    float texels = min(length(along.xy * size), length(along.zw * size));\n" \
	"    return smoothstep(" TERRAIN_CLOSE_FROM ", " TERRAIN_CLOSE_FULL ", 1.0 / max(texels, 1e-6));\n" \
	"}\n" \
	"\n" \
	"int terrain_close_ground(float2 uv, float2 stray)\n" \
	"{\n" \
	"    uint width, height;\n" \
	"    TerrainCalm.GetDimensions(width, height);\n" \
	"    if (width == 0) return -1;\n" \
	"    return (int)(TerrainCalm.Load(int3(int2(uv * float2(width, height) + stray), 0)).a * 255.0 + 0.5) - 1;\n" \
	"}\n" \
	"\n" \
	"float2 terrain_close_stray(float2 world)\n" \
	"{\n" \
	"    float2 at = world * " TERRAIN_CLOSE_RAGGED ";\n" \
	"    return (float2(terrain_value_noise(at), terrain_value_noise(at.yx + 31.0)) - 0.5) * " TERRAIN_CLOSE_STRAY ";\n" \
	"}\n" \
	"\n" \
	"float2 terrain_close_turn(float2 at)\n" \
	"{\n" \
	"    return float2(0.7986 * at.x - 0.6018 * at.y, 0.6018 * at.x + 0.7986 * at.y);\n" \
	"}\n" \
	"\n" \
	"float4 terrain_close_grain(int ground, float2 plane, float2 lean, float2 across, float2 down, out float3 surface)\n" \
	"{\n" \
	"    float repeats = 1.0 / (ground == " TERRAIN_CLOSE_ASPHALT " ? " TERRAIN_CLOSE_UNITS_ASPHALT " : " TERRAIN_CLOSE_UNITS ");\n" \
	"    float other = smoothstep(0.4, 0.6, terrain_value_noise(plane / 9.0));\n" \
	"    float2 shift = float2(0.37, 0.61);\n" \
	"    across *= repeats;\n" \
	"    down *= repeats;\n" \
	"    float2 turned_across = terrain_close_turn(across);\n" \
	"    float2 turned_down = terrain_close_turn(down);\n" \
	"    float2 at = plane * repeats;\n" \
	"    float level = other < 0.5\n" \
	"        ? TerrainCloseColour.SampleGrad(TerrainCloseSampler, float3(at, ground), across, down).a\n" \
	"        : TerrainCloseColour.SampleGrad(TerrainCloseSampler, float3(terrain_close_turn(at) + shift, ground), turned_across, turned_down).a;\n" \
	"    at += lean * (level - 0.5) * " TERRAIN_CLOSE_DEPTH " * repeats;\n" \
	"    float3 one = float3(at, ground);\n" \
	"    float3 two = float3(terrain_close_turn(at) + shift, ground);\n" \
	"    float4 grain = lerp(TerrainCloseColour.SampleGrad(TerrainCloseSampler, one, across, down),\n" \
	"                        TerrainCloseColour.SampleGrad(TerrainCloseSampler, two, turned_across, turned_down), other);\n" \
	"    float4 first = TerrainCloseSurface.SampleGrad(TerrainCloseSampler, one, across, down);\n" \
	"    float4 second = TerrainCloseSurface.SampleGrad(TerrainCloseSampler, two, turned_across, turned_down);\n" \
	"    float2 rise = (first.ag * 255.0 - 128.0) / 127.0;\n" \
	"    float2 turned = (second.ag * 255.0 - 128.0) / 127.0;\n" \
	"    turned = float2(0.7986 * turned.x + 0.6018 * turned.y, -0.6018 * turned.x + 0.7986 * turned.y);\n" \
	"    surface = float3(lerp(rise, turned, other) * " TERRAIN_CLOSE_SLOPE ", lerp(first.r, second.r, other));\n" \
	"    return float4(grain.rgb * 2.0, grain.a);\n" \
	"}\n" \
	"\n" \
	"float2 terrain_close_lean(float3 eye)\n" \
	"{\n" \
	"    return eye.xy / max(eye.z, 0.4);\n" \
	"}\n" \
	"\n" \
	"float2 terrain_close_layer(float4 position, float2 uv, float4 along, inout float4 texel, inout float4 relief)\n" \
	"{\n" \
	"    float3 world;\n" \
	"    float3 eye = terrain_eye(position, world);\n" \
	"    float2 across = ddx(world.xy);\n" \
	"    float2 down = ddy(world.xy);\n" \
	"    uint width, height;\n" \
	"    TerrainRelief.GetDimensions(width, height);\n" \
	"    float weight = terrain_close_weight(float2(width, height), along);\n" \
	"    float2 slope = float2(0.0, 0.0);\n" \
	"    [branch] if (weight > 0.0) {\n" \
	"        int ground = terrain_close_ground(uv, terrain_close_stray(world.xy));\n" \
	"        [branch] if (ground >= 0) {\n" \
	"            float3 surface;\n" \
	"            float4 grain = terrain_close_grain(ground, world.xy, terrain_close_lean(eye), across, down, surface);\n" \
	"            float3 calm = TerrainCalm.SampleLevel(Sampler0, uv, 0.0).rgb;\n" \
	"            texel.rgb = lerp(texel.rgb, saturate(calm * grain.rgb), weight);\n" \
	"            relief = lerp(relief, float4(0.0, 0.0, grain.a, surface.z), weight);\n" \
	"            slope = surface.xy * weight;\n" \
	"        }\n" \
	"    }\n" \
	"    return slope;\n" \
	"}\n" \
	"\n" \
	"float3 terrain_close_bend(float3 normal, float share)\n" \
	"{\n" \
	"    return normalize(normal - float3(terrain_close_slope * share, 0.0));\n" \
	"}\n" \
	"\n"
// A road's grain, worked out before the light; the opening lays it over the road's own texel.
#define TERRAIN_CLOSE_ROAD_FUNCTIONS \
	"static float3 terrain_close_tint;\n" \
	"static float terrain_close_rough;\n" \
	"\n" \
	"void terrain_close_road_prepare(float4 position)\n" \
	"{\n" \
	"    float3 world;\n" \
	"    float3 eye = terrain_eye(position, world);\n" \
	"    float2 across = ddx(world.xy);\n" \
	"    float2 down = ddy(world.xy);\n" \
	"    float weight = terrain_close_weight(float2(" TERRAIN_CLOSE_TILE_TEXELS ", " TERRAIN_CLOSE_TILE_TEXELS "), float4(across, down));\n" \
	"    terrain_close_tint = float3(1.0, 1.0, 1.0);\n" \
	"    terrain_close_slope = float2(0.0, 0.0);\n" \
	"    terrain_close_rough = 1.0;\n" \
	"    [branch] if (weight > 0.0) {\n" \
	"        float3 surface;\n" \
	"        float4 grain = terrain_close_grain((int)(NormalLightDirection[3].z + 0.5), world.xy,\n" \
	"                                           terrain_close_lean(eye), across, down, surface);\n" \
	"        terrain_close_tint = lerp(terrain_close_tint, grain.rgb, weight * " TERRAIN_CLOSE_ROAD ");\n" \
	"        terrain_close_slope = surface.xy * weight;\n" \
	"        terrain_close_rough = lerp(1.0, surface.z, weight);\n" \
	"    }\n" \
	"}\n" \
	"\n" \
	"float4 terrain_close_road(float4 painted)\n" \
	"{\n" \
	"    return float4(saturate(painted.rgb * terrain_close_tint) + terrain_sheen, painted.a);\n" \
	"}\n" \
	"\n"

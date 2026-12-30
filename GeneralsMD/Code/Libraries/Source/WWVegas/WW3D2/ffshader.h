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
// Modified 2026 by İlyas Akın for the macOS/Linux port; see NOTICE.md and the git history.

/*
** The fixed-function texture stages, written out as HLSL.
**
** D3D11 has no texture stage combiners, so the Direct3D 11 backend has to say in a shader
** what the stages were computing.  -ffprobe counted what the game actually asks for across four
** maps: 28 distinct combiner programs, never more than two stages, and a vocabulary of five
** operations over four arguments.  This turns one of those descriptions into the shader.
**
** It generates for D3D9 first, on purpose.  A pixel shader on the existing device can be compared
** against the fixed-function pipeline it replaces with tree-check.ps1, which turns the phase from
** one untestable port into a generator that is proved against the real game before any of it is
** carried to a second backend.  Fog and the alpha test are not generated for that reason: D3D9
** still applies both around a pixel shader, so leaving them alone keeps the comparison to the one
** thing being replaced.  D3D11 has neither and will want them here.
*/

#ifndef FFSHADER_H
#define FFSHADER_H

#include "ffstate.h"
#include "terrainclose.h"

#include <string>

// Two is what the game uses everywhere except the water, which sets four: the river texture, the
// sparkles, the noise and the shroud.  The generator refuses a description with more rather than
// emitting a shader nobody has compared against anything.
const unsigned MAXIMUM_COMBINER_STAGES = 4;

// One texture stage, in the terms D3D8 set it in.  Arguments carry D3DTA_COMPLEMENT and
// D3DTA_ALPHAREPLICATE the way the device does; the generator applies both.
struct CombinerStage
{
	FixedFunctionValue ColourOperation;
	FixedFunctionValue ColourArgument0;
	FixedFunctionValue ColourArgument1;
	FixedFunctionValue ColourArgument2;
	FixedFunctionValue AlphaOperation;
	FixedFunctionValue AlphaArgument0;
	FixedFunctionValue AlphaArgument1;
	FixedFunctionValue AlphaArgument2;
	FixedFunctionValue TextureCoordinateIndex;
	bool  TextureBound;
};

// What a draw asks the combiners to compute.  Stages past StageCount are not read.
// The two pieces of the D3D9 pixel pipeline that are neither texture stages nor shader
// instructions.  D3D9 applies both around a bound pixel shader and D3D11 has neither, so they are
// part of the program on one profile and absent from it on the other.  The alpha reference and the
// fog colour are not here: they are uniforms, and two draws differing only in one are one program.
struct PixelPipelineDescription
{
	bool AlphaTestEnabled;

	// D3DCMP_*, the comparison the surviving alpha has to pass.
	FixedFunctionValue AlphaFunction;

	bool FogEnabled;

	// The draw goes into a multisampled scene with alpha to coverage on (a GREATER or
	// GREATEREQUAL test, DX11BackendClass::Alpha_To_Coverage).  In place of the clip the alpha is
	// sharpened about the reference to about a pixel's width, so a cut edge covers its samples
	// across one pixel and a mipmap's faded alpha above the reference still covers them all.
	bool AlphaToCoverage = false;

	// D3D11 only: the ground's vertex colour holds what the sun leaves (DX11BackendClass::
	// Set_Terrain_Relight), and the program adds the map's sun from the heights' own smooth normal
	// before anything reads the colour (TERRAIN_RELIGHT_SAMPLING).  Key suffix ",T".
	bool TerrainRelight = false;

	// D3D11 only, and only with TerrainRelight: the Ground Relief option.  The ground's own relief at
	// t10 bends the sun's normal and decides the blend between its two tiles (TERRAIN_RELIEF_SAMPLING).
	// Key suffix ",N".
	bool TerrainRelief = false;
	// And with TerrainRelief: a road, whose stage 0 is no atlas.  It takes the drawn ground's grain from
	// close up and nothing else (TERRAIN_RELIEF_ROAD_SAMPLING).  ",NR".
	bool TerrainReliefRoad = false;

	// D3D11 only, and only with TerrainRelight: the Snow Cover option.  Lying snow and the tracks through
	// it, at t12 and t13, over the ground's own texel and light (TERRAIN_SNOW_FUNCTIONS).  Key suffix ",S".
	bool TerrainSnow = false;
	// And with TerrainSnow: a road over it, which takes the tracks and is never snowed under.  ",SR".
	bool TerrainSnowRoad = false;
};

struct CombinerDescription
{
	CombinerStage Stages[MAXIMUM_COMBINER_STAGES];
	unsigned      StageCount;

	// Only read when generating for D3D11.  On D3D9 the device still applies both itself around a
	// bound pixel shader, and generating them there would apply each of them twice.
	PixelPipelineDescription PixelPipeline;

	// D3D11 only: take the pixel back out of clip space, look it up in the sun's depth buffer at t5
	// and darken it by how much of the filter comes back blocked.  No vertex half is involved: the
	// position comes from SV_Position and one matrix, which is what keeps this off the varyings the
	// two generators have to agree on.  SHADOW-MAP-PLAN.md phase 2.
	bool ShadowReceiving = false;

	// D3DRS_SPECULARENABLE: after the stages the pixel gains the vertex's specular colour, RGB only
	// (D3DRENDERSTATETYPE: "added to the base color after the texture cascade but before alpha
	// blending").  Every profile writes it, D3D9's included: D3D9 does the add only for its
	// fixed-function stages, and a bound pixel shader, which the D3D9 profile's program is, replaces
	// it ("Writing HLSL Shaders in Direct3D 9").  Initialised here for a caller that fills the rest
	// field by field.
	bool SpecularAdd = false;

	// D3D11 only: the vertex half carries a fire's glow in the specular slot (VertexPipelineDescription::
	// SmokeGlow), and it is added after the shadow and the smoke's own shade, scaled by the last
	// stage's texel the way the stages scale the diffuse colour.  Baked into the vertex colour, the
	// glow of a fire behind a plume went dark with the plume's far side.  Replaces SpecularAdd, whose
	// slot it takes.  Initialised here for a caller that fills the rest field by field.
	bool SmokeGlow = false;

	// D3D11 only: a sorted particle billboard fades out where it comes within a few units of what
	// is already drawn behind it, read from a copy of the scene's depth at t7 (SOFT_PARTICLE_SAMPLING).
	// Without it a smoke or fire sprite cuts a straight line wherever it passes through the ground or
	// a building.  SOFT_PARTICLE_ALPHA fades the alpha alone, which is what a SRCALPHA blend reads;
	// SOFT_PARTICLE_COLOUR fades the colour as well, for a blend that adds the colour unweighted.
	unsigned SoftParticle = 0;

	// D3D11 only: a look the scene asked for on this one object (DRAW_EFFECT_*), written after the
	// fog and the alpha test (DRAW_EFFECT_SAMPLING).  RTS3DScene::renderOneObject picks it and
	// the mesh renderer hands it to the backend around each of the object's draws.
	unsigned DrawEffect = 0;

	// D3D11 only: a sorted billboard of a fire or explosion system (FIRE_LOOK_*, FIRE_LOOK_SAMPLING).
	// FIRE_LOOK_ALPHA wears the flame away through the alpha, for a SRCALPHA blend; FIRE_LOOK_COLOUR
	// through the colour, for an additive one.  FIRE_LOOK_FLIPBOOK fades the card's flipbook frame
	// into the next one instead (FIRE_LOOK_FLIPBOOK_STEP), FIRE_LOOK_FLIPBOOK_COLOUR the same for an
	// additive card.  The two additive ones hide what is behind them (FIRE_LOOK_COVER), so the
	// backend blends them ONE, INVSRCALPHA.  Initialised here for a caller that fills the rest field
	// by field.
	unsigned FireLook = 0;

	// D3D11 only: a house colour mesh under the Team Glow option (DX11BackendClass::Set_Team_Glow).  After
	// the shade the pixel gains its own hue at full brightness, worth TEAM_GLOW_GAIN, the hue's
	// saturation and how far the texel's luminance is between TEAM_GLOW_LOW and TEAM_GLOW_HIGH, then
	// the colour is scaled as one so no channel passes TEAM_GLOW_CEILING.  Initialised here for a
	// caller that fills the rest field by field.
	bool TeamGlow = false;

	// D3D11 only: stage 0 is a night sheet or a lamp's (selflit.h) and it is night.  After the shade the
	// texel is added again by AlphaReference.z and by how far its luminance is between SELF_LIT_LOW and
	// SELF_LIT_HIGH.
	bool SelfLit = false;

	// The tree vertex program supplies light transmission in Specular.a.
	bool LeafLighting = false;

	// D3D11 only: a unit's opaque draw under the Unit Contrast option (DRAW_EFFECT_UNIT).  The paint
	// leaves its own grey by UNIT_CONTRAST_SATURATION and its light and dark parts part round
	// UNIT_CONTRAST_PIVOT, before the shade.
	bool UnitContrast = false;

	// D3D11 only: the snow and the soot lying on the paint (DRAW_PAINT_*, PAINT_SAMPLING), before the
	// shade.  Reads the coordinates VertexPipelineDescription::PaintSpace writes.
	unsigned Paint = 0;
};

// The paint's brightness the two sides part from: the texture's own, the light on it divided out, so
// a unit in the dark is not pushed darker than the ground it stands on.  Low on purpose: most unit
// paint is over it, and a unit lifted off dark grass is what the option is for (2026-12-22, the colour
// distance from the ground round a unit over four maps, first at 0.30).
#define UNIT_CONTRAST_PIVOT "0.20"
// The power the brightness over the pivot is raised to, less one.
#define UNIT_CONTRAST_POWER "0.55"
// How far the gain may go either way, so black tyres and white stripes keep their detail.  At 1.9
// sunlit paint on snow burnt out.
#define UNIT_CONTRAST_LEAST "0.65"
#define UNIT_CONTRAST_MOST "1.7"
// What the Reforged style's grade takes off the whole picture (GRADE_SATURATION), given back to units
// and some more.
#define UNIT_CONTRAST_SATURATION "1.5"

// What the brightest house colour texel adds on top of itself under TeamGlow, in units of its own
// brightest channel.  The bloom's threshold is 1.0, so a whole texel lit past 0.2 goes over, which
// is a stripe in shade as well as in the sun.
#define TEAM_GLOW_GAIN "0.8"
// The texel luminance where the glow starts and where it is whole: the panel's grey stays paint
// and only the stripe's highlights glow.
#define TEAM_GLOW_LOW "0.45"
#define TEAM_GLOW_HIGH "0.8"
// The brightest channel a glowing pixel may reach, the rest scaled with it: at most half a unit
// past the bloom's threshold, where the tone curve still keeps a saturated hue apart from white.
#define TEAM_GLOW_CEILING "1.5"

// A night sheet's texel luminance where its own light starts and where it is whole.  Nine in ten of the
// 1427 night sheets have a median under 0.01, the wall being the second pass's; the dimmest painted
// windows, a row of town houses', stand at 0.46 (2026-12-27).
#define SELF_LIT_LOW "0.25"
#define SELF_LIT_HIGH "0.5"

enum
{
	FIRE_LOOK_NONE = 0,
	FIRE_LOOK_ALPHA = 1,
	FIRE_LOOK_COLOUR = 2,
	FIRE_LOOK_FLIPBOOK = 3,	// no ramp: a flipbook card that fades into its next frame
	FIRE_LOOK_FLIPBOOK_COLOUR = 4
};

// Whether the program writes FIRE_LOOK_COVER into its alpha, so its draw blends ONE, INVSRCALPHA.
inline bool Fire_Look_Covers(unsigned fire_look)
{
	return fire_look == FIRE_LOOK_COLOUR || fire_look == FIRE_LOOK_FLIPBOOK_COLOUR;
}

enum
{
	SOFT_PARTICLE_NONE = 0,
	SOFT_PARTICLE_ALPHA = 1,
	SOFT_PARTICLE_COLOUR = 2
};

// The per-object looks.  The numbers are in the program key, so they do not move.
enum
{
	DRAW_EFFECT_NONE = 0,
	DRAW_EFFECT_OUTAGE = 1,		///< a building out of power: drained, cold, lights out, sparks
	DRAW_EFFECT_EMP = 2,		///< anything an EMP disabled: arcs crawling over it
	DRAW_EFFECT_CLOAK = 3,		///< own stealthed unit: what is behind it, gently bent, through its muted paint
	DRAW_EFFECT_REVEALED = 4,	///< enemy stealthed unit a detector found: seen as heat
	DRAW_EFFECT_CLOAK_SHADOW = 5,	///< own stealthed unit in the sun's map: casts a share of its shadow
	DRAW_EFFECT_DISSOLVE = 6,	///< a wreck or a corpse at the end of its death: chars and burns away instead of sinking
	DRAW_EFFECT_DISSOLVE_CLIP = 7,	///< the same object's adding or multiplying draws: eaten by the same front, no ember
	DRAW_EFFECT_CAPTURE = 8,	///< a building being taken: the captor's colour on its skin (captureshader.h)
	DRAW_EFFECT_WRECK = 9,		///< a hulk drawn from its machine's own model: ash, scorch and soot on the paint, and the burn-away
	DRAW_EFFECT_SKIN = 10,		///< what an effect skin lays over the whole of its unit or building (skinshader.h)
	DRAW_EFFECT_SKIN_LIGHT = 11,	///< the same object's adding draws: they go out by as much of the paint as the look takes away
	DRAW_EFFECT_COUNT = 12
};

// Tree tags share the mesh queue with pixel effects but select a vertex
// program and leaf lighting independently of the pixel effect table.
const unsigned DRAW_EFFECT_TREE_CANOPY = DRAW_EFFECT_COUNT;
const unsigned DRAW_EFFECT_TREE_LEAVES = DRAW_EFFECT_COUNT + 1;
const unsigned DRAW_EFFECT_TREE_BOTH = DRAW_EFFECT_COUNT + 2;
inline bool Is_Tree_Draw(unsigned effect)
{
	return effect >= DRAW_EFFECT_TREE_CANOPY && effect <= DRAW_EFFECT_TREE_BOTH;
}

// A unit's draws under the Unit Contrast option: a combiner flag (UnitContrast) and no pixel effect,
// so it takes no numbers.
const unsigned DRAW_EFFECT_UNIT = DRAW_EFFECT_COUNT + 3;

// Carried in the same tag above any of the looks: what lies on the paint (CombinerDescription::Paint).
// Combiner flags without a number, like the unit's contrast.
const unsigned DRAW_PAINT_SNOW = 0x100;			///< a machine or a wreck on a snowy map
const unsigned DRAW_PAINT_SNOW_BUILDING = 0x200;	///< a building there
const unsigned DRAW_PAINT_SOOT = 0x400;			///< a building that is hurt
const unsigned DRAW_PAINT_SOOT_RUIN = 0x800;		///< and one about to fall
const unsigned DRAW_PAINT_SNOWS = DRAW_PAINT_SNOW | DRAW_PAINT_SNOW_BUILDING;
const unsigned DRAW_PAINT_SOOTS = DRAW_PAINT_SOOT | DRAW_PAINT_SOOT_RUIN;
const unsigned DRAW_PAINTS = DRAW_PAINT_SNOWS | DRAW_PAINT_SOOTS;

// The constant block still carries this many normal mapped light slots, unread, so the shadow and
// sky fields behind them keep their offsets.
const unsigned NORMAL_MAPPED_LIGHTS = 4;

// How much of the sun reaches a pixel, shared by the generated programs and the transcribed ones so
// the two cannot drift.  The pixel is taken back out of clip space by one matrix, which lands it in
// the sun's own clip space, and the filter is a square of taps around it: the share that come back
// blocked is the share of the light that is missing.  ShadowParameters is the map's texel size, the
// depth bias, how dark a fully blocked pixel goes and the radius in texels; a strength of zero is a
// frame with no shadow map and every pixel in full sun.  SHADOW-MAP-PLAN.md phase 2.
#define SHADOW_SAMPLING \
	"Texture2D ShadowMap : register(t5);\n" \
	"SamplerState ShadowSampler : register(s5);\n" \
	"\n" \
	"float sun_reaching(float4 position)\n" \
	"{\n" \
	"    if (ShadowParameters.z <= 0.0) return 1.0;\n" \
	"    float2 ndc = float2((position.x - ShadowViewport.z) * ShadowViewport.x * 2.0 - 1.0,\n" \
	"                        1.0 - (position.y - ShadowViewport.w) * ShadowViewport.y * 2.0);\n" \
	"    float4 sun = mul(float4(ndc, position.z, 1.0), ShadowFromClip);\n" \
	"    if (sun.w <= 0.0) return 1.0;\n" \
	"    sun /= sun.w;\n" \
	"    float2 map = float2(0.5 * sun.x + 0.5, 0.5 - 0.5 * sun.y);\n" \
	"    if (map.x < 0.0 || map.x > 1.0 || map.y < 0.0 || map.y > 1.0) return 1.0;\n" \
	"    if (sun.z < 0.0 || sun.z > 1.0) return 1.0;\n" \
	"    float texel = ShadowParameters.x;\n" \
	"    /* Two ways of keeping a surface from shadowing itself, and they are not the same thing.\n" \
	"       A depth bias pushes the comparison back, which works and costs the contact: the shadow\n" \
	"       lifts off the foot of whatever casts it and the building above it looks placed on the\n" \
	"       ground rather than standing on it.  So most of it is a normal offset instead - the\n" \
	"       lookup moves sideways, along the surface, by a fraction of a texel - and the depth bias\n" \
	"       keeps only what the slope across one pixel needs.  Pull the camera back and that slope\n" \
	"       grows, which is the case a fixed bias cannot cover. */\n" \
	"    float3 surface = normalize(cross(ddx(sun.xyz), ddy(sun.xyz)));\n" \
	"    map += surface.xy * texel * 0.6;\n" \
	"    float slope = max(abs(ddx(sun.z)), abs(ddy(sun.z)));\n" \
	"    float bias = ShadowParameters.y * 0.35 + slope * 1.5;\n" \
	"    float widest = ShadowParameters.w;\n" \
	"    float narrowest = ShadowSoftness.x;\n" \
	"\n" \
	"    // What is casting the shadow and how far above this pixel it is.  The search is the\n" \
	"    // widest the filter is allowed to be, because a blocker it does not find is a blocker\n" \
	"    // whose penumbra never opens.\n" \
	"    float blocker_depth = 0.0;\n" \
	"    float blockers = 0.0;\n" \
	"    for (int sy = -2; sy <= 2; ++sy) {\n" \
	"        for (int sx = -2; sx <= 2; ++sx) {\n" \
	"            float2 at = map + float2(sx, sy) * texel * widest * 0.5;\n" \
	"            float depth = ShadowMap.SampleLevel(ShadowSampler, at, 0).r;\n" \
	"            if (depth + bias < sun.z) { blocker_depth += depth; blockers += 1.0; }\n" \
	"        }\n" \
	"    }\n" \
	"    if (blockers < 0.5) return 1.0;\n" \
	"    blocker_depth /= blockers;\n" \
	"\n" \
	"    // The gap between the caster and this pixel, in world units, is what opens the filter:\n" \
	"    // a track on the ground stays hard, a helicopter's shadow spreads.\n" \
	"    float gap = max(sun.z - blocker_depth, 0.0) * ShadowSoftness.z;\n" \
	"    float radius = clamp(narrowest + gap * ShadowSoftness.y, narrowest, widest);\n" \
	"\n" \
	"    float blocked = 0.0;\n" \
	"    // The turned grid below reads like a square 1.25 radii to a side of the pixel (five taps\n" \
	"    // half a radius apart, each standing for half a radius), so the narrow filter is that same\n" \
	"    // square and the two meet without a seam where the radius crosses 1.6.\n" \
	"    float half_side = radius * 1.25;\n" \
	"    if (half_side <= 2.0) {\n" \
	"        // A narrow filter weighs each texel the square touches by how much of it lies inside.\n" \
	"        // Point taps inside one texel all read the same answer, so a big caster's edge stepped\n" \
	"        // in whole texels as soon as the fitted box made a texel wider than the filter; weighed\n" \
	"        // by area the edge slides smoothly across them.  At two texels a side the five by five\n" \
	"        // window holds the whole square.\n" \
	"        float2 centre = map / texel;\n" \
	"        float2 first = floor(centre) - 2.0;\n" \
	"        for (int y = 0; y < 5; ++y) {\n" \
	"            float row = first.y + y;\n" \
	"            float weight_y = saturate(min(row + 1.0, centre.y + half_side) - max(row, centre.y - half_side));\n" \
	"            for (int x = 0; x < 5; ++x) {\n" \
	"                float column = first.x + x;\n" \
	"                float weight_x = saturate(min(column + 1.0, centre.x + half_side) - max(column, centre.x - half_side));\n" \
	"                float depth = ShadowMap.SampleLevel(ShadowSampler, (float2(column, row) + 0.5) * texel, 0).r;\n" \
	"                blocked += (depth + bias < sun.z) ? weight_x * weight_y : 0.0;\n" \
	"            }\n" \
	"        }\n" \
	"        blocked *= 25.0 / (4.0 * half_side * half_side);\n" \
	"    } else {\n" \
	"    // Five by five rather than three by three: opened up to nine texels, nine taps stand so\n" \
	"    // far apart that a body as narrow as a helicopter's falls between them and casts nothing.\n" \
	"    // The grid is turned by an angle, which trades the steps a fixed grid leaves across a wide\n" \
	"    // penumbra for noise the eye reads as a gradient.  The angle comes from where the pixel is\n" \
	"    // in the sun's map and not from where it is on the screen: on the screen it swims as soon\n" \
	"    // as the camera moves, and a shadow that stands still shimmers.\n" \
	"    float turn = frac(sin(dot(map * 4096.0, float2(12.9898, 78.233))) * 43758.5453) * 6.2831853;\n" \
	"    float2 turn_cos_sin = float2(cos(turn), sin(turn));\n" \
	"    for (int y = -2; y <= 2; ++y) {\n" \
	"        for (int x = -2; x <= 2; ++x) {\n" \
	"            float2 step = float2(x, y) * 0.5;\n" \
	"            step = float2(step.x * turn_cos_sin.x - step.y * turn_cos_sin.y,\n" \
	"                          step.x * turn_cos_sin.y + step.y * turn_cos_sin.x);\n" \
	"            float2 at = map + step * texel * radius;\n" \
	"            float depth = ShadowMap.SampleLevel(ShadowSampler, at, 0).r;\n" \
	"            blocked += (depth + bias < sun.z) ? 1.0 : 0.0;\n" \
	"        }\n" \
	"    }\n" \
	"    }\n" \
	"\n" \
	"    // The sky is the other light in the scene and it fills a shadow back in the further its\n" \
	"    // caster is, which is why a shadow from high up reads pale as well as soft.\n" \
	"    float openness = saturate((radius - narrowest) / max(widest - narrowest, 1e-3));\n" \
	"    float strength = ShadowParameters.z * (1.0 - ShadowSoftness.w * openness);\n" \
	"    return 1.0 - strength * (blocked / 25.0);\n" \
	"}\n" \
	"\n"

// Putting the shadow on the pixel, which is not a plain multiply.  A pixel that is already dark is
// dark for a reason - it is under the shroud, or it is the fogged snapshot of a building somebody
// cannot see - and multiplying that again takes it to black: from a camera far enough out, a
// building in the fog turned into a black slab.  The shadow therefore only reaches a pixel as far
// as the pixel is lit, which leaves the sunlit ground exactly as it was.
//
// The threshold has to sit low.  A wall is a darker surface than the desert it stands on, and a
// gentler one took a good share of the shadow off every building while the ground beside it took
// all of it, which reads as the two being lit by different suns.  Full shadow from about a sixth
// of white upward; only what is darker than that is protected.
#define SHADOW_LIT \
	"    float shadow_lit = saturate(dot(current.rgb, float3(0.3333, 0.3333, 0.3333)) * 6.0);\n"
#define SHADOW_APPLY SHADOW_LIT \
	"    current.rgb *= lerp(1.0, sun_reaching(input.Position), shadow_lit);\n"

// Shared Windows and SDL smoke sampling, following SHADOW_SAMPLING.
//
// The smoke has a map of its own over the same sun (DX11BackendClass::Fill_Smoke_Map).  Each texel
// holds three sums over the particles the sun sees through it: their optical depth, that times
// their depth, and that times their depth squared plus their own thickness squared; its alpha holds
// the depth of the one nearest the sun, which the particles' own shade is measured from.  Taken
// together that is the smoke along the ray as one bell curve, with an amount, a centre and a
// width, and how much of it lies between the sun and a pixel is the curve's integral up to the
// pixel's depth.  A pixel under a plume gets all of it, a particle on the plume's near side gets
// a little and one on its far side most, which is the self-shading.  Bilinear filtering is right
// for this map where it is wrong for a depth map: the sums of a mixture are the mixture of the
// sums.
//
// VolumeParameters.x is how dark a pixel behind the thickest smoke goes, zero on a frame with no
// smoke in the map, and .y the same for a particle shading itself, with .w the power that keeps its
// plume's sun side lit.  .z is one for a draw whose vertices are in camera space already, which is the
// particles: they take the sun's map through four wide taps, because a smoke sprite drawn twenty
// deep would otherwise pay the fifty taps the ground pays, twenty times over.
#define SUN_SMOKE_SAMPLING \
	"Texture2D SmokeMap : register(t6);\n" \
	"SamplerState SmokeSampler : register(s6);\n" \
	"\n" \
	"bool sun_point(float4 position, out float3 sun)\n" \
	"{\n" \
	"    float2 ndc = float2((position.x - ShadowViewport.z) * ShadowViewport.x * 2.0 - 1.0,\n" \
	"                        1.0 - (position.y - ShadowViewport.w) * ShadowViewport.y * 2.0);\n" \
	"    float4 at = mul(float4(ndc, position.z, 1.0), ShadowFromClip);\n" \
	"    sun = float3(0.0, 0.0, 0.0);\n" \
	"    if (at.w <= 0.0) return false;\n" \
	"    at /= at.w;\n" \
	"    sun = float3(0.5 * at.x + 0.5, 0.5 - 0.5 * at.y, at.z);\n" \
	"    return sun.x >= 0.0 && sun.x <= 1.0 && sun.y >= 0.0 && sun.y <= 1.0;\n" \
	"}\n" \
	"\n" \
	"float smoke_reaching(float4 position)\n" \
	"{\n" \
	"    float3 sun;\n" \
	"    bool particle = VolumeParameters.z > 0.5;\n" \
	"    float gain = particle ? VolumeParameters.y : VolumeParameters.x;\n" \
	"    if (gain <= 0.0 || !sun_point(position, sun)) return 1.0;\n" \
	"    float4 sums = SmokeMap.SampleLevel(SmokeSampler, sun.xy, 0);\n" \
	"    if (sums.x < 0.001) return 1.0;\n" \
	"    float centre = sums.y / sums.x;\n" \
	"    float width = sqrt(max(sums.z / sums.x - centre * centre, 1e-10));\n" \
	"    float behind = (sun.z - centre) / width;\n" \
	"    float ahead;\n" \
	"    if (particle) {\n" \
	"        // A particle inside its own plume, measured from the plume's front: the particle\n" \
	"        // nearest the sun in this texel (the map's alpha) has none of it ahead, and the share\n" \
	"        // reaches all of it as far behind the centre as the front is ahead of it.  Raised to a\n" \
	"        // power the sun side stays at nothing and the back darkens.  The bell curve's tails\n" \
	"        // darkened the sun side as well.  The front sits at least a width in front of the\n" \
	"        // centre: a ray through one heavy puff has its front almost on the centre, and the\n" \
	"        // ramp then shrank to nothing and cut the plume into a lit and a dark half along a\n" \
	"        // hard line (a power plant's chimney, 2026-11-22).  The same width is where a front\n" \
	"        // that bilinear filtering pulled back past the centre falls back to.\n" \
	"        float front = min(sums.w, centre - width);\n" \
	"        float span = max(2.0 * (centre - front), 1e-6);\n" \
	"        ahead = pow(saturate((sun.z - front) / span), VolumeParameters.w);\n" \
	"    }\n" \
	"    else {\n" \
	"        // the bell curve's integral up to here, the logistic stand-in for the normal distribution\n" \
	"        ahead = 1.0 / (1.0 + exp(-1.702 * behind));\n" \
	"    }\n" \
	"    return 1.0 - gain * (1.0 - exp(-sums.x * ahead));\n" \
	"}\n" \
	"\n" \
	"float sun_reaching_coarse(float4 position)\n" \
	"{\n" \
	"    float3 sun;\n" \
	"    if (ShadowParameters.z <= 0.0 || !sun_point(position, sun)) return 1.0;\n" \
	"    if (sun.z < 0.0 || sun.z > 1.0) return 1.0;\n" \
	"    float reach = ShadowParameters.x * ShadowParameters.w * 0.5;\n" \
	"    float bias = ShadowParameters.y * 2.0;\n" \
	"    float blocked = 0.0;\n" \
	"    blocked += (ShadowMap.SampleLevel(ShadowSampler, sun.xy + float2(-reach, -reach), 0).r + bias < sun.z) ? 1.0 : 0.0;\n" \
	"    blocked += (ShadowMap.SampleLevel(ShadowSampler, sun.xy + float2( reach, -reach), 0).r + bias < sun.z) ? 1.0 : 0.0;\n" \
	"    blocked += (ShadowMap.SampleLevel(ShadowSampler, sun.xy + float2(-reach,  reach), 0).r + bias < sun.z) ? 1.0 : 0.0;\n" \
	"    blocked += (ShadowMap.SampleLevel(ShadowSampler, sun.xy + float2( reach,  reach), 0).r + bias < sun.z) ? 1.0 : 0.0;\n" \
	"    return 1.0 - ShadowParameters.z * (1.0 - ShadowSoftness.w) * (blocked * 0.25);\n" \
	"}\n" \
	"\n" \
	"float light_reaching(float4 position)\n" \
	"{\n" \
	"    float sun = 1.0;\n" \
	"    if (VolumeParameters.z > 0.5) sun = sun_reaching_coarse(position);\n" \
	"    else sun = sun_reaching(position);\n" \
	"    return sun * smoke_reaching(position);\n" \
	"}\n" \
	"\n"

#define VOLUMETRIC_SAMPLING SUN_SMOKE_SAMPLING HEADLIGHT_SAMPLING BLAST_LIGHT_SAMPLING

// Vehicle headlights on a night map, Direct3D 11 only and riding on the smoke's text for that
// reason: one spot light per lit vehicle, the nearest HEADLIGHT_SLOTS to the camera
// (W3DModelDraw::lightHeadlights).  Each slot is a world position with the reach in w and a world
// direction with the cosine of the cone's edge in w.  The pixel goes back to the world through
// WorldFromClip, the inverse of the matrix it was drawn with, and its facing comes from the
// derivatives because the generated programs carry no normal to the pixel half.  The light is a
// gain on the pixel rather than an addition: what the map's own light left at black (the shroud,
// a black texel) stays black, and a count of zero leaves every pixel exactly as it was.  The gain
// per channel (HeadlightParameters.yzw) is the lamp's warm white over the map's own terrain light,
// so a pixel the blue moon lit gains what the lamp would have given its texture: under a cold moon
// the red channel gains most and the lit ground turns warm.  The derivatives are taken before the
// loop, outside any flow control.
#define HEADLIGHT_SLOTS 16
#define HEADLIGHT_SLOTS_TEXT "16"
#define HEADLIGHT_SAMPLING \
	"float3 headlight_reaching(float4 position)\n" \
	"{\n" \
	"    float2 ndc = float2(position.x * ShadowViewport.x * 2.0 - 1.0,\n" \
	"                        1.0 - position.y * ShadowViewport.y * 2.0);\n" \
	"    float4 world = mul(float4(ndc, position.z, 1.0), WorldFromClip);\n" \
	"    world.xyz /= world.w;\n" \
	"    float3 facing = cross(ddx(world.xyz), ddy(world.xyz));\n" \
	"    float3 surface = facing * rsqrt(max(dot(facing, facing), 1e-20));\n" \
	"    float light = 0.0;\n" \
	"    int count = (int)HeadlightParameters.x;\n" \
	"    [loop] for (int i = 0; i < count; ++i) {\n" \
	"        float3 to = world.xyz - HeadlightPosition[i].xyz;\n" \
	"        float reach = HeadlightPosition[i].w;\n" \
	"        float dist = length(to);\n" \
	"        if (dist >= reach) continue;\n" \
	"        float3 way = to / max(dist, 0.001);\n" \
	"        float edge = HeadlightDirection[i].w;\n" \
	"        float cone = smoothstep(edge, lerp(edge, 1.0, 0.6), dot(way, HeadlightDirection[i].xyz));\n" \
	"        float near = dist / reach;\n" \
	"        float fall = 1.0 - near * near;\n" \
	"        light += cone * fall * (0.4 + 0.6 * abs(dot(surface, way)));\n" \
	"    }\n" \
	"    // a knee, so a dozen cones over one square do not wash it out white\n" \
	"    light = 2.0 * light / (2.0 + light);\n" \
	"    return light * HeadlightParameters.yzw;\n" \
	"}\n" \
	"\n"

// The dynamic point lights of the scene (explosions, muzzle flashes, burning wrecks), per pixel on
// the Direct3D 11 frame: RTS3DScene hands the BLAST_LIGHT_SLOTS nearest the camera over every frame
// (Direct3D11_Set_Blast_Lights) and, while this runs, leaves them out of the per-object vertex
// lights and the terrain's per-vertex relight, which held four to an object and lit the ground in
// ten-unit steps.  Each slot is the world position with the far reach in w, the diffuse colour
// with the near reach (full strength inside it) in w, and the ambient colour with the light's room
// over the common cap in w (nought for all but explosions; below nought it is the hull of a lit
// building, which only the traced lights read).  The falloff and the
// facing are the terrain relight's (HeightMapRenderObjClass::doTheDynamicLight); the colours come
// over divided by the map's own terrain light, so the result is a gain on the lit pixel the way the
// headlights' is, and the shroud stays black.  The surface is turned to face the eye, which the
// derivatives alone do not say, so a wall with its back to a blast stays dark.  Particles skip it,
// the backend handing a camera space draw a count of zero: the smoke takes the same lights on the
// CPU already (W3DParticleSys.cpp).
#define BLAST_LIGHT_SLOTS 32
#define BLAST_LIGHT_SLOTS_TEXT "32"
#define BLAST_LIGHT_FLOATS 12
#define BLAST_LIGHT_SAMPLING \
	"float3 blast_reaching(float4 position)\n" \
	"{\n" \
	"    float2 ndc = float2(position.x * ShadowViewport.x * 2.0 - 1.0,\n" \
	"                        1.0 - position.y * ShadowViewport.y * 2.0);\n" \
	"    float4 world = mul(float4(ndc, position.z, 1.0), WorldFromClip);\n" \
	"    world.xyz /= world.w;\n" \
	"    float4 eye = mul(float4(ndc, 0.0, 1.0), WorldFromClip);\n" \
	"    eye.xyz /= eye.w;\n" \
	"    float3 facing = cross(ddx(world.xyz), ddy(world.xyz));\n" \
	"    float3 surface = facing * rsqrt(max(dot(facing, facing), 1e-20));\n" \
	"    if (dot(surface, eye.xyz - world.xyz) < 0.0) surface = -surface;\n" \
	"    float3 light = float3(0.0, 0.0, 0.0);\n" \
	"    float room = 0.0, explosions = 0.0;\n" \
	"    int count = (int)BlastLightParameters.x;\n" \
	"    [loop] for (int i = 0; i < count; ++i) {\n" \
	"        float3 to = BlastLightPosition[i].xyz - world.xyz;\n" \
	"        float dist = length(to);\n" \
	"        float reach = BlastLightPosition[i].w;\n" \
	"        if (dist >= reach) continue;\n" \
	"        float inner = BlastLightDiffuse[i].w;\n" \
	"        float fall = saturate(1.0 - (dist - inner) / max(reach - inner, 0.001));\n" \
	"        float shade = saturate(dot(surface, to / max(dist, 0.001)));\n" \
	"        float3 one = fall * (shade * BlastLightDiffuse[i].rgb + BlastLightAmbient[i].rgb);\n" \
	"        light += one;\n" \
	"        float roomy = BlastLightAmbient[i].w > 0.0 ? max(one.r, max(one.g, one.b)) : 0.0;\n" \
	"        explosions += roomy;\n" \
	"        room += roomy * BlastLightAmbient[i].w;\n" \
	"    }\n" \
	"    // Straight up to a half, then a knee towards three quarters, so the lit pixel at most\n" \
	"    // brightens by 1.75: the terrain relight clamped its sum at white, and a nuke's light\n" \
	"    // uncapped took the ground to white in a few frames.  The knee is taken on the brightest\n" \
	"    // channel and the colour scaled by it, so a fire's orange stays orange as it grows.  A light\n" \
	"    // with room of its own (an explosion on a dark map) lifts the knee's end as it comes on, whatever\n" \
	"    // else lights the pixel, so a fire beside the blast never dims it.\n" \
	"    float peak = max(light.r, max(light.g, light.b));\n" \
	"    float over = max(peak - 0.5, 0.0);\n" \
	"    float knee = 0.25 + room / (0.25 + explosions);\n" \
	"    float held = min(peak, 0.5) + knee * over / (knee + over);\n" \
	"    return light * (held / max(peak, 1e-4));\n" \
	"}\n" \
	"\n"

// The map's sun on the ground per pixel, Direct3D 11 only.  The heightmap is a ten unit grid of byte
// heights, two triangles a cell, and doTheLight lit it per vertex: across a 128 pixel HD tile the
// light ran in straight lines from corner to corner and every cell showed its diagonal.  Under this
// the tiles bake only what the sun leaves (the ambient and the map's own point lights,
// BaseHeightMapRenderObjClass::doTheLight with sunPerPixel), and the pixel adds the global lights
// from a normal taken off the heights themselves: the whole map's heights at t4, one texel a sample,
// read as a Catmull-Rom patch over the sixteen samples round the pixel.  Its slope at a sample is
// the central difference doTheLight's normal is made of, so a pixel on a vertex lights as the
// vertex did, and between them the light bends without a crease.  Nothing is invented: the relief is
// the map's.  The sun's sum, the clamp and the light lost under water are doTheLight's, in its
// order.  The pixel comes back to the world through WorldFromClip as the headlights' does.  The
// unread normal mapped fields carry the numbers (DX11BackendClass::Set_Terrain_Light):
// NormalLightDirection[i] the ray of global light i and NormalLightDiffuse[i] its terrain diffuse,
// NormalLightDirection[3].x one when the light fades under water and .y the byte steps a cell that
// make a cut under a rock wall, nought on a map with none (a sample past a cut counts as the pixel's
// own height, so the ground up to a wall's foot lights as flat), NormalLightDiffuse[3].rgb the day
// and night cycle's ambient against the one the tiles baked (nought with the cycle's light not
// kept, so the sum is exact and the picture the old one), NormalMapParameters the light
// count, one over the cell size, the map's border in samples and the height of one byte step,
// TerrainSunDirection the fade per channel and the water's height.
#define TERRAIN_LIGHT_FLOATS 40

// Seen from far the ground shows its tiles repeating: an HD tile is twenty world units and most
// texture classes are two or four tiles a side, so the same rock or patch comes back every 40 or 80
// units across a whole field.  The relit colour is multiplied by a slow world-space value noise
// that no tile period divides: three octaves of shade at 290, 113 and 41 units on turned lattices,
// and a warm-cool tilt at 197, mean one.  The shade's spread is about 7% (one standard deviation);
// all three octaves at an extreme together would reach 30%, which a map almost never shows.  At
// half this the far ground moved 5% and the rows still read.
// A pure function of the ground's world position, so nothing crawls when the camera moves.  It
// fades in by the pixel's distance from the near plane along its ray: nothing nearer than 160,
// which is the ground under the closest zoom, all of it past 380, so the default zoom has it and
// the close view keeps EA's picture.  Not by the derivatives of the world position: those are one
// triangle's plane at a time and would step the fade along every cell's diagonal.  The upper half
// of the swing clips on ground already near white (snow, pale sand), where the chain saturates.
// Integer hashes, because a sine hash loses its digits past a few thousand units on some drivers.
#define TERRAIN_VARIATION_SAMPLING \
	"float terrain_hash(int2 cell)\n" \
	"{\n" \
	"    uint h = asuint(cell.x) * 0x8da6b343u ^ asuint(cell.y) * 0xd8163841u;\n" \
	"    h ^= h >> 15;\n" \
	"    h *= 0x2c1b3c6du;\n" \
	"    h ^= h >> 12;\n" \
	"    h *= 0x297a2d39u;\n" \
	"    h ^= h >> 15;\n" \
	"    return float(h >> 8) * (1.0 / 16777216.0);\n" \
	"}\n" \
	"\n" \
	"float terrain_value_noise(float2 at)\n" \
	"{\n" \
	"    float2 cell = floor(at);\n" \
	"    float2 t = at - cell;\n" \
	"    t = t * t * (3.0 - 2.0 * t);\n" \
	"    int2 c = int2(cell);\n" \
	"    return lerp(lerp(terrain_hash(c), terrain_hash(c + int2(1, 0)), t.x),\n" \
	"                lerp(terrain_hash(c + int2(0, 1)), terrain_hash(c + int2(1, 1)), t.x), t.y);\n" \
	"}\n" \
	"\n" \
	"float3 terrain_variation(float2 world, float range)\n" \
	"{\n" \
	"    float fade = smoothstep(160.0, 380.0, range);\n" \
	"    float2 a = float2(dot(world, float2(0.866, 0.5)), dot(world, float2(-0.5, 0.866)));\n" \
	"    float2 b = float2(dot(world, float2(0.423, -0.906)), dot(world, float2(0.906, 0.423)));\n" \
	"    float n = 0.4 * terrain_value_noise(a / 290.0) + 0.35 * terrain_value_noise(b / 113.0 + 17.3)\n" \
	"            + 0.25 * terrain_value_noise(a / 41.0 + 53.7);\n" \
	"    float tilt = terrain_value_noise(b / 197.0 + 91.1) - 0.5;\n" \
	"    float shade = 1.0 + 0.6 * (n - 0.5) * fade;\n" \
	"    return shade * (1.0 + 0.08 * tilt * fade * float3(1.0, 0.0, -1.0));\n" \
	"}\n" \
	"\n"

// The relight in three pieces, so the Ground Relief option (TERRAIN_RELIEF_SAMPLING below) can put
// one line between the normal and the light while TERRAIN_RELIGHT_SAMPLING stays the text it always
// was, character for character: the shipped cache's ",T" programs hash it.
#define TERRAIN_RELIGHT_HEAD \
	"Texture2D<float> TerrainHeights : register(t4);\n" \
	"\n" \
	"float4 terrain_heights_row(int2 at, int2 last)\n" \
	"{\n" \
	"    int y = clamp(at.y, 0, last.y);\n" \
	"    return float4(TerrainHeights.Load(int3(clamp(at.x, 0, last.x), y, 0)),\n" \
	"                  TerrainHeights.Load(int3(clamp(at.x + 1, 0, last.x), y, 0)),\n" \
	"                  TerrainHeights.Load(int3(clamp(at.x + 2, 0, last.x), y, 0)),\n" \
	"                  TerrainHeights.Load(int3(clamp(at.x + 3, 0, last.x), y, 0))) * 255.0;\n" \
	"}\n" \
	"\n" \
	TERRAIN_VARIATION_SAMPLING

#define TERRAIN_RELIGHT_NORMAL \
	"{\n" \
	"    float2 ndc = float2(position.x * ShadowViewport.x * 2.0 - 1.0,\n" \
	"                        1.0 - position.y * ShadowViewport.y * 2.0);\n" \
	"    float4 world = mul(float4(ndc, position.z, 1.0), WorldFromClip);\n" \
	"    world.xyz /= world.w;\n" \
	"    uint width, height;\n" \
	"    TerrainHeights.GetDimensions(width, height);\n" \
	"    int2 last = int2(width, height) - 1;\n" \
	"    float2 grid = world.xy * NormalMapParameters.y + NormalMapParameters.z;\n" \
	"    float2 cell = floor(grid);\n" \
	"    float2 t = grid - cell;\n" \
	"    int2 corner = int2(cell) - 1;\n" \
	"    float2 t2 = t * t;\n" \
	"    float2 t3 = t2 * t;\n" \
	"    float4 weight_x = float4(-0.5 * t3.x + t2.x - 0.5 * t.x, 1.5 * t3.x - 2.5 * t2.x + 1.0,\n" \
	"                             -1.5 * t3.x + 2.0 * t2.x + 0.5 * t.x, 0.5 * t3.x - 0.5 * t2.x);\n" \
	"    float4 weight_y = float4(-0.5 * t3.y + t2.y - 0.5 * t.y, 1.5 * t3.y - 2.5 * t2.y + 1.0,\n" \
	"                             -1.5 * t3.y + 2.0 * t2.y + 0.5 * t.y, 0.5 * t3.y - 0.5 * t2.y);\n" \
	"    float4 slope_weight_x = float4(-1.5 * t2.x + 2.0 * t.x - 0.5, 4.5 * t2.x - 5.0 * t.x,\n" \
	"                                   -4.5 * t2.x + 4.0 * t.x + 0.5, 1.5 * t2.x - t.x);\n" \
	"    float4 slope_weight_y = float4(-1.5 * t2.y + 2.0 * t.y - 0.5, 4.5 * t2.y - 5.0 * t.y,\n" \
	"                                   -4.5 * t2.y + 4.0 * t.y + 0.5, 1.5 * t2.y - t.y);\n" \
	"    float slope_x = 0.0;\n" \
	"    float slope_y = 0.0;\n" \
	"    [unroll] for (int row = 0; row < 4; ++row) {\n" \
	"        float4 heights = terrain_heights_row(corner + int2(0, row), last);\n" \
	"        if (NormalLightDirection[3].y > 0.0) {\n" \
	"            float level = world.z / NormalMapParameters.w;\n" \
	"            float4 away = abs(float4(-1.0, 0.0, 1.0, 2.0) - t.x) + abs(float(row) - 1.0 - t.y);\n" \
	"            float4 same = step(abs(heights - level), NormalLightDirection[3].y * max(away, 1.0));\n" \
	"            heights = lerp(level.xxxx, heights, same);\n" \
	"        }\n" \
	"        slope_x += weight_y[row] * dot(slope_weight_x, heights);\n" \
	"        slope_y += slope_weight_y[row] * dot(weight_x, heights);\n" \
	"    }\n" \
	"    float rise = NormalMapParameters.w * NormalMapParameters.y;\n" \
	"    float3 normal = normalize(float3(-slope_x * rise, -slope_y * rise, 1.0));\n"

#define TERRAIN_RELIGHT_LIGHT \
	"    float3 light = base + NormalLightDiffuse[3].rgb;\n" \
	"    int count = (int)NormalMapParameters.x;\n" \
	"    [unroll] for (int i = 0; i < 3; ++i) {\n" \
	"        if (i < count) {\n" \
	"            light += saturate(dot(NormalLightDirection[i].xyz, normal)) * NormalLightDiffuse[i].rgb;\n" \
	"        }\n" \
	"    }\n" \
	"    light = saturate(light);\n" \
	"    if (NormalLightDirection[3].x > 0.5 && world.z <= TerrainSunDirection.w) {\n" \
	"        float depth_scale = (1.4 - world.z) / TerrainSunDirection.w;\n" \
	"        light *= 1.0 - depth_scale * (1.0 - TerrainSunDirection.rgb);\n" \
	"    }\n" \
	"    float4 nearest = mul(float4(ndc, 0.0, 1.0), WorldFromClip);\n" \
	"    return saturate(light) * terrain_variation(world.xy, length(world.xyz - nearest.xyz / nearest.w));\n" \
	"}\n" \
	"\n"

#define TERRAIN_RELIGHT_SAMPLING \
	TERRAIN_RELIGHT_HEAD \
	"float3 terrain_relight(float4 position, float3 base)\n" \
	TERRAIN_RELIGHT_NORMAL \
	TERRAIN_RELIGHT_LIGHT
// The colour every later line reads, put back with the sun in it, first thing in main.
#define TERRAIN_RELIGHT_APPLY \
	"    input.Diffuse.rgb = terrain_relight(input.Position, input.Diffuse.rgb);\n"

// The Ground Relief option, Direct3D 11 only and only beside the sun per pixel (key suffix ",N").
// The terrain atlas carries a second one made as a map loads (TerrainRelief.h) from scanned ground and
// the tiles' own luminance: a height in blue and its slope per atlas texel in red and green, each byte
// 128 plus 127 times a value from -1 to 1, and the roughness in alpha.  It sits at t10 and is read
// through stage 0's sampler, the atlas's own, with the atlas's coordinates, so the two line up texel
// for texel.
// The slope bends the heights' smooth normal by the surface gradient (Mikkelsen, "Bump Mapping
// Unparametrized Surfaces on the GPU", 2010): the height's change along each screen axis, carried
// onto the surface through the world position's derivatives, so no tangent is stored and a tile the
// atlas holds turned or a cliff cell's stretched coordinates still bend the right way.  The height
// also decides where one texture class gives way to the next: across a blend the higher texel wins
// the middle of the ramp (terrain_relief_blend), so sand settles between stones rather than fading
// over them.  The ends of the ramp stay exactly the two tiles.
// TERRAIN_RELIEF_DEPTH is the world units the 0 to 1 height stands for; TERRAIN_RELIEF_SLOPE the
// slope, in height per texel, that a full red or green stands for (TerrainRelief::SLOPE_RANGE).
// A texel drawn wider than a pixel shows the top level's one and two texel grass blades, and the rims
// round every grass tuft on snow, several pixels wide as worms and pits: the wheel's closest zoom
// draws a texel over two or three pixels.  At the match's own height a pixel covers more than one
// texel everywhere on screen, and that is the relief the owner kept on 2026-11-28.  So below
// TERRAIN_RELIEF_FOOTPRINT texels a pixel the sample's footprint is widened, by
// TERRAIN_RELIEF_SPREAD texels for each texel it falls short, and the closer the zoom the more of
// the fine relief is left out.  At or above it the sample is the plain one.
#define TERRAIN_RELIEF_DEPTH "0.35"
#define TERRAIN_RELIEF_SLOPE "0.25"
#define TERRAIN_RELIEF_FOOTPRINT "1.0"
#define TERRAIN_RELIEF_SPREAD "3.0"
// The height also shifts the picture (parallax occlusion): the pixel's ray is walked down through the
// relief and the tiles are read where it lands, so a stone hides what lies behind it.  The heights
// themselves do not move, and the relief's middle is the ground's own plane, so nothing that stands on
// it sinks or floats.  TERRAIN_PARALLAX_DEPTH is the relief's whole depth in world units and
// TERRAIN_PARALLAX_LEAN the shallowest ray it follows; together they shift an HD tile (6.4 texels a
// world unit) by at most 2.9 texels, inside the atlas's four texel border with a texel to filter.
// From TERRAIN_PARALLAX_NEAR to TERRAIN_PARALLAX_FAR texels a pixel the shift falls under a pixel and
// is let go.
// Where two tiles meet, the higher covers the lower (terrain_relief_blend): the ramp's middle moves by
// TERRAIN_MASK_LEAN of the difference in height and the ramp is TERRAIN_MASK_EDGE times as steep, so the
// border follows the stones and the blades.
// Alpha is the ground's roughness: terrain_shine adds the sun's glint, wide and faint on rough ground
// and none from TERRAIN_SHINE_ROUGH up.  It keeps the painting's relief on a cliff's ledges, where the
// light drops it, or a whole rock face would glint as one pane.
#define TERRAIN_PARALLAX_DEPTH "0.75"
#define TERRAIN_PARALLAX_LEAN "1.2"
#define TERRAIN_PARALLAX_NEAR "2.5"
#define TERRAIN_PARALLAX_FAR "4.0"
#define TERRAIN_MASK_LEAN "4.00"
#define TERRAIN_MASK_EDGE "3.00"
#define TERRAIN_SHINE_ROUGH "0.65"
#define TERRAIN_SHINE_GAIN "0.70"
#define TERRAIN_RELIEF_FUNCTIONS \
	"Texture2D TerrainRelief : register(t10);\n" \
	"static float3 terrain_sheen;\n" \
	"\n" \
	"float3 terrain_eye(float4 position, out float3 world)\n" \
	"{\n" \
	"    float2 ndc = float2(position.x * ShadowViewport.x * 2.0 - 1.0,\n" \
	"                        1.0 - position.y * ShadowViewport.y * 2.0);\n" \
	"    float4 seen = mul(float4(ndc, position.z, 1.0), WorldFromClip);\n" \
	"    float4 nearest = mul(float4(ndc, 0.0, 1.0), WorldFromClip);\n" \
	"    world = seen.xyz / seen.w;\n" \
	"    return normalize(nearest.xyz / nearest.w - world);\n" \
	"}\n" \
	"\n" \
	"float terrain_relief_widen(float texels)\n" \
	"{\n" \
	"    float wanted = " TERRAIN_RELIEF_FOOTPRINT " + " TERRAIN_RELIEF_SPREAD " * (" TERRAIN_RELIEF_FOOTPRINT " - texels);\n" \
	"    return max(1.0, wanted / max(texels, 1e-6));\n" \
	"}\n" \
	"\n" \
	"float2 terrain_parallax(float4 position, float2 uv)\n" \
	"{\n" \
	"    float3 world;\n" \
	"    float3 eye = terrain_eye(position, world);\n" \
	"    float3 dp1 = ddx(world);\n" \
	"    float3 dp2 = ddy(world);\n" \
	"    float2 across = ddx(uv);\n" \
	"    float2 down = ddy(uv);\n" \
	"    float3 face = cross(dp1, dp2);\n" \
	"    float area = length(face);\n" \
	"    if (area < 1e-12) return uv;\n" \
	"    face *= (dot(face, eye) < 0.0 ? -1.0 : 1.0) / area;\n" \
	"    float3 r1 = cross(dp2, face);\n" \
	"    float3 r2 = cross(face, dp1);\n" \
	"    float det = dot(dp1, r1);\n" \
	"    if (abs(det) < 1e-12) return uv;\n" \
	"    float upright = dot(face, eye);\n" \
	"    float3 lean = (eye - face * upright) / max(upright, 0.05);\n" \
	"    lean *= min(1.0, " TERRAIN_PARALLAX_LEAN " / max(length(lean), 1e-6));\n" \
	"    uint width, height;\n" \
	"    TerrainRelief.GetDimensions(width, height);\n" \
	"    float texels = max(length(across * float2(width, height)), length(down * float2(width, height)));\n" \
	"    float depth = 1.0 - smoothstep(" TERRAIN_PARALLAX_NEAR ", " TERRAIN_PARALLAX_FAR ", texels);\n" \
	"    depth *= " TERRAIN_PARALLAX_DEPTH ";\n" \
	"    if (depth <= 0.0) return uv;\n" \
	"    float2 reach = (across * dot(r1, lean) + down * dot(r2, lean)) / det * depth;\n" \
	"    across *= terrain_relief_widen(texels);\n" \
	"    down *= terrain_relief_widen(texels);\n" \
	"    float level = 1.0;\n" \
	"    float gap = 1.0;\n" \
	"    [loop] for (int i = 0; i <= 8; ++i) {\n" \
	"        float next = 1.0 - i / 8.0;\n" \
	"        float left = next - TerrainRelief.SampleGrad(Sampler0, uv + reach * (next - 0.5), across, down).b;\n" \
	"        if (left <= 0.0) {\n" \
	"            level = lerp(level, next, gap / max(gap - left, 1e-4));\n" \
	"            break;\n" \
	"        }\n" \
	"        level = next;\n" \
	"        gap = left;\n" \
	"    }\n" \
	"    return uv + reach * (level - 0.5);\n" \
	"}\n" \
	"\n" \
	"void terrain_shine(float4 position, float3 normal, float rough)\n" \
	"{\n" \
	"    float3 world;\n" \
	"    float3 halfway = normalize(terrain_eye(position, world) + NormalLightDirection[0].xyz);\n" \
	"    float polish = saturate(1.0 - rough / " TERRAIN_SHINE_ROUGH ");\n" \
	"    float facing = saturate(dot(NormalLightDirection[0].xyz, normal));\n" \
	"    float glint = pow(max(dot(normal, halfway), 1e-4), lerp(8.0, 48.0, polish)) * polish * facing;\n" \
	"    terrain_sheen = float3(0.0, 0.0, 0.0);\n" \
	"    if (NormalMapParameters.x > 0.5) {\n" \
	"        terrain_sheen = glint * " TERRAIN_SHINE_GAIN " * NormalLightDiffuse[0].rgb;\n" \
	"    }\n" \
	"}\n" \
	"\n" \
	"float4 terrain_relief_texel(float2 uv, float2 across, float2 down)\n" \
	"{\n" \
	"    uint width, height;\n" \
	"    TerrainRelief.GetDimensions(width, height);\n" \
	"    float texels = max(length(across * float2(width, height)), length(down * float2(width, height)));\n" \
	"    float widen = terrain_relief_widen(texels);\n" \
	"    float4 stored = TerrainRelief.SampleGrad(Sampler0, uv, across * widen, down * widen);\n" \
	"    float3 relief = (stored.rgb * 255.0 - 128.0) / 127.0;\n" \
	"    return float4(relief.rg * " TERRAIN_RELIEF_SLOPE ", 0.5 + 0.5 * relief.b, stored.a);\n" \
	"}\n" \
	"\n" \
	"float terrain_relief_blend(float height0, float height1, float weight)\n" \
	"{\n" \
	"    float lean = (height1 - height0) * weight * (1.0 - weight) * " TERRAIN_MASK_LEAN ";\n" \
	"    return saturate((weight + lean - 0.5) * " TERRAIN_MASK_EDGE " + 0.5);\n" \
	"}\n" \
	"\n" \
	"float3 terrain_relief_bend(float3 normal, float3 world, float2 uv, float2 slope)\n" \
	"{\n" \
	"    uint width, height;\n" \
	"    TerrainRelief.GetDimensions(width, height);\n" \
	"    float2 rise = slope * float2(width, height) * " TERRAIN_RELIEF_DEPTH ";\n" \
	"    float3 dp1 = ddx(world);\n" \
	"    float3 dp2 = ddy(world);\n" \
	"    float3 r1 = cross(dp2, normal);\n" \
	"    float3 r2 = cross(normal, dp1);\n" \
	"    float det = dot(dp1, r1);\n" \
	"    if (abs(det) < 1e-12) return normal;\n" \
	"    float3 gradient = (r1 * dot(rise, ddx(uv)) + r2 * dot(rise, ddy(uv))) / det;\n" \
	"    return normalize(normal - gradient);\n" \
	"}\n" \
	"\n"
// The cliffs as terraces, with the relief: every slope near a cliff is cut into shelves that follow
// its contour lines from the foot of the slope to its top, each a flat lid of the grass, sand or snow
// round it whose ragged lip laps over a bare rock riser under it.  The heights are not touched: the
// shelves are the pixel's height cut into bands TERRAIN_TERRACE_HEIGHT world units tall, the band's
// lower share the riser and the rest the lid.  How much is riser goes with the slope, as on a stair
// laid over it with risers TERRAIN_TERRACE_RISER_SLOPE steep (never more than TERRAIN_TERRACE_RISER_MOST
// of a band), so a gentle slope is broad lids and short risers and a sheer face tall rock with thin
// ledges; under a slope of TERRAIN_TERRACE_FROM there are no risers, and from TERRAIN_TERRACE_FULL
// they are whole, so a grass apron at a cliff's foot stays plain grass.  Where the painting is rock
// the risers start sooner, from TERRAIN_TERRACE_FROM_ROCK to TERRAIN_TERRACE_FULL_ROCK: a random
// map's ridge falls only a few height bytes a cell and under the ground's thresholds stayed plain.
// Near a rock the map paints over its gentle ground as well (the ledge word's low rock bit, a random
// map's ridge some forty units tall) a band is TERRAIN_TERRACE_HEIGHT_LOW, or the whole ridge sat in
// one band and never stepped.  Its risers start from TERRAIN_TERRACE_FROM_LOW to
// TERRAIN_TERRACE_FULL_LOW and fade only under TERRAIN_TERRACE_RISER_LEAST_LOW of a band: a third of
// seed 5's ridge cells span between a quarter and 0.45 of a cell side, where the rock's own
// thresholds left no riser at all.  Only a generated map's ledges carry the bit.
// A riser under TERRAIN_TERRACE_RISER_LEAST of a band fades out, and so does every riser where the
// zone is under full, so a knoll in a meadow grows no lone grey islet.  The height is moved by a
// world-space value noise up to TERRAIN_TERRACE_WANDER world units across the slope, so a shelf's
// edge wanders, and the lip again by TERRAIN_TERRACE_FRINGE of a band; both are kept under the
// slope's own rise, so a band is one band round the hill and never an island.  The light takes the
// shelves too, gently, so the massif keeps its own sun and shade: a lid lit at TERRAIN_TERRACE_LID_TILT
// of the slope, a riser at the band's rise over its share but no steeper than
// TERRAIN_TERRACE_RISER_LIGHT (steeper, the risers turned from the sun and read as black cracks),
// and never with less than TERRAIN_TERRACE_RISER_DARK of the sun the plain slope takes: a ridge's
// shaded flank one cell wide fell inside a single riser and drew as a black slit down the hill.
// The riser darkens up to TERRAIN_TERRACE_SHADE toward the lip over it and the back of a lid by
// TERRAIN_TERRACE_CREASE where the next riser rises.  Where a band is drawn over fewer than about
// three pixels the shelves fade to their mean mix of lid and rock under a plain light, so a far
// slope does not shimmer.  A band's width on screen is the smooth slope over the ground's footprint,
// never the derivatives of the height itself: those are one triangle's plane at a time and would
// step at every cell diagonal.  The slope is the heights' own (the patch normal, before the relief
// bends it).
// Which atlas classes the lid and the rock are and how near the pixel is to a cliff come from the
// map's ledges at t11, one uint4 a height sample (TerrainLedges in TerrainRelief.h).  The four
// samples round the pixel are read at a point a slow noise moves by up to a quarter of a cell, and
// every class among them is blended by its share of the bilinear weight, so a class ends in a soft
// ragged line and never on a cell's square edge (only the two heaviest were blended until
// 2026-12-04, and a third class cut a riser in two, light and dark).  Lid and rock are both laid
// three ways by the normal, so neither is stretched down a face; the height's gradient for the
// mip is the smooth slope's, never ddx of the height, which steps at every cell diagonal.  Where
// the painting is rock a lid turns to rock too as the slope goes from TERRAIN_TERRACE_ROCK_LID_FROM
// to TERRAIN_TERRACE_ROCK_LID_FULL, so a sheer rock face stays rock with lit ledges and only the
// gentler shelves wear the ground round them.  Over sand the rock takes the ground's hue at its own
// brightness by TERRAIN_TERRACE_WARM, so a desert cliff is warm stone and not cold grey; grass and
// snow, whose red does not lead, leave it as it is.
// Away from the cliffs the zone falls to nought and the painting stands.  terrain_relight sets the
// statics and bends the normal; the opening reads them through terrain_ledge.  A map without ledges
// binds none and reads nought: the painting.
#define TERRAIN_TERRACE_HEIGHT "22.0"
#define TERRAIN_TERRACE_HEIGHT_LOW "8.0"
#define TERRAIN_TERRACE_FROM_LOW "0.1"
#define TERRAIN_TERRACE_FULL_LOW "0.3"
#define TERRAIN_TERRACE_RISER_LEAST_LOW "0.05"
#define TERRAIN_TERRACE_RISER_DARK "0.5"
#define TERRAIN_TERRACE_RISER_SLOPE "2.0"
#define TERRAIN_TERRACE_RISER_MOST "0.85"
#define TERRAIN_TERRACE_FROM "0.38"
#define TERRAIN_TERRACE_FULL "0.8"
#define TERRAIN_TERRACE_WANDER "3.0"
#define TERRAIN_TERRACE_FRINGE "0.08"
#define TERRAIN_TERRACE_LID_TILT "0.5"
#define TERRAIN_TERRACE_RISER_LIGHT "2.0"
#define TERRAIN_TERRACE_SHADE "0.15"
#define TERRAIN_TERRACE_CREASE "0.2"
#define TERRAIN_TERRACE_FROM_ROCK "0.2"
#define TERRAIN_TERRACE_FULL_ROCK "0.5"
#define TERRAIN_TERRACE_RISER_LEAST "0.12"
#define TERRAIN_TERRACE_ROCK_LID_FROM "0.8"
#define TERRAIN_TERRACE_ROCK_LID_FULL "1.4"
#define TERRAIN_TERRACE_WARM "0.35"
#define TERRAIN_LEDGE_FUNCTIONS \
	"Texture2D<uint4> TerrainLedges : register(t11);\n" \
	"static float3 ledge_world;\n" \
	"static float2 ledge_grid;\n" \
	"static float3 ledge_normal;\n" \
	"static float2 ledge_rise;\n" \
	"static float ledge_zone;\n" \
	"static float ledge_lid;\n" \
	"static float ledge_shade;\n" \
	"static float ledge_lid_rock;\n" \
	"static uint4 ledge_lids;\n" \
	"static uint4 ledge_rocks;\n" \
	"static uint4 ledge_tiles;\n" \
	"static float4 ledge_weight;\n" \
	"static float2 ledge_atlas;\n" \
	"static float ledge_ppc;\n" \
	"static float2 ledge_gdx;\n" \
	"static float2 ledge_gdy;\n" \
	"static float ledge_up;\n" \
	"static float ledge_udx;\n" \
	"static float ledge_udy;\n" \
	"\n" \
	"float terrain_ledge_prepare(float3 world, float2 grid, inout float3 normal)\n" \
	"{\n" \
	"    ledge_world = world;\n" \
	"    ledge_grid = grid;\n" \
	"    ledge_normal = normal;\n" \
	"    ledge_zone = 0.0;\n" \
	"    ledge_lid = 1.0;\n" \
	"    ledge_shade = 1.0;\n" \
	"    ledge_lid_rock = 0.0;\n" \
	"    ledge_ppc = 0.0;\n" \
	"    float slope = length(normal.xy) / max(normal.z, 0.05);\n" \
	"    float wander = 0.75 * terrain_value_noise(world.xy / 11.0)\n" \
	"                 + 0.25 * terrain_value_noise(world.xy / 3.5 + 41.3) - 0.5;\n" \
	"    float2 rise = normal.xy / max(normal.z, 0.05);\n" \
	"    ledge_rise = rise;\n" \
	"    float run = abs(dot(ddx(world.xy), rise)) + abs(dot(ddy(world.xy), rise));\n" \
	"    uint width, height;\n" \
	"    TerrainLedges.GetDimensions(width, height);\n" \
	"    if (width == 0) return 0.0;\n" \
	"    int2 last = int2(width, height) - 1;\n" \
	"    float2 at = grid - 0.5 + 0.5 * (float2(terrain_value_noise(world.xy / 6.0 + 3.1),\n" \
	"                                           terrain_value_noise(world.xy / 6.0 + 17.9)) - 0.5);\n" \
	"    int2 c = int2(floor(at));\n" \
	"    float2 t = at - floor(at);\n" \
	"    uint4 c00 = TerrainLedges.Load(int3(clamp(c, 0, last), 0));\n" \
	"    uint4 c10 = TerrainLedges.Load(int3(clamp(c + int2(1, 0), 0, last), 0));\n" \
	"    uint4 c01 = TerrainLedges.Load(int3(clamp(c + int2(0, 1), 0, last), 0));\n" \
	"    uint4 c11 = TerrainLedges.Load(int3(clamp(c + int2(1, 1), 0, last), 0));\n" \
	"    ledge_weight = float4((1.0 - t.x) * (1.0 - t.y), t.x * (1.0 - t.y), (1.0 - t.x) * t.y, t.x * t.y);\n" \
	"    ledge_lids = uint4(c00.x, c10.x, c01.x, c11.x);\n" \
	"    ledge_rocks = uint4(c00.y, c10.y, c01.y, c11.y);\n" \
	"    ledge_tiles = uint4(c00.z, c10.z, c01.z, c11.z);\n" \
	"    ledge_ppc = (float)((c00.z >> 16) & 255u);\n" \
	"    ledge_atlas = float2(64.0 * ledge_ppc, (float)(c00.w >> 16));\n" \
	"    uint4 w = uint4(c00.w, c10.w, c01.w, c11.w);\n" \
	"    ledge_zone = dot(float4(w & 255u) / 255.0, ledge_weight);\n" \
	"    if (ledge_zone <= 0.0) return 0.0;\n" \
	"    float low = dot(float4((ledge_tiles >> 24) & 1u), ledge_weight);\n" \
	"    float step_height = lerp(" TERRAIN_TERRACE_HEIGHT ", " TERRAIN_TERRACE_HEIGHT_LOW ", low);\n" \
	"    float band = (world.z + 2.0 * " TERRAIN_TERRACE_WANDER " * slope * wander) / step_height;\n" \
	"    float across = run / step_height;\n" \
	"    float soft = clamp(across, 0.02, 0.3);\n" \
	"    float groundless = dot(float4(ledge_lids != 0u), ledge_weight);\n" \
	"    ledge_lid_rock = groundless * smoothstep(" TERRAIN_TERRACE_ROCK_LID_FROM ", " TERRAIN_TERRACE_ROCK_LID_FULL ", slope);\n" \
	"    float from = lerp(lerp(" TERRAIN_TERRACE_FROM ", " TERRAIN_TERRACE_FROM_ROCK ", groundless), " TERRAIN_TERRACE_FROM_LOW ", low);\n" \
	"    float full = lerp(lerp(" TERRAIN_TERRACE_FULL ", " TERRAIN_TERRACE_FULL_ROCK ", groundless), " TERRAIN_TERRACE_FULL_LOW ", low);\n" \
	"    float least = lerp(" TERRAIN_TERRACE_RISER_LEAST ", " TERRAIN_TERRACE_RISER_LEAST_LOW ", low);\n" \
	"    float riser = min(slope / " TERRAIN_TERRACE_RISER_SLOPE ", " TERRAIN_TERRACE_RISER_MOST ")\n" \
	"                * smoothstep(from, full, slope) * smoothstep(0.4, 1.0, ledge_zone);\n" \
	"    float cut = smoothstep(least, 2.0 * least, riser);\n" \
	"    riser *= cut;\n" \
	"    float sharp = 1.0 - smoothstep(0.2, 0.45, across);\n" \
	"    float f = frac(band);\n" \
	"    float lip = riser + " TERRAIN_TERRACE_FRINGE " * cut * (terrain_value_noise(world.xy / 2.0 + 7.7) - 0.5);\n" \
	"    float lid = smoothstep(max(lip - soft, 0.0), lip + soft, f) * saturate((1.0 - f) / soft);\n" \
	"    lid = lerp(1.0 - riser, lerp(1.0, lid, cut), sharp);\n" \
	"    float under = (1.0 - lid) * smoothstep(0.3 * riser, riser, f);\n" \
	"    float crease = lid * smoothstep(0.75, 1.0, f);\n" \
	"    ledge_lid = lid;\n" \
	"    ledge_shade = 1.0 - cut * sharp * (" TERRAIN_TERRACE_SHADE " * under + " TERRAIN_TERRACE_CREASE " * crease);\n" \
	"    float2 down = normal.xy / max(length(normal.xy), 1e-4);\n" \
	"    float stepped = lerp(max(slope, min(slope / max(riser, 0.05), " TERRAIN_TERRACE_RISER_LIGHT ")),\n" \
	"                         " TERRAIN_TERRACE_LID_TILT " * slope, lid);\n" \
	"    float bent = lerp(slope, stepped, ledge_zone * cut * sharp);\n" \
	"    float3 turned = normalize(float3(down * bent, 1.0));\n" \
	"    if (NormalMapParameters.x > 0.5) {\n" \
	"        float before = dot(NormalLightDirection[0].xyz, normal);\n" \
	"        float after = dot(NormalLightDirection[0].xyz, turned);\n" \
	"        float least = " TERRAIN_TERRACE_RISER_DARK " * before;\n" \
	"        if (before > 0.0 && after < least) {\n" \
	"            turned = normalize(lerp(normal, turned, (before - least) / max(before - after, 1e-4)));\n" \
	"        }\n" \
	"    }\n" \
	"    normal = turned;\n" \
	"    return ledge_zone;\n" \
	"}\n" \
	"\n" \
	"float4 terrain_ledge_tile(uint origin, uint tiles, float ppc, float2 atlas, float2 cells,\n" \
	"                          float2 dx, float2 dy)\n" \
	"{\n" \
	"    float period = 2.0 * (float)max(tiles, 1u);\n" \
	"    float2 local = cells - period * floor(cells / period);\n" \
	"    float2 texel = float2(origin & 0xffffu, origin >> 16) + float2(local.x, period - local.y) * ppc;\n" \
	"    float2 scale = float2(ppc, -ppc) / atlas;\n" \
	"    return Texture0.SampleGrad(Sampler0, texel / atlas, dx * scale, dy * scale);\n" \
	"}\n" \
	"\n" \
	"float4 terrain_ledge_class(uint origin, uint tiles, float4 painted, float3 w)\n" \
	"{\n" \
	"    if (origin == 0u) return painted;\n" \
	"    float4 texel = float4(0.0, 0.0, 0.0, 0.0);\n" \
	"    if (w.z > 0.0) {\n" \
	"        texel += w.z * terrain_ledge_tile(origin, tiles, ledge_ppc, ledge_atlas, ledge_grid, ledge_gdx, ledge_gdy);\n" \
	"    }\n" \
	"    if (w.y > 0.0) {\n" \
	"        texel += w.y * terrain_ledge_tile(origin, tiles, ledge_ppc, ledge_atlas, float2(ledge_grid.x, ledge_up),\n" \
	"                                          float2(ledge_gdx.x, ledge_udx), float2(ledge_gdy.x, ledge_udy));\n" \
	"    }\n" \
	"    if (w.x > 0.0) {\n" \
	"        texel += w.x * terrain_ledge_tile(origin, tiles, ledge_ppc, ledge_atlas, float2(ledge_grid.y, ledge_up),\n" \
	"                                          float2(ledge_gdx.y, ledge_udx), float2(ledge_gdy.y, ledge_udy));\n" \
	"    }\n" \
	"    return texel;\n" \
	"}\n" \
	"\n" \
	"float4 terrain_ledge_blend(uint4 origins, uint4 tiles, float4 painted, float3 w)\n" \
	"{\n" \
	"    float4 texel = float4(0.0, 0.0, 0.0, 0.0);\n" \
	"    [unroll] for (int i = 0; i < 4; ++i) {\n" \
	"        bool first = true;\n" \
	"        [unroll] for (int j = 0; j < i; ++j) first = first && origins[j] != origins[i];\n" \
	"        float share = dot(ledge_weight, float4(origins == origins[i]));\n" \
	"        if (first && share > 0.001) texel += share * terrain_ledge_class(origins[i], tiles[i], painted, w);\n" \
	"    }\n" \
	"    return texel;\n" \
	"}\n" \
	"\n" \
	TERRAIN_LEDGE_CLOSE_FUNCTIONS \
	"float4 terrain_ledge(float4 painted)\n" \
	"{\n" \
	"    ledge_gdx = ddx(ledge_grid);\n" \
	"    ledge_gdy = ddy(ledge_grid);\n" \
	"    ledge_up = ledge_world.z * NormalMapParameters.y;\n" \
	"    ledge_udx = -dot(ddx(ledge_world.xy), ledge_rise) * NormalMapParameters.y;\n" \
	"    ledge_udy = -dot(ddy(ledge_world.xy), ledge_rise) * NormalMapParameters.y;\n" \
	"    if (ledge_zone <= 0.0) return painted;\n" \
	"    if (ledge_ppc <= 0.0 || ledge_atlas.y <= 0.0) return painted;\n" \
	"    float3 w = pow(abs(ledge_normal), 4.0);\n" \
	"    w /= w.x + w.y + w.z;\n" \
	"    w *= smoothstep(0.02, 0.08, w);\n" \
	"    w /= w.x + w.y + w.z;\n" \
	"    float4 lid_texel = terrain_ledge_blend(ledge_lids, ledge_tiles & 255u, painted, w);\n" \
	"    float4 rock_texel = terrain_ledge_blend(ledge_rocks, (ledge_tiles >> 8) & 255u, painted, w);\n" \
	"    float3 luma = float3(0.299, 0.587, 0.114);\n" \
	"    float3 ground = lid_texel.rgb;\n" \
	"    float sand = saturate((ground.r - ground.b) * 4.0 - 0.4) * saturate((ground.r - ground.g) * 10.0);\n" \
	"    float3 warmed = saturate(dot(rock_texel.rgb, luma) * ground / max(dot(ground, luma), 0.05));\n" \
	"    rock_texel.rgb = lerp(rock_texel.rgb, warmed, " TERRAIN_TERRACE_WARM " * sand);\n" \
	"    lid_texel = lerp(lid_texel, rock_texel, ledge_lid_rock);\n" \
	"    float3 target = lerp(rock_texel.rgb, lid_texel.rgb, ledge_lid) * ledge_shade;\n" \
	"    target = saturate(target * terrain_ledge_close());\n" \
	"    return float4(lerp(painted.rgb, target, ledge_zone), painted.a);\n" \
	"}\n" \
	"\n"
// The drawn ground's grain over a ledge (terrainclose.h): the class of the lid or of the rock, whichever
// is drawn here, at the nearest height sample, on the one plane of the three the face lies nearest to.
// A lid that is the painting (nought in the word) has had its grain already.
#define TERRAIN_LEDGE_CLOSE_FUNCTIONS \
	"float3 terrain_ledge_close()\n" \
	"{\n" \
	"    float3 across = float3(ledge_gdx, ledge_udx);\n" \
	"    float3 down = float3(ledge_gdy, ledge_udy);\n" \
	"    float weight = " TERRAIN_CLOSE_ROAD " * smoothstep(" TERRAIN_CLOSE_FROM ", " TERRAIN_CLOSE_FULL ",\n" \
	"        1.0 / max(min(length(across), length(down)) * ledge_ppc, 1e-6));\n" \
	"    float3 tint = float3(1.0, 1.0, 1.0);\n" \
	"    [branch] if (weight > 0.0) {\n" \
	"        float4 nearest = step(max(max(ledge_weight.x, ledge_weight.y), max(ledge_weight.z, ledge_weight.w)), ledge_weight);\n" \
	"        bool lid = ledge_lid > 0.5 && ledge_lid_rock < 0.5;\n" \
	"        uint4 origins = lid ? ledge_lids : ledge_rocks;\n" \
	"        uint origin = nearest.x > 0.0 ? origins.x : nearest.y > 0.0 ? origins.y : nearest.z > 0.0 ? origins.z : origins.w;\n" \
	"        int ground = origin == 0u ? -1\n" \
	"            : terrain_close_ground((float2(origin & 0xffffu, origin >> 16) + 0.5) / ledge_atlas, float2(0.0, 0.0));\n" \
	"        [branch] if (ground >= 0) {\n" \
	"            float3 facing = abs(ledge_normal);\n" \
	"            float3 at = ledge_world;\n" \
	"            float cell = 1.0 / NormalMapParameters.y;\n" \
	"            bool top = facing.z >= max(facing.x, facing.y);\n" \
	"            bool east = facing.x > facing.y;\n" \
	"            float2 plane = top ? at.xy : east ? at.yz : at.xz;\n" \
	"            float2 plane_across = (top ? across.xy : east ? across.yz : across.xz) * cell;\n" \
	"            float2 plane_down = (top ? down.xy : east ? down.yz : down.xz) * cell;\n" \
	"            float3 surface;\n" \
	"            float4 grain = terrain_close_grain(ground, plane, float2(0.0, 0.0), plane_across, plane_down, surface);\n" \
	"            tint = lerp(tint, grain.rgb, weight);\n" \
	"        }\n" \
	"    }\n" \
	"    return tint;\n" \
	"}\n" \
	"\n"
#define TERRAIN_RELIEF_SAMPLING \
	TERRAIN_RELIGHT_HEAD \
	TERRAIN_RELIEF_FUNCTIONS \
	TERRAIN_CLOSE_FUNCTIONS \
	TERRAIN_LEDGE_FUNCTIONS \
	"float3 terrain_relight(float4 position, float3 base, float2 relief_uv, float2 relief_slope, float rough)\n" \
	TERRAIN_RELIGHT_NORMAL \
	"    float open_ground = 1.0 - terrain_ledge_prepare(world.xyz, grid, normal);\n" \
	"    float3 shining = terrain_relief_bend(normal, world.xyz, relief_uv, relief_slope);\n" \
	"    terrain_shine(position, terrain_close_bend(shining, 1.0), rough);\n" \
	"    normal = terrain_relief_bend(normal, world.xyz, relief_uv, relief_slope * open_ground);\n" \
	"    normal = terrain_close_bend(normal, open_ground);\n" \
	TERRAIN_RELIGHT_LIGHT
// A road under the option: no atlas and no ledges, the drawn ground's grain alone.
#define TERRAIN_RELIEF_ROAD_RELIGHT \
	"float3 terrain_relight(float4 position, float3 base)\n" \
	TERRAIN_RELIGHT_NORMAL \
	"    terrain_shine(position, terrain_close_bend(normal, 1.0), terrain_close_rough);\n"
#define TERRAIN_RELIEF_ROAD_SAMPLING \
	TERRAIN_RELIGHT_HEAD \
	TERRAIN_RELIEF_FUNCTIONS \
	TERRAIN_CLOSE_FUNCTIONS \
	TERRAIN_CLOSE_ROAD_FUNCTIONS \
	TERRAIN_RELIEF_ROAD_RELIGHT \
	"    normal = terrain_close_bend(normal, 1.0);\n" \
	TERRAIN_RELIGHT_LIGHT
#define TERRAIN_RELIEF_ROAD_APPLY \
	"    terrain_close_road_prepare(input.Position);\n" \
	TERRAIN_RELIGHT_APPLY
// The two layer ground: both tiles and their relief where the ray lands, the height blend, the light
// from the blended slope.  The opening then blends the two tiles by relief_weight in place of the
// vertex alpha.
#define TERRAIN_RELIEF_APPLY \
	"    float4 along0 = float4(ddx(input.TexCoord0), ddy(input.TexCoord0));\n" \
	"    float4 along1 = float4(ddx(input.TexCoord1), ddy(input.TexCoord1));\n" \
	"    float2 landed0 = terrain_parallax(input.Position, input.TexCoord0);\n" \
	"    float2 landed1 = terrain_parallax(input.Position, input.TexCoord1);\n" \
	"    texel0 = Texture0.SampleGrad(Sampler0, landed0, along0.xy, along0.zw);\n" \
	"    texel1 = Texture1.SampleGrad(Sampler1, landed1, along1.xy, along1.zw);\n" \
	"    float4 relief0 = terrain_relief_texel(landed0, along0.xy, along0.zw);\n" \
	"    float4 relief1 = terrain_relief_texel(landed1, along1.xy, along1.zw);\n" \
	"    float2 slope0 = terrain_close_layer(input.Position, landed0, along0, texel0, relief0);\n" \
	"    float2 slope1 = terrain_close_layer(input.Position, landed1, along1, texel1, relief1);\n" \
	"    float relief_weight = terrain_relief_blend(relief0.z, relief1.z, input.Diffuse.a);\n" \
	"    terrain_close_slope = lerp(slope0, slope1, relief_weight);\n" \
	"    float4 relief = lerp(relief0, relief1, relief_weight);\n" \
	"    input.Diffuse.rgb = terrain_relight(input.Position, input.Diffuse.rgb, input.TexCoord0, relief.xy, relief.w);\n"
#define TERRAIN_RELIEF_OPENING "terrain_ledge(lerp(texel0, texel1, relief_weight)) + float4(terrain_sheen, 0.0)"
// One layer (the 3-way tiles, laid over the ground by their alpha): stage 0's texel's relief, and the
// alpha masked by its height against a middling ground, which is not read here.  Stage 0 is read where
// the ray landed into landed_texel, which the program then takes for its stage 0.
#define TERRAIN_RELIEF_APPLY_ONE_LAYER \
	"    float4 along0 = float4(ddx(input.TexCoord0), ddy(input.TexCoord0));\n" \
	"    float2 landed0 = terrain_parallax(input.Position, input.TexCoord0);\n" \
	"    float4 landed_texel = Texture0.SampleGrad(Sampler0, landed0, along0.xy, along0.zw);\n" \
	"    float4 relief0 = terrain_relief_texel(landed0, along0.xy, along0.zw);\n" \
	"    terrain_close_slope = terrain_close_layer(input.Position, landed0, along0, landed_texel, relief0);\n" \
	"    input.Diffuse.rgb = terrain_relight(input.Position, input.Diffuse.rgb, input.TexCoord0, relief0.xy, relief0.w);\n" \
	"    input.Diffuse.a = terrain_relief_blend(0.5, relief0.z, input.Diffuse.a);\n"
#define TERRAIN_RELIEF_LANDED_TEXEL "landed_texel"
#define TERRAIN_RELIEF_READ_AGAIN "    texel0 = " TERRAIN_RELIEF_LANDED_TEXEL ";\n"
#define TERRAIN_RELIEF_ONE_LAYER_TEXEL "(terrain_ledge(texel0) + float4(terrain_sheen, 0.0))"

// The Snow Cover option (TerrainSnow.h), Direct3D 11 only and only beside the sun per pixel, with the
// Ground Relief option or without it.  Two textures over the whole height map: the drifts at t12 (red
// and green the snow's lean, blue its depth) and the tracks at t13, one byte that is 128 where nothing
// drove, above it pressed down and below it thrown up.  Both read through stage 0's sampler at their
// one level: one sample of the drifts a pixel, and five of the tracks only where snow lies.
//
// The two depths are world units: how far a drift's own slope and a tread's walls tilt the sun's normal.
// THIN to FULL is the depth over which the painted ground goes under; GRAIN and TRACK_GROUND how much of
// the painting still shows through lying snow and at the bottom of a track.
// A tread is three texels wide, so read as it lies its walls would meet and it would look like a hose
// lying on the snow: WALL_FROM to WALL_TO is the share of the depth its walls stand in, and the rest is
// flat floor.
// A road is a strip painted over that ground.  It bends the sun as the snow beside it does, so a track
// runs on across it, but it keeps its own paint: a pressed place is ROAD_PRESSED as bright.
#define TERRAIN_SNOW_DRIFT_DEPTH "12.0"
#define TERRAIN_SNOW_TRACK_DEPTH "1.1"
#define TERRAIN_SNOW_WALL_FROM "0.3"
#define TERRAIN_SNOW_WALL_TO "0.7"
#define TERRAIN_SNOW_DRIFT_SLOPE "0.5"		// TerrainSnow::DRIFT_SLOPE_RANGE
#define TERRAIN_SNOW_THIN "0.05"
#define TERRAIN_SNOW_FULL "0.45"
#define TERRAIN_SNOW_WHITE "float3(0.96, 0.97, 0.99)"
#define TERRAIN_SNOW_HOLLOW "float3(0.66, 0.72, 0.83)"
#define TERRAIN_SNOW_PACKED "float3(0.62, 0.67, 0.76)"
#define TERRAIN_SNOW_GRAIN "0.2"
#define TERRAIN_SNOW_TRACK_GROUND "0.35"
#define TERRAIN_SNOW_ROAD_PRESSED "0.75"
#define TERRAIN_SNOW_FUNCTIONS \
	"Texture2D TerrainSnowDrifts : register(t12);\n" \
	"Texture2D<float> TerrainSnowTracks : register(t13);\n" \
	"static float snow_depth;\n" \
	"static float snow_cover;\n" \
	"static float snow_pressed;\n" \
	"static float2 snow_lean;\n" \
	"\n" \
	"float terrain_snow_level(float2 uv)\n" \
	"{\n" \
	"    float level = (128.0 / 255.0 - TerrainSnowTracks.SampleLevel(Sampler0, uv, 0.0)) * (255.0 / 127.0);\n" \
	"    return level > 0.0 ? level : -smoothstep(" TERRAIN_SNOW_WALL_FROM ", " TERRAIN_SNOW_WALL_TO ", -level);\n" \
	"}\n" \
	"\n" \
	"void terrain_snow_prepare(float2 grid, float2 cells)\n" \
	"{\n" \
	"    float2 uv = grid / cells;\n" \
	"    float3 drift = TerrainSnowDrifts.SampleLevel(Sampler0, uv, 0.0).rgb;\n" \
	"    snow_depth = drift.b;\n" \
	"    snow_cover = smoothstep(" TERRAIN_SNOW_THIN ", " TERRAIN_SNOW_FULL ", drift.b);\n" \
	"    snow_pressed = 0.0;\n" \
	"    snow_lean = float2(0.0, 0.0);\n" \
	"    if (drift.b <= 0.0) return;\n" \
	"    uint width, height;\n" \
	"    TerrainSnowTracks.GetDimensions(width, height);\n" \
	"    float2 side = 0.5 / float2(width, height);\n" \
	"    snow_pressed = saturate(-terrain_snow_level(uv));\n" \
	"    float2 dent = float2(terrain_snow_level(uv + float2(side.x, 0.0)) - terrain_snow_level(uv - float2(side.x, 0.0)),\n" \
	"                         terrain_snow_level(uv + float2(0.0, side.y)) - terrain_snow_level(uv - float2(0.0, side.y)));\n" \
	"    dent *= width / cells.x * snow_cover * " TERRAIN_SNOW_TRACK_DEPTH ";\n" \
	"    float2 lean = (drift.rg * 255.0 - 128.0) / 127.0 * " TERRAIN_SNOW_DRIFT_SLOPE " * " TERRAIN_SNOW_DRIFT_DEPTH ";\n" \
	"    lean *= saturate(drift.b / " TERRAIN_SNOW_THIN ");\n" \
	"    snow_lean = (dent + (1.0 - snow_pressed) * lean) * NormalMapParameters.y;\n" \
	"}\n" \
	"\n" \
	"float3 terrain_snow_bend(float3 normal)\n" \
	"{\n" \
	"    return normalize(float3(normal.xy / max(normal.z, 0.05) - snow_lean, 1.0));\n" \
	"}\n" \
	"\n" \
	"float4 terrain_snow(float4 painted)\n" \
	"{\n" \
	"    float3 lying = lerp(lerp(" TERRAIN_SNOW_HOLLOW ", " TERRAIN_SNOW_WHITE ", snow_depth), painted.rgb, " TERRAIN_SNOW_GRAIN ");\n" \
	"    float3 pressed = lerp(" TERRAIN_SNOW_PACKED ", painted.rgb, " TERRAIN_SNOW_TRACK_GROUND ");\n" \
	"    return float4(lerp(painted.rgb, lerp(lying, pressed, snow_pressed), snow_cover), painted.a);\n" \
	"}\n" \
	"\n" \
	"float4 terrain_snow_road(float4 painted)\n" \
	"{\n" \
	"    return float4(painted.rgb * lerp(1.0, " TERRAIN_SNOW_ROAD_PRESSED ", snow_pressed * snow_cover), painted.a);\n" \
	"}\n" \
	"\n"
#define TERRAIN_SNOW_SAMPLING \
	TERRAIN_RELIGHT_HEAD \
	TERRAIN_SNOW_FUNCTIONS \
	"float3 terrain_relight(float4 position, float3 base)\n" \
	TERRAIN_RELIGHT_NORMAL \
	"    terrain_snow_prepare(grid, float2(width, height));\n" \
	"    normal = terrain_snow_bend(normal);\n" \
	TERRAIN_RELIGHT_LIGHT
// Snow lies over the stones: the relief under it goes as the cover comes.
#define TERRAIN_RELIEF_SNOW_SAMPLING \
	TERRAIN_RELIGHT_HEAD \
	TERRAIN_RELIEF_FUNCTIONS \
	TERRAIN_CLOSE_FUNCTIONS \
	TERRAIN_LEDGE_FUNCTIONS \
	TERRAIN_SNOW_FUNCTIONS \
	"float3 terrain_relight(float4 position, float3 base, float2 relief_uv, float2 relief_slope, float rough)\n" \
	TERRAIN_RELIGHT_NORMAL \
	"    float open_ground = 1.0 - terrain_ledge_prepare(world.xyz, grid, normal);\n" \
	"    float3 shining = terrain_relief_bend(normal, world.xyz, relief_uv, relief_slope);\n" \
	"    terrain_shine(position, terrain_close_bend(shining, 1.0), rough);\n" \
	"    terrain_snow_prepare(grid, float2(width, height));\n" \
	"    float bare = open_ground * (1.0 - 0.8 * snow_cover);\n" \
	"    normal = terrain_relief_bend(normal, world.xyz, relief_uv, relief_slope * bare);\n" \
	"    normal = terrain_close_bend(normal, bare);\n" \
	"    normal = terrain_snow_bend(normal);\n" \
	TERRAIN_RELIGHT_LIGHT
#define TERRAIN_RELIEF_ROAD_SNOW_SAMPLING \
	TERRAIN_RELIGHT_HEAD \
	TERRAIN_RELIEF_FUNCTIONS \
	TERRAIN_CLOSE_FUNCTIONS \
	TERRAIN_CLOSE_ROAD_FUNCTIONS \
	TERRAIN_SNOW_FUNCTIONS \
	TERRAIN_RELIEF_ROAD_RELIGHT \
	"    terrain_snow_prepare(grid, float2(width, height));\n" \
	"    normal = terrain_close_bend(normal, 1.0 - 0.8 * snow_cover);\n" \
	"    normal = terrain_snow_bend(normal);\n" \
	TERRAIN_RELIGHT_LIGHT

// What a ground program declares and defines for the options it takes; NULL for none of them.
inline const char * Terrain_Ground_Sampling(bool relight, bool relief, bool snow, bool relief_road)
{
	if (!relight) {
		return NULL;
	}
	if (relief && relief_road) {
		return snow ? TERRAIN_RELIEF_ROAD_SNOW_SAMPLING : TERRAIN_RELIEF_ROAD_SAMPLING;
	}
	if (relief) {
		return snow ? TERRAIN_RELIEF_SNOW_SAMPLING : TERRAIN_RELIEF_SAMPLING;
	}
	return snow ? TERRAIN_SNOW_SAMPLING : TERRAIN_RELIGHT_SAMPLING;
}

// A particle sprite fading out where it meets what is drawn behind it.  The scene's depth is a copy
// taken after the opaque world was drawn (DX11BackendClass::Soft_Particle_Depth), read texel for
// texel at the pixel's own position, so the viewport's half pixel shift applies to both alike.  Both
// depths go back to the distance from the eye through the projection the particles are drawn with,
// w = SoftParticleDepth.x / (z * SoftParticleDepth.y - SoftParticleDepth.z), which is the same
// matrix the world was drawn with; .w is one over the longest distance the fade takes, in world
// units.  A sprite never fades over more than its own half width, which the vertex half hands on in
// the specular alpha (VertexPipelineDescription::SoftParticle), so a small sprite near the ground
// keeps its middle; a mine's flare sits on the ground and is handed a width of a thousandth, the
// plain depth test (SortingRendererClass::Insert_Quads, hard_edge).  The ramp is a smoothstep: a straight one
// left a crease at both ends of every sprite's fade, and a toxin cloud is hundreds of sprites lying
// on the ground, whose creases stacked into contour lines.
#define SOFT_PARTICLE_SAMPLING \
	"Texture2D SceneDepth : register(t7);\n" \
	"\n" \
	"float soft_particle_fade(float4 position, float half_width)\n" \
	"{\n" \
	"    float scene = SceneDepth.Load(int3(position.xy, 0)).r;\n" \
	"    float behind = SoftParticleDepth.x / (scene * SoftParticleDepth.y - SoftParticleDepth.z);\n" \
	"    float here = SoftParticleDepth.x / (position.z * SoftParticleDepth.y - SoftParticleDepth.z);\n" \
	"    float fade = saturate((behind - here) * max(SoftParticleDepth.w, 1.0 / half_width));\n" \
	"    return fade * fade * (3.0 - 2.0 * fade);\n" \
	"}\n" \
	"\n"

// A fire or explosion billboard on Direct3D 11 (CombinerDescription::FireLook).  Nothing in the
// constant block: the particle's age and a seed ride in the second coordinate set's v, packed as
// seed + 0.01 + 0.98 * age with the seed a whole number below 256, eight times a random number below
// 32 plus the flipbook's log2 frames a side (W3DParticleSys.cpp,
// fillBillboards), and the vertex half hands the set on (VertexPipelineDescription::FireLook).  The
// margins keep the interpolated value off a whole number, where floor would flip the seed.
//
// Three things, all driven by the age, so the noise runs on the game's clock and stops with it.
// FIRE_LOOK_BEND, before the stages, pushes the card's texture coordinates through two scrolling
// noise fields, more as the flame ages, so a static card flickers and licks.  After the stages the
// flame's own shape in its texture (the alpha, or for an additive card its brightest channel) and
// the age give a heat that runs a temperature ramp, pale gold through gold, orange and red to soot, and
// the ramp takes most of the colour the keyframes left while keeping their brightness, so the INI's
// fade still times the flame.  A key whose red is under three quarters of its brightest channel is a
// toxin, an anthrax or a black napalm flame and keeps its own colour.  Then the flame burns away from
// its thin edges in: a threshold that rises with the age against the shape broken up by finer noise,
// instead of only the flat fade.
#define FIRE_LOOK_SAMPLING \
	"float fire_hash(float2 p)\n" \
	"{\n" \
	"    return frac(sin(dot(p, float2(12.9898, 78.233))) * 43758.5453);\n" \
	"}\n" \
	"\n" \
	"float fire_noise(float2 p)\n" \
	"{\n" \
	"    float2 i = floor(p);\n" \
	"    float2 f = frac(p);\n" \
	"    f = f * f * (3.0 - 2.0 * f);\n" \
	"    return lerp(lerp(fire_hash(i), fire_hash(i + float2(1.0, 0.0)), f.x),\n" \
	"                lerp(fire_hash(i + float2(0.0, 1.0)), fire_hash(i + float2(1.0, 1.0)), f.x), f.y);\n" \
	"}\n" \
	"\n" \
	"float3 fire_ramp(float heat)\n" \
	"{\n" \
	"    float3 c = lerp(float3(0.12, 0.08, 0.06), float3(0.80, 0.14, 0.03), saturate(heat * 4.0));\n" \
	"    c = lerp(c, float3(1.00, 0.46, 0.08), saturate(heat * 4.0 - 1.0));\n" \
	"    c = lerp(c, float3(1.00, 0.66, 0.18), saturate(heat * 4.0 - 2.0));\n" \
	"    return lerp(c, float3(1.00, 0.90, 0.60), saturate(heat * 4.0 - 3.0));\n" \
	"}\n" \
	"\n"

// The whole number's low three bits are the flipbook's log2 frames a side (ParticleSystemTemplate's
// FlipbookGrid, 0 for a plain card), and the bend works in the frame's own coordinates and stays
// inside its cell, so a flipbook frame flickers like a whole card and never reaches into the next
// frame.  The cell comes from the interpolated coordinate itself: only a pixel on a cell's very edge
// can land in the neighbour, and every frame's edge is empty.
#define FIRE_LOOK_BEND \
	"    float fire_age = saturate((frac(input.TexCoord1.y) - 0.01) / 0.98);\n" \
	"    float fire_seed = floor(input.TexCoord1.y);\n" \
	"    float fire_cells = (float)(1u << ((uint)fire_seed & 7u));\n" \
	"    float2 fire_cell = min(floor(input.TexCoord0 * fire_cells), fire_cells - 1.0);\n" \
	"    float2 fire_local = input.TexCoord0 * fire_cells - fire_cell;\n" \
	"    float2 fire_at = fire_local * 3.0 + fire_seed * float2(0.37, 0.61);\n" \
	"    float2 fire_bend = float2(fire_noise(fire_at + float2(0.0, fire_age * 5.0)),\n" \
	"                              fire_noise(fire_at * 1.7 + float2(4.1, fire_age * 7.0))) - 0.5;\n" \
	"    input.TexCoord0 = (fire_cell + saturate(fire_local + fire_bend * (0.06 + 0.06 * fire_age))) / fire_cells;\n"

// After the stages, with the shape read from the last stage's texel into fire_shape, by one of the
// two expressions below; the caller applies fire_keep to the alpha or to the whole colour.
#define FIRE_LOOK_BURN_SHAPE_ALPHA "texel.a"
#define FIRE_LOOK_BURN_SHAPE_COLOUR "max(texel.r, max(texel.g, texel.b))"
#define FIRE_LOOK_BURN \
	"    float fire_grain = fire_noise(fire_at * 2.3 + float2(fire_age * 3.0, -fire_age * 6.0));\n" \
	"    float fire_heat = saturate((1.0 - fire_age) * 0.85 + fire_shape * 0.35 - 0.1);\n" \
	"    float fire_level = max(current.r, max(current.g, current.b));\n" \
	"    float fire_key = max(input.Diffuse.r, max(input.Diffuse.g, max(input.Diffuse.b, 1.0 / 255.0)));\n" \
	"    float fire_warm = saturate(input.Diffuse.r / fire_key * 4.0 - 3.0);\n" \
	"    current.rgb = lerp(current.rgb, fire_ramp(fire_heat) * fire_level, 0.65 * fire_warm);\n" \
	"    float fire_edge = fire_age * fire_age * 0.9 - 0.1;\n" \
	"    float fire_keep = smoothstep(fire_edge, fire_edge + 0.2, fire_shape * (0.5 + 0.5 * fire_grain));\n"

// The last eighth of a bent card fades, where the bend smears a texture that is not black at its edge
// into a straight line.
#define FIRE_LOOK_RIM \
	"    float2 fire_rim = saturate(8.0 * min(fire_local, 1.0 - fire_local));\n" \
	"    current *= fire_rim.x * fire_rim.y;\n"

// An additive flame hides this share of its own brightness of what is behind it.  Added without end,
// ten cards of orange clip red first and green after it, which is lemon yellow, and one faint card
// over sand comes out pink.  A pile of covering cards settles on the flame's own colour instead.
// AlphaReference.y is the Glow option's gain on what the card adds, 1 to 1.6: the share grows with it,
// so the pile settles on one colour at every Glow level.  Picked at High (1.45), where 0.65 is the
// share: near one the cards turned into opaque balls there, and at a half the lemon was back.
#define FIRE_LOOK_COVER \
	"    current.a = 0.45 * AlphaReference.y * saturate(max(current.r, max(current.g, current.b)));\n"

// A flipbook billboard that is no fire (FIRE_LOOK_FLIPBOOK).  Sixteen frames over a smoke's five
// seconds are three a second, and a card that swaps one for the next jerks.  The second coordinate
// set's v is the same for the whole card and packs, as eight times a whole number plus the flipbook's
// log2 frames a side, the cells from this frame to the next (across + 16 plus 32 times down + 16),
// and in its fraction how far the card has turned, 0.01 + 0.98 * turned
// (W3DParticleSys.cpp, flipbookTurn).  The step is the same at every corner, so a mirrored card needs
// nothing more and the second sample takes the mip the first did.
#define FIRE_LOOK_FLIPBOOK_STEP \
	"    float flipbook_turned = saturate((frac(input.TexCoord1.y) - 0.01) / 0.98);\n" \
	"    uint flipbook_packed = (uint)input.TexCoord1.y;\n" \
	"    float2 flipbook_cells = float2((float)((flipbook_packed >> 3) & 31u), (float)(flipbook_packed >> 8)) - 16.0;\n" \
	"    float2 flipbook_step = flipbook_cells / (float)(1u << (flipbook_packed & 7u));\n"
#define FIRE_LOOK_FLIPBOOK_SAMPLE \
	"    texel = lerp(texel, Texture0.Sample(Sampler0, input.TexCoord0 + flipbook_step), flipbook_turned);\n"

// The constant block's fields for it, declared after SkyUp: DX11BackendClass::PixelConstantBlock.
// The soft particles' field closes it, so a program that fades declares the whole block.
#define VOLUMETRIC_CONSTANTS \
	"    float4 VolumeParameters;\n" \
	"    row_major float4x4 WorldFromClip;\n" \
	"    float4 HeadlightParameters;\n" \
	"    float4 HeadlightPosition[" HEADLIGHT_SLOTS_TEXT "];\n" \
	"    float4 HeadlightDirection[" HEADLIGHT_SLOTS_TEXT "];\n" \
	"    float4 BlastLightParameters;\n" \
	"    float4 BlastLightPosition[" BLAST_LIGHT_SLOTS_TEXT "];\n" \
	"    float4 BlastLightDiffuse[" BLAST_LIGHT_SLOTS_TEXT "];\n" \
	"    float4 BlastLightAmbient[" BLAST_LIGHT_SLOTS_TEXT "];\n" \
	"    float4 SoftParticleDepth;\n"

// The per-object looks (CombinerDescription::DrawEffect), Direct3D 11 only, declared after the
// whole block above: DrawEffectParameters is its last field.  x is seconds on the wall clock, y a
// strength (the detector's pulse for the two stealth looks), z a seed from the object's id so two
// buildings do not flicker in step.  The two stealth looks take z as the object's foot in world z
// and w packed, stealth_unpack's fade + 2 * over paint + 4 * front + 16 * height in whole
// world units (chooseDrawEffect in W3DScene.cpp packs it).  The surface is taken
// back to the world through WorldFromClip the way the headlights take it, and faces the eye.  The
// cloak reads the scene as it stood before the translucent objects went in, at t8, by pixel.
#define DRAW_EFFECT_CONSTANTS \
	"    float4 DrawEffectParameters;\n"

// The stealth looks' w, as stealth_unpack reads it: height in whole world units (at least 1), the
// front (STEALTH_FRONT_*), whether the heat's far end is paint (for the cloak: a unit, which keeps
// a ghost of its paint), and the fade 0 to 1.  Every part
// below 16 but the height, so a float keeps the fade to a 4000 unit height.
enum
{
	STEALTH_FRONT_WIND = 0,		///< coming out of the cloak, own or an enemy out of hiding
	STEALTH_FRONT_SWEEP = 1,	///< the heat a detector shows
	STEALTH_FRONT_RIPPLE = 2	///< going into the cloak
};

inline float CombinerShader_Pack_Stealth(int height, int front, bool paint, float fade)
{
	if (height < 1) height = 1;
	if (front < 0) front = 0;
	if (front > 2) front = 2;
	if (!(fade > 0.0f)) fade = 0.0f;
	if (fade > 1.0f) fade = 1.0f;
	return 16.0f * (float)height + 4.0f * (float)front + (paint ? 2.0f : 0.0f) + fade;
}

// The cloak's coverage in the sun's map reads only the caster's numbers; it needs no scene texture.
#define CLOAK_SHADOW_SAMPLING \
	"/* Own stealthed unit drawn into the sun's map.  A depth map holds a caster or not, so the\n" \
	"   cloaked one keeps a share of its texels and the receiving filter, which averages a square of\n" \
	"   taps over several texels, turns that share into a shadow that strength.  w is twice the\n" \
	"   share: all of it as the fade starts, nothing at its end, where the caster is left out of\n" \
	"   the map whole.  Which texels stay is interleaved\n" \
	"   gradient noise on the texel's place in the world (xy, the box's corner in texels, the map's\n" \
	"   y running down), not an ordered four by four pattern, whose lit square grid showed inside\n" \
	"   the shadow at close zoom while the share moved; a texel turns once and holds still as the\n" \
	"   box steps with the camera. */\n" \
	"float4 effect_cloak_shadow(float4 current, float4 position)\n" \
	"{\n" \
	"    float2 texel = floor(position.xy) * float2(1.0, -1.0) + DrawEffectParameters.xy;\n" \
	"    float keep = frac(52.9829189 * frac(dot(texel, float2(0.06711056, 0.00583715))));\n" \
	"    clip(DrawEffectParameters.w * 0.5 - keep);\n" \
	"    return current;\n" \
	"}\n" \
	"\n"

// The noise every look is made of, on its own for a draw that wears only paint: it reads no constant,
// which a frame without shadows does not declare.
#define EFFECT_NOISE_SAMPLING \
	"float effect_hash(float3 p)\n" \
	"{\n" \
	"    return frac(sin(dot(p, float3(12.9898, 78.233, 37.719))) * 43758.5453);\n" \
	"}\n" \
	"\n" \
	"float effect_noise(float3 p)\n" \
	"{\n" \
	"    float3 i = floor(p);\n" \
	"    float3 f = frac(p);\n" \
	"    f = f * f * (3.0 - 2.0 * f);\n" \
	"    float a = lerp(effect_hash(i), effect_hash(i + float3(1, 0, 0)), f.x);\n" \
	"    float b = lerp(effect_hash(i + float3(0, 1, 0)), effect_hash(i + float3(1, 1, 0)), f.x);\n" \
	"    float c = lerp(effect_hash(i + float3(0, 0, 1)), effect_hash(i + float3(1, 0, 1)), f.x);\n" \
	"    float d = lerp(effect_hash(i + float3(0, 1, 1)), effect_hash(i + float3(1, 1, 1)), f.x);\n" \
	"    return lerp(lerp(a, b, f.y), lerp(c, d, f.y), f.z);\n" \
	"}\n" \
	"\n"

#define EFFECT_SURFACE_SAMPLING \
	"void effect_surface(float4 position, out float3 world, out float3 surface, out float facing)\n" \
	"{\n" \
	"    float2 ndc = float2(position.x * ShadowViewport.x * 2.0 - 1.0,\n" \
	"                        1.0 - position.y * ShadowViewport.y * 2.0);\n" \
	"    float4 at = mul(float4(ndc, position.z, 1.0), WorldFromClip);\n" \
	"    world = at.xyz / at.w;\n" \
	"    float4 eye = mul(float4(ndc, 0.0, 1.0), WorldFromClip);\n" \
	"    float3 to_eye = normalize(eye.xyz / eye.w - world);\n" \
	"    float3 across = cross(ddx(world), ddy(world));\n" \
	"    surface = across * rsqrt(max(dot(across, across), 1e-20));\n" \
	"    if (dot(surface, to_eye) < 0.0) surface = -surface;\n" \
	"    facing = saturate(dot(surface, to_eye));\n" \
	"}\n" \
	"\n"

#define DRAW_EFFECT_SAMPLING \
	"Texture2D SceneColour : register(t8);\n" \
	"\n" \
	EFFECT_NOISE_SAMPLING \
	EFFECT_SURFACE_SAMPLING \
	"/* Out of power.  The colour drains to a cold grey and sags, the brightest texels, which on\n" \
	"   this art are the windows, lamps and beacons, go out, and now and then the whole building\n" \
	"   blinks dark or the lights catch for a moment.  A few points on the walls short out in\n" \
	"   blue-white for a sixth of a second each, past white so the bloom finds them. */\n" \
	"float4 effect_outage(float4 current, float4 position)\n" \
	"{\n" \
	"    float3 world; float3 surface; float facing;\n" \
	"    effect_surface(position, world, surface, facing);\n" \
	"    float t = DrawEffectParameters.x;\n" \
	"    float seed = DrawEffectParameters.z;\n" \
	"    float grey = dot(current.rgb, float3(0.299, 0.587, 0.114));\n" \
	"    float3 cold = grey * float3(0.80, 0.88, 1.0);\n" \
	"    float stutter = effect_hash(float3(floor(t * 7.0 + seed * 31.0), seed * 97.0, 1.0));\n" \
	"    float sag = 0.45 + 0.08 * sin(t * 1.7 + seed * 6.2832);\n" \
	"    float dip = (stutter > 0.82) ? 0.3 : 1.0;\n" \
	"    float relit = (stutter > 0.95) ? 1.0 : 0.0;\n" \
	"    float lamp = smoothstep(0.42, 0.8, max(current.r, max(current.g, current.b)));\n" \
	"    float3 dark = cold * sag * dip * (1.0 - 0.95 * lamp * (1.0 - relit)) + relit * lamp * current.rgb * 0.8;\n" \
	"    float3 cell = floor(world * 0.125);\n" \
	"    float3 inside = frac(world * 0.125) - 0.5;\n" \
	"    float slot = floor(t * 8.0 + seed * 7.0);\n" \
	"    float live = step(0.985, effect_hash(cell + float3(slot * 1.31, seed * 13.0, 0.0)));\n" \
	"    float3 point_at = float3(effect_hash(cell + 3.1), effect_hash(cell + 5.7), effect_hash(cell + 7.3)) - 0.5;\n" \
	"    float3 off = inside - point_at * 0.6;\n" \
	"    float spark = live * saturate(1.0 - length(off - surface * dot(off, surface)) * 2.5);\n" \
	"    float crackle = 0.6 + 0.4 * effect_hash(float3(floor(t * 40.0), cell.x, cell.y));\n" \
	"    current.rgb = lerp(current.rgb, dark, DrawEffectParameters.y)\n" \
	"        + spark * spark * crackle * saturate(grey * 8.0) * float3(4.0, 5.0, 6.5);\n" \
	"    return current;\n" \
	"}\n" \
	"\n" \
	"/* Caught by an EMP.  The surface dims a little towards blue and thin lines of current crawl\n" \
	"   over it: two bands of moving noise at two sizes, strobing, with a cold rim on top. */\n" \
	"float4 effect_emp(float4 current, float4 position)\n" \
	"{\n" \
	"    float3 world; float3 surface; float facing;\n" \
	"    effect_surface(position, world, surface, facing);\n" \
	"    float t = DrawEffectParameters.x;\n" \
	"    float seed = DrawEffectParameters.z;\n" \
	"    float grey = dot(current.rgb, float3(0.299, 0.587, 0.114));\n" \
	"    float3 base = lerp(current.rgb, grey * float3(0.70, 0.80, 1.0), 0.65) * 0.6;\n" \
	"    float wide = effect_noise(world * 0.11 + float3(seed * 17.0, 0.0, t * 1.6));\n" \
	"    float fine = effect_noise(world * 0.29 - float3(0.0, t * 2.3, seed * 9.0));\n" \
	"    float line_wide = saturate(1.0 - abs(wide - 0.5) * 16.0);\n" \
	"    float line_fine = saturate(1.0 - abs(fine - 0.5) * 24.0);\n" \
	"    float strobe = 0.35 + 0.65 * step(0.25, effect_hash(float3(floor(t * 24.0), seed * 41.0, 2.0)));\n" \
	"    float arc = (line_wide * line_wide + 0.8 * line_fine * line_fine) * strobe;\n" \
	"    float rim = pow(1.0 - facing, 2.0) * (0.6 + 0.4 * sin(t * 37.0 + seed * 6.2832));\n" \
	"    float hum = 0.08 + 0.05 * sin(t * 11.0 + seed * 6.2832);\n" \
	"    current.rgb = base + (arc * 4.0 + rim * 0.9 + hum) * float3(0.45, 0.72, 1.0) * DrawEffectParameters.y;\n" \
	"    return current;\n" \
	"}\n" \
	"\n" \
	"/* The stealth fades' shape, for the cloak and the heat alike.  w is stealth_unpack's pack: the\n" \
	"   fade, whether the far end of a heat fade is the unit's own paint rather than nothing, the\n" \
	"   front (0 wind, 1 sweep, 2 ripple) and the unit's height; z is its foot. */\n" \
	"void stealth_unpack(out float fade, out float paint, out float look, out float height)\n" \
	"{\n" \
	"    float w = DrawEffectParameters.w;\n" \
	"    height = floor(w / 16.0);\n" \
	"    w -= height * 16.0;\n" \
	"    look = floor(w / 4.0);\n" \
	"    w -= look * 4.0;\n" \
	"    paint = step(1.5, w);\n" \
	"    fade = saturate(w - 2.0 * paint);\n" \
	"}\n" \
	"\n" \
	"/* When a pixel turns during a fade, 0 first and 1 last.  Wind, a unit coming out of its cloak:\n" \
	"   two sizes of noise stretched along a fixed wind and blown down it, so the paint comes back in\n" \
	"   streaks that drift.  Sweep, the heat: the height up the unit, foot to top, with a little noise\n" \
	"   so the line is not ruled.  Ripple, a unit going into its cloak: broad slow blobs leaning\n" \
	"   bottom up, stretched about its middle: the noise sits close to a half, and unstretched every\n" \
	"   pixel turned in the middle fifth of the fade, which stood still and then snapped.  All in world\n" \
	"   units and slow, so nothing fizzes. */\n" \
	"float stealth_front(float3 world, float t, float look, float height)\n" \
	"{\n" \
	"    float rise = saturate((world.z - DrawEffectParameters.z) / max(height, 1.0));\n" \
	"    float front = 0.0;\n" \
	"    if (look < 0.5) {\n" \
	"        float along = dot(world, float3(0.83, 0.47, 0.30));\n" \
	"        float3 q = float3(along * 0.05 - t * 0.7, dot(world.xy, float2(-0.49, 0.87)) * 0.16, world.z * 0.16);\n" \
	"        float n = 0.65 * effect_noise(q) + 0.35 * effect_noise(q * 2.7 + 11.3);\n" \
	"        front = (n - 0.2) * 1.65 + (rise - 0.5) * 0.25;\n" \
	"    } else if (look < 1.5) {\n" \
	"        front = rise * 0.88 + 0.12 * effect_noise(world * 0.21 + float3(0.0, 0.0, -t * 0.8));\n" \
	"    } else {\n" \
	"        front = 0.7 * effect_noise(world * 0.07 + float3(t * 0.15, 0.0, t * 0.1)) + 0.3 * rise;\n" \
	"        front = (front - 0.5) * 1.8 + 0.5;\n" \
	"    }\n" \
	"    return saturate(front);\n" \
	"}\n" \
	"\n" \
	"/* The fade read against the front: state 0 is the near end, 1 the far end, edge the band round\n" \
	"   the front and ahead how far past it the fade stands.  The fade is stretched by the band so\n" \
	"   both ends draw no edge. */\n" \
	"void stealth_edge(float front, float fade, float width, float soft, out float state, out float edge, out float ahead)\n" \
	"{\n" \
	"    ahead = fade * (1.0 + 2.0 * width) - width - front;\n" \
	"    state = smoothstep(-soft, soft, ahead);\n" \
	"    edge = saturate(1.0 - abs(ahead) / width);\n" \
	"    edge *= edge;\n" \
	"}\n" \
	"\n" \
	"/* Own stealthed unit, seen through like thin bent glass, and the bend is what you find it by.\n" \
	"   Each face leans the scene behind it the way its normal leans on the screen, so faces turned\n" \
	"   different ways show the ground shifted by different amounts and the body's shape reads even\n" \
	"   over plain sand; a slow, broad ripple swims over that and bends a flat wall across its face.\n" \
	"   The reach is three world units in pixels at the pixel's depth, never under 5 pixels at 1080\n" \
	"   so a unit at play zoom still visibly distorts, never over 4% of the screen, and the bend\n" \
	"   itself never over 2.5%.  Where the bent sample jumps away from what is straight behind (a\n" \
	"   bright roof trim pulled down over a soldier's shoulders read as a painted patch) the glass\n" \
	"   leans back to the straight sample.  Only a breath of cool grey, 3% face on and a thin rim\n" \
	"   at the outline: the glass is the refraction.  The fade is a front (stealth_front) crossing\n" \
	"   the body, own paint behind it and glass ahead.  Going in it is the ripple: a wide soft front\n" \
	"   through a grey veil half the scene, bending the scene in rings, no bright edge.  Coming out\n" \
	"   it is the wind: a quick front with a thin, dim, faintly warm edge the bloom only just\n" \
	"   catches.  A unit (w's paint bit, which the cloak never needs for its far end) also keeps a\n" \
	"   cool ghost of its own paint, a third of it breathing slowly up the body, and a pale rim: the\n" \
	"   bend alone was a few pixels on a soldier at play zoom and he was found by his health bar.\n" \
	"   Retail drew an own stealthed unit as a see-through copy of itself; this is that copy over the\n" \
	"   glass.  A building, big enough for the bend to read, stays glass.  At fade 0 the output is the\n" \
	"   paint, so going\n" \
	"   invisible matches the frame before.  A mesh that blends by its own alpha (a ghillie card, a\n" \
	"   yard emblem) is asked with two more in y and keeps that alpha, so it is glass in its own\n" \
	"   shape.  Any other is the bent scene with alpha 1: dropping alpha\n" \
	"   showed the unbent ground through a ghost, and meshes this program does not dress (additive\n" \
	"   glows, a refused scene copy) keep the stealth opacity.  Detected (the strength, 0 to 1 as the\n" \
	"   amber eases in and out), the whole body beats amber as well as its edge: a big flat building\n" \
	"   has almost no edge facing away from the eye, and with the beat on the rim alone it only turned tan.\n" \
	"   An enemy's cloak (four more in y) has no glass: the paint leaves along the front, a shimmer runs\n" \
	"   on its band, and behind it the pixel is clipped, so fade 1 is nothing at all; coming out of\n" \
	"   hiding it grows back in from nothing the same way.  An own or allied building (eight more in\n" \
	"   y, taken off first) keeps a stronger ghost: at a unit's third a base under Camo Netting read\n" \
	"   as empty sand to its own player, and read as four more it was an enemy's, clipped to nothing. */\n" \
	"float4 effect_cloak(float4 current, float4 position)\n" \
	"{\n" \
	"    float3 world; float3 surface; float facing;\n" \
	"    effect_surface(position, world, surface, facing);\n" \
	"    float t = DrawEffectParameters.x;\n" \
	"    float building = step(7.5, DrawEffectParameters.y);\n" \
	"    float strength = DrawEffectParameters.y - 8.0 * building;\n" \
	"    float enemy = step(3.5, strength);\n" \
	"    strength -= 4.0 * enemy;\n" \
	"    float own_alpha = step(1.5, strength);\n" \
	"    float detected = strength - 2.0 * own_alpha;\n" \
	"    float fade; float paint; float look; float height;\n" \
	"    stealth_unpack(fade, paint, look, height);\n" \
	"    float going = step(1.5, look);\n" \
	"    float width = lerp(0.06, 0.22, going);\n" \
	"    float glass_on; float edge; float ahead;\n" \
	"    stealth_edge(1.0 - stealth_front(world, t, look, height), fade, width, lerp(0.5, 0.8, going) * width, glass_on, edge, ahead);\n" \
	"    float wave = going * edge * sin(ahead * 45.0 - t * 7.0);\n" \
	"    float rim = pow(1.0 - facing, 3.0);\n" \
	"    float swim_x = effect_noise(world * 0.09 + float3(t * 0.35, t * 0.2, t * 0.45)) - 0.5;\n" \
	"    float swim_y = effect_noise(world * 0.09 + float3(7.3 - t * 0.3, 2.1, t * 0.4)) - 0.5;\n" \
	"    float2 screen = 1.0 / ShadowViewport.xy;\n" \
	"    float2 ndc = float2(position.x * ShadowViewport.x * 2.0 - 1.0, 1.0 - position.y * ShadowViewport.y * 2.0);\n" \
	"    float4 across = mul(float4(ndc + float2(2.0 * ShadowViewport.x, 0.0), position.z, 1.0), WorldFromClip);\n" \
	"    float4 above = mul(float4(ndc + float2(0.0, 2.0 * ShadowViewport.y), position.z, 1.0), WorldFromClip);\n" \
	"    float3 right = across.xyz / across.w - world;\n" \
	"    float3 up = above.xyz / above.w - world;\n" \
	"    float world_per_pixel = max(length(up), 1e-4);\n" \
	"    float2 lean = float2(dot(surface, right), -dot(surface, up)) / world_per_pixel;\n" \
	"    float reach = clamp(3.0 / world_per_pixel, 0.005 * screen.y, 0.04 * screen.y);\n" \
	"    float2 bend = (lean * 0.8 + float2(swim_x, swim_y) * 1.2) * reach * (glass_on + 2.5 * wave);\n" \
	"    bend *= min(1.0, 0.025 * screen.y / max(length(bend), 1e-4));\n" \
	"    int2 at = int2(clamp(position.xy + bend, float2(0.0, 0.0), screen - 1.0));\n" \
	"    float3 straight = SceneColour.Load(int3(int2(position.xy), 0)).rgb;\n" \
	"    if (enemy > 0.5) {\n" \
	"        float shimmer_edge = edge * (0.55 + 0.45 * sin(ahead * 45.0 - t * 7.0));\n" \
	"        current.rgb = lerp(current.rgb, straight, saturate(glass_on)) + shimmer_edge * float3(0.66, 0.74, 0.70);\n" \
	"        clip(max(0.5 - glass_on, edge - 0.2));\n" \
	"        return current;\n" \
	"    }\n" \
	"    float3 behind = SceneColour.Load(int3(at, 0)).rgb;\n" \
	"    behind = lerp(behind, straight, 0.2 + 0.6 * saturate(length(behind - straight) * 1.5));\n" \
	"    float3 glass = lerp(behind, float3(0.62, 0.66, 0.72), 0.03 + 0.3 * rim);\n" \
	"    float grey = dot(current.rgb, float3(0.299, 0.587, 0.114));\n" \
	"    float3 veil = lerp(lerp(grey.xxx, current.rgb, 0.4), behind, 0.5);\n" \
	"    glass = lerp(lerp(current.rgb, veil, going * saturate(2.0 * glass_on)), glass, saturate(glass_on * (1.0 + going) - going));\n" \
	"    glass += edge * (1.0 - going) * float3(0.66, 0.74, 0.70);\n" \
	"    float ghost = paint * saturate(glass_on);\n" \
	"    float shimmer = 0.5 + 0.5 * sin(world.z * 0.35 - t * 2.4);\n" \
	"    float3 ghost_rgb = lerp(grey.xxx, current.rgb, 0.45) * float3(0.86, 0.95, 1.08);\n" \
	"    glass = lerp(glass, ghost_rgb, ghost * (lerp(0.34, 0.6, building) + 0.08 * shimmer));\n" \
	"    glass += ghost * (rim * 0.55 + 0.05 * shimmer) * float3(0.70, 0.84, 0.95);\n" \
	"    float found = saturate(detected);\n" \
	"    float beat = 0.55 + 0.45 * sin(t * 6.0);\n" \
	"    float3 amber = float3(1.0, 0.55, 0.15);\n" \
	"    float lum = dot(glass, float3(0.299, 0.587, 0.114));\n" \
	"    glass = lerp(glass, amber * (0.3 + lum), found * (0.25 + 0.3 * beat)) + found * (rim * 1.2 + 0.18) * beat * amber;\n" \
	"    current.rgb = glass;\n" \
	"    current.a = lerp(1.0, current.a, own_alpha);\n" \
	"    return current;\n" \
	"}\n" \
	"\n" \
	"/* Enemy stealthed unit a detector found, seen as heat, the way the 2003 heat vision pass meant\n" \
	"   it.  The paint's own brightness runs up a thermal ramp, dark red through orange to a warm\n" \
	"   yellow that stops short of white, so bright paint keeps its detail and the shape reads; the\n" \
	"   outline burns, and one slow broad sweep climbs it.  Each\n" \
	"   sweep of the detector (the strength, one at the sweep and falling after) brightens all of\n" \
	"   it.  No fine lines: drawn a few pixels high, a zoomed out unit turned them into stripes.\n" \
	"   The heat comes and goes by the sweep, rising from the foot behind a warm band just past\n" \
	"   white.  Its far end is the unit's own paint when it is leaving or entering plain sight, and\n" \
	"   otherwise nothing: those pixels are clipped, so the heat builds out of thin air.  A structure\n" \
	"   (two more in y) keeps two thirds of its own paint under the ramp and a softer outline: a\n" \
	"   whole base in the ramp was a solid orange block that outshouted every unit on the screen.  Its\n" \
	"   sweep is more than half broad noise over the footprint: a low roof seen from above has no height\n" \
	"   for the foot-to-top line to climb, and the whole of it turned in a picture or two. */\n" \
	"float4 effect_revealed(float4 current, float4 position)\n" \
	"{\n" \
	"    float3 world; float3 surface; float facing;\n" \
	"    effect_surface(position, world, surface, facing);\n" \
	"    float t = DrawEffectParameters.x;\n" \
	"    float structure = step(1.5, DrawEffectParameters.y);\n" \
	"    float pulse = DrawEffectParameters.y - 2.0 * structure;\n" \
	"    float fade; float paint; float look; float height;\n" \
	"    stealth_unpack(fade, paint, look, height);\n" \
	"    float heat = saturate(dot(current.rgb, float3(0.299, 0.587, 0.114)) * 1.05 + 0.06);\n" \
	"    float3 ramp = lerp(float3(0.30, 0.04, 0.02), float3(0.95, 0.40, 0.08), smoothstep(0.0, 0.55, heat));\n" \
	"    ramp = lerp(ramp, float3(0.95, 0.66, 0.32), smoothstep(0.55, 1.0, heat));\n" \
	"    float rim = pow(1.0 - facing, 2.0);\n" \
	"    float sweep = smoothstep(0.9, 1.0, sin(world.z * 0.06 - t * 1.8));\n" \
	"    float gain = 0.6 + 0.35 * pulse;\n" \
	"    float3 glow = float3(1.0, 0.40, 0.12) * (rim * 0.9 + sweep * 0.35) * gain;\n" \
	"    float3 heatRgb = lerp(ramp * gain + glow, lerp(current.rgb, ramp * gain, 0.35) + glow * 0.6, structure);\n" \
	"    float shown; float edge; float ahead;\n" \
	"    float front = stealth_front(world, t, look, height);\n" \
	"    front = lerp(front, saturate((effect_noise(world * 0.045) - 0.5) * 1.8 + 0.5), 0.6 * structure);\n" \
	"    stealth_edge(front, fade, 0.09, 0.0225, shown, edge, ahead);\n" \
	"    current.rgb = lerp(current.rgb * paint, heatRgb, shown) + edge * float3(1.1, 0.52, 0.2);\n" \
	"    if (paint < 0.5)\n" \
	"        clip(max(shown - 0.5, edge - 0.3));\n" \
	"    return current;\n" \
	"}\n" \
	"\n" \
	CLOAK_SHADOW_SAMPLING

// The burn-away of a wreck, a corpse or a fallen piece of a building at the end of its death
// (chooseDrawEffect in W3DScene.cpp, the fracture debris).  Appended only to the two dissolve
// programs, after DRAW_EFFECT_SAMPLING, so no other look's text or cache key moves.  y is how far
// the burn has gone, 0 to 1; z the foot in world z and w the height, whole world units.  Two sizes
// of world-space noise, stretched about its middle (unstretched, the sum sits near a half and the
// whole body went in the middle fifth of the burn), with a fifth of the height in them, so the fire climbs: the surface chars
// first, then a thin ember line past the bloom's threshold eats it, and at 1 nothing is left.
// glow is 0 for an adding or multiplying draw (a glow card, the shroud's pass), clipped by the same
// front with no ember on its quad.
//
// The front itself, from world, t, burned, rise and glow: the dissolve's and the wreck's.  The dissolve's
// text stays what every player's shader cache is keyed by.
#define BURN_AWAY_FRONT \
	"    float n = effect_noise(world * 0.11) * 0.7 + effect_noise(world * 0.37 + 11.0) * 0.3;\n" \
	"    float order = saturate((n - 0.5) * 2.2 + 0.5);\n" \
	"    float edge = order * 0.8 + rise * 0.2 - (burned * 1.3 - 0.15);\n" \
	"    clip(edge);\n" \
	"    float ember = 1.0 - saturate(edge / 0.06);\n" \
	"    float scorch = 1.0 - saturate(edge / 0.22);\n" \
	"    float3 soot = current.rgb * lerp(1.0, 0.32, saturate(burned * 2.5)) * (1.0 - 0.75 * scorch);\n" \
	"    float flicker = 0.75 + 0.25 * sin(t * 13.0 + n * 40.0);\n" \
	"    float3 hot = lerp(float3(0.9, 0.22, 0.03), float3(1.7, 0.95, 0.4), ember * ember);\n" \
	"    current.rgb = lerp(current.rgb, soot + hot * (ember * ember * 2.2 * flicker), glow);\n" \
	"    return current;\n" \
	"}\n" \
	"\n"

#define DISSOLVE_SAMPLING \
	"float4 effect_dissolve(float4 current, float4 position, float glow)\n" \
	"{\n" \
	"    float3 world; float3 surface; float facing;\n" \
	"    effect_surface(position, world, surface, facing);\n" \
	"    float t = DrawEffectParameters.x;\n" \
	"    float burned = DrawEffectParameters.y;\n" \
	"    float rise = saturate((world.z - DrawEffectParameters.z) / max(DrawEffectParameters.w, 1.0));\n" \
	BURN_AWAY_FRONT

// The machine's own paint greyed under ash, with crisp soot patches inside a thin scorched rim; an
// edge the painter left bright stays a worn line through the soot.  paint is the texel without the
// light on it, so a wreck in the shade burns in the same places as one in the sun, and local the
// paint's own space, so the burn rides along while the hulk is thrown and slides.  x is how far it has
// burnt away, y how much snow has settled since (SNOW_ON_WRECK), z its foot in world z, w where in the
// noise this wreck burnt.
#define WRECK_SAMPLING \
	"float4 burn_away(float4 current, float4 position, float t, float burned, float foot, float height, float glow)\n" \
	"{\n" \
	"    float3 world; float3 surface; float facing;\n" \
	"    effect_surface(position, world, surface, facing);\n" \
	"    float rise = saturate((world.z - foot) / height);\n" \
	BURN_AWAY_FRONT \
	"float4 effect_wreck(float4 current, float4 position, float3 light, float3 local)\n" \
	"{\n" \
	"    float3 at = local + DrawEffectParameters.w;\n" \
	"    float burn = 0.55 * effect_noise(at * 0.17 + 4.0) + 0.27 * effect_noise(at * 0.55 + 11.0)\n" \
	"        + 0.18 * effect_noise(at * 1.9 + 3.0);\n" \
	"    float grey = dot(current.rgb, float3(0.299, 0.587, 0.114));\n" \
	"    float paint = saturate(grey / max(dot(light, float3(0.299, 0.587, 0.114)), 1.0 / 64.0));\n" \
	"    float3 ash = float3(1.02, 1.0, 0.93);\n" \
	"    float3 worn = lerp(grey * ash, current.rgb, 0.62) * 0.8;\n" \
	"    float3 scorched = lerp(worn, worn * float3(0.66, 0.52, 0.38), smoothstep(0.50, 0.56, burn));\n" \
	"    float3 soot = ash * (grey * (0.13 + 0.30 * smoothstep(0.60, 0.90, paint)));\n" \
	"    current.rgb = lerp(scorched, soot, smoothstep(0.550, 0.575, burn));\n" \
	"    [branch] if (DrawEffectParameters.x > 0.0)\n" \
	"        current = burn_away(current, position, DrawEffectParameters.x * 2.55, DrawEffectParameters.x,\n" \
	"            DrawEffectParameters.z, 14.0, 1.0);\n" \
	"    return current;\n" \
	"}\n" \
	"\n"

// What the weather and the hurt laid on the art's own paint (CombinerDescription::Paint), worked out on
// the texel without its light and before the shade.  local is the paint's own space
// (VertexPipelineDescription::PaintSpace), so neither crawls over a moving machine and both turn with a
// turret; up is how far the surface looks at the sky.  No constant is read, so instances stay one draw.
//
// Snow lies on what looks up, thinner where the wind took it: none in a hole or a grille, which are the
// near black texels, and a tenth on vivid paint, which is the house colour, a loud skin and embers.
// look is how much of the noise it covers, how thick at most, and the slope it starts and is whole at.
#define PAINT_SAMPLING \
	"float4 paint_snow(float3 local, float up, float3 paint, float4 look, float grain)\n" \
	"{\n" \
	"    float drift = 1.0;\n" \
	"    float lies = smoothstep(look.z, look.w, up) * look.y;\n" \
	"    [branch] if (lies > 0.0)\n" \
	"        drift = 0.65 * effect_noise(local * grain + 21.0) + 0.35 * effect_noise(local * grain * 5.5 + 8.0);\n" \
	"    lies *= smoothstep(0.94 - look.x, 1.06 - look.x, drift);\n" \
	"    lies *= smoothstep(0.02, 0.06, dot(paint, float3(0.299, 0.587, 0.114)));\n" \
	"    lies *= 1.0 - 0.9 * smoothstep(0.4, 0.9, max(max(paint.r, paint.g), paint.b) - min(min(paint.r, paint.g), paint.b));\n" \
	"    return float4(float3(0.80, 0.83, 0.88) * (0.86 + 0.2 * drift), lies);\n" \
	"}\n" \
	"\n" \
	"/* A hurt building's soot and cracks.  hurt is the brightness and the colour left, how much more or\n" \
	"   less than the noise's half has burnt, and the width of a crack.  The paving round it is only\n" \
	"   stained, and vivid paint keeps two thirds of itself: whose building it is still has to be read.\n" \
	"   ponytail: the soot lies where the noise puts it and not round the fires, whose places no draw\n" \
	"   carries; bake them into the derived model if that is missed. */\n" \
	"float3 paint_hurt(float3 local, float up, float3 paint, float4 hurt)\n" \
	"{\n" \
	"    float grey = dot(paint, float3(0.299, 0.587, 0.114));\n" \
	"    float3 ash = float3(1.02, 1.0, 0.93);\n" \
	"    float coarse = effect_noise(local * 0.075 + 4.0);\n" \
	"    float burn = 0.6 * coarse + 0.27 * effect_noise(local * 0.31 + 11.0) + 0.13 * effect_noise(local * 1.3 + 3.0) + hurt.z;\n" \
	"    float seam = abs(effect_noise(local * 0.21 + 31.0) + 0.22 * effect_noise(local * 0.9 + 5.0) - 0.61);\n" \
	"    float cracked = (1.0 - smoothstep(hurt.w * 0.5, hurt.w, seam)) * smoothstep(0.42, 0.55, coarse);\n" \
	"    float3 worn = lerp(grey * ash, paint, hurt.y) * (hurt.x * (1.0 - 0.62 * cracked));\n" \
	"    float3 scorched = lerp(worn, worn * float3(0.70, 0.62, 0.53), smoothstep(0.46, 0.55, burn));\n" \
	"    float3 soot = ash * (grey * (0.17 + 0.25 * smoothstep(0.60, 0.90, grey)));\n" \
	"    float paving = smoothstep(0.90, 0.98, up) * (1.0 - smoothstep(1.5, 3.0, local.z));\n" \
	"    float black = lerp(smoothstep(0.545, 0.60, burn) * 0.92, smoothstep(0.50, 0.80, burn) * 0.85, paving);\n" \
	"    float vivid = smoothstep(0.4, 0.9, max(max(paint.r, paint.g), paint.b) - min(min(paint.r, paint.g), paint.b));\n" \
	"    return lerp(lerp(scorched, soot, black), paint, 0.65 * vivid);\n" \
	"}\n" \
	"\n"
#define SNOW_ON_MACHINE "float4(0.50, 0.84, 0.50, 0.84), 0.34"
#define SNOW_ON_BUILDING "float4(0.52, 0.92, 0.45, 0.80), 0.11"
// A wreck still warm from its fire takes little, a cold one more than a machine that drives.
#define SNOW_ON_WRECK "lerp(float4(0.30, 0.45, 0.62, 0.90), float4(0.56, 0.86, 0.50, 0.84), DrawEffectParameters.y), 0.34"
#define SOOT_ON_HURT "float4(0.94, 0.88, -0.13, 0.012)"
#define SOOT_ON_RUIN "float4(0.86, 0.70, -0.055, 0.018)"

// SHADOW_APPLY with the smoke in it.  A particle takes the shade whatever its own brightness: the
// threshold is there for ground under the shroud, and on smoke it tied the shade to the colour, so
// the fire's glow, lifting a dark plume over the threshold, made it take more shade and go darker.
// The headlights and the blasts come after the shade: a shadow is the sun's, and a lamp shines into
// it.
#define VOLUMETRIC_SHADOW_APPLY SHADOW_LIT \
	"    if (VolumeParameters.z > 0.5) shadow_lit = 1.0;\n" \
	"    current.rgb *= lerp(1.0, light_reaching(input.Position), shadow_lit);\n" \
	"    float3 lamp_gain = headlight_reaching(input.Position) + blast_reaching(input.Position);\n" \
	"    current.rgb = saturate(current.rgb * (1.0 + lamp_gain));\n"

// The HLSL for one description, or false when the description names an operation or an argument
// this does not generate.  A refusal is not a failure: the caller keeps the fixed-function path for
// that draw, which is the only reason an unmeasured operation is safe to meet at run time.
// Which profile the generated text is for.  ps_2_0 and ps_4_0 are not the same language: a sampler
// is a sampler2D read with tex2D in one and a Texture2D beside a SamplerState read with Sample in
// the other, the output semantic is COLOR against SV_Target, and the texture factor is a constant
// register against a constant buffer.  The arithmetic between them is the same text.
//
// SDL3_GPU is the D3D11 text with its bindings rewritten for SDL3's GPU API (sdl3target.h): what the
// Metal and Vulkan backend compiles through glslang and SPIRV-Cross (decision 4).
enum CombinerShaderTarget
{
	COMBINER_SHADER_TARGET_D3D9,
	COMBINER_SHADER_TARGET_D3D11,
	COMBINER_SHADER_TARGET_SDL3_GPU
};

bool CombinerShader_Generate(const CombinerDescription & description, CombinerShaderTarget target,
	std::string & hlsl);

// The description two draws share iff they can share a compiled shader.  Stages past StageCount are
// zeroed, so two descriptions that differ only in a stage nobody reads compare equal.
std::string CombinerShader_Key(const CombinerDescription & description);

// The alpha test and the fog written into the program, applied to a float4 named current in the
// order the D3D9 pipeline applies them.  Public because a hand-written pixel program has to apply
// them too: D3D9 does both around a bound pixel shader and D3D11 does neither.  False when the
// comparison function is not one this writes.
bool CombinerShader_Append_Pixel_Pipeline(const PixelPipelineDescription & pipeline,
	std::string & hlsl);

// The same two, as the part of a key they account for.  Two draws differing in either are two
// programs on the D3D11 profile whatever else they share.
std::string CombinerShader_Pipeline_Key(const PixelPipelineDescription & pipeline);

#endif

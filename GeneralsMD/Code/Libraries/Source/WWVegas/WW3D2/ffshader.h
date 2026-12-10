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

	// D3D11 only: the draw goes into a multisampled scene with alpha to coverage on (a GREATER or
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

	// D3D11 only, and only with TerrainRelight: world-space procedural terrain materials (t12/t13).
	// Key suffix ",P".
	bool TerrainProcedural = false;

	// D3D11 only, and only with TerrainRelight: procedural road enhancement (0 off, 1 paved, 2 dirt).
	// Key suffix ",R1" / ",R2".
	unsigned char TerrainRoadMode = 0;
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
	// through the colour, for an additive one.  Initialised here for a caller that fills the rest
	// field by field.
	unsigned FireLook = 0;

	// D3D11 only: a house colour mesh under the Team Glow option (DX11BackendClass::Set_Team_Glow).  After
	// the shade the pixel gains its own hue at full brightness, worth TEAM_GLOW_GAIN, the hue's
	// saturation and how far the texel's luminance is between TEAM_GLOW_LOW and TEAM_GLOW_HIGH, then
	// the colour is scaled as one so no channel passes TEAM_GLOW_CEILING.  Initialised here for a
	// caller that fills the rest field by field.
	bool TeamGlow = false;
};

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

enum
{
	FIRE_LOOK_NONE = 0,
	FIRE_LOOK_ALPHA = 1,
	FIRE_LOOK_COLOUR = 2
};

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
	DRAW_EFFECT_COUNT = 8
};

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
// with the near reach (full strength inside it) in w, and the ambient colour.  The falloff and the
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
	"    int count = (int)BlastLightParameters.x;\n" \
	"    [loop] for (int i = 0; i < count; ++i) {\n" \
	"        float3 to = BlastLightPosition[i].xyz - world.xyz;\n" \
	"        float dist = length(to);\n" \
	"        float reach = BlastLightPosition[i].w;\n" \
	"        if (dist >= reach) continue;\n" \
	"        float inner = BlastLightDiffuse[i].w;\n" \
	"        float fall = saturate(1.0 - (dist - inner) / max(reach - inner, 0.001));\n" \
	"        float shade = saturate(dot(surface, to / max(dist, 0.001)));\n" \
	"        light += fall * (shade * BlastLightDiffuse[i].rgb + BlastLightAmbient[i].rgb);\n" \
	"    }\n" \
	"    // Straight up to a half, then a knee towards three quarters, so the lit pixel at most\n" \
	"    // brightens by 1.75: the terrain relight clamped its sum at white, and a nuke's light\n" \
	"    // uncapped took the ground to white in a few frames.  The knee is taken on the brightest\n" \
	"    // channel and the colour scaled by it, so a fire's orange stays orange as it grows.\n" \
	"    float peak = max(light.r, max(light.g, light.b));\n" \
	"    float over = max(peak - 0.5, 0.0);\n" \
	"    float held = min(peak, 0.5) + 0.25 * over / (0.25 + over);\n" \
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
// NormalLightDirection[3].x one when the light fades under water, NormalLightDiffuse[3].rgb the day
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
// The ground has no authored relief, so the terrain atlas carries a second one made from itself as a
// map loads (TerrainRelief.h): the tiles' luminance with everything wider than about 16 texels taken
// out, so a stain or a painted patch is no dent, squashed to a height in blue, and its slope per atlas
// texel in red and green, each byte 128 plus 127 times a value from -1 to 1.  It sits at t10 and is read through stage 0's sampler, the atlas's own,
// with the atlas's coordinates, so the two line up texel for texel.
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
#define TERRAIN_RELIEF_FUNCTIONS \
	"Texture2D TerrainRelief : register(t10);\n" \
	"\n" \
	"float3 terrain_relief_texel(float2 uv)\n" \
	"{\n" \
	"    uint width, height;\n" \
	"    TerrainRelief.GetDimensions(width, height);\n" \
	"    float2 across = ddx(uv);\n" \
	"    float2 down = ddy(uv);\n" \
	"    float texels = max(length(across * float2(width, height)), length(down * float2(width, height)));\n" \
	"    float wanted = " TERRAIN_RELIEF_FOOTPRINT " + " TERRAIN_RELIEF_SPREAD " * (" TERRAIN_RELIEF_FOOTPRINT " - texels);\n" \
	"    float widen = max(1.0, wanted / max(texels, 1e-6));\n" \
	"    float3 relief = (TerrainRelief.SampleGrad(Sampler0, uv, across * widen, down * widen).rgb * 255.0 - 128.0) / 127.0;\n" \
	"    return float3(relief.rg * " TERRAIN_RELIEF_SLOPE ", 0.5 + 0.5 * relief.b);\n" \
	"}\n" \
	"\n" \
	"float terrain_relief_blend(float height0, float height1, float weight)\n" \
	"{\n" \
	"    float lean = (height1 - height0) * weight * (1.0 - weight);\n" \
	"    return saturate(weight + lean);\n" \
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
	"    return float4(lerp(painted.rgb, target, ledge_zone), painted.a);\n" \
	"}\n" \
	"\n"
#define TERRAIN_RELIEF_SAMPLING \
	TERRAIN_RELIGHT_HEAD \
	TERRAIN_RELIEF_FUNCTIONS \
	TERRAIN_LEDGE_FUNCTIONS \
	"float3 terrain_relight(float4 position, float3 base, float2 relief_uv, float2 relief_slope)\n" \
	TERRAIN_RELIGHT_NORMAL \
	"    relief_slope *= 1.0 - terrain_ledge_prepare(world.xyz, grid, normal);\n" \
	"    normal = terrain_relief_bend(normal, world.xyz, relief_uv, relief_slope);\n" \
	TERRAIN_RELIGHT_LIGHT
// The two layer ground: both texels' relief, the height blend, the light from the blended slope.
// The opening then blends the two tiles by relief_weight in place of the vertex alpha.
#define TERRAIN_RELIEF_APPLY \
	"    float3 relief0 = terrain_relief_texel(input.TexCoord0);\n" \
	"    float3 relief1 = terrain_relief_texel(input.TexCoord1);\n" \
	"    float relief_weight = terrain_relief_blend(relief0.z, relief1.z, input.Diffuse.a);\n" \
	"    input.Diffuse.rgb = terrain_relight(input.Position, input.Diffuse.rgb, input.TexCoord0,\n" \
	"        lerp(relief0.xy, relief1.xy, relief_weight));\n"
#define TERRAIN_RELIEF_OPENING "terrain_ledge(lerp(texel0, texel1, relief_weight))"
// One layer (the 3-way tiles' generated programs): stage 0's texel's relief, no blend.
#define TERRAIN_RELIEF_APPLY_ONE_LAYER \
	"    float3 relief0 = terrain_relief_texel(input.TexCoord0);\n" \
	"    input.Diffuse.rgb = terrain_relight(input.Position, input.Diffuse.rgb, input.TexCoord0, relief0.xy);\n"

#define TERRAIN_PROCEDURAL_FUNCTIONS \
	"Texture2D<uint> TerrainMaterials : register(t12);\n" \
	"Texture2D<float4> TerrainMaterialPalette : register(t13);\n" \
	"Texture2D<float> TerrainSnowTrails : register(t14);\n" \
	"static float2 terrain_proc_slope = float2(0.0, 0.0);\n" \
	"\n" \
	"float3 terrain_proc_world(float4 position)\n" \
	"{\n" \
	"    float2 ndc = float2(position.x * ShadowViewport.x * 2.0 - 1.0,\n" \
	"                        1.0 - position.y * ShadowViewport.y * 2.0);\n" \
	"    float4 world = mul(float4(ndc, position.z, 1.0), WorldFromClip);\n" \
	"    return world.xyz / world.w;\n" \
	"}\n" \
	"\n" \
	"uint terrain_material_slot(float2 uv)\n" \
	"{\n" \
	"    uint mw, mh;\n" \
	"    TerrainMaterials.GetDimensions(mw, mh);\n" \
	"    if (mw == 0 || mh == 0) return 0u;\n" \
	"    int2 coord = clamp(int2(uv * float2(mw, mh)), int2(0, 0), int2(mw, mh) - 1);\n" \
	"    return TerrainMaterials.Load(int3(coord, 0));\n" \
	"}\n" \
	"\n" \
	"float terrain_proc_blend(float h0, float h1, float weight)\n" \
	"{\n" \
	"    float lean = (h1 - h0) * weight * (1.0 - weight) * 1.4;\n" \
	"    return saturate(weight + lean);\n" \
	"}\n" \
	"\n" \
	"void terrain_sample_trail(float2 wxy, out float indent, out float berm, out float2 indent_grad)\n" \
	"{\n" \
	"    indent = 0.0;\n" \
	"    berm = 0.0;\n" \
	"    indent_grad = float2(0.0, 0.0);\n" \
	"    uint tw, th, hw, hh;\n" \
	"    TerrainSnowTrails.GetDimensions(tw, th);\n" \
	"    TerrainHeights.GetDimensions(hw, hh);\n" \
	"    if (tw > 0 && th > 0 && hw > 0 && hh > 0) {\n" \
	"        float2 nw1 = float2(terrain_value_noise(wxy * (1.0 / 9.5) + float2(13.7, 29.1)),\n" \
	"                            terrain_value_noise(wxy * (1.0 / 9.5) + float2(57.3, 11.9))) - 0.5;\n" \
	"        float2 nw2 = float2(terrain_value_noise(wxy * (1.0 / 3.4) + float2(41.2, 73.8)),\n" \
	"                            terrain_value_noise(wxy * (1.0 / 3.4) + float2(89.4, 19.6))) - 0.5;\n" \
	"        float2 warped_wxy = wxy + nw1 * 3.6 + nw2 * 1.4;\n" \
	"        float2 suv = (warped_wxy * NormalMapParameters.y + NormalMapParameters.z) / float2(hw, hh);\n" \
	"        float2 duv = float2(1.35 / (float)tw, 1.35 / (float)th);\n" \
	"        float tc = TerrainSnowTrails.SampleLevel(Sampler0, suv, 0);\n" \
	"        float tl = TerrainSnowTrails.SampleLevel(Sampler0, suv - float2(duv.x, 0.0), 0);\n" \
	"        float tr = TerrainSnowTrails.SampleLevel(Sampler0, suv + float2(duv.x, 0.0), 0);\n" \
	"        float td = TerrainSnowTrails.SampleLevel(Sampler0, suv - float2(0.0, duv.y), 0);\n" \
	"        float tu = TerrainSnowTrails.SampleLevel(Sampler0, suv + float2(0.0, duv.y), 0);\n" \
	"        indent = saturate((tc * 2.0 + tl + tr + td + tu) * (1.0 / 6.0));\n" \
	"        float nmax = max(max(tl, tr), max(td, tu));\n" \
	"        berm = smoothstep(0.06, 0.38, nmax - indent) * (1.0 - indent);\n" \
	"        indent_grad = float2(tr - tl, tu - td);\n" \
	"    }\n" \
	"}\n" \
	"\n" \
	"float4 terrain_grass_blade_scatter(float2 wxy, float scale, float swirl)\n" \
	"{\n" \
	"    float2 p = wxy * scale;\n" \
	"    float2 ip = floor(p);\n" \
	"    float2 fp = p - ip;\n" \
	"    float best_h = 0.0;\n" \
	"    float best_hue = 0.5;\n" \
	"    float2 best_grad = float2(0.0, 0.0);\n" \
	"    [loop] for (int dy = -1; dy <= 1; ++dy) {\n" \
	"        [loop] for (int dx = -1; dx <= 1; ++dx) {\n" \
	"            int2 cell = int2(ip) + int2(dx, dy);\n" \
	"            float h1 = terrain_hash(cell * 3 + int2(13, 29));\n" \
	"            float h2 = terrain_hash(cell * 3 + int2(53, 79));\n" \
	"            float h3 = terrain_hash(cell * 5 + int2(97, 37));\n" \
	"            float2 center = float2(dx, dy) + float2(h1, h2) * 0.84 + 0.08;\n" \
	"            float2 d = fp - center;\n" \
	"            float ang = swirl + (h3 - 0.5) * 4.4;\n" \
	"            float2 dir = float2(cos(ang), sin(ang));\n" \
	"            float2 perp = float2(-dir.y, dir.x);\n" \
	"            float along = dot(d, dir);\n" \
	"            float signed_across = dot(d, perp);\n" \
	"            float bend = abs(signed_across) - 0.14 * along * along;\n" \
	"            float len_w = saturate(1.0 - abs(along) * 1.45);\n" \
	"            float wid_w = saturate(1.0 - abs(bend) * 4.6);\n" \
	"            float tip_ramp = saturate(0.55 + along * 0.75);\n" \
	"            float bh = len_w * wid_w * (0.45 + 0.55 * tip_ramp) * (0.65 + 0.35 * h1);\n" \
	"            if (bh > best_h) {\n" \
	"                best_h = bh;\n" \
	"                best_hue = h3;\n" \
	"                best_grad = perp * (signed_across >= 0.0 ? -1.0 : 1.0) * bh + dir * (0.4 * bh);\n" \
	"            }\n" \
	"        }\n" \
	"    }\n" \
	"    return float4(best_h, best_hue, best_grad.x, best_grad.y);\n" \
	"}\n" \
	"\n" \
	"float terrain_grass_turf_fbm(float2 wxy, float2 warp)\n" \
	"{\n" \
	"    float2 q = wxy + warp;\n" \
	"    float2 a = float2(dot(q, float2(0.8660, 0.5000)), dot(q, float2(-0.5000, 0.8660)));\n" \
	"    float2 b = float2(dot(q, float2(0.4226, -0.9063)), dot(q, float2(0.9063, 0.4226)));\n" \
	"    float n0 = terrain_value_noise(a * (1.0 / 16.0) + float2(11.3, 29.1));\n" \
	"    float n1 = terrain_value_noise(b * (1.0 / 6.8) + float2(43.8, 17.5));\n" \
	"    float n2 = terrain_value_noise(a * (1.0 / 3.1) + float2(71.2, 53.6));\n" \
	"    return 0.45 * n0 + 0.35 * n1 + 0.20 * n2;\n" \
	"}\n" \
	"\n" \
	"void terrain_proc_grass(uint slot, float2 wxy, float fw, float tr_indent, float tr_berm, float2 tr_grad, out float3 col, out float h, out float2 slope)\n" \
	"{\n" \
	"    float4 p0 = TerrainMaterialPalette.Load(int3(0, slot, 0));\n" \
	"    float4 p1 = TerrainMaterialPalette.Load(int3(1, slot, 0));\n" \
	"    float4 p2 = TerrainMaterialPalette.Load(int3(2, slot, 0));\n" \
	"    float4 p3 = TerrainMaterialPalette.Load(int3(3, slot, 0));\n" \
	"    float3 dark_rgb = p0.rgb;\n" \
	"    float3 mid_rgb = p1.rgb;\n" \
	"    float dry_amount = p1.a;\n" \
	"    float3 light_rgb = p2.rgb;\n" \
	"    float contrast = p2.a;\n" \
	"    float3 soil_rgb = p3.rgb;\n" \
	"    float2 r1 = float2(dot(wxy, float2(0.8660, 0.5000)), dot(wxy, float2(-0.5000, 0.8660)));\n" \
	"    float2 r2 = float2(dot(wxy, float2(0.4226, -0.9063)), dot(wxy, float2(0.9063, 0.4226)));\n" \
	"    float2 r3 = float2(dot(wxy, float2(-0.7660, 0.6428)), dot(wxy, float2(-0.6428, -0.7660)));\n" \
	"    float macro_a = terrain_value_noise(r1 * (1.0 / 125.0) + float2(7.1, 13.4));\n" \
	"    float macro_b = terrain_value_noise(r2 * (1.0 / 46.0) + float2(31.7, 5.9));\n" \
	"    float macro_dry = terrain_value_noise(r3 * (1.0 / 68.0) + float2(19.2, 47.6));\n" \
	"    float field_tone = 0.55 * macro_a + 0.45 * macro_b;\n" \
	"    float fade_clump = smoothstep(8.0, 1.6, fw);\n" \
	"    float fade_blade1 = smoothstep(3.6, 0.50, fw);\n" \
	"    float fade_blade2 = smoothstep(1.8, 0.25, fw);\n" \
	"    float2 warp = float2(macro_b - 0.5, macro_a - 0.5) * 6.5;\n" \
	"    float turf_raw = terrain_grass_turf_fbm(wxy, warp);\n" \
	"    float turf = lerp(0.5, turf_raw, fade_clump);\n" \
	"    float swirl = (macro_b - 0.5) * 3.14159 + (turf_raw - 0.5) * 2.4;\n" \
	"    float4 b1 = terrain_grass_blade_scatter(wxy, 0.58, swirl);\n" \
	"    float4 b2 = terrain_grass_blade_scatter(wxy + float2(17.3, 9.1), 1.12, swirl + 1.1);\n" \
	"    float blade_h = lerp(0.35, max(b1.x, b2.x * 0.85), fade_blade1);\n" \
	"    float blade_hue = lerp(b1.y, b2.y, step(b1.x, b2.x * 0.85));\n" \
	"    float2 blade_g = lerp(b1.zw, b2.zw, step(b1.x, b2.x * 0.85));\n" \
	"    blade_h *= (1.0 - tr_indent * 0.65);\n" \
	"    float fine_grain = terrain_value_noise(r3 * 1.45 + float2(83.1, 19.7) + warp * 0.25);\n" \
	"    float grit = lerp(0.0, (fine_grain - 0.5) * 0.26, fade_blade2);\n" \
	"    float root_ao = lerp(1.0, 0.62 + 0.38 * saturate(turf * 0.55 + blade_h * 0.70), fade_blade1);\n" \
	"    float level = saturate(0.28 * field_tone + 0.28 * turf + 0.44 * blade_h + grit);\n" \
	"    float3 deep_rgb = dark_rgb * float3(0.58, 0.64, 0.52);\n" \
	"    float3 tip_rgb = saturate(float3(light_rgb.r * 1.08, light_rgb.g * 1.12, light_rgb.b * 0.86));\n" \
	"    float3 c_lo = lerp(deep_rgb, mid_rgb, saturate(level * 2.0));\n" \
	"    float3 c_hi = lerp(mid_rgb, tip_rgb, saturate((level - 0.5) * 2.0));\n" \
	"    col = lerp(c_lo, c_hi, step(0.5, level)) * root_ao;\n" \
	"    float hue_shift = (blade_hue - 0.5) * fade_blade1 * 0.22;\n" \
	"    col = saturate(col * float3(1.0 + hue_shift, 1.0 + hue_shift * 0.35, 1.0 - hue_shift * 0.75));\n" \
	"    float soil_mask = smoothstep(0.38, 0.16, turf * 0.65 + blade_h * 0.35) * (0.40 + 0.35 * dry_amount) * fade_clump;\n" \
	"    soil_mask = saturate(soil_mask + tr_indent * 0.52);\n" \
	"    col = lerp(col, soil_rgb * 0.80, soil_mask);\n" \
	"    col *= (1.0 - tr_indent * 0.14);\n" \
	"    float dry_patch = smoothstep(0.50, 0.82, macro_dry) * dry_amount * 0.65;\n" \
	"    float3 dry_tint = float3(min(1.0, light_rgb.r * 1.12 + 0.02), light_rgb.g * 0.94, light_rgb.b * 0.68);\n" \
	"    float straw = smoothstep(0.45, 0.88, blade_h) * fade_blade1;\n" \
	"    col = lerp(col, dry_tint, saturate(dry_patch * (0.35 + 0.65 * straw) + straw * dry_amount * 0.18));\n" \
	"    float tip_glow = smoothstep(0.58, 0.92, blade_h) * fade_blade1 * (0.08 + 0.16 * contrast);\n" \
	"    col = saturate(col + tip_glow * float3(tip_rgb.r * 0.45, tip_rgb.g * 0.55, tip_rgb.b * 0.20));\n" \
	"    h = saturate(0.15 + 0.42 * turf + 0.43 * blade_h - tr_indent * 0.26 + tr_berm * 0.08);\n" \
	"    float eps = max(0.35, fw * 0.48);\n" \
	"    float h_x = terrain_grass_turf_fbm(wxy + float2(eps, 0.0), warp);\n" \
	"    float h_y = terrain_grass_turf_fbm(wxy + float2(0.0, eps), warp);\n" \
	"    slope = (float2(h_x - turf_raw, h_y - turf_raw) * (0.42 / eps) + blade_g * 0.28) * fade_blade1 - tr_grad * 0.42;\n" \
	"}\n" \
	"\n" \
	"float4 terrain_dirt_pebbles(float2 wxy, float scale, out float rim_ao)\n" \
	"{\n" \
	"    float2 p = wxy * scale;\n" \
	"    float2 ip = floor(p);\n" \
	"    float2 fp = p - ip;\n" \
	"    float best_h = 0.0;\n" \
	"    float best_tone = 0.5;\n" \
	"    float2 best_grad = float2(0.0, 0.0);\n" \
	"    rim_ao = 1.0;\n" \
	"    [loop] for (int dy = -1; dy <= 1; ++dy) {\n" \
	"        [loop] for (int dx = -1; dx <= 1; ++dx) {\n" \
	"            int2 cell = int2(ip) + int2(dx, dy);\n" \
	"            float h0 = terrain_hash(cell * 3 + int2(17, 41));\n" \
	"            if (h0 < 0.48) continue;\n" \
	"            float h1 = terrain_hash(cell * 3 + int2(61, 19));\n" \
	"            float h2 = terrain_hash(cell * 5 + int2(23, 83));\n" \
	"            float2 center = float2(dx, dy) + float2(h1, h2) * 0.76 + 0.12;\n" \
	"            float2 d = fp - center;\n" \
	"            float ang = h0 * 6.28318;\n" \
	"            float ca = cos(ang);\n" \
	"            float sa = sin(ang);\n" \
	"            float2 ld = float2(d.x * ca + d.y * sa, (-d.x * sa + d.y * ca) * (1.25 + 0.45 * h2));\n" \
	"            float rad = 0.16 + 0.16 * (h0 - 0.48) * 1.92;\n" \
	"            float dist = length(ld) / rad;\n" \
	"            float ph = saturate(1.0 - dist * dist);\n" \
	"            float ring = smoothstep(0.85, 1.15, dist) * (1.0 - smoothstep(1.15, 1.55, dist));\n" \
	"            rim_ao = min(rim_ao, 1.0 - 0.32 * ring);\n" \
	"            if (ph > best_h) {\n" \
	"                best_h = ph;\n" \
	"                best_tone = h1;\n" \
	"                best_grad = -d / max(rad, 0.05);\n" \
	"            }\n" \
	"        }\n" \
	"    }\n" \
	"    return float4(best_h, best_tone, best_grad.x, best_grad.y);\n" \
	"}\n" \
	"\n" \
	"float terrain_dirt_clods(float2 wxy, float2 warp)\n" \
	"{\n" \
	"    float2 q = wxy + warp;\n" \
	"    float2 a = float2(dot(q, float2(0.8660, 0.5000)), dot(q, float2(-0.5000, 0.8660)));\n" \
	"    float2 b = float2(dot(q, float2(0.4226, -0.9063)), dot(q, float2(0.9063, 0.4226)));\n" \
	"    float n0 = terrain_value_noise(a * (1.0 / 14.0) + float2(5.7, 19.3));\n" \
	"    float n1 = terrain_value_noise(b * (1.0 / 5.4) + float2(31.2, 11.8));\n" \
	"    float n2 = terrain_value_noise(a * (1.0 / 2.3) + float2(67.4, 41.9));\n" \
	"    float crack = 1.0 - smoothstep(0.0, 0.12, abs(n1 - 0.5));\n" \
	"    return saturate(0.42 * n0 + 0.36 * n1 + 0.22 * n2 - 0.16 * crack);\n" \
	"}\n" \
	"\n" \
	"void terrain_proc_dirt(uint slot, float2 wxy, float fw, float tr_indent, float tr_berm, float2 tr_grad, out float3 col, out float h, out float2 slope)\n" \
	"{\n" \
	"    float4 p0 = TerrainMaterialPalette.Load(int3(0, slot, 0));\n" \
	"    float4 p1 = TerrainMaterialPalette.Load(int3(1, slot, 0));\n" \
	"    float4 p2 = TerrainMaterialPalette.Load(int3(2, slot, 0));\n" \
	"    float3 dark_rgb = p0.rgb;\n" \
	"    float3 mid_rgb = p1.rgb;\n" \
	"    float3 light_rgb = p2.rgb;\n" \
	"    float contrast = p2.a;\n" \
	"    float2 r1 = float2(dot(wxy, float2(0.8660, 0.5000)), dot(wxy, float2(-0.5000, 0.8660)));\n" \
	"    float2 r2 = float2(dot(wxy, float2(0.4226, -0.9063)), dot(wxy, float2(0.9063, 0.4226)));\n" \
	"    float2 r3 = float2(dot(wxy, float2(-0.7660, 0.6428)), dot(wxy, float2(-0.6428, -0.7660)));\n" \
	"    float macro_a = terrain_value_noise(r1 * (1.0 / 115.0) + float2(13.2, 27.9));\n" \
	"    float macro_b = terrain_value_noise(r2 * (1.0 / 42.0) + float2(51.4, 9.3));\n" \
	"    float moisture = 0.58 * macro_a + 0.42 * macro_b;\n" \
	"    float fade_clod = smoothstep(8.5, 1.5, fw);\n" \
	"    float fade_pebble = smoothstep(3.2, 0.45, fw);\n" \
	"    float fade_grit = smoothstep(1.8, 0.25, fw);\n" \
	"    float2 warp = float2(macro_b - 0.5, macro_a - 0.5) * 5.2;\n" \
	"    float clod_raw = terrain_dirt_clods(wxy, warp);\n" \
	"    float clod = lerp(0.5, clod_raw, fade_clod);\n" \
	"    float ao1, ao2;\n" \
	"    float4 peb1 = terrain_dirt_pebbles(wxy, 0.34, ao1);\n" \
	"    float4 peb2 = terrain_dirt_pebbles(wxy + float2(13.7, 29.4), 0.72, ao2);\n" \
	"    float peb_h = lerp(0.0, max(peb1.x, peb2.x * 0.78), fade_pebble);\n" \
	"    float peb_tone = lerp(peb1.y, peb2.y, step(peb1.x, peb2.x * 0.78));\n" \
	"    float2 peb_g = lerp(peb1.zw, peb2.zw, step(peb1.x, peb2.x * 0.78));\n" \
	"    float peb_ao = lerp(1.0, min(ao1, ao2), fade_pebble);\n" \
	"    float grit_n = terrain_value_noise(r3 * 1.65 + float2(77.3, 19.1));\n" \
	"    float grit = lerp(0.0, (grit_n - 0.5) * 0.32, fade_grit);\n" \
	"    float level = saturate(0.34 * moisture + 0.52 * clod + 0.14 * (0.5 + grit));\n" \
	"    float3 deep_rgb = dark_rgb * 0.64;\n" \
	"    float3 dry_rgb = saturate(light_rgb * 1.08);\n" \
	"    float3 c_lo = lerp(deep_rgb, mid_rgb, saturate(level * 2.0));\n" \
	"    float3 c_hi = lerp(mid_rgb, dry_rgb, saturate((level - 0.5) * 2.0));\n" \
	"    col = lerp(c_lo, c_hi, step(0.5, level)) * peb_ao;\n" \
	"    float peb_mask = smoothstep(0.18, 0.52, peb_h);\n" \
	"    float peb_lum = dot(mid_rgb, float3(0.299, 0.587, 0.114));\n" \
	"    float3 stone_rgb = lerp(mid_rgb * 0.85, float3(peb_lum, peb_lum * 0.96, peb_lum * 0.90) * 1.28, 0.45 + 0.35 * peb_tone);\n" \
	"    col = lerp(col, saturate(stone_rgb), peb_mask * (0.55 + 0.30 * contrast) * (1.0 - tr_indent * 0.6));\n" \
	"    col = lerp(col, deep_rgb * 0.84, tr_indent * 0.40);\n" \
	"    col = lerp(col, dry_rgb, tr_berm * 0.20);\n" \
	"    h = saturate(0.18 + 0.52 * clod + 0.30 * peb_h - tr_indent * 0.30 + tr_berm * 0.10);\n" \
	"    float eps = max(0.35, fw * 0.48);\n" \
	"    float h_x = terrain_dirt_clods(wxy + float2(eps, 0.0), warp);\n" \
	"    float h_y = terrain_dirt_clods(wxy + float2(0.0, eps), warp);\n" \
	"    slope = (float2(h_x - clod_raw, h_y - clod_raw) * (0.55 / eps) + peb_g * (0.32 * peb_mask)) * fade_pebble - tr_grad * 0.68;\n" \
	"}\n" \
	"\n" \
	"float terrain_sand_ripples(float2 wxy, float2 warp, float mask, float f1, float f2)\n" \
	"{\n" \
	"    float2 q = wxy + warp;\n" \
	"    float bend1 = terrain_value_noise(q * (1.0 / 13.0) + float2(7.3, 19.1));\n" \
	"    float bend2 = terrain_value_noise(q * (1.0 / 5.5) + float2(41.2, 13.7));\n" \
	"    float phase1 = (q.x * 0.78 + q.y * 0.62) * 1.85 + 4.8 * bend1 + 1.6 * bend2;\n" \
	"    float phase2 = (q.x * 0.54 + q.y * 0.84) * 3.10 + 3.4 * bend2;\n" \
	"    float rip1 = 0.5 + 0.5 * sin(phase1);\n" \
	"    float rip2 = 0.5 + 0.5 * sin(phase2);\n" \
	"    float raw = lerp(0.5, rip1 * rip1 * 0.65 + rip2 * 0.35, f1 * 0.75 + f2 * 0.25);\n" \
	"    return lerp(0.5, raw, mask);\n" \
	"}\n" \
	"\n" \
	"float terrain_sand_drift(float2 wxy, float2 warp)\n" \
	"{\n" \
	"    float2 q = wxy + warp;\n" \
	"    float2 a = float2(dot(q, float2(0.8660, 0.5000)), dot(q, float2(-0.5000, 0.8660)));\n" \
	"    float2 b = float2(dot(q, float2(0.4226, -0.9063)), dot(q, float2(0.9063, 0.4226)));\n" \
	"    float n0 = terrain_value_noise(a * (1.0 / 22.0) + float2(13.7, 29.3));\n" \
	"    float n1 = terrain_value_noise(b * (1.0 / 8.2) + float2(53.1, 17.4));\n" \
	"    float n2 = terrain_value_noise(a * (1.0 / 3.4) + float2(71.9, 61.2));\n" \
	"    return 0.50 * n0 + 0.32 * n1 + 0.18 * n2;\n" \
	"}\n" \
	"\n" \
	"void terrain_proc_sand(uint slot, float2 wxy, float fw, float tr_indent, float tr_berm, float2 tr_grad, out float3 col, out float h, out float2 slope)\n" \
	"{\n" \
	"    float4 p0 = TerrainMaterialPalette.Load(int3(0, slot, 0));\n" \
	"    float4 p1 = TerrainMaterialPalette.Load(int3(1, slot, 0));\n" \
	"    float4 p2 = TerrainMaterialPalette.Load(int3(2, slot, 0));\n" \
	"    float3 dark_rgb = p0.rgb;\n" \
	"    float3 mid_rgb = p1.rgb;\n" \
	"    float3 light_rgb = p2.rgb;\n" \
	"    float contrast = p2.a;\n" \
	"    float2 r1 = float2(dot(wxy, float2(0.8660, 0.5000)), dot(wxy, float2(-0.5000, 0.8660)));\n" \
	"    float2 r2 = float2(dot(wxy, float2(0.4226, -0.9063)), dot(wxy, float2(0.9063, 0.4226)));\n" \
	"    float2 r3 = float2(dot(wxy, float2(-0.7660, 0.6428)), dot(wxy, float2(-0.6428, -0.7660)));\n" \
	"    float macro_a = terrain_value_noise(r1 * (1.0 / 135.0) + float2(23.1, 11.7));\n" \
	"    float macro_b = terrain_value_noise(r2 * (1.0 / 48.0) + float2(61.9, 37.4));\n" \
	"    float dune = 0.58 * macro_a + 0.42 * macro_b;\n" \
	"    float fade_drift = smoothstep(8.5, 1.5, fw);\n" \
	"    float fade_rip1 = smoothstep(3.4, 0.55, fw);\n" \
	"    float fade_rip2 = smoothstep(1.8, 0.28, fw);\n" \
	"    float fade_grain = smoothstep(2.4, 0.25, fw);\n" \
	"    float2 warp = float2(macro_b - 0.5, macro_a - 0.5) * 10.0;\n" \
	"    float drift_raw = terrain_sand_drift(wxy, warp);\n" \
	"    float drift = lerp(0.5, drift_raw, fade_drift);\n" \
	"    float rip_mask = smoothstep(0.44, 0.82, macro_b) * 0.55;\n" \
	"    float rip = terrain_sand_ripples(wxy, warp, rip_mask, fade_rip1, fade_rip2);\n" \
	"    float g1 = terrain_value_noise(r1 * 1.45 + float2(43.2, 89.7));\n" \
	"    float g2 = terrain_value_noise(r3 * 2.95 + float2(17.4, 53.8));\n" \
	"    float grain = lerp(0.0, (0.55 * g1 + 0.45 * g2 - 0.5) * 0.34, fade_grain);\n" \
	"    float speck_n = terrain_value_noise(r2 * 1.95 + float2(7.1, 31.3));\n" \
	"    float speck_mask = smoothstep(0.76, 0.90, speck_n) * fade_rip2 * 0.36;\n" \
	"    float level = saturate(0.40 * dune + 0.36 * drift + 0.14 * rip + 0.10 * 0.5 + grain);\n" \
	"    float3 trough_rgb = dark_rgb * float3(0.90, 0.86, 0.82);\n" \
	"    float3 crest_rgb = saturate(light_rgb * float3(1.05, 1.03, 0.98));\n" \
	"    float3 c_lo = lerp(trough_rgb, mid_rgb, saturate(level * 2.0));\n" \
	"    float3 c_hi = lerp(mid_rgb, crest_rgb, saturate((level - 0.5) * 2.0));\n" \
	"    col = lerp(c_lo, c_hi, step(0.5, level));\n" \
	"    float3 grit_col = lerp(dark_rgb * 0.78, light_rgb * 1.06, g1);\n" \
	"    col = lerp(col, grit_col, speck_mask);\n" \
	"    col = lerp(col, trough_rgb * 0.86, tr_indent * 0.38);\n" \
	"    col = lerp(col, crest_rgb, tr_berm * 0.22);\n" \
	"    float glint = smoothstep(0.88, 0.97, g2) * smoothstep(0.50, 0.85, drift) * (1.0 - tr_indent * 0.7) * fade_rip2 * (0.06 + 0.10 * contrast);\n" \
	"    col = saturate(col + glint * crest_rgb);\n" \
	"    h = saturate(0.24 + 0.30 * dune + 0.30 * drift + 0.16 * rip - tr_indent * 0.32 + tr_berm * 0.12);\n" \
	"    float eps = max(0.40, fw * 0.50);\n" \
	"    float h_c = 0.62 * drift_raw + 0.38 * rip;\n" \
	"    float h_x = 0.62 * terrain_sand_drift(wxy + float2(eps, 0.0), warp)\n" \
	"              + 0.38 * terrain_sand_ripples(wxy + float2(eps, 0.0), warp, rip_mask, fade_rip1, fade_rip2);\n" \
	"    float h_y = 0.62 * terrain_sand_drift(wxy + float2(0.0, eps), warp)\n" \
	"              + 0.38 * terrain_sand_ripples(wxy + float2(0.0, eps), warp, rip_mask, fade_rip1, fade_rip2);\n" \
	"    slope = float2(h_x - h_c, h_y - h_c) * (0.28 * fade_rip1 / eps) - tr_grad * 0.72;\n" \
	"}\n" \
	"\n" \
	"float terrain_snow_drifts(float2 wxy, float2 warp)\n" \
	"{\n" \
	"    float2 q = wxy + warp;\n" \
	"    float2 a = float2(dot(q, float2(0.8660, 0.5000)), dot(q, float2(-0.5000, 0.8660)));\n" \
	"    float2 b = float2(dot(q, float2(0.4226, -0.9063)), dot(q, float2(0.9063, 0.4226)));\n" \
	"    float n0 = terrain_value_noise(a * float2(1.0 / 28.0, 1.0 / 17.0) + float2(9.4, 31.2));\n" \
	"    float n1 = terrain_value_noise(b * float2(1.0 / 12.0, 1.0 / 7.5) + float2(47.1, 13.8));\n" \
	"    float n2 = terrain_value_noise(a * (1.0 / 4.2) + float2(81.5, 29.7));\n" \
	"    float pillow = smoothstep(0.15, 0.85, 0.58 * n0 + 0.42 * n1);\n" \
	"    return 0.78 * pillow + 0.22 * n2;\n" \
	"}\n" \
	"\n" \
	"void terrain_proc_snow(uint slot, float2 wxy, float fw, float indent, float berm, float2 indent_grad, out float3 col, out float h, out float2 slope)\n" \
	"{\n" \
	"    float4 p0 = TerrainMaterialPalette.Load(int3(0, slot, 0));\n" \
	"    float4 p1 = TerrainMaterialPalette.Load(int3(1, slot, 0));\n" \
	"    float4 p2 = TerrainMaterialPalette.Load(int3(2, slot, 0));\n" \
	"    float3 dark_rgb = p0.rgb;\n" \
	"    float3 mid_rgb = p1.rgb;\n" \
	"    float3 light_rgb = p2.rgb;\n" \
	"    float contrast = p2.a;\n" \
	"    float2 r1 = float2(dot(wxy, float2(0.8660, 0.5000)), dot(wxy, float2(-0.5000, 0.8660)));\n" \
	"    float2 r2 = float2(dot(wxy, float2(0.4226, -0.9063)), dot(wxy, float2(0.9063, 0.4226)));\n" \
	"    float2 r3 = float2(dot(wxy, float2(-0.7660, 0.6428)), dot(wxy, float2(-0.6428, -0.7660)));\n" \
	"    float macro_a = terrain_value_noise(r1 * (1.0 / 130.0) + float2(17.3, 41.9));\n" \
	"    float macro_b = terrain_value_noise(r2 * (1.0 / 44.0) + float2(63.2, 11.5));\n" \
	"    float bank = 0.56 * macro_a + 0.44 * macro_b;\n" \
	"    float fade_drift = smoothstep(9.0, 1.5, fw);\n" \
	"    float fade_crust = smoothstep(3.4, 0.45, fw);\n" \
	"    float fade_sparkle = smoothstep(1.6, 0.22, fw);\n" \
	"    float2 warp = float2(macro_b - 0.5, macro_a - 0.5) * 11.0;\n" \
	"    float drift_raw = terrain_snow_drifts(wxy, warp);\n" \
	"    float drift = lerp(0.5, drift_raw, fade_drift);\n" \
	"    float powder1 = terrain_value_noise(r1 * 1.35 + float2(29.1, 73.4));\n" \
	"    float powder2 = terrain_value_noise(r3 * 2.80 + float2(51.7, 19.2));\n" \
	"    float powder = lerp(0.0, (0.55 * powder1 + 0.45 * powder2 - 0.5) * 0.20, fade_crust);\n" \
	"    float level = saturate(0.36 * bank + 0.54 * drift + 0.10 * 0.5 + powder);\n" \
	"    float3 shadow_rgb = dark_rgb * float3(0.84, 0.90, 1.00);\n" \
	"    float3 crest_rgb = saturate(light_rgb * float3(1.04, 1.04, 1.02));\n" \
	"    float3 c_lo = lerp(shadow_rgb, mid_rgb, saturate(level * 2.0));\n" \
	"    float3 c_hi = lerp(mid_rgb, crest_rgb, saturate((level - 0.5) * 2.0));\n" \
	"    col = lerp(c_lo, c_hi, step(0.5, level));\n" \
	"    float3 trough_rgb = dark_rgb * float3(0.82, 0.88, 0.98);\n" \
	"    float deep_slush = smoothstep(0.75, 0.98, indent);\n" \
	"    trough_rgb = lerp(trough_rgb, dark_rgb * float3(0.74, 0.78, 0.84), deep_slush * 0.16);\n" \
	"    col = lerp(col, trough_rgb, indent * 0.30);\n" \
	"    col = lerp(col, crest_rgb, berm * 0.16);\n" \
	"    float glint_n = terrain_value_noise(r2 * 3.45 + float2(87.3, 43.1));\n" \
	"    float glint = smoothstep(0.89, 0.985, glint_n) * smoothstep(0.45, 0.82, drift) * (1.0 - indent * 0.7) * fade_sparkle * (0.10 + 0.14 * contrast);\n" \
	"    col = saturate(col + glint * float3(0.95, 0.98, 1.0));\n" \
	"    h = saturate(0.36 + 0.30 * bank + 0.34 * drift - indent * 0.24 + berm * 0.08);\n" \
	"    float eps = max(0.42, fw * 0.50);\n" \
	"    float h_x = terrain_snow_drifts(wxy + float2(eps, 0.0), warp);\n" \
	"    float h_y = terrain_snow_drifts(wxy + float2(0.0, eps), warp);\n" \
	"    slope = float2(h_x - drift_raw, h_y - drift_raw) * (0.40 * fade_crust / eps) - indent_grad * 0.52;\n" \
	"}\n" \
	"\n" \
	"float4 terrain_rock_facets(float2 wxy, float scale, out float edge_dist)\n" \
	"{\n" \
	"    float2 p = wxy * scale;\n" \
	"    float2 ip = floor(p);\n" \
	"    float2 fp = p - ip;\n" \
	"    float d1 = 8.0;\n" \
	"    float d2 = 8.0;\n" \
	"    float tone = 0.5;\n" \
	"    float2 tilt = float2(0.0, 0.0);\n" \
	"    [loop] for (int dy = -1; dy <= 1; ++dy) {\n" \
	"        [loop] for (int dx = -1; dx <= 1; ++dx) {\n" \
	"            int2 cell = int2(ip) + int2(dx, dy);\n" \
	"            float h1 = terrain_hash(cell * 3 + int2(19, 37));\n" \
	"            float h2 = terrain_hash(cell * 3 + int2(59, 83));\n" \
	"            float2 center = float2(dx, dy) + float2(h1, h2) * 0.80 + 0.10;\n" \
	"            float2 diff = center - fp;\n" \
	"            float dist = length(diff);\n" \
	"            if (dist < d1) {\n" \
	"                d2 = d1;\n" \
	"                d1 = dist;\n" \
	"                tone = h1;\n" \
	"                tilt = float2(h1 - 0.5, h2 - 0.5) * 1.4;\n" \
	"            } else if (dist < d2) {\n" \
	"                d2 = dist;\n" \
	"            }\n" \
	"        }\n" \
	"    }\n" \
	"    edge_dist = saturate(d2 - d1);\n" \
	"    float slab_h = saturate(0.25 + 0.55 * tone + 0.20 * smoothstep(0.0, 0.22, edge_dist));\n" \
	"    return float4(slab_h, tone, tilt.x, tilt.y);\n" \
	"}\n" \
	"\n" \
	"float terrain_rock_strata(float2 wxy, float2 warp)\n" \
	"{\n" \
	"    float2 q = wxy + warp;\n" \
	"    float2 a = float2(dot(q, float2(0.8660, 0.5000)), dot(q, float2(-0.5000, 0.8660)));\n" \
	"    float2 b = float2(dot(q, float2(0.4226, -0.9063)), dot(q, float2(0.9063, 0.4226)));\n" \
	"    float n0 = terrain_value_noise(a * (1.0 / 13.0) + float2(7.2, 23.8));\n" \
	"    float n1 = terrain_value_noise(b * (1.0 / 5.2) + float2(41.6, 17.3));\n" \
	"    float n2 = terrain_value_noise(a * (1.0 / 2.1) + float2(79.4, 53.1));\n" \
	"    float ridge = 1.0 - abs(2.0 * n1 - 1.0);\n" \
	"    return saturate(0.40 * n0 + 0.36 * ridge + 0.24 * n2);\n" \
	"}\n" \
	"\n" \
	"void terrain_proc_rock(uint slot, float2 wxy, float fw, float tr_indent, float tr_berm, float2 tr_grad, out float3 col, out float h, out float2 slope)\n" \
	"{\n" \
	"    float4 p0 = TerrainMaterialPalette.Load(int3(0, slot, 0));\n" \
	"    float4 p1 = TerrainMaterialPalette.Load(int3(1, slot, 0));\n" \
	"    float4 p2 = TerrainMaterialPalette.Load(int3(2, slot, 0));\n" \
	"    float3 dark_rgb = p0.rgb;\n" \
	"    float3 mid_rgb = p1.rgb;\n" \
	"    float3 light_rgb = p2.rgb;\n" \
	"    float contrast = p2.a;\n" \
	"    float2 r1 = float2(dot(wxy, float2(0.8660, 0.5000)), dot(wxy, float2(-0.5000, 0.8660)));\n" \
	"    float2 r2 = float2(dot(wxy, float2(0.4226, -0.9063)), dot(wxy, float2(0.9063, 0.4226)));\n" \
	"    float2 r3 = float2(dot(wxy, float2(-0.7660, 0.6428)), dot(wxy, float2(-0.6428, -0.7660)));\n" \
	"    float macro_a = terrain_value_noise(r1 * (1.0 / 110.0) + float2(11.4, 37.2));\n" \
	"    float macro_b = terrain_value_noise(r2 * (1.0 / 38.0) + float2(53.8, 19.6));\n" \
	"    float mineral = 0.55 * macro_a + 0.45 * macro_b;\n" \
	"    float fade_slab = smoothstep(7.5, 1.2, fw);\n" \
	"    float fade_crack = smoothstep(3.6, 0.50, fw);\n" \
	"    float fade_grit = smoothstep(1.9, 0.25, fw);\n" \
	"    float2 warp = float2(macro_b - 0.5, macro_a - 0.5) * 6.0;\n" \
	"    float strata_raw = terrain_rock_strata(wxy, warp);\n" \
	"    float strata = lerp(0.5, strata_raw, fade_slab);\n" \
	"    float edge1, edge2;\n" \
	"    float4 fac1 = terrain_rock_facets(wxy + warp * 0.35, 0.16, edge1);\n" \
	"    float4 fac2 = terrain_rock_facets(wxy + float2(19.3, 7.7) + warp * 0.2, 0.38, edge2);\n" \
	"    float crack1 = 1.0 - smoothstep(0.02, 0.13, edge1);\n" \
	"    float crack2 = 1.0 - smoothstep(0.02, 0.16, edge2);\n" \
	"    float crack = saturate(crack1 * 0.78 + crack2 * 0.42) * fade_crack;\n" \
	"    float edge_hi = smoothstep(0.11, 0.20, edge1) * (1.0 - smoothstep(0.20, 0.34, edge1)) * fade_crack;\n" \
	"    float grit_n = terrain_value_noise(r3 * 1.85 + float2(67.2, 29.4));\n" \
	"    float grit = lerp(0.0, (grit_n - 0.5) * 0.28, fade_grit);\n" \
	"    float slab_tone = lerp(0.5, 0.62 * fac1.y + 0.38 * fac2.y, fade_slab);\n" \
	"    float level = saturate(0.28 * mineral + 0.36 * strata + 0.36 * slab_tone + grit);\n" \
	"    float3 deep_rgb = dark_rgb * 0.54;\n" \
	"    float3 hi_rgb = saturate(light_rgb * 1.12);\n" \
	"    float3 c_lo = lerp(deep_rgb, mid_rgb, saturate(level * 2.0));\n" \
	"    float3 c_hi = lerp(mid_rgb, hi_rgb, saturate((level - 0.5) * 2.0));\n" \
	"    col = lerp(c_lo, c_hi, step(0.5, level));\n" \
	"    col *= (1.0 - 0.52 * crack);\n" \
	"    col = saturate(col + edge_hi * (hi_rgb - mid_rgb + 0.04) * (0.28 + 0.22 * contrast));\n" \
	"    col = lerp(col, deep_rgb * 0.88, tr_indent * 0.24);\n" \
	"    h = saturate(0.20 + 0.40 * strata + 0.40 * fac1.x - 0.30 * crack - tr_indent * 0.08);\n" \
	"    float eps = max(0.35, fw * 0.48);\n" \
	"    float h_x = terrain_rock_strata(wxy + float2(eps, 0.0), warp);\n" \
	"    float h_y = terrain_rock_strata(wxy + float2(0.0, eps), warp);\n" \
	"    slope = (float2(h_x - strata_raw, h_y - strata_raw) * (0.62 / eps) + (fac1.zw * 0.30 + fac2.zw * 0.16)) * fade_crack - tr_grad * 0.14;\n" \
	"}\n" \
	"\n" \
	"void terrain_proc_concrete(uint slot, float2 wxy, float fw, float tr_indent, float tr_berm, float2 tr_grad, out float3 col, out float h, out float2 slope)\n" \
	"{\n" \
	"    float4 p0 = TerrainMaterialPalette.Load(int3(0, slot, 0));\n" \
	"    float4 p1 = TerrainMaterialPalette.Load(int3(1, slot, 0));\n" \
	"    float4 p2 = TerrainMaterialPalette.Load(int3(2, slot, 0));\n" \
	"    float4 snow_info = TerrainMaterialPalette.Load(int3(0, 0, 0));\n" \
	"    float3 dark_rgb = p0.rgb;\n" \
	"    float3 mid_rgb = p1.rgb;\n" \
	"    float3 light_rgb = p2.rgb;\n" \
	"    float2 r1 = float2(dot(wxy, float2(0.8660, 0.5000)), dot(wxy, float2(-0.5000, 0.8660)));\n" \
	"    float2 r2 = float2(dot(wxy, float2(0.4226, -0.9063)), dot(wxy, float2(0.9063, 0.4226)));\n" \
	"    float macro_a = terrain_value_noise(r1 * (1.0 / 95.0) + float2(11.7, 29.3));\n" \
	"    float macro_b = terrain_value_noise(r2 * (1.0 / 34.0) + float2(53.2, 17.8));\n" \
	"    float stain = 0.55 * macro_a + 0.45 * macro_b;\n" \
	"    float fade_slab = smoothstep(6.0, 0.8, fw);\n" \
	"    float fade_fine = smoothstep(2.2, 0.25, fw);\n" \
	"    float2 slab_p = wxy * (1.0 / 26.0);\n" \
	"    int2 slab_id = int2(floor(slab_p));\n" \
	"    float2 slab_f = frac(slab_p);\n" \
	"    float slab_tone = terrain_hash(slab_id * 3 + int2(19, 43));\n" \
	"    float seam_x = min(slab_f.x, 1.0 - slab_f.x);\n" \
	"    float seam_y = min(slab_f.y, 1.0 - slab_f.y);\n" \
	"    float joint = (1.0 - smoothstep(0.008, 0.024, min(seam_x, seam_y))) * fade_slab;\n" \
	"    float crack_n = terrain_value_noise(r1 * (1.0 / 7.5) + float2(macro_b * 2.5, macro_a * 2.5));\n" \
	"    float crack = (1.0 - smoothstep(0.0, 0.045, abs(crack_n - 0.5))) * smoothstep(0.45, 0.78, macro_a) * fade_fine;\n" \
	"    float g1 = terrain_value_noise(r1 * 1.85 + float2(71.3, 13.7));\n" \
	"    float g2 = terrain_value_noise(r2 * 3.60 + float2(23.1, 67.9));\n" \
	"    float grit = (0.55 * g1 + 0.45 * g2 - 0.5) * 0.24 * fade_fine;\n" \
	"    float level = saturate(0.42 * stain + 0.22 * slab_tone + 0.36 * 0.5 + grit);\n" \
	"    float3 c_lo = lerp(dark_rgb * 0.82, mid_rgb, saturate(level * 2.0));\n" \
	"    float3 c_hi = lerp(mid_rgb, light_rgb * 1.06, saturate((level - 0.5) * 2.0));\n" \
	"    col = lerp(c_lo, c_hi, step(0.5, level));\n" \
	"    col *= (1.0 - 0.36 * joint - 0.28 * crack);\n" \
	"    if (snow_info.a > 0.5) {\n" \
	"        float frost = saturate(joint * 0.55 + smoothstep(0.58, 0.88, macro_b) * 0.22) * (1.0 - tr_indent * 0.7);\n" \
	"        col = lerp(col, saturate(snow_info.rgb * 0.96), frost);\n" \
	"    }\n" \
	"    col = lerp(col, dark_rgb * 0.78, tr_indent * 0.22);\n" \
	"    h = saturate(0.55 - 0.32 * joint - 0.16 * crack + grit * 0.4);\n" \
	"    float gx = (slab_f.x < 0.03 ? 1.0 : (slab_f.x > 0.97 ? -1.0 : 0.0)) * joint;\n" \
	"    float gy = (slab_f.y < 0.03 ? 1.0 : (slab_f.y > 0.97 ? -1.0 : 0.0)) * joint;\n" \
	"    slope = float2(gx, gy) * 0.35 + float2(g1 - 0.5, g2 - 0.5) * (0.16 * fade_fine) - tr_grad * 0.10;\n" \
	"}\n" \
	"\n" \
	"void terrain_proc_cobble(uint slot, float2 wxy, float fw, float tr_indent, float tr_berm, float2 tr_grad, out float3 col, out float h, out float2 slope)\n" \
	"{\n" \
	"    float4 p0 = TerrainMaterialPalette.Load(int3(0, slot, 0));\n" \
	"    float4 p1 = TerrainMaterialPalette.Load(int3(1, slot, 0));\n" \
	"    float4 p2 = TerrainMaterialPalette.Load(int3(2, slot, 0));\n" \
	"    float4 p3 = TerrainMaterialPalette.Load(int3(3, slot, 0));\n" \
	"    float4 snow_info = TerrainMaterialPalette.Load(int3(0, 0, 0));\n" \
	"    float3 dark_rgb = p0.rgb;\n" \
	"    float3 mid_rgb = p1.rgb;\n" \
	"    float3 light_rgb = p2.rgb;\n" \
	"    float3 soil_rgb = p3.rgb;\n" \
	"    float2 r1 = float2(dot(wxy, float2(0.8660, 0.5000)), dot(wxy, float2(-0.5000, 0.8660)));\n" \
	"    float macro = terrain_value_noise(r1 * (1.0 / 55.0) + float2(17.3, 41.2));\n" \
	"    float fade_stone = smoothstep(3.6, 0.45, fw);\n" \
	"    float fade_fine = smoothstep(1.8, 0.22, fw);\n" \
	"    float2 warp = (float2(terrain_value_noise(wxy * 0.08 + float2(5.1, 13.7)),\n" \
	"                          terrain_value_noise(wxy * 0.08 + float2(31.4, 7.9))) - 0.5) * 0.55;\n" \
	"    float2 bp = (wxy + warp) * float2(1.0 / 3.2, 1.0 / 2.1);\n" \
	"    float row_id = floor(bp.y);\n" \
	"    float row_shift = (frac(row_id * 0.5) > 0.25) ? 0.5 : 0.0;\n" \
	"    float2 sp = float2(bp.x + row_shift, bp.y);\n" \
	"    int2 cid = int2(floor(sp));\n" \
	"    float2 cf = frac(sp);\n" \
	"    float h1 = terrain_hash(cid * 3 + int2(11, 29));\n" \
	"    float h2 = terrain_hash(cid * 3 + int2(53, 71));\n" \
	"    float2 d_edge = min(cf, 1.0 - cf);\n" \
	"    float bevel_x = smoothstep(0.06, 0.22, d_edge.x);\n" \
	"    float bevel_y = smoothstep(0.08, 0.26, d_edge.y);\n" \
	"    float stone_mask = lerp(0.85, bevel_x * bevel_y, fade_stone);\n" \
	"    float mortar = 1.0 - stone_mask;\n" \
	"    float g1 = terrain_value_noise(r1 * 2.25 + float2(47.1, 83.2));\n" \
	"    float grit = (g1 - 0.5) * 0.20 * fade_fine;\n" \
	"    float level = saturate(0.32 * macro + 0.48 * h1 + 0.20 * stone_mask + grit);\n" \
	"    float3 c_lo = lerp(dark_rgb * 0.78, mid_rgb, saturate(level * 2.0));\n" \
	"    float3 c_hi = lerp(mid_rgb, light_rgb * 1.08, saturate((level - 0.5) * 2.0));\n" \
	"    col = lerp(c_lo, c_hi, step(0.5, level));\n" \
	"    float3 joint_col = dark_rgb * 0.52;\n" \
	"    float green_hint = saturate((mid_rgb.g - max(mid_rgb.r, mid_rgb.b)) * 8.0);\n" \
	"    if (green_hint > 0.05) {\n" \
	"        joint_col = lerp(joint_col, soil_rgb * 0.85, green_hint * 0.65);\n" \
	"    }\n" \
	"    if (snow_info.a > 0.5) {\n" \
	"        joint_col = lerp(joint_col, saturate(snow_info.rgb * 0.92), 0.65 * (1.0 - tr_indent * 0.6));\n" \
	"    }\n" \
	"    col = lerp(col, joint_col, mortar * 0.85);\n" \
	"    col = lerp(col, dark_rgb * 0.76, tr_indent * 0.26);\n" \
	"    h = saturate(0.22 + 0.56 * stone_mask + 0.22 * h2);\n" \
	"    float gx = (cf.x < 0.22 ? 1.0 : (cf.x > 0.78 ? -1.0 : 0.0)) * (1.0 - bevel_x);\n" \
	"    float gy = (cf.y < 0.26 ? 1.0 : (cf.y > 0.74 ? -1.0 : 0.0)) * (1.0 - bevel_y);\n" \
	"    slope = (float2(gx, gy) * 0.52 + float2(h1 - 0.5, h2 - 0.5) * 0.16) * fade_stone - tr_grad * 0.16;\n" \
	"}\n" \
	"\n" \
	"void terrain_proc_wood(uint slot, float2 wxy, float fw, float tr_indent, float tr_berm, float2 tr_grad, out float3 col, out float h, out float2 slope)\n" \
	"{\n" \
	"    float4 p0 = TerrainMaterialPalette.Load(int3(0, slot, 0));\n" \
	"    float4 p1 = TerrainMaterialPalette.Load(int3(1, slot, 0));\n" \
	"    float4 p2 = TerrainMaterialPalette.Load(int3(2, slot, 0));\n" \
	"    float3 dark_rgb = p0.rgb;\n" \
	"    float3 mid_rgb = p1.rgb;\n" \
	"    float3 light_rgb = p2.rgb;\n" \
	"    float fade_plank = smoothstep(4.5, 0.5, fw);\n" \
	"    float fade_grain = smoothstep(2.0, 0.22, fw);\n" \
	"    float2 pp = wxy * float2(1.0 / 16.0, 1.0 / 2.2);\n" \
	"    float plank_row = floor(pp.y);\n" \
	"    float shift = terrain_hash(int2((int)plank_row, 17));\n" \
	"    float2 lp = float2(pp.x + shift, pp.y);\n" \
	"    int2 pid = int2(floor(lp));\n" \
	"    float2 pf = frac(lp);\n" \
	"    float p_tone = terrain_hash(pid * 3 + int2(23, 59));\n" \
	"    float seam_y = 1.0 - smoothstep(0.03, 0.11, min(pf.y, 1.0 - pf.y));\n" \
	"    float seam_x = 1.0 - smoothstep(0.008, 0.025, min(pf.x, 1.0 - pf.x));\n" \
	"    float seam = saturate(seam_y + seam_x) * fade_plank;\n" \
	"    float ring_warp = terrain_value_noise(wxy * float2(0.12, 0.65) + float2(p_tone * 37.0, 11.3)) * 5.0;\n" \
	"    float grain = (0.5 + 0.5 * sin(wxy.y * 4.2 + ring_warp)) * fade_grain + (1.0 - fade_grain) * 0.5;\n" \
	"    float level = saturate(0.35 * p_tone + 0.45 * grain + 0.20 * (1.0 - seam));\n" \
	"    float3 c_lo = lerp(dark_rgb * 0.72, mid_rgb, saturate(level * 2.0));\n" \
	"    float3 c_hi = lerp(mid_rgb, light_rgb * 1.08, saturate((level - 0.5) * 2.0));\n" \
	"    col = lerp(c_lo, c_hi, step(0.5, level));\n" \
	"    col *= (1.0 - 0.55 * seam);\n" \
	"    col = lerp(col, dark_rgb * 0.80, tr_indent * 0.22);\n" \
	"    h = saturate(0.60 - 0.42 * seam + 0.12 * grain);\n" \
	"    float gy = (pf.y < 0.11 ? 1.0 : (pf.y > 0.89 ? -1.0 : 0.0)) * seam_y;\n" \
	"    slope = float2(0.0, gy) * (0.45 * fade_plank) - tr_grad * 0.12;\n" \
	"}\n" \
	"\n" \
	"void terrain_proc_material(uint slot, float2 wxy, float fw, out float3 col, out float h, out float2 slope)\n" \
	"{\n" \
	"    float tr_indent, tr_berm;\n" \
	"    float2 tr_grad;\n" \
	"    terrain_sample_trail(wxy, tr_indent, tr_berm, tr_grad);\n" \
	"    float kind = TerrainMaterialPalette.Load(int3(0, slot, 0)).a;\n" \
	"    [branch] if (kind < 1.5) {\n" \
	"        terrain_proc_grass(slot, wxy, fw, tr_indent, tr_berm, tr_grad, col, h, slope);\n" \
	"    } else [branch] if (kind < 2.5) {\n" \
	"        terrain_proc_dirt(slot, wxy, fw, tr_indent, tr_berm, tr_grad, col, h, slope);\n" \
	"    } else [branch] if (kind < 3.5) {\n" \
	"        terrain_proc_sand(slot, wxy, fw, tr_indent, tr_berm, tr_grad, col, h, slope);\n" \
	"    } else [branch] if (kind < 4.5) {\n" \
	"        terrain_proc_snow(slot, wxy, fw, tr_indent, tr_berm, tr_grad, col, h, slope);\n" \
	"    } else [branch] if (kind < 5.5) {\n" \
	"        terrain_proc_rock(slot, wxy, fw, tr_indent, tr_berm, tr_grad, col, h, slope);\n" \
	"    } else [branch] if (kind < 6.5) {\n" \
	"        terrain_proc_concrete(slot, wxy, fw, tr_indent, tr_berm, tr_grad, col, h, slope);\n" \
	"    } else [branch] if (kind < 7.5) {\n" \
	"        terrain_proc_cobble(slot, wxy, fw, tr_indent, tr_berm, tr_grad, col, h, slope);\n" \
	"    } else {\n" \
	"        terrain_proc_wood(slot, wxy, fw, tr_indent, tr_berm, tr_grad, col, h, slope);\n" \
	"    }\n" \
	"}\n" \
	"\n"

#define TERRAIN_RELIGHT_PROC_SAMPLING \
	TERRAIN_RELIGHT_HEAD \
	TERRAIN_PROCEDURAL_FUNCTIONS \
	"float3 terrain_relight(float4 position, float3 base)\n" \
	TERRAIN_RELIGHT_NORMAL \
	"    normal = normalize(normal + float3(-terrain_proc_slope.x, -terrain_proc_slope.y, 0.0));\n" \
	TERRAIN_RELIGHT_LIGHT

#define TERRAIN_RELIEF_PROC_SAMPLING \
	TERRAIN_RELIGHT_HEAD \
	TERRAIN_RELIEF_FUNCTIONS \
	TERRAIN_LEDGE_FUNCTIONS \
	TERRAIN_PROCEDURAL_FUNCTIONS \
	"float3 terrain_relight(float4 position, float3 base, float2 relief_uv, float2 relief_slope)\n" \
	TERRAIN_RELIGHT_NORMAL \
	"    float proc_ledge = terrain_ledge_prepare(world.xyz, grid, normal);\n" \
	"    relief_slope *= 1.0 - proc_ledge;\n" \
	"    normal = terrain_relief_bend(normal, world.xyz, relief_uv, relief_slope);\n" \
	"    normal = normalize(normal + float3(-terrain_proc_slope.x, -terrain_proc_slope.y, 0.0) * (1.0 - proc_ledge));\n" \
	TERRAIN_RELIGHT_LIGHT

#define TERRAIN_PROC_APPLY_TWO_LAYER \
	"    float3 proc_w = terrain_proc_world(input.Position);\n" \
	"    float proc_fw = max(length(ddx(proc_w.xy)), length(ddy(proc_w.xy)));\n" \
	"    uint proc_slot0 = terrain_material_slot(input.TexCoord0);\n" \
	"    uint proc_slot1 = terrain_material_slot(input.TexCoord1);\n" \
	"    float proc_h0 = 0.5;\n" \
	"    float proc_h1 = 0.5;\n" \
	"    float2 proc_s0 = float2(0.0, 0.0);\n" \
	"    float2 proc_s1 = float2(0.0, 0.0);\n" \
	"    if (proc_slot0 > 0u) {\n" \
	"        float3 proc_c0;\n" \
	"        terrain_proc_material(proc_slot0, proc_w.xy, proc_fw, proc_c0, proc_h0, proc_s0);\n" \
	"        texel0.rgb = proc_c0;\n" \
	"    }\n" \
	"    if (proc_slot1 > 0u) {\n" \
	"        float3 proc_c1;\n" \
	"        terrain_proc_material(proc_slot1, proc_w.xy, proc_fw, proc_c1, proc_h1, proc_s1);\n" \
	"        texel1.rgb = proc_c1;\n" \
	"    }\n" \
	"    float proc_weight = (proc_slot0 > 0u || proc_slot1 > 0u)\n" \
	"        ? terrain_proc_blend(proc_h0, proc_h1, input.Diffuse.a) : input.Diffuse.a;\n" \
	"    terrain_proc_slope = lerp(proc_s0, proc_s1, proc_weight);\n" \
	"    input.Diffuse.rgb = terrain_relight(input.Position, input.Diffuse.rgb);\n"

#define TERRAIN_PROC_RELIEF_APPLY_TWO_LAYER \
	"    float3 relief0 = terrain_relief_texel(input.TexCoord0);\n" \
	"    float3 relief1 = terrain_relief_texel(input.TexCoord1);\n" \
	"    float3 proc_w = terrain_proc_world(input.Position);\n" \
	"    float proc_fw = max(length(ddx(proc_w.xy)), length(ddy(proc_w.xy)));\n" \
	"    uint proc_slot0 = terrain_material_slot(input.TexCoord0);\n" \
	"    uint proc_slot1 = terrain_material_slot(input.TexCoord1);\n" \
	"    float2 proc_s0 = float2(0.0, 0.0);\n" \
	"    float2 proc_s1 = float2(0.0, 0.0);\n" \
	"    if (proc_slot0 > 0u) {\n" \
	"        float3 proc_c0;\n" \
	"        float proc_h0;\n" \
	"        terrain_proc_material(proc_slot0, proc_w.xy, proc_fw, proc_c0, proc_h0, proc_s0);\n" \
	"        texel0.rgb = proc_c0;\n" \
	"        relief0 = float3(0.0, 0.0, proc_h0);\n" \
	"    }\n" \
	"    if (proc_slot1 > 0u) {\n" \
	"        float3 proc_c1;\n" \
	"        float proc_h1;\n" \
	"        terrain_proc_material(proc_slot1, proc_w.xy, proc_fw, proc_c1, proc_h1, proc_s1);\n" \
	"        texel1.rgb = proc_c1;\n" \
	"        relief1 = float3(0.0, 0.0, proc_h1);\n" \
	"    }\n" \
	"    float relief_weight = terrain_relief_blend(relief0.z, relief1.z, input.Diffuse.a);\n" \
	"    terrain_proc_slope = lerp(proc_s0, proc_s1, relief_weight);\n" \
	"    input.Diffuse.rgb = terrain_relight(input.Position, input.Diffuse.rgb, input.TexCoord0,\n" \
	"        lerp(relief0.xy, relief1.xy, relief_weight));\n"

#define TERRAIN_PROC_APPLY_ONE_LAYER \
	"    float3 proc_w = terrain_proc_world(input.Position);\n" \
	"    float proc_fw = max(length(ddx(proc_w.xy)), length(ddy(proc_w.xy)));\n" \
	"    uint proc_slot0 = terrain_material_slot(input.TexCoord0);\n" \
	"    float3 proc_c0 = float3(0.0, 0.0, 0.0);\n" \
	"    if (proc_slot0 > 0u) {\n" \
	"        float proc_h0;\n" \
	"        terrain_proc_material(proc_slot0, proc_w.xy, proc_fw, proc_c0, proc_h0, terrain_proc_slope);\n" \
	"        texel0.rgb = proc_c0;\n" \
	"    }\n" \
	"    input.Diffuse.rgb = terrain_relight(input.Position, input.Diffuse.rgb);\n"

#define TERRAIN_PROC_RELIEF_APPLY_ONE_LAYER \
	"    float3 relief0 = terrain_relief_texel(input.TexCoord0);\n" \
	"    float3 proc_w = terrain_proc_world(input.Position);\n" \
	"    float proc_fw = max(length(ddx(proc_w.xy)), length(ddy(proc_w.xy)));\n" \
	"    uint proc_slot0 = terrain_material_slot(input.TexCoord0);\n" \
	"    if (proc_slot0 > 0u) {\n" \
	"        float3 proc_c0;\n" \
	"        float proc_h0;\n" \
	"        terrain_proc_material(proc_slot0, proc_w.xy, proc_fw, proc_c0, proc_h0, terrain_proc_slope);\n" \
	"        texel0.rgb = proc_c0;\n" \
	"        relief0 = float3(0.0, 0.0, proc_h0);\n" \
	"    }\n" \
	"    input.Diffuse.rgb = terrain_relight(input.Position, input.Diffuse.rgb, input.TexCoord0, relief0.xy);\n"

#define TERRAIN_PROC_PREPARE_FF \
	"    float3 proc_w = terrain_proc_world(input.Position);\n" \
	"    float proc_fw = max(length(ddx(proc_w.xy)), length(ddy(proc_w.xy)));\n" \
	"    uint proc_slot0 = terrain_material_slot(input.TexCoord0);\n" \
	"    float3 proc_c0 = float3(0.0, 0.0, 0.0);\n" \
	"    float proc_h0 = 0.5;\n" \
	"    if (proc_slot0 > 0u) {\n" \
	"        terrain_proc_material(proc_slot0, proc_w.xy, proc_fw, proc_c0, proc_h0, terrain_proc_slope);\n" \
	"    }\n"

#define TERRAIN_PROC_OPENING "lerp(texel0, texel1, proc_weight)"

#define TERRAIN_ROAD_PROC_FUNCTIONS \
	"Texture2D<float4> TerrainMaterialPalette : register(t13);\n" \
	"Texture2D<float> TerrainSnowTrails : register(t14);\n" \
	"static float2 terrain_road_slope = float2(0.0, 0.0);\n" \
	"\n" \
	"float3 terrain_road_world(float4 position)\n" \
	"{\n" \
	"    float2 ndc = float2(position.x * ShadowViewport.x * 2.0 - 1.0,\n" \
	"                        1.0 - position.y * ShadowViewport.y * 2.0);\n" \
	"    float4 world = mul(float4(ndc, position.z, 1.0), WorldFromClip);\n" \
	"    return world.xyz / world.w;\n" \
	"}\n" \
	"\n" \
	"float terrain_road_clods(float2 wxy, float2 warp)\n" \
	"{\n" \
	"    float2 q = wxy + warp;\n" \
	"    float2 a = float2(dot(q, float2(0.8660, 0.5000)), dot(q, float2(-0.5000, 0.8660)));\n" \
	"    float2 b = float2(dot(q, float2(0.4226, -0.9063)), dot(q, float2(0.9063, 0.4226)));\n" \
	"    float n0 = terrain_value_noise(a * (1.0 / 12.0) + float2(7.3, 19.1));\n" \
	"    float n1 = terrain_value_noise(b * (1.0 / 4.6) + float2(33.7, 13.4));\n" \
	"    float n2 = terrain_value_noise(a * (1.0 / 2.0) + float2(61.8, 43.2));\n" \
	"    return 0.44 * n0 + 0.34 * n1 + 0.22 * n2;\n" \
	"}\n" \
	"\n" \
	"float3 terrain_proc_road(float4 texel, float2 wxy, float fw, float mode, out float2 slope)\n" \
	"{\n" \
	"    float4 snow_info = TerrainMaterialPalette.Load(int3(0, 0, 0));\n" \
	"    float3 snow_rgb = snow_info.rgb;\n" \
	"    float has_snow = snow_info.a;\n" \
	"    float2 r1 = float2(dot(wxy, float2(0.8660, 0.5000)), dot(wxy, float2(-0.5000, 0.8660)));\n" \
	"    float2 r2 = float2(dot(wxy, float2(0.4226, -0.9063)), dot(wxy, float2(0.9063, 0.4226)));\n" \
	"    float2 r3 = float2(dot(wxy, float2(-0.7660, 0.6428)), dot(wxy, float2(-0.6428, -0.7660)));\n" \
	"    float macro_a = terrain_value_noise(r1 * (1.0 / 85.0) + float2(11.2, 23.8));\n" \
	"    float macro_b = terrain_value_noise(r2 * (1.0 / 32.0) + float2(47.6, 17.1));\n" \
	"    float fade_med = smoothstep(6.0, 1.0, fw);\n" \
	"    float fade_fine = smoothstep(2.2, 0.25, fw);\n" \
	"    float g1 = terrain_value_noise(r1 * 1.55 + float2(29.4, 71.3));\n" \
	"    float g2 = terrain_value_noise(r3 * 3.10 + float2(53.1, 19.7));\n" \
	"    float grain = (0.55 * g1 + 0.45 * g2 - 0.5) * fade_fine;\n" \
	"    float drift = 0.55 * terrain_value_noise(r1 * (1.0 / 18.0) + float2(19.3, 41.7))\n" \
	"                + 0.45 * terrain_value_noise(r2 * (1.0 / 6.5) + float2(73.1, 29.4));\n" \
	"    float tr_indent = 0.0;\n" \
	"    float tr_berm = 0.0;\n" \
	"    float2 tr_grad = float2(0.0, 0.0);\n" \
	"    uint tw, th, hw, hh;\n" \
	"    TerrainSnowTrails.GetDimensions(tw, th);\n" \
	"    TerrainHeights.GetDimensions(hw, hh);\n" \
	"    if (tw > 0 && th > 0 && hw > 0 && hh > 0) {\n" \
	"        float2 nw1 = float2(terrain_value_noise(wxy * (1.0 / 9.5) + float2(13.7, 29.1)),\n" \
	"                            terrain_value_noise(wxy * (1.0 / 9.5) + float2(57.3, 11.9))) - 0.5;\n" \
	"        float2 nw2 = float2(terrain_value_noise(wxy * (1.0 / 3.4) + float2(41.2, 73.8)),\n" \
	"                            terrain_value_noise(wxy * (1.0 / 3.4) + float2(89.4, 19.6))) - 0.5;\n" \
	"        float2 suv = ((wxy + nw1 * 3.6 + nw2 * 1.4) * NormalMapParameters.y + NormalMapParameters.z) / float2(hw, hh);\n" \
	"        float2 duv = float2(1.35 / (float)tw, 1.35 / (float)th);\n" \
	"        float tc = TerrainSnowTrails.SampleLevel(Sampler0, suv, 0);\n" \
	"        float tl = TerrainSnowTrails.SampleLevel(Sampler0, suv - float2(duv.x, 0.0), 0);\n" \
	"        float tr = TerrainSnowTrails.SampleLevel(Sampler0, suv + float2(duv.x, 0.0), 0);\n" \
	"        float td = TerrainSnowTrails.SampleLevel(Sampler0, suv - float2(0.0, duv.y), 0);\n" \
	"        float tu = TerrainSnowTrails.SampleLevel(Sampler0, suv + float2(0.0, duv.y), 0);\n" \
	"        tr_indent = saturate((tc * 2.0 + tl + tr + td + tu) * (1.0 / 6.0));\n" \
	"        float nmax = max(max(tl, tr), max(td, tu));\n" \
	"        tr_berm = smoothstep(0.06, 0.38, nmax - tr_indent) * (1.0 - tr_indent);\n" \
	"        tr_grad = float2(tr - tl, tu - td);\n" \
	"    }\n" \
	"    float3 col = texel.rgb;\n" \
	"    if (mode > 1.5) {\n" \
	"        float2 warp = float2(macro_b - 0.5, macro_a - 0.5) * 4.2;\n" \
	"        float clod_raw = terrain_road_clods(wxy, warp);\n" \
	"        float clod = lerp(0.5, clod_raw, fade_med);\n" \
	"        float luma = dot(texel.rgb, float3(0.299, 0.587, 0.114));\n" \
	"        float3 earth_base = texel.rgb * (0.78 + 0.44 * clod + 0.22 * grain);\n" \
	"        col = saturate(earth_base);\n" \
	"        if (has_snow > 0.5) {\n" \
	"            float3 slush_tint = lerp(col, snow_rgb * float3(0.48, 0.54, 0.62), 0.42);\n" \
	"            float rut_mask = 1.0 - smoothstep(0.18, 0.52, luma);\n" \
	"            float edge_snow = (1.0 - smoothstep(0.22, 0.88, texel.a)) * smoothstep(0.24, 0.70, drift);\n" \
	"            float crown_snow = (1.0 - rut_mask) * smoothstep(0.32, 0.72, drift) * 0.72;\n" \
	"            float snow_cover = saturate(edge_snow * 0.92 + crown_snow + smoothstep(0.56, 0.86, drift) * 0.30);\n" \
	"            float3 drift_snow = snow_rgb * (0.88 + 0.18 * drift + 0.08 * grain);\n" \
	"            col = lerp(slush_tint, saturate(drift_snow), snow_cover);\n" \
	"            float3 tr_trough = snow_rgb * float3(0.66, 0.74, 0.84);\n" \
	"            col = lerp(col, tr_trough, tr_indent * 0.34);\n" \
	"            col = lerp(col, saturate(snow_rgb * 1.04), tr_berm * 0.16 * snow_cover);\n" \
	"        } else {\n" \
	"            col = lerp(col, col * 0.70, tr_indent * 0.34);\n" \
	"        }\n" \
	"        float eps = max(0.38, fw * 0.48);\n" \
	"        float hx = terrain_road_clods(wxy + float2(eps, 0.0), warp);\n" \
	"        float hy = terrain_road_clods(wxy + float2(0.0, eps), warp);\n" \
	"        slope = float2(hx - clod_raw, hy - clod_raw) * (0.48 * fade_med / eps) - tr_grad * 0.52;\n" \
	"    } else {\n" \
	"        float weather = (0.55 * macro_a + 0.45 * macro_b - 0.5) * 0.10;\n" \
	"        col = saturate(texel.rgb * (1.0 + weather + grain * 0.16));\n" \
	"        if (has_snow > 0.5) {\n" \
	"            float shoulder = (1.0 - smoothstep(0.35, 0.92, texel.a)) * smoothstep(0.28, 0.72, drift) * 0.68;\n" \
	"            float frost = smoothstep(0.62, 0.88, drift) * 0.14;\n" \
	"            float sc = saturate(shoulder + frost);\n" \
	"            col = lerp(col, saturate(snow_rgb * (0.90 + 0.14 * drift)), sc);\n" \
	"            col = lerp(col, col * 0.76, tr_indent * (0.20 + 0.35 * sc));\n" \
	"        } else {\n" \
	"            col = lerp(col, col * 0.86, tr_indent * 0.22);\n" \
	"        }\n" \
	"        slope = float2(g1 - 0.5, g2 - 0.5) * (0.14 * fade_fine) - tr_grad * 0.24;\n" \
	"    }\n" \
	"    return col;\n" \
	"}\n" \
	"\n"

#define TERRAIN_RELIGHT_ROAD_SAMPLING \
	TERRAIN_RELIGHT_HEAD \
	TERRAIN_ROAD_PROC_FUNCTIONS \
	"float3 terrain_relight(float4 position, float3 base)\n" \
	TERRAIN_RELIGHT_NORMAL \
	"    normal = normalize(normal + float3(-terrain_road_slope.x, -terrain_road_slope.y, 0.0));\n" \
	TERRAIN_RELIGHT_LIGHT

#define TERRAIN_ROAD_APPLY_PAVED \
	"    float3 road_w = terrain_road_world(input.Position);\n" \
	"    float road_fw = max(length(ddx(road_w.xy)), length(ddy(road_w.xy)));\n" \
	"    texel0.rgb = terrain_proc_road(texel0, road_w.xy, road_fw, 1.0, terrain_road_slope);\n" \
	"    input.Diffuse.rgb = terrain_relight(input.Position, input.Diffuse.rgb);\n"

#define TERRAIN_ROAD_APPLY_DIRT \
	"    float3 road_w = terrain_road_world(input.Position);\n" \
	"    float road_fw = max(length(ddx(road_w.xy)), length(ddy(road_w.xy)));\n" \
	"    texel0.rgb = terrain_proc_road(texel0, road_w.xy, road_fw, 2.0, terrain_road_slope);\n" \
	"    input.Diffuse.rgb = terrain_relight(input.Position, input.Diffuse.rgb);\n"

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
// the age give a heat that runs a temperature ramp, white through yellow, orange and red to soot, and
// the ramp takes most of the colour the keyframes left while keeping their brightness, so the INI's
// fade still times the flame.  Then the flame burns away from its thin edges in: a threshold that
// rises with the age against the shape broken up by finer noise, instead of only the flat fade.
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
	"    c = lerp(c, float3(1.00, 0.80, 0.32), saturate(heat * 4.0 - 2.0));\n" \
	"    return lerp(c, float3(1.00, 0.97, 0.90), saturate(heat * 4.0 - 3.0));\n" \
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
	"    current.rgb = lerp(current.rgb, fire_ramp(fire_heat) * fire_level, 0.65);\n" \
	"    float fire_edge = fire_age * fire_age * 0.9 - 0.1;\n" \
	"    float fire_keep = smoothstep(fire_edge, fire_edge + 0.2, fire_shape * (0.5 + 0.5 * fire_grain));\n"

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

#define DRAW_EFFECT_SAMPLING \
	"Texture2D SceneColour : register(t8);\n" \
	"\n" \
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
	"\n" \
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
	"\n" \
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
#define DISSOLVE_SAMPLING \
	"float4 effect_dissolve(float4 current, float4 position, float glow)\n" \
	"{\n" \
	"    float3 world; float3 surface; float facing;\n" \
	"    effect_surface(position, world, surface, facing);\n" \
	"    float t = DrawEffectParameters.x;\n" \
	"    float burned = DrawEffectParameters.y;\n" \
	"    float rise = saturate((world.z - DrawEffectParameters.z) / max(DrawEffectParameters.w, 1.0));\n" \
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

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

// What an effect skin lays over a whole unit or building (DRAW_EFFECT_SKIN): paint that runs down it, sand it
// is built of, stitches that close its cracks.  Appended to that one program after DRAW_EFFECT_SAMPLING, whose
// noise and surface it uses.

#pragma once

#include <math.h>
#include <string>

/// the looks, in the order effect_skin tells them apart; the INI writes them by the names in SKIN_COVER_NAMES
enum SkinCoverLook
{
	SKIN_COVER_NONE,
	SKIN_COVER_PAINT_FLOWS,			///< the colour runs down from the roof, then wears off
	SKIN_COVER_PAINT_CLEARS,		///< wet paint in the colour runs off and leaves what is under it
	SKIN_COVER_INK,							///< a dry brush stroke on the walls
	SKIN_COVER_BLUEPRINT,				///< a lit plan drawing that fills up from the ground
	SKIN_COVER_SAND,						///< grown out of sand from the ground up
	SKIN_COVER_WEAVE,						///< woven out of threads of light, course by course
	SKIN_COVER_BRICKS,					///< block after block in its place, the lowest first
	SKIN_COVER_WINDOWS_LIGHT,		///< the windows come on from the ground up
	SKIN_COVER_WINDOWS_SLEEP,		///< the windows go out one by one, the lamps at the door stay
	SKIN_COVER_EMBERS,					///< glowing edges as on burnt paper
	SKIN_COVER_FLICKER,					///< the lights tremble and go out
	SKIN_COVER_CANDLES,					///< dark, a candle in some of the windows
	SKIN_COVER_EMERGENCY,				///< dark, the windows full of a pale light in the colour
	SKIN_COVER_RELIGHT,					///< the light comes back as a sheen that climbs
	SKIN_COVER_STITCHES,				///< cracks sewn shut with bright thread
	SKIN_COVER_SOLDER,					///< cracks filled with hot metal that cools
	SKIN_COVER_FRESH_PAINT,			///< a wide brush goes over the walls
	SKIN_COVER_HEXAGONS,				///< a net of hexagons round it
	SKIN_COVER_SHARDS,					///< put together out of black glass
	SKIN_COVER_HOLOGRAM,				///< a fine wire cage in the colour, nothing between the wires
	SKIN_COVER_ASH,							///< a statue of ash the wind takes away
	SKIN_COVER_CARDBOARD,				///< packed in a taped box
	SKIN_COVER_REWIND,					///< a film run backwards
	SKIN_COVER_BALLOON,					///< rubber the air goes out of
	SKIN_COVER_COUNT
};

#define SKIN_COVER_NAMES { "None", "PaintFlows", "PaintClears", "Ink", "Blueprint", "Sand", "Weave", "Bricks", "WindowsLight", \
	"WindowsSleep", "Embers", "Flicker", "Candles", "Emergency", "Relight", "Stitches", "Solder", "FreshPaint", "Hexagons", \
	"Shards", "Hologram", "Ash", "Cardboard", "Rewind", "Balloon", NULL }

/// a look that shows by itself how much of the building there is: the game leaves off its own sinking and rising
inline bool SkinCover_Builds(SkinCoverLook look)
{
	return (look >= SKIN_COVER_BLUEPRINT && look <= SKIN_COVER_BRICKS) || (look >= SKIN_COVER_CARDBOARD && look <= SKIN_COVER_BALLOON);
}

/// one of those that leaves out what does not stand yet, rather than drawing it another way
inline bool SkinCover_Cuts(SkinCoverLook look)
{
	return (look >= SKIN_COVER_SAND && look <= SKIN_COVER_BRICKS) || look == SKIN_COVER_REWIND;
}

/// one of those that draws the whole model smaller
inline bool SkinCover_Shrinks(SkinCoverLook look)
{
	return look == SKIN_COVER_CARDBOARD || look == SKIN_COVER_BALLOON;
}

/// less than this share of a building is as good as none, for what cannot draw the look
const float SKIN_COVER_HALF_THERE = 0.5f;

/// how large the model is drawn along its own axes, 1 as it is; gone is what is left of a building being sold
inline void SkinCover_Size(SkinCoverLook look, float gone, float seconds, float size[3])
{
	const float SMALLEST = 0.02f;
	size[0] = size[1] = size[2] = 1.0f;
	if (look == SKIN_COVER_CARDBOARD) {
		const float TAPED_UNTIL = 0.35f;
		if (gone < TAPED_UNTIL) size[0] = size[1] = size[2] = gone / TAPED_UNTIL;
	}
	else if (look == SKIN_COVER_BALLOON) {
		const float BULGE = 0.45f, WOBBLE = 0.05f, WOBBLES_A_SECOND = 17.0f;
		const float slack = 4.0f * gone * (1.0f - gone);
		size[0] = size[1] = 1.0f + BULGE * (1.0f - gone) * gone;
		size[2] = gone + WOBBLE * slack * (float)sin(seconds * WOBBLES_A_SECOND);
	}
	for (int axis = 0; axis < 3; ++axis) {
		if (size[axis] < SMALLEST) size[axis] = SMALLEST;
	}
}

const int SKIN_COVER_TALLEST = 1000;
const float SKIN_COVER_HIGHEST_FOOT = 1023.0f;
const float SKIN_COVER_FOOT_STEPS = 16.0f;
const int SKIN_COVER_STRENGTHS = 64;

/** DrawEffectParameters for it: x the wall clock in seconds; y how far it has gone, 0 to 1, plus twice the whole number
	* 64 * the look + its strength over the paint in 63 steps; z the height in whole units times 1024 plus the foot's world z
	* in sixteenths; w the colour as one whole number. */
inline void SkinShader_Pack(float seconds, SkinCoverLook look, float gone, float strength, float foot, int height, unsigned colour, float parameters[4])
{
	if (height < 1) height = 1;
	if (height > SKIN_COVER_TALLEST) height = SKIN_COVER_TALLEST;
	if (foot < 0.0f) foot = 0.0f;
	if (foot > SKIN_COVER_HIGHEST_FOOT) foot = SKIN_COVER_HIGHEST_FOOT;
	if (!(gone > 0.0f)) gone = 0.0f;
	if (gone > 1.0f) gone = 1.0f;
	if (!(strength > 0.0f)) strength = 0.0f;
	if (strength > 1.0f) strength = 1.0f;
	const int steps = (int)(strength * (float)(SKIN_COVER_STRENGTHS - 1) + 0.5f);
	parameters[0] = seconds;
	parameters[1] = 2.0f * (float)(SKIN_COVER_STRENGTHS * (int)look + steps) + gone;
	parameters[2] = 1024.0f * (float)height + (float)(int)(foot * SKIN_COVER_FOOT_STEPS) / SKIN_COVER_FOOT_STEPS;
	parameters[3] = (float)(colour & 0x00ffffffu);
}

/// the packed look is one that shows how much stands, and little does: drawn plain, all of the building would be there
inline bool SkinShader_Hides_Body(const float parameters[4])
{
	const int whole = (int)(parameters[1] * 0.5f);
	const float gone = parameters[1] - 2.0f * (float)whole;
	return SkinCover_Builds((SkinCoverLook)(whole / SKIN_COVER_STRENGTHS)) && gone < SKIN_COVER_HALF_THERE;
}

/* What every look starts from: skin.wall is the place on the wall it lies on, along it and up it, or on the roof; rise 0 at
	the foot and 1 at the top; lamp how much of a window or a lamp the texel is, which on this art is its brightness; edge the
	lines of the paint, a door frame or a joint, for all pixels a triangle shares its derivatives between lie on one face. */
static const char SKIN_SAMPLING_PARTS[] = R"(
struct Skin
{
    float3 world; float3 surface; float facing;
    float t; float gone; float rise; float height;
    float3 paint; float3 shade; float grey; float lamp; float edge;
    float2 wall; float texel;
};

/* a building without power: cold and dim, and still to be read against the ground */
float3 skin_blackout(float3 colour, Skin skin)
{
    return lerp(colour, skin.grey, 0.55) * float3(0.46, 0.51, 0.62);
}

/* how far the paint that runs down from the top is past this place, in shares of the height: tongues of their own length */
float skin_run(Skin skin, float speed)
{
    float along = skin.wall.x + skin.wall.y * 0.08;
    float tongues = effect_noise(float3(along * 0.16, 3.0, 5.0)) * 0.55 + effect_noise(float3(along * 0.55, 7.0, 1.0)) * 0.22;
    return skin.gone * speed - (1.0 - skin.rise) - tongues;
}

/* wet paint: the walls' light and dark still shows through it, and it shines where it is thick */
float3 skin_wet(Skin skin, float past)
{
    float bead = saturate(1.0 - abs(past - 0.035) / 0.035);
    float gloss = pow(saturate(0.5 + 0.5 * sin(skin.wall.x * 0.9 + skin.wall.y * 0.21)), 12.0);
    return skin.paint * (0.30 + 1.05 * skin.grey) + (bead * 0.45 + gloss * 0.10) * lerp(skin.paint, 1.0, 0.45);
}

/* the crack through this place: x how near it is, 1 on it; y how far along it, world units; z its turn to be closed, 0 to 1 */
float3 skin_crack(Skin skin, float wide)
{
    float3 at = skin.world * 0.052;
    float here = effect_noise(at) * 0.75 + effect_noise(at * 2.9) * 0.25;
    float3 first = normalize(cross(skin.surface, float3(0.31, 0.17, 0.93)));
    float3 second = cross(skin.surface, first);
    float3 one = at + first * 0.02; float3 other = at + second * 0.02;
    float2 slope = float2(effect_noise(one) * 0.75 + effect_noise(one * 2.9) * 0.25 - here,
                          effect_noise(other) * 0.75 + effect_noise(other * 2.9) * 0.25 - here) / (0.02 / 0.052);
    float steep = max(length(slope), 0.004);
    float off = abs(here - 0.5) / steep;
    float2 away = slope / steep;
    float along = dot(skin.world, first) * -away.y + dot(skin.world, second) * away.x;
    return float3(saturate(1.0 - off / wide) * smoothstep(0.012, 0.024, steep), along, effect_hash(floor(skin.world / 11.0) + 2.0) * 0.7 + skin.rise * 0.3);
}

/* the wall in blocks of that size: x how near the joint, 1 on it; y the block's own number, 0 to 1 */
float2 skin_blocks(Skin skin, float3 size, float joint)
{
    float3 at = (skin.world - skin.surface * 0.6) / size;
    at.x += 0.5 * fmod(abs(floor(at.z)), 2.0);
    at.y += 0.5 * fmod(abs(floor(at.z)), 2.0);
    float3 border = abs(frac(at) - 0.5) * (1.0 - abs(skin.surface)) * size;
    float3 near = smoothstep(size * 0.5 - joint - skin.texel, size * 0.5 - joint * 0.3, border);
    return float2(max(near.x, max(near.y, near.z)), effect_hash(floor(at) + 7.0));
}

/* the windows a skin lights: the sheets do not say where theirs are, so each wall gets its own rows of them, a fence
   (SkinCutout) and what stands on the roof none.  x the pane, y the light it throws round it, z the window's own number,
   0 to 1; own_row is the row it is in, in shares of the height */
float3 skin_window(Skin skin, out float own_row, out float2 inside)
{
    const float2 apart = float2(8.0, 9.0); const float2 pane = float2(1.45, 1.75);
    float upright = (1.0 - smoothstep(0.25, 0.4, abs(skin.surface.z))) * step(skin.rise, 0.86) * (SkinCutout ? 0.0 : 1.0);
    float above_foot = skin.rise * skin.height;
    float2 at = float2(skin.wall.x, above_foot - 1.5) / apart;    // the lowest over a man's height: hedges and sandbags stay dark
    float2 cell = floor(at);
    upright *= step(0.0, cell.y);
    inside = (frac(at) - 0.5) * apart;
    own_row = saturate((cell.y + 0.5) * apart.y / skin.height);
    float number = effect_hash(float3(cell, floor(dot(skin.world.xy, skin.surface.xy) / 12.0)));
    float2 off = abs(inside) - pane;
    float2 near = 1.0 - smoothstep(-skin.texel * 0.5, skin.texel * 0.5 + 0.05, off);
    float bars = max(1.0 - smoothstep(0.10, 0.16 + skin.texel * 0.4, abs(inside.x)), 1.0 - smoothstep(0.10, 0.16 + skin.texel * 0.4, abs(inside.y - 0.5)));
    float spill = exp(-length(max(off, 0.0)) * 0.85);
    float there = upright * step(0.30, number);
    return float3(near.x * near.y * (1.0 - 0.65 * bars) * there, spill * there, (number - 0.30) / 0.70);
}

/* a net of hexagons on the wall: x how near a wire, y the cell's own number */
float2 skin_hexagon(float2 at, float wire)
{
    const float2 step_of = float2(1.0, 1.7320508);
    float2 one = fmod(abs(at) + step_of * 0.0, step_of) - step_of * 0.5;
    float2 other = fmod(abs(at) + step_of * 0.5, step_of) - step_of * 0.5;
    float2 inside = dot(one, one) < dot(other, other) ? one : other;
    float2 cell = abs(at) - inside;
    float edge = max(abs(inside.x), dot(abs(inside), float2(0.5, 0.8660254)));
    return float2(smoothstep(0.5 - wire, 0.5 - wire * 0.35, edge), effect_hash(float3(floor(cell * 8.0 + 0.5), 4.0)));
}
)";

static const char SKIN_SAMPLING_BUILT[] = R"(
/* the looks of a building that goes up: gone is the share that stands */
float3 skin_blueprint(Skin skin, float3 colour)
{
    float past = skin.gone * 1.08 - skin.rise;
    float2 fine = abs(frac(skin.wall / 4.0) - 0.5) * 4.0;
    float2 wide = abs(frac(skin.wall / 16.0) - 0.5) * 16.0;
    float thin = max(smoothstep(1.85 - skin.texel, 2.0, fine.x), smoothstep(1.85 - skin.texel, 2.0, fine.y)) * saturate(1.5 - skin.texel);
    float thick = max(smoothstep(7.7 - skin.texel, 8.0, wide.x), smoothstep(7.7 - skin.texel, 8.0, wide.y));
    float3 sheet = float3(0.05, 0.17, 0.44) * (0.70 + 0.35 * skin.facing)
        + float3(0.55, 0.78, 1.0) * (0.12 * thin + 0.32 * thick + 0.34 * smoothstep(0.45, 0.85, skin.grey)) + skin.edge * float3(0.70, 0.82, 0.92);
    float front = saturate(1.0 - abs(past) / 0.025);
    return lerp(sheet, colour, smoothstep(0.0, 0.06, past)) + front * float3(0.7, 1.1, 1.7);
}

float3 skin_sand(Skin skin, float3 colour)
{
    float heap = effect_noise(float3(skin.world.xy * 0.13, 1.0)) * 0.12;
    float past = skin.gone * 1.35 - skin.rise - heap;
    float run = effect_noise(float3(skin.wall.x * 1.3, skin.wall.y * 0.35 + skin.t * 5.0, 2.0));
    clip(past + 0.05 * step(0.72, run) * step(skin.gone, 0.995) - 0.0001);
    float grain = effect_hash(floor(skin.world * 2.2 + float3(0.0, 0.0, floor(skin.t * 9.0) * step(past, 0.3))));
    float ripple = 0.5 + 0.5 * sin(skin.wall.y * 1.4 + effect_noise(skin.world * 0.15) * 9.0);
    float light = 0.62 + 0.45 * saturate(dot(skin.surface, normalize(float3(-0.45, -0.35, 0.82))));
    float3 sand = float3(0.86, 0.68, 0.42) * light * (0.82 + 0.22 * grain + 0.10 * ripple);
    return lerp(sand, colour, smoothstep(0.12, 0.35, past + 0.1 * effect_noise(skin.world * 0.3)));
}

float3 skin_weave(Skin skin, float3 colour)
{
    const float course = 3.2; const float reach = 46.0;
    float row = floor(skin.wall.y / course);
    float turn = (skin.gone * 1.28 - skin.rise) / 0.28;
    float along = frac(skin.wall.x / reach + effect_hash(float3(row, 5.0, 1.0)));
    along = fmod(abs(row), 2.0) < 0.5 ? along : 1.0 - along;
    float past = turn - along;
    float across = abs(frac(skin.wall.x / 2.4) - 0.5) * 2.4;
    float warp = smoothstep(0.95 - skin.texel, 1.1, across) * step(skin.rise, skin.gone * 1.28 + 0.30);
    clip(max(past, warp * 0.9 - 0.45));
    float thread = saturate(1.0 - abs(frac(skin.wall.y / course) - 0.5) * 2.6);
    float head = exp(-max(past, 0.0) * 9.0);
    float3 light = float3(1.0, 0.82, 0.46);
    float3 woven = lerp(colour, light * (0.25 + 1.1 * thread), 0.85 * head) + light * 0.12 * thread * exp(-max(past, 0.0) * 2.0);
    return past > 0.0 ? woven : light * warp;
}

float3 skin_bricks(Skin skin, float3 colour)
{
    float2 block = skin_blocks(skin, float3(9.0, 9.0, 6.0), 0.35);
    float layer = floor(skin.world.z / 6.0) * 6.0;
    float low = saturate((layer - (skin.world.z - skin.rise * skin.height)) / skin.height);
    float past = skin.gone * 1.02 - low * 0.78 - block.y * 0.22;
    clip(past);
    float fresh = exp(-past * 26.0) * step(skin.gone, 0.995);
    return lerp(colour, colour * 0.45, block.x * (0.25 + 0.75 * fresh)) + fresh * float3(0.42, 0.36, 0.26);
}

/* a film run backwards: gone is what has not been taken back yet */
float3 skin_rewind(Skin skin, float3 colour)
{
    float jump = effect_hash(float3(floor(skin.t * 11.0), 3.0, 1.0));
    float ragged = 0.05 * (effect_hash(float3(floor(skin.wall.x / 5.0), floor(skin.t * 14.0), 2.0)) - 0.5);
    clip(skin.gone * 1.03 + ragged - skin.rise);
    float band = frac(skin.world.z / 34.0 + skin.t * 1.7);
    float tracking = smoothstep(0.80, 0.86, band) * (1.0 - smoothstep(0.94, 1.0, band));
    float scan = 0.88 + 0.12 * step(0.5, frac(skin.world.z / 1.6));
    float static_dots = effect_hash(float3(floor(skin.wall * 1.4), floor(skin.t * 24.0)));
    float3 film = skin.grey * float3(1.06, 0.96, 0.80) * scan * (0.9 + 0.2 * jump);
    return lerp(film, static_dots * float3(0.85, 0.85, 0.80), tracking * 0.75);
}

/* packed: cardboard climbs the walls, then a tape goes round it */
float3 skin_cardboard(Skin skin, float3 colour)
{
    float packed = 1.0 - skin.gone;
    float past = packed * 2.6 - skin.rise;
    float light = 0.60 + 0.45 * saturate(dot(skin.surface, normalize(float3(-0.45, -0.35, 0.82))));
    float ribs = 0.96 + 0.05 * sin(skin.wall.x * 4.5);
    float worn = 0.92 + 0.16 * effect_noise(skin.world * 0.25);
    float3 board = float3(0.70, 0.52, 0.33) * light * ribs * worn;
    float across = abs(skin.surface.z) > 0.7 ? abs(frac(skin.wall.x / 44.0) - 0.5) * 44.0 : abs(skin.rise - 0.55) * skin.height;
    float tape = smoothstep(1.7, 1.5, across) * step(frac(skin.wall.y / 90.0 + skin.wall.x / 90.0), saturate(packed * 3.2 - 1.2));
    board = lerp(board, float3(0.86, 0.78, 0.58) * light, tape * 0.85);
    float edge = saturate(1.0 - abs(past - 0.02) / 0.02);
    return lerp(colour, board * (1.0 - 0.35 * edge), smoothstep(0.0, 0.01, past));
}

/* rubber: it shines, and it creases as the air goes out of it */
float3 skin_balloon(Skin skin, float3 colour)
{
    float slack = 1.0 - skin.gone;
    float folds = effect_noise(float3(skin.wall.x * 0.42, skin.rise * 5.0, 3.0));
    float crease = pow(saturate(1.0 - abs(folds - 0.5) * 7.0), 2.0) * smoothstep(0.08, 0.6, slack);
    float gloss = pow(saturate(dot(skin.surface, normalize(float3(-0.45, -0.35, 0.82)))), 12.0);
    return colour * (1.0 - 0.5 * crease) + gloss * 0.26 * saturate(slack * 8.0);
}

/* burnt to ash where it stands, and the wind has it */
float3 skin_ash(Skin skin, float3 colour)
{
    float turned = saturate(skin.gone * 5.0);
    float along = dot(skin.world, float3(0.83, 0.47, 0.30));
    float n = effect_noise(float3(along * 0.06, dot(skin.world.xy, float2(-0.49, 0.87)) * 0.11, skin.world.z * 0.11)) * 0.7
        + effect_noise(skin.world * 0.55) * 0.3;
    float left = saturate((n - 0.5) * 1.7 + 0.5) * 0.75 + (1.0 - skin.rise) * 0.25 - saturate((skin.gone - 0.38) / 0.62) * 1.12 + 0.06;
    float grain = effect_hash(floor(skin.world * 1.6));
    clip(left - 0.05 * grain * step(0.38, skin.gone));
    float cracks = saturate(1.0 - abs(effect_noise(skin.world * 0.21) - 0.5) * 18.0);
    float3 ash = (0.34 + 0.42 * skin.grey + 0.10 * grain) * float3(0.98, 0.97, 0.95) * (1.0 - 0.45 * cracks);
    float ember = cracks * saturate(1.0 - skin.gone * 2.6);
    return lerp(colour, ash, turned) + ember * turned * float3(1.1, 0.34, 0.06);
}
)";

static const char SKIN_SAMPLING_WORN[] = R"(
/* the looks of a building's lights */
float3 skin_windows_light(Skin skin, float3 colour)
{
    float storey; float2 inside;
    float3 window = skin_window(skin, storey, inside);
    float past = skin.gone * 1.9 - storey - window.z * 0.14;
    float lit = smoothstep(0.0, 0.03, past) * (1.0 - smoothstep(0.72, 1.0, skin.gone));
    float strike = exp(-max(past, 0.0) * 12.0) * step(0.0, past);
    float settled = 1.0 - smoothstep(0.72, 1.0, skin.gone);
    float3 dusk = colour * lerp(1.0, 0.62, settled);
    return lerp(dusk, float3(1.55, 1.12, 0.58) * (1.0 + strike), window.x * lit) + window.y * (lit * 0.22 + strike * 0.45) * float3(1.0, 0.70, 0.34);
}

float3 skin_windows_sleep(Skin skin, float3 colour)
{
    float storey; float2 inside;
    float3 window = skin_window(skin, storey, inside);
    float awake = smoothstep(0.0, 0.012, window.z - skin.gone * 1.03);
    float3 sheet = colour * (1.0 - 0.7 * skin.lamp * skin.gone);    // the lit windows of the night sheet go down with them
    return lerp(sheet, float3(1.35, 0.98, 0.52), window.x * awake) + window.y * awake * 0.22 * float3(1.0, 0.70, 0.34);
}

float3 skin_embers(Skin skin, float3 colour)
{
    float n = effect_noise(skin.world * 0.075) * 0.72 + effect_noise(skin.world * 0.31 + 5.0) * 0.28;
    float reach = lerp(0.34, 0.46, skin.gone);
    float inside = reach - n;
    float edge = saturate(1.0 - abs(inside) / 0.022);
    float char_near = saturate(1.0 - abs(inside) / 0.10);
    float breath = 0.35 + 0.65 * effect_noise(float3(skin.world.xy * 0.05, skin.world.z * 0.05 + skin.t * 0.55));
    float3 burnt = colour * (1.0 - 0.62 * char_near) * lerp(1.0, 0.55, smoothstep(0.0, 0.03, inside));
    return burnt + edge * edge * breath * breath * float3(2.6, 0.72, 0.10);
}

float3 skin_flicker(Skin skin, float3 colour)
{
    float beat = effect_hash(float3(floor(skin.t * 13.0), skin.paint.x, 1.0));
    float shorts = effect_hash(float3(floor(skin.t * 3.1), 2.0, 8.0));
    float storey; float2 inside;
    float3 window = skin_window(skin, storey, inside);
    float own = effect_hash(float3(floor(skin.t * 17.0), window.z * 91.0, 5.0));
    float awake = step(skin.gone, lerp(beat, shorts, 0.45)) * step(skin.gone, 0.995);
    float glow = awake * (0.45 + 0.55 * own);
    float3 dark = lerp(skin_blackout(colour, skin), colour * 0.82, awake);
    return lerp(dark, float3(1.45, 1.22, 0.80) * glow, window.x * (0.35 + 0.65 * awake)) + window.y * glow * 0.20 * float3(1.0, 0.82, 0.5);
}

float3 skin_candles(Skin skin, float3 colour)
{
    float storey; float2 inside;
    float3 window = skin_window(skin, storey, inside);
    float waver = effect_noise(float3(skin.t * 4.0 + window.z * 70.0, window.z * 9.0, 1.0));
    float lit = saturate(skin.gone * 5.0 - 1.0 - window.z * 3.0);
    float2 wick = inside - float2((waver - 0.5) * 0.35, -0.75);
    float flame = exp(-dot(wick * float2(2.6, 1.5), wick * float2(2.6, 1.5)));
    float room = 0.30 + 0.30 * waver;
    float3 dark = lerp(colour, skin_blackout(colour, skin), saturate(skin.gone * 6.0));
    return lerp(dark, float3(1.0, 0.46, 0.12) * room + flame * float3(1.7, 1.15, 0.5), window.x * lit)
        + window.y * lit * (0.10 + 0.10 * waver) * float3(1.0, 0.50, 0.16);
}

float3 skin_emergency(Skin skin, float3 colour)
{
    float swell = 0.62 + 0.38 * sin(skin.t * 2.2);
    float storey; float2 inside;
    float3 window = skin_window(skin, storey, inside);
    float3 dark = lerp(skin_blackout(colour, skin), skin.paint, window.x * (0.55 + 0.45 * swell));
    return lerp(colour, dark + skin.paint * (window.y * 0.42 + 0.05) * swell, saturate(skin.gone * 3.0));
}

float3 skin_relight(Skin skin, float3 colour)
{
    float past = skin.gone * 1.6 - skin.rise;
    float sheen = exp(-abs(past) * 14.0);
    float on = smoothstep(-0.02, 0.02, past);
    float settle = 1.0 - smoothstep(0.65, 1.0, skin.gone);
    float storey; float2 inside;
    float3 window = skin_window(skin, storey, inside);
    float3 awake = lerp(colour, float3(1.5, 1.2, 0.75), window.x * settle) + window.y * settle * 0.2 * float3(1.0, 0.8, 0.45);
    return lerp(skin_blackout(colour, skin), awake, on) + sheen * 0.5 * float3(1.2, 0.95, 0.55);
}

/* the looks of a repair: gone is how whole it is */
float3 skin_stitches(Skin skin, float3 colour)
{
    const float room = 17.0; const float half_long = 6.2; const float apart = 2.1;
    float3 cell = float3(floor(skin.wall / room), floor(dot(skin.world, skin.surface) / 12.0));
    float own = effect_hash(cell + 4.0); float turned = effect_hash(cell + 21.0) * 6.2832;
    float2 at = (frac(skin.wall / room) - 0.5) * room;
    float2 ahead = float2(cos(turned), sin(turned));
    float along = dot(at, ahead);
    float ragged = (effect_noise(float3(along * 0.55, own * 50.0, 1.0)) - 0.5) * 2.4;
    float across = dot(at, float2(-ahead.y, ahead.x)) + ragged;
    float there = step(0.30, own) * step(abs(along), half_long);
    float past = skin.gone - own * 0.55 - (along / half_long * 0.5 + 0.5) * 0.25;
    float sewn = step(0.0, past);
    float fades = 1.0 - smoothstep(0.30, 0.45, past);
    float open = (1.0 - smoothstep(0.0, 0.25 + skin.texel * 0.5, abs(across) - 0.55 * (1.0 - abs(along) / half_long))) * there * lerp(1.0, 0.6 * fades, sewn);
    float off = abs(frac(along / apart) - 0.5) * apart;
    float thread = (1.0 - smoothstep(0.30, 0.38 + skin.texel * 0.6, off)) * (1.0 - smoothstep(1.55, 1.70 + skin.texel * 0.4, abs(dot(at, float2(-ahead.y, ahead.x)) + ragged * 0.5))) * there * sewn;
    float round_of = 0.70 + 0.55 * saturate(1.0 - off / 0.38);
    float fresh = exp(-max(past, 0.0) * 14.0);
    return lerp(colour * (1.0 - 0.85 * open), skin.paint * (round_of + fresh * 1.1), thread * fades);
}

float3 skin_solder(Skin skin, float3 colour)
{
    float3 crack = skin_crack(skin, 1.5);
    float past = skin.gone - crack.z;
    float filled = step(0.0, past);
    float seam = smoothstep(0.10, 0.45, crack.x);
    float hot = exp(-max(past, 0.0) * 9.0) * filled;
    float fades = 1.0 - smoothstep(0.4, 0.7, past);
    float ridge = pow(saturate(crack.x), 3.0);
    float3 metal = float3(0.60, 0.63, 0.67) * (0.55 + 0.75 * ridge) + pow(ridge, 4.0) * 0.35;
    float3 glow = lerp(float3(0.9, 0.16, 0.02), float3(1.9, 1.05, 0.35), hot) * hot * 1.6;
    float3 open = colour * (1.0 - 0.85 * smoothstep(0.55, 0.8, crack.x) * (1.0 - filled));
    return lerp(open, metal + glow, seam * filled * fades);
}

float3 skin_fresh_paint(Skin skin, float3 colour)
{
    const float roller = 8.0; const float reach = 60.0;
    float row = floor(skin.wall.y / roller);
    float along = frac(skin.wall.x / reach + effect_hash(float3(row, 2.0, 6.0)));
    along = fmod(abs(row), 2.0) < 0.5 ? along : 1.0 - along;
    float past = (skin.gone * 1.4 - (1.0 - skin.rise)) / 0.4 - along;
    float bristles = effect_noise(float3(skin.wall.x * 0.12, skin.wall.y * 2.4, 4.0));
    float on = smoothstep(0.0, 0.03, past - bristles * 0.10);
    float wet = exp(-max(past, 0.0) * 1.6) * on;
    float lap = smoothstep(0.42, 0.5, abs(frac(skin.wall.y / roller) - 0.5));
    float3 coat = lerp(colour, dot(colour, 0.3333) * 0.45 + skin.paint * (0.22 + 0.95 * skin.grey), 0.62);
    return lerp(colour, coat * (1.0 + 0.18 * bristles - 0.14 * lap), wet) + wet * exp(-max(past, 0.0) * 16.0) * 0.30;
}

float3 skin_hexagons(Skin skin, float3 colour)
{
    float2 net = skin_hexagon(skin.wall / 9.0, 0.045 + skin.texel / 9.0);
    float walk = frac(skin.t * 0.35 - skin.rise * 0.8 + effect_noise(skin.world * 0.03));
    float pulse = pow(saturate(1.0 - abs(walk - 0.5) * 4.0), 2.0);
    float cell = pow(saturate(sin(skin.t * 1.3 + net.y * 6.2832)), 6.0);
    float there = smoothstep(0.0, 0.5, skin.gone * 1.6 - net.y * 0.8);
    return colour * (1.0 - 0.10 * there) + skin.paint * there * (net.x * (0.40 + 1.1 * pulse) + cell * 0.16);
}

/* black glass: the pieces lie dark and shining and clear one after the other */
float3 skin_shards(Skin skin, float3 colour)
{
    float3 at = skin.world / 6.5;
    float3 cell = floor(at);
    float near = 9.0; float second = 9.0; float own = 0.0;
    for (int index = 0; index < 27; ++index) {
        float3 other = cell + float3(index % 3, (index / 3) % 3, index / 9) - 1.0;
        float3 seed = other + float3(effect_hash(other), effect_hash(other + 3.7), effect_hash(other + 8.3));
        float away = distance(at, seed);
        if (away < near) { second = near; near = away; own = effect_hash(other + 1.9); }
        else second = min(second, away);
    }
    float edge = 1.0 - smoothstep(0.03, 0.12 + skin.texel * 0.15, second - near);
    float past = skin.gone * 1.15 - own * 0.9;
    float shine = pow(saturate(0.5 + 0.5 * sin(own * 40.0 + dot(skin.world, float3(0.12, 0.09, 0.2)) - skin.t * 2.5)), 8.0);
    float3 glass = float3(0.025, 0.03, 0.045) + skin.grey * 0.10 + shine * float3(0.30, 0.36, 0.48) + edge * float3(0.55, 0.65, 0.80);
    float clear_now = smoothstep(0.0, 0.10, past);
    return lerp(glass, colour, clear_now) + edge * (1.0 - smoothstep(0.75, 1.0, skin.gone)) * clear_now * 0.25;
}

float3 skin_ink(Skin skin, float3 colour)
{
    float2 at = float2(skin.wall.x * 0.94 + skin.wall.y * 0.34, skin.wall.y * 0.94 - skin.wall.x * 0.34);
    float bristles = effect_noise(float3(at.x * 0.07, at.y * 1.9, 2.0));
    float sweep = effect_noise(float3(at.x * 0.030, at.y * 0.085, 6.0));
    float drops = effect_noise(skin.world * 0.42);
    float grown = saturate(skin.gone * 5.0);
    float body = (sweep - 0.5) * 2.6 + bristles * 0.35 - 0.42 - (1.0 - grown) * 1.1;
    float on = smoothstep(0.0, 0.07, body) + smoothstep(0.80, 0.84, drops) * grown;
    float wears = 1.0 - smoothstep(0.60, 1.0, skin.gone + (1.0 - bristles) * 0.18);
    return lerp(colour, skin.shade * 0.10 + skin.paint * 0.12, saturate(on) * wears * (0.80 + 0.20 * bristles));
}

float3 skin_hologram(Skin skin)
{
    float2 fine = abs(frac(skin.wall / 5.0) - 0.5) * 5.0;
    float wire = max(smoothstep(2.25 - skin.texel, 2.45, fine.x), smoothstep(2.25 - skin.texel, 2.45, fine.y));
    float shown = max(wire * 0.7, skin.edge);
    clip(shown - 0.25);
    float scan = 0.80 + 0.35 * pow(saturate(0.5 + 0.5 * sin(skin.world.z * 0.25 - skin.t * 3.0)), 4.0);
    return skin.paint * shown * scan * 1.35;
}
)";

static const char SKIN_SAMPLING_LOOKS[] = R"(
/* the place under this pixel, and which look it is and how strong */
Skin skin_at(float4 position, float4 current, out float look, out float strength)
{
    Skin skin;
    effect_surface(position, skin.world, skin.surface, skin.facing);
    skin.t = DrawEffectParameters.x;
    float whole = floor(DrawEffectParameters.y * 0.5 + 0.0001);
    look = floor(whole / 64.0);
    strength = (whole - 64.0 * look) / 63.0;
    skin.gone = saturate(DrawEffectParameters.y - 2.0 * whole);
    skin.height = floor(DrawEffectParameters.z / 1024.0);
    skin.rise = saturate((skin.world.z - (DrawEffectParameters.z - 1024.0 * skin.height)) / skin.height);
    float red = floor(DrawEffectParameters.w / 65536.0);
    float green = floor((DrawEffectParameters.w - red * 65536.0) / 256.0);
    skin.paint = float3(red, green, DrawEffectParameters.w - red * 65536.0 - green * 256.0) / 255.0;
    skin.grey = dot(current.rgb, float3(0.299, 0.587, 0.114));
    skin.shade = skin.grey;
    skin.edge = smoothstep(0.10, 0.28, fwidth(skin.grey));
    skin.lamp = smoothstep(0.42, 0.8, max(current.r, max(current.g, current.b)));
    float level = step(0.7, abs(skin.surface.z));
    float2 side = normalize(float2(-skin.surface.y, skin.surface.x) + float2(0.0001, 0.0));
    skin.wall = lerp(float2(dot(skin.world.xy, side), skin.world.z), skin.world.xy, level);
    skin.texel = length(fwidth(skin.world)) * 0.7;
    return skin;
}

float3 skin_look(float look, Skin skin, float3 colour)
{
    if (look == 1.0) {
        float past = skin_run(skin, 3.0);
        float wears = 1.0 - smoothstep(0.62, 1.0, skin.gone + 0.12 * effect_noise(skin.world * 0.2));
        colour = lerp(colour, skin_wet(skin, past), smoothstep(0.0, 0.012, past) * wears);
    }
    else if (look == 2.0) {
        float past = skin_run(skin, 1.85);
        colour = lerp(skin_wet(skin, -past), colour, smoothstep(0.0, 0.012, past));
    }
    else if (look == 3.0) colour = skin_ink(skin, colour);
    else if (look == 4.0) colour = skin_blueprint(skin, colour);
    else if (look == 5.0) colour = skin_sand(skin, colour);
    else if (look == 6.0) colour = skin_weave(skin, colour);
    else if (look == 7.0) colour = skin_bricks(skin, colour);
    else if (look == 8.0) colour = skin_windows_light(skin, colour);
    else if (look == 9.0) colour = skin_windows_sleep(skin, colour);
    else if (look == 10.0) colour = skin_embers(skin, colour);
    else if (look == 11.0) colour = skin_flicker(skin, colour);
    else if (look == 12.0) colour = skin_candles(skin, colour);
    else if (look == 13.0) colour = skin_emergency(skin, colour);
    else if (look == 14.0) colour = skin_relight(skin, colour);
    else if (look == 15.0) colour = skin_stitches(skin, colour);
    else if (look == 16.0) colour = skin_solder(skin, colour);
    else if (look == 17.0) colour = skin_fresh_paint(skin, colour);
    else if (look == 18.0) colour = skin_hexagons(skin, colour);
    else if (look == 19.0) colour = skin_shards(skin, colour);
    else if (look == 20.0) colour = skin_hologram(skin);
    else if (look == 21.0) colour = skin_ash(skin, colour);
    else if (look == 22.0) colour = skin_cardboard(skin, colour);
    else if (look == 23.0) colour = skin_rewind(skin, colour);
    else if (look == 24.0) colour = skin_balloon(skin, colour);
    return colour;
}

float4 effect_skin(float4 current, float4 position)
{
    float look; float strength;
    Skin skin = skin_at(position, current, look, strength);
    current.rgb = lerp(current.rgb, skin_look(look, skin, current.rgb), strength);
    return current;
}

/* a card that adds light to the building goes out by as much of the paint under it as the look takes away */
float4 effect_skin_light(float4 current, float4 position)
{
    float look; float strength;
    Skin skin = skin_at(position, 0.5, look, strength);
    float left = saturate(dot(skin_look(look, skin, 1.0) - skin_look(look, skin, 0.0), 0.3333));
    current.rgb *= lerp(1.0, left, strength);
    return current;
}
)";

/// the whole text, in pieces because MSVC takes no single literal this long; cutout for a draw with an alpha test, a fence
inline std::string SkinShader_Sampling(bool cutout)
{
	return std::string(cutout ? "static const bool SkinCutout = true;\n" : "static const bool SkinCutout = false;\n")
		+ SKIN_SAMPLING_PARTS + SKIN_SAMPLING_BUILT + SKIN_SAMPLING_WORN + SKIN_SAMPLING_LOOKS;
}

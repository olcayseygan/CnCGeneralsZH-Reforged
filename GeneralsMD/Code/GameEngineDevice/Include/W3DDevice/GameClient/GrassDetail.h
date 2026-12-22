// From Generals Modernized, Copyright 2026 Richard Louie Orilla
// (github.com/Shin-Aska/Command-and-Conquer-Generals-Modernized), GPL-3.0-or-later; see LICENSE.md.
#pragma once

#include "FoliagePlacement.h"

// Shared by the map renderer and the isolated vegetation preview.
namespace FoliagePlacement {
namespace GrassDetail {

// The field and the preview's paired blades share the same jittered grid.
constexpr int SIDE = 7;
constexpr int SITES = SIDE*SIDE;
constexpr int ROUNDS = 16;
constexpr int DETAIL_ROUNDS = SITES - ROUNDS;
constexpr int PATCH_CELLS = 20;
constexpr int FIELD_SLOTS = 144;
constexpr int DETAIL_SLOTS = 80;
constexpr int FIELD_TARGET = 94000; // two triangles per site
constexpr int DETAIL_TARGET = 54000; // preview's four-blade clumps

inline float fade(float t)
{
	return t < 0 ? 0 : t > 1 ? 1 : t*t*(3-2*t);
}

// Original paired-blade reference for side-by-side comparisons in the preview.
struct Level
{
	float blades;       // fraction of the additional, more complex sites
	float rounds;       // paired blade sites per cell
	float rootSpread;   // extra width on the persistent blades, in half-widths

	// span is the vertical size of the view in world units at the ground
	// focus. Every visible patch uses the same density, even on a rotated
	// camera. Keep blade height, lean and wind independent of this choice.
	explicit Level(float span)
	{
		const float scale = span > 205.f ? 205.f/span : 1.f;
		blades = scale*scale * (1.f-fade((span-305.f)/185.f));
		rounds = ROUNDS - 4.f*fade((span-230.f)/270.f) - 8.f*fade((span-500.f)/440.f);
		rootSpread = .85f*fade((span-170.f)/460.f) + .55f*fade((span-520.f)/380.f);
	}

	// Limit submitted geometry on wide aspects and dense maps. Ease out the
	// additional layer across the whole view before its cache can run out.
	void limitField(int cells)
	{
		if (cells > 0 && rounds*cells > FIELD_TARGET)
			rounds = cells >= FIELD_TARGET ? 1.f : (float)FIELD_TARGET / cells;
	}

	void limitDetail(int cells, int chunks)
	{
		if (cells > 0 && blades*DETAIL_ROUNDS*cells > DETAIL_TARGET)
			blades = (float)DETAIL_TARGET / (cells*DETAIL_ROUNDS);
		blades *= 1.f-fade((chunks-.75f*DETAIL_SLOTS)/(.25f*DETAIL_SLOTS));
	}
};

// The stride is coprime with SITES, so successive prefixes occupy different
// jittered squares. Changing zoom never moves a surviving blade.
struct Site
{
	int x, y;
	float u, v;
	Site(int cx, int cy, int pass, bool dense = false)
	{
		const int side = dense ? 10 : SIDE;
		const int k = dense ? (pass*37 + hash(cx,cy,SALT_RANK)%100)%100
			: (pass*17 + hash(cx,cy,SALT_RANK)%SITES)%SITES;
		x = side*cx + k%side;
		y = side*cy + k/side;
		u = (k%side + unit(hash(x,y,31))) / side;
		v = (k/side + unit(hash(x,y,32))) / side;
	}
};

// The dense pass visits the same jittered ten-by-ten plots as the reference.
// Its rank order is independent of the camera, including across cache evictions.
constexpr int DENSE_ROUNDS = 94;
constexpr int DENSE_TARGET = 36000; // curved blades cost more than the preview's pairs

// A single handover for the visible terrain. As curved clumps become
// subpixel, the field keeps its full population of two-triangle tufts.
// Foliage Quality's Ultra (lush) keeps the curved blades out to this many times the camera span and
// draws up to this many times as many of them, so the game's own camera height sees a meadow.
constexpr float LUSH_REACH = 1.8f;
constexpr int LUSH_TARGET = 3;
// The game's opening camera over a green map sees about 135 blade patches: with the preview's
// DETAIL_SLOTS the curved blades faded out whole there, on High as on Ultra, so the game caches this many.
constexpr int DENSE_DETAIL_SLOTS = 176;

struct DenseLevel
{
	float blades, rounds = ROUNDS;
	int target;
	explicit DenseLevel(float span, bool lush = false)
		: blades(1.f-fade((span-110.f)/(245.f*(lush ? LUSH_REACH : 1.f)))),
		  target(lush ? DENSE_TARGET*LUSH_TARGET : DENSE_TARGET) {}
	void limitDetail(int cells, int chunks)
	{
		if (cells>0 && blades*DENSE_ROUNDS*cells>target)
			blades = float(target)/(DENSE_ROUNDS*cells);
		blades *= 1.f-fade((chunks-.70f*DENSE_DETAIL_SLOTS)/(.30f*DENSE_DETAIL_SLOTS));
	}
	void limitField(int cells)
	{
		if (cells>0 && rounds*cells>FIELD_TARGET)
			rounds = cells>=FIELD_TARGET ? 1.f : float(FIELD_TARGET)/cells;
	}
	float tufts() const { return 1.f-fade((blades-.015f)/.60f); }
	// Projected area per tuft grows as the field hits the submission limit.
	// Bound the extra width to keep ends close to the sampled ground.
	float spread() const
	{
		const float extra = sqrtf(ROUNDS/rounds)-1.f;
		return extra < .85f ? extra : .85f;
	}
};

// The density a picture draws, on its way to the one its view asks for. Every patch that comes in or
// goes out at the edge moves what is asked by up to a tenth, and a pan crosses some in every picture:
// blades went on and off over the whole screen, as if the grass were still loading. The cap is for a
// fast zoom out, which must not draw a close-up's density over the whole map; at 1.5 a pan onto a
// meadow still ran into it and flickered.
// ponytail: counted in pictures drawn, half a second at 60; a clock if 144 still flickers
constexpr int DENSITY_PICTURES = 30;
constexpr float MOST_OVER_ASKED = 3;
inline float followed(float shown, float asked)
{
	const float next = shown + (asked-shown)/DENSITY_PICTURES;
	return next < MOST_OVER_ASKED*asked ? next : MOST_OVER_ASKED*asked;
}

// A minimap jump or a film's cut leaves most of the view without patches. Baked a few a picture from
// the middle out, they were a circle of cover growing over the ground for more than a second. What
// the last picture drew has to have left the view too: a pan onto a lawn or a blast up close also
// wants many patches at once, beside ones the player is looking at.
inline bool jumped(int missing, int visible, int stayed, int left)
{
	return missing*2 > visible && left >= stayed;
}

// How far the curved blades are in. A jump takes them out until the view has every patch; then they
// come up over the whole view at once, over the tufts that stood in for them.
// ponytail: counted in pictures drawn, a third of a second at 60; a clock if 144 looks abrupt
constexpr int BLADE_FADE_PICTURES = 20;
inline float bladesShown(float shown, bool afterJump, int missing)
{
	if (afterJump || (shown <= 0 && missing > 0)) return 0;
	const float next = shown + 1.f/BLADE_FADE_PICTURES;
	return next < 1 ? next : 1;
}

} // namespace GrassDetail
} // namespace FoliagePlacement

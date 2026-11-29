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

// FILE: GroundMarks.h
// The marks a fight leaves on the terrain under the Battle Marks option, kept free of the engine so
// a test can hold the cap and the fade.  A fixed ring: a long match can never hold more than CAPACITY
// marks, the oldest going first.  The client's alone; nothing here reads or writes logic.  Ages are in
// logic frames, so the one thing taken from the engine is its rate (GameCommon.h, which needs only Lib/).

#pragma once

#include "Common/GameCommon.h"

namespace GroundMarks {

// Where each sits in the scorch texture, EXScorch01: 0 to 3 are burns, then a soft stain, then cracks.
enum { BURN_KINDS = 4, STAIN = 4, CRACKS = 5 };

enum {
	CAPACITY = 256,
	HOLD_FRAMES = 60 * LOGICFRAMES_PER_SECOND,			///< a mark stays whole for a minute
	FADE_FRAMES = 3 * 60 * LOGICFRAMES_PER_SECOND,	///< and is gone three minutes after that
	NEW_MARK_FRAMES = LOGICFRAMES_PER_SECOND / 2,		///< new marks wait this long for the buffer to be rebuilt: a barrage is one rebuild
	FADE_STEP_FRAMES = 2 * LOGICFRAMES_PER_SECOND		///< a fading mark changes this often: 90 steps down
};

struct Mark {
	float x, y, radius;		///< radius 0 is an empty slot
	int type;
	unsigned int born;		///< logic frame
};

/// How much of a mark is left at an age in logic frames, 1 to 0.
inline float strength(unsigned int age)
{
	if (age <= HOLD_FRAMES)
		return 1.0f;
	if (age >= HOLD_FRAMES + FADE_FRAMES)
		return 0.0f;
	return 1.0f - (float)(age - HOLD_FRAMES) / (float)FADE_FRAMES;
}

class Ring {
public:
	Ring() { clear(); }

	void clear()
	{
		for (int i = 0; i < CAPACITY; ++i)
			m_marks[i].radius = 0.0f;
		m_next = 0;
		m_held = 0;
	}

	bool empty() const { return m_held == 0; }

	/// A mark on top of a like one renews it, or a gun firing at one spot would stack up to a black disc
	/// and eat the ring.  Burns count as one kind.
	void add(float x, float y, float radius, int type, unsigned int now)
	{
		const float limit = radius / 2.0f;
		for (int i = 0; i < CAPACITY; ++i) {
			Mark &m = m_marks[i];
			if (m.radius > 0.0f && within(m.x - x, limit) && within(m.y - y, limit) && within(m.radius - radius, limit)
					&& (m.type == type || (m.type < BURN_KINDS && type < BURN_KINDS))) {
				m.born = now;
				return;
			}
		}
		Mark &m = m_marks[m_next];
		m.x = x;
		m.y = y;
		m.radius = radius;
		m.type = type;
		m.born = now;
		m_next = (m_next + 1) % CAPACITY;
		if (m_held < CAPACITY)
			++m_held;
	}

	/// The i'th newest slot, which may be empty or spent.
	const Mark &newest(int i) const { return m_marks[(m_next + CAPACITY - 1 - i) % CAPACITY]; }

	bool anyLeft(unsigned int now) const
	{
		for (int i = 0; i < m_held; ++i)
			if (strength(now - newest(i).born) > 0.0f)
				return true;
		return false;
	}

private:
	static bool within(float difference, float limit) { return difference < limit && -difference < limit; }

	Mark m_marks[CAPACITY];
	int m_next;
	int m_held;
};

// Craters: a shallow dent under a big blast, drawn by multiplying the ground by twice a picture of a bowl
// lit from the map's sun.  It stays for the match, and a spot gets one: a blast near a crater adds nothing,
// so a gun firing at one spot never deepens or stacks it.  ponytail: a fixed ring, the oldest reused once
// it is full, so the 65th crater of a long match takes the first one off the ground at once.
// The texture is two by two slots of 128 texels, each a shape whose disc is the middle 56: the grid a crater
// lies on reaches up to two map cells past its rim and is turned, which for the smallest crater (radius 8,
// drawn 15 across its half) is 1.18 discs from the middle at worst, and the next slot's rim starts 1.80 out.
enum { CRATER_CAPACITY = 64, CRATER_TEXTURE_SIDE = 256, CRATER_SLOT_SIDE = 128, CRATER_DISC_SIDE = 56 };

struct Crater {
	float x, y, radius;		///< radius 0 is an empty slot
};

class Craters {
public:
	Craters() { clear(); }

	void clear()
	{
		for (int i = 0; i < CRATER_CAPACITY; ++i)
			m_craters[i].radius = 0.0f;
		m_next = 0;
		m_held = 0;
	}

	bool empty() const { return m_held == 0; }
	int held() const { return m_held; }
	/// The i'th newest, 0 to held() - 1.
	const Crater &newest(int i) const { return m_craters[(m_next + CRATER_CAPACITY - 1 - i) % CRATER_CAPACITY]; }

	/// False, and nothing changes, when it lands within SPACING radii (the larger of the two) of a crater.
	bool add(float x, float y, float radius)
	{
		const float SPACING = 1.25f;
		for (int i = 0; i < m_held; ++i) {
			const Crater &c = m_craters[i];
			const float reach = SPACING * (c.radius > radius ? c.radius : radius);
			if ((c.x - x) * (c.x - x) + (c.y - y) * (c.y - y) < reach * reach)
				return false;
		}
		Crater &c = m_craters[m_next];
		c.x = x;
		c.y = y;
		c.radius = radius;
		m_next = (m_next + 1) % CRATER_CAPACITY;
		if (m_held < CRATER_CAPACITY)
			++m_held;
		return true;
	}

private:
	Crater m_craters[CRATER_CAPACITY];
	int m_next;
	int m_held;
};

/// An integer hash: the craters' shapes, turns and flecks come from it, never from a random stream.
inline unsigned int craterHash(unsigned int a)
{
	a ^= a >> 16; a *= 0x7feb352dU; a ^= a >> 15; a *= 0x846ca68bU; a ^= a >> 16;
	return a;
}
inline float craterUnit(unsigned int a) { return (float)(craterHash(a) & 0xFFFF) / 65535.0f; }

/// The crater texture holds CRATER_VARIANTS shapes, two by two; each picks one and a turn by where it is.
enum { CRATER_VARIANTS = 4 };
inline unsigned int craterSpotHash(float x, float y) { return craterHash((unsigned int)(int)x * 73856093U ^ (unsigned int)(int)y * 19349663U); }

/// Smooth value noise, about one bump a unit, from the hash on the whole-number grid.
inline float craterNoise(float x, float y, unsigned int seed)
{
	const float fx = floorf(x), fy = floorf(y);
	const unsigned int ix = (unsigned int)(int)fx, iy = (unsigned int)(int)fy;
	float tx = x - fx, ty = y - fy;
	tx = tx * tx * (3.0f - 2.0f * tx);
	ty = ty * ty * (3.0f - 2.0f * ty);
	const unsigned int s = seed * 0x9E3779B9U;
	const float a = craterUnit(s + ix * 73856093U + iy * 19349663U);
	const float b = craterUnit(s + (ix + 1) * 73856093U + iy * 19349663U);
	const float c = craterUnit(s + ix * 73856093U + (iy + 1) * 19349663U);
	const float d = craterUnit(s + (ix + 1) * 73856093U + (iy + 1) * 19349663U);
	return a + (b - a) * tx + (c - a) * ty + (a - b - c + d) * tx * ty;
}

/** How a crater is drawn.  The disc is CRATER_DRAW_SCALE crater radii across its half, so the bowl takes the
	* inner part and the thrown dirt fades out over the rest.  Three looks were shot side by side on 2026-11-29
	* (`ZHR_CRATER_LOOK` 0, 1, 2 picks one at the bake); CRATER_LOOK is the one kept. */
struct CraterLook {
	float depth;		///< bowl depth, in disc radii
	float lip;			///< rim height
	float relief;		///< how much of the sun's light and shade on the slopes is kept, 0 to 1
	float ejecta;		///< thrown dirt: above 0 lightens the ground, below 0 darkens it
	float streaks;		///< 0 even, 1 all in rays
	float soot;			///< how dark the middle goes
};
enum { CRATER_LOOKS = 3, CRATER_LOOK = 0 };
const float CRATER_BOWL = 0.42f;			///< the bowl's edge, in disc radii
const float CRATER_DRAW_SCALE = 2.2f;	///< disc radius over crater radius
inline const CraterLook &craterLook(int look)
{
	static const CraterLook looks[CRATER_LOOKS] = {
		{ 0.16f, 0.035f, 0.55f, -0.10f, 0.6f, 0.30f },	// 0 soft: a shallow dent, dark soot, darker dirt in rays
		{ 0.20f, 0.045f, 0.65f,  0.14f, 0.8f, 0.25f },	// 1 fresh soil: dirt thrown out lighter than the ground
		{ 0.10f, 0.025f, 0.40f, -0.22f, 0.4f, 0.42f }	// 2 scorch: mostly burnt, hardly any relief
	};
	return looks[look < 0 || look >= CRATER_LOOKS ? 0 : look];
}

/** The ground's height at u, v (disc radii) for one shape: an off-centre bowl with a lumpy outline (three
	* angular harmonics turned by the seed, plus noise) and a low rounded rim that fades out past its edge. */
inline float craterHeight(float u, float v, unsigned int seed, const CraterLook &look, float *bowlShare = 0, float *angle = 0)
{
	const float du = u - 0.05f * (2.0f * craterUnit(seed * 8 + 1) - 1.0f);
	const float dv = v - 0.05f * (2.0f * craterUnit(seed * 8 + 2) - 1.0f);
	const float r = sqrtf(du * du + dv * dv);
	const float a = atan2f(dv, du);
	const float lump = 0.5f * sinf(3.0f * a + 6.283f * craterUnit(seed * 8 + 3))
		+ 0.3f * sinf(5.0f * a + 6.283f * craterUnit(seed * 8 + 4))
		+ 0.2f * sinf(9.0f * a + 6.283f * craterUnit(seed * 8 + 5))
		+ 0.6f * (craterNoise(u * 4.0f, v * 4.0f, seed) - 0.5f);
	// lumps only toward the edge: through the middle they shade the floor in spokes
	float toEdge = (r - 0.12f) / 0.25f;
	toEdge = toEdge < 0.0f ? 0.0f : (toEdge > 1.0f ? 1.0f : toEdge);
	const float rr = r * (1.0f + 0.16f * lump * toEdge * toEdge);
	const float share = rr / CRATER_BOWL;
	if (bowlShare)
		*bowlShare = share;
	if (angle)
		*angle = a;
	const float rim = (rr - CRATER_BOWL) / 0.09f;
	return (share < 1.0f ? -look.depth * (1.0f - share * share) : 0.0f) + look.lip * expf(-rim * rim);
}

/** One grey of shape seed's picture at u, v (-1 to 1 across the disc), lit from sun (a unit vector toward
	* it, z up).  The ground is multiplied by twice it, so 128 leaves the ground's own colour and texture
	* alone: the picture only darkens and lightens what is there, and from 0.97 out it is 128 whatever the
	* shape, so the square it is drawn on does not show.  Around a soft dent, dirt thrown out in uneven rays
	* fades to nothing well before the disc's edge, so the rim feathers into the ground. */
inline unsigned char craterTexel(float u, float v, float sunX, float sunY, float sunZ, unsigned int seed = 0, int lookIndex = CRATER_LOOK)
{
	const float r = sqrtf(u * u + v * v);
	const float EDGE = 0.97f;	// short of 1, so the outermost texel centres (0.984 out) are the ground's own
	if (r >= EDGE)
		return 128;
	const CraterLook &look = craterLook(lookIndex);
	const float AMBIENT = 0.35f, STEP = 1.0f / 48.0f;
	float share = 1.0f, a = 0.0f;
	craterHeight(u, v, seed, look, &share, &a);
	const float gx = (craterHeight(u + STEP, v, seed, look) - craterHeight(u - STEP, v, seed, look)) / (2.0f * STEP);
	const float gy = (craterHeight(u, v + STEP, seed, look) - craterHeight(u, v - STEP, seed, look)) / (2.0f * STEP);
	float lit = (-gx * sunX - gy * sunY + sunZ) / sqrtf(gx * gx + gy * gy + 1.0f);
	if (lit < 0.0f)
		lit = 0.0f;
	const float flat = sunZ > 0.0f ? sunZ : 0.0f;
	float shade = 1.0f + look.relief * ((AMBIENT + lit) / (AMBIENT + flat) - 1.0f);
	// soot, darkest in the middle and gone a little past the bowl, so it runs into the burn mark under it
	const float sootFall = share / 0.8f;
	shade *= 1.0f - look.soot * expf(-sootFall * sootFall) * (0.75f + 0.5f * craterNoise(u * 6.0f, v * 6.0f, seed + 11));
	// thrown dirt: from the rim out, fading unevenly, heavier along a few rays
	if (share > 0.8f) {
		float out = (share - 0.8f) / (1.0f / CRATER_BOWL - 0.8f);
		out = out > 1.0f ? 1.0f : out;
		const float fade = (1.0f - out) * (1.0f - out);
		float rays = 0.5f + 0.5f * (0.6f * sinf(7.0f * a + 6.283f * craterUnit(seed * 8 + 6))
			+ 0.4f * sinf(13.0f * a + 6.283f * craterUnit(seed * 8 + 7)));
		rays = 1.0f - look.streaks + look.streaks * rays * rays * 2.0f;
		const float clods = craterNoise(u * 9.0f, v * 9.0f, seed + 23);
		shade *= 1.0f + look.ejecta * fade * rays * (0.4f + 1.2f * clods);
	}
	if (r > 0.8f)
		shade = 1.0f + (shade - 1.0f) * (EDGE - r) / (EDGE - 0.8f);	// eased into the ground: no seam
	// ponytail: the sun is baked in at the bake (redone when the map's sun moves), kept soft by relief; a
	// per-pixel relight in the ground's program would let a building's shadow fall across it.
	const float grey = 128.0f * shade + 0.5f;
	return (unsigned char)(grey < 0.0f ? 0.0f : (grey > 255.0f ? 255.0f : grey));
}

}	// namespace GroundMarks

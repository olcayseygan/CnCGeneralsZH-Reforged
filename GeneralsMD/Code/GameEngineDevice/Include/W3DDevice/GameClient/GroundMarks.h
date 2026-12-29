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

// Craters: a shallow dent under a big blast with the dug earth bare in it and thrown about its rim, painted
// over the ground.  Nothing of it is in the ground's height, so nothing stands higher or lower for it.  A
// spot gets one: a blast near a crater adds nothing, so a gun firing at one spot never deepens or stacks it,
// and only a much bigger blast digs over it.  The ring is fixed: each new crater pales the oldest ones a
// step, so the one whose place is taken had all but gone.
// The texture is two by two slots of 512 texels, each a shape whose disc is the middle 320: the grid a crater
// lies on reaches up to a map cell past its rim, which for the smallest crater (radius 16, drawn 31 across its
// half) is 0.66 discs from the middle, and the next slot's rim starts 1.12 out.
enum { CRATER_CAPACITY = 64, CRATER_PALING = 24, CRATER_TEXTURE_SIDE = 1024, CRATER_SLOT_SIDE = 512, CRATER_DISC_SIDE = 320 };

/** How wide a crater a blast digs, from the reach its effects give it: none for a tank shell or a jet's missile
	* (15) or a tank blowing up (18), 16 for a truck bomb (30), 33 for a Daisy Cutter (120), 47 for a MOAB (250).
	* The root, because EA's scorches run to 250 where a hole that wide would swallow a base. */
inline float craterRadius(float blastRadius)
{
	const float SMALLEST_BLAST = 30.0f;
	return blastRadius < SMALLEST_BLAST ? 0.0f : 3.0f * sqrtf(blastRadius);
}

/// How much is left of the i'th newest crater, 1 to nearly 0.
inline float craterStrength(int newest)
{
	const float left = (float)(CRATER_CAPACITY - newest) / (float)(CRATER_PALING + 1);
	return left < 1.0f ? left : 1.0f;
}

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
	/// The i'th newest, 0 to held() - 1, which may be an empty slot a bigger one dug over.
	const Crater &newest(int i) const { return m_craters[(m_next + CRATER_CAPACITY - 1 - i) % CRATER_CAPACITY]; }

	/// False, and nothing changes, when it lands on a crater of its own size or larger; the ones it dwarfs go.
	bool add(float x, float y, float radius)
	{
		const float DWARFED = 0.67f;
		for (int i = 0; i < m_held; ++i)
			if (m_craters[i].radius > DWARFED * radius && overlaps(m_craters[i], x, y, radius))
				return false;
		for (int i = 0; i < m_held; ++i)
			if (overlaps(m_craters[i], x, y, radius))
				m_craters[i].radius = 0.0f;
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
	/// Within SPACING radii, the larger of the two.
	static bool overlaps(const Crater &c, float x, float y, float radius)
	{
		const float SPACING = 1.25f;
		const float reach = SPACING * (c.radius > radius ? c.radius : radius);
		return (c.x - x) * (c.x - x) + (c.y - y) * (c.y - y) < reach * reach;
	}

	Crater m_craters[CRATER_CAPACITY];
	int m_next;
	int m_held;
};

/// An integer hash: the craters' shapes and flecks come from it, never from a random stream.
inline unsigned int craterHash(unsigned int a)
{
	a ^= a >> 16; a *= 0x7feb352dU; a ^= a >> 15; a *= 0x846ca68bU; a ^= a >> 16;
	return a;
}
inline float craterUnit(unsigned int a) { return (float)(craterHash(a) & 0xFFFF) / 65535.0f; }

/// The crater texture holds CRATER_VARIANTS shapes, two by two, and where a crater is picks one.  They are not
/// turned: the sun is in the picture, and a turned one is lit from the wrong side.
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

// The disc is CRATER_DRAW_SCALE crater radii across its half, so the bowl takes the inner part and the thrown
// earth thins out over the rest.  Lengths are in disc radii.
const float CRATER_DRAW_SCALE = 2.2f;
const float CRATER_BOWL = 0.42f;			///< the bowl's edge
const float CRATER_DEPTH = 0.11f;
const float CRATER_LIP = 0.04f;				///< the rim's height
const float CRATER_LUMPS = 0.016f;		///< and that of the clods all over it
/// The finest noise, 3.4 texels a grain: at two, or at three exactly, it beats against them and weaves like cloth.
const float CRATER_GRAIN = CRATER_DISC_SIDE / 6.8f;

inline float craterClamp(float value) { return value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value); }

/** The ground's height at u, v for one shape: an off-centre bowl with a lumpy outline (three angular
	* harmonics turned by the seed, plus noise), a low rounded rim that fades out past its edge, and clods. */
inline float craterHeight(float u, float v, unsigned int seed, float *bowlShare = 0, float *angle = 0)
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
	const float toEdge = craterClamp((r - 0.12f) / 0.25f);
	const float rr = r * (1.0f + 0.16f * lump * toEdge * toEdge);
	const float share = rr / CRATER_BOWL;
	if (bowlShare)
		*bowlShare = share;
	if (angle)
		*angle = a;
	const float rim = (rr - CRATER_BOWL) / 0.09f;
	const float lumps = craterNoise(u * 13.0f, v * 13.0f, seed + 23) + 0.6f * craterNoise(u * 27.0f, v * 27.0f, seed + 31)
		+ 0.35f * craterNoise(u * CRATER_GRAIN, v * CRATER_GRAIN, seed + 37);
	return (share < 1.0f ? -CRATER_DEPTH * (1.0f - share * share) : 0.0f) + CRATER_LIP * expf(-rim * rim)
		+ CRATER_LUMPS * lumps * (0.35f + 0.65f * craterClamp(share));
}

/// What one texel of a shape holds whatever the sun does: working it out is most of the cost of a crater.
struct CraterEarth {
	float slopeX, slopeY;
	float tone;			///< how light the earth is there before the sun
	float cover;		///< how much of the ground it hides, 0 to 1
};

/** The dug earth of shape seed at u, v (-1 to 1 across the disc).  The bowl and its rim are bare earth,
	* blackened in the middle; past the rim it lies in tongues, then in clods and dust, and from 0.97 out there
	* is none whatever the shape, so the square it is drawn on does not show. */
inline CraterEarth craterEarth(float u, float v, unsigned int seed)
{
	const float r = sqrtf(u * u + v * v);
	const float EDGE = 0.97f;	// short of 1, so the outermost texel centres (0.991 out) hold nothing
	if (r >= EDGE) {
		const CraterEarth none = { 0.0f, 0.0f, 1.0f, 0.0f };
		return none;
	}
	const float STEP = 2.0f / CRATER_DISC_SIDE;	// one texel
	CraterEarth earth;
	float share = 1.0f, a = 0.0f;
	const float height = craterHeight(u, v, seed, &share, &a);
	earth.slopeX = (craterHeight(u + STEP, v, seed) - height) / STEP;
	earth.slopeY = (craterHeight(u, v + STEP, seed) - height) / STEP;
	// patches, clods and grit: smooth earth reads as clay
	const float soil = 0.45f * craterNoise(u * 7.0f, v * 7.0f, seed + 41) + 0.35f * craterNoise(u * 31.0f, v * 31.0f, seed + 43)
		+ 0.4f * craterNoise(u * CRATER_GRAIN, v * CRATER_GRAIN, seed + 47);
	const float sootFall = share / 0.75f;
	earth.tone = (0.5f + 0.85f * soil) * (1.0f - 0.6f * expf(-sootFall * sootFall));

	const float out = craterClamp((share - 1.0f) / (1.0f / CRATER_BOWL - 1.0f));	// 0 at the rim, 1 at the disc's edge
	const float rays = 0.5f + 0.5f * (0.6f * sinf(7.0f * a + 6.283f * craterUnit(seed * 8 + 6))
		+ 0.4f * sinf(13.0f * a + 6.283f * craterUnit(seed * 8 + 7)));
	const float tongues = craterClamp((1.1f + 0.45f * rays + 0.5f * craterNoise(u * 9.0f, v * 9.0f, seed + 11) - share) / 0.3f);
	// turned off the noise's own grid, whose rows show in a field of small clods
	const float clodU = (0.8f * u - 0.6f * v) * 15.0f, clodV = (0.6f * u + 0.8f * v) * 15.0f;
	const float clods = craterClamp((craterNoise(clodU, clodV, seed + 53) - 0.5f - 0.35f * out) * 5.0f);
	const float dust = 0.35f * (1.0f - out) * (0.4f + 0.6f * rays);
	const float thrown = clods > dust ? clods : dust;
	earth.cover = 0.94f * (tongues > thrown ? tongues : thrown) * craterClamp((EDGE - r) / 0.25f);
	return earth;
}

/// That texel's picture as 0xAARRGGBB, its earth lit from sun (a unit vector toward it, z up).
inline unsigned int craterTexel(const CraterEarth &earth, float sunX, float sunY, float sunZ)
{
	const float EARTH[3] = { 88.0f, 72.0f, 53.0f };	// about the maps' own dirt roads; any redder reads as clay beside them
	const float AMBIENT = 0.35f;
	const float lit = craterClamp((-earth.slopeX * sunX - earth.slopeY * sunY + sunZ)
		/ sqrtf(earth.slopeX * earth.slopeX + earth.slopeY * earth.slopeY + 1.0f));
	const float shade = earth.tone * (AMBIENT + lit) / (AMBIENT + craterClamp(sunZ));
	unsigned int texel = (unsigned int)(255.0f * earth.cover + 0.5f) << 24;
	for (int channel = 0; channel < 3; ++channel)
		texel |= (unsigned int)(255.0f * craterClamp(EARTH[channel] * shade / 255.0f) + 0.5f) << (16 - 8 * channel);
	return texel;
}

}	// namespace GroundMarks

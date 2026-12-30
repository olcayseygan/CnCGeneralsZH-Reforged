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

// FILE: FireLights.h
// The Firelight option: flames as point lights on the ground, walls and units, kept free of the engine
// so a test can hold the grouping and the cap.  A burning building is a dozen systems, so flames near
// each other become one light, and the MAX_LIGHTS in view that rank highest (strength, nearness to the
// view's middle, last frame's picks held) go to the per pixel lights (BLAST_LIGHT_SAMPLING).  Client only: nothing here reads or writes logic.

#pragma once

#include <math.h>
#include <string.h>

namespace FireLights {

enum {
	MAX_LIGHTS = 12,		///< a frame's fire lights, out of the 32 per pixel slots the pulses share
	MAX_GROUPS = 128		///< flames in view; past this a new group is dropped
};

static const float MERGE_DISTANCE = 60.0f;	///< flames this close to a group's middle join it
static const float MIN_WEIGHT = 25.0f;			///< brightness x size under which flames light nothing: a muzzle flare
static const float FULL_WEIGHT = 300.0f;		///< and at which they are at full strength
static const float REACH = 90.0f;						///< a full fire's reach beyond its own spread
static const float SPREAD_SCALE = 2.0f;			///< times the flames' RMS spread, added to the reach
static const float MAX_REACH = 260.0f;
static const float INNER_REACH = 10.0f;			///< full strength inside this
static const float LIFT = 25.0f;						///< over the flames' middle, so the ground around them faces the light
static const float GAIN = 0.7f;							///< a full fire's light at the surface it faces
static const float AMBIENT_SHARE = 0.3f;		///< of that, on every surface it reaches whichever way it faces
static const float RED = 1.0f, GREEN = 0.5f, BLUE = 0.2f;
static const float KEEP_MARGIN = 1.25f;			///< last frame's picks rank this much higher, so groups near the cap do not swap

/// Weighted sums over a fire's particles: w the weight (brightness x size), then the weighted
/// position and the weighted square of it.
struct Flames {
	float w, x, y, z, sq;

	Flames() : w(0.0f), x(0.0f), y(0.0f), z(0.0f), sq(0.0f) {}

	void add(float weight, float px, float py, float pz)
	{
		w += weight;
		x += weight * px;
		y += weight * py;
		z += weight * pz;
		sq += weight * (px * px + py * py + pz * pz);
	}
	void add(const Flames &other)
	{
		w += other.w;
		x += other.x;
		y += other.y;
		z += other.z;
		sq += other.sq;
	}
	void scale(float by)
	{
		w *= by;
		x *= by;
		y *= by;
		z *= by;
		sq *= by;
	}
};

struct Light {
	float x, y, z, reach, inner;
	float red, green, blue;		///< the facing surface's light; the ambient is AMBIENT_SHARE of it
	float strength;
};

/// 0 at MIN_WEIGHT, so a fire comes on with no pop, and 1 from FULL_WEIGHT.
inline float strength(float weight)
{
	if (weight <= MIN_WEIGHT)
		return 0.0f;
	return weight >= FULL_WEIGHT ? 1.0f : (weight - MIN_WEIGHT) / (FULL_WEIGHT - MIN_WEIGHT);
}

/// A fire breathing on the particle clock, 0.78 to 1, each spot of the map out of step with the next.
/// The flames' own weight moves it too until it saturates, and a big fire's weight always has.
inline float flicker(unsigned int frame, float x, float y)
{
	const float f = (float)frame;
	const float phase = floorf(x / 64.0f) * 3.7f + floorf(y / 64.0f) * 5.3f;
	const float noise = 0.5f * sinf(0.21f * f + phase) + 0.3f * sinf(0.53f * f + 2.1f * phase) + 0.2f * sinf(1.07f * f + 3.7f * phase);
	return 0.89f + 0.11f * noise;
}

class Gather {
public:
	Gather() : m_count(0), m_keptCount(0) {}

	void clear() { m_count = 0; }
	int count() const { return m_count; }

	/// Flames join the first group whose middle is near them, whose spread they then widen.
	void add(const Flames &flames)
	{
		if (flames.w <= 0.0f)
			return;
		const float inv = 1.0f / flames.w;
		const float px = flames.x * inv, py = flames.y * inv, pz = flames.z * inv;
		for (int i = 0; i < m_count; ++i) {
			const Flames &group = m_groups[i];
			const float groupInv = 1.0f / group.w;
			const float dx = group.x * groupInv - px, dy = group.y * groupInv - py, dz = group.z * groupInv - pz;
			if (dx * dx + dy * dy + dz * dz < MERGE_DISTANCE * MERGE_DISTANCE) {
				m_groups[i].add(flames);
				return;
			}
		}
		// ponytail: past MAX_GROUPS in view a late fire goes dark; pick by weight if a nuke's field ever gets here
		if (m_count < MAX_GROUPS)
			m_groups[m_count++] = flames;
	}

	/// The MAX_LIGHTS whose reach touches the box that rank highest, into out[MAX_LIGHTS].  Returns how
	/// many.  A fire ranks by its strength over one plus its distance from the box's middle in half
	/// diagonals, so an off screen fire gives way to an equal one in view and ties go to the nearer, and
	/// a group within MERGE_DISTANCE of one of the last call's picks ranks KEEP_MARGIN higher.
	int pick(const float center[3], const float extent[3], unsigned int frame, Light *out)
	{
		const float halfDiagonal = sqrtf(extent[0] * extent[0] + extent[1] * extent[1]);
		const float distanceScale = halfDiagonal > 1.0f ? 1.0f / halfDiagonal : 1.0f;
		float rank[MAX_LIGHTS];
		int lit = 0;
		for (int i = 0; i < m_count; ++i) {
			Light light;
			if (!makeLight(m_groups[i], frame, light))
				continue;
			const float dx = light.x - center[0], dy = light.y - center[1];
			if (fabsf(dx) > extent[0] + light.reach
					|| fabsf(dy) > extent[1] + light.reach
					|| fabsf(light.z - center[2]) > extent[2] + light.reach)
				continue;
			float score = light.strength / (1.0f + sqrtf(dx * dx + dy * dy) * distanceScale);
			if (wasPicked(light))
				score *= KEEP_MARGIN;
			int slot = lit;
			if (lit == MAX_LIGHTS) {
				slot = 0;
				for (int j = 1; j < lit; ++j)
					if (rank[j] < rank[slot])
						slot = j;
				if (rank[slot] >= score)
					continue;
			} else
				++lit;
			out[slot] = light;
			rank[slot] = score;
		}
		for (int i = 0; i < lit; ++i) {
			m_kept[i][0] = out[i].x;
			m_kept[i][1] = out[i].y;
			m_kept[i][2] = out[i].z;
		}
		m_keptCount = lit;
		return lit;
	}

private:
	static bool makeLight(const Flames &flames, unsigned int frame, Light &light)
	{
		light.strength = strength(flames.w);
		if (light.strength <= 0.0f)
			return false;
		const float inv = 1.0f / flames.w;
		light.x = flames.x * inv;
		light.y = flames.y * inv;
		light.z = flames.z * inv + LIFT;
		const float mz = flames.z * inv;
		const float variance = flames.sq * inv - (light.x * light.x + light.y * light.y + mz * mz);
		const float reach = REACH * (0.5f + 0.5f * light.strength) + SPREAD_SCALE * (variance > 0.0f ? sqrtf(variance) : 0.0f);
		light.reach = reach < MAX_REACH ? reach : MAX_REACH;
		light.inner = INNER_REACH;
		const float gain = light.strength * GAIN * flicker(frame, light.x, light.y);
		light.red = RED * gain;
		light.green = GREEN * gain;
		light.blue = BLUE * gain;
		return true;
	}

	bool wasPicked(const Light &light) const
	{
		for (int i = 0; i < m_keptCount; ++i) {
			const float dx = m_kept[i][0] - light.x, dy = m_kept[i][1] - light.y, dz = m_kept[i][2] - light.z;
			if (dx * dx + dy * dy + dz * dz < MERGE_DISTANCE * MERGE_DISTANCE)
				return true;
		}
		return false;
	}

	Flames m_groups[MAX_GROUPS];
	int m_count;
	float m_kept[MAX_LIGHTS][3];		///< the last pick's lights, which clear() keeps
	int m_keptCount;
};

}	// namespace FireLights

// The Firelight option's explosions.  An FX list's light pulse sits on the ground it burst on, where flat
// ground takes none of its facing light, and shrinks as it fades, so a tank's death (85 units) lit
// little past its own fireball.  Here the pulse is lifted over the blast, reaches further and keeps
// that reach while it fades.  The Ray Traced level traces it from there like any other slot.
namespace ExplosionLights {

static const float MIN_RANGE = 50.0f;				///< the FX list's radius under which a pulse is a muzzle flash or a hit
static const float MAX_INNER = 2.0f;				///< an FX list's pulse has an inner reach of 1; a decoy flare's is its height
static const float MIN_FADE_SECONDS = 0.12f;	///< a gun's flash is gone sooner, however wide (a heroic Comanche's reaches 60)
static const float PALE_SHARE = 0.75f;			///< weakest channel over strongest: a nuke's or a stun's white and the Particle Cannon's foot stay as they are
static const float REACH_SCALE = 1.9f;			///< times the FX list's radius
static const float MAX_REACH = 420.0f;			///< the scale stops here; a wider pulse keeps its own radius
static const float LIFT_SHARE = 0.25f;			///< of the reach, over the ground it burst on
static const float MAX_LIFT = 100.0f;				///< over the roof of a building going down
static const float INNER_SHARE = 0.1f;			///< of the reach at full strength
static const float GAIN = 1.5f;
static const float AMBIENT_SHARE = 0.3f;		///< of the light, on every surface it reaches whichever way it faces
static const float NEARNESS = 4.0f;					///< an explosion takes a slot as if this many times nearer the camera
static const float DARK_ROOM = 1.5f;				///< gain over the common cap on a night map, where 1.75 times dark is still dark
static const float NIGHT_LIGHT = 0.8f;			///< the map's own mean light at which an explosion has all of that room
static const float DAY_LIGHT = 1.2f;				///< and none, so sunlit sand does not burn out

struct Light {
	float reach, inner, lift;
};

inline bool isExplosion(float range, float inner, float fadeSeconds, float red, float green, float blue)
{
	const float strongest = fmaxf(red, fmaxf(green, blue));
	const float weakest = fminf(red, fminf(green, blue));
	return range >= MIN_RANGE && inner <= MAX_INNER && fadeSeconds >= MIN_FADE_SECONDS
		&& weakest < PALE_SHARE * strongest;
}

/// The light of a pulse whose FX list gave it this radius.
inline Light fromRange(float range)
{
	Light light;
	light.reach = fmaxf(range, fminf(range * REACH_SCALE, MAX_REACH));
	light.inner = light.reach * INNER_SHARE;
	light.lift = fminf(light.reach * LIFT_SHARE, MAX_LIFT);
	return light;
}

/// An explosion's room over the common cap (BLAST_LIGHT_SAMPLING) under this much light of the map's own.
inline float roomOn(const float scene[3])
{
	const float mean = (scene[0] + scene[1] + scene[2]) / 3.0f;
	const float dark = (DAY_LIGHT - mean) / (DAY_LIGHT - NIGHT_LIGHT);
	return DARK_ROOM * fmaxf(0.0f, fminf(1.0f, dark));
}

}	// namespace ExplosionLights

// Night lights: what lights up after dark throws light on the ground and the units beside it, in the
// same per pixel slots, after the fires.  A structure whose lit-window night model is showing, a street
// lamp and a searchlight's spot, keyed to the NIGHT model condition (W3DModelDraw::pickNightLights).
// The names are EA's art, so nothing here needs data.  Client only.
namespace NightLights {

enum {
	MAX_LIGHTS = 10,		///< a frame's night lights, after the fires' FireLights::MAX_LIGHTS of the 32 slots
	MAX_GLOWS = 256			///< lamp cards in view
};

enum Kind { NONE, LAMP, SPOT };

struct Light {
	float x, y, z, reach, inner;
	float red, green, blue;		///< the facing surface's light
	float ambient;						///< of that, on every surface it reaches whichever way it faces
	float hull;								///< how far round it its own building's walls reach, where a traced ray to it ends; 0 for none
	float glowX, glowY, glowZ, glowSize;	///< the lamp's own card; size 0 for none
	unsigned int id;					///< the drawable's, so its second draw module adds no second light
};

inline bool startsWithNoCase(const char *a, const char *front)
{
	for (; *front; ++a, ++front) {
		const char ca = (*a >= 'A' && *a <= 'Z') ? (char)(*a + 32) : *a;
		const char cb = (*front >= 'A' && *front <= 'Z') ? (char)(*front + 32) : *front;
		if (ca != cb)
			return false;
	}
	return true;
}

inline bool sameNoCase(const char *a, const char *b)
{
	return strlen(a) == strlen(b) && startsWithNoCase(a, b);
}

/// A night model with its windows lit: EA's are named with a last suffix that holds an N (_N, _DN,
/// _NS, _A4N...).  One that also holds an R (rubble) or an E (wrecked) stays dark, and so does an
/// animation's model (_Sanm, _1ANM, the Sneak Attack's).
inline bool isLitNightModel(const char *name)
{
	const char *suffix = 0;
	for (const char *c = name; *c; ++c)
		if (*c == '_')
			suffix = c;
	if (suffix == 0)
		return false;
	bool night = false;
	char previous = 0;
	for (const char *c = suffix + 1; *c; ++c) {
		const char l = (*c >= 'A' && *c <= 'Z') ? (char)(*c + 32) : *c;
		if (l == 'r' || l == 'e' || (l == 'm' && previous == 'n'))
			return false;
		night = night || l == 'n';
		previous = l;
	}
	return night;
}

/// The street lamps' and the searchlight's models, whole: a lamp's damaged model (_D) is out.
inline Kind kindOfModel(const char *name)
{
	static const char *const LAMPS[] = { "PMStrtLamp", "PMLamp01", "PEStrtLamp", "PAStrtLamp",
		"PMLitPol01", "PMLitPol02", "PMOStrLmp", "CBStadLight" };
	for (unsigned i = 0; i < sizeof(LAMPS) / sizeof(LAMPS[0]); ++i)
		if (sameNoCase(name, LAMPS[i]))
			return LAMP;
	return sameNoCase(name, "Searchlight") ? SPOT : NONE;
}

/// A lamp, out of its model's world box: a light under the lamp head pooling round the pole, and a card on the head.
inline Light lamp(float cx, float cy, float top, float height)
{
	Light light;
	light.x = cx; light.y = cy; light.z = top - 2.0f;
	const float reach = height * 2.4f;
	light.reach = reach < 70.0f ? 70.0f : (reach > 240.0f ? 240.0f : reach);
	light.inner = 8.0f;
	light.red = 0.9f; light.green = 0.66f; light.blue = 0.36f;
	light.ambient = 0.25f;
	light.hull = 0.0f;
	light.glowX = cx; light.glowY = cy; light.glowZ = top - 1.0f;
	const float size = height * 0.35f;
	light.glowSize = size < 10.0f ? 10.0f : (size > 40.0f ? 40.0f : size);
	light.id = 0;
	return light;
}

/// A building whose windows are lit, out of its model's world box: inside it a little above the
/// ground, so its own walls and roof face away and only the ground round it and what stands there
/// take the light.  A traced ray would meet those walls first, so it ends at the hull, the circle round
/// the building's corners.  No card: the windows glow by themselves (selflit.h).
inline Light building(float cx, float cy, float bottom, float halfX, float halfY, float height)
{
	Light light;
	const float half = sqrtf(halfX * halfX + halfY * halfY);
	light.x = cx; light.y = cy;
	light.z = bottom + (height * 0.4f < 35.0f ? height * 0.4f : 35.0f);
	light.reach = half + 60.0f < 260.0f ? half + 60.0f : 260.0f;
	light.inner = half * 0.6f;
	light.red = 0.85f; light.green = 0.55f; light.blue = 0.22f;
	light.ambient = 0.08f;
	light.hull = half;
	light.glowX = light.glowY = light.glowZ = light.glowSize = 0.0f;
	light.id = 0;
	return light;
}

/// The buildings whose own lamps are not a warm window's: the USA reactor's green rods and shutters and
/// the Airfield's cold floodlights.  A model by the front of its name, so all its night states count.
inline void colourByModel(const char *model, Light &light)
{
	static const struct { const char *front; float red, green, blue; } COLOURS[] = {
		{ "ABPwrPlant", 0.50f, 0.80f, 0.20f },
		{ "ABArFrcCmd", 0.62f, 0.70f, 0.80f },
	};
	for (const auto &colour : COLOURS) {
		if (startsWithNoCase(model, colour.front)) {
			light.red = colour.red; light.green = colour.green; light.blue = colour.blue;
			return;
		}
	}
}

/// A searchlight: a white pool where its beam comes down, and a card on the lamp.
inline Light spot(float x, float y, float ground, float headX, float headY, float headZ)
{
	Light light;
	light.x = x; light.y = y; light.z = ground + 20.0f;
	light.reach = 70.0f;
	light.inner = 15.0f;
	light.red = 0.8f; light.green = 0.8f; light.blue = 0.85f;
	light.ambient = 0.2f;
	light.hull = 0.0f;
	light.glowX = headX; light.glowY = headY; light.glowZ = headZ; light.glowSize = 18.0f;
	light.id = 0;
	return light;
}

/// A prop (a lamp made client side, which takes no NIGHT condition) lit at this much night, 0 to 1:
/// each spot of the map from a threshold of its own between 0.35 and 0.65, so a street comes on lamp by lamp.
inline bool propLit(float nightAmount, float x, float y)
{
	const unsigned int h = (unsigned int)(int)floorf(x / 16.0f) * 73856093u ^ (unsigned int)(int)floorf(y / 16.0f) * 19349663u;
	return nightAmount >= 0.35f + 0.3f * (float)(h % 1000u) / 1000.0f;
}

/// What a pixel is lit by where the scene's own light is that, which a lamp's gain on it is weighed by.
/// Over each channel of the moon alone, Dark Night's blue one (0.29, 0.39, 0.87 summed) turned the lit
/// ground orange, so each is taken halfway towards their mean.  The floor keeps a near black map from
/// turning a lamp into a floodlight.
inline void lampBase(const float scene[3], float base[3])
{
	const float mean = (scene[0] + scene[1] + scene[2]) / 3.0f;
	for (int c = 0; c < 3; ++c)
		base[c] = sqrtf((scene[c] > 0.15f ? scene[c] : 0.15f) * (mean > 0.15f ? mean : 0.15f));
}

/// A vehicle's headlight, a warm white: its light at the surface it faces.
static const float HEADLIGHT[3] = { 1.6f, 1.48f, 1.25f };

}	// namespace NightLights

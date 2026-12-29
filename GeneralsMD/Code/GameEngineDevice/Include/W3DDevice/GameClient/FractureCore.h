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

// FractureCore.h: a structure cut into fragments that together are its model (.lwfrag), the death it
// was baked to come down by (.lwcollapse), and the hole a hit knocks into it.  The formats are the
// wrapper's experiments/proofs/2026-11-20/fracture-look/README.md, written by lwfrag.py and
// lwcollapse.py there; both are little endian, as every target this builds for is.
//
// The hole is the client's alone (W3DFractureDraw): the logic only says where a hit landed and how
// wide its blast was, and health alone decides when the structure falls.  So a hit takes the
// fragments where it landed and never one whose loss would leave another standing fragment with no
// way down to the ground through its neighbours: a hole, never a collapse.  Nothing here knows the
// engine: test_fracture includes it bare.

#pragma once

#ifndef FRACTURE_CORE_H
#define FRACTURE_CORE_H

#include <algorithm>
#include <ctype.h>
#include <math.h>
#include <string>
#include <string.h>
#include <vector>

namespace Fracture {

/// MATERIAL_HOUSE: cut from a retail HOUSECOLOR mesh, drawn in the colour the model's own house mesh wears.
enum { MATERIAL_INNER = 1, MATERIAL_ALPHA_TEST = 2, MATERIAL_DECAL = 4, MATERIAL_HOUSE = 8 };
/// FRAGMENT_SINKS: a flag, a tarp or a sliver with no wall behind it, which would lie on the ruin as a
/// plate: in a plain fall it drops straight down with the rest and goes into the ground as it lands.
enum { FRAGMENT_GROUND = 1, FRAGMENT_SINKS = 2 };
enum { COLLAPSE_STAYS = 1, COLLAPSE_KICKED = 2 };

/// A fragment whose lowest point is under this stands on the ground, flag or not: the fortress's
/// block sits on a 2.5 high plinth ring with nothing under its middle (README, the support rule).
const float GROUNDED_BELOW = 3.0f;

struct Material
{
	std::string texture;			///< LWFort_Stone.tga, LWFrag_InnerStone.tga
	unsigned char flags;			///< MATERIAL_*
	unsigned char cls;				///< an inner material's class, 1 stone to 5 sand
};

struct Vertex { float pos[3]; float normal[3]; float uv[2]; };		///< model space, V bottom-up
struct Triangle { unsigned short index[3]; unsigned short material; };	///< indices into its fragment's vertices

struct Fragment
{
	float centroid[3];
	float volume;
	unsigned char cls;
	unsigned char flags;			///< FRAGMENT_*
	unsigned short part;			///< the W3D mesh, in file order, that holds most of it
	unsigned firstNeighbour, neighbours;
	unsigned firstVertex, vertices;
	unsigned firstTriangle, triangles;
	float boxMin[3], boxMax[3];
	bool grounded;
};

struct Asset
{
	float boxMin[3], boxMax[3];
	std::vector<Material> materials;
	std::vector<Fragment> fragments;
	std::vector<unsigned> neighbours;		///< every fragment's, one after another
	std::vector<Vertex> vertices;
	std::vector<Triangle> triangles;
	float volume;												///< all of it
};

/// One key of a baked fall: where the fragment's centroid is (model space) and how it is turned.
struct Key { float pos[3]; float rot[4]; };		///< quaternion x y z w

struct Track
{
	unsigned start, count, firstKey;		///< the keys of frames start .. start + count - 1
	unsigned char flags;								///< COLLAPSE_*
};

struct Collapse
{
	float angle;									///< the way it falls, degrees from model +x anticlockwise
	unsigned fps, frames;
	std::vector<Track> tracks;		///< one a fragment
	std::vector<Key> keys;
};

namespace detail {

struct Reader
{
	const unsigned char *at, *end;
	bool ok;
	bool take( void *out, size_t n )
	{
		if( !ok || (size_t)( end - at ) < n ) { ok = false; return false; }
		memcpy( out, at, n );
		at += n;
		return true;
	}
	size_t left() const { return ok ? (size_t)( end - at ) : 0; }
	unsigned u32() { unsigned v = 0; take( &v, 4 ); return v; }
	unsigned short u16() { unsigned short v = 0; take( &v, 2 ); return v; }
	unsigned char u8() { unsigned char v = 0; take( &v, 1 ); return v; }
	float f32() { float v = 0.0f; take( &v, 4 ); return v; }
	short s16() { short v = 0; take( &v, 2 ); return v; }
};

inline float distanceSquared( const float a[3], const float b[3] )
{
	const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
	return x * x + y * y + z * z;
}

}	// namespace detail

/// Reads a .lwfrag, version 1.  FALSE, and out half filled, for anything it does not hold up to.
inline bool parse( const unsigned char *data, size_t size, Asset &out )
{
	detail::Reader r = { data, data + size, true };
	char magic[4];
	if( !r.take( magic, 4 ) || memcmp( magic, "LWFR", 4 ) != 0 || r.u32() != 1 )
		return false;
	const unsigned materials = r.u32(), fragments = r.u32();
	for( int k = 0; k < 3; ++k ) out.boxMin[k] = r.f32();
	for( int k = 0; k < 3; ++k ) out.boxMax[k] = r.f32();
	if( !r.ok || materials > 1024 || (size_t)materials * 36 > r.left() || (size_t)fragments * 32 > r.left() )
		return false;
	out.materials.resize( materials );
	for( unsigned m = 0; m < materials; ++m )
	{
		Material &mat = out.materials[m];
		char texture[33] = { 0 };
		r.take( texture, 32 );
		mat.texture = texture;
		mat.flags = r.u8();
		mat.cls = r.u8();
		r.u16();
	}
	out.fragments.resize( fragments );
	out.neighbours.clear();
	out.vertices.clear();
	out.triangles.clear();
	out.volume = 0.0f;
	for( unsigned i = 0; i < fragments && r.ok; ++i )
	{
		Fragment &f = out.fragments[i];
		for( int k = 0; k < 3; ++k ) f.centroid[k] = r.f32();
		f.volume = r.f32();
		f.cls = r.u8();
		f.flags = r.u8();
		f.part = r.u16();
		const unsigned adjacent = r.u32(), vertices = r.u32(), triangles = r.u32();
		if( !r.ok || (size_t)adjacent * 8 + (size_t)vertices * 32 + (size_t)triangles * 8 > r.left() || vertices > 65535 )
			return false;
		f.firstNeighbour = (unsigned)out.neighbours.size();
		f.neighbours = adjacent;
		for( unsigned k = 0; k < adjacent; ++k )
		{
			out.neighbours.push_back( r.u32() );
			r.f32();		// the shared face's area: the support rule only asks whether they touch
		}
		f.firstVertex = (unsigned)out.vertices.size();
		f.vertices = vertices;
		for( int k = 0; k < 3; ++k ) { f.boxMin[k] = 1e30f; f.boxMax[k] = -1e30f; }
		for( unsigned k = 0; k < vertices; ++k )
		{
			Vertex v;
			r.take( &v, sizeof( v ) );
			for( int c = 0; c < 3; ++c )
			{
				f.boxMin[c] = std::min( f.boxMin[c], v.pos[c] );
				f.boxMax[c] = std::max( f.boxMax[c], v.pos[c] );
			}
			out.vertices.push_back( v );
		}
		f.firstTriangle = (unsigned)out.triangles.size();
		f.triangles = triangles;
		for( unsigned k = 0; k < triangles; ++k )
		{
			Triangle t;
			if( !r.take( &t, sizeof( t ) ) || t.index[0] >= vertices || t.index[1] >= vertices || t.index[2] >= vertices || t.material >= materials )
				return false;
			out.triangles.push_back( t );
		}
		f.grounded = ( f.flags & FRAGMENT_GROUND ) != 0 || ( vertices > 0 && f.boxMin[2] < GROUNDED_BELOW );
		out.volume += f.volume;
	}
	for( size_t k = 0; k < out.neighbours.size(); ++k )
		if( out.neighbours[k] >= fragments )
			return false;
	return r.ok && r.at == r.end;
}

/// Reads a .lwcollapse, version 1, for an asset of this many fragments.
/** One version 1 block: a whole collapse, falling one way. */
inline bool parseCollapse( const unsigned char *data, size_t size, size_t fragments, Collapse &out )
{
	detail::Reader r = { data, data + size, true };
	char magic[4];
	if( !r.take( magic, 4 ) || memcmp( magic, "LWCO", 4 ) != 0 || r.u32() != 1 )
		return false;
	out.angle = 0.0f;
	const unsigned count = r.u32();
	out.fps = r.u16();
	out.frames = r.u16();
	const float unit = r.f32();
	const unsigned total = r.u32();
	if( !r.ok || count != fragments || out.fps == 0 || (size_t)count * 12 + (size_t)total * 14 != r.left() )
		return false;
	out.tracks.resize( count );
	for( unsigned i = 0; i < count; ++i )
	{
		Track &t = out.tracks[i];
		t.start = r.u16();
		t.count = r.u16();
		t.firstKey = r.u32();
		t.flags = r.u8();
		r.u8();
		r.u16();
		if( (size_t)t.firstKey + t.count > total )
			return false;
	}
	out.keys.resize( total );
	for( unsigned k = 0; k < total; ++k )
	{
		Key &key = out.keys[k];
		for( int c = 0; c < 3; ++c ) key.pos[c] = r.s16() * unit;
		float length = 0.0f;
		for( int c = 0; c < 4; ++c ) { key.rot[c] = r.s16() / 32767.0f; length += key.rot[c] * key.rot[c]; }
		length = length > 0.0f ? 1.0f / sqrtf( length ) : 1.0f;
		for( int c = 0; c < 4; ++c ) key.rot[c] *= length;
	}
	return r.ok;
}

/** A .lwcollapse file, version 1 (one way down) or 2: the same header with a track count where the
	key total was, then a table of (angle, offset, size) and the version 1 blocks one after another,
	one a way it can fall. */
inline bool parseCollapses( const unsigned char *data, size_t size, size_t fragments, std::vector<Collapse> &out )
{
	const size_t HEADER = 24, TABLE_ENTRY = 12;
	out.clear();
	detail::Reader r = { data, data + size, true };
	char magic[4];
	if( !r.take( magic, 4 ) || memcmp( magic, "LWCO", 4 ) != 0 )
		return false;
	const unsigned version = r.u32();
	if( version == 1 )
	{
		out.resize( 1 );
		return parseCollapse( data, size, fragments, out[0] );
	}
	if( version != 2 )
		return false;
	r.u32();		// fragments, fps, frames and the unit again: every block carries its own
	r.u16();
	r.u16();
	r.f32();
	const unsigned count = r.u32();
	if( !r.ok || count == 0 || HEADER + (size_t)count * TABLE_ENTRY > size )
		return false;
	out.resize( count );
	for( unsigned t = 0; t < count; ++t )
	{
		const float angle = r.f32();
		const unsigned offset = r.u32(), length = r.u32();
		if( !r.ok || (size_t)offset + length > size || !parseCollapse( data + offset, length, fragments, out[t] ) )
		{
			out.clear();
			return false;
		}
		out[t].angle = angle;
	}
	return true;
}

/** The way down nearest a direction (degrees, model space): the tower falls away from its killer. */
inline size_t nearestCollapse( const std::vector<Collapse> &collapses, float angle )
{
	size_t best = 0;
	float bestOff = 361.0f;
	for( size_t i = 0; i < collapses.size(); ++i )
	{
		float off = fmodf( collapses[i].angle - angle, 360.0f );
		off = off < 0.0f ? off + 360.0f : off;
		off = off > 180.0f ? 360.0f - off : off;
		if( off < bestOff )
		{
			bestOff = off;
			best = i;
		}
	}
	return best;
}

/** A fragment's baked pose at a frame after the death, between keys.  FALSE while it still stands as
	built: a stump that never moves, or a frame before its track starts.  After its last key it rests
	there.  The writer keeps a track's quaternions on one hemisphere, so a plain blend never flips. */
inline bool trackPose( const Collapse &c, unsigned fragment, float frame, float pos[3], float rot[4] )
{
	const Track &t = c.tracks[fragment];
	if( t.count == 0 || frame < (float)t.start )
		return false;
	float local = frame - (float)t.start;
	const float last = (float)( t.count - 1 );
	local = local < last ? local : last;
	const unsigned i = (unsigned)local;
	const unsigned j = i + 1 < t.count ? i + 1 : i;
	const float blend = local - (float)i;
	const Key &a = c.keys[t.firstKey + i], &b = c.keys[t.firstKey + j];
	float length = 0.0f;
	for( int k = 0; k < 3; ++k ) pos[k] = a.pos[k] + ( b.pos[k] - a.pos[k] ) * blend;
	for( int k = 0; k < 4; ++k ) { rot[k] = a.rot[k] + ( b.rot[k] - a.rot[k] ) * blend; length += rot[k] * rot[k]; }
	length = length > 0.0f ? 1.0f / sqrtf( length ) : 1.0f;
	for( int k = 0; k < 4; ++k ) rot[k] *= length;
	return true;
}

/** A skin's fall: the structure as a row of slabs across its longer side that go over one after another, each
	onto the next.  Model space. */
struct Dominoes
{
	int along;						///< 0 or 1, the axis of the row
	float way;						///< 1 or -1, the end of it they go over toward
	float low, width;			///< where the row begins, and one slab's share of it
	int count;
	float lean;						///< how far over a slab comes to lie on the next one, radians
};
const float DOMINO_FALLS = 0.8f;		// seconds a slab takes to go over
const float DOMINO_NEXT = 0.17f;		// seconds after it that the next one goes

inline Dominoes rowOf( const Asset &a, float way )
{
	const float SLAB_WIDTH = 14.0f, STEEPEST = 0.9f;
	const int FEWEST = 3, MOST = 8;
	Dominoes row;
	row.along = a.boxMax[1] - a.boxMin[1] > a.boxMax[0] - a.boxMin[0] ? 1 : 0;
	row.way = way < 0.0f ? -1.0f : 1.0f;
	row.low = a.boxMin[row.along];
	const float length = a.boxMax[row.along] - row.low;
	row.count = std::min( std::max( (int)( length / SLAB_WIDTH ), FEWEST ), MOST );
	row.width = length / (float)row.count;
	row.lean = acosf( std::min( STEEPEST, row.width / std::max( a.boxMax[2], row.width ) ) );
	return row;
}

/// Which slab a point is in, counted in the order they go.
inline int dominoAt( const Dominoes &row, const float at[3] )
{
	const int slab = std::min( std::max( (int)( ( at[row.along] - row.low ) / row.width ), 0 ), row.count - 1 );
	return row.way > 0.0f ? slab : row.count - 1 - slab;
}

/// The seconds after the first one starts that this slab has come down.
inline float dominoDown( int domino ) { return (float)domino * DOMINO_NEXT + DOMINO_FALLS; }

/// Where a point of that slab is by then, turned about the foot of the side it goes over; returns how far over, radians.
inline float dominoPose( const Dominoes &row, int domino, const float at[3], float seconds, float out[3] )
{
	const float share = std::min( std::max( 1.0f - ( dominoDown( domino ) - seconds ) / DOMINO_FALLS, 0.0f ), 1.0f );
	const float over = row.lean * share * share;
	const int slab = row.way > 0.0f ? domino : row.count - 1 - domino;
	const float foot = row.low + row.width * (float)( row.way > 0.0f ? slab + 1 : slab );
	const float ahead = ( at[row.along] - foot ) * row.way;
	memcpy( out, at, 3 * sizeof( float ) );
	out[row.along] = foot + row.way * ( ahead * cosf( over ) + at[2] * sinf( over ) );
	out[2] = at[2] * cosf( over ) - ahead * sinf( over );
	return over;
}

/** A skin's fall into itself, before it is thrown out again: where a point is once share of that has gone, 0 to 1,
	drawn slowly and then ever faster to the middle and wound round it; returns how far round, radians. */
inline float pulledIn( const float at[3], float middleHeight, float share, float out[3] )
{
	const float PULL = 0.62f, WOUND = 0.9f;
	const float gone = std::min( std::max( share, 0.0f ), 1.0f );
	const float left = 1.0f - PULL * gone * gone * gone;
	const float round = WOUND * gone * gone;
	out[0] = left * ( at[0] * cosf( round ) - at[1] * sinf( round ) );
	out[1] = left * ( at[0] * sinf( round ) + at[1] * cosf( round ) );
	out[2] = middleHeight + left * ( at[2] - middleHeight );
	return round;
}

/// A box in the world, as a piece of the ruin lies.
struct Box { float low[3], high[3]; };

/** How far each piece of a ruin falls to rest on what is under it: lowest first, a piece is held by the
	ground under it (ground[i]) or by a lower box reaching at least inset across it on both axes, at
	that box's top or its own foot, whichever is lower; one with more than minGap of air below it drops
	by that much, and the pieces above it see it where it lands.  Boxes: a piece held by a neighbour's
	corner it does not touch stays where it is, never sinks.  0 for a piece that stays. */
inline void dropGaps( const std::vector<Box> &boxes, const std::vector<float> &ground, float minGap, float inset,
	std::vector<float> &gaps )
{
	struct Order
	{
		float z;
		unsigned i;
		bool operator<( const Order &o ) const { return z < o.z || ( z == o.z && i < o.i ); }
	};
	std::vector<Order> order( boxes.size() );
	for( size_t i = 0; i < boxes.size(); ++i )
	{
		order[i].z = boxes[i].low[2];
		order[i].i = (unsigned)i;
	}
	std::sort( order.begin(), order.end() );
	gaps.assign( boxes.size(), 0.0f );
	std::vector<Box> landed( boxes );
	for( size_t k = 0; k < order.size(); ++k )
	{
		Box &p = landed[order[k].i];
		float support = ground[order[k].i];
		for( size_t j = 0; j < k && p.low[2] - support > minGap; ++j )
		{
			const Box &q = landed[order[j].i];
			if( q.high[0] - inset > p.low[0] && q.low[0] + inset < p.high[0] && q.high[1] - inset > p.low[1] && q.low[1] + inset < p.high[1] )
				support = std::max( support, std::min( q.high[2], p.low[2] ) );
		}
		const float gap = p.low[2] - support;
		if( gap <= minGap )
			continue;
		gaps[order[k].i] = gap;
		p.low[2] -= gap;
		p.high[2] -= gap;
	}
}

/// How many standing fragments reach the ground through standing neighbours.
inline unsigned supportedCount( const Asset &a, const std::vector<unsigned char> &standing,
	std::vector<unsigned> &queue, std::vector<unsigned char> &seen )
{
	const size_t n = a.fragments.size();
	seen.assign( n, 0 );
	queue.clear();
	for( size_t i = 0; i < n; ++i )
		if( standing[i] && a.fragments[i].grounded )
		{
			seen[i] = 1;
			queue.push_back( (unsigned)i );
		}
	for( size_t q = 0; q < queue.size(); ++q )
	{
		const Fragment &f = a.fragments[queue[q]];
		for( unsigned k = 0; k < f.neighbours; ++k )
		{
			const unsigned j = a.neighbours[f.firstNeighbour + k];
			if( standing[j] && !seen[j] )
			{
				seen[j] = 1;
				queue.push_back( j );
			}
		}
	}
	return (unsigned)queue.size();
}

/// How many of a fragment's nine samples lie in the sphere: its centroid and its box's corners pulled
/// 40% of the way in, as destruction.py samples a blast.
inline int samplesInside( const Fragment &f, const float point[3], float radius )
{
	const float r2 = radius * radius;
	int inside = detail::distanceSquared( f.centroid, point ) <= r2 ? 1 : 0;
	for( int corner = 0; corner < 8; ++corner )
	{
		float p[3];
		for( int k = 0; k < 3; ++k )
		{
			const float edge = ( corner >> k ) & 1 ? f.boxMax[k] : f.boxMin[k];
			p[k] = edge + ( f.centroid[k] - edge ) * 0.4f;
		}
		inside += detail::distanceSquared( p, point ) <= r2 ? 1 : 0;
	}
	return inside;
}

/// The squared distance from a point to a fragment's box, 0 inside it.
inline float boxDistanceSquared( const Fragment &f, const float point[3] )
{
	float d = 0.0f;
	for( int k = 0; k < 3; ++k )
	{
		const float out = point[k] < f.boxMin[k] ? f.boxMin[k] - point[k] : ( point[k] > f.boxMax[k] ? point[k] - f.boxMax[k] : 0.0f );
		d += out * out;
	}
	return d;
}

/// Where something that leans on a building is: the corners of its box and the middle, model space.
struct Leaning
{
	enum { POINTS = 9 };
	float points[POINTS][3];
	std::vector<unsigned> fragments;		///< what it leans on (leanOn): it goes with the first of them that does
};

/** Finds the fragments each thing leans on: for each of its points the one whose box is nearest, of several
	the point lies in the one whose centroid is.  A thing none of whose points comes near a fragment hangs on
	another, as a flag does on its pole, and goes with that one. */
inline void leanOn( const Asset &a, std::vector<Leaning> &things )
{
	const float HANGS_FREE = 3.0f;
	std::vector<unsigned char> hangs( things.size(), 1 );
	for( size_t t = 0; t < things.size(); ++t )
		for( int p = 0; p < Leaning::POINTS; ++p )
		{
			const float *point = things[t].points[p];
			unsigned best = 0;
			std::pair<float, float> nearest;
			for( size_t f = 0; f < a.fragments.size(); ++f )
			{
				const std::pair<float, float> distance( boxDistanceSquared( a.fragments[f], point ), detail::distanceSquared( a.fragments[f].centroid, point ) );
				if( f > 0 && !( distance < nearest ) )
					continue;
				nearest = distance;
				best = (unsigned)f;
			}
			if( nearest.first <= HANGS_FREE * HANGS_FREE )
				hangs[t] = 0;
			if( std::find( things[t].fragments.begin(), things[t].fragments.end(), best ) == things[t].fragments.end() )
				things[t].fragments.push_back( best );
		}
	for( size_t t = 0; t < things.size(); ++t )
	{
		if( !hangs[t] )
			continue;
		float nearest = -1.0f;
		for( size_t o = 0; o < things.size(); ++o )
			for( int p = 0; !hangs[o] && p < Leaning::POINTS * Leaning::POINTS; ++p )
			{
				const float distance = detail::distanceSquared( things[t].points[p / Leaning::POINTS], things[o].points[p % Leaning::POINTS] );
				if( nearest >= 0.0f && distance >= nearest )
					continue;
				nearest = distance;
				things[t].fragments = things[o].fragments;
			}
	}
}

/** The fragments a hit at point (model space) with a hole of this radius knocks out, nearest first,
	and takes them out of standing: those whose centroid or at least half their samples lie in the hole
	(a hit lands on the surface, so half the hole is air and the centroid rule is what reaches a fortress
	block's ten units), or when there
	is none the one fragment nearest the point whose box comes within the radius.  Never a kept one
	(a gun), never more volume than budget, and never one whose loss would leave a fragment that still
	reaches the ground unable to.  A fragment that stood on nothing from the start (a part the cut left
	loose) is never taken either, since its loss would change nothing that count can see. */
inline void knockOut( const Asset &a, std::vector<unsigned char> &standing, const std::vector<unsigned char> &kept,
	const float point[3], float radius, float budget, std::vector<unsigned> &out )
{
	out.clear();
	struct Candidate
	{
		float d2;
		unsigned i;
		bool operator<( const Candidate &o ) const { return d2 < o.d2 || ( d2 == o.d2 && i < o.i ); }
	};
	std::vector<Candidate> candidates;
	float nearestBox = radius * radius;
	int nearest = -1;
	for( size_t i = 0; i < a.fragments.size(); ++i )
	{
		if( !standing[i] || kept[i] )
			continue;
		const Fragment &f = a.fragments[i];
		const float d2 = detail::distanceSquared( f.centroid, point );
		if( d2 <= radius * radius || samplesInside( f, point, radius ) * 2 >= 9 )
		{
			Candidate c = { d2, (unsigned)i };
			candidates.push_back( c );
		}
		else
		{
			const float box = boxDistanceSquared( f, point );
			if( box < nearestBox )
			{
				nearestBox = box;
				nearest = (int)i;
			}
		}
	}
	if( candidates.empty() && nearest >= 0 )
	{
		Candidate c = { 0.0f, (unsigned)nearest };
		candidates.push_back( c );
	}
	std::sort( candidates.begin(), candidates.end() );

	std::vector<unsigned> queue;
	std::vector<unsigned char> seen;
	unsigned supported = supportedCount( a, standing, queue, seen );
	float used = 0.0f;
	for( size_t c = 0; c < candidates.size(); ++c )
	{
		const unsigned i = candidates[c].i;
		if( used + a.fragments[i].volume > budget )
			continue;
		standing[i] = 0;
		const unsigned now = supportedCount( a, standing, queue, seen );
		if( now + 1 == supported )
		{
			supported = now;
			used += a.fragments[i].volume;
			out.push_back( i );
		}
		else
			standing[i] = 1;
	}
}

/** A W3D name as the fragments' look follows it, lower case: a mesh by its part after the container's
	dot (ABBtCmdHQ_D.WALL01 and ABBtCmdHQ.WALL01 are both wall01), a texture without its extension. */
inline std::string meshKey( const char *full )
{
	const char *dot = full ? strchr( full, '.' ) : NULL;
	std::string key = dot ? dot + 1 : ( full ? full : "" );
	for( size_t i = 0; i < key.size(); ++i )
		key[i] = (char)tolower( (unsigned char)key[i] );
	return key;
}

inline std::string textureKey( const char *name )
{
	std::string key = name ? name : "";
	const size_t dot = key.rfind( '.' );
	if( dot != std::string::npos )
		key.resize( dot );
	for( size_t i = 0; i < key.size(); ++i )
		key[i] = (char)tolower( (unsigned char)key[i] );
	return key;
}

/// One mesh of a model, in its sub-object order: its key and its textures' keys, as its material info lists them.
struct MeshLook
{
	std::string mesh;
	std::vector<std::string> textures;
};

/** How long the rebuilt art's ending on a texture key is, 0 for retail's own sheet: "_r", or "_rr" where
	retail's sheet of the ruin has the "_r" name already (CBMogDis03_R). */
inline size_t rebuiltEnding( const std::string &key )
{
	static const char *const ENDINGS[] = { "_rr", "_r" };
	for( size_t i = 0; i < sizeof( ENDINGS ) / sizeof( ENDINGS[0] ); ++i )
	{
		const size_t length = strlen( ENDINGS[i] );
		if( key.size() > length && key.compare( key.size() - length, length, ENDINGS[i] ) == 0 )
			return length;
	}
	return 0;
}

/** A texture key down to the sheet it was made from: a team coloured copy's "#<colour>#" or a hue
	shifted copy's "#", extension and "!H..S..V.." off, and the rebuilt art's ending off. */
inline std::string sheetStem( const std::string &key )
{
	const size_t hash = key.rfind( '#' );
	std::string stem = hash == std::string::npos ? key : key.substr( hash + 1 );
	const size_t bang = stem.find( '!' );
	if( bang != std::string::npos )
		stem.resize( bang );
	const size_t dot = stem.rfind( '.' );		// a hue shifted name's extension sits before its "!"
	if( dot != std::string::npos )
		stem.resize( dot );
	stem.resize( stem.size() - rebuiltEnding( stem ) );
	return stem;
}

/** Whether texture key `other` is the sheet `cut` or a state copy of it: the same stem, or it followed by
	up to four of the state letters the art uses (damaged D and E, night N, snow S, garrisoned G), after an
	underscore or not (nbrunway_DS_R, TRAirfld_ConcD, CBGCtage01_DNG). */
inline bool sameSheet( const std::string &cut, const std::string &other )
{
	static const size_t STATE_LETTERS_MAX = 4;
	const std::string base = sheetStem( cut ), stem = sheetStem( other );
	if( stem.compare( 0, base.size(), base ) != 0 )
		return false;
	size_t at = base.size();
	if( at < stem.size() && stem[at] == '_' )
		++at;
	if( stem.size() - at > STATE_LETTERS_MAX || ( at == stem.size() && at != base.size() ) )
		return false;
	for( ; at < stem.size(); ++at )
		if( strchr( "dnseg", stem[at] ) == NULL )
			return false;
	return true;
}

/** Where the texture of slot `slot` of a cut mesh sits in its counterpart: the slot wearing that sheet or
	its state copy, the sheet itself before a copy and the same slot first among equals (nbwall before
	nbwalls when both are there).  The damaged airfield lists the same twelve sheets as the cut one in
	another order, and taking the same slot put the posters on the runway.  A slot whose sheet the
	counterpart does not name keeps its place only when both list as many sheets and the counterpart's
	sheet there is none of the cut mesh's own (a skin's retexture).  -1 for none. */
inline int counterpartSlot( const MeshLook &cut, unsigned slot, const MeshLook &other )
{
	if( slot >= cut.textures.size() )
		return -1;
	const std::string stem = sheetStem( cut.textures[slot] );
	int found = -1, foundExact = -1;
	for( size_t k = 0; k < other.textures.size(); ++k )
	{
		if( !sameSheet( cut.textures[slot], other.textures[k] ) )
			continue;
		const bool exact = sheetStem( other.textures[k] ) == stem;
		int &best = exact ? foundExact : found;
		if( best < 0 || k == slot )
			best = (int)k;
	}
	if( foundExact >= 0 )
		return foundExact;
	if( found >= 0 || other.textures.size() != cut.textures.size() )
		return found;
	for( size_t k = 0; k < cut.textures.size(); ++k )
		if( sameSheet( cut.textures[k], other.textures[slot] ) )
			return -1;
	return (int)slot;
}

/// Where a texture sits in a model's meshes, the first mesh that wears it.  FALSE when none does.
inline bool findTexture( const std::vector<MeshLook> &model, const std::string &texture, unsigned &mesh, unsigned &slot )
{
	for( size_t m = 0; m < model.size(); ++m )
		for( size_t k = 0; k < model[m].textures.size(); ++k )
			if( model[m].textures[k] == texture )
			{
				mesh = (unsigned)m;
				slot = (unsigned)k;
				return true;
			}
	return false;
}

/// A sheet's key without the state letters after its last underscore: cbairport_ds to cbairport.
inline std::string withoutState( const std::string &sheet )
{
	const size_t underscore = sheet.rfind( '_' );
	const bool isStateCopy = underscore != std::string::npos && sheet.find_first_not_of( "dnseg", underscore + 1 ) == std::string::npos;
	return isStateCopy ? sheet.substr( 0, underscore ) : sheet;
}

/** Where a model wears a sheet or its state copy, on whatever mesh: the damaged and garrisoned civilian
	houses are modelled again, with other mesh names, over sheets laid out as the first.  The shortest name
	wins, CBAirport_D before the lit windows' CBAirport_DN.  A house cut on a snow map wears a copy itself,
	and its damaged one is CBAirport_DS: another copy of the same sheet.  FALSE when no mesh wears one. */
inline bool findStateCopy( const std::vector<MeshLook> &model, const std::string &sheet, unsigned &mesh, unsigned &slot )
{
	size_t shortest = std::string::npos;
	for( size_t m = 0; m < model.size(); ++m )
		for( size_t k = 0; k < model[m].textures.size(); ++k )
		{
			const size_t length = sheetStem( model[m].textures[k] ).size();
			if( length >= shortest || !sameSheet( sheet, model[m].textures[k] ) )
				continue;
			shortest = length;
			mesh = (unsigned)m;
			slot = (unsigned)k;
		}
	const std::string stem = sheetStem( sheet ), plain = withoutState( stem );
	return shortest != std::string::npos || ( plain != stem && findStateCopy( model, plain, mesh, slot ) );
}

/** Whether a mesh of a garrisoned copy is something the garrison brought, sandbags, wire or its flag, and no
	wall of the house: the cut model has neither its name nor a sheet of its. */
inline bool isBroughtByGarrison( const std::vector<MeshLook> &cut, const MeshLook &worn )
{
	for( size_t m = 0; m < cut.size(); ++m )
	{
		if( cut[m].mesh == worn.mesh )
			return false;
		for( size_t k = 0; k < cut[m].textures.size(); ++k )
			for( size_t w = 0; w < worn.textures.size(); ++w )
				if( sameSheet( cut[m].textures[k], worn.textures[w] ) )
					return false;
	}
	return true;
}

/** A model's name as the asset manager's copies carry it, lower case: a team coloured, scaled or
	retextured copy is "#<colour>!<scale>!<old>><new>#<name>", a skin's "#K<skin>" before that. */
inline std::string modelKey( const char *name )
{
	const char *hash = name ? strrchr( name, '#' ) : NULL;
	std::string key = hash ? hash + 1 : ( name ? name : "" );
	for( size_t i = 0; i < key.size(); ++i )
		key[i] = (char)tolower( (unsigned char)key[i] );
	return key;
}

/// How many of the cut model's meshes have a namesake in another model.
inline unsigned sharedMeshes( const std::vector<MeshLook> &cut, const std::vector<MeshLook> &other )
{
	unsigned shared = 0;
	for( size_t c = 0; c < cut.size(); ++c )
		for( size_t m = 0; m < other.size(); ++m )
			if( other[m].mesh == cut[c].mesh )
			{
				++shared;
				break;
			}
	return shared;
}

/** The mesh of another model (the damaged, night, snow or garrisoned copy, a general's own) that stands
	for mesh `mesh` of the model the fragments were cut from: the first of its name.  Only a model that
	shares no mesh name at all (renamed throughout) is matched by place, and then only when both list as
	many meshes; a model that shares some names and lacks this one (a door state's other model, a copy
	with an extra plane first) has no counterpart for it.  -1 for none. */
inline int counterpart( const std::vector<MeshLook> &cut, unsigned mesh, const std::vector<MeshLook> &other )
{
	if( mesh >= cut.size() )
		return -1;
	for( size_t m = 0; m < other.size(); ++m )
		if( other[m].mesh == cut[mesh].mesh )
			return (int)m;
	return other.size() == cut.size() && sharedMeshes( cut, other ) == 0 ? (int)mesh : -1;
}

/** The draw a structure's fragments stand in for, from each of its model draws in module order: a
	score, -1 for one drawing no model now (pickModelDraw: the meshes it shares with the cut model, and
	more than all of them for the cut model itself).  The highest wins and the first of equals; with
	every score 0 the first that draws a model.  -1 when none draws one. */
inline int pickDraw( const std::vector<int> &shared )
{
	int best = -1, first = -1;
	for( size_t i = 0; i < shared.size(); ++i )
	{
		if( shared[i] < 0 )
			continue;
		if( first < 0 )
			first = (int)i;
		if( shared[i] > 0 && ( best < 0 || shared[i] > shared[best] ) )
			best = (int)i;
	}
	return best >= 0 ? best : first;
}

/** The damaged sheets a texture may have, in the order to try them: retail's <name>_D, then <name>D.  A
	rebuilt sheet's are rebuilt too, <name>_D_r. */
inline bool damagedNames( const char *name, std::string out[2] )
{
	const char *dot = name ? strrchr( name, '.' ) : NULL;
	if( dot == NULL )
		return false;
	const size_t rebuilt = rebuiltEnding( textureKey( name ) );
	const std::string base( name, dot - name - rebuilt ), ending = std::string( rebuilt ? "_r" : "" ) + dot;
	out[0] = base + "_D" + ending;
	out[1] = base + "D" + ending;
	return true;
}

}	// namespace Fracture

#endif // FRACTURE_CORE_H

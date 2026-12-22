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

// FractureCut.h: cuts a structure's own meshes into the fragments FractureCore.h breaks it by, so a
// building nobody cut beforehand (a civilian house, a mod's) comes apart without a file of its own.
// It is the wrapper's experiments/tools-fracture/cut.py, which made ReforgedFracture.big's sets, with
// its searches done on a grid:
//   - the skin: every triangle of the model clipped by Voronoi cells and left open, keeping its texture,
//     UVs and normals, so the fragments drawn whole are the model;
//   - the core: the inside of the building in blocks, found on a voxel grid and cut by the same cells
//     with closed faces in a rubble sheet, so a hole shows broken wall and not the far wall's back.
// The cells touching the ground are cut again at knee height, for the stumps a ruin stands on.  A mesh
// on a bone that moves is one fragment, uncut.  The same model always gives the same fragments: a save
// keeps the holes by fragment number.  Nothing here knows the engine: test_fracture includes it bare.

#pragma once

#ifndef FRACTURE_CUT_H
#define FRACTURE_CUT_H

#include "W3DDevice/GameClient/FractureCore.h"

#include <map>
#include <new>
#include <numeric>
#include <stdint.h>
#include <stdlib.h>

namespace Fracture {

struct CutCorner { float pos[3]; float normal[3]; float uv[2]; };		///< model space in the built pose, V bottom-up
struct CutTriangle { CutCorner corners[3]; unsigned short material; };

struct CutMesh
{
	std::vector<CutTriangle> triangles;
	bool moves;						///< on a bone that turns or slides: one fragment, never cut
};

/// What to cut: a mesh's place in the list is the part its fragments name.
struct CutModel
{
	std::vector<Material> materials;
	std::vector<CutMesh> meshes;
	std::string innerTexture;			///< the sheet the broken faces wear
	unsigned char innerClass;
};

/// The bones the game turns by code, which no animation gives away: a turret, a dish, a hangar door.
inline bool boneMovesByCode( const char *name )
{
	static const char *const MOVING[] = { "turret", "barrel", "recoil", "muzzle", "gun", "door", "rotor", "radar", "dish", "fan", "spin" };
	const std::string key = meshKey( name );
	for( size_t i = 0; i < sizeof( MOVING ) / sizeof( MOVING[0] ); ++i )
		if( key.find( MOVING[i] ) != std::string::npos )
			return true;
	return false;
}

namespace cutting {

/// The C heap for the cutter's own lists: it runs in jobs, and the game's operator new is one lock for every thread.
template<class T> struct HeapAllocator
{
	typedef T value_type;
	HeapAllocator() { }
	template<class U> HeapAllocator( const HeapAllocator<U> & ) { }
	T *allocate( size_t count )
	{
		void *const block = malloc( count * sizeof( T ) );
		if( block == NULL )
			throw std::bad_alloc();
		return (T *)block;
	}
	void deallocate( T *block, size_t ) { free( block ); }
};
template<class T, class U> bool operator==( const HeapAllocator<T> &, const HeapAllocator<U> & ) { return true; }
template<class T, class U> bool operator!=( const HeapAllocator<T> &, const HeapAllocator<U> & ) { return false; }

template<class T> using List = std::vector< T, HeapAllocator<T> >;
template<class Key, class Value> using Table = std::map< Key, Value, std::less<Key>, HeapAllocator< std::pair<const Key, Value> > >;

// Tuned on the GLA Command Center by the wrapper's fracture_hq.py; the cell count and the stumps scale
// from its size.
const double REFERENCE_VOLUME = 13478.0 * 67.5;		///< its footprint box times its height
const double REFERENCE_CELLS = 290.0;
const double CELLS_MIN = 24.0, CELLS_MAX = 320.0;
const double STUMP_SHARE = 0.15;									///< of the model's height
const double STUMP_MIN = 4.0, STUMP_MAX = 8.0;
const double LOW_WALL_HIGH = 12.0;								///< a yard wall this low is cut at STUMP_MIN, or it stands whole in the ruin
const double SLIVER = 1.0;												///< thinner than this across, a piece in the air goes with its neighbour
const double SKIN_THICK = 0.5;										///< a skin piece counts its area times this as volume
const double MOVING_THICK = 0.2;
const double SMALLEST_VOLUME = 0.3;
const double GROUP_GAP = 4.0;											///< pieces of one cell this close are one fragment
const double CONTACT = 0.05;											///< fragments this close touch
const double INNER_TILE = 1.0 / 32.0;							///< a broken face's UV a unit
const double VOXEL = 2.0;
const double VOXELS_MAX = 400000.0;								///< a mod's giant gets coarser voxels, not a longer load
const double WALL_THICK = 4.0, STOREY_HIGH = 12.0;	///< of the core left standing in a building; a soldier is 15 high
const size_t BLOCKS_MAX = 400;									///< of core, before the voxels grow
const double COARSER = 1.5;
const double SEED_RADIUS_MIN = 5.0, SEED_RADIUS_MAX = 14.0, SEED_RADIUS_PER_DEPTH = 0.45;
const unsigned SEED_TRIES = 24;										///< points drawn for each cell, the one farthest from the others kept
const double GROUND_SLAB_HIGH = 1.5;							///< a level triangle lying lower is pavement: no part in the inside test
const double GROUND_SLAB_LEVEL = 0.9;
const double ON_GROUND = 0.05;
const double ON_PLANE = 1e-6;
const double NOTHING = 1e-9;
const int CORNERS_MAX = 48;
const unsigned DRAW_INDICES_MAX = 65535;					///< W3DFractureDraw's chunks: 16 bit vertices and index counts

struct Vector
{
	double x, y, z;
	double &operator[]( int axis ) { return axis == 0 ? x : axis == 1 ? y : z; }
	double operator[]( int axis ) const { return axis == 0 ? x : axis == 1 ? y : z; }
};
inline Vector makeVector( double x, double y, double z ) { const Vector v = { x, y, z }; return v; }
inline Vector operator+( const Vector &a, const Vector &b ) { return makeVector( a.x + b.x, a.y + b.y, a.z + b.z ); }
inline Vector operator-( const Vector &a, const Vector &b ) { return makeVector( a.x - b.x, a.y - b.y, a.z - b.z ); }
inline Vector operator*( const Vector &a, double by ) { return makeVector( a.x * by, a.y * by, a.z * by ); }
inline double dot( const Vector &a, const Vector &b ) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vector cross( const Vector &a, const Vector &b ) { return makeVector( a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x ); }
inline double lengthSquared( const Vector &a ) { return dot( a, a ); }
inline double length( const Vector &a ) { return sqrt( lengthSquared( a ) ); }
inline Vector unit( const Vector &a ) { const double size = length( a ); return size > 0.0 ? a * ( 1.0 / size ) : a; }

struct Bounds
{
	Vector low, high;
	Bounds() : low( makeVector( 1e30, 1e30, 1e30 ) ), high( makeVector( -1e30, -1e30, -1e30 ) ) { }
	void add( const Vector &p )
	{
		for( int axis = 0; axis < 3; ++axis )
		{
			low[axis] = std::min( low[axis], p[axis] );
			high[axis] = std::max( high[axis], p[axis] );
		}
	}
	void add( const Bounds &other ) { add( other.low ); add( other.high ); }
	bool isNear( const Bounds &other, double gap ) const
	{
		for( int axis = 0; axis < 3; ++axis )
			if( low[axis] > other.high[axis] + gap || other.low[axis] > high[axis] + gap )
				return false;
		return true;
	}
	bool holds( const Vector &p, double gap ) const
	{
		for( int axis = 0; axis < 3; ++axis )
			if( p[axis] < low[axis] - gap || p[axis] > high[axis] + gap )
				return false;
		return true;
	}
};

struct Corner { Vector position, normal; double u, v; };

struct Triangle3
{
	Corner corners[3];
	unsigned short material;
	unsigned mesh;
	Bounds box;
	bool isPavement;
};

/// A convex polygon while planes cut it.  A copy takes the corners it has, four of them mostly.
struct Polygon
{
	Corner corners[CORNERS_MAX];
	int count;
	Polygon() { }
	Polygon( const Polygon &other ) { *this = other; }
	Polygon &operator=( const Polygon &other )
	{
		count = other.count;
		std::copy( other.corners, other.corners + other.count, corners );
		return *this;
	}
};

inline Corner between( const Corner &a, const Corner &b, double share )
{
	Corner out;
	out.position = a.position + ( b.position - a.position ) * share;
	out.normal = a.normal + ( b.normal - a.normal ) * share;
	out.u = a.u + ( b.u - a.u ) * share;
	out.v = a.v + ( b.v - a.v ) * share;
	return out;
}

enum Side { SIDE_KEPT, SIDE_CUT, SIDE_GONE };

/// Keeps the part of a polygon where normal . x <= offset.
inline Side clipPolygon( Polygon &polygon, const Vector &normal, double offset )
{
	double over[CORNERS_MAX];
	bool anyOver = false, anyUnder = false;
	for( int i = 0; i < polygon.count; ++i )
	{
		over[i] = dot( polygon.corners[i].position, normal ) - offset;
		if( fabs( over[i] ) < ON_PLANE )
			over[i] = 0.0;
		anyOver = anyOver || over[i] > 0.0;
		anyUnder = anyUnder || over[i] < 0.0;
	}
	if( !anyOver )
		return SIDE_KEPT;
	if( !anyUnder )
	{
		polygon.count = 0;
		return SIDE_GONE;
	}
	if( polygon.count + 1 > CORNERS_MAX )
		return SIDE_KEPT;
	Polygon cut;
	cut.count = 0;
	for( int i = 0; i < polygon.count; ++i )
	{
		const int next = ( i + 1 ) % polygon.count;
		if( over[i] <= 0.0 )
			cut.corners[cut.count++] = polygon.corners[i];
		if( ( over[i] < 0.0 && over[next] > 0.0 ) || ( over[i] > 0.0 && over[next] < 0.0 ) )
			cut.corners[cut.count++] = between( polygon.corners[i], polygon.corners[next], over[i] / ( over[i] - over[next] ) );
	}
	polygon.count = cut.count;
	std::copy( cut.corners, cut.corners + cut.count, polygon.corners );
	if( cut.count >= 3 )
		return SIDE_CUT;
	polygon.count = 0;
	return SIDE_GONE;
}

inline double farthestSquared( const Polygon &polygon, const Vector &from )
{
	double farthest = 0.0;
	for( int i = 0; i < polygon.count; ++i )
		farthest = std::max( farthest, lengthSquared( polygon.corners[i].position - from ) );
	return farthest;
}

/// The Voronoi cells: each one's other seeds from the nearest out.
struct Cells
{
	List<Vector> seeds;
	List< List< std::pair<double, unsigned> > > others;		///< squared distance, seed

	void sortOthers()
	{
		others.assign( seeds.size(), List< std::pair<double, unsigned> >() );
		for( size_t i = 0; i < seeds.size(); ++i )
		{
			for( size_t j = 0; j < seeds.size(); ++j )
				if( j != i )
					others[i].push_back( std::make_pair( lengthSquared( seeds[j] - seeds[i] ), (unsigned)j ) );
			std::sort( others[i].begin(), others[i].end() );
		}
	}

	/// The plane halfway to another seed: this cell lies under it.
	void planeTo( unsigned cell, unsigned other, Vector &normal, double &offset ) const
	{
		normal = unit( seeds[other] - seeds[cell] );
		offset = dot( normal, ( seeds[other] + seeds[cell] ) * 0.5 );
	}

	/// The cells that can hold a point of something this far round a middle.
	void reaching( const Vector &middle, double radius, List<unsigned> &out ) const
	{
		double nearest = 1e30;
		for( size_t i = 0; i < seeds.size(); ++i )
			nearest = std::min( nearest, length( seeds[i] - middle ) );
		out.clear();
		for( size_t i = 0; i < seeds.size(); ++i )
			if( length( seeds[i] - middle ) <= nearest + 2.0 * radius + ON_PLANE )
				out.push_back( (unsigned)i );
	}
};

/// FALSE when nothing of the polygon lies in the cell.
inline bool clipToCell( Polygon &polygon, const Cells &cells, unsigned cell )
{
	const List< std::pair<double, unsigned> > &others = cells.others[cell];
	double reach = farthestSquared( polygon, cells.seeds[cell] );
	for( size_t k = 0; k < others.size() && others[k].first <= 4.0 * reach; ++k )
	{
		Vector normal;
		double offset;
		cells.planeTo( cell, others[k].second, normal, offset );
		const Side side = clipPolygon( polygon, normal, offset );
		if( side == SIDE_GONE )
			return false;
		if( side == SIDE_CUT )
			reach = farthestSquared( polygon, cells.seeds[cell] );
	}
	return true;
}

/// One face of a convex solid: the solid lies where normal . x <= offset.
struct Face { Vector normal; double offset; Polygon polygon; bool isBuried; };

inline void planeAxes( const Vector &normal, Vector &across, Vector &up )
{
	const Vector away = fabs( normal.z ) < 0.9 ? makeVector( 0.0, 0.0, 1.0 ) : makeVector( 1.0, 0.0, 0.0 );
	across = unit( cross( away, normal ) );
	up = cross( normal, across );
}

/// The face a plane closes a solid with: a square on it wider than the solid, cut by the solid's faces.
inline bool closeWith( const List<Face> &solid, const Vector &normal, double offset, Face &out )
{
	const double WIDER_THAN_ANY = 1e4;
	const Vector corner = solid[0].polygon.corners[0].position;
	const Vector middle = corner - normal * ( dot( corner, normal ) - offset );
	Vector across, up;
	planeAxes( normal, across, up );
	out.normal = normal;
	out.offset = offset;
	out.isBuried = false;
	out.polygon.count = 4;
	for( int i = 0; i < 4; ++i )
	{
		Corner &corner = out.polygon.corners[i];
		corner.position = middle + across * ( i == 0 || i == 3 ? -WIDER_THAN_ANY : WIDER_THAN_ANY ) + up * ( i < 2 ? -WIDER_THAN_ANY : WIDER_THAN_ANY );
		corner.normal = normal;
		corner.u = corner.v = 0.0;
	}
	for( size_t i = 0; i < solid.size(); ++i )
		if( clipPolygon( out.polygon, solid[i].normal, solid[i].offset ) == SIDE_GONE )
			return false;
	return true;
}

/// Keeps the part of a convex solid under a plane, closed.  FALSE when none is left.
inline bool clipSolid( List<Face> &solid, const Vector &normal, double offset )
{
	bool wasCut = false;
	size_t kept = 0;
	for( size_t i = 0; i < solid.size(); ++i )
	{
		const Side side = clipPolygon( solid[i].polygon, normal, offset );
		wasCut = wasCut || side != SIDE_KEPT;
		if( side == SIDE_GONE )
			continue;
		if( kept != i )
			solid[kept] = solid[i];
		++kept;
	}
	solid.resize( kept );
	if( solid.empty() )
		return false;
	Face lid;
	if( wasCut && closeWith( solid, normal, offset, lid ) )
		solid.push_back( lid );
	return true;
}

inline double farthestSquared( const List<Face> &solid, const Vector &from )
{
	double farthest = 0.0;
	for( size_t i = 0; i < solid.size(); ++i )
		farthest = std::max( farthest, farthestSquared( solid[i].polygon, from ) );
	return farthest;
}

inline bool clipToCell( List<Face> &solid, const Cells &cells, unsigned cell )
{
	const List< std::pair<double, unsigned> > &others = cells.others[cell];
	double reach = farthestSquared( solid, cells.seeds[cell] );
	for( size_t k = 0; k < others.size() && others[k].first <= 4.0 * reach; ++k )
	{
		Vector normal;
		double offset;
		cells.planeTo( cell, others[k].second, normal, offset );
		if( !clipSolid( solid, normal, offset ) )
			return false;
		reach = farthestSquared( solid, cells.seeds[cell] );
	}
	return true;
}

inline void makeBox( const Vector &low, const Vector &high, List<Face> &out )
{
	out.clear();
	for( int axis = 0; axis < 3; ++axis )
		for( int end = 0; end < 2; ++end )
		{
			Face face;
			face.normal = makeVector( 0.0, 0.0, 0.0 );
			face.normal[axis] = end ? 1.0 : -1.0;
			face.offset = end ? high[axis] : -low[axis];
			face.isBuried = false;
			const int first = ( axis + 1 ) % 3, second = ( axis + 2 ) % 3;
			face.polygon.count = 4;
			for( int i = 0; i < 4; ++i )
			{
				const int turn = end ? i : 3 - i;		// anticlockwise seen from outside
				Corner &corner = face.polygon.corners[i];
				corner.position[axis] = end ? high[axis] : low[axis];
				corner.position[first] = turn == 1 || turn == 2 ? high[first] : low[first];
				corner.position[second] = turn >= 2 ? high[second] : low[second];
				corner.normal = face.normal;
				corner.u = corner.v = 0.0;
			}
			out.push_back( face );
		}
}

/// The squared distance from a point to a triangle (Ericson, Real-Time Collision Detection 5.1.5).
inline double distanceToTriangleSquared( const Vector &p, const Vector &a, const Vector &b, const Vector &c )
{
	const Vector ab = b - a, ac = c - a, ap = p - a;
	const double d1 = dot( ab, ap ), d2 = dot( ac, ap );
	if( d1 <= 0.0 && d2 <= 0.0 )
		return lengthSquared( ap );
	const Vector bp = p - b;
	const double d3 = dot( ab, bp ), d4 = dot( ac, bp );
	if( d3 >= 0.0 && d4 <= d3 )
		return lengthSquared( bp );
	const double vc = d1 * d4 - d3 * d2;
	if( vc <= 0.0 && d1 >= 0.0 && d3 <= 0.0 )
		return lengthSquared( ap - ab * ( d1 > d3 ? d1 / ( d1 - d3 ) : 0.0 ) );
	const Vector cp = p - c;
	const double d5 = dot( ab, cp ), d6 = dot( ac, cp );
	if( d6 >= 0.0 && d5 <= d6 )
		return lengthSquared( cp );
	const double vb = d5 * d2 - d1 * d6;
	if( vb <= 0.0 && d2 >= 0.0 && d6 <= 0.0 )
		return lengthSquared( ap - ac * ( d2 > d6 ? d2 / ( d2 - d6 ) : 0.0 ) );
	const double va = d3 * d6 - d5 * d4;
	if( va <= 0.0 && d4 - d3 >= 0.0 && d5 - d6 >= 0.0 )
	{
		const double along = ( d4 - d3 ) + ( d5 - d6 );
		return lengthSquared( bp - ( c - b ) * ( along > 0.0 ? ( d4 - d3 ) / along : 0.0 ) );
	}
	const double whole = va + vb + vc;
	if( whole <= 0.0 )
		return lengthSquared( ap );
	return lengthSquared( ap - ab * ( vb / whole ) - ac * ( vc / whole ) );
}

/// The same draws on every machine and every load (xorshift32).
struct Draws
{
	uint32_t state;
	Draws() : state( 2463534242u ) { }
	uint32_t next()
	{
		state ^= state << 13;
		state ^= state >> 17;
		state ^= state << 5;
		return state;
	}
	unsigned below( size_t count ) { return (unsigned)( next() % count ); }
	double share() { return next() / 4294967296.0; }
};

/// A box of core.  A side lying whole against more core is never seen: a hole opens along the cells.
struct Block { Vector low, high; double depth; bool isBuried[6]; };

/// The building on a grid: which voxels are deep in its walls and rooms, and how high it stands where.
struct Grid
{
	Vector low;
	double step;
	int size[3];
	List<unsigned char> isSkin;		///< a triangle passes too close for a block to stay behind it
	List<unsigned char> isCore;
	List<float> columnTop;					///< the highest skin over each column, 0 for none

	size_t at( int x, int y, int z ) const { return ( (size_t)z * size[1] + y ) * size[0] + x; }
	Vector middle( int x, int y, int z ) const { return low + makeVector( x + 0.5, y + 0.5, z + 0.5 ) * step; }
	int cellOf( double along, int axis ) const
	{
		const int cell = (int)floor( ( along - low[axis] ) / step );
		return std::max( 0, std::min( size[axis] - 1, cell ) );
	}
	float topOver( const Vector &p ) const { return columnTop[(size_t)cellOf( p.y, 1 ) * size[0] + cellOf( p.x, 0 )]; }
};

inline void placeGrid( const Bounds &box, double step, Grid &grid )
{
	grid.low = makeVector( box.low.x, box.low.y, 0.0 );
	const Vector span = box.high - grid.low;
	const double volume = std::max( span.x, VOXEL ) * std::max( span.y, VOXEL ) * std::max( span.z, VOXEL );
	grid.step = std::max( step, pow( volume / VOXELS_MAX, 1.0 / 3.0 ) );
	for( int axis = 0; axis < 3; ++axis )
		grid.size[axis] = std::max( 1, (int)ceil( span[axis] / grid.step ) );
	const size_t count = (size_t)grid.size[0] * grid.size[1] * grid.size[2];
	grid.isSkin.assign( count, 0 );
	grid.isCore.assign( count, 0 );
	grid.columnTop.assign( (size_t)grid.size[0] * grid.size[1], 0.0f );
}

inline void markSkin( const List<Triangle3> &skin, Grid &grid )
{
	const double clear = grid.step * 0.5 * sqrt( 3.0 ) + ON_GROUND;		// a voxel's middle to its corner
	for( size_t t = 0; t < skin.size(); ++t )
	{
		const Triangle3 &triangle = skin[t];
		const Vector &a = triangle.corners[0].position, &b = triangle.corners[1].position, &c = triangle.corners[2].position;
		const Vector normal = unit( cross( b - a, c - a ) );
		int from[3], to[3];
		for( int axis = 0; axis < 3; ++axis )
		{
			from[axis] = grid.cellOf( triangle.box.low[axis] - clear, axis );
			to[axis] = grid.cellOf( triangle.box.high[axis] + clear, axis );
		}
		for( int z = from[2]; z <= to[2]; ++z )
			for( int y = from[1]; y <= to[1]; ++y )
				for( int x = from[0]; x <= to[0]; ++x )
				{
					const Vector p = grid.middle( x, y, z );
					if( fabs( dot( p - a, normal ) ) > clear || distanceToTriangleSquared( p, a, b, c ) > clear * clear )
						continue;
					grid.isSkin[grid.at( x, y, z )] = 1;
					if( triangle.isPavement )
						continue;
					float &top = grid.columnTop[(size_t)y * grid.size[0] + x];
					top = std::max( top, (float)std::min( triangle.box.high.z, p.z + grid.step * 0.5 ) );
				}
	}
}

inline double areaOf( const Triangle3 &triangle )
{
	return 0.5 * length( cross( triangle.corners[1].position - triangle.corners[0].position, triangle.corners[2].position - triangle.corners[0].position ) );
}

/** Which materials are the building's walls.  A sheet drawn cut out is a fence or a flag and closes
	nothing, unless it covers this much of the model: many a house wears one sheet, holes and all. */
inline List<bool> findWalls( const List<Triangle3> &skin, const std::vector<Material> &materials )
{
	const double WALL_SHARE = 0.25;
	List<double> areas( materials.size(), 0.0 );
	for( size_t t = 0; t < skin.size(); ++t )
		areas[skin[t].material] += areaOf( skin[t] );
	const double all = std::accumulate( areas.begin(), areas.end(), 0.0 );
	List<bool> isWall( materials.size() );
	for( size_t m = 0; m < materials.size(); ++m )
		isWall[m] = !( materials[m].flags & ( MATERIAL_DECAL | MATERIAL_ALPHA_TEST ) ) || areas[m] > WALL_SHARE * all;
	return isWall;
}

/** Which voxels are inside.  Retail's houses have no floor, single walls and open eaves, so no one ray
	can say: from each voxel five go out (level four ways, and up; the open bottom stands on the ground),
	each counting the walls it leaves by less those it enters by, and the sum is the winding number of
	the skin round the voxel over five directions.  Core is what more than half of them leave, with skin
	in sight every way: the air under an eave has none on one side, and its blocks stood out of the wall. */
inline void markCore( const List<Triangle3> &skin, const std::vector<Material> &materials, Grid &grid )
{
	const int LEAVING_RAYS = 3;
	const double OFF_THE_SEAMS[2] = { 0.0137, 0.0219 };		// of a voxel: a ray down a wall's edge counts it twice or never
	const List<bool> isWall = findWalls( skin, materials );
	const size_t count = grid.isCore.size();
	List<signed char> leaving( count, 0 );
	List<unsigned char> isOpen( count, 0 );
	for( int axis = 0; axis < 3; ++axis )
	{
		const int first = ( axis + 1 ) % 3, second = ( axis + 2 ) % 3;
		const int lines = grid.size[first] * grid.size[second], along = grid.size[axis];
		// what a line crosses between two voxel middles: signs summed, and whether anything
		List<short> crossings( (size_t)lines * ( along + 1 ), 0 );
		List<unsigned char> isCrossed( crossings.size(), 0 );
		for( size_t t = 0; t < skin.size(); ++t )
		{
			const Triangle3 &triangle = skin[t];
			if( triangle.isPavement || !isWall[triangle.material] )
				continue;
			const Vector &a = triangle.corners[0].position, &b = triangle.corners[1].position, &c = triangle.corners[2].position;
			const double area = ( b[first] - a[first] ) * ( c[second] - a[second] ) - ( b[second] - a[second] ) * ( c[first] - a[first] );
			if( fabs( area ) < NOTHING )
				continue;
			const int toFirst = grid.cellOf( triangle.box.high[first], first ), toSecond = grid.cellOf( triangle.box.high[second], second );
			for( int j = grid.cellOf( triangle.box.low[second], second ); j <= toSecond; ++j )
				for( int i = grid.cellOf( triangle.box.low[first], first ); i <= toFirst; ++i )
				{
					const double p = grid.low[first] + ( i + 0.5 + OFF_THE_SEAMS[0] ) * grid.step;
					const double q = grid.low[second] + ( j + 0.5 + OFF_THE_SEAMS[1] ) * grid.step;
					const double toB = ( ( p - a[first] ) * ( c[second] - a[second] ) - ( q - a[second] ) * ( c[first] - a[first] ) ) / area;
					const double toC = ( ( b[first] - a[first] ) * ( q - a[second] ) - ( b[second] - a[second] ) * ( p - a[first] ) ) / area;
					if( toB < 0.0 || toC < 0.0 || toB + toC > 1.0 )
						continue;
					const double hit = a[axis] + toB * ( b[axis] - a[axis] ) + toC * ( c[axis] - a[axis] );
					const int slot = std::max( 0, std::min( along, (int)ceil( ( hit - grid.low[axis] ) / grid.step - 0.5 ) ) );
					const size_t line = ( (size_t)j * grid.size[first] + i ) * ( along + 1 );
					crossings[line + slot] += area > 0.0 ? 1 : -1;
					isCrossed[line + slot] = 1;
				}
		}
		for( int j = 0; j < grid.size[second]; ++j )
			for( int i = 0; i < grid.size[first]; ++i )
			{
				const size_t line = ( (size_t)j * grid.size[first] + i ) * ( along + 1 );
				int place[3];
				place[first] = i;
				place[second] = j;
				int sum = 0;
				bool isSeen = false;
				for( int k = along - 1; k >= 0; --k )		// looking up the axis
				{
					sum += crossings[line + k + 1];
					isSeen = isSeen || isCrossed[line + k + 1];
					place[axis] = k;
					const size_t voxel = grid.at( place[0], place[1], place[2] );
					leaving[voxel] += sum > 0 ? 1 : 0;
					isOpen[voxel] |= isSeen ? 0 : 1;
				}
				if( axis == 2 )
					continue;
				sum = 0;
				isSeen = false;
				for( int k = 0; k < along; ++k )				// and down it
				{
					sum -= crossings[line + k];
					isSeen = isSeen || isCrossed[line + k];
					place[axis] = k;
					const size_t voxel = grid.at( place[0], place[1], place[2] );
					leaving[voxel] += sum > 0 ? 1 : 0;
					isOpen[voxel] |= isSeen ? 0 : 1;
				}
			}
	}
	for( size_t i = 0; i < count; ++i )
		grid.isCore[i] = leaving[i] >= LEAVING_RAYS && !isOpen[i] && !grid.isSkin[i];
}

/// Whether every voxel of a block is marked.
inline bool isAll( const Grid &grid, const List<unsigned char> &marks, const int from[3], const int to[3] )
{
	for( int z = from[2]; z <= to[2]; ++z )
		for( int y = from[1]; y <= to[1]; ++y )
			for( int x = from[0]; x <= to[0]; ++x )
				if( !marks[grid.at( x, y, z )] )
					return false;
	return true;
}

/** Leaves the walls and a slab for every storey of a solid core.  Cut solid, a house came down as a
	heap of boulders; a building is rooms, and falls as walls and slabs. */
inline void hollowCore( Grid &grid )
{
	const List<unsigned char> solid( grid.isCore );
	const int wall = std::max( 1, (int)( WALL_THICK / grid.step + 0.5 ) );
	for( int z = 0; z < grid.size[2]; ++z )
	{
		const bool isSlab = floor( z * grid.step / STOREY_HIGH ) != floor( ( z - 1 ) * grid.step / STOREY_HIGH );
		for( int y = 0; y < grid.size[1] && !isSlab; ++y )
			for( int x = 0; x < grid.size[0]; ++x )
			{
				const int place[3] = { x, y, z };
				bool isDeep = true;
				for( int axis = 0; axis < 3 && isDeep; ++axis )
				{
					int from[3] = { x, y, z }, to[3] = { x, y, z };
					from[axis] = place[axis] - wall;
					to[axis] = place[axis] + wall;
					if( axis == 2 )
						from[axis] = std::max( 0, from[axis] );		// the ground is no wall
					isDeep = from[axis] >= 0 && to[axis] < grid.size[axis] && isAll( grid, solid, from, to );
				}
				if( isDeep )
					grid.isCore[grid.at( x, y, z )] = 0;
			}
	}
}

/// The core as few boxes: each grown along x, then y, then z as far as it is all core.
inline void mergeCore( const Grid &grid, List<Block> &out )
{
	out.clear();
	List<unsigned char> isLeft( grid.isCore );
	for( int z = 0; z < grid.size[2]; ++z )
		for( int y = 0; y < grid.size[1]; ++y )
			for( int x = 0; x < grid.size[0]; ++x )
			{
				const int start[3] = { x, y, z };
				int end[3] = { x, y, z };
				if( !isAll( grid, isLeft, start, end ) )
					continue;
				for( int axis = 0; axis < 3; ++axis )
					while( end[axis] + 1 < grid.size[axis] )
					{
						int from[3] = { x, y, z }, to[3] = { end[0], end[1], end[2] };
						from[axis] = to[axis] = end[axis] + 1;
						if( !isAll( grid, isLeft, from, to ) )
							break;
						++end[axis];
					}
				for( int k = z; k <= end[2]; ++k )
					for( int j = y; j <= end[1]; ++j )
						for( int i = x; i <= end[0]; ++i )
							isLeft[grid.at( i, j, k )] = 0;
				Block box;
				for( int axis = 0; axis < 3; ++axis )
					for( int side = 0; side < 2; ++side )
					{
						int from[3] = { x, y, z }, to[3] = { end[0], end[1], end[2] };
						from[axis] = to[axis] = side ? end[axis] + 1 : from[axis] - 1;
						const bool isOutermost = from[axis] < 0 || from[axis] >= grid.size[axis];
						box.isBuried[axis * 2 + side] = !isOutermost && isAll( grid, grid.isCore, from, to );
					}
				box.low = grid.low + makeVector( x, y, z ) * grid.step;
				box.high = grid.low + makeVector( end[0] + 1, end[1] + 1, end[2] + 1 ) * grid.step;
				const Vector span = box.high - box.low;
				box.depth = 0.5 * std::min( span.x, std::min( span.y, span.z ) );
				out.push_back( box );
			}
}

/// A point of the model, the likelier the more surface or volume is there, and how far its cell should reach.
struct Seeder
{
	const List<Triangle3> &skin;
	const List<Block> &boxes;
	List<double> upTo;				///< running sums: the skin's area, then the core's volume

	Seeder( const List<Triangle3> &skinToSeed, const List<Block> &boxesToSeed ) : skin( skinToSeed ), boxes( boxesToSeed )
	{
		const double SKIN_PER_POINT = 2.0, CORE_PER_POINT = 4.0;
		double sum = 0.0;
		for( size_t i = 0; i < skin.size(); ++i )
			upTo.push_back( sum += areaOf( skin[i] ) / SKIN_PER_POINT );
		for( size_t i = 0; i < boxes.size(); ++i )
		{
			const Vector span = boxes[i].high - boxes[i].low;
			upTo.push_back( sum += span.x * span.y * span.z / CORE_PER_POINT );
		}
	}

	Vector draw( Draws &draws, double &radius ) const
	{
		const double pick = draws.share() * upTo.back();
		const size_t i = std::min( upTo.size() - 1, (size_t)( std::upper_bound( upTo.begin(), upTo.end(), pick ) - upTo.begin() ) );
		if( i < skin.size() )
		{
			radius = SEED_RADIUS_MIN;
			const double root = sqrt( draws.share() ), along = draws.share();
			return skin[i].corners[0].position * ( 1.0 - root ) + skin[i].corners[1].position * ( root * ( 1.0 - along ) )
				+ skin[i].corners[2].position * ( root * along );
		}
		const Block &box =boxes[i - skin.size()];
		radius = std::min( SEED_RADIUS_MAX, SEED_RADIUS_MIN + SEED_RADIUS_PER_DEPTH * box.depth );
		const double x = draws.share(), y = draws.share(), z = draws.share();
		const Vector span = box.high - box.low;
		return box.low + makeVector( span.x * x, span.y * y, span.z * z );
	}
};

/// Spread like thrown gravel, no two close and no lattice (Mitchell's best candidate).
inline void placeSeeds( const Seeder &seeder, unsigned wanted, Cells &cells )
{
	Draws draws;
	List<double> radii;
	while( cells.seeds.size() < wanted )
	{
		Vector best = makeVector( 0.0, 0.0, 0.0 );
		double bestRadius = 0.0, bestSpace = -1.0;
		for( unsigned attempt = 0; attempt < SEED_TRIES; ++attempt )
		{
			double radius;
			const Vector p = seeder.draw( draws, radius );
			double space = 1e30;
			for( size_t i = 0; i < radii.size() && space > bestSpace; ++i )
			{
				const double needed = std::min( radius, radii[i] );
				space = std::min( space, lengthSquared( p - cells.seeds[i] ) / ( needed * needed ) );
			}
			if( space <= bestSpace )
				continue;
			best = p;
			bestRadius = radius;
			bestSpace = space;
		}
		cells.seeds.push_back( best );
		radii.push_back( bestRadius );
	}
	cells.sortOthers();
}

/// What one cell keeps of one triangle or one box, as triangles.
struct Piece
{
	List<Corner> corners;		///< three a triangle
	unsigned short material;
	bool isCore;
	unsigned mesh;
	double volume, area;
	Vector weighted;								///< its centroid times its volume (core) or its area (skin)
	Bounds box;
};

/// Adds a polygon's triangles; a buried one closes the volume and is not drawn.
inline void addFan( const Polygon &polygon, bool isBuried, Piece &piece )
{
	const double SMALLEST_CROSS = 1e-6;
	for( int k = 1; k + 1 < polygon.count; ++k )
	{
		const Corner *const fan[3] = { &polygon.corners[0], &polygon.corners[k], &polygon.corners[k + 1] };
		const Vector &a = fan[0]->position, &b = fan[1]->position, &c = fan[2]->position;
		const double twice = length( cross( b - a, c - a ) );
		if( twice < SMALLEST_CROSS )
			continue;
		for( int i = 0; i < 3; ++i )
		{
			if( !isBuried )
				piece.corners.push_back( *fan[i] );
			piece.box.add( fan[i]->position );
		}
		if( piece.isCore )
		{
			const double volume = dot( a, cross( b, c ) ) / 6.0;
			piece.volume += volume;
			piece.weighted = piece.weighted + ( a + b + c ) * ( volume / 4.0 );
		}
		else
		{
			piece.area += twice * 0.5;
			piece.weighted = piece.weighted + ( a + b + c ) * ( twice / 6.0 );
		}
	}
}

inline Piece makePiece( unsigned short material, unsigned mesh, bool isCore )
{
	Piece piece;
	piece.material = material;
	piece.mesh = mesh;
	piece.isCore = isCore;
	piece.volume = piece.area = 0.0;
	piece.weighted = makeVector( 0.0, 0.0, 0.0 );
	return piece;
}

/// Pieces that travel together.
struct Fragment3
{
	List<Piece> pieces;
	Bounds box;
	double volume;
	Vector centroid;
	bool hasCore, sinks, isGone;
	Table<unsigned, unsigned> touches;			///< another fragment and how many corners meet it

	bool isInAir() const { return box.low.z >= GROUNDED_BELOW; }
};

inline Fragment3 makeFragment()
{
	Fragment3 fragment;
	fragment.volume = 0.0;
	fragment.centroid = makeVector( 0.0, 0.0, 0.0 );
	fragment.hasCore = fragment.sinks = fragment.isGone = false;
	return fragment;
}

inline void weigh( Fragment3 &fragment )
{
	Vector weighted = makeVector( 0.0, 0.0, 0.0 );
	fragment.volume = 0.0;
	fragment.hasCore = false;
	for( size_t i = 0; i < fragment.pieces.size(); ++i )
	{
		const Piece &piece = fragment.pieces[i];
		fragment.volume += piece.isCore ? piece.volume : piece.area * SKIN_THICK;
		weighted = weighted + ( piece.isCore ? piece.weighted : piece.weighted * SKIN_THICK );
		fragment.hasCore = fragment.hasCore || piece.isCore;
		fragment.box.add( piece.box );
	}
	fragment.centroid = weighted * ( 1.0 / std::max( fragment.volume, NOTHING ) );
}

/// How thin a fragment is, across the way its widest triangles face or along an axis.
inline double thickness( const Fragment3 &fragment )
{
	Vector facing = makeVector( 0.0, 0.0, 1.0 );
	double widest = 0.0;
	for( size_t i = 0; i < fragment.pieces.size(); ++i )
		for( size_t k = 0; k + 2 < fragment.pieces[i].corners.size(); k += 3 )
		{
			const List<Corner> &corners = fragment.pieces[i].corners;
			const Vector normal = cross( corners[k + 1].position - corners[k].position, corners[k + 2].position - corners[k].position );
			if( lengthSquared( normal ) <= widest )
				continue;
			widest = lengthSquared( normal );
			facing = normal;
		}
	facing = unit( facing );
	double low = 1e30, high = -1e30;
	for( size_t i = 0; i < fragment.pieces.size(); ++i )
		for( size_t k = 0; k < fragment.pieces[i].corners.size(); ++k )
		{
			const double along = dot( fragment.pieces[i].corners[k].position, facing );
			low = std::min( low, along );
			high = std::max( high, along );
		}
	const Vector span = fragment.box.high - fragment.box.low;
	return std::min( high - low, std::min( span.x, std::min( span.y, span.z ) ) );
}

/// The pieces of one cell into fragments: what lies close together stays together.
inline void groupCell( List<Piece> &pieces, List<Fragment3> &out )
{
	List<unsigned> group( pieces.size() );
	std::iota( group.begin(), group.end(), 0u );
	for( size_t i = 0; i < pieces.size(); ++i )
		for( size_t j = i + 1; j < pieces.size(); ++j )
		{
			if( group[i] == group[j] || !pieces[i].box.isNear( pieces[j].box, GROUP_GAP ) )
				continue;
			const unsigned kept = std::min( group[i], group[j] ), joined = std::max( group[i], group[j] );
			std::replace( group.begin(), group.end(), joined, kept );
		}
	Table<unsigned, size_t> fragmentOf;
	for( size_t i = 0; i < pieces.size(); ++i )
	{
		if( fragmentOf.find( group[i] ) == fragmentOf.end() )
		{
			fragmentOf[group[i]] = out.size();
			out.push_back( makeFragment() );
		}
		out[fragmentOf[group[i]]].pieces.push_back( std::move( pieces[i] ) );
	}
}

/// A fragment as the contact test reads it: each place once, and its triangles with their boxes.
struct Outline
{
	struct Flat { Vector a, b, c; Bounds box; };
	List<Vector> places;
	List<Flat> flats;
};

inline void outlineOf( const Fragment3 &fragment, Outline &out )
{
	size_t corners = 0;
	for( size_t i = 0; i < fragment.pieces.size(); ++i )
		corners += fragment.pieces[i].corners.size();
	out.places.reserve( corners );
	out.flats.reserve( corners / 3 );
	for( size_t i = 0; i < fragment.pieces.size(); ++i )
	{
		const List<Corner> &corners = fragment.pieces[i].corners;
		for( size_t k = 0; k + 2 < corners.size(); k += 3 )
		{
			Outline::Flat flat;
			flat.a = corners[k].position;
			flat.b = corners[k + 1].position;
			flat.c = corners[k + 2].position;
			flat.box.add( flat.a );
			flat.box.add( flat.b );
			flat.box.add( flat.c );
			out.flats.push_back( flat );
			out.places.push_back( flat.a );
			out.places.push_back( flat.b );
			out.places.push_back( flat.c );
		}
	}
	struct ByPlace
	{
		bool operator()( const Vector &l, const Vector &r ) const { return l.x != r.x ? l.x < r.x : l.y != r.y ? l.y < r.y : l.z < r.z; }
	};
	struct Same
	{
		bool operator()( const Vector &l, const Vector &r ) const { return lengthSquared( l - r ) < ON_PLANE; }
	};
	std::sort( out.places.begin(), out.places.end(), ByPlace() );
	out.places.erase( std::unique( out.places.begin(), out.places.end(), Same() ), out.places.end() );
}

/// How many of one fragment's corners lie on another.  within is scratch: the other's triangles near enough.
inline unsigned cornersOn( const Outline &from, const Bounds &fromBox, const Outline &on, const Bounds &onBox,
	List<const Outline::Flat *> &within )
{
	within.clear();
	for( size_t k = 0; k < on.flats.size(); ++k )
		if( on.flats[k].box.isNear( fromBox, CONTACT ) )
			within.push_back( &on.flats[k] );
	unsigned meeting = 0;
	for( size_t i = 0; i < from.places.size() && !within.empty(); ++i )
	{
		const Vector &p = from.places[i];
		if( !onBox.holds( p, CONTACT ) )
			continue;
		for( size_t k = 0; k < within.size(); ++k )
		{
			const Outline::Flat &flat = *within[k];
			if( !flat.box.holds( p, CONTACT ) || distanceToTriangleSquared( p, flat.a, flat.b, flat.c ) > CONTACT * CONTACT )
				continue;
			++meeting;
			break;
		}
	}
	return meeting;
}

inline void findContacts( List<Fragment3> &fragments )
{
	const unsigned AN_EDGE = 2;		// corners: one is a point, which holds nothing up
	List<Outline> outlines( fragments.size() );
	for( size_t i = 0; i < fragments.size(); ++i )
		outlineOf( fragments[i], outlines[i] );
	List<const Outline::Flat *> within;
	for( size_t i = 0; i < fragments.size(); ++i )
		for( size_t j = i + 1; j < fragments.size(); ++j )
		{
			if( !fragments[i].box.isNear( fragments[j].box, CONTACT ) )
				continue;
			const unsigned meeting = cornersOn( outlines[i], fragments[i].box, outlines[j], fragments[j].box, within )
				+ cornersOn( outlines[j], fragments[j].box, outlines[i], fragments[i].box, within );
			if( meeting < AN_EDGE )
				continue;
			fragments[i].touches[(unsigned)j] = meeting;
			fragments[j].touches[(unsigned)i] = meeting;
		}
}

/// A stump takes in nothing that stands over its own cut, or the ruin keeps a tall piece of wall.
inline bool isJoinable( const Fragment3 &a, const Fragment3 &b )
{
	const double SLACK = 0.5;
	const bool isTallOnA = !a.isInAir() && b.box.high.z > std::max( a.box.high.z, STUMP_MIN ) + SLACK;
	const bool isTallOnB = !b.isInAir() && a.box.high.z > std::max( b.box.high.z, STUMP_MIN ) + SLACK;
	return !isTallOnA && !isTallOnB;
}

/// The neighbour a fragment shares most with, -1 for none it may join.
inline int bestHost( const List<Fragment3> &fragments, unsigned joining, bool needsCore )
{
	int host = -1;
	unsigned most = 0;
	const Fragment3 &fragment = fragments[joining];
	for( Table<unsigned, unsigned>::const_iterator it = fragment.touches.begin(); it != fragment.touches.end(); ++it )
	{
		const Fragment3 &other = fragments[it->first];
		if( it->second <= most || ( needsCore && !other.hasCore ) || !isJoinable( fragment, other ) )
			continue;
		host = (int)it->first;
		most = it->second;
	}
	return host;
}

inline void absorb( List<Fragment3> &fragments, unsigned joining, unsigned hostIndex )
{
	Fragment3 &gone = fragments[joining], &host = fragments[hostIndex];
	for( size_t i = 0; i < gone.pieces.size(); ++i )
		host.pieces.push_back( std::move( gone.pieces[i] ) );
	weigh( host );
	for( Table<unsigned, unsigned>::const_iterator it = gone.touches.begin(); it != gone.touches.end(); ++it )
	{
		fragments[it->first].touches.erase( joining );
		if( it->first == hostIndex )
			continue;
		unsigned &meeting = host.touches[it->first];
		meeting = std::max( meeting, it->second );
		fragments[it->first].touches[hostIndex] = meeting;
	}
	gone.pieces.clear();
	gone.touches.clear();
	gone.isGone = true;
}

/** Crumbs go with their neighbour, then loose skin with the wall behind it, then slivers.  What is left
	in the air with no wall behind it, a flag or a net, sinks where it lands (FRAGMENT_SINKS); in a mast or
	a derrick that is all of it, and it lies there as the wreck. */
inline void mergeSmall( List<Fragment3> &fragments )
{
	enum Pass { PASS_CRUMBS, PASS_SKIN, PASS_SLIVERS, PASSES };
	for( int pass = 0; pass < PASSES; ++pass )
	{
		List< std::pair<double, unsigned> > smallestFirst;
		for( size_t i = 0; i < fragments.size(); ++i )
			if( !fragments[i].isGone )
				smallestFirst.push_back( std::make_pair( fragments[i].volume, (unsigned)i ) );
		std::sort( smallestFirst.begin(), smallestFirst.end() );
		for( size_t k = 0; k < smallestFirst.size(); ++k )
		{
			const unsigned i = smallestFirst[k].second;
			const Fragment3 &fragment = fragments[i];
			const bool joins = pass == PASS_CRUMBS ? fragment.volume < SMALLEST_VOLUME
				: pass == PASS_SKIN ? !fragment.hasCore && fragment.isInAir()
				: fragment.isInAir() && thickness( fragment ) < SLIVER;
			const int host = joins ? bestHost( fragments, i, pass == PASS_SKIN ) : -1;
			if( host >= 0 )
				absorb( fragments, i, (unsigned)host );
		}
	}
	bool isFrame = true;
	for( size_t i = 0; i < fragments.size(); ++i )
		isFrame = isFrame && ( fragments[i].isGone || !fragments[i].isInAir() || !fragments[i].hasCore );
	for( size_t i = 0; i < fragments.size() && !isFrame; ++i )
	{
		Fragment3 &fragment = fragments[i];
		fragment.sinks = !fragment.isGone && fragment.isInAir() && ( !fragment.hasCore || thickness( fragment ) < SLIVER );
	}
}

/// Every triangle of the meshes that stay put.
inline void collectSkin( const CutModel &model, List<Triangle3> &out )
{
	for( size_t m = 0; m < model.meshes.size(); ++m )
	{
		const CutMesh &mesh = model.meshes[m];
		for( size_t t = 0; t < mesh.triangles.size() && !mesh.moves; ++t )
		{
			Triangle3 triangle;
			triangle.material = mesh.triangles[t].material;
			triangle.mesh = (unsigned)m;
			for( int i = 0; i < 3; ++i )
			{
				const CutCorner &from = mesh.triangles[t].corners[i];
				Corner &to = triangle.corners[i];
				to.position = makeVector( from.pos[0], from.pos[1], from.pos[2] );
				to.normal = makeVector( from.normal[0], from.normal[1], from.normal[2] );
				to.u = from.uv[0];
				to.v = from.uv[1];
				triangle.box.add( to.position );
			}
			const Vector normal = unit( cross( triangle.corners[1].position - triangle.corners[0].position,
				triangle.corners[2].position - triangle.corners[0].position ) );
			triangle.isPavement = fabs( normal.z ) > GROUND_SLAB_LEVEL && triangle.box.high.z < GROUND_SLAB_HIGH;
			out.push_back( triangle );
		}
	}
}

/// How high a stump is where something stands: the low yard walls are cut lower.
inline double stumpHeight( const Grid &grid, const Vector &p, double stumpTop )
{
	return grid.topOver( p ) <= LOW_WALL_HIGH ? STUMP_MIN : stumpTop;
}

enum { HALF_STUMP, HALF_ABOVE, HALVES };

/// The skin of every cell, cut at the stumps' height too.
inline void cutSkin( const List<Triangle3> &skin, const Cells &cells, const Grid &grid, double stumpTop, List< List<Piece> > &out )
{
	const Vector up = makeVector( 0.0, 0.0, 1.0 ), down = makeVector( 0.0, 0.0, -1.0 );
	List<unsigned> reached;
	for( size_t t = 0; t < skin.size(); ++t )
	{
		const Triangle3 &triangle = skin[t];
		const Vector middle = ( triangle.corners[0].position + triangle.corners[1].position + triangle.corners[2].position ) * ( 1.0 / 3.0 );
		double radius = 0.0;
		for( int i = 0; i < 3; ++i )
			radius = std::max( radius, length( triangle.corners[i].position - middle ) );
		const double stump = stumpHeight( grid, middle, stumpTop );
		cells.reaching( middle, radius, reached );
		for( size_t k = 0; k < reached.size(); ++k )
		{
			Polygon whole;
			whole.count = 3;
			std::copy( triangle.corners, triangle.corners + 3, whole.corners );
			if( !clipToCell( whole, cells, reached[k] ) )
				continue;
			// a level triangle lying on the cut belongs to one half, not both
			for( int half = 0; half < HALVES; ++half )
			{
				Polygon part;
				part.count = whole.count;
				std::copy( whole.corners, whole.corners + whole.count, part.corners );
				if( half == HALF_STUMP ? triangle.box.low.z >= stump : triangle.box.high.z <= stump && triangle.box.low.z < stump )
					continue;
				if( clipPolygon( part, half == HALF_STUMP ? up : down, half == HALF_STUMP ? stump : -stump ) == SIDE_GONE )
					continue;
				Piece piece = makePiece( triangle.material, triangle.mesh, false );
				addFan( part, false, piece );
				if( !piece.corners.empty() )
					out[reached[k] * HALVES + half].push_back( std::move( piece ) );
			}
		}
	}
}

/// And its core, closed on every side.
inline void cutCore( const List<Block> &boxes, unsigned short innerMaterial, const Cells &cells, const Grid &grid, double stumpTop,
	List< List<Piece> > &out )
{
	const Vector up = makeVector( 0.0, 0.0, 1.0 ), down = makeVector( 0.0, 0.0, -1.0 );
	List<unsigned> reached;
	List<Face> block, whole, solid;
	for( size_t b = 0; b < boxes.size(); ++b )
	{
		const Block &box = boxes[b];
		const Vector middle = ( box.low + box.high ) * 0.5;
		const double stump = stumpHeight( grid, middle, stumpTop );
		makeBox( box.low, box.high, block );
		for( size_t f = 0; f < block.size(); ++f )
		{
			// blocks end at whole voxels and so may the stump: there the ruin parts them
			const bool isAtStump = block[f].normal.z != 0.0 && fabs( fabs( block[f].offset ) - stump ) < ON_GROUND;
			block[f].isBuried = box.isBuried[f] && !isAtStump;
		}
		cells.reaching( middle, length( box.high - middle ), reached );
		for( size_t k = 0; k < reached.size(); ++k )
		{
			whole = block;
			if( !clipToCell( whole, cells, reached[k] ) )
				continue;
			for( int half = 0; half < HALVES; ++half )
			{
				if( half == HALF_STUMP ? box.low.z >= stump : box.high.z <= stump )
					continue;
				solid = whole;
				if( !clipSolid( solid, half == HALF_STUMP ? up : down, half == HALF_STUMP ? stump : -stump ) )
					continue;
				Piece piece = makePiece( innerMaterial, 0, true );
				for( size_t f = 0; f < solid.size(); ++f )
				{
					Vector across, upward;
					planeAxes( solid[f].normal, across, upward );
					for( int i = 0; i < solid[f].polygon.count; ++i )
					{
						Corner &corner = solid[f].polygon.corners[i];
						corner.normal = solid[f].normal;
						corner.u = dot( corner.position, across ) * INNER_TILE;
						corner.v = dot( corner.position, upward ) * INNER_TILE;
					}
					addFan( solid[f].polygon, solid[f].isBuried, piece );
				}
				if( piece.volume > NOTHING )
					out[reached[k] * HALVES + half].push_back( std::move( piece ) );
			}
		}
	}
}

/// A mesh on a moving bone: one fragment that rides it until the fall and goes into the ground after.
inline Fragment3 wholeMesh( const CutMesh &mesh, unsigned part )
{
	Fragment3 fragment = makeFragment();
	Table<unsigned short, size_t> pieceOf;
	for( size_t t = 0; t < mesh.triangles.size(); ++t )
	{
		const CutTriangle &from = mesh.triangles[t];
		if( pieceOf.find( from.material ) == pieceOf.end() )
		{
			pieceOf[from.material] = fragment.pieces.size();
			fragment.pieces.push_back( makePiece( from.material, part, false ) );
		}
		Polygon polygon;
		polygon.count = 3;
		for( int i = 0; i < 3; ++i )
		{
			Corner &to = polygon.corners[i];
			to.position = makeVector( from.corners[i].pos[0], from.corners[i].pos[1], from.corners[i].pos[2] );
			to.normal = makeVector( from.corners[i].normal[0], from.corners[i].normal[1], from.corners[i].normal[2] );
			to.u = from.corners[i].uv[0];
			to.v = from.corners[i].uv[1];
		}
		addFan( polygon, false, fragment.pieces[pieceOf[from.material]] );
	}
	weigh( fragment );
	fragment.volume *= MOVING_THICK / SKIN_THICK;
	fragment.sinks = true;
	return fragment;
}

/// The mesh that holds most of a fragment's skin; a block of core alone rides the first one cut.
inline unsigned partOf( const Fragment3 &fragment, unsigned firstCut )
{
	Table<unsigned, double> area;
	unsigned part = firstCut;
	double most = 0.0;
	for( size_t i = 0; i < fragment.pieces.size(); ++i )
	{
		const Piece &piece = fragment.pieces[i];
		if( piece.isCore )
			continue;
		const double sum = area[piece.mesh] += piece.area;
		if( sum <= most )
			continue;
		most = sum;
		part = piece.mesh;
	}
	return part;
}

/// The materials as written: a two-sided one's faces are doubled, so each is drawn one-sided.
struct MaterialSides
{
	std::vector<Material> &materials;
	Table<unsigned short, unsigned short> oneSided;
	explicit MaterialSides( std::vector<Material> &all ) : materials( all ) { }

	bool isDoubled( unsigned short material ) const { return ( materials[material].flags & MATERIAL_DECAL ) != 0 || oneSided.count( material ) != 0; }
	unsigned short drawnAs( unsigned short material )
	{
		if( ( materials[material].flags & MATERIAL_DECAL ) == 0 )
			return material;
		if( oneSided.find( material ) == oneSided.end() )
		{
			Material copy = materials[material];
			copy.flags &= ~MATERIAL_DECAL;
			oneSided[material] = (unsigned short)materials.size();
			materials.push_back( copy );
		}
		return oneSided[material];
	}
};

/// Welds a fragment's corners: the same place, normal and UV is one vertex.
struct Welder
{
	List<unsigned> slots;		///< a hash table: a vertex's index in the fragment plus one, 0 for an empty slot
	explicit Welder( size_t corners )
	{
		size_t size = 16;
		while( size < corners * 2 )
			size *= 2;
		slots.assign( size, 0 );
	}

	static size_t hashOf( const Vertex &vertex )
	{
		const unsigned FNV_BASIS = 2166136261u, FNV_PRIME = 16777619u;
		unsigned words[sizeof( Vertex ) / sizeof( unsigned )], hash = FNV_BASIS;
		memcpy( words, &vertex, sizeof( words ) );
		for( size_t i = 0; i < sizeof( words ) / sizeof( words[0] ); ++i )
			hash = ( hash ^ words[i] ) * FNV_PRIME;
		return hash ^ ( hash >> 15 );
	}

	unsigned add( const Corner &corner, bool isBackFace, std::vector<Vertex> &vertices, unsigned firstVertex )
	{
		const Vector normal = unit( corner.normal ) * ( isBackFace ? -1.0 : 1.0 );
		Vertex vertex;
		for( int axis = 0; axis < 3; ++axis )
		{
			vertex.pos[axis] = (float)corner.position[axis] + 0.0f;		// + 0: one zero, or the bytes differ
			vertex.normal[axis] = (float)normal[axis] + 0.0f;
		}
		vertex.uv[0] = (float)corner.u + 0.0f;
		vertex.uv[1] = (float)corner.v + 0.0f;
		size_t slot = hashOf( vertex ) & ( slots.size() - 1 );
		while( slots[slot] != 0 && memcmp( &vertices[firstVertex + slots[slot] - 1], &vertex, sizeof( vertex ) ) != 0 )
			slot = ( slot + 1 ) & ( slots.size() - 1 );
		if( slots[slot] == 0 )
		{
			vertices.push_back( vertex );
			slots[slot] = (unsigned)vertices.size() - firstVertex;
		}
		return slots[slot] - 1;
	}
};

/// FALSE for a fragment the draw's 16 bit buffers cannot hold.
inline bool writeFragment( const Fragment3 &fragment, unsigned part, unsigned char innerClass, MaterialSides &sides, Asset &out )
{
	Fragment written;
	for( int axis = 0; axis < 3; ++axis )
	{
		written.centroid[axis] = (float)fragment.centroid[axis];
		written.boxMin[axis] = (float)fragment.box.low[axis];
		written.boxMax[axis] = (float)fragment.box.high[axis];
	}
	written.volume = (float)fragment.volume;
	written.cls = innerClass;
	written.flags = (unsigned char)( ( fragment.box.low.z < ON_GROUND ? FRAGMENT_GROUND : 0 ) | ( fragment.sinks ? FRAGMENT_SINKS : 0 ) );
	written.part = (unsigned short)part;
	written.firstNeighbour = written.neighbours = 0;
	written.firstVertex = (unsigned)out.vertices.size();
	written.firstTriangle = (unsigned)out.triangles.size();
	written.grounded = ( written.flags & FRAGMENT_GROUND ) != 0 || written.boxMin[2] < GROUNDED_BELOW;
	size_t corners = 0;
	for( size_t i = 0; i < fragment.pieces.size(); ++i )
		corners += fragment.pieces[i].corners.size() * ( sides.isDoubled( fragment.pieces[i].material ) ? 2 : 1 );
	Welder welder( corners );
	for( size_t i = 0; i < fragment.pieces.size(); ++i )
	{
		const Piece &piece = fragment.pieces[i];
		const int faces = sides.isDoubled( piece.material ) ? 2 : 1;
		const unsigned short material = sides.drawnAs( piece.material );
		for( size_t k = 0; k + 2 < piece.corners.size(); k += 3 )
			for( int face = 0; face < faces; ++face )
			{
				Triangle triangle;
				triangle.material = material;
				for( int c = 0; c < 3; ++c )
				{
					const unsigned index = welder.add( piece.corners[k + ( face ? 2 - c : c )], face != 0, out.vertices, written.firstVertex );
					if( index >= DRAW_INDICES_MAX )
						return false;
					triangle.index[c] = (unsigned short)index;
				}
				out.triangles.push_back( triangle );
			}
	}
	written.vertices = (unsigned)out.vertices.size() - written.firstVertex;
	written.triangles = (unsigned)out.triangles.size() - written.firstTriangle;
	out.volume += written.volume;
	out.fragments.push_back( written );
	return written.triangles * 3 <= DRAW_INDICES_MAX;
}

}	// namespace cutting

/** Cuts a model.  FALSE, and out half filled, for one with nothing to cut: every mesh on a moving bone,
	or a mesh too dense for the draw's buffers. */
inline bool cutModel( const CutModel &model, Asset &out )
{
	using namespace cutting;
	out = Asset();
	out.volume = 0.0f;
	List<Triangle3> skin;
	collectSkin( model, skin );
	Bounds box;
	double skinArea = 0.0;
	for( size_t t = 0; t < skin.size(); ++t )
	{
		box.add( skin[t].box );
		skinArea += areaOf( skin[t] );
	}
	if( skinArea < NOTHING )
		return false;

	// a round building (a cooling tower, a dome) is a staircase of blocks: coarser until it is few enough
	Grid grid;
	List<Block> boxes;
	double step = VOXEL;
	do
	{
		placeGrid( box, step, grid );
		markSkin( skin, grid );
		markCore( skin, model.materials, grid );
		hollowCore( grid );
		mergeCore( grid, boxes );
		step = grid.step * COARSER;
	} while( boxes.size() > BLOCKS_MAX );

	const double height = std::max( box.high.z, 1.0 );
	const double volume = ( box.high.x - box.low.x ) * ( box.high.y - box.low.y ) * height;
	const double wanted = REFERENCE_CELLS * pow( volume / REFERENCE_VOLUME, 2.0 / 3.0 );
	const double stumpTop = std::max( STUMP_MIN, std::min( STUMP_MAX, STUMP_SHARE * height ) );
	Cells cells;
	placeSeeds( Seeder( skin, boxes ), (unsigned)( std::max( CELLS_MIN, std::min( CELLS_MAX, wanted ) ) + 0.5 ), cells );

	out.materials = model.materials;
	Material inner;
	inner.texture = model.innerTexture;
	inner.flags = MATERIAL_INNER;
	inner.cls = model.innerClass;
	const unsigned short innerMaterial = (unsigned short)out.materials.size();
	out.materials.push_back( inner );

	List< List<Piece> > pieces( cells.seeds.size() * HALVES );
	cutSkin( skin, cells, grid, stumpTop, pieces );
	cutCore( boxes, innerMaterial, cells, grid, stumpTop, pieces );
	size_t most = 0;
	for( size_t i = 0; i < pieces.size(); ++i )
		most += pieces[i].size();
	List<Fragment3> fragments;
	fragments.reserve( most );		// grown instead, it copied every piece again each time
	for( size_t i = 0; i < pieces.size(); ++i )
		groupCell( pieces[i], fragments );
	for( size_t i = 0; i < fragments.size(); ++i )
		weigh( fragments[i] );
	findContacts( fragments );
	mergeSmall( fragments );

	MaterialSides sides( out.materials );
	List<unsigned> numberOf( fragments.size(), 0 );
	List<unsigned> written;
	for( size_t i = 0; i < fragments.size(); ++i )
	{
		if( fragments[i].isGone )
			continue;
		numberOf[i] = (unsigned)written.size();
		written.push_back( (unsigned)i );
		if( !writeFragment( fragments[i], partOf( fragments[i], skin[0].mesh ), model.innerClass, sides, out ) )
			return false;
	}
	for( size_t k = 0; k < written.size(); ++k )
	{
		const Table<unsigned, unsigned> &touches = fragments[written[k]].touches;
		out.fragments[k].firstNeighbour = (unsigned)out.neighbours.size();
		out.fragments[k].neighbours = (unsigned)touches.size();
		for( Table<unsigned, unsigned>::const_iterator it = touches.begin(); it != touches.end(); ++it )
			out.neighbours.push_back( numberOf[it->first] );
	}
	for( size_t m = 0; m < model.meshes.size(); ++m )
	{
		if( !model.meshes[m].moves || model.meshes[m].triangles.empty() )
			continue;
		const Fragment3 whole = wholeMesh( model.meshes[m], (unsigned)m );
		if( whole.volume > 0.0 && !writeFragment( whole, (unsigned)m, model.innerClass, sides, out ) )
			return false;
		box.add( whole.box );
	}
	for( int axis = 0; axis < 3; ++axis )
	{
		out.boxMin[axis] = (float)box.low[axis];
		out.boxMax[axis] = (float)box.high[axis];
	}
	return true;
}

}	// namespace Fracture

#endif // FRACTURE_CUT_H

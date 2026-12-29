// test_fracture.cpp: the pre-fractured structures' files and holes (W3DDevice/GameClient/FractureCore.h).
// A hit takes what it lands on and never what something else still stands on; the files read back as
// lwfrag.py and lwcollapse.py write them, and a broken one is refused.

#include "test_harness.h"

#include "W3DDevice/GameClient/FractureCore.h"
#include "W3DDevice/GameClient/FractureCut.h"

#include <string.h>
#include <vector>

using namespace Fracture;

namespace {

/** A unit cube fragment at (x, y, z), its box and centroid, with these neighbours.  No triangles: the
	support rule and the hole ask only for boxes and centroids. */
void addCube( Asset &a, float x, float y, float z, const std::vector<unsigned> &neighbours )
{
	Fragment f;
	memset( &f, 0, sizeof( f ) );
	f.centroid[0] = x; f.centroid[1] = y; f.centroid[2] = z;
	for( int k = 0; k < 3; ++k )
	{
		f.boxMin[k] = f.centroid[k] - 0.5f;
		f.boxMax[k] = f.centroid[k] + 0.5f;
	}
	f.volume = 1.0f;
	f.firstNeighbour = (unsigned)a.neighbours.size();
	f.neighbours = (unsigned)neighbours.size();
	a.neighbours.insert( a.neighbours.end(), neighbours.begin(), neighbours.end() );
	f.grounded = f.boxMin[2] < GROUNDED_BELOW;
	a.fragments.push_back( f );
}

/** Two columns three high, x 0 and x 1, z 1 (on the ground), 4 and 7, joined only at the top:
	0 1 2 the left, 3 4 5 the right, 2 and 5 touching. */
Asset twoColumns()
{
	Asset a;
	addCube( a, 0, 0, 1, { 1 } );
	addCube( a, 0, 0, 4, { 0, 2 } );
	addCube( a, 0, 0, 7, { 1, 5 } );
	addCube( a, 1, 0, 1, { 4 } );
	addCube( a, 1, 0, 4, { 3, 5 } );
	addCube( a, 1, 0, 7, { 4, 2 } );
	a.volume = 6.0f;
	return a;
}

void put( std::vector<unsigned char> &b, const void *data, size_t n )
{
	const unsigned char *p = (const unsigned char *)data;
	b.insert( b.end(), p, p + n );
}
void putU32( std::vector<unsigned char> &b, unsigned v ) { put( b, &v, 4 ); }
void putU16( std::vector<unsigned char> &b, unsigned short v ) { put( b, &v, 2 ); }
void putF32( std::vector<unsigned char> &b, float v ) { put( b, &v, 4 ); }

/// One material and two fragments as lwfrag.py writes them: a one-triangle fragment on the ground and
/// one at z 10 beside it, neighbours of each other.
std::vector<unsigned char> smallLwfrag()
{
	std::vector<unsigned char> b;
	put( b, "LWFR", 4 );
	putU32( b, 1 );
	putU32( b, 1 );
	putU32( b, 2 );
	for( int k = 0; k < 6; ++k ) putF32( b, k < 3 ? 0.0f : 11.0f );
	char name[32] = "LWFort_Stone.tga";
	put( b, name, 32 );
	b.push_back( 0 );
	b.push_back( 0 );
	putU16( b, 0 );
	for( int i = 0; i < 2; ++i )
	{
		const float z = i == 0 ? 0.0f : 10.0f;
		putF32( b, 0.3f ); putF32( b, 0.3f ); putF32( b, z + 0.3f );
		putF32( b, 2.0f );
		b.push_back( 1 );
		b.push_back( i == 0 ? FRAGMENT_GROUND : 0 );
		putU16( b, (unsigned short)( 4 + i ) );
		putU32( b, 1 );
		putU32( b, 3 );
		putU32( b, 1 );
		putU32( b, (unsigned)( 1 - i ) );
		putF32( b, 0.5f );
		const float corner[3][3] = { { 0, 0, z }, { 1, 0, z }, { 0, 1, z + 1 } };
		for( int v = 0; v < 3; ++v )
		{
			for( int k = 0; k < 3; ++k ) putF32( b, corner[v][k] );
			putF32( b, 0 ); putF32( b, 0 ); putF32( b, 1 );
			putF32( b, 0.5f ); putF32( b, 0.5f );
		}
		putU16( b, 0 ); putU16( b, 1 ); putU16( b, 2 ); putU16( b, 0 );
	}
	return b;
}

/// The house the cutter's tests cut: walls and a flat roof with no floor, the way the game's artists built.
const float HOUSE_LOW[3] = { -20.0f, -15.0f, 0.0f };
const float HOUSE_HIGH[3] = { 20.0f, 15.0f, 24.0f };

/// Two triangles facing the side a, b, c go round anticlockwise from.
void addQuad( CutMesh &mesh, const float a[3], const float b[3], const float c[3], const float d[3] )
{
	const float u[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, v[3] = { d[0] - a[0], d[1] - a[1], d[2] - a[2] };
	float normal[3] = { u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0] };
	const float length = sqrtf( normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2] );
	const float *corners[4] = { a, b, c, d };
	CutCorner made[4];
	for( int i = 0; i < 4; ++i )
	{
		for( int axis = 0; axis < 3; ++axis )
		{
			made[i].pos[axis] = corners[i][axis];
			made[i].normal[axis] = normal[axis] / length;
		}
		made[i].uv[0] = i == 1 || i == 2 ? 1.0f : 0.0f;
		made[i].uv[1] = i >= 2 ? 1.0f : 0.0f;
	}
	const CutTriangle first = { { made[0], made[1], made[2] }, 0 }, second = { { made[0], made[2], made[3] }, 0 };
	mesh.triangles.push_back( first );
	mesh.triangles.push_back( second );
}

/// Four walls and a roof, the roof running past the walls by eave.
void addOpenBox( CutMesh &mesh, const float low[3], const float high[3], float eave )
{
	const float corner[4][2] = { { low[0], low[1] }, { high[0], low[1] }, { high[0], high[1] }, { low[0], high[1] } };
	for( int i = 0; i < 4; ++i )
	{
		const float *from = corner[i], *to = corner[( i + 1 ) % 4];
		const float a[3] = { from[0], from[1], low[2] }, b[3] = { to[0], to[1], low[2] };
		const float c[3] = { to[0], to[1], high[2] }, d[3] = { from[0], from[1], high[2] };
		addQuad( mesh, a, b, c, d );
	}
	const float a[3] = { low[0] - eave, low[1] - eave, high[2] }, b[3] = { high[0] + eave, low[1] - eave, high[2] };
	const float c[3] = { high[0] + eave, high[1] + eave, high[2] }, d[3] = { low[0] - eave, high[1] + eave, high[2] };
	addQuad( mesh, a, b, c, d );
}

CutModel house( float eave )
{
	CutModel model;
	Material wall;
	wall.texture = "CBWall.tga";
	wall.flags = 0;
	wall.cls = 1;
	model.materials.push_back( wall );
	model.innerTexture = "LWFrag_InnerStone.tga";
	model.innerClass = 1;
	model.meshes.resize( 1 );
	model.meshes[0].moves = false;
	addOpenBox( model.meshes[0], HOUSE_LOW, HOUSE_HIGH, eave );
	return model;
}

float triangleArea( const float a[3], const float b[3], const float c[3] )
{
	const float u[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, v[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
	const float x = u[1] * v[2] - u[2] * v[1], y = u[2] * v[0] - u[0] * v[2], z = u[0] * v[1] - u[1] * v[0];
	return 0.5f * sqrtf( x * x + y * y + z * z );
}

/// The area the fragments draw in the broken faces' sheet, or in all the others.
float fragmentArea( const Asset &a, bool inner )
{
	float area = 0.0f;
	for( size_t f = 0; f < a.fragments.size(); ++f )
	{
		const Vertex *vertices = &a.vertices[a.fragments[f].firstVertex];
		for( unsigned t = 0; t < a.fragments[f].triangles; ++t )
		{
			const Triangle &triangle = a.triangles[a.fragments[f].firstTriangle + t];
			if( ( ( a.materials[triangle.material].flags & MATERIAL_INNER ) != 0 ) == inner )
				area += triangleArea( vertices[triangle.index[0]].pos, vertices[triangle.index[1]].pos, vertices[triangle.index[2]].pos );
		}
	}
	return area;
}

}	// namespace

/** The fragments drawn whole are the model: every bit of its skin is in one of them, and none twice. */
TEST(fracture_cut_keeps_the_whole_skin)
{
	const CutModel model = house( 4.0f );
	float modelArea = 0.0f;
	for( size_t t = 0; t < model.meshes[0].triangles.size(); ++t )
	{
		const CutCorner *corners = model.meshes[0].triangles[t].corners;
		modelArea += triangleArea( corners[0].pos, corners[1].pos, corners[2].pos );
	}
	Asset a;
	CHECK( cutModel( model, a ) );
	CHECK( a.fragments.size() > 10 );
	CHECK_NEAR( modelArea, fragmentArea( a, false ), modelArea * 0.001f );
	for( int axis = 0; axis < 3; ++axis )
	{
		const float eave = axis < 2 ? 4.0f : 0.0f;
		CHECK_NEAR( HOUSE_LOW[axis] - eave, a.boxMin[axis], 1e-3f );
		CHECK_NEAR( HOUSE_HIGH[axis] + eave, a.boxMax[axis], 1e-3f );
	}
}

/** Walls with no floor still have an inside to break, and it stays inside them: nothing solid hangs in
	the air under the eaves. */
TEST(fracture_cut_fills_the_walls_and_not_the_air_under_an_eave)
{
	Asset a;
	CHECK( cutModel( house( 12.0f ), a ) );
	CHECK( fragmentArea( a, true ) > 1000.0f );
	const float VOXEL_ACROSS = 2.0f;
	int outside = 0;
	for( size_t f = 0; f < a.fragments.size(); ++f )
	{
		const Fragment &fragment = a.fragments[f];
		for( unsigned t = 0; t < fragment.triangles; ++t )
		{
			const Triangle &triangle = a.triangles[fragment.firstTriangle + t];
			if( !( a.materials[triangle.material].flags & MATERIAL_INNER ) )
				continue;
			for( int corner = 0; corner < 3; ++corner )
			{
				const float *pos = a.vertices[fragment.firstVertex + triangle.index[corner]].pos;
				for( int axis = 0; axis < 2; ++axis )
					if( pos[axis] < HOUSE_LOW[axis] - VOXEL_ACROSS || pos[axis] > HOUSE_HIGH[axis] + VOXEL_ACROSS )
						++outside;
			}
		}
	}
	CHECK_EQ( 0, outside );
}

int sinkingFragments( const Asset &a )
{
	int sinking = 0;
	for( size_t f = 0; f < a.fragments.size(); ++f )
		if( a.fragments[f].flags & FRAGMENT_SINKS )
			++sinking;
	return sinking;
}

/** A house whose one sheet is drawn cut out has walls all the same: it breaks into them, and its ruin is
	not a few stumps with the rest gone into the ground. */
TEST(fracture_cut_takes_a_cut_out_sheet_that_covers_the_house_for_its_walls)
{
	CutModel model = house( 4.0f );
	model.materials[0].flags = MATERIAL_ALPHA_TEST | MATERIAL_DECAL;
	Asset a;
	CHECK( cutModel( model, a ) );
	CHECK( fragmentArea( a, true ) > 1000.0f );
	CHECK( sinkingFragments( a ) < (int)a.fragments.size() / 4 );
}

/// A mast of bare planes has no inside; its pieces are the wreck, and lie where they fall.
TEST(fracture_cut_leaves_a_frames_pieces_lying)
{
	CutModel model = house( 0.0f );
	model.meshes[0].triangles.clear();
	const float a[3] = { -4.0f, 0.0f, 0.0f }, b[3] = { 4.0f, 0.0f, 0.0f }, c[3] = { 4.0f, 0.0f, 90.0f }, d[3] = { -4.0f, 0.0f, 90.0f };
	addQuad( model.meshes[0], a, b, c, d );
	addQuad( model.meshes[0], d, c, b, a );
	Asset mast;
	CHECK( cutModel( model, mast ) );
	CHECK( fragmentArea( mast, true ) < 1.0f );
	CHECK_EQ( 0, sinkingFragments( mast ) );
}

/** Whole, the building stands: every fragment that is not on the ground reaches it through neighbours,
	each of which knows it back. */
TEST(fracture_cut_leaves_nothing_floating)
{
	Asset a;
	CHECK( cutModel( house( 4.0f ), a ) );
	std::vector<unsigned> reached;
	std::vector<bool> stands( a.fragments.size(), false );
	for( size_t f = 0; f < a.fragments.size(); ++f )
		if( a.fragments[f].grounded )
		{
			stands[f] = true;
			reached.push_back( (unsigned)f );
		}
	CHECK( !reached.empty() );
	bool isMutual = true;
	for( size_t i = 0; i < reached.size(); ++i )
	{
		const Fragment &fragment = a.fragments[reached[i]];
		for( unsigned n = 0; n < fragment.neighbours; ++n )
		{
			const unsigned other = a.neighbours[fragment.firstNeighbour + n];
			const unsigned *back = &a.neighbours[a.fragments[other].firstNeighbour];
			isMutual = isMutual && std::find( back, back + a.fragments[other].neighbours, reached[i] ) != back + a.fragments[other].neighbours;
			if( !stands[other] )
			{
				stands[other] = true;
				reached.push_back( other );
			}
		}
	}
	CHECK( isMutual );
	CHECK_EQ( a.fragments.size(), reached.size() );
}

/** A save keeps the holes by fragment number, so a model cuts the same way every time. */
TEST(fracture_cut_is_the_same_every_time)
{
	Asset a, b;
	CHECK( cutModel( house( 4.0f ), a ) );
	CHECK( cutModel( house( 4.0f ), b ) );
	CHECK_EQ( a.fragments.size(), b.fragments.size() );
	CHECK( a.neighbours == b.neighbours );
	CHECK_EQ( a.vertices.size(), b.vertices.size() );
	CHECK_MEM( &a.vertices[0], &b.vertices[0], a.vertices.size() * sizeof( Vertex ) );
	CHECK_EQ( a.triangles.size(), b.triangles.size() );
	CHECK_MEM( &a.triangles[0], &b.triangles[0], a.triangles.size() * sizeof( Triangle ) );
}

/** A turret turns on its bone, so it is one fragment that names its own mesh. */
TEST(fracture_cut_leaves_a_moving_mesh_whole)
{
	CutModel model = house( 0.0f );
	model.meshes.resize( 2 );
	model.meshes[1].moves = true;
	const float low[3] = { -4.0f, -4.0f, 24.0f }, high[3] = { 4.0f, 4.0f, 32.0f };
	addOpenBox( model.meshes[1], low, high, 0.0f );
	Asset a;
	CHECK( cutModel( model, a ) );
	int turrets = 0;
	for( size_t f = 0; f < a.fragments.size(); ++f )
		if( a.fragments[f].part == 1 )
		{
			++turrets;
			CHECK_EQ( model.meshes[1].triangles.size(), (size_t)a.fragments[f].triangles );
		}
	CHECK_EQ( 1, turrets );
	CHECK_NEAR( 32.0f, a.boxMax[2], 1e-3f );
	CHECK( boneMovesByCode( "TURRET01" ) );
	CHECK( !boneMovesByCode( "CHIMNEY" ) );
}

/// Nothing to cut is refused, and the building keeps its model.
TEST(fracture_cut_refuses_a_model_with_no_skin)
{
	CutModel model = house( 0.0f );
	model.meshes[0].triangles.clear();
	Asset a;
	CHECK( !cutModel( model, a ) );
	model.meshes.clear();
	CHECK( !cutModel( model, a ) );
}

/** A file lwfrag.py writes reads back: the counts, the neighbours, a fragment's box from its vertices,
	and which stand on the ground. */
TEST(fracture_lwfrag_reads_back_what_lwfrag_py_writes)
{
	const std::vector<unsigned char> b = smallLwfrag();
	Asset a;
	CHECK( parse( &b[0], b.size(), a ) );
	CHECK_EQ( 1, (int)a.materials.size() );
	CHECK_STR( "LWFort_Stone.tga", a.materials[0].texture.c_str() );
	CHECK_EQ( 2, (int)a.fragments.size() );
	CHECK_EQ( 6, (int)a.vertices.size() );
	CHECK_EQ( 1u, a.neighbours[a.fragments[0].firstNeighbour] );
	CHECK_EQ( 5, (int)a.fragments[1].part );
	CHECK_NEAR( 10.0f, a.fragments[1].boxMin[2], 1e-6f );
	CHECK_NEAR( 11.0f, a.fragments[1].boxMax[2], 1e-6f );
	CHECK( a.fragments[0].grounded );
	CHECK( !a.fragments[1].grounded );
	CHECK_NEAR( 4.0f, a.volume, 1e-6f );
}

/// A cut-off file, a wrong magic and a triangle past its vertices are refused.
TEST(fracture_lwfrag_refuses_a_broken_file)
{
	std::vector<unsigned char> b = smallLwfrag();
	Asset a;
	CHECK( !parse( &b[0], b.size() - 1, a ) );
	std::vector<unsigned char> magic = b;
	magic[0] = 'X';
	CHECK( !parse( &magic[0], magic.size(), a ) );
	std::vector<unsigned char> index = b;
	index[b.size() - 8] = 7;		// the last triangle's first index, of three vertices
	CHECK( !parse( &index[0], index.size(), a ) );
}

/** A hit on the left column's middle takes it, since the left top still hangs from the right top.  The
	right column's middle then cannot go: both tops would be left on nothing. */
TEST(fracture_a_hit_takes_what_it_lands_on_and_keeps_everything_standing)
{
	const Asset a = twoColumns();
	std::vector<unsigned char> standing( 6, 1 ), kept( 6, 0 );
	std::vector<unsigned> out;
	const float middle[3] = { 0, 0, 4 };
	knockOut( a, standing, kept, middle, 0.8f, 100.0f, out );
	CHECK_EQ( 1, (int)out.size() );
	CHECK_EQ( 1u, out[0] );		// the left top still hangs from the right one
	const float rightMiddle[3] = { 1, 0, 4 };
	knockOut( a, standing, kept, rightMiddle, 0.8f, 100.0f, out );
	CHECK_EQ( 0, (int)out.size() );		// both tops would be left on nothing
	CHECK_EQ( 1, (int)standing[4] );
}

/// A blast over the whole of one column takes it, nearest first, but stops short of leaving the other
/// column's top without its way down.
TEST(fracture_a_wide_blast_stops_at_what_the_rest_stands_on)
{
	const Asset a = twoColumns();
	std::vector<unsigned char> standing( 6, 1 ), kept( 6, 0 );
	std::vector<unsigned> out;
	const float left[3] = { -0.6f, 0, 4 };
	knockOut( a, standing, kept, left, 3.2f, 100.0f, out );
	// 1 goes first (nearest); the right middle, in reach too, would leave the tops on nothing; then 0 and 2
	CHECK_EQ( 3, (int)out.size() );
	for( int i = 3; i < 6; ++i )
		CHECK_EQ( 1, (int)standing[i] );
	const float right[3] = { 1, 0, 4 };
	knockOut( a, standing, kept, right, 3.6f, 100.0f, out );
	CHECK_EQ( 1, (int)out.size() );
	CHECK_EQ( 5u, out[0] );		// its top; the middle and the foot hold each other up
}

/// A kept fragment (a gun) never goes, the budget caps the volume, and a point beside the structure
/// takes the one fragment within reach.
TEST(fracture_a_hit_spares_the_gun_and_keeps_to_its_budget)
{
	const Asset a = twoColumns();
	std::vector<unsigned char> standing( 6, 1 ), kept( 6, 0 );
	kept[2] = 1;
	std::vector<unsigned> out;
	const float top[3] = { -0.4f, 0, 7 };		// 0.9 from the right top's box: out of a 0.8 hole's reach
	knockOut( a, standing, kept, top, 0.8f, 100.0f, out );
	CHECK_EQ( 0, (int)out.size() );
	knockOut( a, standing, kept, top, 3.6f, 1.5f, out );
	CHECK_EQ( 1, (int)out.size() );		// one cube's worth of budget
	const float beside[3] = { 0, 0, 10.1f };
	std::vector<unsigned char> fresh( 6, 1 ), none( 6, 0 );
	knockOut( a, fresh, none, beside, 3.0f, 100.0f, out );
	CHECK_EQ( 1, (int)out.size() );
	CHECK_EQ( 2u, out[0] );
}

/// A baked track stands before its start, blends between keys and rests on its last.
TEST(fracture_lwcollapse_track_blends_and_rests)
{
	std::vector<unsigned char> b;
	put( b, "LWCO", 4 );
	putU32( b, 1 );
	putU32( b, 2 );
	putU16( b, 30 );
	putU16( b, 3 );
	putF32( b, 1.0f / 64.0f );
	putU32( b, 2 );
	putU16( b, 0 ); putU16( b, 0 ); putU32( b, 0 ); b.push_back( COLLAPSE_STAYS ); b.push_back( 0 ); putU16( b, 0 );
	putU16( b, 1 ); putU16( b, 2 ); putU32( b, 0 ); b.push_back( 0 ); b.push_back( 0 ); putU16( b, 0 );
	const short keys[2][7] = { { 0, 0, 640, 0, 0, 0, 32767 }, { 64, 0, 0, 0, 0, 32767, 0 } };
	put( b, keys, sizeof( keys ) );
	Collapse c;
	CHECK( parseCollapse( &b[0], b.size(), 2, c ) );
	CHECK( !parseCollapse( &b[0], b.size(), 3, c ) );
	CHECK( parseCollapse( &b[0], b.size(), 2, c ) );
	float pos[3], rot[4];
	CHECK( !trackPose( c, 0, 2.0f, pos, rot ) );		// a stump
	CHECK( !trackPose( c, 1, 0.5f, pos, rot ) );		// before its start
	CHECK( trackPose( c, 1, 1.5f, pos, rot ) );
	CHECK_NEAR( 0.5f, pos[0], 1e-4f );
	CHECK_NEAR( 5.0f, pos[2], 1e-4f );
	CHECK_NEAR( 0.70711f, rot[2], 1e-3f );
	CHECK( trackPose( c, 1, 9.0f, pos, rot ) );
	CHECK_NEAR( 1.0f, pos[0], 1e-4f );
	CHECK_NEAR( 1.0f, rot[2], 1e-4f );

	// version 2: the same block twice, falling toward +x and toward -y, as lwcollapse.py writes it
	std::vector<unsigned char> v2;
	put( v2, "LWCO", 4 );
	putU32( v2, 2 );
	putU32( v2, 2 );
	putU16( v2, 30 );
	putU16( v2, 3 );
	putF32( v2, 1.0f / 64.0f );
	putU32( v2, 2 );
	const unsigned first = 24 + 2 * 12;
	putF32( v2, 0.0f ); putU32( v2, first ); putU32( v2, (unsigned)b.size() );
	putF32( v2, 270.0f ); putU32( v2, first + (unsigned)b.size() ); putU32( v2, (unsigned)b.size() );
	put( v2, &b[0], b.size() );
	put( v2, &b[0], b.size() );
	std::vector<Collapse> ways;
	CHECK( parseCollapses( &v2[0], v2.size(), 2, ways ) );
	CHECK_EQ( 2, (int)ways.size() );
	CHECK_NEAR( 270.0f, ways[1].angle, 1e-4f );
	CHECK_EQ( 0, (int)nearestCollapse( ways, 30.0f ) );
	CHECK_EQ( 1, (int)nearestCollapse( ways, -100.0f ) );		// 260: nearer 270 than 360
	CHECK_EQ( 0, (int)nearestCollapse( ways, 350.0f ) );
	CHECK( !parseCollapses( &v2[0], v2.size() - 1, 2, ways ) );
	CHECK( parseCollapses( &b[0], b.size(), 2, ways ) );
	CHECK_EQ( 1, (int)ways.size() );
}

/// The slabs go over in turn toward the end asked for, none of them into the ground, and the first has to wait for nobody.
TEST(fracture_dominoes_go_over_one_after_another)
{
	Asset a;
	const float low[3] = { -20.0f, -50.0f, 0.0f }, high[3] = { 20.0f, 50.0f, 40.0f };
	memcpy( a.boxMin, low, sizeof( low ) );
	memcpy( a.boxMax, high, sizeof( high ) );
	const Dominoes row = rowOf( a, -1.0f );
	CHECK_EQ( 1, row.along );
	CHECK_EQ( 7, row.count );
	const float first[3] = { 5.0f, 49.0f, 40.0f }, last[3] = { 5.0f, -49.0f, 40.0f };
	CHECK_EQ( 0, dominoAt( row, first ) );
	CHECK_EQ( 6, dominoAt( row, last ) );
	float out[3];
	CHECK_NEAR( 0.0f, dominoPose( row, 6, last, DOMINO_NEXT, out ), 0.0001f );
	CHECK_NEAR( 40.0f, out[2], 0.0001f );
	CHECK( dominoPose( row, 0, first, DOMINO_NEXT, out ) > 0.0f );
	CHECK( out[1] < first[1] );
	CHECK_NEAR( 5.0f, out[0], 0.0001f );
	for( int domino = 0; domino < row.count; ++domino )
	{
		const float back[3] = { 0.0f, 50.0f - row.width * (float)domino, 0.0f };		// the foot of the side that comes up
		CHECK_NEAR( row.lean, dominoPose( row, domino, back, dominoDown( domino ), out ), 0.0001f );
		CHECK( out[2] >= 0.0f && out[2] <= row.width );
	}
}

/// Into itself: nothing has moved at the start, and at the end every point is nearer the middle.
TEST(fracture_a_structure_pulled_in_ends_round_its_middle)
{
	const float corner[3] = { 30.0f, -40.0f, 60.0f };
	float out[3];
	CHECK_NEAR( 0.0f, pulledIn( corner, 20.0f, 0.0f, out ), 0.0001f );
	CHECK_NEAR( 30.0f, out[0], 0.0001f );
	CHECK_NEAR( 60.0f, out[2], 0.0001f );
	CHECK( pulledIn( corner, 20.0f, 1.0f, out ) > 0.0f );
	CHECK( sqrtf( out[0] * out[0] + out[1] * out[1] ) < 25.0f );
	CHECK( out[2] > 20.0f && out[2] < 40.0f );
}

/// A ruin piece over air drops onto what is under it, and the one resting on it comes down with it.
TEST(fracture_a_ruin_piece_over_air_drops_and_takes_its_load_with_it)
{
	const Box pieces[4] =
	{
		{ { 0, 0, 0 }, { 10, 10, 4 } },				// on the ground
		{ { 0, 0, 4 }, { 10, 10, 8 } },				// on the first
		{ { 20, 0, 9 }, { 30, 10, 12 } },			// 9 units of air under it
		{ { 22, 2, 12 }, { 28, 8, 14 } },			// on the third
	};
	const std::vector<Box> boxes( pieces, pieces + 4 );
	const std::vector<float> ground( 4, 0.0f );
	std::vector<float> gaps;
	dropGaps( boxes, ground, 1.5f, 0.5f, gaps );
	CHECK_NEAR( 0.0f, gaps[0], 1e-6f );
	CHECK_NEAR( 0.0f, gaps[1], 1e-6f );
	CHECK_NEAR( 9.0f, gaps[2], 1e-6f );
	CHECK_NEAR( 9.0f, gaps[3], 1e-6f );
	std::vector<float> higher( 4, 8.0f );		// ground up to 1 unit under the third: it stays
	dropGaps( boxes, higher, 1.5f, 0.5f, gaps );
	CHECK_NEAR( 0.0f, gaps[2], 1e-6f );
	CHECK_NEAR( 0.0f, gaps[3], 1e-6f );
	const Box corner[2] = { { { 0, 0, 0 }, { 10, 10, 4 } }, { { 9.8f, 0, 6 }, { 20, 10, 8 } } };		// a sliver across: not held
	dropGaps( std::vector<Box>( corner, corner + 2 ), std::vector<float>( 2, 0.0f ), 1.5f, 0.5f, gaps );
	CHECK_NEAR( 6.0f, gaps[1], 1e-6f );
}

namespace {

MeshLook mesh( const char *full, const char *texture0, const char *texture1 = NULL )
{
	MeshLook m;
	m.mesh = meshKey( full );
	m.textures.push_back( textureKey( texture0 ) );
	if( texture1 )
		m.textures.push_back( textureKey( texture1 ) );
	return m;
}

}	// namespace

/// Names as the look follows them: a mesh past its container, a texture without its extension, a model past the asset manager's prefix.
TEST(fracture_look_keys_drop_container_extension_and_copy_prefix)
{
	CHECK( meshKey( "ABBtCmdHQ_D.WALL01" ) == "wall01" );
	CHECK( meshKey( "ABBtCmdHQ.Wall01" ) == meshKey( "abbtcmdhq_dn.WALL01" ) );
	CHECK( meshKey( "NOCONTAINER" ) == "nocontainer" );
	CHECK( textureKey( "ABBtCmdHQ_D.tga" ) == "abbtcmdhq_d" );
	CHECK( textureKey( "abbtcmdhq_d.dds" ) == textureKey( "ABBtCmdHQ_D.TGA" ) );
	CHECK( modelKey( "UBScudStrm_A1" ) == "ubscudstrm_a1" );
	CHECK( modelKey( "#16711680!1!>#ubscudstrm_a1" ) == "ubscudstrm_a1" );
	CHECK( modelKey( "#K3#16711680!1!>#ubscudstrm_a1" ) == "ubscudstrm_a1" );
}

/** A civilian house is modelled again for its damage, mesh names and all: its sheet is found by name on
	any mesh, the plainest copy first, and from a snow copy too. */
TEST(fracture_look_finds_a_sheets_state_copy_on_any_mesh)
{
	std::vector<MeshLook> damaged;
	damaged.push_back( mesh( "CBAirport_D.GLOW", "CBAirport_DN.tga", "CBDamageBits01.tga" ) );
	damaged.push_back( mesh( "CBAirport_D.HOLES", "lakedusk.tga", "CBAirport_D.tga" ) );
	unsigned at = 9, slot = 9;
	CHECK( findStateCopy( damaged, textureKey( "CBAirport.tga" ), at, slot ) );
	CHECK_EQ( 1u, at );
	CHECK_EQ( 1u, slot );
	CHECK( findStateCopy( damaged, textureKey( "CBAirport_S.tga" ), at, slot ) );
	CHECK_EQ( 1u, slot );
	CHECK( findStateCopy( damaged, textureKey( "CBAirport_S_R.tga" ), at, slot ) );
	CHECK_EQ( 1u, slot );
	CHECK( !findStateCopy( damaged, textureKey( "CBCthdrl.tga" ), at, slot ) );
	CHECK( sameSheet( textureKey( "CBGCtage01.tga" ), textureKey( "CBGCtage01_DNG.tga" ) ) );
	CHECK( sameSheet( textureKey( "CBMogDis03_RR.tga" ), textureKey( "CBMogDis03_E_R.tga" ) ) );		// the rebuilt art's names
	CHECK( !sameSheet( textureKey( "CBMogDis03_RR.tga" ), textureKey( "CBMogDis03_R_R.tga" ) ) );		// and its ruin's
}

/** A damaged or night copy keeps the meshes: each takes its namesake's texture in the same slot, a copy
	with an extra plane first is matched by name and not by place, and only a copy renamed throughout is
	matched by place. */
TEST(fracture_look_finds_each_meshs_counterpart_by_name_then_by_place)
{
	std::vector<MeshLook> cut;
	cut.push_back( mesh( "UBCmdHQ.WALL01", "UBCmdHQ.tga", "UBCmdHQ2.tga" ) );
	cut.push_back( mesh( "UBCmdHQ.ROOF", "UBCmdHQ2.tga" ) );
	unsigned at = 9, slot = 9;
	CHECK( findTexture( cut, textureKey( "ubcmdhq2.TGA" ), at, slot ) );
	CHECK_EQ( 0u, at );
	CHECK_EQ( 1u, slot );
	CHECK( !findTexture( cut, textureKey( "LWFrag_InnerStone.tga" ), at, slot ) );

	std::vector<MeshLook> damaged;
	damaged.push_back( mesh( "UBCmdHQ_D.ROOF", "UBCmdHQ2_D.tga" ) );
	damaged.push_back( mesh( "UBCmdHQ_D.WALL01", "UBCmdHQ_D.tga", "UBCmdHQ2_D.tga" ) );
	CHECK_EQ( 1, counterpart( cut, 0, damaged ) );
	CHECK_EQ( 0, counterpart( cut, 1, damaged ) );
	CHECK_EQ( 2u, sharedMeshes( cut, damaged ) );

	// UBCmdHQC: an extra PLANE01 first shifts every place by one; the names still find them
	std::vector<MeshLook> shifted;
	shifted.push_back( mesh( "UBCmdHQC.PLANE01", "Decal.tga" ) );
	shifted.push_back( mesh( "UBCmdHQC.WALL01", "UBCmdHQC.tga", "UBCmdHQ2.tga" ) );
	shifted.push_back( mesh( "UBCmdHQC.ROOF", "UBCmdHQ2.tga" ) );
	CHECK_EQ( 1, counterpart( cut, 0, shifted ) );
	CHECK_EQ( 2, counterpart( cut, 1, shifted ) );

	// a door state's other model: as many meshes, one name shared, the other mesh is not there
	std::vector<MeshLook> door;
	door.push_back( mesh( "NBNMissle_A2.DOOR", "Door.tga" ) );
	door.push_back( mesh( "NBNMissle_A2.ROOF", "UBCmdHQ2.tga" ) );
	CHECK_EQ( -1, counterpart( cut, 0, door ) );
	CHECK_EQ( 1, counterpart( cut, 1, door ) );

	// renamed throughout, as many meshes: by place; a different count: nothing
	std::vector<MeshLook> renamed;
	renamed.push_back( mesh( "ABBtCmdHQ_A.M1", "A.tga", "B.tga" ) );
	renamed.push_back( mesh( "ABBtCmdHQ_A.M2", "B.tga" ) );
	CHECK_EQ( 0u, sharedMeshes( cut, renamed ) );
	CHECK_EQ( 1, counterpart( cut, 1, renamed ) );
	renamed.pop_back();
	CHECK_EQ( -1, counterpart( cut, 0, renamed ) );
	CHECK_EQ( -1, counterpart( cut, 5, damaged ) );
}

/** A counterpart's texture is found by its sheet, not its place: the damaged airfield lists the cut
	model's sheets in another order, and the same slot put the posters on its runway. */
TEST(fracture_look_finds_each_slots_sheet_in_the_counterpart)
{
	const MeshLook cut = mesh( "NBAirfield.NBAIRFIELD", "nbrunway_R.tga", "NTPosters01_R.tga" );
	const MeshLook damaged = mesh( "NBAirfield_D.NBAIRFIELD", "NTPosters01_R.tga", "nbrunway_D_R.tga" );
	CHECK_EQ( 1, counterpartSlot( cut, 0, damaged ) );
	CHECK_EQ( 0, counterpartSlot( cut, 1, damaged ) );
	CHECK_EQ( -1, counterpartSlot( cut, 2, damaged ) );

	CHECK( sameSheet( textureKey( "TRAirfld_Conc.tga" ), textureKey( "TRAirfld_ConcD.tga" ) ) );
	CHECK( sameSheet( textureKey( "nbrunway.tga" ), textureKey( "nbrunway_DS.tga" ) ) );
	CHECK( sameSheet( textureKey( "ZHCA_Tank.tga" ), textureKey( "#16711680#zhca_tank.tga" ) ) );
	CHECK( sameSheet( textureKey( "nbconyard.tga" ), textureKey( "#nbconyard.tga!H0.1S0V0" ) ) );
	CHECK( !sameSheet( textureKey( "NTWalls01.tga" ), textureKey( "NTWalls03.tga" ) ) );
	CHECK( !sameSheet( textureKey( "nbairfield.tga" ), textureKey( "nbairfield_.tga" ) ) );
	CHECK( !sameSheet( textureKey( "nbrunway.tga" ), textureKey( "nbrunwaylights.tga" ) ) );

	// a skin's retexture keeps its place; a sheet the cut mesh wears elsewhere does not
	const MeshLook skinned = mesh( "NBAirfield.NBAIRFIELD", "SkinThx_runway.tga", "NTPosters01_R.tga" );
	CHECK_EQ( 0, counterpartSlot( cut, 0, skinned ) );
	const MeshLook swapped = mesh( "NBAirfield.NBAIRFIELD", "NTPosters01_R.tga", "Other.tga" );
	CHECK_EQ( -1, counterpartSlot( cut, 0, swapped ) );

	// the really damaged airfield adds a sheet: found by name, never by place
	MeshLook added = mesh( "NBAirfield_E.NBAIRFIELD", "NTPosters01_R.tga", "nbrunway_E_R.tga" );
	added.textures.push_back( textureKey( "NBconyard_R.tga" ) );
	CHECK_EQ( 1, counterpartSlot( cut, 0, added ) );
	MeshLook grown = skinned;
	grown.textures.push_back( textureKey( "NBconyard_R.tga" ) );
	CHECK_EQ( -1, counterpartSlot( cut, 0, grown ) );

	// a sibling sheet whose name only adds state letters loses to the sheet itself
	const MeshLook walls = mesh( "NBBarracks.WALLS", "nbwall.tga", "nbwalls.tga" );
	const MeshLook wallsSwapped = mesh( "NBBarracks_N.WALLS", "nbwalls.tga", "nbwall.tga" );
	CHECK_EQ( 1, counterpartSlot( walls, 0, wallsSwapped ) );
	CHECK_EQ( 0, counterpartSlot( walls, 1, wallsSwapped ) );
}

/// A garrison's own parts stay drawn from the live model: neither the walls nor their damaged copies are among them.
TEST(fracture_tells_a_garrisons_sandbags_and_flag_from_the_house)
{
	std::vector<MeshLook> cut;
	cut.push_back( mesh( "CBChalet_S.WALLS", "CBChalet_S.tga" ) );
	cut.push_back( mesh( "CBChalet_S.ROOF", "CBRoof_S.tga" ) );
	CHECK( isBroughtByGarrison( cut, mesh( "CBChalet_DSG.SNDBG01", "PMSandbags2_S.tga" ) ) );
	CHECK( isBroughtByGarrison( cut, mesh( "CBChalet_DSG.HOUSECOLOR01", "Housecolor2.tga" ) ) );
	CHECK( !isBroughtByGarrison( cut, mesh( "CBChalet_DSG.WALLS", "Other.tga" ) ) );
	CHECK( !isBroughtByGarrison( cut, mesh( "CBChalet_DSG.OBJECT01", "CBChalet_SG.tga" ) ) );
}

/// The box from low to high as leanOn takes it.
static Leaning leaning( float lowX, float highX, float lowY, float highY, float lowZ, float highZ )
{
	const float low[3] = { lowX, lowY, lowZ }, high[3] = { highX, highY, highZ };
	Leaning thing;
	for( int p = 0; p < Leaning::POINTS; ++p )
		for( int axis = 0; axis < 3; ++axis )
			thing.points[p][axis] = p == Leaning::POINTS - 1 ? ( low[axis] + high[axis] ) / 2.0f : ( p >> axis & 1 ) ? high[axis] : low[axis];
	return thing;
}

/// A sandbag leans on the piece behind it, a trim on every piece along it, and a flag goes with its pole.
TEST(fracture_what_a_garrison_brought_leans_on_the_nearest_pieces)
{
	Asset a;
	for( int f = 0; f < 3; ++f )
	{
		Fragment piece = Fragment();
		for( int axis = 0; axis < 3; ++axis )
		{
			piece.boxMin[axis] = axis == 0 ? 10.0f * f : 0.0f;
			piece.boxMax[axis] = axis == 0 ? 10.0f * f + 12.0f : 10.0f;
			piece.centroid[axis] = ( piece.boxMin[axis] + piece.boxMax[axis] ) / 2.0f;
		}
		a.fragments.push_back( piece );
	}
	std::vector<Leaning> things;
	things.push_back( leaning( 14.0f, 18.0f, -2.0f, 0.0f, 0.0f, 2.0f ) );			// a sandbag
	things.push_back( leaning( 1.0f, 31.0f, -1.0f, 0.0f, 9.0f, 10.0f ) );			// a trim along all three
	things.push_back( leaning( 3.0f, 4.0f, 4.0f, 5.0f, 10.0f, 30.0f ) );			// a pole
	things.push_back( leaning( 4.0f, 28.0f, 4.0f, 5.0f, 24.0f, 30.0f ) );			// its flag, over the third piece too
	leanOn( a, things );
	CHECK_EQ( 1u, things[0].fragments.size() );
	CHECK_EQ( 1u, things[0].fragments[0] );
	CHECK_EQ( 3u, things[1].fragments.size() );
	CHECK_EQ( 1u, things[2].fragments.size() );
	CHECK_EQ( 0u, things[2].fragments[0] );
	CHECK( things[3].fragments == things[2].fragments );
}

/** The draw the fragments stand in for: the highest score, the first of equals, never one with no
	model now (the scaffold's draw outside construction, a main draw at NONE), and with every score 0
	the first that has a model. */
TEST(fracture_picks_the_draw_by_score_not_by_module_order)
{
	std::vector<int> scud;			// ReplaceModule put the main draw last: the missile's draw first
	scud.push_back( 2 );
	scud.push_back( 27 + 28 );
	CHECK_EQ( 1, pickDraw( scud ) );
	std::vector<int> awaiting;	// placed, not started: main at NONE, the scaffold shares nothing
	awaiting.push_back( -1 );
	awaiting.push_back( 0 );
	CHECK_EQ( 1, pickDraw( awaiting ) );		// the rule's fallback; makeFracture refuses before it asks
	std::vector<int> ties;
	ties.push_back( -1 );
	ties.push_back( 5 );
	ties.push_back( 5 );
	CHECK_EQ( 1, pickDraw( ties ) );
	std::vector<int> renamed;
	renamed.push_back( -1 );
	renamed.push_back( 0 );
	renamed.push_back( 0 );
	CHECK_EQ( 1, pickDraw( renamed ) );
	CHECK_EQ( -1, pickDraw( std::vector<int>( 2, -1 ) ) );
	CHECK_EQ( -1, pickDraw( std::vector<int>() ) );
}

/// Retail's damaged sheets are <name>_D; the lane art's <name>D comes second.
TEST(fracture_damaged_sheet_names_try_retail_first)
{
	std::string names[2];
	CHECK( damagedNames( "ABBtCmdHQ.tga", names ) );
	CHECK( names[0] == "ABBtCmdHQ_D.tga" );
	CHECK( names[1] == "ABBtCmdHQD.tga" );
	CHECK( damagedNames( "LWFort_Stone.dds", names ) );
	CHECK( names[1] == "LWFort_StoneD.dds" );
	CHECK( damagedNames( "CBMogDis03_RR.tga", names ) );
	CHECK( names[0] == "CBMogDis03_D_r.tga" );
	CHECK( !damagedNames( "NoExtension", names ) );
}

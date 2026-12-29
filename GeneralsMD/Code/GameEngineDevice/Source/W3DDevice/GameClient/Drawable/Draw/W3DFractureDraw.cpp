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

// FILE: W3DFractureDraw.cpp
// See W3DFractureDraw.h.  One file's fragments are loaded once and shared (Shared): the model space
// vertices in static vertex buffers of at most 65535 vertices and 65535 indices each (Chunk), so the
// unsigned short draw arguments reach all of them, with every fragment's triangles in one index
// buffer by fragment and material.  A structure keeps its own index buffer of what still stands,
// grouped by the bone a fragment rides on and its material, rebuilt only when a hit changes it, so
// the standing structure is a handful of draws a frame.  What moves (debris, the collapse) is drawn a
// fragment at a time with its own transform, and the settled ruin is baked once into vertex buffers
// of its own and drawn like the standing structure.  Every draw goes through DX8Wrapper, which
// reaches both the Direct3D 11 frame and -d3d9.

#include "Common/ArchiveFileSystem.h"
#include "Common/FileSystem.h"
#include "Common/file.h"
#include "Common/GameCommon.h"
#include "Common/GameEngine.h"
#include "Common/GlobalData.h"
#include "Common/JobSystem.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Thing.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/CaptureLook.h"
#include "GameClient/ClientRandomValue.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/KeptWreck.h"
#include "GameClient/LoadScreen.h"
#include "GameClient/ObserverCamera.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/TankSkin.h"
#include "GameLogic/DayNightCycle.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Module/BodyModule.h"
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "W3DDevice/GameClient/FractureCore.h"
#include "W3DDevice/GameClient/FractureCut.h"
#include "W3DDevice/GameClient/Module/W3DFractureDraw.h"
#include "W3DDevice/GameClient/Module/W3DModelDraw.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/W3DScene.h"
#include "W3DDevice/GameClient/W3DShadow.h"
#include "W3DDevice/GameClient/W3DVolumetricShadow.h"
#include "Platform/RenderEffects.h"
#include "Platform/SunShadow.h"
#include "WW3D2/coltest.h"
#include "WW3D2/dx8indexbuffer.h"
#include "WW3D2/dx8vertexbuffer.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/ffshader.h"
#include "WW3D2/hanim.h"
#include "WW3D2/hlod.h"
#include "WW3D2/htree.h"
#include "WW3D2/matinfo.h"
#include "WW3D2/matpass.h"
#include "WW3D2/mesh.h"
#include "WW3D2/meshmdl.h"
#include "WW3D2/rendobj.h"
#include "WW3D2/rinfo.h"
#include "WW3D2/shader.h"
#include "WW3D2/skinshader.h"
#include "WW3D2/texture.h"
#include "WW3D2/vertmaterial.h"
#include "WW3D2/w3d_file.h"
#include "WW3D2/w3d_util.h"
#include "WW3D2/ww3d.h"
#include "WWMath/colmath.h"
#include "WWMath/lineseg.h"
#include "WWMath/quat.h"

#include <chrono>
#include <set>

namespace {

const Real GRAVITY = 80.0f;					// units a game second squared, the look test's: a 15 unit soldier is 1.8 m
const Real HOLE_SCALE = 0.4f;				// of a blast's radius, as the piece damage reach had it
const Real MIN_HOLE = 3.0f;					// a direct hit, or a small blast
const Real MAX_HOLE = 12.0f;
const Real DAMAGE_SHARE = 0.9f;			// of the structure's volume a hit may have taken by the share of health it has lost
const Real STEP = 1.0f / 60.0f;			// game seconds a physics step
const Int MAX_STEPS = 120;					// a picture's worth at most
const Real DEBRIS_LIES = 6.0f;			// game seconds a knocked out fragment lies before it goes into the ground
const Real DEBRIS_SINKS = 1.5f;
const Real FALL_SECONDS = 8.0f;			// a plain collapse is over by then, settled or not; a baked one that long past its track
const Real COLLAPSE_DELAY = 0.5f;		// game seconds the structure stands after the death, so the death flash's glare has passed
const Real PLAIN_FALL_DELAY = 0.1f;	// a plain fall's: at 0.5 the GLA Command Center read late, the object already gone
const Real PLAIN_FALL_SCATTER = 1.5f;	// units a game second at most a plain fall's piece goes sideways at random
const Real LEVEL_REACH = 12.0f;				// units from under where it stood a plain fall's piece may land at least
const Real LEVEL_REACH_PER_HEIGHT = 1.0f;	// and further by this of its height: a tower's top lands across the yard
const Real LEVEL_REACH_MAX = 60.0f;
const Real LEVEL_DISTANCE_COST = 0.04f;	// units of rubble height a unit further is worth when a piece picks where it lands
// of a landed piece's volume the rubble under the next one rises by: the cut fills the building solid
// where it had rooms. At a half the Command Center's pieces lie 95% under 19.5 (its main walls stand 29)
const Real PILE_SHARE = 0.5f;
const Real FOOTPRINT_INSET = 4.0f;		// a plain fall's pieces land this far inside the model's box
const Real PLAIN_FALL_DROP = 4.0f;		// and at most downward, so it is moving at the first frame
const Real SINKER_LIES = 0.3f;				// game seconds a FRAGMENT_SINKS piece lies once down before it goes into the ground
const Real REPAIR_MARGIN = 0.05f;			// of health over its level when a fragment went before it comes back
const Real REPAIR_WHOLE = 0.001f;			// of health lost at most: full health, every fragment back
const Int REPAIR_PUFFS = 6;						// dust puffs at most for the fragments one repair step brings back
const Real DROP_GAP = 1.5f;					// a piece of the ruin with more air than this under its box falls the rest of the way
const Real SUPPORT_INSET = 0.5f;			// how far two boxes have to overlap across before one holds the other up
const Real NO_REST_Z = -1e30f;
const Real TRACK_HANDOFF_SPEED = 3.0f;	// units a game second: a piece faster than this at its bake's last key carries on falling
const Real SLIDE_STOP = 1.5f;					// a piece on the ground slower than this sideways stops
const Real SLIDE_FRICTION = 4.0f;			// of its sideways speed lost a game second on the ground
const Real LONG_AGO = 1000.0f;				// game seconds: a death this far back has long finished falling
const Real ORPHAN_RUIN_LIES = 12.0f;	// game seconds the ruin of a structure whose object went at its death lies
const Real ORPHAN_RUIN_SINKS = 4.0f;	// and then sinks out of sight
const Real ORPHAN_RUIN_BURNS = 3.5f;	// or, where the frame can draw it, burns away where it lies (DRAW_EFFECT_DISSOLVE)
const Real DEBRIS_BURNS = 2.5f;				// game seconds a lain-out piece takes to burn away, where it does not sink
const Real GROUND_FOLLOW_HEIGHT = 20.0f;	// a baked fragment this far down to the model's foot lies on the ground under it
const Real BOUNDS_MARGIN = 150.0f;		// how far past the model debris and the fall may reach, for the culling box (the tower's diagonal falls throw 146)
// A blast this wide or wider (a nuke's, a superweapon's) throws what it breaks away from its own
// middle, by how near the middle it stood, and what it kills comes apart in the air, not in place.
// Over the widest unit weapons, the jet crash's 70, and under the superweapons: the Neutron
// Missile's 210
const Real BLAST_THROW_RADIUS = 85.0f;
const Real BLAST_SAME_CENTER = 10.0f;	// units: a hit this near the fresh blast's middle is that blast again
const Int BLOWN_WAY = -2;							// the way a save keeps for a structure a blast threw apart
const Real BLAST_SPEED_CORE = 110.0f;	// units a game second a piece goes off at, at the blast's middle
const Real BLAST_SPEED_EDGE = 25.0f;	// and at its edge, by the root of the share of the radius in from it: linear,
																			// a Barracks 186 out of 210 threw its pieces 60 units, under the smoke
const Real BLAST_HOLE = 40.0f;				// a big blast breaks this wide on a survivor's facing side; the 12 of a shell took one piece of a War Factory at 17% health
const Real BLAST_LIFT_MIN = 0.25f;		// of that speed upward
const Real BLAST_LIFT_MAX = 0.7f;
const Real BLAST_SPIN_CORE = 12.0f;		// radians a game second more at the middle than at the edge
const Real BLAST_FRESH = 1.0f;				// game seconds a blast still throws what a death brings down
const Real BLAST_DEBRIS_LIES = 12.0f;	// game seconds a thrown piece lies before it goes into the ground
const Real BLAST_BOUNDS_MARGIN = 500.0f;	// the culling box once blasted: the fastest pieces roll to a stop 450 out
const Real BLAST_BOUNDS_RISE = 80.0f;		// and over the top: the steepest go 60 up
const Real INWARD_SECONDS = 0.65f;		// game seconds a skin's fall into itself takes before it throws the pieces out
const Real ASH_SECONDS = 5.0f;				// game seconds a skin's statue of ash stands and blows away in
const Real DUST_VOLUME = 6.0f;			// a fragment at least this big raises dust where it comes down
const Int MAX_DUST = 24;						// puffs a structure, over its life
const char *const DUST_SYSTEM = "TreeBounceDust";
const Int PILE_CELLS = 64;					// the rubble heights a plain collapse lands on, round the structure
const Real PILE_CELL = 4.0f;
const Real VOLUME_UNDER_GROUND = 2.0f;	// a stencil volume ends this far under the map's lowest ground, so no end is in view
const Real VOLUME_REACH = 3000.0f;		// and never reaches further than this, however low the sun
const Real VOLUME_LOWEST_SUN = 0.05f;	// a sun lower than this (the light's way, straight down 1) takes VOLUME_REACH
const Int VOLUME_EDGES_A_DRAW = 16384;	// the shadow pass's streaming buffers: 65536 corners, 98304 indices
const Real VOLUME_MOVING_STEP = 1.0f / 20.0f;	// game seconds between two builds of what moves: a logic frame at 1.5x

// matrix3d.h keeps its operators behind ALLOW_TEMPORARIES
Vector3 operator*( const Matrix3D &matrix, const Vector3 &point )
{
	Vector3 result;
	Matrix3D::Transform_Vector( matrix, point, &result );
	return result;
}

Matrix3D operator*( const Matrix3D &left, const Matrix3D &right )
{
	Matrix3D result;
	Matrix3D::Multiply( left, right, &result );
	return result;
}

/// One static vertex buffer's worth of fragments: at most 65535 vertices and 65535 indices.
struct Chunk
{
	DX8VertexBufferClass *vertices;
	DX8IndexBufferClass *all;				///< every fragment's triangles, by fragment, each by material
	std::vector<unsigned short> indices;	///< the same, for building the standing index buffers
	unsigned vertexCount;
};

/// A run of one fragment's triangles of one material, in its chunk's indices.
struct Range
{
	unsigned short material;
	unsigned start, count;
};

/** One edge of a fragment for its stencil volume: its ends as the left triangle winds them (fragment
	vertices, welded by position) and the triangle on each side, right -1 on an open edge. */
struct VolumeEdge
{
	unsigned short a, b;
	Int left, right;
};

/// One model's fragments, from a fracture file or cut from the model itself, shared by every structure drawn from it.
struct Shared
{
	AsciiString name;
	Real scale;																			///< the template's Scale, which the asset manager builds into the model
	Bool ok;
	std::vector<AsciiString> gunBones;							///< cut here: the bones the model's draw turns a turret by
	Fracture::Asset asset;
	std::vector<Fracture::Collapse> collapses;		///< the ways down it was baked with, none for a plain fall
	std::vector<Chunk> chunks;
	std::vector<unsigned> chunkOf, baseVertex;			///< per fragment: its chunk and its first vertex there
	std::vector< std::vector<Range> > ranges;				///< per fragment
	std::vector<unsigned short> slotOf;							///< per fragment: the bone it rides on
	std::vector<AsciiString> boneNames;							///< per slot
	std::vector<Matrix3D> boneInverse;							///< per slot: the bone's built pose, inverted
	std::vector<TextureClass *> textures, damaged;	///< per material; damaged is the D sheet the damaged models wear
	std::vector<ShaderClass> shaders;
	std::vector<Fracture::MeshLook> cutLook;				///< the cut model's meshes and their textures, sub-object order
	std::vector<Int> lookMesh, lookSlot;						///< per material: where its texture sits in cutLook, -1 nowhere (an inner face)
	VertexMaterialClass *material;
	Int users;																			///< structures drawn from it now, and one more while pinned
	Bool pinned;																		///< held for the match by the load's preload (W3DFractureDraw::preloadAssets)
	std::vector<VolumeEdge> edges;									///< the stencil volumes', made at the first need
	std::vector<unsigned> firstEdge;								///< per fragment and one past the last
	std::vector<Vector3> faceNormal;								///< per triangle, model space, as W3DShadowGeometry crosses them
};

/** The edges the stencil volumes' silhouettes are found on, every fragment's once.  A fragment's
	vertices are split where its normals or its UVs are, so they are welded by position first; an edge
	two triangles share the opposite way round joins them, any other edge is open. */
void makeVolumeEdges( Shared &s )
{
	if( !s.firstEdge.empty() )
		return;
	const Fracture::Asset &a = s.asset;
	s.faceNormal.resize( a.triangles.size() );
	struct Side { unsigned lo, hi; Int triangle; unsigned short a, b; };
	std::vector<unsigned short> weld;
	std::vector<unsigned> order;
	std::vector<Side> sides;
	for( size_t i = 0; i < a.fragments.size(); ++i )
	{
		s.firstEdge.push_back( (unsigned)s.edges.size() );
		const Fracture::Fragment &f = a.fragments[i];
		const Fracture::Vertex *v = &a.vertices[f.firstVertex];
		order.resize( f.vertices );
		for( unsigned k = 0; k < f.vertices; ++k )
			order[k] = k;
		struct ByPosition
		{
			const Fracture::Vertex *v;
			bool operator()( unsigned l, unsigned r ) const
			{
				for( Int c = 0; c < 3; ++c )
					if( v[l].pos[c] != v[r].pos[c] )
						return v[l].pos[c] < v[r].pos[c];
				return l < r;
			}
		};
		const ByPosition byPosition = { v };
		std::sort( order.begin(), order.end(), byPosition );
		weld.resize( f.vertices );
		for( unsigned k = 0; k < f.vertices; ++k )
			weld[order[k]] = ( k > 0 && memcmp( v[order[k]].pos, v[order[k - 1]].pos, sizeof( v[0].pos ) ) == 0 )
				? weld[order[k - 1]] : (unsigned short)order[k];
		sides.clear();
		for( unsigned t = 0; t < f.triangles; ++t )
		{
			const Fracture::Triangle &tri = a.triangles[f.firstTriangle + t];
			s.faceNormal[f.firstTriangle + t].Set( 0.0f, 0.0f, 0.0f );
			// alpha tested (railings, nets): no slab of shadow, as initFromHLOD leaves a translucent mesh
			// out; the triangles beside it see an open edge.  MATERIAL_DECAL is opaque, only two-sided
			// (shaderFor), and casts as the opaque two-sided meshes initFromHLOD keeps
			if( tri.material < a.materials.size() && ( a.materials[tri.material].flags & Fracture::MATERIAL_ALPHA_TEST ) )
				continue;
			const Vector3 p0( v[tri.index[0]].pos[0], v[tri.index[0]].pos[1], v[tri.index[0]].pos[2] );
			const Vector3 p1( v[tri.index[1]].pos[0], v[tri.index[1]].pos[1], v[tri.index[1]].pos[2] );
			const Vector3 p2( v[tri.index[2]].pos[0], v[tri.index[2]].pos[1], v[tri.index[2]].pos[2] );
			Vector3 n;
			Vector3::Cross_Product( p1 - p0, p2 - p0, &n );
			if( n.Length2() > 0.0f )
				n.Normalize();
			s.faceNormal[f.firstTriangle + t] = n;
			for( Int k = 0; k < 3; ++k )
			{
				const unsigned short from = weld[tri.index[k]], to = weld[tri.index[( k + 1 ) % 3]];
				if( from == to )
					continue;
				const Side side = { std::min( from, to ), std::max( from, to ), (Int)( f.firstTriangle + t ), from, to };
				sides.push_back( side );
			}
		}
		struct ByEdge
		{
			bool operator()( const Side &l, const Side &r ) const { return l.lo != r.lo ? l.lo < r.lo : l.hi != r.hi ? l.hi < r.hi : l.triangle < r.triangle; }
		};
		std::sort( sides.begin(), sides.end(), ByEdge() );
		for( size_t k = 0; k < sides.size(); )
		{
			size_t end = k + 1;
			while( end < sides.size() && sides[end].lo == sides[k].lo && sides[end].hi == sides[k].hi )
				++end;
			if( end - k == 2 && sides[k].a == sides[k + 1].b )
			{
				const VolumeEdge e = { sides[k].a, sides[k].b, sides[k].triangle, sides[k + 1].triangle };
				s.edges.push_back( e );
			}
			else
			{
				for( size_t o = k; o < end; ++o )
				{
					const VolumeEdge e = { sides[o].a, sides[o].b, sides[o].triangle, -1 };
					s.edges.push_back( e );
				}
			}
			k = end;
		}
	}
	s.firstEdge.push_back( (unsigned)s.edges.size() );
	DEBUG_LOG( ( "FRACTURE VOLUME EDGES %s: %d edges over %d fragments\n", s.name.str(), (Int)s.edges.size(), (Int)a.fragments.size() ) );
}

std::vector<Shared *> s_shared;
Bool s_preloadWalked = FALSE;		///< this load's preload walked the templates; the next drawn frame clears it

/// The FRACTURE COST line's counter: CPU time in the steps, the draws and the shadow casts.
const UnsignedInt COST_REPORT_MS = 1000;
double s_costUs = 0.0;
UnsignedInt s_costReportStart = 0;
Int s_volumeEdges = 0;								///< silhouette edges the stencil volumes built pictures held, since the last line

struct CostTimer
{
	std::chrono::steady_clock::time_point started;
	CostTimer() : started( std::chrono::steady_clock::now() ) { }
	~CostTimer() { s_costUs += std::chrono::duration<double, std::micro>( std::chrono::steady_clock::now() - started ).count(); }
};

/// Every buffer and texture of the files no structure draws from any more.
void freeUnusedShared( void )
{
	size_t kept = 0;
	for( size_t i = 0; i < s_shared.size(); ++i )
	{
		Shared *s = s_shared[i];
		if( !s->ok || s->users > 0 )
		{
			s_shared[kept++] = s;
			continue;
		}
		for( size_t c = 0; c < s->chunks.size(); ++c )
		{
			REF_PTR_RELEASE( s->chunks[c].vertices );
			REF_PTR_RELEASE( s->chunks[c].all );
		}
		for( size_t m = 0; m < s->textures.size(); ++m )
		{
			REF_PTR_RELEASE( s->textures[m] );
			REF_PTR_RELEASE( s->damaged[m] );
		}
		REF_PTR_RELEASE( s->material );
		delete s;
	}
	s_shared.resize( kept );
}

/// Art/W3D/<name><extension> whole, from a loose file or an archive.
Bool readFile( const AsciiString &name, const char *extension, std::vector<unsigned char> &out )
{
	AsciiString path;
	path.format( "Art/W3D/%s%s", name.str(), extension );
	File *file = TheFileSystem->openFile( path.str(), File::READ | File::BINARY );
	if( file == NULL )
		return FALSE;
	const Int size = file->size();
	char *data = file->readEntireAndClose();
	if( data == NULL || size <= 0 )
	{
		delete [] data;
		return FALSE;
	}
	out.assign( (unsigned char *)data, (unsigned char *)data + size );
	delete [] data;
	return TRUE;
}

/// The names of a W3D file's meshes in file order, container.mesh: what a fragment's part counts.
void meshNames( const std::vector<unsigned char> &w3d, std::vector<AsciiString> &out )
{
	size_t at = 0;
	while( at + 8 <= w3d.size() )
	{
		unsigned type, size;
		memcpy( &type, &w3d[at], 4 );
		memcpy( &size, &w3d[at + 4], 4 );
		size &= 0x7FFFFFFF;
		const size_t body = at + 8, end = body + size;
		if( end > w3d.size() )
			break;
		if( type == W3D_CHUNK_MESH )
		{
			for( size_t sub = body; sub + 8 <= end; )
			{
				unsigned subType, subSize;
				memcpy( &subType, &w3d[sub], 4 );
				memcpy( &subSize, &w3d[sub + 4], 4 );
				subSize &= 0x7FFFFFFF;
				if( subType == W3D_CHUNK_MESH_HEADER3 && sub + 8 + sizeof( W3dMeshHeader3Struct ) <= end )
				{
					W3dMeshHeader3Struct header;
					memcpy( &header, &w3d[sub + 8], sizeof( header ) );
					char mesh[W3D_NAME_LEN + 1], container[W3D_NAME_LEN + 1];
					memcpy( mesh, header.MeshName, W3D_NAME_LEN );
					memcpy( container, header.ContainerName, W3D_NAME_LEN );
					mesh[W3D_NAME_LEN] = container[W3D_NAME_LEN] = 0;
					AsciiString full;
					full.format( "%s.%s", container, mesh );
					out.push_back( full );
					break;
				}
				sub += 8 + subSize;
			}
		}
		at = end;
	}
}

ShaderClass shaderFor( const Fracture::Material &m, Bool textured )
{
	W3dShaderStruct w3d;
	memset( &w3d, 0, sizeof( w3d ) );
	w3d.DepthCompare = W3DSHADER_DEPTHCOMPARE_PASS_LEQUAL;		// as LWTOWER.W3D and LWFORT.W3D have it
	w3d.DepthMask = W3DSHADER_DEPTHMASK_WRITE_ENABLE;
	w3d.DestBlend = W3DSHADER_DESTBLENDFUNC_ZERO;
	w3d.PriGradient = W3DSHADER_PRIGRADIENT_MODULATE;
	w3d.SrcBlend = W3DSHADER_SRCBLENDFUNC_ONE;
	w3d.Texturing = textured ? W3DSHADER_TEXTURING_ENABLE : W3DSHADER_TEXTURING_DISABLE;
	w3d.AlphaTest = ( m.flags & Fracture::MATERIAL_ALPHA_TEST ) ? W3DSHADER_ALPHATEST_ENABLE : W3DSHADER_ALPHATEST_DISABLE;
	ShaderClass shader;
	W3dUtilityClass::Convert_Shader( w3d, &shader );
	shader.Enable_Fog( "W3DFractureDraw" );		// as the mesh loader does every shader
	shader.Set_Cull_Mode( ( m.flags & Fracture::MATERIAL_DECAL ) ? ShaderClass::CULL_MODE_DISABLE : ShaderClass::CULL_MODE_ENABLE );
	return shader;
}

/** The damaged models' sheet for a texture when there is one: retail's ABBtCmdHQ.tga to ABBtCmdHQ_D.tga,
	or the lane art's LWFort_Stone.tga to LWFort_StoneD.tga.  Only for a material the live model's own
	look does not reach (takeLook). */
TextureClass *damagedTexture( const char *name )
{
	std::string names[2];
	if( !Fracture::damagedNames( name, names ) )
		return NULL;
	for( Int k = 0; k < 2; ++k )
	{
		// the asset manager serves a .tga name from a .dds beside it
		const size_t dot = names[k].rfind( '.' );
		const std::string dds = names[k].substr( 0, dot ) + ".dds";
		AsciiString path, ddsPath;
		path.format( "Art/Textures/%s", names[k].c_str() );
		ddsPath.format( "Art/Textures/%s", dds.c_str() );
		if( TheFileSystem->doesFileExist( path.str() ) || TheFileSystem->doesFileExist( ddsPath.str() ) )
			return WW3DAssetManager::Get_Instance()->Get_Texture( names[k].c_str() );
	}
	return NULL;
}

/** A model's meshes as the fragments' look follows them, in sub-object order (every level of an HLOD),
	and in textures, when asked, each texture they wear, peeked: good while the model lives.  A file of
	one mesh and no hierarchy loads as that mesh. */
void modelLook( RenderObjClass *model, std::vector<Fracture::MeshLook> &out, std::vector< std::vector<TextureClass *> > *textures )
{
	out.clear();
	if( textures )
		textures->clear();
	const Bool isMesh = model && model->Class_ID() == RenderObjClass::CLASSID_MESH;
	const Int meshes = isMesh ? 1 : model ? model->Get_Num_Sub_Objects() : 0;
	for( Int i = 0; i < meshes; ++i )
	{
		RenderObjClass *sub = isMesh ? model : model->Get_Sub_Object( i );
		if( isMesh )
			sub->Add_Ref();
		out.push_back( Fracture::MeshLook() );
		if( textures )
			textures->push_back( std::vector<TextureClass *>() );
		if( sub == NULL )
			continue;
		out.back().mesh = Fracture::meshKey( sub->Get_Name() );
		MaterialInfoClass *info = sub->Get_Material_Info();
		for( Int k = 0; info && k < info->Texture_Count(); ++k )
		{
			TextureClass *texture = info->Peek_Texture( k );
			out.back().textures.push_back( Fracture::textureKey( texture ? texture->Get_Texture_Name().Peek_Buffer() : "" ) );
			if( textures )
				textures->back().push_back( texture );
		}
		REF_PTR_RELEASE( info );
		REF_PTR_RELEASE( sub );
	}
}

/** The set cut beforehand from the model the file system serves, empty when there is none.  A Reforged
	batch's rebuilt model (Detailed Models on) has its own, <name>_Detailed.lwfrag, so its first hit does
	not swap it for retail's pieces.  A mod's file under a retail name is another building. */
AsciiString fractureFile( const AsciiString &name )
{
	AsciiString model, file, path;
	model.format( "Art\\W3D\\%s.w3d", name.str() );
	Bool isInModArchive = FALSE;
	if( TheFileSystem->modLooseFile( model, &isInModArchive ).isNotEmpty() || isInModArchive )
		return AsciiString::TheEmptyString;
	const Bool rebuilt = TheArchiveFileSystem != NULL
		&& TheArchiveFileSystem->getArchiveFilenameForFile( model ) != TheArchiveFileSystem->getRetailArchiveFilenameForFile( model );
	file.format( rebuilt ? "%s_Detailed" : "%s", name.str() );
	path.format( "Art/W3D/%s.lwfrag", file.str() );
	return TheFileSystem->doesFileExist( path.str() ) ? file : AsciiString::TheEmptyString;
}

/// Reads that set, and the meshes its fragments' parts count.
Bool readSet( Shared &s, std::vector<AsciiString> &parts )
{
	std::vector<unsigned char> bytes;
	const AsciiString file = fractureFile( s.name );
	if( file.isEmpty() || !readFile( file, ".lwfrag", bytes ) || !Fracture::parse( &bytes[0], bytes.size(), s.asset ) )
		return FALSE;
	if( readFile( file, ".lwcollapse", bytes ) && !Fracture::parseCollapses( &bytes[0], bytes.size(), s.asset.fragments.size(), s.collapses ) )
		DEBUG_LOG( ( "FRACTURE: Art/W3D/%s.lwcollapse does not fit its .lwfrag, a plain fall instead\n", file.str() ) );
	if( readFile( s.name, ".w3d", bytes ) )
		meshNames( bytes, parts );
	return TRUE;
}

/** The draw a building is shown by and the state it stands whole in on this map, both NULL for a
	template that draws no model: the first draw that has one, the scaffold and the flags come after it. */
struct Standing
{
	const W3DModelDrawModuleData *draw;
	const ModelConditionInfo *state;
};

Standing standingOf( const ThingTemplate *tmplate )
{
	ModelConditionFlags conditions;
	conditions.set( MODELCONDITION_SNOW, TheGlobalData->m_weather == WEATHER_SNOWY );
	conditions.set( MODELCONDITION_NIGHT, DayNight_mapNightCondition() );
	const ModuleInfo &info = tmplate->getDrawModuleInfo();
	Standing out = { NULL, NULL };
	for( Int i = 0; i < info.getCount() && out.draw == NULL; ++i )
	{
		const W3DModelDrawModuleData *draw = info.getNthData( i ) ? info.getNthData( i )->getAsW3DModelDrawModuleData() : NULL;
		const ModelConditionInfo *state = draw ? draw->findBestInfo( conditions ) : NULL;
		if( state == NULL || state->m_modelName.isEmpty() )
			continue;
		out.draw = draw;
		out.state = state;
	}
	return out;
}

/// Whether any state of any of a template's draws is this model.
Bool drawsModel( const ThingTemplate *tmplate, const AsciiString &name )
{
	const ModuleInfo &info = tmplate->getDrawModuleInfo();
	for( Int i = 0; i < info.getCount(); ++i )
	{
		const W3DModelDrawModuleData *draw = info.getNthData( i ) ? info.getNthData( i )->getAsW3DModelDrawModuleData() : NULL;
		for( size_t k = 0; draw && k < draw->m_conditionStates.size(); ++k )
			if( draw->m_conditionStates[k].m_modelName.compareNoCase( name ) == 0 )
				return TRUE;
	}
	return FALSE;
}

/** Which bones move while the building stands: the ones code turns, the ones any of its draw's
	animations has a track for, and what hangs on either.  The root never counts. */
std::vector<unsigned char> movingBones( RenderObjClass *model, const Standing &standing, const std::vector<AsciiString> &turrets )
{
	const HTreeClass *tree = model->Get_HTree();
	std::vector<unsigned char> moves( std::max( model->Get_Num_Bones(), 1 ), 0 );
	if( tree == NULL )
		return moves;
	for( size_t b = 1; b < moves.size(); ++b )
	{
		const char *name = model->Get_Bone_Name( (Int)b );
		moves[b] = Fracture::boneMovesByCode( name );
		for( size_t t = 0; t < turrets.size(); ++t )
			if( turrets[t].compareNoCase( name ) == 0 )
				moves[b] = 1;
	}
	for( size_t k = 0; standing.draw && k < standing.draw->m_conditionStates.size(); ++k )
	{
		const W3DAnimationVector &animations = standing.draw->m_conditionStates[k].m_animations;
		for( size_t n = 0; n < animations.size(); ++n )
		{
			HAnimClass *animation = animations[n].getAnimHandle();
			const Bool isOurs = animation && strcasecmp( animation->Get_HName(), tree->Get_Name() ) == 0;
			for( Int b = 1; isOurs && b < animation->Get_Num_Pivots() && b < (Int)moves.size(); ++b )
				if( animation->Is_Node_Motion_Present( b ) )
					moves[b] = 1;
			REF_PTR_RELEASE( animation );
		}
	}
	for( size_t b = 1; b < moves.size(); ++b )		// a pivot comes after its parent in the file
		if( tree->Get_Parent_Index( (Int)b ) > 0 && moves[tree->Get_Parent_Index( (Int)b )] )
			moves[b] = 1;
	return moves;
}

/** Which of a triangle's passes shows the building.  A house with glass is drawn twice, the sky its windows
	mirror and then its own sheet blended over that: a piece wears the sheet.  Any other later pass, a night
	model's lit windows, only adds to the first. */
Int coveringPass( const MeshModelClass *geometry, Int triangle )
{
	for( Int pass = geometry->Get_Pass_Count() - 1; pass > 0; --pass )
		if( geometry->Get_Shader( triangle, pass ).Get_Dst_Blend_Func() == ShaderClass::DSTBLEND_ONE_MINUS_SRC_ALPHA )
			return pass;
	return 0;
}

/** One mesh's triangles where they stand built, each with its sheet and whether that is drawn cut out.
	A card that turns to the camera and a glow added to the picture have no piece to give. */
void addMesh( MeshClass *mesh, Fracture::CutModel &cut )
{
	const char *const UNTEXTURED = "LWFrag_InnerSteel.tga", *const UNTEXTURED_HOUSE = "Housecolor2.tga";
	MeshModelClass *geometry = mesh->Peek_Model();
	if( geometry->Get_Flag( MeshGeometryClass::ALIGNED ) || geometry->Get_Flag( MeshGeometryClass::ORIENTED ) || geometry->Get_Vertex_Count() == 0 )
		return;
	const Matrix3D built = mesh->Get_Transform();		// asked for a skin too: it brings the bones up to date
	std::vector<Vector3> positions( geometry->Get_Vertex_Count() ), normals( geometry->Get_Vertex_Count() );
	if( geometry->Get_Flag( MeshGeometryClass::SKIN ) )
		mesh->Get_Deformed_Vertices( &positions[0], &normals[0] );
	else
	{
		const Vector3 *position = geometry->Get_Vertex_Array(), *normal = geometry->Get_Vertex_Normal_Array();
		for( size_t v = 0; v < positions.size(); ++v )
		{
			positions[v] = built * position[v];
			normals[v] = built.Rotate_Vector( normal[v] );
		}
	}
	const Bool isHouse = Fracture::meshKey( mesh->Get_Name() ).compare( 0, 10, "housecolor" ) == 0;
	const TriIndex *corners = geometry->Get_Polygon_Array();
	std::vector<Fracture::CutTriangle> &triangles = cut.meshes.back().triangles;
	TextureClass *lastTexture = NULL;
	Int lastFlags = -1;
	unsigned short material = 0;
	for( Int p = 0; p < geometry->Get_Polygon_Count(); ++p )
	{
		const ShaderClass shader = geometry->Get_Shader( p );
		if( shader.Get_Dst_Blend_Func() == ShaderClass::DSTBLEND_ONE )
			continue;
		// a general's emblem has its shape in the second stage's alpha: the first alone is a black square
		const Int pass = coveringPass( geometry, p );
		const Bool isShapedByDetail = geometry->Get_Shader( p, pass ).Get_Post_Detail_Alpha_Func() != ShaderClass::DETAILALPHA_DISABLE;
		const Int stage = geometry->Peek_Texture( p, pass, 1 ) != NULL && isShapedByDetail ? 1 : 0;
		TextureClass *texture = geometry->Peek_Texture( p, pass, stage );
		Int flags = isHouse ? Fracture::MATERIAL_HOUSE : 0;
		if( shader.Get_Alpha_Test() != ShaderClass::ALPHATEST_DISABLE || shader.Get_Depth_Mask() == ShaderClass::DEPTH_WRITE_DISABLE )
			flags |= Fracture::MATERIAL_ALPHA_TEST | Fracture::MATERIAL_DECAL;
		if( shader.Get_Cull_Mode() == ShaderClass::CULL_MODE_DISABLE )
			flags |= Fracture::MATERIAL_DECAL;
		if( texture != lastTexture || flags != lastFlags )
		{
			const std::string sheet = texture ? texture->Get_Texture_Name().Peek_Buffer() : isHouse ? UNTEXTURED_HOUSE : UNTEXTURED;
			for( material = 0; material < cut.materials.size(); ++material )
				if( cut.materials[material].texture == sheet && cut.materials[material].flags == flags )
					break;
			if( material == cut.materials.size() )
			{
				const Fracture::Material added = { sheet, (unsigned char)flags, 0 };
				cut.materials.push_back( added );
			}
			lastTexture = texture;
			lastFlags = flags;
		}
		const Vector2 *own = geometry->Get_UV_Array( pass, stage );
		const Vector2 *uvs = own ? own : geometry->Get_UV_Array_By_Index( 0 );		// as Configure_Material draws a stage with none
		Fracture::CutTriangle triangle;
		triangle.material = material;
		for( Int k = 0; k < 3; ++k )
		{
			const Int v = corners[p][k];
			Fracture::CutCorner &corner = triangle.corners[k];
			for( Int axis = 0; axis < 3; ++axis )
			{
				corner.pos[axis] = positions[v][axis];
				corner.normal[axis] = normals[v][axis];
			}
			corner.uv[0] = uvs ? uvs[v].X : 0.0f;
			corner.uv[1] = uvs ? 1.0f - uvs[v].Y : 0.0f;		// the loader flipped it
		}
		triangles.push_back( triangle );
	}
}

/// The sheet a building's broken faces wear, by what its name says it was built of: retail's prefixes, then concrete.
void pickInnerSheet( const AsciiString &name, Fracture::CutModel &cut )
{
	enum { STONE = 1, CONCRETE = 2, WOOD = 4 };
	static const struct { const char *prefix, *texture; unsigned char cls; } SHEETS[] =
	{
		{ "UB", "LWFrag_InnerAdobe.tga", STONE }, { "CBMog", "LWFrag_InnerAdobe.tga", STONE },
		{ "CBTown", "LWFrag_InnerConcrete.tga", CONCRETE }, { "CBT", "LWFrag_InnerAdobe.tga", STONE },
		{ "CBGras", "LWFrag_InnerWood.tga", WOOD }, { "CBNShack", "LWFrag_InnerWood.tga", WOOD },
		{ "CBNBarn", "LWFrag_InnerWood.tga", WOOD }, { "CBNRiver", "LWFrag_InnerWood.tga", WOOD },
		{ "CBNBoat", "LWFrag_InnerWood.tga", WOOD }, { "CBNFarm", "LWFrag_InnerWood.tga", WOOD },
		{ "CBBrnShed", "LWFrag_InnerWood.tga", WOOD }, { "CBChalet", "LWFrag_InnerWood.tga", WOOD },
		{ "PMOut", "LWFrag_InnerWood.tga", WOOD }, { "", "LWFrag_InnerConcrete.tga", CONCRETE }
	};
	const char *const modMark = strrchr( name.str(), '~' );		// a mod's own model is "m1~<name>"
	const char *const plain = modMark ? modMark + 1 : name.str();
	size_t pick = 0;
	while( strncasecmp( plain, SHEETS[pick].prefix, strlen( SHEETS[pick].prefix ) ) != 0 )
		++pick;
	cut.innerTexture = SHEETS[pick].texture;
	cut.innerClass = SHEETS[pick].cls;
}

/// A set on its way in: its model, and what to cut where no set was cut beforehand.
struct Loading
{
	Shared *set;
	RenderObjClass *model;
	std::vector<AsciiString> parts;			///< the meshes its fragments' parts count, empty for one that stays with the root
	Bool isReady;												///< the fragments are in the set
	Bool isCutHere;
	Fracture::CutModel cut;
	double cutMs;
};

/** What to cut of the building's own model, one that no set was cut from: a civilian one, a mod's.  The
	finest level's meshes as they stand; what the state hides is not there to break.  Only a mesh that
	moves names its part, so the fragments of the rest all ride the root and draw together. */
void gatherModel( Loading &loading, const Standing &standing )
{
	Shared &s = *loading.set;
	RenderObjClass *const model = loading.model;
	for( size_t h = 0; standing.state && h < standing.state->m_hideShowVec.size(); ++h )
		hideShowSubObject( model, standing.state->m_hideShowVec[h].subObjName.str(), standing.state->m_hideShowVec[h].hide );
	for( Int t = 0; standing.state && t < MAX_TURRETS; ++t )
	{
		const NameKeyType keys[2] = { standing.state->m_turrets[t].m_turretAngleNameKey, standing.state->m_turrets[t].m_turretPitchNameKey };
		for( Int k = 0; k < 2; ++k )
			if( keys[k] != NAMEKEY_INVALID )
				s.gunBones.push_back( KEYNAME( keys[k] ) );
	}
	const std::vector<unsigned char> moves = movingBones( model, standing, s.gunBones );
	HLodClass *levels = model->Class_ID() == RenderObjClass::CLASSID_HLOD ? (HLodClass *)model : NULL;
	const Int finest = levels ? levels->Get_Lod_Count() - 1 : 0;
	const Int meshes = levels ? levels->Get_Lod_Model_Count( finest ) : 1;
	Fracture::CutModel &cut = loading.cut;
	pickInnerSheet( s.name, cut );
	for( Int i = 0; i < meshes; ++i )
	{
		RenderObjClass *sub = levels ? levels->Peek_Lod_Model( finest, i ) : model;
		const Int bone = levels ? levels->Get_Lod_Model_Bone( finest, i ) : 0;
		cut.meshes.push_back( Fracture::CutMesh() );
		cut.meshes.back().moves = bone > 0 && bone < (Int)moves.size() && moves[bone];
		loading.parts.push_back( cut.meshes.back().moves ? AsciiString( sub->Get_Name() ) : AsciiString::TheEmptyString );
		if( sub->Class_ID() == RenderObjClass::CLASSID_MESH && !sub->Is_Hidden() )
			addMesh( (MeshClass *)sub, cut );
	}
}

/// The first of a load's three steps: the model, and the set cut beforehand or what to cut.
void beginLoad( Loading &loading, const Standing &standing )
{
	Shared &s = *loading.set;
	loading.model = W3DDisplay::m_assetManager->Create_Render_Obj( s.name.str(), s.scale, 0 );
	loading.isReady = loading.isCutHere = FALSE;
	loading.cutMs = 0.0;
	if( loading.model == NULL )
		return;
	loading.model->Set_Transform( Matrix3D( true ) );
	loading.isReady = s.scale == 1.0f && readSet( s, loading.parts );
	loading.isCutHere = !loading.isReady;
	if( loading.isCutHere )
		gatherModel( loading, standing );
}

/// The second, on any thread: it touches nothing but its own model's triangles and set.
void cutJob( Int index, void *context )
{
	Loading &loading = ( (Loading *)context )[index];
	if( !loading.isCutHere )
		return;
	const std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now();
	loading.isReady = Fracture::cutModel( loading.cut, loading.set->asset );
	loading.cutMs = std::chrono::duration<double, std::milli>( std::chrono::steady_clock::now() - started ).count();
}

/// The third: the buffers, bones and textures of the fragments.  FALSE for a model with nothing to break.
Bool finishLoad( Loading &loading )
{
	Shared &s = *loading.set;
	RenderObjClass *&model = loading.model;
	const std::vector<AsciiString> &parts = loading.parts;
	if( !loading.isReady )
	{
		DEBUG_LOG( ( "FRACTURE: nothing to cut in %s\n", s.name.str() ) );
		REF_PTR_RELEASE( model );
		return FALSE;
	}
	const Fracture::Asset &a = s.asset;

	// the bone each fragment's mesh hangs on, by the cut model's mesh order, and that bone's built pose
	std::vector<Int> slotOfPart( parts.size(), 0 );
	s.boneNames.push_back( AsciiString::TheEmptyString );		// slot 0, the model's own root
	s.boneInverse.push_back( Matrix3D( true ) );
	for( size_t p = 0; p < parts.size(); ++p )
	{
		RenderObjClass *sub = parts[p].isEmpty() ? NULL : model->Get_Sub_Object_By_Name( parts[p].str() );
		if( sub == NULL )
			continue;
		const Int bone = model->Get_Sub_Object_Bone_Index( sub );
		sub->Release_Ref();
		const char *boneName = bone > 0 ? model->Get_Bone_Name( bone ) : NULL;
		if( boneName == NULL )
			continue;
		size_t slot = 0;
		while( slot < s.boneNames.size() && s.boneNames[slot].compareNoCase( boneName ) != 0 )
			++slot;
		if( slot == s.boneNames.size() )
		{
			Matrix3D inverse;
			model->Get_Bone_Transform( bone ).Get_Orthogonal_Inverse( inverse );
			s.boneNames.push_back( AsciiString( boneName ) );
			s.boneInverse.push_back( inverse );
		}
		slotOfPart[p] = (Int)slot;
	}
	modelLook( model, s.cutLook, NULL );
	REF_PTR_RELEASE( model );

	// chunks of whole fragments, the triangles of each by material
	const size_t count = a.fragments.size();
	s.chunkOf.resize( count );
	s.baseVertex.resize( count );
	s.ranges.resize( count );
	s.slotOf.resize( count );
	for( size_t i = 0; i < count; ++i )
	{
		const Fracture::Fragment &f = a.fragments[i];
		s.slotOf[i] = (unsigned short)( f.part < slotOfPart.size() ? slotOfPart[f.part] : 0 );
		if( s.chunks.empty() || s.chunks.back().vertexCount + f.vertices > 65535
			|| s.chunks.back().indices.size() + 3 * f.triangles > 65535 )
		{
			Chunk chunk;
			chunk.vertices = NULL;
			chunk.all = NULL;
			chunk.vertexCount = 0;
			s.chunks.push_back( chunk );
		}
		Chunk &chunk = s.chunks.back();
		s.chunkOf[i] = (unsigned)( s.chunks.size() - 1 );
		s.baseVertex[i] = chunk.vertexCount;
		for( unsigned short m = 0; m < a.materials.size(); ++m )
		{
			Range range = { m, (unsigned)chunk.indices.size(), 0 };
			for( unsigned t = 0; t < f.triangles; ++t )
			{
				const Fracture::Triangle &tri = a.triangles[f.firstTriangle + t];
				if( tri.material != m )
					continue;
				for( int k = 0; k < 3; ++k )
					chunk.indices.push_back( (unsigned short)( chunk.vertexCount + tri.index[k] ) );
				range.count += 3;
			}
			if( range.count )
				s.ranges[i].push_back( range );
		}
		chunk.vertexCount += f.vertices;
	}
	for( size_t c = 0; c < s.chunks.size(); ++c )
	{
		Chunk &chunk = s.chunks[c];
		chunk.vertices = NEW_REF( DX8VertexBufferClass, ( DX8_FVF_XYZNUV1, (unsigned short)chunk.vertexCount ) );
		chunk.all = NEW_REF( DX8IndexBufferClass, ( (unsigned short)chunk.indices.size() ) );
		{
			DX8VertexBufferClass::WriteLockClass lock( chunk.vertices );
			VertexFormatXYZNUV1 *v = (VertexFormatXYZNUV1 *)lock.Get_Vertex_Array();
			for( size_t i = 0; v && i < count; ++i )
			{
				if( s.chunkOf[i] != c )
					continue;
				const Fracture::Fragment &f = a.fragments[i];
				for( unsigned k = 0; k < f.vertices; ++k )
				{
					const Fracture::Vertex &src = a.vertices[f.firstVertex + k];
					VertexFormatXYZNUV1 &dst = v[s.baseVertex[i] + k];
					dst.x = src.pos[0]; dst.y = src.pos[1]; dst.z = src.pos[2];
					dst.nx = src.normal[0]; dst.ny = src.normal[1]; dst.nz = src.normal[2];
					dst.u1 = src.uv[0];
					dst.v1 = 1.0f - src.uv[1];		// stored bottom-up, as the W3D loader flips it
				}
			}
		}
		{
			DX8IndexBufferClass::WriteLockClass lock( chunk.all );
			unsigned short *ib = lock.Get_Index_Array();
			if( ib )
				memcpy( ib, &chunk.indices[0], chunk.indices.size() * sizeof( unsigned short ) );
		}
	}

	for( size_t m = 0; m < a.materials.size(); ++m )
	{
		const char *texture = a.materials[m].texture.c_str();
		s.textures.push_back( WW3DAssetManager::Get_Instance()->Get_Texture( texture ) );
		s.damaged.push_back( ( a.materials[m].flags & Fracture::MATERIAL_INNER ) ? NULL : damagedTexture( texture ) );
		unsigned mesh = 0, slot = 0;
		const Bool worn = !( a.materials[m].flags & Fracture::MATERIAL_INNER )
			&& Fracture::findTexture( s.cutLook, Fracture::textureKey( texture ), mesh, slot );
		// a house material no mesh of the model wears a sheet for is an untextured HOUSECOLOR mesh (the
		// Bunker's plate): the side's colour alone, as the model draws it. The cut's stand-in sheet is
		// grey at its corner and turned the trim dark brown after the first hit
		const Bool textured = worn || !( a.materials[m].flags & Fracture::MATERIAL_HOUSE );
		s.shaders.push_back( shaderFor( a.materials[m], textured ) );
		s.lookMesh.push_back( worn ? (Int)mesh : -1 );
		s.lookSlot.push_back( worn ? (Int)slot : -1 );
	}
	s.material = NEW_REF( VertexMaterialClass, () );		// the art's "default": white ambient and diffuse, lit
	s.material->Set_Lighting( true );
	DEBUG_LOG( ( "FRACTURE: %s %s in %.1f ms, %d fragments of %d triangles in %d chunks, %d bones, collapse baked %d ways (none: a plain fall)\n",
		s.name.str(), loading.isCutHere ? "cut here" : "read", loading.cutMs,
		(Int)count, (Int)a.triangles.size(), (Int)s.chunks.size(), (Int)s.boneNames.size(), (Int)s.collapses.size() ) );
	return TRUE;
}

/// Brings in every set begun, the cutting shared out over the machine's threads.
void finishLoads( std::vector<Loading> &loads )
{
	const size_t CUTS_BETWEEN_PUMPS = 32;		// the load screen is drawn between, a slow machine's cuts take seconds
	for( size_t first = 0; first < loads.size(); first += CUTS_BETWEEN_PUMPS )
	{
		// ponytail: a cut takes a few of its set's vectors and names from the game's allocator, one lock for all
		// threads; its working lists do not (HeapAllocator). Give Asset that allocator if a profile shows the lock
		JobSystem::parallel_for( (Int)std::min( CUTS_BETWEEN_PUMPS, loads.size() - first ), 1, cutJob, &loads[first] );
		LoadScreen::pump();
	}
	for( size_t i = 0; i < loads.size(); ++i )
	{
		loads[i].set->ok = finishLoad( loads[i] );
		LoadScreen::pump();
	}
}

/** The set a template's building breaks by, begun in loads when nothing asked for it before; NULL for a
	template that draws nothing.  The FractureFile its module names, as long as the template draws that
	model: a mod that gave the building a model of its own has it cut from that. */
Shared *findOrBegin( const ThingTemplate *tmplate, const W3DFractureDrawModuleData *data, std::vector<Loading> &loads )
{
	const Standing standing = standingOf( tmplate );
	AsciiString name = data->m_fractureFile;
	if( standing.state && ( name.isEmpty() || !drawsModel( tmplate, name ) ) )
		name = standing.state->m_modelName;
	if( name.isEmpty() )
		return NULL;
	const Real scale = tmplate->getAssetScale();
	// ponytail: two templates on one model share the first one's cut.  Of retail's 47 such models none hides other
	// meshes or turns other bones for its second template; key on those lists too if a mod's does
	for( size_t i = 0; i < s_shared.size(); ++i )
		if( s_shared[i]->scale == scale && s_shared[i]->name.compareNoCase( name ) == 0 )
			return s_shared[i];
	Shared *s = NEW Shared;
	s->name = name;
	s->scale = scale;
	s->ok = FALSE;
	s->material = NULL;
	s->users = 0;
	s->pinned = FALSE;
	s_shared.push_back( s );
	loads.push_back( Loading() );
	loads.back().set = s;
	beginLoad( loads.back(), standing );
	return s;
}

/** The fragments a template's building breaks into, read or cut at the first call; NULL for one that
	cannot break.  A set the load did not pin (a structure off a captured builder of another side, Buildings
	Break turned on in the match) is held from here, or the next hand-back anywhere would free it and every
	early hit read it again. */
Shared *sharedFor( const ThingTemplate *tmplate, const W3DFractureDrawModuleData *data )
{
	std::vector<Loading> loads;
	Shared *s = findOrBegin( tmplate, data, loads );
	finishLoads( loads );
	if( s == NULL || !s->ok )
		return NULL;
	if( !s->pinned )
	{
		s->pinned = TRUE;
		++s->users;
	}
	return s;
}

/// Game seconds, between ticks too: a pause holds everything still.
Real gameSeconds( void )
{
	return ( (Real)TheGameLogic->getFrame() + WWMath::Clamp( GameEngine_logicTickFraction(), 0.0f, 1.0f ) ) / LOGICFRAMES_PER_GAME_SECOND;
}

Vector3 randomAxis( void )
{
	Vector3 axis( GameClientRandomValueReal( -1.0f, 1.0f ), GameClientRandomValueReal( -1.0f, 1.0f ), GameClientRandomValueReal( -1.0f, 1.0f ) );
	if( axis.Length2() < 1e-4f )
		axis.Set( 0.0f, 0.0f, 1.0f );
	axis.Normalize();
	return axis;
}

/** Whether the stencil volumes give this structure a shadow whole: a volume its template asks for, or
	one Shadows For Props hands an immobile thing with none (fillShadowInfoFromTemplate in W3DModelDraw).
	Classic has that option off, and its tower and fortress cast nothing standing or fallen. */
Bool castsVolumeWhole( const Drawable *draw )
{
	const ThingTemplate *tmplate = draw ? draw->getTemplate() : NULL;
	if( tmplate == NULL || !TheGlobalData->m_useShadowVolumes )
		return FALSE;
	if( tmplate->getShadowType() == SHADOW_VOLUME )
		return TRUE;
	return tmplate->getShadowType() == SHADOW_NONE && TheGlobalData->m_shadowsForProps && tmplate->isKindOf( KINDOF_IMMOBILE )
		&& !tmplate->isKindOf( KINDOF_PROJECTILE );
}

/** Placed and not started, going up, left half built or being sold.  The model then is NONE (the draw
	after it shows the scaffold) or clipped by the construction share, and the fragments are the whole
	building: no fragments are made then, and no fall is staged.  A plan waiting for its builder carries
	no construction condition at all (DozerAIUpdate draws it as a translucent silhouette of the finished
	model), so the walk's awaitingBuilder answers for it. */
Bool underConstruction( const Drawable *draw )
{
	const ModelConditionFlags &flags = draw->getModelConditionFlags();
	return flags.test( MODELCONDITION_AWAITING_CONSTRUCTION ) || flags.test( MODELCONDITION_PARTIALLY_CONSTRUCTED )
		|| flags.test( MODELCONDITION_ACTIVELY_BEING_CONSTRUCTED ) || flags.test( MODELCONDITION_SOLD )
		|| draw->getObjectForDraw().awaitingBuilder;
}

/** The W3DModelDraw the fragments stand in for, picked once when they are made and kept for good (a
	door or attack state's other model then stays this draw's): of the draws with a model now, the one
	drawing the cut model itself, else the one sharing the most meshes with it, the first in module
	order of equals; with none sharing a mesh (a general's copy renamed throughout), the first with a
	model.  Module order alone is no rule: ReplaceModule removes and appends, so the Scud Storm's main
	draw comes after the one that draws its missile, and the scaffold's draw comes after the main one. */
W3DModelDraw *pickModelDraw( Drawable *draw, const Shared &s )
{
	std::vector<W3DModelDraw *> draws;
	std::vector<int> shared;
	std::vector<Fracture::MeshLook> look;
	for( DrawModule **dm = draw->getDrawModulesNonDirty(); *dm; ++dm )
	{
		ObjectDrawInterface *di = (*dm)->getObjectDrawInterface();
		if( di == NULL )
			continue;
		W3DModelDraw *modelDraw = (W3DModelDraw *)di;
		RenderObjClass *model = modelDraw->getRenderObject();
		Int score = -1;
		if( model )
		{
			modelLook( model, look, NULL );
			score = (Int)Fracture::sharedMeshes( s.cutLook, look );
			if( model->Get_Name() && Fracture::modelKey( model->Get_Name() ) == Fracture::modelKey( s.name.str() ) )
				score += (Int)s.cutLook.size() + 1;
		}
		draws.push_back( modelDraw );
		shared.push_back( score );
	}
	const int pick = Fracture::pickDraw( shared );
	return pick < 0 ? NULL : draws[pick];
}

}	// namespace

//-------------------------------------------------------------------------------------------------
/** The fragments of one structure in the scene.  It carries the drawable's info, so the scene lights
	it, fogs it and picks it as it does the model it stands in for. */
//-------------------------------------------------------------------------------------------------
class FractureRenderObjClass : public RenderObjClass
{
public:

	FractureRenderObjClass( Shared *shared, Drawable *drawable, W3DModelDraw *modelDraw, const std::vector<AsciiString> &gunBones );
	~FractureRenderObjClass();

	virtual RenderObjClass *Clone( void ) const { return NULL; }		///< never copied: a ghost copies the model
	virtual const char *Get_Name( void ) const { return m_modelName.str(); }		///< the model's it stands or stood for, whose snow and soot it wears (shaderPaint)
	virtual void Render( RenderInfoClass &rinfo );
	virtual bool Cast_Ray( RayCollisionTestClass &raytest );
	virtual void Get_Obj_Space_Bounding_Sphere( SphereClass &sphere ) const;
	virtual void Get_Obj_Space_Bounding_Box( AABoxClass &box ) const;

	void follow( void );										///< the picked W3DModelDraw's model as it stands this frame
	void standDown( void );									///< sold after a hit: the model back, shown and casting, before this goes
	void hit( const Coord3D &pos, Real radius, Bool blast );	///< blast: a big blast's impact (blasted came first)
	void heardFrom( const Coord3D &source ) { m_hasSource = TRUE; m_source.Set( source.x, source.y, source.z ); }	///< who fired the last hit
	void blasted( const Coord3D &center, Real radius );	///< a blast of BLAST_THROW_RADIUS or more reached it, before its hit
	void collapse( Bool over );									///< over: it fell before a load, straight to the ruin
	void tick( void );													///< every frame, seen or not: what moves, the ruin, dust
	void beforeRender( void );									///< outside the draw: the look and the index buffers
	Bool isCollapsing( void ) const { return m_collapsing; }
	/// nothing knocked out, nothing in the air, no dust to raise: it draws exactly what the model does.  The
	/// standing set too: a version 2 save's holes come back with no knocked list
	Bool isWhole( void ) const
	{
		if( m_collapsing || !m_knocked.empty() || !m_moving.empty() || !m_dust.empty() )
			return FALSE;
		for( size_t i = 0; i < m_standing.size(); ++i )
			if( !m_standing[i] )
				return FALSE;
		return TRUE;
	}
	void renderCaster( RenderInfoClass &sunInfo );
	void renderVolumes( Bool build );						///< the stencil volumes; build: what changed since the last picture
	void holdModelVolume( void );								///< the whole model's stencil volume off while the fragments cast theirs
	/// What a save keeps: the fragments standing, or at the death those that stood, and the way it fell.
	const std::vector<unsigned char> &standingSet( void ) const { return m_collapsing ? m_present : m_standing; }
	Int collapseWay( void ) const { return m_collapse || m_way == BLOWN_WAY ? m_way : -1; }
	/// And the knocked out fragments in the order they went, each with the share of health lost then.
	const std::vector<unsigned> &knockedFragments( void ) const { return m_knocked; }
	const std::vector<Real> &knockedAt( void ) const { return m_knockedAt; }
	/// A load's, before anything moves; knocked and knockedAt as saved (empty from a version 2 save).
	void restore( const std::vector<unsigned char> &standing, Int way, const std::vector<unsigned> &knocked,
		const std::vector<Real> &knockedAt );
	/// Health back (a Worker's repair, a heal): the fragments come back, the last knocked out first.
	void repair( void );
	/** Its drawable is going while it falls (DestroyDie, the GLA Command Center): it lets go of it and
		finishes the fall on its own, nothing to pick, then its ruin lies a while and sinks away. */
	void orphan( void );
	Bool orphanTick( void );										///< FALSE once it is gone, or a new game began
	void walkRuin( void );											///< what this player sees of it, and what is on it (KeptWreck.h)
	Bool isRuinLying( void ) const { return !m_wreck.isTaken(); }
	void takeRuin( void ) { m_wreck.clearAway(); }		///< there are too many

private:

	struct Moving
	{
		unsigned fragment;
		Vector3 pos;						///< its centroid, world
		Matrix3x3 rot;					///< its turn, world
		Vector3 velocity, spin;	///< spin: axis times radians a second
		Real start;							///< game seconds it lets go
		Real restedAt;					///< -1 while it moves
		Bool track;							///< follows the baked collapse
		Bool fromHit;						///< knocked out: lies a while and goes
		Bool sinks;							///< FRAGMENT_SINKS in a plain fall: lies SINKER_LIES, as fromHit otherwise
		Bool blown;							///< thrown by a big blast: lies BLAST_DEBRIS_LIES, as fromHit otherwise
		Bool landed;
		Vector3 offset;					///< a gun's turn at the death, folded into the bake; a staged piece's place then, model space
		Matrix3x3 turn;					///< the same; a staged piece's turn then, world
		Bool staged;						///< goes a skin's way (stepStaged) until it lets go
		Real restZ;							///< an aimed plain fall's piece or a ruin piece dropped onto what is under it: its centroid's height there; NO_REST_Z otherwise
	};

	struct Group
	{
		unsigned chunk, slot, start, count;
		unsigned short material;
	};

	void computeSlots( void );
	void takeLook( void );
	void takeGarrison( void );
	void drawGarrison( RenderInfoClass &rinfo );
	Matrix3D fragmentWorld( unsigned fragment ) const { return m_slotWorld[m_shared->slotOf[fragment]]; }
	Matrix3D movingWorld( const Moving &m ) const;
	Bool castRayAt( RayCollisionTestClass &raytest, unsigned fragment, const Matrix3D &world ) const;
	Moving still( unsigned fragment, const Matrix3D &world ) const;		///< a fragment as it is, not moving yet
	void launch( unsigned fragment, const Vector3 &from, Bool blast );
	Bool blastFresh( void ) const;
	void throwFromBlast( Moving &m ) const;
	Int dropUnsupported( Real now, Bool drop );
	void step( Real now );
	void stepTrack( Moving &m, Real now );
	void stepFall( Moving &m, Real dt, Real now );
	void chooseFall( Bool isPlain );
	Bool stage( Moving &m );
	void stepStaged( Moving &m, Real now );
	Bool isAsh( void ) const { return m_fall == TANK_SKIN_FALLS_TO_ASH && !m_ruin; }
	Real ashGone( void ) const { return WWMath::Clamp( ( m_now - m_deathTime ) / ASH_SECONDS, 0.0f, 1.0f ); }
	Real floorAt( const Vector3 &p ) const;
	void pileOn( std::vector<Real> &pile, unsigned fragment, const Vector3 &p, const Matrix3x3 &rot, Bool stands ) const;
	void aimPlainFall( size_t first );
	void rebuild( void );
	void bakeRuin( void );
	void drawGeometry( Bool materials, Bool caster = FALSE );
	Real burnShare( const Moving &m ) const;	///< how far a lain-out piece has burned away, -1 for one still lying or not burning
	void applyMaterial( unsigned short m );
	Bool castsShadow( void );
	void addVolume( std::vector<Vector3> &out, unsigned fragment, const Matrix3D &world, const Vector3 &toward, Real floorZ );

	Shared *m_shared;
	const Fracture::Collapse *m_collapse;		///< the way down it takes, chosen at the death; NULL: a plain fall
	Int m_way;															///< its index, or a load's before the death is replayed; -1 none
	Vector3 m_source;
	Bool m_hasSource;
	Drawable *m_drawable;
	W3DModelDraw *m_modelDraw;						///< the drawable's draw it stands in for (pickModelDraw), NULL once orphaned
	RenderObjClass *m_model;
	AsciiString m_modelName;
	std::vector<TextureClass *> m_look;	///< per material: the texture the live model wears there, NULL for the file's own (takeLook)
	std::vector<Int> m_garrison;					///< the meshes of the live model's finest level that a garrison brought (takeGarrison)
	std::vector<Fracture::Leaning> m_garrisonLeans;	///< and what each leans on
	std::vector<Int> m_modelBones;				///< per slot, in m_model
	std::vector<Matrix3D> m_slotWorld;
	std::vector<unsigned char> m_slotHidden;	///< per slot: the live model hides every mesh on its bone (a muzzle flash between shots)
	Matrix3D m_root;
	std::vector<unsigned char> m_standing, m_kept, m_present;
	std::vector<unsigned> m_knocked;			///< knocked out by hits, in order; a repair takes them back from the end
	std::vector<Real> m_knockedAt;				///< per knocked: the share of health lost when it went
	std::vector<DX8IndexBufferClass *> m_standingIndices;		///< per chunk
	std::vector<DX8VertexBufferClass *> m_ruinVertices;			///< per chunk, once baked
	std::vector<Matrix3D> m_ruinPose;												///< per fragment, once baked: where it lies, model space
	std::vector<Group> m_groups;
	std::vector<Moving> m_moving;
	std::vector<Vector3> m_dust;
	std::vector<Real> m_pile;
	Vector3 m_pileOrigin;
	Real m_now, m_deathTime, m_removedVolume;
	Int m_dustLeft;
	Bool m_dirty, m_collapsing, m_dropped, m_settled, m_ruin, m_damagedLook;
	VertexMaterialClass *m_houseMaterial;		///< the colour the model's house meshes wear, for MATERIAL_HOUSE
	Matrix3D m_ruinRoot;										///< an orphan's root when its ruin settled
	Real m_ruinAt;													///< an orphan's: game seconds its ruin settled, -1 before
	Real m_ruinBurn;												///< an orphan's ruin burning away where it lies, 0 to 1; -1 before
	KeptWreck m_wreck;											///< an orphan's: what has happened to it on the ground (walkRuin)
	KeptWreck::Fate m_fate;									///< and what becomes of it
	DrawableInfo m_fogInfo;									///< names no drawable, which the scene draws in the fog's light, as a ghost
	UnsignedInt m_shownVersion;							///< moves at each rebuild of what is shown
	/// The stencil volumes, world space, four corners a silhouette edge: one a bone (the ruin: one), then what moves
	std::vector< std::vector<Vector3> > m_volumes;
	std::vector< std::vector<Real> > m_volumeKeys;	///< what each was built from: the sun, the shown set, the root, its bone
	Real m_movingVolumeAt;									///< game seconds the moving volume was built
	Bool m_castsVolume;											///< the model it stands in for had a stencil volume (W3DModelDraw's rule)
	Vector3 m_blastCenter;									///< the last big blast that reached it (blasted)
	Real m_blastRadius;											///< its reach, 0 for none yet
	Real m_blastAt;													///< game seconds it reached it
	Real m_reach;														///< how far past the model the culling box goes
	TankSkinFall m_fall;										///< the owner's skin's, chosen at the death
	Fracture::Dominoes m_dominoes;
};

//-------------------------------------------------------------------------------------------------
FractureRenderObjClass::FractureRenderObjClass( Shared *shared, Drawable *drawable, W3DModelDraw *modelDraw, const std::vector<AsciiString> &gunBones ) :
	m_shared( shared ), m_collapse( NULL ), m_way( -1 ), m_source( 0, 0, 0 ), m_hasSource( FALSE ), m_drawable( drawable ), m_modelDraw( modelDraw ),
	m_model( NULL ), m_look( shared->asset.materials.size(), (TextureClass *)NULL ), m_root( true ), m_pileOrigin( 0, 0, 0 ),
	m_now( -1.0f ), m_deathTime( 0.0f ), m_removedVolume( 0.0f ), m_dustLeft( MAX_DUST ), m_dirty( TRUE ),
	m_collapsing( FALSE ), m_dropped( FALSE ), m_settled( FALSE ), m_ruin( FALSE ), m_damagedLook( FALSE ),
	m_houseMaterial( NULL ), m_ruinRoot( true ), m_ruinAt( -1.0f ), m_ruinBurn( -1.0f ), m_fate( KeptWreck::STAYS ), m_shownVersion( 0 ), m_movingVolumeAt( 0.0f ), m_castsVolume( castsVolumeWhole( drawable ) ),
	m_blastCenter( 0, 0, 0 ), m_blastRadius( 0.0f ), m_blastAt( 0.0f ), m_reach( BOUNDS_MARGIN ), m_fall( TANK_SKIN_FALLS_PLAINLY ), m_dominoes()
{
	++shared->users;
	const size_t count = shared->asset.fragments.size();
	m_standing.assign( count, 1 );
	m_kept.assign( count, 0 );
	for( size_t i = 0; i < count; ++i )
		for( size_t g = 0; g < gunBones.size(); ++g )
			if( shared->boneNames[shared->slotOf[i]].compareNoCase( gunBones[g] ) == 0 )
				m_kept[i] = 1;
	m_slotWorld.assign( shared->boneNames.size(), Matrix3D( true ) );
	m_modelBones.assign( shared->boneNames.size(), 0 );
	m_slotHidden.assign( shared->boneNames.size(), 0 );
	for( size_t c = 0; c < shared->chunks.size(); ++c )
		m_standingIndices.push_back( NEW_REF( DX8IndexBufferClass, ( (unsigned short)shared->chunks[c].indices.size() ) ) );
	Set_User_Data( drawable->getDrawableInfo() );
}

//-------------------------------------------------------------------------------------------------
FractureRenderObjClass::~FractureRenderObjClass()
{
	REF_PTR_RELEASE( m_model );
	REF_PTR_RELEASE( m_houseMaterial );
	for( size_t m = 0; m < m_look.size(); ++m )
		REF_PTR_RELEASE( m_look[m] );
	for( size_t c = 0; c < m_standingIndices.size(); ++c )
		REF_PTR_RELEASE( m_standingIndices[c] );
	for( size_t c = 0; c < m_ruinVertices.size(); ++c )
		REF_PTR_RELEASE( m_ruinVertices[c] );
	--m_shared->users;
	freeUnusedShared();
}

//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::restore( const std::vector<unsigned char> &standing, Int way, const std::vector<unsigned> &knocked,
	const std::vector<Real> &knockedAt )
{
	const Fracture::Asset &a = m_shared->asset;
	if( m_collapsing || standing.size() != a.fragments.size() )
		return;		// a save from another cut of the art: whole, as version 1 loaded
	m_way = way;
	m_removedVolume = 0.0f;
	for( size_t i = 0; i < standing.size(); ++i )
	{
		m_standing[i] = standing[i] || ( m_kept[i] && way != BLOWN_WAY ) ? 1 : 0;		// a blast threw the guns too
		if( !m_standing[i] )
			m_removedVolume += a.fragments[i].volume;
	}
	m_knocked.clear();
	m_knockedAt.clear();
	for( size_t k = 0; k < knocked.size() && k < knockedAt.size(); ++k )
	{
		if( knocked[k] < m_standing.size() && !m_standing[knocked[k]] )
		{
			m_knocked.push_back( knocked[k] );
			m_knockedAt.push_back( knockedAt[k] );
		}
	}
	m_dirty = TRUE;
}

//-------------------------------------------------------------------------------------------------
/** The share standing follows the share of health on the way up as it did on the way down: a fragment
	comes back once the health is REPAIR_MARGIN over what it was when the fragment went, the last one
	out first, and every one at full health, so a repaired structure stands whole.  The margin keeps
	the slow heal of a GLA building under fire from shutting each hole the frame after it opened.
	Each comes back in place, its debris gone, with a puff. */
//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::repair( void )
{
	if( m_collapsing || m_drawable == NULL || m_knocked.empty() )
		return;
	const Object *obj = m_drawable->getObject();
	const BodyModuleInterface *body = obj ? obj->getBodyModule() : NULL;
	if( body == NULL || obj->isEffectivelyDead() || body->getMaxHealth() <= 0.0f )
		return;
	const Real lost = WWMath::Clamp( 1.0f - body->getHealth() / body->getMaxHealth(), 0.0f, 1.0f );
	const Fracture::Asset &a = m_shared->asset;
	const Bool whole = lost <= REPAIR_WHOLE;
	Int back = 0;
	computeSlots();
	while( !m_knocked.empty() && ( whole || m_knockedAt.back() > lost + REPAIR_MARGIN ) )
	{
		const unsigned fragment = m_knocked.back();
		m_knocked.pop_back();
		m_knockedAt.pop_back();
		m_standing[fragment] = 1;
		m_removedVolume = std::max( 0.0f, m_removedVolume - a.fragments[fragment].volume );
		size_t kept = 0;
		for( size_t k = 0; k < m_moving.size(); ++k )
			if( !( m_moving[k].fromHit && m_moving[k].fragment == fragment ) )
				m_moving[kept++] = m_moving[k];
		m_moving.resize( kept );
		if( back < REPAIR_PUFFS )
		{
			const Fracture::Fragment &f = a.fragments[fragment];
			m_dust.push_back( fragmentWorld( fragment ) * Vector3( f.centroid[0], f.centroid[1], f.centroid[2] ) );
		}
		++back;
	}
	if( back == 0 )
		return;
	m_dirty = TRUE;
	DEBUG_LOG( ( "FRACTURE REPAIR %s frame %d: %d back, %d still out, %.0f%% of the volume gone, health %.0f%%\n", m_shared->name.str(),
		(Int)TheGameLogic->getFrame(), back, (Int)m_knocked.size(), 100.0f * m_removedVolume / a.volume, 100.0f * ( 1.0f - lost ) ) );
}

//-------------------------------------------------------------------------------------------------
Matrix3D FractureRenderObjClass::movingWorld( const Moving &m ) const
{
	const Fracture::Fragment &f = m_shared->asset.fragments[m.fragment];
	return Matrix3D( m.rot, m.pos - m.rot * Vector3( f.centroid[0], f.centroid[1], f.centroid[2] ) );
}

//-------------------------------------------------------------------------------------------------
FractureRenderObjClass::Moving FractureRenderObjClass::still( unsigned fragment, const Matrix3D &world ) const
{
	const Fracture::Fragment &f = m_shared->asset.fragments[fragment];
	Moving m;
	m.fragment = fragment;
	m.pos = world * Vector3( f.centroid[0], f.centroid[1], f.centroid[2] );
	m.rot = Matrix3x3( world );
	m.velocity.Set( 0, 0, 0 );
	m.spin.Set( 0, 0, 0 );
	m.start = m_now;
	m.restedAt = -1.0f;
	m.track = FALSE;
	m.fromHit = FALSE;
	m.sinks = FALSE;
	m.blown = FALSE;
	m.landed = FALSE;
	m.staged = FALSE;
	m.offset.Set( 0, 0, 0 );
	m.turn.Make_Identity();
	m.restZ = NO_REST_Z;
	return m;
}

//-------------------------------------------------------------------------------------------------
Bool FractureRenderObjClass::castRayAt( RayCollisionTestClass &raytest, unsigned fragment, const Matrix3D &world ) const
{
	const Fracture::Fragment &f = m_shared->asset.fragments[fragment];
	Matrix3D inverse;
	world.Get_Orthogonal_Inverse( inverse );
	const LineSegClass ray( raytest.Ray, inverse );		// a rigid move keeps the fraction along the ray
	const Vector3 low( f.boxMin[0], f.boxMin[1], f.boxMin[2] ), high( f.boxMax[0], f.boxMax[1], f.boxMax[2] );
	const AABoxClass box( ( low + high ) * 0.5f, ( high - low ) * 0.5f );
	return CollisionMath::Collide( ray, box, raytest.Result );
}

//-------------------------------------------------------------------------------------------------
/** The pick: the boxes of the fragments as they are now, standing, falling or lying in the ruin, so a
	hole is not there to click on and the ruin is.  The debris a hit threw is not the structure's. */
//-------------------------------------------------------------------------------------------------
bool FractureRenderObjClass::Cast_Ray( RayCollisionTestClass &raytest )
{
	if( m_model == NULL || ( Get_Collision_Type() & raytest.CollisionType ) == 0 || raytest.Result->StartBad )
		return false;		// as MeshClass::Cast_Ray: the rubble model's type is none, so the ruin hides nobody
	computeSlots();
	Bool hit = FALSE;
	const std::vector<unsigned char> &shown = m_ruin ? m_present : m_standing;
	for( size_t i = 0; i < shown.size(); ++i )
		if( shown[i] && castRayAt( raytest, (unsigned)i, m_ruin ? m_root * m_ruinPose[i] : fragmentWorld( (unsigned)i ) ) )
			hit = TRUE;
	for( size_t k = 0; k < m_moving.size(); ++k )
		if( !m_moving[k].fromHit && castRayAt( raytest, m_moving[k].fragment, movingWorld( m_moving[k] ) ) )
			hit = TRUE;
	return hit != FALSE;
}

//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::Get_Obj_Space_Bounding_Box( AABoxClass &box ) const
{
	const Fracture::Asset &a = m_shared->asset;
	const Vector3 low( a.boxMin[0] - m_reach, a.boxMin[1] - m_reach, a.boxMin[2] - 10.0f );
	const Vector3 high( a.boxMax[0] + m_reach, a.boxMax[1] + m_reach, a.boxMax[2] + ( m_reach > BOUNDS_MARGIN ? BLAST_BOUNDS_RISE : 10.0f ) );
	box.Init( ( low + high ) * 0.5f, ( high - low ) * 0.5f );
}

//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::Get_Obj_Space_Bounding_Sphere( SphereClass &sphere ) const
{
	AABoxClass box;
	Get_Obj_Space_Bounding_Box( box );
	sphere.Init( box.Center, box.Extent.Length() );
}

//-------------------------------------------------------------------------------------------------
/** Hide the model it stands in for and take its place: its root and its bones this frame.  Animation
	hidden, which nothing else sets on a whole model, so the drawable's own hiding stays its own.  Only
	the picked draw's model: one that went to NONE leaves the fragments where it last stood, and the
	draw after it (a scaffold) is never taken for it. */
//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::follow( void )
{
	RenderObjClass *model = m_modelDraw ? m_modelDraw->getRenderObject() : NULL;
	if( model != m_model )
	{
		REF_PTR_SET( m_model, model );
		if( model )
			m_modelName = model->Get_Name();
		takeLook();
		takeGarrison();
		for( size_t s = 1; s < m_modelBones.size(); ++s )
			m_modelBones[s] = model ? model->Get_Bone_Index( m_shared->boneNames[s].str() ) : 0;
		// the side's colour as the model wears it (the asset manager tints a HOUSECOLOR mesh's vertex
		// material, W3DAssetManager::Recolor_Vertex_Material): a new model is a new colour or skin
		for( Int i = 0; model && i < model->Get_Num_Sub_Objects(); ++i )
		{
			RenderObjClass *sub = model->Get_Sub_Object( i );
			const char *name = sub ? strchr( sub->Get_Name(), '.' ) : NULL;
			MaterialInfoClass *info = name && strncasecmp( name + 1, "HOUSECOLOR", 10 ) == 0 ? sub->Get_Material_Info() : NULL;
			if( info && info->Vertex_Material_Count() > 0 )
			{
				if( m_houseMaterial == NULL )
				{
					m_houseMaterial = NEW_REF( VertexMaterialClass, () );
					m_houseMaterial->Set_Lighting( true );
				}
				Vector3 colour;
				info->Peek_Vertex_Material( 0 )->Get_Diffuse( &colour );
				m_houseMaterial->Set_Diffuse( colour );
				info->Peek_Vertex_Material( 0 )->Get_Ambient( &colour );
				m_houseMaterial->Set_Ambient( colour );
				i = model->Get_Num_Sub_Objects();
			}
			REF_PTR_RELEASE( info );
			REF_PTR_RELEASE( sub );
		}
	}
	if( m_model == NULL )
		return;
	m_model->Set_Animation_Hidden( true );
	if( !m_collapsing )		// what falls has left the model: EA's high rises shudder and sink into the ground meanwhile
		m_root = m_model->Get_Transform();
	Set_Transform( m_root );
	Set_Collision_Type( m_model->Get_Collision_Type() );
}

//-------------------------------------------------------------------------------------------------
/** A structure sold after a hit goes down by its construction share, which the fragments cannot show:
	its model comes back whole for the sale, its own shadow with it (holdModelVolume turned it off). */
//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::standDown( void )
{
	if( m_model )
		m_model->Set_Animation_Hidden( false );
	if( m_modelDraw && m_drawable )
		m_modelDraw->setShadowsEnabled( m_drawable->getShadowsEnabled() );
}

//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::computeSlots( void )
{
	m_slotWorld[0] = m_root;
	for( size_t s = 1; s < m_slotWorld.size(); ++s )
	{
		if( m_model && m_modelBones[s] > 0 )
			Matrix3D::Multiply( m_model->Get_Bone_Transform( m_modelBones[s] ), m_shared->boneInverse[s], &m_slotWorld[s] );
		else
			m_slotWorld[s] = m_root;		// a model without the bone (the rubble): where it was built
		// a bone whose every mesh the live model hides draws none of its fragments either: the Fire Base's
		// muzzle flash stood as a black square beside its gun between shots
		Int shown = 0, onBone = 0;
		if( m_model && m_modelBones[s] > 0 )
		{
			onBone = m_model->Get_Num_Sub_Objects_On_Bone( m_modelBones[s] );
			for( Int k = 0; k < onBone && shown == 0; ++k )
			{
				RenderObjClass *sub = m_model->Get_Sub_Object_On_Bone( k, m_modelBones[s] );
				if( sub && sub->Is_Not_Hidden_At_All() )
					++shown;
				REF_PTR_RELEASE( sub );
			}
		}
		m_slotHidden[s] = onBone > 0 && shown == 0;
	}
}

//-------------------------------------------------------------------------------------------------
/** The look of the model the fragments stand in for, taken at each model swap: a fragment's part is a
	mesh of the cut model, and its damaged, night, snow and garrisoned copies and a general's own keep
	those meshes, so each material takes the texture the live model's counterpart mesh wears in the
	same place (Fracture::counterpart), or the state copy of its sheet on any mesh (findStateCopy).  Team
	colour and a skin come along, since the live model's textures carry them.  A material the live model
	does not reach, as most do not in a ruin's, keeps the copy it wore last, and one that wore the file's
	own texture goes by the damaged sheet rule.  A model gone to NONE keeps the last. */
//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::takeLook( void )
{
	if( m_model == NULL )
		return;
	for( size_t m = 0; m < m_look.size(); ++m )
		if( m_look[m] == m_shared->textures[m] )
			REF_PTR_RELEASE( m_look[m] );
	std::vector<Fracture::MeshLook> look;
	std::vector< std::vector<TextureClass *> > worn;
	modelLook( m_model, look, &worn );
	const Fracture::Asset &a = m_shared->asset;
	Int taken = 0, reached = 0;
	for( size_t m = 0; m < m_look.size(); ++m )
	{
		if( m_shared->lookMesh[m] < 0 )
			continue;
		// the slot is found by its sheet: a counterpart may list the cut mesh's sheets in another order or add one
		const Fracture::MeshLook &cutMesh = m_shared->cutLook[m_shared->lookMesh[m]];
		const int counterpart = Fracture::counterpart( m_shared->cutLook, (unsigned)m_shared->lookMesh[m], look );
		const int sameSlot = counterpart < 0 ? -1 : Fracture::counterpartSlot( cutMesh, (unsigned)m_shared->lookSlot[m], look[counterpart] );
		unsigned mesh = (unsigned)counterpart, slot = (unsigned)sameSlot;
		if( sameSlot < 0 && !Fracture::findStateCopy( look, cutMesh.textures[m_shared->lookSlot[m]], mesh, slot ) )
			continue;
		if( worn[mesh][slot] == NULL )
			continue;
		TextureClass *texture = worn[mesh][slot];
		if( texture->Get_Asset_Type() != TextureBaseClass::TEX_REGULAR )
			continue;		// an environment or cube map in that slot: another mesh under the name
		// kept even when it is the file's own sheet, so a damaged state the live model shows clean stays clean
		REF_PTR_SET( m_look[m], texture );
		++reached;
		if( look[mesh].textures[slot] != Fracture::textureKey( a.materials[m].texture.c_str() ) )
			++taken;
	}
	DEBUG_LOG( ( "FRACTURE LOOK %s from %s: %d of %d materials reached, %d of them on another sheet than the file's\n", m_shared->name.str(),
		m_model->Get_Name(), reached, (Int)m_look.size(), taken ) );
}

//-------------------------------------------------------------------------------------------------
/** What a garrison puts on a house, its sandbags, wire and the flag that says whose it is, is only on the
	garrisoned model: no fragment has it, and hiding that model took it away.  Each part is drawn as long
	as the fragments it leans on stand.
	ponytail: it casts no shadow once the fragments stand; draw it in renderCaster too, before the sun
	pass drains the mesh lists, if anybody misses a sandbag's */
//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::takeGarrison( void )
{
	m_garrison.clear();
	m_garrisonLeans.clear();
	if( m_model == NULL || m_model->Class_ID() != RenderObjClass::CLASSID_HLOD || m_drawable == NULL
		|| !m_drawable->getModelConditionFlags().test( MODELCONDITION_GARRISONED ) )
		return;
	HLodClass *levels = (HLodClass *)m_model;
	const Int finest = levels->Get_LOD_Count() - 1;
	Int first = 0;		// the sub-objects go level by level, the finest last
	for( Int level = 0; level < finest; ++level )
		first += levels->Get_Lod_Model_Count( level );
	std::vector<Fracture::MeshLook> look;
	modelLook( m_model, look, NULL );
	const Matrix3D root = m_model->Get_Transform();
	for( Int i = 0; i < levels->Get_Lod_Model_Count( finest ); ++i )
	{
		RenderObjClass *mesh = levels->Peek_Lod_Model( finest, i );
		if( mesh->Class_ID() != RenderObjClass::CLASSID_MESH || !Fracture::isBroughtByGarrison( m_shared->cutLook, look[first + i] ) )
			continue;
		const Matrix3D placed = mesh->Get_Transform();
		AABoxClass box;
		mesh->Get_Obj_Space_Bounding_Box( box );
		Fracture::Leaning lean;
		for( Int p = 0; p < Fracture::Leaning::POINTS; ++p )
		{
			const Vector3 corner( p & 1 ? 1.0f : -1.0f, p & 2 ? 1.0f : -1.0f, p & 4 ? 1.0f : -1.0f );
			const Real reach = p < Fracture::Leaning::POINTS - 1 ? 1.0f : 0.0f;		// the last point is the middle
			const Vector3 at = box.Center + reach * Vector3( corner.X * box.Extent.X, corner.Y * box.Extent.Y, corner.Z * box.Extent.Z );
			Vector3 inModel;
			Matrix3D::Inverse_Transform_Vector( root, placed * at, &inModel );
			for( Int axis = 0; axis < 3; ++axis )
				lean.points[p][axis] = inModel[axis];
		}
		m_garrison.push_back( i );
		m_garrisonLeans.push_back( lean );
	}
	Fracture::leanOn( m_shared->asset, m_garrisonLeans );
	DEBUG_LOG( ( "FRACTURE GARRISON %s: %d parts of %s stay on the fragments\n", m_shared->name.str(), (Int)m_garrison.size(), m_model->Get_Name() ) );
}

//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::drawGarrison( RenderInfoClass &rinfo )
{
	if( m_collapsing || m_model == NULL )
		return;
	HLodClass *levels = (HLodClass *)m_model;
	for( size_t g = 0; g < m_garrison.size(); ++g )
	{
		const std::vector<unsigned> &fragments = m_garrisonLeans[g].fragments;
		Bool stands = TRUE;
		for( size_t f = 0; f < fragments.size() && stands; ++f )
			stands = m_standing[fragments[f]] != 0;
		if( !stands )
			continue;
		RenderObjClass *mesh = levels->Peek_Lod_Model( levels->Get_LOD_Count() - 1, m_garrison[g] );
		mesh->Get_Transform();		// a hidden model's meshes are moved only when asked
		mesh->Render( rinfo );
	}
}

//-------------------------------------------------------------------------------------------------
/** A knocked out fragment goes off as debris: out from the structure's middle and away from the blast,
	turning as it goes. */
//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::launch( unsigned fragment, const Vector3 &from, Bool blast )
{
	Moving m = still( fragment, fragmentWorld( fragment ) );
	m.fromHit = TRUE;
	if( blast && blastFresh() )
	{
		throwFromBlast( m );
		m_moving.push_back( m );
		return;
	}
	Vector3 out = m.pos - m_root.Get_Translation();
	out.Z = 0.0f;
	if( out.Length2() < 1e-4f )
		out.Set( 1.0f, 0.0f, 0.0f );
	out.Normalize();
	Vector3 away = m.pos - from;
	if( away.Length2() > 1e-4f )
		away.Normalize();
	m.velocity = out * GameClientRandomValueReal( 12.0f, 35.0f ) + away * 8.0f;
	m.velocity.Z += GameClientRandomValueReal( 8.0f, 25.0f );
	m.spin = randomAxis() * GameClientRandomValueReal( 2.0f, 7.0f );
	m_moving.push_back( m );
}

//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::blasted( const Coord3D &center, Real radius )
{
	// only a blast's first impact arms the throw: the Neutron Missile's next rings, or anything else
	// off the same middle inside the window, neither re-arm it nor move it
	const Vector3 at( center.x, center.y, center.z );
	if( blastFresh() && ( at - m_blastCenter ).Length2() <= BLAST_SAME_CENTER * BLAST_SAME_CENTER )
		return;
	m_blastCenter = at;
	m_blastRadius = radius;
	m_blastAt = gameSeconds();
	if( m_reach < BLAST_BOUNDS_MARGIN )
	{
		m_reach = BLAST_BOUNDS_MARGIN;
		Invalidate_Cached_Bounding_Volumes();
	}
}

//-------------------------------------------------------------------------------------------------
Bool FractureRenderObjClass::blastFresh( void ) const
{
	return m_blastRadius > 0.0f && gameSeconds() - m_blastAt <= BLAST_FRESH;
}

//-------------------------------------------------------------------------------------------------
/** A piece the blast broke off goes away from the blast's middle, faster and turning harder the nearer
	the middle it stood, and up as well as out.  The client's own random stream: nothing goes back. */
//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::throwFromBlast( Moving &m ) const
{
	Vector3 away = m.pos - m_blastCenter;
	away.Z = 0.0f;
	const Real distance = away.Length();
	if( distance < 1e-3f )
		away.Set( GameClientRandomValueReal( -1.0f, 1.0f ), GameClientRandomValueReal( -1.0f, 1.0f ), 0.0f );
	if( away.Length2() < 1e-6f )
		away.Set( 1.0f, 0.0f, 0.0f );
	away.Normalize();
	const Real closeness = WWMath::Clamp( 1.0f - distance / m_blastRadius, 0.0f, 1.0f );		// "near" is a Windows macro
	const Real speed = ( BLAST_SPEED_EDGE + ( BLAST_SPEED_CORE - BLAST_SPEED_EDGE ) * sqrtf( closeness ) ) * GameClientRandomValueReal( 0.75f, 1.25f );
	m.velocity = away * speed;
	m.velocity.Z = speed * GameClientRandomValueReal( BLAST_LIFT_MIN, BLAST_LIFT_MAX );
	m.spin = randomAxis() * ( 2.0f + BLAST_SPIN_CORE * closeness ) * GameClientRandomValueReal( 0.6f, 1.4f );
	m.fromHit = TRUE;
	m.blown = TRUE;
}

//-------------------------------------------------------------------------------------------------
/** The logic's hit, after the tick: the fragments where it landed go, sized by the blast, as long as
	what is left still stands and the share of the structure gone keeps to the share of health lost. */
//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::hit( const Coord3D &pos, Real radius, Bool blast )
{
	if( m_collapsing || m_drawable == NULL )
		return;
	const Object *obj = m_drawable->getObject();
	const BodyModuleInterface *body = obj ? obj->getBodyModule() : NULL;
	if( body == NULL || body->getMaxHealth() <= 0.0f )
		return;
	if( m_now < 0.0f )
		m_now = gameSeconds();
	computeSlots();

	const Fracture::Asset &a = m_shared->asset;
	const Matrix3D *transform = m_drawable->getTransformMatrix();
	Matrix3D inverse;
	transform->Get_Orthogonal_Inverse( inverse );
	Vector3 local = inverse * Vector3( pos.x, pos.y, pos.z );
	if( radius <= 0.0f )
	{
		// a shot at the object lands at its middle height on the side facing the shooter: spread them
		// over the face, as the tracers that hit it spread
		const Real height = a.boxMax[2] - a.boxMin[2];
		local.Z += GameClientRandomValueReal( -0.25f, 0.25f ) * height;
		Vector3 side( -local.Y, local.X, 0.0f );
		if( side.Length2() > 1e-4f )
		{
			side.Normalize();
			local += side * GameClientRandomValueReal( -0.3f, 0.3f ) * ( a.boxMax[0] - a.boxMin[0] ) * 0.5f;
		}
	}
	else if( blast )
	{
		// a big blast's middle may be a street away: it breaks the side facing it, anywhere up the wall
		local.X = WWMath::Clamp( local.X, a.boxMin[0], a.boxMax[0] );
		local.Y = WWMath::Clamp( local.Y, a.boxMin[1], a.boxMax[1] );
		local.Z = a.boxMin[2] + GameClientRandomValueReal( 0.2f, 0.9f ) * ( a.boxMax[2] - a.boxMin[2] );
	}
	const Real hole = blast ? BLAST_HOLE : WWMath::Clamp( radius * HOLE_SCALE, MIN_HOLE, MAX_HOLE );
	const Real lost = 1.0f - body->getHealth() / body->getMaxHealth();
	const Real budget = a.volume * DAMAGE_SHARE * WWMath::Clamp( lost, 0.0f, 1.0f ) - m_removedVolume;
	if( budget <= 0.0f )
		return;

	// a point in the air beside a lattice (the logic's box is wider than the tower's legs) walks in
	// toward the middle until it reaches something
	std::vector<unsigned> out;
	const Vector3 middle( 0.0f, 0.0f, local.Z );
	for( Int k = 0; k <= 6 && out.empty(); ++k )
	{
		const Vector3 at = local + ( middle - local ) * ( k / 6.0f );
		const float point[3] = { at.X, at.Y, at.Z };
		Fracture::knockOut( a, m_standing, m_kept, point, hole, budget, out );
	}
	const Vector3 from = *transform * local;
	for( size_t i = 0; i < out.size(); ++i )
	{
		m_removedVolume += a.fragments[out[i]].volume;
		m_knocked.push_back( out[i] );
		m_knockedAt.push_back( lost );
		launch( out[i], from, blast );
	}
	if( !out.empty() )
		m_dirty = TRUE;
	Int drawn = 0;
	for( size_t i = 0; i < m_standing.size(); ++i )
		if( m_standing[i] )
			drawn += (Int)a.fragments[i].triangles;
	for( size_t k = 0; k < m_moving.size(); ++k )
		drawn += (Int)a.fragments[m_moving[k].fragment].triangles;
	DEBUG_LOG( ( "FRACTURE HIT %s frame %d at %.0f %.0f %.0f radius %.0f hole %.1f: %d out, %.0f%% of the volume gone, health %.0f%%, %d triangles drawn\n",
		m_shared->name.str(), (Int)TheGameLogic->getFrame(), local.X, local.Y, local.Z, radius, hole, (Int)out.size(),
		100.0f * m_removedVolume / a.volume, 100.0f * ( 1.0f - lost ), drawn ) );
}

//-------------------------------------------------------------------------------------------------
/** Zero health: everything still standing comes down, by the baked collapse when there is one,
	otherwise by a plain fall onto what stays (the fragments on the ground). */
//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::collapse( Bool over )
{
	if( m_collapsing )
		return;
	m_collapsing = TRUE;
	m_now = gameSeconds();
	m_deathTime = m_now + ( m_shared->collapses.empty() ? PLAIN_FALL_DELAY : COLLAPSE_DELAY );
	if( over )
	{
		// a load of a ruin: the fall is past its end at the first step, and raises no dust
		m_deathTime = m_now - LONG_AGO;
		m_dustLeft = 0;
	}
	computeSlots();
	// killed by a big blast: no fall, everything over the stumps is thrown away from its middle
	const Bool blown = m_way == BLOWN_WAY || ( !over && blastFresh() );
	if( blown )
		m_way = BLOWN_WAY;
	if( !m_shared->collapses.empty() && !blown )
	{
		// it falls away from whoever fired last; not known, the first way baked; loaded, the way it fell
		size_t way = 0;
		if( m_way >= 0 && m_way < (Int)m_shared->collapses.size() )
			way = (size_t)m_way;
		else if( m_hasSource )
		{
			Vector3 away = m_root.Get_Translation() - m_source;
			away.Z = 0.0f;
			if( away.Length2() > 1.0f )
			{
				Vector3 model;
				Matrix3D::Inverse_Rotate_Vector( m_root, away, &model );
				way = Fracture::nearestCollapse( m_shared->collapses, RAD_TO_DEGF( atan2f( model.Y, model.X ) ) );
			}
		}
		m_collapse = &m_shared->collapses[way];
		m_way = (Int)way;
	}
	const Fracture::Asset &a = m_shared->asset;
	m_present = m_standing;
	m_pile.assign( PILE_CELLS * PILE_CELLS, 0.0f );
	m_pileOrigin = m_root.Get_Translation() - Vector3( PILE_CELLS * PILE_CELL * 0.5f, PILE_CELLS * PILE_CELL * 0.5f, 0.0f );
	Matrix3D rootInverse;
	m_root.Get_Orthogonal_Inverse( rootInverse );
	const Real top = a.boxMax[2] > 1.0f ? a.boxMax[2] : 1.0f;
	const size_t first = m_moving.size();
	chooseFall( over || blown || m_collapse != NULL );
	for( size_t i = 0; i < a.fragments.size() && !isAsh(); ++i )
	{
		if( !m_standing[i] )
			continue;
		const Fracture::Fragment &f = a.fragments[i];
		const Vector3 centroid( f.centroid[0], f.centroid[1], f.centroid[2] );
		const Matrix3D world = fragmentWorld( (unsigned)i );
		Moving m = still( (unsigned)i, world );
		if( m_collapse )
		{
			if( m_collapse->tracks[i].count == 0 )
				continue;		// a stump of the ruin
			// a fragment on a turned bone (the gun) starts from where it is, not where it was built
			const Matrix3D delta = rootInverse * world;
			m.turn = Matrix3x3( delta );
			m.offset = delta * centroid - centroid;
			m.track = TRUE;
		}
		else if( !stage( m ) )
		{
			if( f.grounded )
			{
				// a stump: what falls lands on it
				pileOn( m_pile, (unsigned)i, m.pos, m.rot, TRUE );
				continue;
			}
			if( blown )
			{
				// at once, not after the death flash: the blast is what took it; thrown debris, not ruin
				// (a load's: thrown and gone before the save)
				m_present[i] = 0;
				m_standing[i] = 0;
				if( !over )
				{
					throwFromBlast( m );
					m_moving.push_back( m );
				}
				continue;
			}
			// down onto the stumps; aimPlainFall says where, once every piece is known
			m.track = FALSE;
			m.velocity.Set( 0.0f, 0.0f, -GameClientRandomValueReal( 0.0f, PLAIN_FALL_DROP ) );
			m.spin = randomAxis() * GameClientRandomValueReal( 0.2f, 1.0f );
			m.start = m_deathTime + GameClientRandomValueReal( 0.0f, 0.1f ) + 0.1f * ( f.centroid[2] / top );
			if( f.flags & Fracture::FRAGMENT_SINKS )
			{
				// straight down with the rest, and into the ground once there, never lying on the ruin
				m.fromHit = TRUE;
				m.sinks = TRUE;
				m.spin.Set( 0, 0, 0 );
				m_present[i] = 0;
			}
		}
		m_standing[i] = 0;
		m_moving.push_back( m );
	}
	if( m_collapse == NULL && !blown && m_fall == TANK_SKIN_FALLS_PLAINLY )
		aimPlainFall( first );
	m_dirty = TRUE;
	Vector3 fromBlast = m_root.Get_Translation() - m_blastCenter;		// logged: how far out a blown one stood
	fromBlast.Z = 0.0f;
	DEBUG_LOG( ( "FRACTURE COLLAPSE %s frame %d: %d fall (%s %.0f, killer %s), %d stay\n", m_shared->name.str(), (Int)TheGameLogic->getFrame(),
		(Int)m_moving.size(), m_collapse ? "baked" : blown ? "blown by a blast at" : "plain fall",
		m_collapse ? m_collapse->angle : blown ? fromBlast.Length() : 0.0f, m_hasSource ? "known" : "unknown",
		(Int)std::count( m_standing.begin(), m_standing.end(), 1 ) ) );
}

//-------------------------------------------------------------------------------------------------
Real FractureRenderObjClass::floorAt( const Vector3 &p ) const
{
	Real floor = TheTerrainRenderObject ? TheTerrainRenderObject->getDrawHeight( p.X, p.Y ) : 0.0f;
	if( !m_pile.empty() )
	{
		const Int x = (Int)floorf( ( p.X - m_pileOrigin.X ) / PILE_CELL ), y = (Int)floorf( ( p.Y - m_pileOrigin.Y ) / PILE_CELL );
		if( x >= 0 && y >= 0 && x < PILE_CELLS && y < PILE_CELLS )
			floor += m_pile[y * PILE_CELLS + x];
	}
	return floor;
}

//-------------------------------------------------------------------------------------------------
/// How far a fragment turned by rot reaches below its centroid.
static Real lowestBelow( const Fracture::Fragment &f, const Matrix3x3 &rot )
{
	Real lowest = 1e30f;
	for( Int corner = 0; corner < 8; ++corner )
	{
		const Vector3 c( ( corner & 1 ? f.boxMax[0] : f.boxMin[0] ) - f.centroid[0], ( corner & 2 ? f.boxMax[1] : f.boxMin[1] ) - f.centroid[1],
			( corner & 4 ? f.boxMax[2] : f.boxMin[2] ) - f.centroid[2] );
		lowest = std::min( lowest, ( rot * c ).Z );
	}
	return -lowest;
}

/** What came to rest raises the rubble under its footprint, turned by rot: a stump that stands to its
	top, a piece that landed by PILE_SHARE of its volume spread over the cells it covers. */
void FractureRenderObjClass::pileOn( std::vector<Real> &pile, unsigned fragment, const Vector3 &p, const Matrix3x3 &rot, Bool stands ) const
{
	if( pile.empty() )
		return;
	const Fracture::Fragment &f = m_shared->asset.fragments[fragment];
	const Real half[3] = { 0.5f * ( f.boxMax[0] - f.boxMin[0] ), 0.5f * ( f.boxMax[1] - f.boxMin[1] ), 0.5f * ( f.boxMax[2] - f.boxMin[2] ) };
	Real reach[3];
	for( Int axis = 0; axis < 3; ++axis )
		reach[axis] = fabsf( rot[axis][0] ) * half[0] + fabsf( rot[axis][1] ) * half[1] + fabsf( rot[axis][2] ) * half[2];
	const Int x0 = (Int)floorf( ( p.X - reach[0] - m_pileOrigin.X ) / PILE_CELL ), x1 = (Int)floorf( ( p.X + reach[0] - m_pileOrigin.X ) / PILE_CELL );
	const Int y0 = (Int)floorf( ( p.Y - reach[1] - m_pileOrigin.Y ) / PILE_CELL ), y1 = (Int)floorf( ( p.Y + reach[1] - m_pileOrigin.Y ) / PILE_CELL );
	const Real cells = (Real)( ( x1 - x0 + 1 ) * ( y1 - y0 + 1 ) );
	const Real rise = std::min( PILE_SHARE * f.volume / ( cells * PILE_CELL * PILE_CELL ), 2.0f * reach[2] );
	for( Int y = std::max( y0, 0 ); y <= y1 && y < PILE_CELLS; ++y )
		for( Int x = std::max( x0, 0 ); x <= x1 && x < PILE_CELLS; ++x )
		{
			Real &cell = pile[y * PILE_CELLS + x];
			cell = stands ? std::max( cell, f.boxMax[2] ) : cell + rise;		// a stump has not moved: its top over the model's foot
		}
}

//-------------------------------------------------------------------------------------------------
/** Where the pieces of a plain fall from first on land: lowest first, each on the lowest rubble
	within its reach inside the model's box, so the heap comes out level and low, and turning on the
	way down to lie on its broad side.  Let fall straight down, a tower's pieces landed on the pile of
	the ones under them and stood it up again as a gutted shell. */
//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::aimPlainFall( size_t first )
{
	const Fracture::Asset &a = m_shared->asset;
	std::vector<Real> planned( m_pile );		// the stumps are on it already
	Matrix3D rootInverse;
	m_root.Get_Orthogonal_Inverse( rootInverse );
	const Real foot = m_root.Get_Translation().Z;
	// the cells inside the model's box, once: per cell per piece it cost four falls 70 ms in one frame
	std::vector<unsigned char> inside( PILE_CELLS * PILE_CELLS, 0 );
	for( Int y = 0; y < PILE_CELLS; ++y )
		for( Int x = 0; x < PILE_CELLS; ++x )
		{
			const Vector3 model = rootInverse * Vector3( m_pileOrigin.X + ( x + 0.5f ) * PILE_CELL, m_pileOrigin.Y + ( y + 0.5f ) * PILE_CELL, foot );
			inside[y * PILE_CELLS + x] = model.X >= a.boxMin[0] + FOOTPRINT_INSET && model.X <= a.boxMax[0] - FOOTPRINT_INSET
				&& model.Y >= a.boxMin[1] + FOOTPRINT_INSET && model.Y <= a.boxMax[1] - FOOTPRINT_INSET;
		}
	std::vector<std::pair<Real, size_t> > order;
	for( size_t k = first; k < m_moving.size(); ++k )
		if( !m_moving[k].sinks )
			order.push_back( std::make_pair( m_moving[k].pos.Z, k ) );
	std::sort( order.begin(), order.end() );
	for( size_t o = 0; o < order.size(); ++o )
	{
		Moving &m = m_moving[order[o].second];
		const Fracture::Fragment &f = a.fragments[m.fragment];
		// its thinnest side up: a wall's shard stood on edge heaped as high as it was wide
		Int thin = 0;
		for( Int axis = 1; axis < 3; ++axis )
			if( f.boxMax[axis] - f.boxMin[axis] < f.boxMax[thin] - f.boxMin[thin] )
				thin = axis;
		Vector3 up( m.rot[0][thin], m.rot[1][thin], m.rot[2][thin] );
		if( up.Z < 0.0f )
			up = -up;
		Vector3 axis;
		Vector3::Cross_Product( up, Vector3( 0.0f, 0.0f, 1.0f ), &axis );
		const Real sine = axis.Length();
		const Real angle = sine > 1e-4f ? atan2f( sine, up.Z ) : 0.0f;
		const Matrix3x3 lying = sine > 1e-4f ? Matrix3x3( axis / sine, angle ) * m.rot : m.rot;
		const Real below = lowestBelow( f, lying );
		const Real reach = std::min( LEVEL_REACH + LEVEL_REACH_PER_HEIGHT * ( m.pos.Z - foot ), LEVEL_REACH_MAX );
		const Int span = (Int)ceilf( reach / PILE_CELL );
		const Int cx = (Int)floorf( ( m.pos.X - m_pileOrigin.X ) / PILE_CELL ), cy = (Int)floorf( ( m.pos.Y - m_pileOrigin.Y ) / PILE_CELL );
		Int best = -1;
		Real bestCost = 1e30f;
		Vector3 target( m.pos );
		for( Int y = std::max( cy - span, 0 ); y <= cy + span && y < PILE_CELLS; ++y )
			for( Int x = std::max( cx - span, 0 ); x <= cx + span && x < PILE_CELLS; ++x )
			{
				if( !inside[y * PILE_CELLS + x] || foot + planned[y * PILE_CELLS + x] + below > m.pos.Z )
					continue;		// outside, or it would have to go up: the wall just over a stump goes off it, not onto it
				const Vector3 centre( m_pileOrigin.X + ( x + 0.5f ) * PILE_CELL, m_pileOrigin.Y + ( y + 0.5f ) * PILE_CELL, m.pos.Z );
				const Real distance = sqrtf( ( centre.X - m.pos.X ) * ( centre.X - m.pos.X ) + ( centre.Y - m.pos.Y ) * ( centre.Y - m.pos.Y ) );
				if( distance > reach )
					continue;
				const Real cost = planned[y * PILE_CELLS + x] + LEVEL_DISTANCE_COST * distance;
				if( cost < bestCost )
				{
					bestCost = cost;
					best = y * PILE_CELLS + x;
					target = centre;
				}
			}
		if( best < 0 )
			continue;		// nowhere inside the box within reach and under it: down onto what is there
		const Real ground = TheTerrainRenderObject ? TheTerrainRenderObject->getDrawHeight( target.X, target.Y ) : foot;
		const Real land = std::min( ground + planned[best] + below, m.pos.Z );
		const Real drop = m.pos.Z - land, down = -m.velocity.Z;
		const Real seconds = std::max( ( sqrtf( down * down + 2.0f * GRAVITY * drop ) - down ) / GRAVITY, 0.2f );
		m.velocity.X = ( target.X - m.pos.X ) / seconds + GameClientRandomValueReal( -PLAIN_FALL_SCATTER, PLAIN_FALL_SCATTER );
		m.velocity.Y = ( target.Y - m.pos.Y ) / seconds + GameClientRandomValueReal( -PLAIN_FALL_SCATTER, PLAIN_FALL_SCATTER );
		m.spin = sine > 1e-4f ? axis * ( angle / ( sine * seconds ) ) : Vector3( 0.0f, 0.0f, 0.0f );
		m.restZ = land;		// it comes to rest on the planned heap: the rubble under it at the time may differ
		pileOn( planned, m.fragment, target, lying, FALSE );
	}
	m_pile = planned;		// what falls unaimed lands on the heap as it will be
}

//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::stepTrack( Moving &m, Real now )
{
	const Fracture::Fragment &f = m_shared->asset.fragments[m.fragment];
	const Real frame = ( now - m_deathTime ) * (Real)m_collapse->fps;
	float pos[3], rot[4];
	if( !Fracture::trackPose( *m_collapse, m.fragment, frame, pos, rot ) )
		return;
	const Real fade = 1.0f - WWMath::Clamp( ( now - m_deathTime ) / 0.4f, 0.0f, 1.0f );
	const Matrix3x3 turn( Quaternion( rot[0], rot[1], rot[2], rot[3] ) );
	m.rot = Matrix3x3( m_root ) * turn * m.turn;
	m.pos = m_root * ( Vector3( pos[0], pos[1], pos[2] ) + m.offset * fade );
	// the bake fell on flat ground at the structure's foot: what comes down near the ground lies on
	// the ground as it is here, so a slope neither buries the ruin nor leaves it floating
	if( TheTerrainRenderObject )
	{
		const Real nearGround = WWMath::Clamp( 1.0f - pos[2] / GROUND_FOLLOW_HEIGHT, 0.0f, 1.0f );
		m.pos.Z += ( TheTerrainRenderObject->getDrawHeight( m.pos.X, m.pos.Y ) - m_root.Get_Translation().Z ) * nearGround;
	}
	const Fracture::Track &t = m_collapse->tracks[m.fragment];
	if( m.restedAt < 0.0f && frame >= (Real)( t.start + t.count - 1 ) )
	{
		const Real bake = (Real)m_collapse->frames / (Real)m_collapse->fps;
		if( t.count >= 2 && now - m_deathTime < bake + FALL_SECONDS )
		{
			// the bake ran out with this piece still going: it carries on at its last speed under
			// gravity and slides to a stop on the ground, rather than freezing in the air or mid-slide
			const Fracture::Key &last = m_collapse->keys[t.firstKey + t.count - 1], &before = m_collapse->keys[t.firstKey + t.count - 2];
			const Vector3 speed( ( last.pos[0] - before.pos[0] ) * m_collapse->fps, ( last.pos[1] - before.pos[1] ) * m_collapse->fps,
				( last.pos[2] - before.pos[2] ) * m_collapse->fps );
			if( speed.Length() > TRACK_HANDOFF_SPEED )
			{
				Matrix3D::Rotate_Vector( m_root, speed, &m.velocity );
				m.spin.Set( 0, 0, 0 );
				m.track = FALSE;
				m.start = now;
				return;
			}
		}
		m.restedAt = now;
		if( ( ( t.flags & Fracture::COLLAPSE_KICKED ) || f.volume >= DUST_VOLUME ) && m_dustLeft > 0 )
		{
			--m_dustLeft;
			m_dust.push_back( m.pos );
		}
	}
}

//-------------------------------------------------------------------------------------------------
/// The fall the owner's skins have for this building, where nothing else says how it comes down.
//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::chooseFall( Bool isPlain )
{
	const Real THROWN_FURTHER = 1.3f;			// than the corners the blast's edge goes, or they would drop where they are
	if( isPlain || m_drawable == NULL )
		return;
	m_fall = TankSkin_fallOf( TankSkin_ofPlayer( m_drawable->getObjectForDraw().skinPlayerIndex ), m_drawable->getTemplate()->getName() );
	if( m_fall == TANK_SKIN_FALLS_TO_ASH && !CaptureLook_replacesFlash() )
		m_fall = TANK_SKIN_FALLS_PLAINLY;		// no ash is drawn here
	const Fracture::Asset &a = m_shared->asset;
	if( m_fall == TANK_SKIN_FALLS_AS_DOMINOES )
	{
		// ponytail: a load lays these as a plain fall does; they need a way of their own in the save to lie as they went over
		const Fracture::Dominoes row = Fracture::rowOf( a, 1.0f );
		Vector3 away( row.along == 0 ? 1.0f : 0.0f, row.along == 0 ? 0.0f : 1.0f, 0.0f );
		if( m_hasSource )
			Matrix3D::Inverse_Rotate_Vector( m_root, m_root.Get_Translation() - m_source, &away );
		m_dominoes = Fracture::rowOf( a, away[row.along] );
	}
	else if( m_fall == TANK_SKIN_FALLS_INWARD )
	{
		const Vector3 middle = m_root.Get_Translation();
		const Coord3D at = { middle.X, middle.Y, middle.Z };
		blasted( at, THROWN_FURTHER * Vector3( a.boxMax[0], a.boxMax[1], 0.0f ).Length() );
		m_way = BLOWN_WAY;		// a save keeps it as what it ends as
	}
	else if( m_fall == TANK_SKIN_FALLS_TO_ASH )
	{
		m_present.assign( m_present.size(), 0 );
		m_way = BLOWN_WAY;
	}
}

//-------------------------------------------------------------------------------------------------
/// Sends a piece the skin's way.  FALSE for one that is left to the plain fall, or to stand.
//-------------------------------------------------------------------------------------------------
Bool FractureRenderObjClass::stage( Moving &m )
{
	const Real LOWEST_SLAB = 4.0f;		// the foundation does not go over
	const Fracture::Fragment &f = m_shared->asset.fragments[m.fragment];
	const Bool isDomino = m_fall == TANK_SKIN_FALLS_AS_DOMINOES && f.boxMax[2] > LOWEST_SLAB;
	const Bool isPulledIn = m_fall == TANK_SKIN_FALLS_INWARD && !f.grounded;
	if( !isDomino && !isPulledIn )
		return FALSE;
	Matrix3D rootInverse;
	m_root.Get_Orthogonal_Inverse( rootInverse );
	m.staged = TRUE;
	m.offset = rootInverse * m.pos;
	m.turn = m.rot;
	m.start = m_deathTime + ( isDomino ? Fracture::dominoDown( Fracture::dominoAt( m_dominoes, &m.offset.X ) ) : INWARD_SECONDS );
	if( isPulledIn || ( f.flags & Fracture::FRAGMENT_SINKS ) )
		m_present[m.fragment] = 0;		// thrown debris or gone into the ground, not ruin
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::stepStaged( Moving &m, Real now )
{
	const Real MIDDLE = 0.35f;				// of its height, where it is drawn in to
	const Real gone = max( 0.0f, now - m_deathTime );
	float at[3];
	Vector3 round( 0.0f, 0.0f, 1.0f );
	Real turned;
	if( m_fall == TANK_SKIN_FALLS_AS_DOMINOES )
	{
		turned = Fracture::dominoPose( m_dominoes, Fracture::dominoAt( m_dominoes, &m.offset.X ), &m.offset.X, gone, at );
		round = m_dominoes.along == 0 ? Vector3( 0.0f, m_dominoes.way, 0.0f ) : Vector3( -m_dominoes.way, 0.0f, 0.0f );
	}
	else
		turned = Fracture::pulledIn( &m.offset.X, MIDDLE * m_shared->asset.boxMax[2], gone / INWARD_SECONDS, at );
	Vector3 axis;
	Matrix3D::Rotate_Vector( m_root, round, &axis );
	m.pos = m_root * Vector3( at[0], at[1], at[2] );
	m.rot = Matrix3x3( axis, turned ) * m.turn;
	if( now < m.start )
		return;
	m.staged = FALSE;
	if( m_fall == TANK_SKIN_FALLS_INWARD )
		throwFromBlast( m );
	else if( m_shared->asset.fragments[m.fragment].flags & Fracture::FRAGMENT_SINKS )
		m.fromHit = m.sinks = TRUE;
}

//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::stepFall( Moving &m, Real dt, Real now )
{
	if( m.restedAt >= 0.0f || now < m.start )
		return;
	const Fracture::Fragment &f = m_shared->asset.fragments[m.fragment];
	m.velocity.Z -= GRAVITY * dt;
	m.pos += m.velocity * dt;
	const Real rate = m.spin.Length();
	if( rate > 1e-4f )
	{
		m.rot = Matrix3x3( m.spin / rate, rate * dt ) * m.rot;
		m.rot.Re_Orthogonalize();
	}
	if( m.restZ != NO_REST_Z )
	{
		// a piece whose rest height is known (aimed, or a ruin piece dropping): it stops there, no bounce
		if( m.pos.Z > m.restZ )
			return;
		m.pos.Z = m.restZ;
		m.velocity.Set( 0, 0, 0 );
		m.restedAt = now;
		if( f.volume >= DUST_VOLUME && m_dustLeft > 0 )
		{
			--m_dustLeft;
			m_dust.push_back( m.pos );
		}
		return;
	}
	// its lowest box corner against the ground and the rubble under it
	const Real below = lowestBelow( f, m.rot );
	const Real floor = floorAt( m.pos );
	if( m.pos.Z - below > floor )
		return;
	m.pos.Z = floor + below;
	if( !m.landed )
	{
		m.landed = TRUE;
		if( !m.fromHit && m_collapsing && m_collapse == NULL )
		{
			// a plain fall's piece was aimed at where it lands and turned to lie on its broad side: it stays
			m.velocity.X = m.velocity.Y = 0.0f;
			m.spin.Set( 0, 0, 0 );
		}
		if( f.volume >= DUST_VOLUME && m_dustLeft > 0 )
		{
			--m_dustLeft;
			m_dust.push_back( m.pos );
		}
	}
	if( m.velocity.Z < -12.0f )
	{
		m.velocity.Z *= -0.25f;
		m.velocity.X *= 0.5f;
		m.velocity.Y *= 0.5f;
		m.spin *= 0.5f;
		return;
	}
	const Real slide = sqrtf( m.velocity.X * m.velocity.X + m.velocity.Y * m.velocity.Y );
	if( slide > SLIDE_STOP )
	{
		// on the ground and still going sideways: friction brings it to a stop
		const Real keep = WWMath::Max( 0.0f, 1.0f - SLIDE_FRICTION * dt );
		m.velocity.Set( m.velocity.X * keep, m.velocity.Y * keep, 0.0f );
		m.spin *= keep;
		return;
	}
	m.velocity.Set( 0, 0, 0 );
	m.spin.Set( 0, 0, 0 );
	m.restedAt = now;
	if( !m.fromHit )
		pileOn( m_pile, m.fragment, m.pos, m.rot, FALSE );
}

//-------------------------------------------------------------------------------------------------
/** The fall is over.  A baked one was baked from the whole structure, so a piece of it that came to
	rest on a fragment a hit had knocked out before the death, or a stump that stood on one, hangs in
	the air; a plain fall's piece can come to rest on rubble heights that a box under it does not reach.
	Such a piece falls the rest of the way, onto the ground or onto what came down under it
	(Fracture::dropGaps).  Returns how many have nothing under them; drop: and lets them fall. */
//-------------------------------------------------------------------------------------------------
Int FractureRenderObjClass::dropUnsupported( Real now, Bool drop )
{
	if( TheTerrainRenderObject == NULL )
		return 0;
	const Fracture::Asset &a = m_shared->asset;
	std::vector<Int> movingOf;					// per piece: in m_moving, or -1 for a stump
	std::vector<unsigned> fragmentOf;
	std::vector<Fracture::Box> boxes;
	std::vector<float> ground;
	computeSlots();
	for( size_t i = 0; i < a.fragments.size() + m_moving.size(); ++i )
	{
		Int moving = -1;
		unsigned fragment = (unsigned)i;
		if( i >= a.fragments.size() )
		{
			moving = (Int)( i - a.fragments.size() );
			fragment = m_moving[moving].fragment;
			if( m_moving[moving].fromHit )
				continue;
		}
		else if( !m_standing[i] )
			continue;
		const Matrix3D world = moving < 0 ? fragmentWorld( fragment ) : movingWorld( m_moving[moving] );
		const Fracture::Fragment &f = a.fragments[fragment];
		Vector3 low( 1e30f, 1e30f, 1e30f ), high( -1e30f, -1e30f, -1e30f );
		for( Int corner = 0; corner < 8; ++corner )
		{
			const Vector3 c = world * Vector3( corner & 1 ? f.boxMax[0] : f.boxMin[0], corner & 2 ? f.boxMax[1] : f.boxMin[1],
				corner & 4 ? f.boxMax[2] : f.boxMin[2] );
			low.Update_Min( c );
			high.Update_Max( c );
		}
		const Fracture::Box box = { { low.X, low.Y, low.Z }, { high.X, high.Y, high.Z } };
		Real under = -1e30f;
		for( Int corner = 0; corner < 4; ++corner )
			under = std::max( under, TheTerrainRenderObject->getDrawHeight( corner & 1 ? high.X : low.X, corner & 2 ? high.Y : low.Y ) );
		movingOf.push_back( moving );
		fragmentOf.push_back( fragment );
		boxes.push_back( box );
		ground.push_back( under );
	}
	std::vector<float> gaps;
	Fracture::dropGaps( boxes, ground, DROP_GAP, SUPPORT_INSET, gaps );
	Int count = 0;
	for( size_t p = 0; p < gaps.size(); ++p )
	{
		if( gaps[p] <= 0.0f )
			continue;
		++count;
		if( !drop )
			continue;
		if( movingOf[p] < 0 )
		{
			m_standing[fragmentOf[p]] = 0;
			m_moving.push_back( still( fragmentOf[p], fragmentWorld( fragmentOf[p] ) ) );
			m_dirty = TRUE;
		}
		Moving &m = movingOf[p] < 0 ? m_moving.back() : m_moving[movingOf[p]];
		m.track = FALSE;
		m.velocity.Set( 0, 0, 0 );
		m.spin.Set( 0, 0, 0 );
		m.start = now;
		m.restedAt = -1.0f;
		m.restZ = m.pos.Z - gaps[p];
	}
	if( drop )
		DEBUG_LOG( ( "FRACTURE DROP %s frame %d: %d of %d pieces had nothing under them\n", m_shared->name.str(),
			(Int)TheGameLogic->getFrame(), count, (Int)boxes.size() ) );
	return count;
}

//-------------------------------------------------------------------------------------------------
/** Moves what moves up to now in fixed steps, once a picture: the debris, the fall, the bake. */
//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::step( Real now )
{
	if( m_now < 0.0f || now < m_now )
		m_now = now;
	if( now - m_now > MAX_STEPS * STEP )
		m_now = now - MAX_STEPS * STEP;		// a long look away: the gap before the last two seconds is dropped
	const Real elapsed = now - m_now;
	const Int steps = (Int)( elapsed / STEP );
	for( Int s = 0; s <= steps; ++s )
	{
		const Real at = s < steps ? m_now + STEP : now;
		const Real dt = at - m_now;
		for( size_t i = 0; i < m_moving.size(); ++i )
		{
			Moving &m = m_moving[i];
			if( m.track )
				stepTrack( m, at );
			else if( m.staged )
				stepStaged( m, at );
			else
				stepFall( m, dt, at );
		}
		m_now = at;
	}
	// knocked out debris lies a while, then goes into the ground and is gone
	size_t kept = 0;
	for( size_t i = 0; i < m_moving.size(); ++i )
	{
		Moving &m = m_moving[i];
		const Real lies = m.sinks ? SINKER_LIES : m.blown ? BLAST_DEBRIS_LIES : DEBRIS_LIES;
		if( m.fromHit && m.restedAt >= 0.0f && now - m.restedAt > lies )
		{
			const Fracture::Fragment &f = m_shared->asset.fragments[m.fragment];
			// where the frame burns it away it stays where it lies (drawGeometry, burnShare)
			const Bool burns = RenderEffects::DissolveAvailable();
			const Real sunk = ( now - m.restedAt - lies ) / ( burns ? DEBRIS_BURNS : DEBRIS_SINKS );
			if( sunk >= 1.0f )
				continue;
			if( !burns )
				m.pos.Z -= ( f.boxMax[2] - f.boxMin[2] + 1.0f ) * elapsed / DEBRIS_SINKS;
		}
		m_moving[kept++] = m;
	}
	m_moving.resize( kept );
	if( isAsh() && !m_settled )
	{
		if( ashGone() < 1.0f )
			return;
		m_standing.assign( m_standing.size(), 0 );
		m_present = m_standing;
		m_settled = m_dirty = TRUE;
	}
	if( m_collapsing && !m_settled )
	{
		Bool settled = TRUE;
		for( size_t i = 0; i < m_moving.size() && settled; ++i )
			settled = m_moving[i].fromHit || m_moving[i].restedAt >= 0.0f;
		const Real track = m_collapse ? (Real)m_collapse->frames / (Real)m_collapse->fps : 0.0f;
		const Bool late = now - m_deathTime > track + FALL_SECONDS;
		if( !m_dropped && ( settled || late ) )
		{
			// every piece at rest (a track at its last key or handed off to a fall that landed), or the
			// time is up: what has nothing under it drops, and the ruin waits for it unless time is up
			m_dropped = TRUE;
			if( dropUnsupported( now, TRUE ) > 0 )
				settled = FALSE;
		}
		m_settled = settled || late;
	}
}

//-------------------------------------------------------------------------------------------------
/** The standing index buffers: what still stands, by the bone it rides on and by material, or once
	baked the whole ruin by material. */
//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::rebuild( void )
{
	m_dirty = FALSE;
	++m_shownVersion;
	m_groups.clear();
	const std::vector<unsigned char> &shown = m_ruin ? m_present : m_standing;
	const size_t slots = m_ruin ? 1 : m_shared->boneNames.size();
	const size_t materials = m_shared->asset.materials.size();
	for( size_t c = 0; c < m_shared->chunks.size(); ++c )
	{
		const Chunk &chunk = m_shared->chunks[c];
		DX8IndexBufferClass::WriteLockClass lock( m_standingIndices[c] );
		unsigned short *ib = lock.Get_Index_Array();
		if( ib == NULL )
			continue;
		unsigned at = 0;
		for( size_t slot = 0; slot < slots; ++slot )
		{
			for( unsigned short m = 0; m < materials; ++m )
			{
				const unsigned start = at;
				for( size_t i = 0; i < shown.size(); ++i )
				{
					if( !shown[i] || m_shared->chunkOf[i] != c || ( !m_ruin && m_shared->slotOf[i] != slot ) )
						continue;
					const std::vector<Range> &ranges = m_shared->ranges[i];
					for( size_t r = 0; r < ranges.size(); ++r )
						if( ranges[r].material == m )
						{
							memcpy( ib + at, &chunk.indices[ranges[r].start], ranges[r].count * sizeof( unsigned short ) );
							at += ranges[r].count;
						}
				}
				if( at > start )
				{
					Group g = { (unsigned)c, (unsigned)slot, start, at - start, m };
					m_groups.push_back( g );
				}
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** The settled collapse, once: every fragment left is written where it came to rest, in the model's
	space, so the ruin draws like the standing structure did. */
//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::bakeRuin( void )
{
	const Fracture::Asset &a = m_shared->asset;
	std::vector<Matrix3D> local( a.fragments.size(), Matrix3D( true ) );
	Matrix3D rootInverse;
	m_root.Get_Orthogonal_Inverse( rootInverse );
	computeSlots();
	for( size_t i = 0; i < a.fragments.size(); ++i )
		if( m_standing[i] )
			local[i] = rootInverse * fragmentWorld( (unsigned)i );
	for( size_t k = 0; k < m_moving.size(); ++k )
		if( !m_moving[k].fromHit && m_moving[k].restZ != NO_REST_Z )
			m_moving[k].pos.Z = m_moving[k].restZ;		// the time ran out on its way down: where it was going
	const Int unsupported = dropUnsupported( m_now, FALSE );
	size_t kept = 0;
	for( size_t k = 0; k < m_moving.size(); ++k )
	{
		Moving &m = m_moving[k];
		if( m.fromHit )
		{
			m_moving[kept++] = m;
			continue;
		}
		local[m.fragment] = rootInverse * movingWorld( m );
	}
	m_moving.resize( kept );
	m_ruinPose = local;
	// how far the ruin spread, centroids out from the middle, against the standing structure's
	// and how high it lies: the top of each piece's box over the model's foot
	std::vector<Real> lies, tops;
	Real stood = 0.0f;
	for( size_t i = 0; i < a.fragments.size(); ++i )
	{
		if( !m_present[i] )
			continue;
		const Fracture::Fragment &f = a.fragments[i];
		const Vector3 c = local[i] * Vector3( f.centroid[0], f.centroid[1], f.centroid[2] );
		lies.push_back( sqrtf( c.X * c.X + c.Y * c.Y ) );
		stood = std::max( stood, sqrtf( f.centroid[0] * f.centroid[0] + f.centroid[1] * f.centroid[1] ) );
		Real top = -1e30f;
		for( Int corner = 0; corner < 8; ++corner )
			top = std::max( top, ( local[i] * Vector3( corner & 1 ? f.boxMax[0] : f.boxMin[0], corner & 2 ? f.boxMax[1] : f.boxMin[1],
				corner & 4 ? f.boxMax[2] : f.boxMin[2] ) ).Z );
		tops.push_back( top );
	}
	std::sort( lies.begin(), lies.end() );
	std::sort( tops.begin(), tops.end() );
	if( !lies.empty() )
		DEBUG_LOG( ( "FRACTURE RUIN %s frame %d: %d pieces lie within %.1f of the middle, 95%% within %.1f; standing, within %.1f; "
			"heap top %.1f, half under %.1f, 95%% under %.1f, the structure %.1f tall; %d with nothing under them\n",
			m_shared->name.str(), (Int)TheGameLogic->getFrame(), (Int)lies.size(), lies.back(), lies[( lies.size() * 95 ) / 100], stood,
			tops.back(), tops[tops.size() / 2], tops[( tops.size() * 95 ) / 100], a.boxMax[2], unsupported ) );
	for( size_t c = 0; c < m_shared->chunks.size(); ++c )
	{
		DX8VertexBufferClass *vb = NEW_REF( DX8VertexBufferClass, ( DX8_FVF_XYZNUV1, (unsigned short)m_shared->chunks[c].vertexCount ) );
		{
			DX8VertexBufferClass::WriteLockClass lock( vb );
			VertexFormatXYZNUV1 *v = (VertexFormatXYZNUV1 *)lock.Get_Vertex_Array();
			for( size_t i = 0; v && i < a.fragments.size(); ++i )
			{
				if( m_shared->chunkOf[i] != c )
					continue;
				const Fracture::Fragment &f = a.fragments[i];
				for( unsigned k = 0; k < f.vertices; ++k )
				{
					const Fracture::Vertex &src = a.vertices[f.firstVertex + k];
					const Vector3 p = local[i] * Vector3( src.pos[0], src.pos[1], src.pos[2] );
					Vector3 n;
					Matrix3D::Rotate_Vector( local[i], Vector3( src.normal[0], src.normal[1], src.normal[2] ), &n );
					VertexFormatXYZNUV1 &dst = v[m_shared->baseVertex[i] + k];
					dst.x = p.X; dst.y = p.Y; dst.z = p.Z;
					dst.nx = n.X; dst.ny = n.Y; dst.nz = n.Z;
					dst.u1 = src.uv[0];
					dst.v1 = 1.0f - src.uv[1];
				}
			}
		}
		m_ruinVertices.push_back( vb );
	}
	m_ruin = TRUE;
	m_dirty = TRUE;
}

//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::beforeRender( void )
{
	if( m_drawable )
	{
		const ModelConditionFlags &flags = m_drawable->getModelConditionFlags();
		m_damagedLook = flags.test( MODELCONDITION_DAMAGED ) || flags.test( MODELCONDITION_REALLY_DAMAGED ) || flags.test( MODELCONDITION_RUBBLE );
	}
	if( m_dirty )
		rebuild();
}

//-------------------------------------------------------------------------------------------------
/** Every frame, on the screen or off it, so a fall nobody watched lands at its own time and its dust
	rises then, not when the camera comes back. */
//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::tick( void )
{
	if( m_moving.empty() && m_dust.empty() && ( !m_collapsing || m_ruin ) )
		return;		// nothing moves, and no repair's dust to raise
	step( gameSeconds() );
	if( m_settled && !m_ruin )
		bakeRuin();
	if( !m_dust.empty() && TheParticleSystemManager )
	{
		const ParticleSystemTemplate *dust = TheParticleSystemManager->findTemplate( DUST_SYSTEM );
		for( size_t i = 0; dust && i < m_dust.size(); ++i )
		{
			ParticleSystem *sys = TheParticleSystemManager->createParticleSystem( dust );
			if( sys )
			{
				const Coord3D at = { m_dust[i].X, m_dust[i].Y, floorAt( m_dust[i] ) };
				sys->setPosition( &at );
			}
		}
	}
	m_dust.clear();
}

//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::orphan( void )
{
	m_drawable = NULL;
	m_modelDraw = NULL;				// the drawable's module, going with it
	Set_User_Data( NULL );		// the drawable's info goes with it: the scene draws this as plain scenery
	Set_Collision_Type( 0 );	// and nothing picks it
}

//-------------------------------------------------------------------------------------------------
/** An orphan's, at the render's sync point, where the partition may be asked.  With no object it has no
	shroud of its own: it is shown where this player sees its ground, dimmed as a ghost is in the fog
	where he saw it, and not at all where it fell out of his sight. */
//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::walkRuin( void )
{
	const Real TOUCH_SHARE = 0.6f;		// of what the building covered: driving past a corner is not driving through
	const Real TOUCH_HEIGHT = 10.0f;
	if( !Is_In_Scene() )
		return;			// the map was reset under it, and orphanTick lets it go
	const Fracture::Asset &a = m_shared->asset;
	const Vector3 middle = m_root * Vector3( ( a.boxMin[0] + a.boxMax[0] ) * 0.5f, ( a.boxMin[1] + a.boxMax[1] ) * 0.5f, 0.0f );
	const Coord3D ground = { middle.X, middle.Y, middle.Z };
	if( m_ruin && m_moving.empty() && m_wreck.takeProbe( TheGameLogic->getFrame(), 0 ) )
	{
		const GeometryInfo footprint( GEOMETRY_BOX, FALSE, TOUCH_HEIGHT, max( 1.0f, ( a.boxMax[0] - a.boxMin[0] ) * 0.5f * TOUCH_SHARE ),
			max( 1.0f, ( a.boxMax[1] - a.boxMin[1] ) * 0.5f * TOUCH_SHARE ) );
		m_wreck.probe( ground, m_root.Get_Z_Rotation(), footprint );
	}
	const Int viewer = TheObserverCamera.getShroudPlayerIndex();
	const ObjectShroudStatus sight = KeptWreck::getSight( viewer, ground );
	m_fate = m_wreck.look( viewer, sight );
	Set_Hidden( !m_wreck.isShown( sight ) );
	Set_User_Data( sight == OBJECTSHROUD_FOGGED ? &m_fogInfo : NULL );
}

//-------------------------------------------------------------------------------------------------
Bool FractureRenderObjClass::orphanTick( void )
{
	const Real now = gameSeconds();
	if( !Is_In_Scene() || now < m_deathTime - COLLAPSE_DELAY - 1.0f )
		return FALSE;		// the map was reset under it, or its clock is a new game's
	tick();
	if( !m_ruin )
		return TRUE;
	if( m_ruinAt < 0.0f || !m_moving.empty() )
	{
		// and the clock waits for what a blast threw to lie and sink, or it goes with the ruin mid-lie
		m_ruinAt = now;
		m_ruinRoot = m_root;
	}
	if( m_fall == TANK_SKIN_FALLS_TO_ASH && m_moving.empty() )
		return FALSE;		// the wind took it all
	const Bool burns = RenderEffects::DissolveAvailable();
	// one that stays (KeptWreck.h) has lain its time already, and goes when something takes it
	if( burns && KeptWreck::areKept() && m_ruinBurn < 0.0f && m_moving.empty() )
	{
		if( m_fate == KeptWreck::GONE )
			return FALSE;
		const Real laidDown = now - ORPHAN_RUIN_LIES;
		m_ruinAt = m_fate == KeptWreck::STAYS ? laidDown : min( m_ruinAt, laidDown );
	}
	const Real sunk = ( now - m_ruinAt - ORPHAN_RUIN_LIES ) / ( burns ? ORPHAN_RUIN_BURNS : ORPHAN_RUIN_SINKS );
	if( sunk >= 1.0f )
	{
		DEBUG_LOG( ( "FRACTURE RUIN GONE %s frame %d: settled at %.1f game seconds, %s\n", m_shared->name.str(),
			(Int)TheGameLogic->getFrame(), m_ruinAt, burns ? "burned away" : "sunk away" ) );
		return FALSE;
	}
	if( sunk > 0.0f && burns )
	{
		// burns away where it lies, with a wisp of smoke off it as it starts
		if( m_ruinBurn < 0.0f && TheParticleSystemManager )
		{
			const ParticleSystemTemplate *smoke = TheParticleSystemManager->findTemplate( "ReforgedDissolveSmoke" );
			ParticleSystem *system = smoke ? TheParticleSystemManager->createParticleSystem( smoke ) : NULL;
			if( system )
			{
				const Fracture::Asset &a = m_shared->asset;
				const Vector3 middle = m_ruinRoot * Vector3( ( a.boxMin[0] + a.boxMax[0] ) * 0.5f, ( a.boxMin[1] + a.boxMax[1] ) * 0.5f, a.boxMax[2] * 0.15f );
				Coord3D at, half;
				at.x = middle.X;
				at.y = middle.Y;
				at.z = middle.Z;
				half.x = max( 2.0f, ( a.boxMax[0] - a.boxMin[0] ) * 0.4f );
				half.y = max( 2.0f, ( a.boxMax[1] - a.boxMin[1] ) * 0.4f );
				half.z = 3.0f;
				system->setPosition( &at );
				system->setEmissionVolumeBox( half );
				system->setSizeMultiplier( 1.6f );
				system->setFiniteSystemLifetime( (UnsignedInt)( ORPHAN_RUIN_BURNS * LOGICFRAMES_PER_SECOND ) );
			}
		}
		m_ruinBurn = sunk;
		m_root = m_ruinRoot;
		Set_Transform( m_root );
	}
	else if( sunk > 0.0f )
	{
		m_ruinBurn = -1.0f;
		// into the ground as retail debris goes, deep enough for the highest heap
		m_root = m_ruinRoot;
		m_root.Adjust_Z_Translation( -sunk * ( m_shared->asset.boxMax[2] * 0.5f + 5.0f ) );
		Set_Transform( m_root );
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::applyMaterial( unsigned short m )
{
	TextureClass *texture = m_look[m];
	if( texture == NULL )
		texture = m_damagedLook && m_shared->damaged[m] ? m_shared->damaged[m] : m_shared->textures[m];
	const Bool house = m_houseMaterial && ( m_shared->asset.materials[m].flags & Fracture::MATERIAL_HOUSE );
	DX8Wrapper::Set_Material( house ? m_houseMaterial : m_shared->material );
	DX8Wrapper::Set_Texture( 0, texture );
	DX8Wrapper::Set_Shader( m_shared->shaders[m] );
}

//-------------------------------------------------------------------------------------------------
Real FractureRenderObjClass::burnShare( const Moving &m ) const
{
	const Real lies = m.sinks ? SINKER_LIES : m.blown ? BLAST_DEBRIS_LIES : DEBRIS_LIES;
	if( !m.fromHit || m.restedAt < 0.0f || m_now - m.restedAt <= lies || !RenderEffects::DissolveAvailable() )
		return -1.0f;
	return min( 1.0f, ( m_now - m.restedAt - lies ) / DEBRIS_BURNS );
}

//-------------------------------------------------------------------------------------------------
/** The pieces burning away (a knocked out piece after it has lain, an orphan's ruin at its end) take
	the dissolve over whatever look the drawable wears but the soot and the snow on it, and in the sun's
	map cast until half has gone. */
//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::drawGeometry( Bool materials, Bool caster )
{
	float wornParameters[4];
	const unsigned worn = RenderEffects::RequestedDrawEffect( wornParameters );
	const unsigned burningLook = DRAW_EFFECT_DISSOLVE | ( worn & DRAW_PAINTS );
	const Bool burnDrawn = !caster && RenderEffects::TakesDrawEffect( DRAW_EFFECT_DISSOLVE );
	const float clock = (float)( WW3D::Get_Sync_Time() % 3600000u ) * 0.001f;
	if( m_ruin && m_ruinBurn >= 0.0f )
	{
		// in the sun's map, or where the frame cannot burn it (the mirror, a filter's target), it goes at
		// half; what moves goes with it: a ruin's knocked out pieces have gone before it burns
		if( m_ruinBurn >= 0.5f && ( caster || !burnDrawn ) )
			return;
		if( burnDrawn )
		{
			const float burn[4] = { clock, (float)m_ruinBurn, m_ruinRoot.Get_Z_Translation(),
				(float)max( 1.0f, m_shared->asset.boxMax[2] * 1.1f ) };
			RenderEffects::SetDrawEffect( burningLook, burn );
		}
	}
	const Bool ashDrawn = isAsh() && !caster && RenderEffects::TakesDrawEffect( DRAW_EFFECT_SKIN );
	if( isAsh() && !ashDrawn && ashGone() >= 0.5f )
		return;
	if( ashDrawn )
	{
		float ash[4];
		SkinShader_Pack( clock, SKIN_COVER_ASH, (float)ashGone(), 1.0f, m_root.Get_Z_Translation(), REAL_TO_INT_CEIL( m_shared->asset.boxMax[2] ), 0, ash );
		RenderEffects::SetDrawEffect( DRAW_EFFECT_SKIN, ash );
	}
	unsigned lastChunk = 0xFFFFFFFF;
	for( size_t g = 0; g < m_groups.size(); ++g )
	{
		const Group &group = m_groups[g];
		const Chunk &chunk = m_shared->chunks[group.chunk];
		if( !m_ruin && m_slotHidden[group.slot] )
			continue;
		if( group.chunk != lastChunk )
		{
			lastChunk = group.chunk;
			DX8Wrapper::Set_Vertex_Buffer( m_ruin ? m_ruinVertices[group.chunk] : chunk.vertices );
			DX8Wrapper::Set_Index_Buffer( m_standingIndices[group.chunk], 0 );
		}
		DX8Wrapper::Set_Transform( D3DTS_WORLD, m_ruin ? m_root : m_slotWorld[group.slot] );
		if( materials )
			applyMaterial( group.material );
		DX8Wrapper::Draw_Triangles( (unsigned short)group.start, (unsigned short)( group.count / 3 ), 0, (unsigned short)chunk.vertexCount );
	}
	if( ashDrawn || ( m_ruin && m_ruinBurn >= 0.0f && burnDrawn ) )
		RenderEffects::SetDrawEffect( worn, wornParameters );
	// what moves, a fragment at a time
	const Fracture::Asset &a = m_shared->asset;
	lastChunk = 0xFFFFFFFF;
	for( size_t k = 0; k < m_moving.size(); ++k )
	{
		const Moving &m = m_moving[k];
		const Real burned = burnShare( m );
		if( burned >= 0.5f && ( caster || !burnDrawn ) )
			continue;
		const unsigned c = m_shared->chunkOf[m.fragment];
		const Chunk &chunk = m_shared->chunks[c];
		if( c != lastChunk )
		{
			lastChunk = c;
			DX8Wrapper::Set_Vertex_Buffer( chunk.vertices );
			DX8Wrapper::Set_Index_Buffer( chunk.all, 0 );
		}
		const Fracture::Fragment &f = a.fragments[m.fragment];
		const Vector3 centroid( f.centroid[0], f.centroid[1], f.centroid[2] );
		const Bool burning = burned >= 0.0f && burnDrawn;
		if( burning )
		{
			const float tall = f.boxMax[2] - f.boxMin[2];
			const float burn[4] = { clock, (float)burned, m.pos.Z - tall * 0.5f, max( 1.0f, tall ) };
			RenderEffects::SetDrawEffect( burningLook, burn );
		}
		DX8Wrapper::Set_Transform( D3DTS_WORLD, Matrix3D( m.rot, m.pos - m.rot * centroid ) );
		const std::vector<Range> &ranges = m_shared->ranges[m.fragment];
		for( size_t r = 0; r < ranges.size(); ++r )
		{
			if( materials )
				applyMaterial( ranges[r].material );
			DX8Wrapper::Draw_Triangles( (unsigned short)ranges[r].start, (unsigned short)( ranges[r].count / 3 ),
				(unsigned short)m_shared->baseVertex[m.fragment], (unsigned short)f.vertices );
		}
		if( burning )
			RenderEffects::SetDrawEffect( worn, wornParameters );
	}
}

//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::Render( RenderInfoClass &rinfo )
{
	// the scene leaves out a drawable the shroud fully hides (its ghost draws the model as last seen)
	// and shades a fogged one with its shroud pass, so the fragments are shown exactly as the model was
	const CostTimer timer;
	step( gameSeconds() );		// between ticks, so the fall is as smooth as the frame
	if( m_dirty )
		rebuild();		// a hit after the last draw module pass: the model is hidden already
	computeSlots();
	if( rinfo.light_environment )
		DX8Wrapper::Set_Light_Environment( rinfo.light_environment );
	DX8Wrapper::Set_Material( m_shared->material );
	DX8Wrapper::Set_Texture( 1, NULL );
	if( ( rinfo.Current_Override_Flags() & RenderInfoClass::RINFO_OVERRIDE_ADDITIONAL_PASSES_ONLY ) == 0 )
	{
		// the EMP's, the outage's and the reveal's look on the Direct3D 11 frame, as a mesh takes it
		static const float NO_EFFECT[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		// the scene takes an orphan for plain scenery and puts no soot or snow on it
		const unsigned paint = m_drawable ? 0 : shaderPaint( NULL, *this );
		SunShadow::SetCasterEffect( DX8Wrapper::_Get_D3D_Device(), rinfo.drawEffect | paint, rinfo.drawEffectParameters );
		drawGeometry( TRUE );
		SunShadow::SetCasterEffect( DX8Wrapper::_Get_D3D_Device(), 0, NO_EFFECT );
	}
	// the shroud's and the heat vision's passes, over the same triangles, with the drawable's opacity and
	// glow on them as a mesh takes them (MeshClass::Render)
	for( Int i = 0; i < rinfo.Additional_Pass_Count(); ++i )
	{
		MaterialPassClass *pass = rinfo.Peek_Additional_Pass( i );
		VertexMaterialClass *material = pass->Peek_Material();
		const Bool opacity = material && rinfo.materialPassAlphaOverride != 1.0f;
		const Bool emissive = material && rinfo.materialPassEmissiveOverride != 1.0f;
		const float oldOpacity = material ? material->Get_Opacity() : 1.0f;
		Vector3 oldEmissive( 0, 0, 0 );
		if( material )
			material->Get_Emissive( &oldEmissive );
		if( opacity )
			material->Set_Opacity( rinfo.materialPassAlphaOverride );
		if( emissive )
			material->Set_Emissive( rinfo.materialPassEmissiveOverride * oldEmissive );
		pass->Install_Materials();
		drawGeometry( FALSE );
		pass->UnInstall_Materials();
		if( opacity )
			material->Set_Opacity( oldOpacity );
		if( emissive )
			material->Set_Emissive( oldEmissive );
	}
	drawGarrison( rinfo );
}

//-------------------------------------------------------------------------------------------------
Bool FractureRenderObjClass::castsShadow( void )
{
	if( !Is_In_Scene() || ( m_drawable && m_drawable->isDrawableEffectivelyHidden() ) )
		return FALSE;
	if( m_drawable == NULL && Is_Hidden() )
		return FALSE;		// an orphan casts while it lies in sight (walkRuin)
	// by the model's own rule: in the fog the ghost's picture casts a building's shadow, not this
	return m_modelDraw == NULL || !m_modelDraw->isShadowHiddenByShroud();
}

//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::renderCaster( RenderInfoClass &sunInfo )
{
	if( !castsShadow() )
		return;
	const CostTimer timer;
	step( gameSeconds() );		// off the screen the debris still falls, and so does its shadow
	if( m_dirty )
		rebuild();
	computeSlots();
	DX8Wrapper::Set_Material( m_shared->material );
	DX8Wrapper::Set_Texture( 1, NULL );
	drawGeometry( TRUE, TRUE );
}

//-------------------------------------------------------------------------------------------------
/** One fragment's silhouette from the sun, by W3DShadowGeometry's rules: a triangle faces the sun when
	its normal points against the light's way, an edge between a lit and an unlit triangle, or an open
	edge of a lit one, is wound as the lit triangle winds it and pushed away from the sun until it is
	under the lowest ground of the map.  Four corners an edge, drawn as constructVolume's two triangles. */
//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::addVolume( std::vector<Vector3> &out, unsigned fragment, const Matrix3D &world, const Vector3 &toward, Real floorZ )
{
	const Fracture::Asset &a = m_shared->asset;
	const Fracture::Fragment &f = a.fragments[fragment];
	const Fracture::Vertex *v = &a.vertices[f.firstVertex];
	Vector3 local;
	Matrix3D::Inverse_Rotate_Vector( world, toward, &local );
	static std::vector<unsigned char> lit;
	lit.resize( f.triangles );
	for( unsigned t = 0; t < f.triangles; ++t )
		lit[t] = Vector3::Dot_Product( m_shared->faceNormal[f.firstTriangle + t], local ) < 0.0f ? 1 : 0;
	const Real reach = toward.Z < -VOLUME_LOWEST_SUN ? 1.0f / -toward.Z : VOLUME_REACH;
	for( unsigned e = m_shared->firstEdge[fragment]; e < m_shared->firstEdge[fragment + 1]; ++e )
	{
		const VolumeEdge &edge = m_shared->edges[e];
		const Bool left = lit[edge.left - f.firstTriangle] != 0;
		const Bool right = edge.right >= 0 && lit[edge.right - f.firstTriangle] != 0;
		unsigned short from, to;
		if( left && !right )
		{
			from = edge.a;
			to = edge.b;
		}
		else if( right && !left )
		{
			from = edge.b;
			to = edge.a;
		}
		else
			continue;
		const Vector3 p0 = world * Vector3( v[from].pos[0], v[from].pos[1], v[from].pos[2] );
		const Vector3 p1 = world * Vector3( v[to].pos[0], v[to].pos[1], v[to].pos[2] );
		out.push_back( p0 );
		out.push_back( p1 );
		out.push_back( p0 + toward * WWMath::Clamp( ( p0.Z - floorZ ) * reach, 0.0f, VOLUME_REACH ) );
		out.push_back( p1 + toward * WWMath::Clamp( ( p1.Z - floorZ ) * reach, 0.0f, VOLUME_REACH ) );
	}
}

//-------------------------------------------------------------------------------------------------
/** Where the fragments cast stencil volumes, the whole model's own volume, standing on under its hidden
	model, goes the moment they stand in: at the first hit, seen or not, and again at the top of every
	stencil pass before any caster queues its volume (holdModelVolumes).
	Only the volume: the patch under the footprint stays until the fall.  The options can change, so the
	answer is asked again each time; an orphan keeps its last. */
//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::holdModelVolume( void )
{
	if( m_drawable == NULL )
		return;
	m_castsVolume = castsVolumeWhole( m_drawable );
	if( !m_castsVolume || ( TheGlobalData->m_shadowMapOnly && SunShadow::OwnsSceneShadows( DX8Wrapper::_Get_D3D_Device() ) ) )
		return;		// the sun's map alone: the hidden model is in no shadow pass
	if( m_modelDraw )
		m_modelDraw->holdShadowOff();
}

//-------------------------------------------------------------------------------------------------
/** The stencil volumes (-d3d9, Classic), the casters the sun's map has in renderCaster: whatever is
	drawn, standing, falling or lying, at the pose it is drawn in.  Built again only when that pose, the
	sun or the set shown moved, and every picture while anything falls. */
//-------------------------------------------------------------------------------------------------
void FractureRenderObjClass::renderVolumes( Bool build )
{
	if( build )
	{
		const CostTimer timer;
		if( !m_castsVolume || !castsShadow() || TheW3DShadowManager == NULL || TheTerrainRenderObject == NULL )
		{
			m_volumes.clear();
			m_volumeKeys.clear();
			return;
		}
		const Real now = gameSeconds();
		step( now );
		if( m_dirty )
			rebuild();
		computeSlots();
		makeVolumeEdges( *m_shared );
		const Vector3 light = TheW3DShadowManager->getLightPosWorld( 0 );
		Vector3 toward = m_root.Get_Translation() - light;
		if( toward.Length2() < 1e-6f )
			toward.Set( 0.0f, 0.0f, -1.0f );
		toward.Normalize();
		const Real floorZ = TheTerrainRenderObject->getMinHeight() - VOLUME_UNDER_GROUND;
		// what stands, one volume a bone (the ruin: one), each built again only when its key moved, so a
		// turning gun rebuilds its own fragments and no others
		const size_t slots = m_ruin ? 1 : m_slotWorld.size();
		m_volumes.resize( slots + 1 );
		m_volumeKeys.resize( slots + 1 );
		const std::vector<unsigned char> &shown = m_ruin ? m_present : m_standing;
		static std::vector<Real> key;
		for( size_t s = 0; s <= slots; ++s )
		{
			key.clear();
			key.push_back( light.X );
			key.push_back( light.Y );
			key.push_back( light.Z );
			key.push_back( (Real)m_shownVersion );
			key.push_back( m_ruin ? 1.0f : 0.0f );
			key.insert( key.end(), (const Real *)&m_root, (const Real *)&m_root + 12 );
			if( s == slots )
			{
				// what moves, at most once a logic frame's worth of game time: a shadow a frame behind its
				// piece is not seen, a rebuild of every falling piece every picture is
				if( m_moving.empty() )
				{
					m_volumes[s].clear();
					m_volumeKeys[s].clear();
					continue;
				}
				if( m_volumeKeys[s] == key && fabs( now - m_movingVolumeAt ) < VOLUME_MOVING_STEP )
					continue;
				m_movingVolumeAt = now;
				m_volumeKeys[s] = key;
				m_volumes[s].clear();
				for( size_t k = 0; k < m_moving.size(); ++k )
					addVolume( m_volumes[s], m_moving[k].fragment, movingWorld( m_moving[k] ), toward, floorZ );
				continue;
			}
			if( !m_ruin )
			{
				key.insert( key.end(), (const Real *)&m_slotWorld[s], (const Real *)&m_slotWorld[s] + 12 );
				key.push_back( m_slotHidden[s] ? 1.0f : 0.0f );
			}
			if( key == m_volumeKeys[s] )
				continue;
			m_volumeKeys[s] = key;
			m_volumes[s].clear();
			if( !m_ruin && m_slotHidden[s] )
				continue;		// as drawGeometry: the live model hides that bone's meshes
			for( size_t i = 0; i < shown.size(); ++i )
				if( shown[i] && ( m_ruin || m_shared->slotOf[i] == s ) )
					addVolume( m_volumes[s], (unsigned)i, m_ruin ? m_root * m_ruinPose[i] : fragmentWorld( (unsigned)i ), toward, floorZ );
		}
		for( size_t s = 0; s < m_volumes.size(); ++s )
			s_volumeEdges += (Int)( m_volumes[s].size() / 4 );
	}
	if( TheW3DVolumetricShadowManager == NULL )
		return;
	static std::vector<short> indices;
	if( indices.empty() )
	{
		for( Int q = 0; q < VOLUME_EDGES_A_DRAW; ++q )
		{
			const short k = (short)( q * 4 );
			const short quad[6] = { k, (short)( k + 2 ), (short)( k + 1 ), (short)( k + 1 ), (short)( k + 2 ), (short)( k + 3 ) };
			indices.insert( indices.end(), quad, quad + 6 );
		}
	}
	for( size_t s = 0; s < m_volumes.size(); ++s )
	{
		const std::vector<Vector3> &volume = m_volumes[s];
		const size_t edges = volume.size() / 4;
		for( size_t at = 0; at < edges; at += VOLUME_EDGES_A_DRAW )
		{
			const Int count = (Int)std::min( edges - at, (size_t)VOLUME_EDGES_A_DRAW );
			TheW3DVolumetricShadowManager->renderWorldVolume( &volume[at * 4], count * 4, &indices[0], count * 6 );
		}
	}
}

///////////////////////////////////////////////////////////////////////////////////////////////////
// W3DFractureDraw ////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

namespace {
std::vector<W3DFractureDraw *> s_modules;
std::vector<FractureRenderObjClass *> s_orphans;		///< falls whose drawable went at the death, one reference each
}

//-------------------------------------------------------------------------------------------------
void W3DFractureDrawModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	ModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "FractureFile", INI::parseAsciiString, NULL, offsetof( W3DFractureDrawModuleData, m_fractureFile ) },
		{ "GunBones", INI::parseAsciiStringVector, NULL, offsetof( W3DFractureDrawModuleData, m_gunBones ) },
		{ 0, 0, 0, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
W3DFractureDraw::W3DFractureDraw( Thing *thing, const ModuleData *moduleData ) : DrawModule( thing, moduleData ),
	m_fracture( NULL ), m_loadedWay( -1 ), m_loaded( FALSE ), m_diedInPlay( FALSE )
{
	if( !TheGlobalData->m_headless )		// nothing is drawn: no hit needs to reach it
		getDrawable()->setTakesImpacts();
}

//-------------------------------------------------------------------------------------------------
/** A drawable made in a tick builds its modules on the logic thread, so the list of the fractured
	ones is written only where the fragments are made and freed, on the main thread (a drawable that
	dies in a tick is deleted at the flush). */
//-------------------------------------------------------------------------------------------------
W3DFractureDraw::~W3DFractureDraw( void )
{
	if( m_fracture )
	{
		s_modules.erase( std::remove( s_modules.begin(), s_modules.end(), this ), s_modules.end() );
		if( m_fracture->isCollapsing() && TheGameLogic && !TheGameLogic->isClearingGameData() )
		{
			// a structure whose object goes at its death (DestroyDie) takes its drawable with it in
			// the same flush: the fall it started keeps the reference and finishes alone
			m_fracture->orphan();
			s_orphans.push_back( m_fracture );
			m_fracture = NULL;
			return;
		}
		m_fracture->Remove();
		REF_PTR_RELEASE( m_fracture );
	}
}

//-------------------------------------------------------------------------------------------------
void W3DFractureDraw::forgetLoadedHoles( void )
{
	m_loadedStanding.clear();
	m_loadedWay = -1;
	m_loadedKnocked.clear();
	m_loadedKnockedAt.clear();
}

//-------------------------------------------------------------------------------------------------
void W3DFractureDraw::doDrawModule( const Matrix3D *transformMtx )
{
	Drawable *draw = getDrawable();
	// EA's collapsing high rises trade the first state for the second once they are down
	const Bool rubble = draw->getModelConditionFlags().test( MODELCONDITION_RUBBLE )
		|| draw->getModelConditionFlags().test( MODELCONDITION_POST_COLLAPSE );
	// down before the match began, or in a save that kept no fragments of it: that ruin's own model stays
	if( m_fracture == NULL && ( ( rubble && m_diedInPlay ) || !m_loadedStanding.empty() ) && makeFracture() )
	{
		// a load's holes, or dead without a hit that reached the client (a kill with no blast): a fall the
		// client saw before a load is over, any other plays
		m_fracture->restore( m_loadedStanding, m_loadedWay, m_loadedKnocked, m_loadedKnockedAt );
		if( rubble )
			m_fracture->collapse( m_loaded );
	}
	forgetLoadedHoles();
	if( m_fracture == NULL )
		return;
	// Sold after a hit: the model takes the sale down as it would have, holes and debris gone.  Or whole
	// again, a hit that knocked nothing out or a repair that put the last fragment back: the model draws
	// the same picture for a sixth of the triangles and no tick, where a structure kept in fragments
	// for the rest of the match was what slowed a long one down (v4.5.0 reports).  The next hit makes
	// the fragments again from the set the load read.
	const Bool sold = !m_fracture->isCollapsing() && underConstruction( draw );
	if( sold || ( !rubble && m_fracture->isWhole() ) )
	{
		if( !sold )
			DEBUG_LOG( ( "FRACTURE HANDS BACK frame %d: whole again, the model draws it\n", (Int)TheGameLogic->getFrame() ) );
		m_fracture->standDown();
		s_modules.erase( std::remove( s_modules.begin(), s_modules.end(), this ), s_modules.end() );
		m_fracture->Remove();
		REF_PTR_RELEASE( m_fracture );
		return;
	}
	m_fracture->follow();
	if( rubble )
		m_fracture->collapse( FALSE );
	if( m_fracture->isCollapsing() && !SunShadow::OwnsSceneShadows( DX8Wrapper::_Get_D3D_Device() ) )
	{
		// fallen, under the stencil volumes (-d3d9, Classic): no standing model's shadow and no patch
		// under a footprint nothing stands on
		for( DrawModule **dm = draw->getDrawModulesNonDirty(); *dm; ++dm )
			if( (*dm)->getObjectDrawInterface() )
				(*dm)->setShadowsEnabled( FALSE );
	}
	m_fracture->holdModelVolume();
	m_fracture->beforeRender();
}

//-------------------------------------------------------------------------------------------------
/** The fragments in the model's place, from its pose now.  FALSE with nothing drawn, no art, the
	Buildings Break option off, or the building not finished (underConstruction).  The draw they stand in
	for is picked here, once. */
Bool W3DFractureDraw::makeFracture( void )
{
	if( m_fracture )
		return TRUE;
	if( !TheGlobalData->m_structureCollapse || TheGlobalData->m_headless || W3DDisplay::m_3DScene == NULL || W3DDisplay::m_assetManager == NULL || underConstruction( getDrawable() ) )
		return FALSE;
	const W3DFractureDrawModuleData *data = getW3DFractureDrawModuleData();
	Shared *shared = sharedFor( getDrawable()->getTemplate(), data );
	W3DModelDraw *modelDraw = shared ? pickModelDraw( getDrawable(), *shared ) : NULL;
	RenderObjClass *model = modelDraw ? modelDraw->getRenderObject() : NULL;
	if( model == NULL )
		return FALSE;
	m_fracture = NEW_REF( FractureRenderObjClass, ( shared, getDrawable(), modelDraw, data->m_gunBones.empty() ? shared->gunBones : data->m_gunBones ) );
	m_fracture->follow();
	// what the swap trades: the fragments have one level, the model may have been drawing a coarser one
	const Bool levels = model->Class_ID() == RenderObjClass::CLASSID_HLOD;
	DEBUG_LOG( ( "FRACTURE TAKES OVER %s frame %d: the model drew level %d of %d, %d triangles; the fragments draw %d\n",
		shared->name.str(), (Int)TheGameLogic->getFrame(), levels ? ( (HLodClass *)model )->Get_LOD_Level() + 1 : 1,
		levels ? ( (HLodClass *)model )->Get_LOD_Count() : 1, model->Get_Num_Polys(), (Int)shared->asset.triangles.size() ) );
	W3DDisplay::m_3DScene->Add_Render_Object( m_fracture );
	s_modules.push_back( this );
	m_fracture->holdModelVolume();		// an off-screen first hit included
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** The load reads or cuts every fracture set the match can need and pins it until a load that cannot:
	the sets of the structures on the map and of every structure the seated sides build.  Made on the
	first hit instead, a set was a file, a model, vertex buffers and textures in the middle of a fight,
	and a structure handed back whole (doDrawModule) would have made its set again at the next hit.  The
	civilian player's side is no reason: it owns every house of every map.  One walk of the templates a
	load, whichever fractured drawable asks first.  With Buildings Break off nothing is read, and what the
	last match pinned goes.
	ponytail: turned on in the middle of a match, each set is made at its first hit, 15 to 80 ms of one
	frame; walk here again from the option if players feel it. */
//-------------------------------------------------------------------------------------------------
void W3DFractureDraw::preloadAssets( TimeOfDay timeOfDay )
{
	if( TheGlobalData->m_headless || W3DDisplay::m_assetManager == NULL || s_preloadWalked )
		return;
	s_preloadWalked = TRUE;
	const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
	std::set<const ThingTemplate *> asked;
	std::vector<const ThingTemplate *> buildings;
	for( Drawable *draw = TheGameClient->firstDrawable(); draw; draw = draw->getNextDrawable() )
		if( asked.insert( draw->getTemplate() ).second )
			buildings.push_back( draw->getTemplate() );
	for( const ThingTemplate *t = TheThingFactory->firstTemplate(); t; t = t->friend_getNextTemplate() )
	{
		Bool seated = FALSE;
		for( Int p = 0; p < ThePlayerList->getPlayerCount() && !seated; ++p )
		{
			const Player *player = ThePlayerList->getNthPlayer( p );
			seated = player->isPlayableSide() && player->getSide().compareNoCase( t->getDefaultOwningSide() ) == 0;
		}
		if( seated && asked.insert( t ).second )
			buildings.push_back( t );
	}
	if( !TheGlobalData->m_structureCollapse )
		buildings.clear();
	std::set<const Shared *> wanted;
	std::vector<Loading> loads;
	for( size_t b = 0; b < buildings.size(); ++b )
	{
		const ModuleInfo &info = buildings[b]->getDrawModuleInfo();
		for( Int i = 0; i < info.getCount(); ++i )
		{
			if( info.getNthName( i ).compareNoCase( "W3DFractureDraw" ) != 0 )
				continue;
			wanted.insert( findOrBegin( buildings[b], (const W3DFractureDrawModuleData *)info.getNthData( i ), loads ) );
			LoadScreen::pump();
		}
	}
	const std::chrono::steady_clock::time_point begun = std::chrono::steady_clock::now();
	finishLoads( loads );
	Int pinned = 0;
	// a set the last match pinned and this one cannot need goes
	for( size_t i = 0; i < s_shared.size(); ++i )
	{
		Shared *s = s_shared[i];
		const Bool isWanted = s->ok && wanted.count( s ) != 0;
		pinned += isWanted;
		if( isWanted == s->pinned )
			continue;
		s->pinned = isWanted;
		s->users += isWanted ? 1 : -1;
	}
	freeUnusedShared();
	DEBUG_LOG( ( "FRACTURE PRELOAD: %d sets held for this match in %.0f ms, %.0f of them opening models\n", pinned,
		std::chrono::duration<double, std::milli>( std::chrono::steady_clock::now() - start ).count(),
		std::chrono::duration<double, std::milli>( begun - start ).count() ) );
}

//-------------------------------------------------------------------------------------------------
void W3DFractureDraw::setFullyObscuredByShroud( Bool fullyObscured )
{
	// the fragments ask the model's draw at each picture: it keeps the rule of whose shadow stays
}

//-------------------------------------------------------------------------------------------------
/** The first hit makes the fragments and takes the model's place in the scene; a radius below zero
	makes them without a hole (the death). */
//-------------------------------------------------------------------------------------------------
void W3DFractureDraw::reactToImpact( const Coord3D &pos, Real radius, const Coord3D *source, DamageType damageType )
{
	// Buildings Break off.  Before the death is noted, and with a save's holes dropped, or what fell while it
	// was off would stand up and fall again as the option came on; what already stands in fragments stays
	if( !TheGlobalData->m_structureCollapse && m_fracture == NULL )
	{
		forgetLoadedHoles();
		return;
	}
	// a hit while it stands whole that could not knock even the smallest fragment out (hit's budget, the
	// share of health lost): no fragments made only to hand the model back the same frame
	const Object *hitObj = getDrawable()->getObject();
	const Bool isAlive = hitObj != NULL && !hitObj->isEffectivelyDead();
	if( !isAlive )
		m_diedInPlay = TRUE;
	if( m_fracture == NULL && m_loadedStanding.empty() && radius >= 0.0f && isAlive )
	{
		Shared *shared = sharedFor( getDrawable()->getTemplate(), getW3DFractureDrawModuleData() );
		const BodyModuleInterface *body = hitObj->getBodyModule();
		if( shared != NULL && body != NULL && body->getMaxHealth() > 0.0f )
		{
			const Real lost = WWMath::Clamp( 1.0f - body->getHealth() / body->getMaxHealth(), 0.0f, 1.0f );
			const Real budget = shared->asset.volume * DAMAGE_SHARE * lost;
			Bool any = FALSE;
			for( size_t i = 0; i < shared->asset.fragments.size() && !any; ++i )
				any = shared->asset.fragments[i].volume <= budget;
			if( !any )
				return;
		}
	}
	if( !makeFracture() )
		return;
	if( !m_loadedStanding.empty() )
	{
		m_fracture->restore( m_loadedStanding, m_loadedWay, m_loadedKnocked, m_loadedKnockedAt );		// a hit before the first picture after a load
		forgetLoadedHoles();
	}
	if( source )
		m_fracture->heardFrom( *source );
	// a field's tick (poison, radiation, fire, microwave) comes off a wide middle again and again: it
	// breaks where it lands as any hit does and never throws
	const Bool ticks = damageType == DAMAGE_POISON || damageType == DAMAGE_RADIATION || damageType == DAMAGE_FLAME
		|| damageType == DAMAGE_MICROWAVE || damageType == DAMAGE_HAZARD_CLEANUP || damageType == DAMAGE_STATUS;
	const Bool blast = radius >= BLAST_THROW_RADIUS && !ticks;
	if( blast )
		m_fracture->blasted( pos, radius );
	if( radius >= 0.0f )
		m_fracture->hit( pos, radius, blast );
	// the killing hit starts the fall here, in view or not, so an off-screen death is not kept for the
	// moment the camera comes back.  No object: it was destroyed in the tick that hit it (DestroyDie),
	// the drawable goes right after this work and the fall carries on without it (orphan)
	if( !isAlive )
		m_fracture->collapse( FALSE );
}

//-------------------------------------------------------------------------------------------------
void W3DFractureDraw::updateAll( void )
{
	// a picture of the load screen (LoadScreen::pump draws them between preloads) is still this load
	if( !TheGameLogic->isLoadingMap() )
		s_preloadWalked = FALSE;
	{
		const CostTimer timer;
		for( size_t i = 0; i < s_modules.size(); ++i )
			if( s_modules[i]->m_fracture )
				s_modules[i]->m_fracture->tick();
		size_t kept = 0;
		for( size_t i = 0; i < s_orphans.size(); ++i )
		{
			FractureRenderObjClass *orphan = s_orphans[i];
			if( orphan->orphanTick() )
			{
				s_orphans[kept++] = orphan;
				continue;
			}
			orphan->Remove();
			REF_PTR_RELEASE( orphan );
		}
		s_orphans.resize( kept );
	}
	// once a second while any structure shows its fragments: what they cost the CPU
	const UnsignedInt now = WW3D::Get_Sync_Time();
	if( now - s_costReportStart < COST_REPORT_MS )
		return;
	Int falling = (Int)s_orphans.size();
	for( size_t i = 0; i < s_modules.size(); ++i )
		if( s_modules[i]->m_fracture && s_modules[i]->m_fracture->isCollapsing() )
			++falling;
	if( !s_modules.empty() || !s_orphans.empty() )
		DEBUG_LOG( ( "FRACTURE COST frame %d: %d structures in fragments, %d of them fallen, %.2f ms of CPU in %u ms, %d stencil volume edges\n",
			(Int)TheGameLogic->getFrame(), (Int)( s_modules.size() + s_orphans.size() ), falling, s_costUs / 1000.0, now - s_costReportStart,
			s_volumeEdges ) );
	s_costUs = 0.0;
	s_volumeEdges = 0;
	s_costReportStart = now;
}

//-------------------------------------------------------------------------------------------------
void W3DFractureDraw::takeReadsForRender( void )
{
	for( size_t i = 0; i < s_modules.size(); ++i )
		if( s_modules[i]->m_fracture )
			s_modules[i]->m_fracture->repair();
	Int lying = 0;
	FractureRenderObjClass *oldest = NULL;
	for( size_t i = 0; i < s_orphans.size(); ++i )
	{
		s_orphans[i]->walkRuin();
		if( !s_orphans[i]->isRuinLying() )
			continue;
		++lying;
		if( oldest == NULL )
			oldest = s_orphans[i];
	}
	if( lying > KeptWreck::MOST_RUINS )
		oldest->takeRuin();
}

//-------------------------------------------------------------------------------------------------
void W3DFractureDraw::renderShadowCasters( RenderInfoClass &sunInfo )
{
	for( size_t i = 0; i < s_modules.size(); ++i )
		if( s_modules[i]->m_fracture )
			s_modules[i]->m_fracture->renderCaster( sunInfo );
	for( size_t i = 0; i < s_orphans.size(); ++i )
		s_orphans[i]->renderCaster( sunInfo );
}

//-------------------------------------------------------------------------------------------------
void W3DFractureDraw::holdModelVolumes( void )
{
	for( size_t i = 0; i < s_modules.size(); ++i )
		if( s_modules[i]->m_fracture )
			s_modules[i]->m_fracture->holdModelVolume();
}

//-------------------------------------------------------------------------------------------------
void W3DFractureDraw::renderStencilVolumes( Bool build )
{
	for( size_t i = 0; i < s_modules.size(); ++i )
		if( s_modules[i]->m_fracture )
			s_modules[i]->m_fracture->renderVolumes( build );
	for( size_t i = 0; i < s_orphans.size(); ++i )
		s_orphans[i]->renderVolumes( build );
}

//-------------------------------------------------------------------------------------------------
Bool W3DFractureDraw::stagesCollapse( const Drawable *draw )
{
	static const NameKeyType key = NAMEKEY( "W3DFractureDraw" );
	for( const DrawModule **dm = draw->getDrawModules(); *dm; ++dm )
	{
		if( (*dm)->getModuleNameKey() != key )
			continue;
		const W3DFractureDraw *fracture = (const W3DFractureDraw *)*dm;
		if( fracture->m_fracture )
			return TRUE;
		// unfinished, no fragments will be made for it: its last model sinks (StructureCollapse.h)
		return !underConstruction( draw ) && sharedFor( draw->getTemplate(), fracture->getW3DFractureDrawModuleData() ) != NULL;
	}
	return FALSE;
}

// ------------------------------------------------------------------------------------------------
void W3DFractureDraw::crc( Xfer *xfer )
{
	DrawModule::crc( xfer );
}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version.  The holes were not saved: a loaded game showed the structure whole.
	* 2: The holes, one byte a fragment, 1 standing (none before the first hit), then the baked way it
	*    fell (-1 standing).  The client's look only, written by the client's draw module: no logic
	*    reads it and the CRC never sees it.
	* 3: The fragments the hits knocked out, in order, each with the share of health lost as it went, so
	*    a repair after the load brings them back the way it would have before it. */
// ------------------------------------------------------------------------------------------------
void W3DFractureDraw::xfer( Xfer *xfer )
{
	const Int MOST_FRAGMENTS = 65536;
	XferVersion currentVersion = 3;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	DrawModule::xfer( xfer );
	if( version < 2 )
		return;
	std::vector<unsigned char> standing = m_loadedStanding;		// loaded and not drawn since
	Int way = m_loadedWay;
	if( xfer->getXferMode() != XFER_LOAD && m_fracture )
	{
		standing = m_fracture->standingSet();
		way = m_fracture->collapseWay();
	}
	Int count = (Int)standing.size();
	xfer->xferInt( &count );
	if( count < 0 || count > MOST_FRAGMENTS )
	{
		DEBUG_CRASH( ( "W3DFractureDraw::xfer - %d fragments, expected 0 to %d", count, MOST_FRAGMENTS ) );
		throw XFER_INVALID_PARAMETERS;
	}
	standing.resize( count );
	if( count > 0 )
		xfer->xferUser( &standing[0], count );
	xfer->xferInt( &way );
	std::vector<unsigned> knocked = m_loadedKnocked;
	std::vector<Real> knockedAt = m_loadedKnockedAt;
	if( xfer->getXferMode() != XFER_LOAD && m_fracture )
	{
		knocked = m_fracture->knockedFragments();
		knockedAt = m_fracture->knockedAt();
	}
	if( version >= 3 )
	{
		Int knockedCount = (Int)knocked.size();
		xfer->xferInt( &knockedCount );
		if( knockedCount < 0 || knockedCount > count )
		{
			DEBUG_CRASH( ( "W3DFractureDraw::xfer - %d knocked out, expected 0 to %d", knockedCount, count ) );
			throw XFER_INVALID_PARAMETERS;
		}
		knocked.resize( knockedCount );
		knockedAt.resize( knockedCount );
		for( Int k = 0; k < knockedCount; ++k )
		{
			xfer->xferUnsignedInt( &knocked[k] );
			xfer->xferReal( &knockedAt[k] );
		}
	}
	if( xfer->getXferMode() == XFER_LOAD )
	{
		m_loadedStanding.swap( standing );
		m_loadedWay = way;
		m_loadedKnocked.swap( knocked );
		m_loadedKnockedAt.swap( knockedAt );
	}
}

// ------------------------------------------------------------------------------------------------
void W3DFractureDraw::loadPostProcess( void )
{
	DrawModule::loadPostProcess();
	// dead in the save: its fall was over, or would have been, before the load
	const Object *obj = getDrawable()->getObject();
	m_loaded = obj && obj->isEffectivelyDead();
}

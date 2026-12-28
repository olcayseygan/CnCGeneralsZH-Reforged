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

// W3DCliffWallBuffer.cpp: see W3DCliffWallBuffer.h.

#include "W3DDevice/GameClient/W3DCliffWallBuffer.h"

#include <algorithm>
#include <cmath>
#include <colmath.h>
#include <camera.h>
#include <surfaceclass.h>
#include "Lib/Clock.h"
#include "Common/GlobalData.h"
#include "Common/JobSystem.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "W3DDevice/GameClient/SunShadowCasterCull.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/shader.h"

namespace
{

const Int CHUNK_CELLS = 8;
const Int MOST_LIDS = CHUNK_CELLS*CHUNK_CELLS*3*8;	///< three stretches meet in a cell at most, eight quads each
const Int QUAD_CORNERS = 4;
const Int QUAD_INDICES = 6;
const Int ALPHA_SHIFT = 24;			///< a ground vertex's alpha, above its light, is how much of the upper texture shows
const Int GROWN_A_FRAME = 2;		///< a chunk takes a few milliseconds; the first update grows them all
const Int LIT_A_FRAME = 4;			///< the day and night cycle moves the light in steps too small to see one arrive late

struct RockLook
{
	const char *sheet;		///< the game's own cliff ground, whose grain the rocks take
	CliffWalls::Stone stone;
};

const RockLook ROCK_LOOKS[W3DCliffWallBuffer::ROCK_COUNT] = {
	{ NULL, CliffWalls::SANDSTONE },
	{ "TLCliff11a.tga", CliffWalls::SANDSTONE },
	{ "TLCliff01a.tga", CliffWalls::GRANITE },
	{ "TMCliff20a.tga", CliffWalls::LIMESTONE },
};

/// The stones' tones and the sheet are mixed as light and drawn as the screen's values.
inline Real toLight(Real shown) { return shown*shown; }
inline Real toShown(Real light) { return sqrtf(light); }

/** The sheet with most of its colour taken out and its light brought up to a mid grey near one, so that a
rock is as bright as its tone and only its grain is the sheet's. */
TextureClass *makeRockTexture(const char *sheetName)
{
	const Int LEVELS = 5;
	const Real COLOUR_KEPT = 0.35f;
	const Real BRIGHTENED = 1.5f;

	std::vector<UnsignedByte> pixels;
	Int side = 0;
	if (!WorldHeightMap::readSheet(sheetName, pixels, side)) {
		DEBUG_LOG(("CLIFF WALLS: no %s, the rocks are drawn plain\n", sheetName));
		return NULL;
	}
	for (size_t at = 0; at < pixels.size(); at += TILE_BYTES_PER_PIXEL) {
		const Real brightest = toLight(max(max(pixels[at], pixels[at+1]), pixels[at+2])/255.0f);
		for (Int channel = 0; channel < 3; channel++) {
			const Real light = BRIGHTENED*(brightest + (toLight(pixels[at+channel]/255.0f) - brightest)*COLOUR_KEPT);
			pixels[at+channel] = (UnsignedByte)(255.0f*toShown(min(light, 1.0f)) + 0.5f);
		}
	}

	TextureClass *texture = MSGNEW("TextureClass") TextureClass(side, side, WW3D_FORMAT_A8R8G8B8, MIP_LEVELS_5);
	texture->Get_Filter().Set_Mip_Mapping(TextureFilterClass::FILTER_TYPE_BEST);
	for (Int level = 0; level < LEVELS; level++) {
		SurfaceClass *surface = texture->Get_Surface_Level(level);
		Int pitch = 0;
		UnsignedByte *rows = surface ? (UnsignedByte *)surface->Lock(&pitch) : NULL;
		if (rows == NULL) {
			REF_PTR_RELEASE(surface);
			REF_PTR_RELEASE(texture);
			return NULL;
		}
		const Int rowBytes = side*TILE_BYTES_PER_PIXEL;
		for (Int y = 0; y < side; y++)
			memcpy(rows + (size_t)y*pitch, &pixels[(size_t)y*rowBytes], rowBytes);
		surface->Unlock();
		REF_PTR_RELEASE(surface);

		const Int half = side/2;
		for (Int y = 0; y < half; y++) {
			for (Int x = 0; x < half*TILE_BYTES_PER_PIXEL; x++) {
				const Int channel = x%TILE_BYTES_PER_PIXEL;
				const size_t from = (size_t)2*y*rowBytes + 2*(x - channel) + channel;
				pixels[(size_t)y*half*TILE_BYTES_PER_PIXEL + x] = (UnsignedByte)((pixels[from] + pixels[from + TILE_BYTES_PER_PIXEL]
					+ pixels[from + rowBytes] + pixels[from + rowBytes + TILE_BYTES_PER_PIXEL] + 2)/4);
			}
		}
		side = half;
	}
	return texture;
}

DX8IndexBufferClass *makeQuadIndices(void)
{
	static const UnsignedShort CORNERS[QUAD_INDICES] = { 0, 1, 2, 0, 2, 3 };
	DX8IndexBufferClass *indices = NEW_REF(DX8IndexBufferClass, (MOST_LIDS*QUAD_INDICES));
	DX8IndexBufferClass::WriteLockClass lock(indices);
	UnsignedShort *index = lock.Get_Index_Array();
	for (Int i = 0; index != NULL && i < MOST_LIDS*QUAD_INDICES; i++)
		index[i] = (UnsignedShort)(i/QUAD_INDICES*QUAD_CORNERS + CORNERS[i%QUAD_INDICES]);
	return indices;
}

/** The nearest whole cell on top of the wall in cell (cellX, cellY), whose ground the wall's lid carries on.
FALSE on a top too narrow to have one. */
Bool findPlateau(const CliffWalls::Heights &heights, Int cellX, Int cellY, Int &plateauX, Int &plateauY)
{
	const Int SEARCHED = 2;
	const Int NONE_FOUND = 2*SEARCHED*SEARCHED + 1;
	const Int top = max(max(heights.at(cellX, cellY), heights.at(cellX+1, cellY)),
		max(heights.at(cellX, cellY+1), heights.at(cellX+1, cellY+1)));
	Int nearest = NONE_FOUND;
	for (Int y = max(cellY - SEARCHED, 0); y <= min(cellY + SEARCHED, heights.height - 2); y++) {
		for (Int x = max(cellX - SEARCHED, 0); x <= min(cellX + SEARCHED, heights.width - 2); x++) {
			const Int corner[QUAD_CORNERS] = { heights.at(x, y), heights.at(x+1, y), heights.at(x+1, y+1), heights.at(x, y+1) };
			Bool whole = TRUE;
			for (Int k = 0; k < QUAD_CORNERS; k++)
				whole = whole && !CliffWalls::isCut(top, corner[k]) && !CliffWalls::isCut(corner[k], corner[(k+1)%QUAD_CORNERS]);
			const Int distance = (x - cellX)*(x - cellX) + (y - cellY)*(y - cellY);
			if (whole && distance < nearest) {
				nearest = distance;
				plateauX = x;
				plateauY = y;
			}
		}
	}
	return nearest < NONE_FOUND;
}

/** How high a corner of the rock or of the turf over it may stand: its own height, or just under the deck of a
bridge that crosses the wall there.  Rocks keep down for pastEnd beyond the deck's ends too: one half under it
and half past its end would come up through the planks. */
Real loweredUnderBridge(Real x, Real y, Real z, Real pastEnd)
{
	const Real UNDER_DECK = 2.0f, UNDER_BANK = 0.5f;
	const Real ON_EDGE = 0.01f;	// a float's step far out on a map is a tenth of it
	const Real reach = pastEnd + ON_EDGE;
	for (Bridge *bridge = TheTerrainLogic->getFirstBridge(); bridge != NULL; bridge = bridge->getNext()) {
		const Region2D &bounds = *bridge->getBounds();
		if (x < bounds.lo.x - reach || x > bounds.hi.x + reach || y < bounds.lo.y - reach || y > bounds.hi.y + reach)
			continue;
		const BridgeInfo &info = *bridge->peekBridgeInfo();
		const Vector2 corner(info.fromLeft.x, info.fromLeft.y), from(x - corner.X, y - corner.Y);
		Vector2 along(info.toLeft.x - corner.X, info.toLeft.y - corner.Y), across(info.fromRight.x - corner.X, info.fromRight.y - corner.Y);
		const Real length = along.Length(), width = across.Length();
		along.Normalize();
		across.Normalize();
		const Real run = Vector2::Dot_Product(from, along), side = Vector2::Dot_Product(from, across);
		if (run < -reach || run > length + reach || side < -ON_EDGE || side > width + ON_EDGE)
			continue;
		const Vector2 nearest = corner + along*WWMath::Clamp(run, 0.0f, length) + across*side;
		const Coord3D deck = { nearest.X, nearest.Y, 0.0f };
		const Bool past = run < -ON_EDGE || run > length + ON_EDGE;
		z = min(z, bridge->getBridgeHeight(&deck, NULL) - (past ? UNDER_BANK : UNDER_DECK));
	}
	return z;
}

/// The samples units come from, for CliffWalls::ledges: the start positions and both ends of every bridge.
std::vector<Int> unitEntries(const CliffWalls::Heights &heights, Real border)
{
	std::vector<Int> entries;
	const auto enter = [&](const Coord3D &at) {
		const Int x = REAL_TO_INT_FLOOR((at.x + border)/MAP_XY_FACTOR);
		const Int y = REAL_TO_INT_FLOOR((at.y + border)/MAP_XY_FACTOR);
		if (x >= 0 && x < heights.width && y >= 0 && y < heights.height)
			entries.push_back(y*heights.width + x);
	};
	AsciiString name;
	for (Int player = 1; ; player++) {
		name.format("Player_%d_Start", player);
		const Waypoint *start = TheTerrainLogic->getWaypointByName(name);
		if (start == NULL)
			break;
		enter(*start->getLocation());
	}
	for (Bridge *bridge = TheTerrainLogic->getFirstBridge(); bridge != NULL; bridge = bridge->getNext()) {
		enter(bridge->peekBridgeInfo()->from);
		enter(bridge->peekBridgeInfo()->to);
	}
	return entries;
}

/// What the jobs share that grow chunks side by side, and the mesh each leaves.
struct ChunkGrowth
{
	CliffWalls::Heights heights;
	CliffWalls::Stone stone;
	std::vector<UnsignedByte> ledge;	///< CliffWalls::ledges
	Real border;											///< world units
	Int chunksAcross;
	std::vector<size_t> chunks;
	std::vector<CliffWalls::Mesh> meshes;
};

/** Grows one chunk's rocks and puts them in the world's place and the screen's tones.  It only reads the map and
the bridges.  Its few vectors come from the game's allocator, one lock for all threads, which is nothing beside the
milliseconds it works. */
void growRocks(Int item, void *context)
{
	ChunkGrowth &growth = *(ChunkGrowth *)context;
	const Int cellX = (Int)growth.chunks[item]%growth.chunksAcross*CHUNK_CELLS;
	const Int cellY = (Int)growth.chunks[item]/growth.chunksAcross*CHUNK_CELLS;
	CliffWalls::Mesh &mesh = growth.meshes[item];
	mesh = CliffWalls::grown(growth.heights, growth.stone, growth.ledge, cellX, cellY,
		min(cellX + CHUNK_CELLS, growth.heights.width - 1) - 1, min(cellY + CHUNK_CELLS, growth.heights.height - 1) - 1);
	mesh.rocks.shrink_to_fit();	// they are kept, and a big map has hundreds of megabytes of them
	for (CliffWalls::RockVertex &rock : mesh.rocks) {
		rock.at.x -= growth.border;
		rock.at.y -= growth.border;
		rock.at.z = loweredUnderBridge(rock.at.x, rock.at.y, rock.at.z, MAP_XY_FACTOR);
		rock.tone.red = toShown(rock.tone.red);
		rock.tone.green = toShown(rock.tone.green);
		rock.tone.blue = toShown(rock.tone.blue);
	}
}

/// The rays doTheLight takes, out of the global lights.
void getLightRays(Vector3 rays[MAX_GLOBAL_LIGHTS])
{
	for (Int i = 0; i < TheGlobalData->m_numGlobalLights; i++) {
		const Coord3D &position = TheGlobalData->m_terrainLightPos[i];
		rays[i].Set(-position.x, -position.y, -position.z);
		rays[i].Normalize();
	}
}

UnsignedInt toned(UnsignedInt light, const CliffWalls::Tone &tone)
{
	const UnsignedInt red = (UnsignedInt)(((light >> 16) & 255)*tone.red + 0.5f);
	const UnsignedInt green = (UnsignedInt)(((light >> 8) & 255)*tone.green + 0.5f);
	const UnsignedInt blue = (UnsignedInt)((light & 255)*tone.blue + 0.5f);
	return 0xFF000000u | (red << 16) | (green << 8) | blue;
}

}	// namespace

//-------------------------------------------------------------------------------------------------
W3DCliffWallBuffer::Chunk::Chunk(void) :
	triangles(0), rockVertices(NULL), rockIndices(NULL), lidVertices(NULL),
	box(Vector3(0.0f, 0.0f, 0.0f), Vector3(0.0f, 0.0f, 0.0f)), stale(TRUE), rocksLit(FALSE), lidsLit(FALSE)
{
}

void W3DCliffWallBuffer::Chunk::release(void)
{
	rocks.clear();
	lids.clear();
	triangles = 0;
	REF_PTR_RELEASE(rockVertices);
	REF_PTR_RELEASE(rockIndices);
	REF_PTR_RELEASE(lidVertices);
}

//-------------------------------------------------------------------------------------------------
W3DCliffWallBuffer::W3DCliffWallBuffer(void) :
	m_rock(ROCK_NONE), m_chunksAcross(0), m_growNext(0), m_anyStale(FALSE), m_lightNext(0), m_sunPerPixel(FALSE),
	m_material(NULL), m_rockTexture(NULL), m_quadIndices(NULL)
{
}

W3DCliffWallBuffer::~W3DCliffWallBuffer(void)
{
	forget();
}

void W3DCliffWallBuffer::setRock(Rock rock)
{
	if (rock == m_rock)
		return;
	forget();
	m_rock = rock;
}

void W3DCliffWallBuffer::forget(void)
{
	for (Chunk &chunk : m_chunks)
		chunk.release();
	m_chunks.clear();
	m_visible.clear();
	REF_PTR_RELEASE(m_material);
	REF_PTR_RELEASE(m_rockTexture);
	REF_PTR_RELEASE(m_quadIndices);
}

void W3DCliffWallBuffer::heightMoved(Int x, Int y)
{
	if (m_chunks.empty())
		return;
	// the sample is a corner of the cells before it too
	const Int lastRow = (Int)m_chunks.size()/m_chunksAcross - 1;
	const Int left = max(x - 1 - CliffWalls::REACH, 0)/CHUNK_CELLS;
	const Int right = min((x + CliffWalls::REACH)/CHUNK_CELLS, m_chunksAcross - 1);
	const Int bottom = max(y - 1 - CliffWalls::REACH, 0)/CHUNK_CELLS;
	const Int top = min((y + CliffWalls::REACH)/CHUNK_CELLS, lastRow);
	for (Int row = bottom; row <= top; row++)
		for (Int column = left; column <= right; column++)
			m_chunks[(size_t)row*m_chunksAcross + column].stale = TRUE;
	m_anyStale = TRUE;
}

void W3DCliffWallBuffer::lightingChanged(void)
{
	for (Chunk &chunk : m_chunks)
		chunk.rocksLit = chunk.lidsLit = FALSE;
}

//-------------------------------------------------------------------------------------------------
void W3DCliffWallBuffer::update(WorldHeightMap *map, const std::vector<UnsignedByte> &heights, Bool sunPerPixel, const FrustumClass &view)
{
	m_visible.clear();
	if (m_rock == ROCK_NONE || map == NULL || heights.size() != (size_t)map->getXExtent()*map->getYExtent())
		return;
	if (TheGameLogic->isLoadingMap())
		return;	// the bridges, which hold the rocks under them down, are not all there yet

	const Bool first = m_chunks.empty();
	if (first) {
		m_chunksAcross = (map->getXExtent() - 2)/CHUNK_CELLS + 1;
		m_chunks.resize((size_t)m_chunksAcross*((map->getYExtent() - 2)/CHUNK_CELLS + 1));
		m_anyStale = TRUE;
		m_growNext = 0;
		m_material = VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
		m_rockTexture = makeRockTexture(ROCK_LOOKS[m_rock].sheet);
		m_quadIndices = makeQuadIndices();
	}
	if (sunPerPixel != m_sunPerPixel) {
		m_sunPerPixel = sunPerPixel;
		lightingChanged();
	}
	if (m_anyStale) {
		const UnsignedInt start = Clock_Milliseconds();
		ChunkGrowth growth;
		growth.heights = { heights.data(), map->getXExtent(), map->getYExtent(), true };
		growth.stone = ROCK_LOOKS[m_rock].stone;
		growth.border = map->getBorderSizeInline()*MAP_XY_FACTOR;
		// an edit far off that opens a way up to a ledge leaves its rocks until the map is grown again
		growth.ledge = CliffWalls::ledges(growth.heights, unitEntries(growth.heights, growth.border));
		growth.chunksAcross = m_chunksAcross;
		const size_t turns = first ? m_chunks.size() : GROWN_A_FRAME;
		size_t passed = 0;
		for (; passed < m_chunks.size() && growth.chunks.size() < turns; passed++) {
			const size_t index = (m_growNext + passed)%m_chunks.size();
			if (m_chunks[index].stale)
				growth.chunks.push_back(index);
		}
		m_growNext = (m_growNext + passed)%m_chunks.size();
		m_anyStale = passed < m_chunks.size();

		growth.meshes.resize(growth.chunks.size());
		JobSystem::parallel_for((Int)growth.chunks.size(), 1, growRocks, &growth);
		const UnsignedInt grown = Clock_Milliseconds();
		for (size_t i = 0; i < growth.chunks.size(); i++)
			layChunk(m_chunks[growth.chunks[i]], map, growth.heights, growth.meshes[i]);
		if (first)
			DEBUG_LOG(("CLIFF WALLS: rock %d grown over %d chunks in %d ms, laid in %d ms\n", m_rock, (Int)m_chunks.size(),
				(Int)(grown - start), (Int)(Clock_Milliseconds() - grown)));
	}

	for (size_t index = 0; index < m_chunks.size(); index++) {
		Chunk &chunk = m_chunks[index];
		if (chunk.triangles == 0 || CollisionMath::Overlap_Test(view, chunk.box) == CollisionMath::OUTSIDE)
			continue;
		m_visible.push_back(index);
		if (!chunk.lidsLit)
			lightLids(chunk);	// at once, as the ground they lie on is
	}
	Int turns = LIT_A_FRAME;
	size_t passed = 0;
	for (; passed < m_visible.size() && turns > 0; passed++) {
		Chunk &chunk = m_chunks[m_visible[(m_lightNext + passed)%m_visible.size()]];
		if (!chunk.rocksLit) {
			lightRocks(chunk);
			turns--;
		}
	}
	m_lightNext += passed;
}

/// Gives a chunk its grown rocks, which it takes out of the mesh, and the turf over them, in buffers of their own.
void W3DCliffWallBuffer::layChunk(Chunk &chunk, WorldHeightMap *map, const CliffWalls::Heights &heights, CliffWalls::Mesh &mesh)
{
	chunk.release();
	chunk.stale = FALSE;
	if (mesh.rocks.empty())
		return;

	const Real border = map->getBorderSizeInline()*MAP_XY_FACTOR;
	Vector3 low(mesh.rocks[0].at.x, mesh.rocks[0].at.y, mesh.rocks[0].at.z);
	Vector3 high = low;
	for (const CliffWalls::RockVertex &rock : mesh.rocks) {
		const Vector3 at(rock.at.x, rock.at.y, rock.at.z);
		low.Update_Min(at);
		high.Update_Max(at);
	}
	if (mesh.full)
		DEBUG_LOG(("CLIFFBUDGET full at %d indices, rocks round %.0f,%.0f left out\n", (Int)mesh.indices.size(), high.X, high.Y));
	const Int lidsTaken = min((Int)mesh.lids.size(), MOST_LIDS);
	for (Int i = 0; i < lidsTaken; i++) {
		const CliffWalls::Lid &lid = mesh.lids[i];
		Int plateauX, plateauY;
		Real x[QUAD_CORNERS], y[QUAD_CORNERS], u[QUAD_CORNERS], v[QUAD_CORNERS], blendU[QUAD_CORNERS], blendV[QUAD_CORNERS];
		UnsignedByte alpha[QUAD_CORNERS];
		for (Int k = 0; k < QUAD_CORNERS; k++) {
			x[k] = lid.corner[k].x/MAP_XY_FACTOR;
			y[k] = lid.corner[k].y/MAP_XY_FACTOR;
		}
		if (!findPlateau(heights, lid.cellX, lid.cellY, plateauX, plateauY)
				|| !map->getCarriedUV(plateauX, plateauY, x, y, u, v, blendU, blendV, alpha))
			continue;
		for (Int k = 0; k < QUAD_CORNERS; k++) {
			Vector3 at(lid.corner[k].x - border, lid.corner[k].y - border, lid.corner[k].z);
			at.Z = loweredUnderBridge(at.X, at.Y, at.Z, 0.0f);
			const VertexFormatXYZDUV2 vertex = { at.X, at.Y, at.Z, (unsigned)alpha[k] << ALPHA_SHIFT, u[k], v[k], blendU[k], blendV[k] };
			chunk.lids.push_back(vertex);
			low.Update_Min(at);
			high.Update_Max(at);
		}
	}
	chunk.box.Init(MinMaxAABoxClass(low, high));

	chunk.rocks.swap(mesh.rocks);
	chunk.rockVertices = NEW_REF(DX8VertexBufferClass, (DX8_FVF_XYZNDUV1, (unsigned short)chunk.rocks.size(), DX8VertexBufferClass::USAGE_DEFAULT));
	chunk.rockIndices = NEW_REF(DX8IndexBufferClass, ((unsigned short)mesh.indices.size()));
	if (!chunk.lids.empty())
		chunk.lidVertices = NEW_REF(DX8VertexBufferClass, (DX8_VERTEX_FORMAT, (unsigned short)chunk.lids.size(), DX8VertexBufferClass::USAGE_DEFAULT));
	{
		DX8IndexBufferClass::WriteLockClass lock(chunk.rockIndices);
		UnsignedShort *index16 = lock.Get_Index_Array();
		if (index16 == NULL)
			return;	// a device that has gone away; the chunk stays undrawn until forget
		std::copy(mesh.indices.begin(), mesh.indices.end(), index16);
	}
	// the buffers hold no vertex before this, and the shadow map draws chunks no camera has seen
	lightRocks(chunk);
	lightLids(chunk);
	if (chunk.rocksLit && chunk.lidsLit)
		chunk.triangles = (Int)mesh.indices.size()/3;
}

/** The global lights on every vertex as the bridges take them, times its tone.  The normal is leaned half way to
the sun, which wraps its light round the rock: the shadow map darkens every face that looks away from the sun, and
one that had lost the light here already came out black.  It is shortened too, or the wrapped light would fill every
face in the sun to the brim and they would all look the same. */
void W3DCliffWallBuffer::lightRocks(Chunk &chunk)
{
	const Real LEANED = 0.5f;
	const Real SHORTENED = 0.72f;
	Vector3 lightRay[MAX_GLOBAL_LIGHTS];
	getLightRays(lightRay);
	DX8VertexBufferClass::WriteLockClass lock(chunk.rockVertices);
	VertexFormatXYZNDUV1 *vertex = (VertexFormatXYZNDUV1 *)lock.Get_Vertex_Array();
	if (vertex == NULL)
		return;	// a device that has gone away; not marked lit, so tried again
	VERTEX_FORMAT light;
	for (const CliffWalls::RockVertex &rock : chunk.rocks) {
		light.x = rock.at.x;
		light.y = rock.at.y;
		light.z = rock.at.z;
		const Vector3 normal(rock.normal.x, rock.normal.y, rock.normal.z);
		Vector3 leaned = (normal + lightRay[0])*(LEANED*SHORTENED);
		TheTerrainRenderObject->doTheLight(&light, lightRay, &leaned, NULL, 255);
		const VertexFormatXYZNDUV1 lit = { rock.at.x, rock.at.y, rock.at.z, normal.X, normal.Y, normal.Z,
			toned(light.diffuse, rock.tone), rock.u, rock.v };
		*vertex++ = lit;
	}
	chunk.rocksLit = TRUE;
}

/// What the ground's own vertices hold on level ground.
void W3DCliffWallBuffer::lightLids(Chunk &chunk)
{
	if (chunk.lidVertices != NULL) {
		Vector3 lightRay[MAX_GLOBAL_LIGHTS];
		getLightRays(lightRay);
		DX8VertexBufferClass::WriteLockClass lock(chunk.lidVertices);
		VERTEX_FORMAT *lid = (VERTEX_FORMAT *)lock.Get_Vertex_Array();
		if (lid == NULL)
			return;
		Vector3 up(0.0f, 0.0f, 1.0f);
		for (VERTEX_FORMAT &laid : chunk.lids) {
			TheTerrainRenderObject->doTheLight(&laid, lightRay, &up, NULL, (UnsignedByte)(laid.diffuse >> ALPHA_SHIFT), m_sunPerPixel);
			*lid++ = laid;
		}
	}
	chunk.lidsLit = TRUE;
}

//-------------------------------------------------------------------------------------------------
void W3DCliffWallBuffer::drawChunks(void)
{
	for (size_t index : m_visible) {
		const Chunk &chunk = m_chunks[index];
		DX8Wrapper::Set_Index_Buffer(chunk.rockIndices, 0);
		DX8Wrapper::Set_Vertex_Buffer(chunk.rockVertices);
		DX8Wrapper::Draw_Triangles(0, (unsigned short)chunk.triangles, 0, (unsigned short)chunk.rocks.size());
	}
}

void W3DCliffWallBuffer::drawLids(void)
{
	if (m_visible.empty())
		return;
	DX8Wrapper::Set_Index_Buffer(m_quadIndices, 0);
	for (size_t index : m_visible) {
		const Chunk &chunk = m_chunks[index];
		if (chunk.lidVertices == NULL)
			continue;
		DX8Wrapper::Set_Vertex_Buffer(chunk.lidVertices);
		DX8Wrapper::Draw_Triangles(0, (unsigned short)(chunk.lids.size()/2), 0, (unsigned short)chunk.lids.size());
	}
}

/** The rocks, the cloud's shadow over them, then the shroud: W3DBridgeBuffer::drawBridges' three steps. */
void W3DCliffWallBuffer::drawWalls(Bool wireframe, TextureClass *cloudTexture, TextureClass *shroudTexture)
{
	if (m_visible.empty())
		return;
	const Chunk &firstChunk = m_chunks[m_visible[0]];
	DX8Wrapper::Set_Material(m_material);
	DX8Wrapper::Set_Index_Buffer(firstChunk.rockIndices, 0);
	DX8Wrapper::Set_Vertex_Buffer(firstChunk.rockVertices);
	DX8Wrapper::Set_Shader(ShaderClass::_PresetOpaqueShader);
	DX8Wrapper::Set_Texture(0, wireframe ? NULL : m_rockTexture);
	DX8Wrapper::Apply_Render_State_Changes();
	const Bool clouded = !wireframe && cloudTexture != NULL;
	if (clouded) {
		W3DShaderManager::setTexture(1, cloudTexture);
		W3DShaderManager::setShader(W3DShaderManager::ST_CLOUD_TEXTURE, 1);
	}
	drawChunks();
	if (clouded)
		W3DShaderManager::resetShader(W3DShaderManager::ST_CLOUD_TEXTURE);

	if (wireframe || shroudTexture == NULL)
		return;
	DX8Wrapper::Invalidate_Cached_Render_States();
	DX8Wrapper::Set_Shader(ShaderClass::_PresetOpaqueShader);
	DX8Wrapper::Set_Material(m_material);
	DX8Wrapper::Set_Index_Buffer(firstChunk.rockIndices, 0);
	DX8Wrapper::Set_Vertex_Buffer(firstChunk.rockVertices);
	DX8Wrapper::Apply_Render_State_Changes();
	W3DShaderManager::setTexture(0, shroudTexture);
	W3DShaderManager::setShader(W3DShaderManager::ST_SHROUD_TEXTURE, 0);
	drawChunks();
	W3DShaderManager::resetShader(W3DShaderManager::ST_SHROUD_TEXTURE);
}

void W3DCliffWallBuffer::drawShadowCasters(const SunShadowCasterCull &cull)
{
	if (m_chunks.empty())
		return;
	DX8Wrapper::Set_Transform(D3DTS_WORLD, Matrix3D(1));
	DX8Wrapper::Set_Material(m_material);
	ShaderClass bothFaces = ShaderClass::_PresetOpaqueShader;	// a sun behind the hill sees only the backs of the rocks
	bothFaces.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
	DX8Wrapper::Set_Shader(bothFaces);
	DX8Wrapper::Set_Texture(0, m_rockTexture);
	DX8Wrapper::Set_Texture(1, NULL);
	for (const Chunk &chunk : m_chunks) {
		if (chunk.triangles == 0 || !cull.Visible(SphereClass(chunk.box.Center, chunk.box.Extent.Length())))
			continue;
		DX8Wrapper::Set_Index_Buffer(chunk.rockIndices, 0);
		DX8Wrapper::Set_Vertex_Buffer(chunk.rockVertices);
		DX8Wrapper::Draw_Triangles(0, (unsigned short)chunk.triangles, 0, (unsigned short)chunk.rocks.size());
	}
}

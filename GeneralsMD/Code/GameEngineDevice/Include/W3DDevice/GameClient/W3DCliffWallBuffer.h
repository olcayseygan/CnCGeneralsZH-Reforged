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

// W3DCliffWallBuffer.h: draws the rock walls CliffWalls.h grows along a map's steep steps.
//
// The map is cut into chunks of cells, each with its own buffers: a chunk grows again when a height
// near it moves, and is drawn when the camera sees it.  The light is in the vertices, as a bridge's
// is.  A wall's top is ground, not rock: its quads take the plateau's own texture and are drawn with
// the terrain's program (drawLids).

#pragma once

#ifndef W3D_CLIFF_WALL_BUFFER_H
#define W3D_CLIFF_WALL_BUFFER_H

#include "always.h"
#include "dx8vertexbuffer.h"
#include "dx8indexbuffer.h"
#include "vertmaterial.h"
#include "texture.h"
#include "sphere.h"
#include "aabox.h"
#include "Lib/BaseType.h"
#include "W3DDevice/GameClient/CliffWalls.h"

class FrustumClass;
class WorldHeightMap;
struct SunShadowCasterCull;

class W3DCliffWallBuffer
{
public:
	/// What the walls are made of, as the map's rockWalls key and -rockWalls number it.
	enum Rock { ROCK_NONE, ROCK_SANDSTONE, ROCK_GRANITE, ROCK_LIMESTONE, ROCK_COUNT };

	W3DCliffWallBuffer(void);
	~W3DCliffWallBuffer(void);

	Bool isUp(void) const { return m_rock != ROCK_NONE; }
	Rock getRock(void) const { return m_rock; }
	void setRock(Rock rock);
	void forget(void);													///< another map or a lost device: the next update grows everything again
	void heightMoved(Int x, Int y);							///< a sample of the whole map, border included
	void lightingChanged(void);

	/// Before a view's draws: grows what is owed, finds the chunks in view and lights them again under a new light.
	void update(WorldHeightMap *map, const std::vector<UnsignedByte> &heights, Bool sunPerPixel, const FrustumClass &view);
	void drawLids(void);												///< under whatever terrain pass is set; leaves its own index buffer bound
	void drawWalls(Bool wireframe, TextureClass *cloudTexture, TextureClass *shroudTexture);
	void drawShadowCasters(const SunShadowCasterCull &cull);

private:
	struct Chunk
	{
		std::vector<CliffWalls::RockVertex> rocks;	///< kept, to lay another hour's light on
		std::vector<VertexFormatXYZDUV2> lids;
		Int triangles;
		DX8VertexBufferClass *rockVertices;
		DX8IndexBufferClass *rockIndices;
		DX8VertexBufferClass *lidVertices;
		AABoxClass box;
		Bool stale;
		Bool rocksLit, lidsLit;									///< under the light of now; a grown chunk always holds some light

		Chunk(void);
		void release(void);
	};

	Rock m_rock;
	std::vector<Chunk> m_chunks;			///< row by row, empty until the first update
	Int m_chunksAcross;
	size_t m_growNext;								///< where the search for a stale chunk goes on, so none waits for ever
	Bool m_anyStale;
	size_t m_lightNext;								///< the same for the light, in m_visible
	Bool m_sunPerPixel;								///< what the lids are lit for
	std::vector<size_t> m_visible;
	VertexMaterialClass *m_material;
	TextureClass *m_rockTexture;
	DX8IndexBufferClass *m_quadIndices;

	void growChunk(size_t index, WorldHeightMap *map, const CliffWalls::Heights &heights, const std::vector<UnsignedByte> &ledge);
	void lightRocks(Chunk &chunk);
	void lightLids(Chunk &chunk);
	void drawChunks(void);
};

#endif // W3D_CLIFF_WALL_BUFFER_H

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

// FILE: W3DGrassBuffer.h
// The GroundFoliage option: grass tufts and shrubs swaying in the breeze, twigs and pebbles lying on
// the ground, stones on bare ground and boulders on cliffs.  The client's alone.  The map's cells are
// classified once at load into a grid this object owns (FoliagePlacement.h); chunks of 16 by 16 cells
// in the camera's view are baked into reusable buffers on demand and drawn after the
// trees with Trees.vso's own layout, the shader registered for Direct3D 11 as "shaders\\grass.vso".
// Nothing in GameEngine includes this and nothing here writes logic: logic never knows it is there.

#pragma once

#ifndef __W3DGRASS_BUFFER_H_
#define __W3DGRASS_BUFFER_H_

#include "always.h"
#include "dx8vertexbuffer.h"
#include "dx8indexbuffer.h"
#include "Lib/BaseType.h"
#include "Common/GameType.h"
#include "GameLogic/ScriptEngine.h"
#include "W3DDevice/GameClient/FoliagePlacement.h"
#include "W3DDevice/GameClient/GrassDetail.h"
#include "W3DDevice/GameClient/TerrainSnow.h"
#include <vector>

class BaseHeightMapRenderObjClass;
class WorldHeightMap;
class CameraClass;
class TextureClass;
class GeometryInfo;
class Matrix3D;
class Vector3;
class AABoxClass;
class W3DTreeBuffer;

class W3DGrassBuffer
{
public:
	W3DGrassBuffer(BaseHeightMapRenderObjClass *terrain);
	~W3DGrassBuffer(void);

	/// A picture that can draw grass, fixed at startup: the Direct3D 11 frame or SDL3, not Classic, not -headless.
	static Bool available(void);
	/// Ground Foliage alone controls the existing tree variety and ground props.
	static Bool wanted(void);
	/// Either option, on ground this terrain object draws subdivided: getDrawnHeight is the ground drawn
	/// only there.  The lower terrain detail and -noTerrainSubdivide draw none.
	Bool drawable(void) const;
	/// The other terrain object's grid, for a terrain detail change mid-match: the buildings it
	/// cleared stay clear, and nothing has to read logic beside a tick.
	void takeGrid(const W3DGrassBuffer &from);

	/// At the render's sync point, outside the logic window: the grid for the drawn map, built the
	/// first time the option is on and the ground is subdivided (at a load, or when the option is
	/// switched on mid-match), with every structure standing by then cleared.  Nothing otherwise.
	void classifyIfWanted(WorldHeightMap *map, const W3DTreeBuffer *trees);
	/// Classify a map's cells, roads, placed structures and the groves its trees stand in.  Nothing
	/// for the map already classified, so a device reset keeps the grid.
	void classify(WorldHeightMap *map, const W3DTreeBuffer *trees);
	/// Forget the map: the next classify builds the grid again.
	void clear(void);
	/// A building going up: no grass under it, for the rest of the match.
	void clearFootprint(const Coord3D *pos, const GeometryInfo &geom, Real angle);
	/// Every structure logic holds, after a save loaded.
	void clearStructures(void);
	/// A blast: everything growing within radius is thrown off, for the rest of the match; in the fog,
	/// once the place is seen (clearSeenBlasts, at the render's sync point).
	void blast(const Vector3 &at, Real radius);
	void clearSeenBlasts(void);
	/// A flame: the grass within radius catches; a burning cell lights its neighbours and the trees
	/// on it, then is bare ground.  Never saved.
	void ignite(const Vector3 &at, Real radius);
	/// 3D Grass on this map and a picture that bends it under treads, Direct3D 11's.
	Bool liesDown(void) const;
	/// A tread from one point to the next, halfWidth world units either side of the line between them:
	/// the blades lie that way, as flat as weight says, 1 to the ground, and rise again in seconds.
	void press(const Vector3 &from, const Vector3 &to, Real halfWidth, Real weight);
	/// At the render's sync point, once a logic frame: the burning cells burn on.
	void stepBurning(W3DTreeBuffer *trees);
	/// At the render's sync point: the structures logic made since the last look, which no build
	/// placement told us of (a script's, an OCL's, a reinforcement's).  Nothing when no object is new.
	void clearNewStructures(void);
	/// The breeze and the pause, at the render's sync point (W3DTreeBuffer::stepTrees does the same).
	void takeBreezeForDraw(void);
	/// Draw visible ground cover. contentVersion is the terrain's: a change rebakes the chunks.
	/// world is the terrain's transform, set only when something is drawn.
	void drawGrass(CameraClass *camera, Int contentVersion, const Matrix3D &world);
	/// The light moved without the terrain's content version (the day and night cycle's steps on a
	/// ground lit per pixel): every chunk bakes the light into its vertices, so all rebake.
	void lightingChanged(void) { dirtyAll(); }
	/// Into the sun's map, from renderTreeShadowCasters with the sun's camera applied: every upright
	/// piece of the chunks the screen drew last, as it drew them (same sway, same thinning, the atlas's
	/// alpha cut), the flat cards left out.  Builds nothing.  Returns the pieces cast.
	Int drawGrassCasters(CameraClass *sunCamera, const Matrix3D &world);
	/// Device reset: everything the device holds goes; the next draw makes it again.
	void freeGrassBuffers(void);

private:
	enum {
		CHUNK_CELLS = 16,
		LUSH_CHUNK_CELLS = 8,				///< Ultra's chunks: a quarter of the ground for the same 16-bit buffers, so four times the bushes fit
		BLADE_CELLS = FoliagePlacement::BladeShade::CELLS,
		BLADE_SLOTS = FoliagePlacement::GrassDetail::DENSE_DETAIL_SLOTS,
		FIELD_SLOTS = FoliagePlacement::GrassDetail::FIELD_SLOTS,
		// Both offsets in Slot::ends are 16-bit. Leave room for buffer rounding.
		MAX_CHUNK_VERTICES = 32768,
		MAX_CHUNK_INDICES = 63488,
		BUFFER_STEP = 2048,					///< a slot's buffers grow in these
		BUILDS_PER_FRAME = 2,				///< bakes a frame, dirty slots included; missing chunks take more while BUILD_BUDGET_MS lasts
		BUILD_BUDGET_MS = 3,				///< missing chunks only: a pan's leading strip, and what blades a jump's picture had no time for
		JUMP_BUDGET_MS = 200,				///< the one picture after a jump, for each layer; about 50 is usual for the props
		BLADES_JUMP_BUDGET_MS = 300,	///< and for the blades, usually 100: one patch short leaves them all out for a second
		MAX_BAKES = 8,							///< grass patches baked side by side; each keeps 2.5 MB of scratch
		PAN_BAKES = 4,							///< and while the camera pans: about what two took one after the other
		MAX_DRAWN_THIN = 25000			///< cards (tufts, twigs, pebbles) drawn in a frame at most
	};

	/** One chunk's pieces, in its own buffers, by FoliagePlacement::PieceGroup: the big trees, the rest
		that never thin, their flat ones, then the upright and the flat cards in rank order.  ends[i] is
		where piece i stops, indices in the low half, vertices in the high. */
	struct Slot
	{
		DX8VertexBufferClass *vb = NULL;
		DX8IndexBufferClass *ib = NULL;
		Int vbCapacity = 0;
		Int ibCapacity = 0;
		Int key = -1;							///< chunk index, -1 while free
		Int groups[FoliagePlacement::PIECE_GROUPS] = {};	///< pieces in each group
		Int drawnThin = 0;				///< upright cards the screen's last draw of it took, which the sun's map takes too
		Int leafCount = 0, drawnLeaves = 0;  ///< shuffled leaf quads after the ordinary pieces
		std::vector<UnsignedInt> ends;
		Int clumps = 0;						///< grass slots only: pieces the whole patch has, of which ends is as many as were worth uploading
		UnsignedInt lastUsed = 0;	///< m_drawFrame it was last drawn on
		Bool dirty = FALSE;
		TextureClass *contact = NULL;	///< blade slots only, rebuilt with the clumps
		Int contactCells = 0;			///< terrain cells appended after the final clump
	};

	struct ChunkPiece
	{
		UnsignedInt rank;
		Short x, y;
		UnsignedByte piece;		///< FoliagePlacement::Piece
		UnsignedByte k;				///< a tuft's slot
		UnsignedByte group;		///< FoliagePlacement::PieceGroup
	};

	BaseHeightMapRenderObjClass *m_terrain;
	const WorldHeightMap *m_classifiedMap;	///< compared, never dereferenced
	Bool m_anyFoliage;											///< a map with nothing to draw builds nothing
	ObjectID m_seenObjectID;								///< logic's next ID at the last look at its structures: anything from it on is new
	std::vector<UnsignedByte> m_cells;			///< FoliagePlacement::CELL_BYTES a cell, whole map, border included
	struct BurningCell
	{
		Int x, y;
		UnsignedInt start;				///< the logic frame it caught on
		UnsignedInt age;					///< logic frames since it caught, as of its last step
		UnsignedInt total;				///< how long this one burns, from its own hash
		UnsignedInt fireSystem;		///< ParticleSystemID, 0 for none
		UnsignedInt smokeSystem;
		Int generation;						///< cells the fire passed through to reach this one
		UnsignedByte tried;				///< the neighbours it has already had its one chance at, a bit each
		Bool shown;								///< alight in the player's sight, so with its flames and smoke
		Bool over;								///< burnt through and seen since
	};
	std::vector<BurningCell> m_burning;
	enum { CELL_CAUGHT = 1, CELL_BLOWN_OFF = 2 };
	std::vector<UnsignedByte> m_burnState;	///< a cell: 0 untouched, CELL_CAUGHT once alight, CELL_BLOWN_OFF by a blast in the fog; sized with m_cells when first asked
	UnsignedByte &burnState(Int x, Int y);
	std::vector<ICoord2D> m_unseenBlasts;	///< the CELL_BLOWN_OFF ones, which still show their grass
	size_t m_cellsShown = 0;								///< burning cells with shown set, held under a cap
	void showFire(BurningCell &burning, Bool shown);	///< its flames and smoke, made or put out
	Bool isCellInSight(Int x, Int y) const;
	UnsignedInt m_lastBurnStepFrame = 0;
	void igniteCell(Int x, Int y, Int generation);
	void putOutFires(void);	///< every burning cell's flames and smoke gone, before the cells are
	std::vector<FoliagePlacement::BladeStyle> m_bladeStyles;	///< one per source tile
	// Local bounds keep grass on a plateau from making the whole height
	// of the map count against the visible blade budget.
	struct GrassPatch {
		Int cells = 0;
		Real low = 0, high = 0;
		void include(Real bottom, Real top);
	};
	std::vector<GrassPatch> m_bladeChunks;
	TerrainSnow::Tracks m_trodden;	///< the way the grass lies, over the whole height map; empty until the first press
	std::vector<TerrainSnow::Tracks::Press> m_presses;	///< waiting for the next picture
	UnsignedInt m_troddenAt = 0;	///< stepTrodden's last picture, in the renderer's milliseconds
	Bool bladesGrowAt(Real cellX, Real cellY) const;	///< within the blade chunk the point lies in
	void stepTrodden(void);					///< before a picture: the waiting presses, what rose since the last one, and both to the card
	std::vector<GrassPatch> m_fieldChunks;
	std::vector<UnsignedByte> m_propChunks; ///< has non-tuft props, including shrubs
	Int m_width;
	Int m_height;
	Int m_border;
	Int m_chunksX;
	Int m_chunksY;
	Int m_chunkCells = CHUNK_CELLS;	///< a prop chunk's side: LUSH_CHUNK_CELLS under Ultra (syncLush)
	void setChunkGrid(Int cells);

	struct VisibleChunk { Int key; Real dist; };
	std::vector<VisibleChunk> m_visible;
	std::vector<Int> m_visibleIndex; ///< chunk key to position in this layer's draw list
	std::vector<Slot *> m_drawSlots;
	std::vector<Slot> m_slots; ///< grow to the largest visible set, reuse on camera moves
	Slot m_bladeSlots[BLADE_SLOTS];
	Slot m_fieldSlots[FIELD_SLOTS];
	struct BladeBake;						///< a patch of grass on its way into a slot
	std::vector<BladeBake> m_bakes;	///< one a thread, MAX_BAKES at most, kept for the next patches
	Real m_bladesShown = 1.0f;	///< GrassDetail::bladesShown, 0 to 1; a match's first picture is a jump like any other
	Bool m_bladesJumped = FALSE;	///< the last picture was a jump's
	Real m_blades = 0.0f;				///< DenseLevel::blades and rounds as the last picture drew them (GrassDetail::followed)
	Real m_rounds = FoliagePlacement::GrassDetail::ROUNDS;
	Bool m_replacedTufts;
	Bool m_bladesWithProps;
	Bool m_treeLighting = FALSE; ///< baked into the generated firs and dead trees
	Bool m_leafLighting = FALSE; ///< leaf effects on the fir needles
	Bool m_lush = FALSE;		///< Foliage Quality's Ultra as the chunks and the census were built (syncLush)
	std::vector<ChunkPiece> m_scratch;
	std::vector<VertexFormatXYZNDUV1> m_vertices;	///< a chunk baked here, then copied into its slot
	std::vector<UnsignedShort> m_indices;
	Real m_rockCorners[8][12][3];						///< FoliagePlacement::rockCorners, ROCK_VARIANTS of them
	Real m_bushCorners[6][37][3];						///< FoliagePlacement::bushCorners, BUSH_VARIANTS of them
	std::vector<VertexFormatXYZNDUV1> m_leafVertices; ///< scratch space for optional leaf detail
	std::vector<unsigned> m_leafStarts;
	FoliagePlacement::TreeMesh m_deadTrees[FoliagePlacement::DEAD_TREE_VARIANTS];
	FoliagePlacement::TreeMesh m_firs[FoliagePlacement::FIR_VARIANTS];
	IDirect3DVertexShader9 *m_vertexShader;
	IDirect3DVertexDeclaration9 *m_vertexDeclaration;
	Bool m_deviceFailed;		///< the shader would not load; tried again after a device reset
	TextureClass *m_texture;
	TextureClass *m_white;
	TextureClass *m_tufts = NULL;
	TextureClass *m_shrubLeaf = NULL;
	Bool m_textureMissing;

	UnsignedInt m_drawFrame;
	Int m_contentVersion;
	BreezeInfo m_breezeForDraw;
	Bool m_pauseForDraw;
	Real m_swayDirX;			///< the wind the chunks were baked for: the sway types follow it
	Real m_swayDirY;
	Real m_phase;
	UnsignedInt m_lastPhaseFrame;

	Bool makeDeviceObjects(Bool foliage, Bool blades);
	enum Layer { PROPS, FIELD_GRASS, DETAIL_GRASS };
	void drawChunks(CameraClass *camera, const Matrix3D &world, const Coord3D &focus, Layer layer, long long deadline,
		FoliagePlacement::GrassDetail::DenseLevel &lod, Real leafDetail = 0.f);
	/// A patch of grass in three steps: only the middle one, the slow one, runs on the job system's workers.
	void readBlades(BladeBake &bake, Slot &slot, Int key, Bool field);
	void growBlades(BladeBake &bake) const;
	void uploadBlades(BladeBake &bake);
	void finishBakes(Int queued);	///< grow and upload the first queued of m_bakes
	Bool uploadContacts(Slot &slot, const FoliagePlacement::BladeShade &shade);
	Coord3D drawFocus(CameraClass *camera) const;
	AABoxClass chunkBox(Int key) const;
	/// The tree pass's states, the shader and its constants, for the screen or the sun's map.
	void beginDraw(const Matrix3D &world, Bool sunPass, Layer layer = PROPS,
		Real coverage = 1.f, Real spread = 0.f);
	void endDraw(void);
	/// pieces first .. first + count - 1 of a slot, one draw
	void drawPieces(const Slot &slot, Int first, Int count);
	void drawShrubLeaves(const std::vector<Slot *> &slots);
	void drawRange(const Slot &slot, Int startIndex, Int indices, Int firstVertex, Int vertices);
	void dirtyCells(Int loX, Int loY, Int hiX, Int hiY);
	void dirtyAll(void);
	void buildChunk(Slot &slot, Int key);
	Bool uploadChunk(Slot &slot, const std::vector<VertexFormatXYZNDUV1> &chunkVertices,
		const std::vector<UnsignedShort> &chunkIndices);
	void clearRoadsAndMapStructures(void);
	void clearStructuresFrom(ObjectID first);
	void flagNeighbours(WorldHeightMap *map);
	void addGroves(const W3DTreeBuffer *trees);
	void logCounts(void);
	/// Take Foliage Quality's Ultra; a change rebuilds every chunk and the census
	void syncLush(void);
	/// Whether grid cell (x, y) holds the piece (not a tuft), Ultra's layer included
	Bool pieceHere(Int x, Int y, FoliagePlacement::Piece piece, const UnsignedByte *cell) const;
	// one piece into m_vertices / m_indices; FALSE when the chunk is full
	Bool addCards(Real x, Real y, Real yaw, Int planes, Real height, Real halfWidth, Real sink,
		Int atlasCell, Bool mirror, Real sway, UnsignedInt top, UnsignedInt root, Bool upFromEachFoot = FALSE);
	Bool addFlat(Real x, Real y, Real yaw, Real half, Int atlasCell, UnsignedInt colour);
	Bool addBush(const FoliagePlacement::ShrubSite &site, Bool arid, UnsignedInt light, Bool lush, Bool barren);
	Bool addDome(Real x, Real y, Real yaw, Real radius, Real height, Int variant, Int atlasCell, Real sway,
		const Vector3 &tint);
	void appendShrubLeaves(Slot &slot);
	Bool addTreeMesh(const FoliagePlacement::TreeMesh &mesh, Real x, Real y, Real yaw, Real height,
		const Vector3 &tint, const Vector3 &woodTint, Real dark);
	void releaseSlot(Slot &slot);	///< its buffers gone, the slot free
	Bool addRock(Real x, Real y, Real yaw, Real radius, Real stretch, Int variant, Int atlasCell,
		Bool detailed, Real sink, const Vector3 &tint);
};

#endif  // end __W3DGRASS_BUFFER_H_

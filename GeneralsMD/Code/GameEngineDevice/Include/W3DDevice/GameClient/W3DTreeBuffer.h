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
// Modified 2025-2026 by Olcay Seygan for Zero Hour Reforged; see the git history.
// Modified 2026 by İlyas Akın for the macOS/Linux port; see NOTICE.md and the git history.

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: W3DTreeBuffer.h //////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//                                                                          
//                       Westwood Studios Pacific.                          
//                                                                          
//                       Confidential Information					         
//                Copyright (C) 2001 - All Rights Reserved                  
//                                                                          
//-----------------------------------------------------------------------------
//
// Project:    RTS3
//
// File name:  W3DTreeBuffer.h
//
// Created:    John Ahlquist, May 2001
//
// Desc:       Draw buffer to handle all the trees in a scene.
//
//-----------------------------------------------------------------------------

#pragma once

#ifndef __W3DTREE_BUFFER_H_
#define __W3DTREE_BUFFER_H_

//-----------------------------------------------------------------------------
//           Includes                                                      
//-----------------------------------------------------------------------------
#include "always.h"
#include "rendobj.h"
#include "w3d_file.h"
#include "texture.h"
#include "dx8vertexbuffer.h"
#include "dx8indexbuffer.h"
#include "shader.h"
#include "vertmaterial.h"
#include "Lib/BaseType.h"
#include "Common/GameType.h"
#include "Common/AsciiString.h"
#include "Common/GlobalData.h"
#include "GameLogic/ScriptEngine.h"
#include "W3DDevice/GameClient/FoliagePlacement.h"
#include <vector>

//-----------------------------------------------------------------------------
//           Forward References
//-----------------------------------------------------------------------------
class MeshClass;
class W3DTreeBuffer; 
class TileData;
class W3DTreeDrawModuleData;
struct BreezeInfo;
class GeometryInfo;
class W3DProjectedShadow;
struct SunShadowCasterCull;
struct VertexFormatXYZNDUV1;

//-----------------------------------------------------------------------------
//           Type Defines
//-----------------------------------------------------------------------------

/// One model that casts a shadow without being one of the batched trees.
/**
	A tree the map places as a real object - every palm in the game is one - is drawn by W3DModelDraw
	from its own render object and never reaches the tree buffer, so the flattening pass that gives a
	batched tree its silhouette has nothing to work on.  This is the same idea for those: the meshes
	are kept, the object never moves, and the shadow pass lays a copy of their triangles on the
	ground.
*/
typedef struct {
	DrawableID	drawableID;					///< who this belongs to, and how it is removed again
	Int					numMesh;						///< meshes taken from the model (LOD 0, unskinned)
	MeshClass		*mesh[4];						///< held with a reference, so the drawable dying cannot dangle it
	Int					texNdx[4];					///< index into the buffer's shadow texture list
	Real				baseZ;							///< the ground the shadow is laid on, read from the meshes each frame
	Bool				visible;						///< recomputed every frame
} TModelShadow;

enum W3DToppleState
{
	TOPPLE_UPRIGHT = 0,
	TOPPLE_FALLING,
	TOPPLE_FOGGED,
	TOPPPLE_SHROUDED,
	TOPPLE_DOWN
};
/// The individual data for a tree.
typedef struct {
	Vector3 location;					///< Drawing location
	Real		scale;						///< Scale at location.
	Real		sin;							///< Sine of the rotation angle at location.
	Real		cos;							///< Cosine of the rotation angle at location.
	Int			treeType;					///< Type of tree.  
	Bool		visible;					///< Visible flag, updated each frame.
	SphereClass bounds;				///< Bounding sphere for culling to set the visible flag.
	Real		sortKey;					///< Sort key, essentially the distance along the look at vector.
	DrawableID		drawableID;	///< Drawable this tree corresponds to.

	Real		pushAside;
	Real		pushAsideDelta;
	Real		pushAsideSin;			///< Sine of the rotation angle at location.
	Real		pushAsideCos;			///< Cosine of the rotation angle at location.
	ObjectID pushAsideSource; ///< Unit that is pushing us aside.

	UnsignedInt lastFrameUpdated; ///< Last frame push aside was updated.

	Int			nextInPartition;

	Int			swayType;					///< Which sway array entry we are using.

	Int			firstIndex;				///< First index in the vertex buffer for this tree.
	Int     bufferNdx;				///< Which vertex buffer this is in, -1 when the last fill left it out.
	Int			vertexCount;			///< Vertices the last fill gave it from firstIndex on.
	Bool		moved;						///< Its vertices changed since updateVertexBuffer last wrote them.

	// Topple parameters. [7/7/2003]
	Real					m_angularVelocity;				///< Velocity in degrees per frame (or is it radians per frame?)
	Real					m_angularAcceleration;		///< Acceleration angularVelocity is increasing
	Coord3D				m_toppleDirection;				///< Z-less direction we are toppling
	W3DToppleState m_toppleState;						///< Stage this module is in.
	Real					m_angularAccumulation;		///< How much have I rotated so I know when to bounce.
	UnsignedInt		m_options;								///< topple options
	Matrix3D			m_mtx;
	UnsignedInt		m_sinkFramesLeft;					///< Toppled trees sink into the terrain & disappear, how many frames left.

	Char		snowState;					///< whether it stands on a snow class: -1 not asked yet, 0, 1 (the GroundFoliage dusting)

	// Fire, the client's alone and never saved: a burning tree chars black, and falls and sinks or is
	// left standing as a snag.
	UnsignedInt	burnStart;				///< the logic frame it caught on
	UnsignedInt	burnAge;					///< logic frames since it caught, as of its last step
	UnsignedInt	burnTotal;				///< how long this one burns, from its own hash; 0 when not alight
	UnsignedInt	fireSystem;				///< the big flames' ParticleSystemID, 0 for none
	UnsignedInt	emberSystem;			///< the small flames it catches with and dies down to
	UnsignedInt	smokeSystem;			///< its smoke
	Int					burnGeneration;		///< how many trees the fire passed through to reach this one
	Bool				burnt;						///< it has caught once and does not catch again
	Bool				fireSeen;					///< the player saw it burn at its last step, so its flames and smoke are out
	Real				charring;					///< 0 green to CHAR_MOST, taken off its shade

	FoliagePlacement::AirSway	airSway;	///< under a passing aircraft; never saved

} TTree;

/// The individual data for a tree type.
typedef struct {
	MeshClass * m_mesh = NULL;	///< Mesh for this kind of tree.
	SphereClass m_bounds;		///< Bounding boxes for the base tree models.
	const W3DTreeDrawModuleData *m_data;	///< the map's own tree, whatever is drawn for it: what a save names and what topples
	AsciiString	m_textureName;	///< the picture drawn: m_data's own, or the grown model's
	Int					m_fractalVariant;	///< which grown model the FractalTrees option draws for it, STOCK_MODEL for m_data's own
	Real				m_modelScale;	///< brings a grown model to the height of the one it stands for; 1 for m_data's own
	ICoord2D		m_textureOrigin; ///< Texture origin in the mega texture.
	Int					m_numTiles;	///< Number of tex tiles.
	Int					m_firstTile;///< First texture tile.
	Int					m_tileWidth;///< Width in tiles of texture;
	Bool				m_halfTile; ///< Tiles are 64x64 pixels, half tile supports a 32x32 bit texture.  Have to adjust the uv values.
	Vector3			m_offset;
	Real				m_minZ, m_invHeight; ///< normalise local vertex height for canopy lighting
	std::vector<unsigned char> m_leafMask; ///< shared by all instances of this model and texture
	Real				m_shadowSize; ///< Shadow radius.
	Bool				m_doShadow; ///< Draw shadow.

} TTreeType;

//
// W3DTreeBuffer: Draw buffer for the trees.
//
//
class W3DTreeBuffer : public Snapshot 
{	
//friend class BaseHeightMapRenderObjClass;

//-----------------------------------------------------------------------------
//                             W3DTreeTextureClass
//-----------------------------------------------------------------------------
class W3DTreeTextureClass : public TextureClass
{
	W3DMPO_GLUE(W3DTreeTextureClass)
protected:
	virtual void Apply(unsigned int stage);

public:
		/// Create texture.
		W3DTreeTextureClass(unsigned width, unsigned height);

		// just use default destructor. ~TerrainTextureClass(void);
public:
	int update(W3DTreeBuffer *buffer); ///< Sets the pixels, and returns the actual height of the texture.
	void setLOD(Int LOD) const;
};

public:
 
	W3DTreeBuffer(void);
	~W3DTreeBuffer(void); 
	/// Add a tree at location.  Name is the w3d model name.
	void addTree(DrawableID id, Coord3D location, Real scale, Real angle,
								Real randomScaleAmount, const W3DTreeDrawModuleData *data);
	/// A tree of the terrain skirt's scenery: no drawable, never pushed or saved, its sway given.  FALSE when full.
	Bool addSceneryTree(Coord3D location, Real scale, Real angle, Int swayType, const W3DTreeDrawModuleData *data);
	/// Every tree drawn, never culled, and the buffers filled only when trees come or go: for trees that
	/// never move, so many that refilling them each frame the camera moves would cost more than drawing.
	/// addSceneryTree then refuses what the buffers cannot hold at once.
	void setAlwaysVisible(Bool on) {m_alwaysVisible = on;}
	/// Notify that an object moved, so check for collisions.
	void unitMoved(Object *unit);
	Bool touchesTree(const Object *unit) const;	///< would unitMoved push or topple anything; asked from jobs
	/// An aircraft over the trees, asked once a logic frame: those in its reach lean away from it.
	void swayUnderAircraft(const Coord3D &position, Real aircraftRadius);
	/// Whether the trees in here were added with the FractalTrees option on.
	Bool holdsFractalTrees(void) const {return m_fractalTrees;}
	/// Updates a tree's location.  
	Bool updateTreePosition(DrawableID id, Coord3D location, Real angle);
	void pushAsideTree( DrawableID id, const Coord3D *pusherPos,
		const Coord3D *pusherDirection, ObjectID pusherID );
	/// A blast: every standing tree within radius falls away from its middle, the nearer the faster.
	void blastTrees(const Vector3 &at, Real radius);
	/// A flame: every tree within radius that has not burnt yet catches fire.
	void igniteTrees(const Vector3 &at, Real radius, Int generation);
	/// Remove a tree.
	void removeTree(DrawableID id);
	/// Remove trees that would be under a building.
	void removeTreesForConstruction(
		const Coord3D* pos, 
		const GeometryInfo& geom,
		Real angle
	);

	/// Take a model's shadow over: the object keeps drawing itself, the buffer draws its shadow.
	Bool addModelShadow(DrawableID id, RenderObjClass *robj);
	/// Give it back, when the drawable goes away or changes its model.
	void removeModelShadow(DrawableID id);

	void setTextureLOD(Int lod);	///<used to adjust maximum mip level sent to hardware.
	/// Empties the tree buffer. 
	void clearAllTrees(void);
	/// Empties the tree buffer.
	void setBounds(const Region2D &bounds) {m_bounds = bounds;}
	/// Draws the trees.  Uses camera for culling.
	void drawTrees(CameraClass * camera, RefRenderObjListIterator *pDynamicLightsIterator,
		const CameraClass *sunCamera = NULL);
	void stepTrees(void);	///< the toppling and pushed trees, once a logic frame, at the render's sync point
	Int drawModelShadowCasters(RenderInfoClass &sunInfo, const SunShadowCasterCull &cull); ///< the object trees drawn into the sun's map
	Int getSunCasterTrees(void) const {return m_sunCasterTrees;} ///< batched trees the last sun pass drew
	/// Called when the view changes, and sort key needs to be recalculated.
	/// Normally sortKey gets calculated when a tree becomes visible.
	void doFullUpdate(void) {m_updateAllKeys = true;};
	/// The light changed: the next fill bakes the trees' vertex colour again (it bakes only when something changed).
	void lightingChanged(void) {m_anythingChanged = true; m_lightRefill = true;};
	void setIsTerrain(void) {m_isTerrainPass = true;}; ///< Terrain calls this to tell trees to draw.
	Bool needToDraw(void) {return m_isTerrainPass;};

	/// The batched trees, for the ground foliage's groves: where tree i stands and whether its model
	/// is a conifer.  FALSE for a deleted slot.
	Int getNumTrees(void) const {return m_numTrees;}
	Bool getTreeForFoliage(Int i, Vector3 *location, Bool *conifer) const;
	/// Tree i's type and where it stands, for the skirt's scenery; NULL for a deleted or fallen one.
	const W3DTreeDrawModuleData *getTreeData(Int i, Vector3 *location) const;

	Int getNumTiles(void) {return m_numTiles;}
	TileData *getSourceTile(Int ndx) {return m_sourceTiles[ndx];}
	void allocateTreeBuffers(void);							 ///< Allocates the buffers.
	void freeTreeBuffers(void);									 ///< Frees the index and vertex buffers.

private:
	enum { MAX_TREE_VERTEX=30000, 
					MAX_TREE_INDEX=60000, 
					MAX_TREES=4000};
	enum {STOCK_MODEL = -1};
	enum {MAX_TYPES = 512,	///< every FractalTrees variant of a kind is one
				MAX_TILES = 1024,	///< all the atlas is wide and high enough for, 32 by 32
				NUM_SWAY_ENTRIES = 100,
				MAX_SWAY_TYPES = 10,
				//
				// Every visible tree is baked into these buffers, and a tree that does not fit is
				// simply not drawn: the fill loop breaks and the rest of the forest is gone until
				// the camera moves and the set changes.  One buffer is 30000 vertices, about 730
				// trees, and a zoomed-out camera over dense woodland goes through that.  The fill,
				// the push-aside update and the draw were all written to walk a list of buffers and
				// then left at one.  Eight, because the rebuilt tree models carry about twice the
				// vertices and a full zoom-out over Manic Aggression, USA03 or NorthAmerica wants up
				// to 129440 of them, past four's 120000.  A buffer is about 1.2MB (1.08MB of vertices,
				// 0.12MB of indices) in each copy the devices keep; an empty one is never locked or drawn.
				// The FractalTrees option gets sixteen more, made when a fill first reaches them.  A grown
				// tree is 200 to 480 vertices, and NorthAmerica's woods, the fullest that ship, want 21
				// buffers of them.  A map that does not fit refills them three times as often while the
				// camera moves, and that was the slowest frame.  Once GROWN_BUFFERS' worth are grown the
				// other trees stay EA's, which fit in what is left.  The skirt's scenery is drawn whole on
				// every frame, so it grows fewer.
				//
				STOCK_BUFFERS = 8,
				MAX_BUFFERS = 24,
				GROWN_BUFFERS = 18,
				GROWN_SCENERY_BUFFERS = 11,
				SORT_ITERATIONS_PER_FRAME=10};
	enum {PARTITION_WIDTH_HEIGHT = 100};
	enum {MAX_MODEL_SHADOWS = 1024,		///< object trees on a map; Golden Oasis has 278 palms
				MAX_SHADOW_TEXTURES = 32,		///< distinct textures across those models
				MAX_SHADOW_BATCH_VERTEX = 8000};	///< per texture, per frame
	DX8VertexBufferClass	*m_vertexTree[MAX_BUFFERS];	///<Tree vertex buffer.
	DX8IndexBufferClass			*m_indexTree[MAX_BUFFERS];	///<indices defining a triangles for the tree drawing.
	struct ShadowRange { Int first, count; };
	std::vector<ShadowRange> m_shadowRanges[MAX_BUFFERS];
	/// One tree of a buffer's fill, with what only the thread that forks may ask (a reference count, a
	/// name, the lazy normals).  firstIndex is into the index buffer.
	struct TreeFill { Int tree, firstIndex; Bool snowy; Vector3 emissive; const Vector3 *normals; };
	struct TreeFillJob { const W3DTreeBuffer *buffer; VertexFormatXYZNDUV1 *vertices; UnsignedShort *indices; };
	std::vector<TreeFill> m_fills;	///< the buffer being filled's trees
	Bool m_lastShadowsForProps = FALSE;
	Int m_sunCasterTrees = 0;
	// What the last sun pass culled against: both views' frustum planes, the silhouette stretch and
	// ShadowsForProps.  The next pass with the same key and no tree changed keeps its visible flags
	// rather than walking every tree again; any tree change or a screen-only cull drops the key.
	enum { SUN_CULL_KEY = 2*6*4 + 4 };
	Real m_sunCullKey[SUN_CULL_KEY];
	Int m_sunCullTrees = 0;
	Bool m_sunCullValid = FALSE;
	Bool m_lastFillLeftSomeOut = FALSE;	///< the sun's box or its margin wanted more trees than the buffers hold
	Matrix3D m_lastFillCamera = Matrix3D(true);
	Bool m_movedSinceCull = FALSE;	///< a tree moved since the last full cull (a sinking one's sort key moves)
	std::vector<Int> m_movedTrees;	///< the trees with moved set, in the order stepTrees moved them
	IDirect3DPixelShader9 *	m_dwTreePixelShader;	///<D3D pixel shader
	IDirect3DVertexShader9 * m_dwTreeVertexShader;	///<D3D vertex shader
	IDirect3DVertexDeclaration9 * m_treeVertexDeclaration;	///<what D3D8 carried beside the shader

	Short		m_areaPartition[PARTITION_WIDTH_HEIGHT*PARTITION_WIDTH_HEIGHT];
	Region2D m_bounds;
	
	TextureClass *m_treeTexture;	///<Trees texture
	Int			m_textureWidth;				///<Width in pixels m_treeTexture;
	Int			m_textureHeight;				///<Width in pixels m_treeTexture;
	Int			m_curNumTreeVertices[MAX_BUFFERS]; ///<Number of vertices used in m_vertexTree.
	Int			m_curNumTreeIndices[MAX_BUFFERS];	///<Number of indices used in b_indexTree;
	TTree	m_trees[MAX_TREES];			///< The tree buffer.  All trees are stored here.
	Int			m_numTrees;						///< Number of trees in m_trees.
	Bool		m_anythingChanged;	///< Set to true if visibility or sorting changed.
	Bool		m_lightRefill;			///< the next fill is for a change of light: its cost goes in the log (TREE LIGHT REFILL)
	Bool		m_anyPushChanged;		///< Set to true if push aside is active.
	Bool		m_updateAllKeys;  ///< Set to true when the view changes.
	Bool		m_initialized;		///< True if the subsystem initialized.
	Bool		m_isTerrainPass;  ///< True if the terrain was drawn in this W3D scene render pass.
	Bool		m_needToUpdateTexture; ///< True if we need to update the texture.
	TTreeType m_treeTypes[MAX_TYPES];	///< Info about a kind of tree.
	Int			m_numTreeTypes;						///< Number of entries in m_treeTypes.

	Int			m_numTiles;
	TileData			*m_sourceTiles[MAX_TILES];	///< Tiles for m_textureClasses
	Vector3 m_cameraLookAtVector;
	Vector3 m_swayOffsets[NUM_SWAY_ENTRIES];
	Int			m_curSwayVersion;

	Real		m_curSwayOffset[MAX_SWAY_TYPES];
	UnsignedInt	m_lastSwayFrame;		///< last logic frame the sway was stepped on (drawTrees runs per render frame)
	UnsignedInt	m_lastTreeStepFrame;	///< last logic frame stepTrees moved the toppling and pushed trees on
	Int					m_burningTrees = 0;		///< trees alight now, held under a cap
	BreezeInfo m_breezeForDraw{};
	Bool m_pauseForDraw = FALSE;
	Bool m_varietyBaked = FALSE;	///< the buffers hold the GroundFoliage option's scale and colour jitter
	Bool m_enhancedTreesBaked = FALSE;	///< canopy lighting in the current tree buffers
	Bool m_leavesBaked = FALSE;			///< leaf weights and colour variation in the current tree buffers
	Bool m_alwaysVisible = FALSE;	///< setAlwaysVisible
	Int m_alwaysVisibleTrees = -1;	///< the tree count cull last made all visible at
	Int m_alwaysCasters = 0;	///< of those, the types that ask for a shadow
	Int m_alwaysVertices = 0;	///< what the trees take of the buffers, drawn whole
	Int m_alwaysIndices = 0;
	Bool m_fractalTrees = FALSE;	///< the trees in here were added with the FractalTrees option on
	Int m_grownVertices = 0;	///< what the trees given a grown model hold, up to GROWN_BUFFERS
	Int m_grownIndices = 0;
	Bool roomToGrow(void) const;
	Int usableBuffers(void) const {return m_fractalTrees ? MAX_BUFFERS : STOCK_BUFFERS;}
	void allocateTreeBuffer(Int buffer);
	/// The type a tree standing at location is drawn as, loaded if it is the first; -1 when it would not load.
	Int findTreeType(const W3DTreeDrawModuleData *data, const Vector3 &location);
	Int addTreeType(const W3DTreeDrawModuleData *data, Int fractalVariant);
	void placeBounds(TTree &tree) const;	///< its type's sphere, at its size and place
	void retypeTrees(void);	///< the FractalTrees option changed: every standing tree's model again
	/// The tree into m_trees; its index, or -1 when its type would not load.
	Int insertTree(DrawableID id, Coord3D location, Real scale, Real angle, Int swayType,
		const W3DTreeDrawModuleData *data, Bool partition);
	Real varietyScale(const TTree &tree) const;	///< the jitter's share of a tree's scale; 1 with the option off
	Real varietyHeight(const TTree &tree) const;	///< and its height on top of that
	Bool standsOnSnow(TTree &tree) const;	///< its ground's Terrain.ini class is a snow one, asked once
	/// A snow dusting toward white, more the higher a vertex stands on the tree; height is 0 at the
	/// root and 1 at the top.  The colour as it was with the option off or off snow.
	UnsignedInt snowColour(Bool snowy, UnsignedInt colour, Real height) const;
	SphereClass cullBounds(const TTree &tree) const;	///< the bounds, grown to hold every size the jitter can draw
	Real		m_curSwayStep[MAX_SWAY_TYPES];
	Real		m_curSwayFactor[MAX_SWAY_TYPES];

	W3DProjectedShadow *m_shadow;

	TModelShadow m_modelShadows[MAX_MODEL_SHADOWS];	///< shadows for trees the map placed as objects
	Int m_numModelShadows;
	TextureClass *m_shadowTextures[MAX_SHADOW_TEXTURES];	///< their textures, held with a reference
	Int m_numShadowTextures;

protected:
	// snapshot methods
	virtual void crc( Xfer *xfer );
	virtual void xfer( Xfer *xfer );
	virtual void loadPostProcess( void );

protected:
	/// Updates the sway offsets.
	void updateSway(const BreezeInfo& info);
	void loadTreesInVertexAndIndexBuffers(RefRenderObjListIterator *pDynamicLightsIterator); ///< Fills the index and vertex buffers for drawing.
	static void fillTreeJob(Int index, void *context);	///< fillTree for one of m_fills, on the job pool
	void fillTree(const TreeFill &fill, VertexFormatXYZNDUV1 *vertices, UnsignedShort *indices) const;
	void updateVertexBuffer(void); ///< Fills the index and vertex buffers for drawing.
	void drawTreeBuffers(Bool shadowPass, Bool sunPass = FALSE); ///< Draws every filled buffer, as trees or as their shadows.
	void drawModelShadows(CameraClass *camera, Real stretchX, Real stretchY); ///< the object trees' shadows
	Int  addShadowTexture(TextureClass *tex);	///< index of this texture in the shadow list, adding it if new
	void cull(const CameraClass * camera, const CameraClass *sunCamera = NULL); ///< Culls the trees.
	UnsignedInt  doLighting(const Vector3 *normal,  
		const GlobalData::TerrainLighting	*objectLighting, const Vector3 *lightRays,
		const Vector3 *emissive, UnsignedInt vertexDiffuse, Real &sunExposure) const;	///< lightRays: MAX_GLOBAL_LIGHTS unit vectors away from the lights
#if 0 // sort is no longer used and messes up the order. jba [6/6/2003]
	void sort( Int iterations );								 ///< Performs partial bubble sort.
#endif 
	void updateTexture(void);

	Int  getPartitionBucket(const Coord3D &pos) const;
	template <class Visit> void visitTreesTouched(const Object *unit, Visit visit) const;
	template <class Visit> void visitTreesWithin(const Coord3D &pos, Real radius, Visit visit) const;

	void updateTopplingTree(TTree *tree);
	Bool stepBurningTree(Int index, UnsignedInt now);	///< TRUE when its char deepens a step, so its vertices are written again
	void igniteTree(Int index, Int generation);
	void putOutFires(void);	///< every tree's flames and smoke gone, before the trees are
	void lightTree(TTree &tree, UnsignedInt *system, const char *templateName, const Coord3D &where, Real size);
	void applyTopplingForce( TTree *tree, const Coord3D* toppleDirection, Real toppleSpeed,
																			 UnsignedInt options );

};

#endif  // end __W3DTREE_BUFFER_H_
